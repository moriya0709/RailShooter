#pragma once
#include <array>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <json.hpp>
#include <iterator>
#include <vector>

class Input;

enum class InputAction {
    Shot,           // 通常射撃
    Missile,        // ミサイル
    AvoidLeft,      // 左回避
    AvoidRight,     // 右回避
    Ultimate,       // 強化状態
    Pause,          // ポーズ
    Decide,         // 決定
    Cancel,         // キャンセル
    Up,             // 上
    Down,           // 下
    Right,          // 右
    Left,            // 左

    Count
};

enum class InputDevice {
    None,
    Keyboard,
    Mouse,
    GamePad,
    XboxLT,
    XboxRT
};

struct InputBinding {
    InputDevice device = InputDevice::None;
    int code = 0;
    bool operator==(const InputBinding&) const = default;
};
struct ActionBinding {
    std::vector<InputBinding> keyboardMouse;
    std::vector<InputBinding> gamePad;
};

class KeyConfig {
public:
    static KeyConfig* GetInstance();

    void Initialize();
    // Input::Update() の直後に毎フレーム一度呼ぶ。
    void Update();

    // 入力判定
    bool Push(InputAction action);
    bool Trigger(InputAction action);
    // 同じ割り当てを短時間に2回押したとき、2回目のフレームだけ true
    bool DoubleTrigger(InputAction action) const;
    bool Release(InputAction action);

    // Set は指定側の割り当てを置き換える。Add は他の動作の割り当ても残して追加する。
    void SetKeyboardMouse(
        InputAction action, InputBinding binding);

    void SetGamePad(
        InputAction action, InputBinding binding);
    void AddKeyboardMouse(InputAction action, InputBinding binding);
    void AddGamePad(InputAction action, InputBinding binding);

    // キー変更待ち（Esc で中断、変更の保存は Save() で行う）
    void StartRebind(InputAction action, bool isGamePad, bool append = false);
    bool IsRebinding() const;

    // 設定管理
    void Save();
    void Load();
    void ResetDefault();
    void OneHandResetDefault();

    // UI表示用
    std::string GetKeyName(
        InputAction action, bool isGamePad);

private:
    // 設定ファイルと列挙値の対応
    using json = nlohmann::json;
    inline static const std::filesystem::path configPath_ = "Resource/Config/KeyConfig.json";
    static constexpr const char* actionNames_[] = {
        "Shot", 
        "Missile", 
        "AvoidLeft", 
        "AvoidRight", 
        "Ultimate",
        "Pause", 
        "Decide",
        "Cancel", 
        "Up",
        "Down",
        "Right",
        "Left"
    };
    static constexpr const char* deviceNames_[] = {
        "None", "Keyboard", "Mouse", "GamePad", "XboxLT", "XboxRT"
    };
    static_assert(std::size(actionNames_) == static_cast<size_t>(InputAction::Count));

    static constexpr size_t Index(InputAction action) {
        return static_cast<size_t>(action);
    }

    static bool IsValidBinding(const InputBinding& binding, bool gamePad);
    static std::string BindingName(InputBinding binding);
    static json WriteBindings(const std::vector<InputBinding>& keys);
    static bool ReadBindings(const json& value, bool gamePad, std::vector<InputBinding>& keys);

    // 入力判定と割り当て変更
    bool IsPressed(InputBinding binding) const;
    bool IsDecidePressed() const;
    InputBinding FindNewInput() const;
    void ResetInputState();
    void SetBinding(InputAction action, InputBinding binding, bool gamePad, bool append = false);
    void UpdateRebind();

    struct TapState {
        bool wasDown = false;
        int framesLeft = 0;
        bool Update(bool down);
    };

    struct ActionState {
        int heldFrames[2]{}; // キーボード・マウス、ゲームパッドの順。未入力は 0
        std::vector<TapState> taps[2]; // 同じ動作でもボタンごとに2回押しを判定
        bool doubleTriggered = false;
        bool wasPressed = false;
        bool Pressed() const { return heldFrames[0] > 0 || heldFrames[1] > 0; }
    };

    static std::unique_ptr<KeyConfig> instance;
    Input* input_ = nullptr; // Input のシングルトンを参照
    std::map<InputAction, ActionBinding> bindings_;
    std::array<ActionState, std::size(actionNames_)> states_{};

    InputBinding ignoreUntilRelease_{};
    bool waitForDecideRelease_ = false;
    bool isRebinding_ = false;
    InputAction targetAction_ = InputAction::Shot;
    bool isGamePad_ = false;
    bool appendBinding_ = false;
};
