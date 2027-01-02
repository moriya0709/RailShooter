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
}

void KeyConfig::ResetDefault() {
	using Device = InputDevice;
	bindings_ = {
		{InputAction::Shot,      {{{Device::Mouse, 0}}, {{Device::XboxRT}}}},
		{InputAction::Missile,   {{{Device::Mouse, 1}}, {{Device::XboxLT}}}},
		{InputAction::AvoidLeft, {{{Device::Keyboard, DIK_A}}, {{Device::GamePad, 4}}}},
		{InputAction::AvoidRight,{{{Device::Keyboard, DIK_D}}, {{Device::GamePad, 5}}}},
		{InputAction::Ultimate,  {}}, // 単独の割り当てがなければ射撃とミサイルの同時押し
		{InputAction::Pause,     {{{Device::Keyboard, DIK_ESCAPE}}, {{Device::GamePad, 7}}}},
		{InputAction::Decide,    {{{Device::Keyboard, DIK_SPACE},{ Device::Keyboard, DIK_RETURN } },{{Device::GamePad, 0}}}},
		{InputAction::Cancel,    {{{Device::Keyboard, DIK_BACK}}, {{Device::GamePad, 1}}}},
		{InputAction::Up,    {{{Device::Keyboard, DIK_W}}}},
		{InputAction::Down,    {{{Device::Keyboard, DIK_S}}}},
		{InputAction::Right,    {{{Device::Keyboard, DIK_A}}}},
		{InputAction::Left,    {{{Device::Keyboard, DIK_D}}}},
	};
	ResetInputState();
}

void KeyConfig::OneHandResetDefault() {
	using Device = InputDevice;
	bindings_ = {
		{ InputAction::Shot,{ { { Device::Mouse, 0 } },{ { Device::XboxRT },{ Device::XboxLT } } } },
		{ InputAction::Missile,{ { { Device::Mouse, 1 } },{ { Device::GamePad, 4 },{ Device::GamePad, 5 } } } },
		{ InputAction::AvoidLeft,{ { { Device::Mouse, 0 } },{ { Device::XboxRT },{ Device::XboxLT } } } },
		{ InputAction::AvoidRight,{ { { Device::Mouse, 1 } },{ { Device::GamePad, 4 },{ Device::GamePad, 5 } } } },
		{ InputAction::Ultimate,{} }, // 単独の割り当てがなければ射撃とミサイルの同時押し
		{ InputAction::Pause,{ { { Device::Keyboard, DIK_ESCAPE } },{ { Device::GamePad, 7 } } } },
		{ InputAction::Decide,{ { { Device::Keyboard, DIK_SPACE },{ Device::Keyboard, DIK_RETURN } },{ { Device::GamePad, 0 } } } },
		{ InputAction::Cancel,{ { { Device::Keyboard, DIK_BACK } },{ { Device::GamePad, 1 } } } },
		{ InputAction::Up,{ { { Device::Keyboard, DIK_W } } } },
		{ InputAction::Down,{ { { Device::Keyboard, DIK_S } } } },
		{ InputAction::Right,{ { { Device::Keyboard, DIK_A } } } },
		{ InputAction::Left,{ { { Device::Keyboard, DIK_D } } } },
	};
	ResetInputState();
}

void KeyConfig::ResetInputState() {
	states_ = {};
	waitForDecideRelease_ = false;
	isRebinding_ = false;
	ignoreUntilRelease_ = {};
}

bool KeyConfig::TapState::Update(bool down) {
	constexpr int doubleTapWindow = 15; // 60fpsで0.25秒
	const bool pressed = down && !wasDown;
	wasDown = down;
	if (pressed) {
		const bool doubleTap = framesLeft > 0;
		framesLeft = doubleTap ? 0 : doubleTapWindow;
		return doubleTap;
	}
	if (framesLeft > 0) --framesLeft;
	return false;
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
		state.doubleTriggered = false;
		for (int slot = 0; slot < 2; ++slot) {
			const auto& keys = slot == 0 ? binding.keyboardMouse : binding.gamePad;
			auto& taps = state.taps[slot];
			int& frames = state.heldFrames[slot];
			bool down = false;

			// 同一デバイス側の射撃・ミサイルが揃った瞬間から、片方を離すまで有効。
			if (action == InputAction::Ultimate && keys.empty()) {
				const int shot = states_[Index(InputAction::Shot)].heldFrames[slot];
				const int missile = states_[Index(InputAction::Missile)].heldFrames[slot];
				down = shot > 0 && missile > 0 &&
					(frames > 0 || (shot <= graceFrames + 1 && missile <= graceFrames + 1));
				taps.resize(1);
				state.doubleTriggered |= taps[0].Update(down);
			} else {
				// どれかが押されていれば動作は有効。2回押しの履歴は全ボタンを毎回更新する。
				taps.resize(keys.size());
				for (size_t i = 0; i < keys.size(); ++i) {
					const bool pressed = keys[i] != ignoreUntilRelease_ && IsPressed(keys[i]);
					down |= pressed;
					state.doubleTriggered |= taps[i].Update(pressed);
				}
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

bool KeyConfig::DoubleTrigger(InputAction action) const {
	return Index(action) < states_.size() && states_[Index(action)].doubleTriggered;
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

void KeyConfig::AddKeyboardMouse(InputAction action, InputBinding binding) {
	SetBinding(action, binding, false, true);
}

void KeyConfig::AddGamePad(InputAction action, InputBinding binding) {
	SetBinding(action, binding, true, true);
}

void KeyConfig::SetBinding(InputAction action, InputBinding binding, bool gamePad, bool append) {
	if (Index(action) >= states_.size() || !IsValidBinding(binding, gamePad)) return;
	auto& target = gamePad ? bindings_[action].gamePad : bindings_[action].keyboardMouse;
	const bool assigned = std::find(target.begin(), target.end(), binding) != target.end();
	if (append) {
		if (assigned || binding.device == InputDevice::None) return;
		target.push_back(binding);
	} else if (binding.device == InputDevice::None) {
		target.clear();
	} else {
		if (assigned && target.size() == 1) return;
		// 置き換え時は従来どおり、使用中のキーを変更前の先頭キーと交換する。
		if (!assigned) {
			for (auto& [otherAction, other] : bindings_) {
				auto& keys = gamePad ? other.gamePad : other.keyboardMouse;
				auto it = std::find(keys.begin(), keys.end(), binding);
				if (it == keys.end()) continue;
				if (target.empty() || std::find(keys.begin(), keys.end(), target.front()) != keys.end()) {
					keys.erase(it);
				} else {
					*it = target.front();
				}
				states_[Index(otherAction)] = {};
				break;
			}
		}
		target.assign(1, binding);
	}
	states_[Index(action)] = {};
}

bool KeyConfig::IsDecidePressed() const {
	const auto& decide = bindings_.at(InputAction::Decide);
	const auto pressed = [this](InputBinding key) { return IsPressed(key); };
	return std::any_of(decide.keyboardMouse.begin(), decide.keyboardMouse.end(), pressed) ||
		std::any_of(decide.gamePad.begin(), decide.gamePad.end(), pressed);
}

void KeyConfig::StartRebind(InputAction action, bool isGamePad, bool append) {
	if (!input_ || Index(action) >= states_.size()) return;
	ResetInputState();
	waitForDecideRelease_ = IsDecidePressed();
	targetAction_ = action;
	isGamePad_ = isGamePad;
	appendBinding_ = append;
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
		if (IsDecidePressed()) return;
		waitForDecideRelease_ = false;
	}
	const auto key = FindNewInput();
	if (key.device == InputDevice::None) return;
	SetBinding(targetAction_, key, isGamePad_, appendBinding_);
	ignoreUntilRelease_ = key;
	isRebinding_ = false;
}

std::string KeyConfig::GetKeyName(InputAction action, bool isGamePad) {
	const auto it = bindings_.find(action);
	if (it == bindings_.end()) return "未設定";
	const auto& keys = isGamePad ? it->second.gamePad : it->second.keyboardMouse;
	if (action == InputAction::Ultimate && keys.empty()) {
		auto group = [this, isGamePad](InputAction part) {
			const auto name = GetKeyName(part, isGamePad);
			return name.find(" / ") == std::string::npos ? name : "(" + name + ")";
		};
		return group(InputAction::Shot) + " + " + group(InputAction::Missile);
	}
	std::string name;
	for (const auto& key : keys) {
		if (!name.empty()) name += " / ";
		name += BindingName(key);
	}
	return name.empty() ? "未設定" : name;
}

void KeyConfig::Save() {
	json data = json::object();
	for (const auto& [action, binding] : bindings_) {
		const auto index = Index(action);
		if (index >= std::size(actionNames_) ||
			!std::ranges::all_of(binding.keyboardMouse, [](auto key) { return IsValidBinding(key, false); }) ||
			!std::ranges::all_of(binding.gamePad, [](auto key) { return IsValidBinding(key, true); })) {
			OutputDebugStringA("KeyConfig: invalid binding, save cancelled.\n");
			return;
		}
		data[actionNames_[index]] = {
			{"KeyboardMouse", WriteBindings(binding.keyboardMouse)},
			{"GamePad", WriteBindings(binding.gamePad)}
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
			!ReadBindings(row["KeyboardMouse"], false, binding.keyboardMouse) ||
			!ReadBindings(row["GamePad"], true, binding.gamePad)) {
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

KeyConfig::json KeyConfig::WriteBindings(const std::vector<InputBinding>& keys) {
	auto write = [](InputBinding key) -> json {
		return { { "Device", deviceNames_[static_cast<size_t>(key.device)] }, { "Code", key.code } };
	};
	// 未設定と単一入力は従来の形式を維持し、複数入力だけ配列にする。
	if (keys.empty()) return write({});
	if (keys.size() == 1) return write(keys.front());
	json result = json::array();
	for (auto key : keys) result.push_back(write(key));
	return result;
}

bool KeyConfig::ReadBindings(const json& value, bool gamePad, std::vector<InputBinding>& keys) {
	auto read = [&](const json& entry) {
		if (!entry.contains("Device") || !entry.contains("Code")) return false;
		const auto& code = entry["Code"];
		if (!code.is_number_integer() || code < 0 || code > 255) return false;

		const auto device = std::find(std::begin(deviceNames_), std::end(deviceNames_), entry["Device"]);
		if (device == std::end(deviceNames_)) return false;
		const InputBinding key{ static_cast<InputDevice>(device - deviceNames_), code.get<int>() };
		if (!IsValidBinding(key, gamePad)) return false;
		if (key.device != InputDevice::None && std::find(keys.begin(), keys.end(), key) == keys.end()) {
			keys.push_back(key);
		}
		return true;
	};
	if (!value.is_array()) return read(value);
	return std::all_of(value.begin(), value.end(), read);
}
