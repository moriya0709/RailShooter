#include "KeyConfig.h"
#include <algorithm>
#include <fstream>
#include "Input.h"

std::unique_ptr<KeyConfig> KeyConfig::instance = nullptr;

KeyConfig* KeyConfig::GetInstance() {
	if (instance == nullptr) {
		instance = std::make_unique <KeyConfig>();
	}
	return instance.get();
}

void KeyConfig::Initialize() {
	input_ = Input::GetInstance();
	ResetDefault();
	Load();
}

void KeyConfig::ResetDefault() {
	using Device = InputDevice;
	bindings_ = {
		{InputAction::Shot,      {{Device::Mouse, 0}, {Device::XboxRT}}},
		{InputAction::Missile,   {{Device::Mouse, 1}, {Device::XboxLT}}},
		{InputAction::AvoidLeft, {{Device::Keyboard, DIK_A}, {Device::GamePad, 4}}},
		{InputAction::AvoidRight,{{Device::Keyboard, DIK_D}, {Device::GamePad, 5}}},
		{InputAction::Ultimate,  {}}, // 単独の割り当てがなければ射撃とミサイルの同時押し
		{InputAction::Pause,     {{Device::Keyboard, DIK_ESCAPE}, {Device::GamePad, 7}}},
		{InputAction::Decide,    {{Device::Keyboard, DIK_SPACE}, {Device::GamePad, 0}}},
		{InputAction::Cancel,    {{Device::Keyboard, DIK_BACK}, {Device::GamePad, 1}}},
		{InputAction::Up,    {{Device::Keyboard, DIK_W}}},
		{InputAction::Down,    {{Device::Keyboard, DIK_S}}},
		{InputAction::Right,    {{Device::Keyboard, DIK_A}}},
		{InputAction::Left,    {{Device::Keyboard, DIK_D}}},
	};
	ResetInputState();
}

void KeyConfig::ResetInputState() {
	states_ = {};
	waitForDecideRelease_ = false;
	isRebinding_ = false;
	ignoreUntilRelease_ = {};
}

void KeyConfig::Update() {
	if (!input_) return;
	if (isRebinding_) {
		UpdateRebind();
		return;
	}

	// 登録に使ったキーは、離すまでゲームの操作に含めない。
	if (!IsPressed(ignoreUntilRelease_)) ignoreUntilRelease_ = {};

	constexpr int graceFrames = 5;
	for (const auto& [action, binding] : bindings_) {
		auto& state = states_[Index(action)];
		state.wasPressed = state.Pressed();
		for (int slot = 0; slot < 2; ++slot) {
			const auto key = slot == 0 ? binding.keyboardMouse : binding.gamePad;
			int& frames = state.heldFrames[slot];
			bool down = key != ignoreUntilRelease_ && IsPressed(key);

			// 同一デバイス側の射撃・ミサイルが揃った瞬間から、片方を離すまで有効。
			if (action == InputAction::Ultimate && key.device == InputDevice::None) {
				const int shot = states_[Index(InputAction::Shot)].heldFrames[slot];
				const int missile = states_[Index(InputAction::Missile)].heldFrames[slot];
				down = shot > 0 && missile > 0 &&
					(frames > 0 || (shot <= graceFrames + 1 && missile <= graceFrames + 1));
			}
			frames = down ? (std::min)(frames + 1, graceFrames + 2) : 0;
		}
	}
}

bool KeyConfig::Push(InputAction action) {
	return Index(action) < states_.size() && states_[Index(action)].Pressed();
}

bool KeyConfig::Trigger(InputAction action) {
	return Push(action) && !states_[Index(action)].wasPressed;
}

bool KeyConfig::Release(InputAction action) {
	return Index(action) < states_.size() && states_[Index(action)].wasPressed && !Push(action);
}

void KeyConfig::SetKeyboardMouse(InputAction action, InputBinding binding) {
	SetBinding(action, binding, false);
}

void KeyConfig::SetGamePad(InputAction action, InputBinding binding) {
	SetBinding(action, binding, true);
}

void KeyConfig::SetBinding(InputAction action, InputBinding binding, bool gamePad) {
	if (Index(action) >= states_.size() || !IsValidBinding(binding, gamePad)) return;
	auto& target = gamePad ? bindings_[action].gamePad : bindings_[action].keyboardMouse;
	if (target == binding) return;

	// 使用中のキーなら、同じデバイス側の割り当てだけを交換する。
	if (binding.device != InputDevice::None) {
		for (auto& [otherAction, other] : bindings_) {
			auto& current = gamePad ? other.gamePad : other.keyboardMouse;
			if (current == binding) {
				current = target;
				states_[Index(otherAction)] = {};
				break;
			}
		}
	}
	target = binding;
	states_[Index(action)] = {};
}

void KeyConfig::StartRebind(InputAction action, bool isGamePad) {
	if (!input_ || Index(action) >= states_.size()) return;
	ResetInputState();
	const auto decide = bindings_.find(InputAction::Decide);
	if (decide != bindings_.end()) {
		waitForDecideRelease_ = IsPressed(decide->second.keyboardMouse) ||
			IsPressed(decide->second.gamePad);
	}
	targetAction_ = action;
	isGamePad_ = isGamePad;
	isRebinding_ = true;
}

bool KeyConfig::IsRebinding() const {
	return isRebinding_;
}

void KeyConfig::UpdateRebind() {
	if (input_->TriggerKey(DIK_ESCAPE)) {
		ignoreUntilRelease_ = {InputDevice::Keyboard, DIK_ESCAPE};
		isRebinding_ = false;
		return;
	}

	// 入力待ちに入る前から押されていた決定ボタンを登録しない。
	if (waitForDecideRelease_) {
		const auto& decide = bindings_.at(InputAction::Decide);
		if (IsPressed(decide.keyboardMouse) || IsPressed(decide.gamePad)) return;
		waitForDecideRelease_ = false;
	}
	const auto key = FindNewInput();
	if (key.device == InputDevice::None) return;
	SetBinding(targetAction_, key, isGamePad_);
	ignoreUntilRelease_ = key;
	isRebinding_ = false;
}

std::string KeyConfig::GetKeyName(InputAction action, bool isGamePad) {
	const auto it = bindings_.find(action);
	if (it == bindings_.end()) return "未設定";
	const auto key = isGamePad ? it->second.gamePad : it->second.keyboardMouse;
	if (action == InputAction::Ultimate && key.device == InputDevice::None) {
		return GetKeyName(InputAction::Shot, isGamePad) + " + " + GetKeyName(InputAction::Missile, isGamePad);
	}
	return BindingName(key);
}

void KeyConfig::Save() {
	json data = json::object();
	for (const auto& [action, binding] : bindings_) {
		const auto index = Index(action);
		if (index >= std::size(actionNames_) || !IsValidBinding(binding.keyboardMouse, false) ||
			!IsValidBinding(binding.gamePad, true)) {
			OutputDebugStringA("KeyConfig: invalid binding, save cancelled.\n");
			return;
		}
		data[actionNames_[index]] = {
			{"KeyboardMouse", WriteBinding(binding.keyboardMouse)},
			{"GamePad", WriteBinding(binding.gamePad)}
		};
	}

	std::error_code error;
	std::filesystem::create_directories(configPath_.parent_path(), error);
	if (error) {
		OutputDebugStringA("KeyConfig: failed to create config directory.\n");
		return;
	}

	// 書き込みが完了してから前回の設定ファイルを置き換える。
	auto tempPath = configPath_;
	tempPath += ".tmp";
	std::ofstream file(tempPath);
	if (!file) {
		OutputDebugStringA("KeyConfig: failed to open temporary file.\n");
		return;
	}
	file << data.dump(4) << '\n';
	file.close();
	if (file) std::filesystem::rename(tempPath, configPath_, error);
	if (!file || error) {
		OutputDebugStringA("KeyConfig: failed to save KeyConfig.json.\n");
		std::filesystem::remove(tempPath, error);
	}
}

void KeyConfig::Load() {
	std::ifstream file(configPath_);
	if (!file) return;

	// 読み込みに失敗した場合は現在の割り当てを維持する。
	const json data = json::parse(file, nullptr, false);
	if (!data.is_object()) {
		OutputDebugStringA("KeyConfig: invalid JSON.\n");
		return;
	}

	// 古い設定にないアクションは、Initialize で設定した初期値を残す。
	auto loaded = bindings_;
	for (const auto& [name, row] : data.items()) {
		const auto action = std::find(std::begin(actionNames_), std::end(actionNames_), name);
		ActionBinding binding;
		if (action == std::end(actionNames_) || !row.contains("KeyboardMouse") || !row.contains("GamePad") ||
			!ReadBinding(row["KeyboardMouse"], false, binding.keyboardMouse) ||
			!ReadBinding(row["GamePad"], true, binding.gamePad)) {
			OutputDebugStringA("KeyConfig: invalid binding in KeyConfig.json.\n");
			return;
		}
		loaded.insert_or_assign(static_cast<InputAction>(action - actionNames_), binding);
	}
	bindings_.swap(loaded);
	ResetInputState();
}

bool KeyConfig::IsPressed(InputBinding binding) const {
	switch (binding.device) {
	case InputDevice::Keyboard: return input_->PushKey(static_cast<BYTE>(binding.code));
	case InputDevice::Mouse:    return input_->IsMouseButtonPressed(binding.code);
	case InputDevice::GamePad:  return input_->IsPadButtonPressed(0, binding.code);
	case InputDevice::XboxLT:   return input_->IsXboxLTPressed(0);
	case InputDevice::XboxRT:   return input_->IsXboxRTPressed(0);
	default: return false;
	}
}

InputBinding KeyConfig::FindNewInput() const {
	if (isGamePad_) {
		if (input_->IsXboxLTTrigger(0)) return { InputDevice::XboxLT };
		if (input_->IsXboxRTTrigger(0)) return { InputDevice::XboxRT };
		for (int i = 0; i < 32; ++i) {
			if (input_->TriggerPadButton(0, i)) return { InputDevice::GamePad, i };
		}
	} else {
		for (int i = 1; i < 256; ++i) {
			if (input_->TriggerKey(static_cast<BYTE>(i))) return { InputDevice::Keyboard, i };
		}
		for (int i = 0; i < 4; ++i) {
			if (input_->IsMouseButtonTrigger(i)) return { InputDevice::Mouse, i };
		}
	}
	return {};
}

std::string KeyConfig::BindingName(InputBinding binding) {
	constexpr const char* mouseNames[] = { "左クリック", "右クリック", "中央クリック", "Mouse 4" };
	constexpr const char* padNames[] = { "A", "B", "X", "Y", "LB", "RB", "View", "Menu", "LS", "RS" };
	switch (binding.device) {
	case InputDevice::Keyboard:
	{
		// DirectInput の拡張スキャンコードを Win32 の拡張キービットに変換する。
		const LONG scan = ((binding.code & 0x7f) << 16) | ((binding.code & 0x80) << 17);
		wchar_t name[64]{};
		char utf8[256]{};
		if (GetKeyNameTextW(scan, name, 64) &&
			WideCharToMultiByte(CP_UTF8, 0, name, -1, utf8, 256, nullptr, nullptr)) {
			return utf8;
		}
		return "Key " + std::to_string(binding.code);
	}
	case InputDevice::Mouse: return mouseNames[binding.code];
	case InputDevice::GamePad:
	if (static_cast<size_t>(binding.code) < std::size(padNames)) return padNames[binding.code];
	return "Button " + std::to_string(binding.code + 1);
	case InputDevice::XboxLT: return "LT";
	case InputDevice::XboxRT: return "RT";
	default: return "未設定";
	}
}

bool KeyConfig::IsValidBinding(const InputBinding& binding, bool gamePad) {
	const int code = binding.code;
	switch (binding.device) {
	case InputDevice::None:     return code == 0;
	case InputDevice::Keyboard: return !gamePad && code > 0 && code < 256;
	case InputDevice::Mouse:    return !gamePad && code >= 0 && code < 4;
	case InputDevice::GamePad:  return gamePad && code >= 0 && code < 32;
	case InputDevice::XboxLT:
	case InputDevice::XboxRT:   return gamePad && code == 0;
	default: return false;
	}
}

KeyConfig::json KeyConfig::WriteBinding(const InputBinding& binding) {
	return { { "Device", deviceNames_[static_cast<size_t>(binding.device)] },{ "Code", binding.code } };
}

bool KeyConfig::ReadBinding(const json& value, bool gamePad, InputBinding& binding) {
	if (!value.contains("Device") || !value.contains("Code")) return false;
	const auto& code = value["Code"];
	if (!code.is_number_integer() || code < 0 || code > 255) return false;

	const auto device = std::find(std::begin(deviceNames_), std::end(deviceNames_), value["Device"]);
	if (device == std::end(deviceNames_)) return false;
	binding = { static_cast<InputDevice>(device - deviceNames_), code.get<int>() };
	return IsValidBinding(binding, gamePad);
}
