#pragma once

#include <Windows.h>
#include <cassert>
#include <vector>
#include <dinput.h>
#include <Xinput.h>
#include <array>
#include <wrl.h>

#include "WindowAPI.h"
#include "Calc.h"
#include "CommonStructs.h"

class Camera;

class Input {
public:
	// namespace省略
	template <class T> using ComPtr = Microsoft::WRL::ComPtr<T>;

	//初期化
	void Initialize(WindowAPI* windowAPI);
	// 更新
	void  Update();

	// シングルトンインスタンスの取得
	static Input* GetInstance();

	// キーが押されたかどうかを調べる
	bool PushKey(BYTE keyNumBer); // プッシュ
	bool TriggerKey(BYTE keyNumber); // トリガー

	// マウス
	LONG GetMouseX() const { return mouseState.lX; }
	LONG GetMouseY() const { return mouseState.lY; }
	LONG GetMouseWheel() const { return mouseState.lZ; }
	Vector2 GetMouseScreen() const {
		return Vector2{static_cast<float>(mouseScreenX),static_cast<float>(mouseScreenY)
		};
	}
	Vector3 GetMouseWorld(Camera* camera);
	bool IsMouseButtonPressed(int button);
	bool IsMouseButtonTrigger(int button);
	bool TriggerMouseSimultaneous(int buttonA, int buttonB, int graceFrames = 5);
	void SetGameViewport(Vector2 position, Vector2 size) {gameViewportPosition_ = position;gameViewportSize_ = size;}
	bool TryGetMouseGameScreen(Vector2& outMouse) const;


	// ゲームパッド
	bool IsPadButtonPressed(int padIndex, int button);// プッシュ(A:0, B:1, X:2, Y:3, LB:4, RB:5, View:6, Menu:7,左スティック押し込み:8, 右スティック押し込み:9)
	bool TriggerPadButton(int padIndex, int button);// 押された瞬間(A:0, B:1, X:2, Y:3, LB:4, RB:5, View:6, Menu:7,左スティック押し込み:8, 右スティック押し込み:9)
	float GetPadLeftAxisX(int padIndex);
	float GetPadLeftAxisY(int padIndex);
	float GetPadRightAxisX(int padIndex);
	float GetPadRightAxisY(int padIndex);

	// XInput の Xbox コントローラー番号 (0～3)
	// 押し込み量は 0.0～1.0
	float GetXboxLT(int padIndex) const;
	float GetXboxRT(int padIndex) const;
	bool IsXboxLTPressed(int padIndex) const;
	bool IsXboxRTPressed(int padIndex) const;
	bool IsXboxLTTrigger(int padIndex) const;
	bool IsXboxRTTrigger(int padIndex) const;
	bool TriggerLTRTSimultaneous(int padIndex, int graceFrames = 5);

	// 使用デバイス
	InputState GetInputState() const { return inputState; }

private:
	// DirectInputのインスタンス
	ComPtr<IDirectInput8> directInput = nullptr;

	// キーボード
	ComPtr<IDirectInputDevice8> keyboard = nullptr;
	BYTE key[256] = {}; // 現在のキー状態
	BYTE keyPre[256] = {}; // 前フレームのキー状態

	// マウス
	ComPtr<IDirectInputDevice8> mouse = nullptr;
	DIMOUSESTATE mouseState{}; // マウスの状態
	DIMOUSESTATE mouseStatePre{}; // 前フレームのマウスの状態
	int mousePressFrames[4] = { -1, -1, -1, -1 }; // 押されてからの経過フレーム（-1は未入力）
	int mouseScreenX; // マウスのスクリーン座標X
	int mouseScreenY; // マウスのスクリーン座標Y
	Vector2 gameViewportPosition_; // ゲームウインドウの座標
	Vector2 gameViewportSize_; // ゲームウインドウのサイズ

	// ゲームパッド
	std::vector<ComPtr<IDirectInputDevice8>> gamepads;
	ComPtr<IDirectInputDevice8> newGamepad;
	std::vector<DIJOYSTATE> padStates;
	std::vector<DIJOYSTATE> padStatesPre;
	std::array<XINPUT_STATE, XUSER_MAX_COUNT> xboxStates_{};
	std::array<XINPUT_STATE, XUSER_MAX_COUNT> xboxStatesPre_{};
	std::array<int, XUSER_MAX_COUNT> xboxLTPressFrames_{ -1, -1, -1, -1 }; // LT押下経過フレーム（-1は未入力）
	std::array<int, XUSER_MAX_COUNT> xboxRTPressFrames_{ -1, -1, -1, -1 }; // RT押下経過フレーム（-1は未入力）

	// 操作状態
	InputState inputState = Keyboard;

	// シングルトンインスタンス
	static std::unique_ptr <Input> instance;

	// WindowAPI
	WindowAPI* windowAPI_ = nullptr;

};

