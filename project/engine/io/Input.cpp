#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>

#include "Input.h"
#include "Camera.h"

#pragma comment(lib,"dinput8.lib")
#pragma comment(lib,"dxguid.lib")
#pragma comment(lib,"xinput.lib")

std::unique_ptr <Input> Input::instance = nullptr;

// 共通の定数
const float STICK_MAX = 32768.0f;
const float DEAD_ZONE = 0.1f; // 10%以下の傾きは無視する

// 初期化
void Input::Initialize(WindowAPI* windowAPI) {
	// 借りてきたWindowAPIのインスタンスを記録
	this->windowAPI_ = windowAPI;

	HRESULT result;

	// DirectInputの初期化
	result = DirectInput8Create(
		windowAPI_->GetHInstance(), DIRECTINPUT_VERSION, IID_IDirectInput8,
		(void**)&directInput, nullptr);
	assert(SUCCEEDED(result));

	// キーボードデバイスの生成
	result = directInput->CreateDevice(GUID_SysKeyboard, &keyboard, NULL);
	assert(SUCCEEDED(result));

	// 入力データ形式のセット
	result = keyboard->SetDataFormat(&c_dfDIKeyboard); // 標準形式
	assert(SUCCEEDED(result));

	// 排他制御レベルのセット
	result = keyboard->SetCooperativeLevel(
		windowAPI_->GetHwnd(), DISCL_FOREGROUND | DISCL_NONEXCLUSIVE | DISCL_NOWINKEY);
	assert(SUCCEEDED(result));
	
	// マウスデバイス生成
	result = directInput->CreateDevice(GUID_SysMouse, &mouse, nullptr);
	// データフォーマット設定
	result = mouse->SetDataFormat(&c_dfDIMouse);
	// ImGui (Win32 メッセージ) とデバッグカメラ (DirectInput) が同じマウスを
	// 奪い合わないよう、マウスは常に非排他で取得する。
	result = mouse->SetCooperativeLevel(
		windowAPI_->GetHwnd(), DISCL_FOREGROUND | DISCL_NONEXCLUSIVE);
	assert(SUCCEEDED(result));
	// 取得開始
	mouse->Acquire();

	// --- ゲームパッドの列挙 ---
// 接続されているジョイスティック（パッド）を探して、見つかるたびに EnumJoysticksCallback を呼ぶ
	result = directInput->EnumDevices(
		DI8DEVCLASS_GAMECTRL,
		// --- Initialize関数内のEnumDevicesの中 ---
		[](const DIDEVICEINSTANCE* pdidInstance, VOID* pContext) -> BOOL {
			auto self = static_cast<Input*>(pContext);
			ComPtr<IDirectInputDevice8> newPad;

			if (FAILED(self->directInput->CreateDevice(pdidInstance->guidInstance, &newPad, nullptr))) {
				return DIENUM_CONTINUE;
			}

			newPad->SetDataFormat(&c_dfDIJoystick);
			newPad->SetCooperativeLevel(self->windowAPI_->GetHwnd(), DISCL_FOREGROUND | DISCL_NONEXCLUSIVE);

			// ★追加：軸の範囲を設定する
			DIPROPRANGE diprg;
			diprg.diph.dwSize = sizeof(DIPROPRANGE);
			diprg.diph.dwHeaderSize = sizeof(DIPROPHEADER);
			diprg.diph.dwHow = DIPH_DEVICE;
			diprg.diph.dwObj = 0;
			diprg.lMin = -32768; // 最小値
			diprg.lMax = 32768;  // 最大値
			newPad->SetProperty(DIPROP_RANGE, &diprg.diph);

			self->gamepads.push_back(newPad);
			self->padStates.emplace_back();

			return DIENUM_CONTINUE;
		},
		this, DIEDFL_ATTACHEDONLY);
}

// 更新
void Input::Update() {
	// 前回のキー入力を保存
	memcpy(keyPre, key, sizeof(key));

	// キーボード情報の取得開始
	keyboard->Acquire();
	// 全キーの入力情報を取得する
	keyboard->GetDeviceState(sizeof(key), key);

	// マウススクリーン座標取得
	POINT pos;
	GetCursorPos(&pos);
	ScreenToClient(windowAPI_->GetHwnd(), &pos);

	mouseScreenX = pos.x;
	mouseScreenY = pos.y;
#ifndef USE_IMGUI
	// エディタがない場合はクライアント領域全体がゲーム画面。
	RECT client{};
	if (GetClientRect(windowAPI_->GetHwnd(), &client)) {
		SetGameViewport({}, { static_cast<float>(client.right), static_cast<float>(client.bottom) });
	}
#endif

	// マウスボタン
	// 前フレームの状態を保存
	mouseStatePre = mouseState;
	// 現在の状態をクリアしてから取得
	ZeroMemory(&mouseState, sizeof(mouseState));

	HRESULT hr = mouse->GetDeviceState(sizeof(DIMOUSESTATE), &mouseState);
	if (FAILED(hr)) {
		// フォーカスが外れた場合は再取得を試みる
		mouse->Acquire();
		mouse->GetDeviceState(sizeof(DIMOUSESTATE), &mouseState);
	}

	// 各ボタンの押下経過フレームを更新
	for (int i = 0; i < 4; i++) {
		if (mouseState.rgbButtons[i] & 0x80) {
			if (mousePressFrames[i] == -1) {
				mousePressFrames[i] = 0; // 押された瞬間は 0
			} else {
				mousePressFrames[i]++;     // 押しっぱなしならカウント増加
			}
		} else {
			mousePressFrames[i] = -1;    // 離されたら -1 にリセット
		}
	}

	// ゲームパッドの状態を取得
	padStatesPre = padStates;

	// Update関数内のパッドループを以下に丸ごと入れ替え
	for (size_t i = 0; i < gamepads.size(); i++) {
		gamepads[i]->Poll();

		// 現在の状態を取得
		HRESULT hr = gamepads[i]->GetDeviceState(sizeof(DIJOYSTATE), &padStates[i]);

		// もし取得に失敗（ウィンドウからフォーカスが外れた等）したら再取得を試みる
		if (FAILED(hr)) {
			gamepads[i]->Acquire();
		}
	}

	xboxStatesPre_ = xboxStates_;
	const bool hasFocus = GetForegroundWindow() == windowAPI_->GetHwnd();
	for (DWORD i = 0; i < XUSER_MAX_COUNT; ++i) {
		xboxStates_[i] = {};
		if (hasFocus) {
			XINPUT_STATE state{};
			if (XInputGetState(i, &state) == ERROR_SUCCESS) xboxStates_[i] = state;
		}

		// LTの押下経過フレームを更新
		if (IsXboxLTPressed(i)) {
			if (xboxLTPressFrames_[i] == -1) {
				xboxLTPressFrames_[i] = 0; // 押された瞬間は 0
			} else {
				xboxLTPressFrames_[i]++;     // 押しっぱなしならカウント増加
			}
		} else {
			xboxLTPressFrames_[i] = -1;    // 離されたら -1 にリセット
		}

		// RTの押下経過フレームを更新
		if (IsXboxRTPressed(i)) {
			if (xboxRTPressFrames_[i] == -1) {
				xboxRTPressFrames_[i] = 0;
			} else {
				xboxRTPressFrames_[i]++;
			}
		} else {
			xboxRTPressFrames_[i] = -1;
		}
	}

	// 入力の検知
	// キーボード
	for (int i = 0; i < 256; ++i) {
		if ((key[i] & 0x80) && !(keyPre[i] & 0x80)) {
			inputState = Keyboard;
			break;
		}
	}
	// マウス
	if (mouseState.lX != 0 || mouseState.lY != 0 || mouseState.lZ != 0) {
		inputState = Keyboard;
	}
	for (int i = 0; i < 4; ++i) {
		if (IsMouseButtonTrigger(i)) {
			inputState = Keyboard;
		}
	}

	// DirectInput のボタンとスティック
	for (size_t i = 0; i < padStates.size(); ++i) {
		const DIJOYSTATE& current = padStates[i];
		const DIJOYSTATE& previous = padStatesPre[i];

		// ボタンが押された瞬間
		for (int button = 0; button < 32; ++button) {
			if ((current.rgbButtons[button] & 0x80) &&
				!(previous.rgbButtons[button] & 0x80)) {
				inputState = Pad;
				break;
			}
		}

		// スティックがデッドゾーンを超えた瞬間
		const float threshold = STICK_MAX * DEAD_ZONE;

		auto crossedDeadZone = [threshold](LONG currentAxis, LONG previousAxis) {
			return std::abs(static_cast<float>(currentAxis)) > threshold &&
				std::abs(static_cast<float>(previousAxis)) <= threshold;
			};

		if (crossedDeadZone(current.lX, previous.lX) ||
			crossedDeadZone(current.lY, previous.lY) ||
			crossedDeadZone(current.lRx, previous.lRx) ||
			crossedDeadZone(current.lRy, previous.lRy)) {
			inputState = Pad;
		}
	}

	// XInput の LT・RT が押された瞬間
	for (int i = 0; i < XUSER_MAX_COUNT; ++i) {
		if (IsXboxLTTrigger(i) || IsXboxRTTrigger(i)) {
			inputState = Pad;
		}
	}
}

Input* Input::GetInstance() {
	if (instance == nullptr) {
		instance = std::make_unique <Input>();
	}
	return instance.get();
}

// プッシュ入力
bool Input::PushKey(BYTE keyNumBer) {
	// 指定キーを押していればtrueを返す
	if (key[keyNumBer]) {
		return true;
	}

	// 押していなければfalseを返す
	return false;
}
// トリガー入力
bool Input::TriggerKey(BYTE keyNumber) {
	// 指定キーが押されていて、前回は押されていなければtrueを返す
	if (key[keyNumber] && !keyPre[keyNumber]) {
		return true;
	}

	return false;
}

Vector3 Input::GetMouseWorld(Camera* camera) {
	// 1. マウスのスクリーン座標を取得
	Vector2 mouseScreen = GetMouseScreen();
	float screenWidth = 1920.0f;
	float screenHeight = 1080.0f;

	// 2. NDC（正規化デバイス座標）に変換
	// ※ Y軸の向きはエンジンによって逆転する場合があります（ここでは下方向を正として反転）
	float ndcX = (2.0f * mouseScreen.x) / screenWidth - 1.0f;
	float ndcY = 1.0f - (2.0f * mouseScreen.y) / screenHeight;

	// ニアクリップ面とファークリップ面のNDC座標を作成
	Vector4 ndcNear(ndcX, ndcY, 0.0f, 1.0f); // OpenGLならZは-1.0f、DirectXなら0.0f
	Vector4 ndcFar(ndcX, ndcY, 1.0f, 1.0f);

	// 3. ビュー・プロジェクション行列の逆行列を取得
	Matrix4x4 viewProj = camera->GetViewMatrix() * camera->GetProjectionMatrix();
	Matrix4x4 invViewProj = Inverse(viewProj);

	// 4. ワールド座標への変換（レイの始点と終点を計算）
	Vector4 worldNear = invViewProj * ndcNear;
	worldNear /= worldNear.w; // パースペクティブ除算

	Vector4 worldFar = invViewProj * ndcFar;
	worldFar /= worldFar.w;

	// 5. レイキャストによる特定平面（例：Z = 0の平面）との交差判定
	Vector3 rayOrigin = Vector3(worldNear.x, worldNear.y, worldNear.z);
	Vector3 rayDir = (Vector3(worldFar.x, worldFar.y, worldFar.z) - rayOrigin);
	rayDir = Normalize(rayDir);

	// Z=0 平面との交点を求める
	// rayOrigin.z + rayDir.z * t = 0  =>  t = -rayOrigin.z / rayDir.z
	if (std::abs(rayDir.z) > 0.0001f) // ゼロ除算防止
	{
		float t = -rayOrigin.z / rayDir.z;
		Vector3 targetWorldPos = rayOrigin + rayDir * t;

		// 6. パーティクルのトランスフォームに適用
		return targetWorldPos;
	}
	return Vector3(0.0f,0.0f,0.0f);
}

// マウスボタンが押されたかどうか
bool Input::IsMouseButtonPressed(int button) {
	if (button < 0 || button >= 4) return false;
	if (mouseState.rgbButtons[button] & 0x80) {
		return true;
	}
	return false;
}

// マウスボタンが押された瞬間かどうか
bool Input::IsMouseButtonTrigger(int button) {
	if (button < 0 || button >= 4) return false;

	if ((mouseState.rgbButtons[button] & 0x80) && !(mouseStatePre.rgbButtons[button] & 0x80)) {
		return true;
	}
	return false;
}

bool Input::TriggerMouseSimultaneous(int buttonA, int buttonB, int graceFrames) {
	if (buttonA < 0 || buttonA >= 4 || buttonB < 0 || buttonB >= 4) return false;

	int frameA = mousePressFrames[buttonA];
	int frameB = mousePressFrames[buttonB];

	// どちらのボタンも押されていない（-1）なら成立しない
	if (frameA < 0 || frameB < 0) return false;

	// 「Aが今押された瞬間(0)で、Bが猶予フレーム以内」または「Bが今押された瞬間(0)で、Aが猶予フレーム以内」
	bool triggerAWithB = (frameA == 0 && frameB <= graceFrames);
	bool triggerBWithA = (frameB == 0 && frameA <= graceFrames);

	return triggerAWithB || triggerBWithA;
}

bool Input::TryGetMouseGameScreen(Vector2& outMouse) const {
	const Vector2 mouse = GetMouseScreen();

	const float localX = mouse.x - gameViewportPosition_.x;
	const float localY = mouse.y - gameViewportPosition_.y;

	if (localX < 0.0f || localY < 0.0f ||
		localX >= gameViewportSize_.x ||
		localY >= gameViewportSize_.y) {
		return false; // Game ウィンドウ外
	}

	outMouse = {
		localX * WindowAPI::kClientWidth / gameViewportSize_.x,
		localY * WindowAPI::kClientHeight / gameViewportSize_.y
	};
	return true;
}

// Xbox トリガーは左右を別々のアナログ値として扱う。
float Input::GetXboxLT(int padIndex) const {
	if (padIndex < 0 || padIndex >= XUSER_MAX_COUNT) return 0.0f;
	return xboxStates_[padIndex].Gamepad.bLeftTrigger / 255.0f;
}

float Input::GetXboxRT(int padIndex) const {
	if (padIndex < 0 || padIndex >= XUSER_MAX_COUNT) return 0.0f;
	return xboxStates_[padIndex].Gamepad.bRightTrigger / 255.0f;
}

bool Input::IsXboxLTPressed(int padIndex) const {
	return padIndex >= 0 && padIndex < XUSER_MAX_COUNT &&
		xboxStates_[padIndex].Gamepad.bLeftTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD;
}

bool Input::IsXboxRTPressed(int padIndex) const {
	return padIndex >= 0 && padIndex < XUSER_MAX_COUNT &&
		xboxStates_[padIndex].Gamepad.bRightTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD;
}

bool Input::IsXboxLTTrigger(int padIndex) const {
	return padIndex >= 0 && padIndex < XUSER_MAX_COUNT && IsXboxLTPressed(padIndex) &&
		xboxStatesPre_[padIndex].Gamepad.bLeftTrigger <= XINPUT_GAMEPAD_TRIGGER_THRESHOLD;
}

bool Input::IsXboxRTTrigger(int padIndex) const {
	return padIndex >= 0 && padIndex < XUSER_MAX_COUNT && IsXboxRTPressed(padIndex) &&
		xboxStatesPre_[padIndex].Gamepad.bRightTrigger <= XINPUT_GAMEPAD_TRIGGER_THRESHOLD;
}

bool Input::TriggerLTRTSimultaneous(int padIndex, int graceFrames) {
	if (padIndex < 0 || padIndex >= XUSER_MAX_COUNT) return false;

	int frameLT = xboxLTPressFrames_[padIndex];
	int frameRT = xboxRTPressFrames_[padIndex];

	// どちらのトリガーも押されていない（-1）なら成立しない
	if (frameLT < 0 || frameRT < 0) return false;

	// 「LTが今押された瞬間(0)で、RTが猶予フレーム以内」または「RTが今押された瞬間(0)で、LTが猶予フレーム以内」
	bool triggerLTWithRT = (frameLT == 0 && frameRT <= graceFrames);
	bool triggerRTWithLT = (frameRT == 0 && frameLT <= graceFrames);

	return triggerLTWithRT || triggerRTWithLT;
}

// ゲームパッドのボタンが押されたかどうか
bool Input::IsPadButtonPressed(int padIndex, int button) {
	if (padIndex >= padStates.size()) return false;
	
	if (padStates[padIndex].rgbButtons[button]) {
		return true;
	}

	return false;
}

bool Input::TriggerPadButton(int padIndex, int button) {
	// 指定されたインデックスが範囲外なら拒否
	if (padIndex >= padStates.size()) return false;

	// 「現在のフレームで押されていて」かつ「前のフレームでは押されていなかった」なら true
	if (padStates[padIndex].rgbButtons[button] && !padStatesPre[padIndex].rgbButtons[button]) {
		return true;
	}

	return false;
}

// ゲームパッドの軸の値を取得
float Input::GetPadLeftAxisX(int padIndex) {
	if (padIndex >= 0 && padIndex < static_cast<int>(padStates.size())) {
		float val = static_cast<float>(padStates[padIndex].lX) / STICK_MAX;
		return (abs(val) < DEAD_ZONE) ? 0.0f : val;
	}
	return 0.0f;
}
float Input::GetPadLeftAxisY(int padIndex) {
	if (padIndex >= 0 && padIndex < static_cast<int>(padStates.size())) {
		// Y軸は上がマイナスで返ってくることが多いため、ゲームに合わせて反転させることもある
		float val = static_cast<float>(padStates[padIndex].lY) / STICK_MAX;
		return (abs(val) < DEAD_ZONE) ? 0.0f : val;
	}
	return 0.0f;
}

float Input::GetPadRightAxisX(int padIndex) {
	if (padIndex >= 0 && padIndex < static_cast<int>(padStates.size())) {
		float val = static_cast<float>(padStates[padIndex].lRx) / STICK_MAX;
		return (abs(val) < DEAD_ZONE) ? 0.0f : val;
	}
	return 0.0f;
}

float Input::GetPadRightAxisY(int padIndex) {
	if (padIndex >= 0 && padIndex < static_cast<int>(padStates.size())) {
		float val = static_cast<float>(padStates[padIndex].lRy) / STICK_MAX;
		return (abs(val) < DEAD_ZONE) ? 0.0f : val;
	}
	return 0.0f;
}

