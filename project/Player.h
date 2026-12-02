#pragma once
#include <cmath>
#include <memory>
#include <list>
#include <Windows.h>
#include <cfloat>

#include "Calc.h"
#include "Sprite.h"
#include "PlayerBullet.h"
#include "CollisionManager.h"
#include "Component.h"
#include "GameObject.h"
#include "RectTransformComponent.h"
#include "SpriteRendererComponent.h"
#include "EasingComponent.h"
#include "TransformComponent.h"

// プレイヤーの操作入力値 (-1.0 ～ 1.0)
struct PlayerInput {
    float axisX = 0.0f; // 左右移動入力 (A/D, スティック左右)
    float axisY = 0.0f; // 上下移動入力 (W/S, スティック上下)
};

class Enemy;

class Player : public Component {
public:
	void Initialize() override;
	void Update() override;
    void Update(float deltaTime);
	void Draw() override;
	void SetDeltaTime(float deltaTime) { deltaTime_ = deltaTime; }

    void UpdateLockOn(const std::vector<Enemy*>& enemies);
	// カメラと敵の更新後に呼び、ロックオン照準を最新の画面位置へ合わせる。
	void UpdateReticle();
    // 削除される敵のポインタを受け取り、もし自分のターゲットなら破棄する
    void RemoveBulletTarget(const Enemy* enemy);

    void SetRotate(const Vector3& rotate) { baseRot = rotate; }
    void SetTranslate(const Vector3& translate) { basePos = translate; }
    void SetMoveEnabled(bool isMoveEnabled) { isMoveEnabled_ = isMoveEnabled; }
	void ResetRailOffset();
    Vector3 GetRotate() const { return rotate_; }
    Vector3 GetTranslate() const { return translate_; }
    bool IsHit() const { return isHit; }
	bool IsDeath() const { return currentState == Death; }

    const std::list<PlayerBullet*>& GetBullets() const { return bullets_; }

    void OnCollision(int damage);

    // OBBを取得
    OBB GetOBB();

private:
    enum State {
        Normal,
        Death
    };
    State currentState = Normal;

	Vector3 translate_ = { 0.0f, 0.0f, 0.0f };
	Vector3 rotate_ = { 0.0f, 0.0f, 0.0f };
	Vector3 scale_ = { 3.0f, 3.0f, 3.0f };

    // 操作入力値
    PlayerInput playerInput{};

	Vector3 basePos = { 0.0f, 0.0f, 0.0f };
	Vector3 baseRot = { 0.0f, 0.0f, 0.0f };

    // 体力
    int kHpMax_ = 30000;
	int hp_ = kHpMax_;


    // --- パラメーター設定 ---
    float maxRollAngle = 0.5f; // 最大ロール角
    float maxPitchAngle = 0.5f; // 最大ピッチ角
    float maxYawAngle = 0.5f; // 最大ヨー角

    // カメラの傾き反映比率 (コクピットの傾きの何%をカメラに伝えるか)
    float cameraTiltRatio = 0.35f;

    // G力表現によるカメラのローカル位置ズレ（X: 左右, Y: 上下）
    Vector3 maxGForceOffset = { 1.4f, 0.3f, 0.0f };

    // 補間スピード (値が大きいほどクイックに追従)
    float rotationSpeed = 2.0f;
    float positionSpeed = 5.0f;

    // --- 現在の内部状態 ---
    float currentPitch = 0.0f;
    float currentRoll = 0.0f;
    float currentYaw = 0.0f;
    Vector3 currentLocalOffset = { 0.0f, 0.0f, 0.0f };

    // 回転の慣性用パラメーター
    Vector3 angularVelocity = { 0.0f, 0.0f, 0.0f }; // 現在の回転スピード(X:Pitch, Y:Yaw, Z:Roll)
    float rotAccel = 5.0f;                          // 回転の加速度（入力時の動き出しの重さ）
    float rotFriction = 10.0f;                       // 回転の摩擦・ブレーキ（滑りやすさ）

    // ▼▼▼ 追加：画面内のローカル移動（慣性）パラメーター ▼▼▼
    Vector3 playerPositionOffset = { 0.0f, 0.0f, 0.0f }; // レールからの相対位置
	Vector2 velocity = { 0.0f, 0.0f };                   // 現在の移動速度
	// 発射時に弾へ渡す、前フレームにおける自機のワールド移動量。
	Vector3 launchVelocity_ = { 0.0f, 0.0f, 0.0f };
    float moveSpeed = 15.0f;                             // 最大速度
    float inertiaSpeed = 10.0f;                           // 慣性の強さ（値が小さいほど氷の上のように滑る）
    float moveLimitX = 0.0f;                            // 左右の移動限界
    float moveLimitY = 0.0f;                            // 上下の移動限界
    float cameraFollowRatio = 0.3f;                      // カメラが機体の移動にどれだけ追従するか (0.0=追従なし, 1.0=完全追従)

    // 弾
	std::list<std::unique_ptr<GameObject>> bulletObjects_;
	std::list<PlayerBullet*> bullets_;
    const float kBulletCoolTime = 0.01f; // 弾の発射間隔
	float bulletCoolTime = kBulletCoolTime;
    bool isNextNormalRight = true; // 通常弾の左右切り替えフラグ

    // レティクル
    GameObject* reticleObject[3]{};
    SpriteRendererComponent* reticleSprite[3]{};
	// UIスプライトはワールドTransformではなくRectTransformを参照する。
    RectTransformComponent* reticleTransform[3]{};
	Vector3 reticlePosition = { 960.0f, 540.0f };
    Vector3 reticleSize = { 700.0f, 700.0f };
    Vector3 reticleRotation[3] = { { 0.0f },{ 0.0f }, {0.0f} };
	float reticleRotationMultiplier[3] = { 5.0f, 1.0f, 3.0f }; // レティクルの回転角度に対する倍率

    // 目盛り
    GameObject* scaleObject[3]{};
    SpriteRendererComponent* scaleSprite[3]{};
	Vector2 scaleUVOffset[3] = { { 0.0f, 0.0f },{ 0.0f, 0.0f },{ 0.0f, 0.0f } };
    
    // 矢印
    Enemy* indicatorTarget = nullptr;
    GameObject* arrowObject = nullptr;
    RectTransformComponent* arrowTransform = nullptr;

    // コックピット
    GameObject* cockpitObject = nullptr;
    TransformComponent* cockpitModel = nullptr;
    Vector3 cockpitTranslate_ = { 0.0f, 0.0f, 0.0f };
    Vector3 cockpitRotate_ = { 0.0f, 0.0f, 0.0f };
    Vector3 cockpitLocalOffset_ = { 0.0f, 0.0f, 0.0f };
    Vector3 cockpitLocalRotate_ = { 0.0f, 0.0f, 0.0f };
    float cockpitPosFollowSpeed_ = 10.0f; // 位置の追従速度（小さいほど遅れる）
    float cockpitRotFollowSpeed_ = 8.0f;  // 回転の追従速度（小さいほど遅れる）

    // 当たったか
    bool isHit = false;
    float hitTimer_ = 0.0f;

    // ロックオン
    Enemy* lockedTarget = nullptr;
	float lockOnRange = 300.0f; // ロックオン可能距離
	// ロックオン可能範囲の定義（画面中央からのピクセル距離）
    float lockOnAreaX = 300.0f;
    float lockOnAreaY = 300.0f;

    // 6連射ミサイル制御用パラメータ
    Enemy* previousLockedTarget = nullptr; // 前フレームのターゲット保持用
    float lockOnTimer = 0.0f;              // ロックオン継続時間
    float requiredLockOnTime = 2.0f;       // ミサイル発射に必要なロックオン時間（秒）
    int remainingMissiles = 0;       // 残りの発射可能数
    float missileBurstTimer = 0.0f;  // 次のミサイル発射までのタイマー
    float missileInterval = 0.3f;   // ミサイル同士の発射間隔（秒）
	bool isNextRight = true;         // 次に撃つ位置（true: 右肩, false: 左肩）
	Enemy* burstTarget = nullptr;    // 連射対象の敵ポインタ
	float deltaTime_ = 1.0f / 60.0f;

    // 操作不可
	bool isMoveEnabled_ = true;

    // マウス感度
    const float sensitivity = 0.1f;

    // 移動
    void Move();
    // 通常時更新
	void UpdateNormal(float deltaTime);
	// 死亡時更新
	void UpdateDeath(float deltaTime);

};

