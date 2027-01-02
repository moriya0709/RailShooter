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
#include <algorithm>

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
	void SetShotEnabled(bool isShotEnabled) { isShotEnabled_ = isShotEnabled; }
	void SetMissileEnabled(bool isMissileEnabled) { isMissileEnabled_ = isMissileEnabled; }
	void SetUltEnabled(bool isUltEnabled) { isUltEnabled_ = isUltEnabled; }
	
	void ResetRailOffset();
	Vector3 GetRotate() const { return rotate_; }
	Vector3 GetTranslate() const { return translate_; }
	bool IsHit() const { return isHit; }
	bool IsDeath() const { return currentState == Death; }
	bool IsUltActive() const { return isUltActive_; }
	void SetUltActive(bool isUltActive) { isUltActive_ = isUltActive;}
	float GetUltActiveTimer() const { return ultActiveTimer_; }
	float SetUltActiveTimer(float ultActiveTimer) { ultActiveTimer_ = ultActiveTimer; }
	float GetUltActiveTimerMax() const { return ultActiveTimerMax_; }
	void  SetUltActiveTimerMax(float ultActiveTimerMax) {ultActiveTimerMax_ = ultActiveTimerMax; }
	void SetUltPoint(float value) { ultPoint = std::clamp(value, 0.0f, ultPointMax); }
	void AddUltPoint(float value) { SetUltPoint(ultPoint + value); }
	bool IsAvoidActive() const { if(avoidState_ != AvoidNone) return true; return false; }
	bool IsInvincible() const { if(avoidState_ == AvoidLeft || avoidState_ == AvoidRight) return true; return false; }
	float GetAvoidDuration() const { return avoidDuration_; }
	void SetArrowActive(bool isArrowActive) { isArrowActive_ = isArrowActive; }
	float GetLockOnTimer() const {return lockOnTimer;}
	void SetRequiredLockOnTime(float requiredLockOnTime) { requiredLockOnTime_ = requiredLockOnTime; }
	int GetHp() const { return hp_; }
	void SetHp(int hp) { hp_ = hp; }
	int GetMaxHp() const { return kHpMax_; }
	bool IsOneHand() const { return isOneHand_; };
	void SetOneHand(bool isOneHand) { isOneHand_ = isOneHand; };
	bool IsBlindfold() const { return isBlindfold_; };
	void SetBlindfold(bool isBlindfold) { isBlindfold_ = isBlindfold; };

	const std::list<PlayerBullet*>& GetBullets() const { return bullets_; }

	void OnCollision(int damage);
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

	PlayerInput playerInput{};
	PlayerInput avoidInput{};

	Vector3 basePos = { 0.0f, 0.0f, 0.0f };
	Vector3 baseRot = { 0.0f, 0.0f, 0.0f };

	// 体力
	int kHpMax_ = 100;
	int hp_ = kHpMax_;

	// --- パラメーター設定 ---
	float maxRollAngle = 0.5f;
	float maxPitchAngle = 0.5f;
	float maxYawAngle = 0.5f;

	// G力表現によるカメラのローカル位置ズレ（X: 左右, Y: 上下）
	Vector3 maxGForceOffset = { 1.4f, 0.3f, 0.0f };
	float positionSpeed = 5.0f;

	// --- 現在の内部状態 ---
	float currentPitch = 0.0f;
	float currentRoll = 0.0f;
	float currentYaw = 0.0f;
	Vector3 currentLocalOffset = { 0.0f, 0.0f, 0.0f };

	// 回転の慣性用パラメーター
	Vector3 angularVelocity = { 0.0f, 0.0f, 0.0f };
	float rotAccel = 5.0f;
	float rotFriction = 10.0f;

	// 画面内のローカル移動（慣性）パラメーター
	Vector3 playerPositionOffset = { 0.0f, 0.0f, 0.0f };
	Vector2 velocity = { 0.0f, 0.0f };
	Vector3 launchVelocity_ = { 0.0f, 0.0f, 0.0f };
	float moveSpeed = 15.0f;
	float inertiaSpeed = 10.0f;
	float moveLimitX = 0.0f;
	float moveLimitY = 0.0f;

	// 弾
	std::list<std::unique_ptr<GameObject>> bulletObjects_;
	std::list<PlayerBullet*> bullets_;
	const float kBulletCoolTime = 0.01f;
	float bulletCoolTime = kBulletCoolTime;
	bool isNextNormalRight = true;

	// ロックオン対象の速度計測用
	Vector3 previousLockedTargetPos_ = { 0.0f, 0.0f, 0.0f };
	Vector3 lockedTargetVelocity_ = { 0.0f, 0.0f, 0.0f };
	bool hasPreviousLockedTargetPos_ = false;

	// レティクル
	GameObject* reticleObject[3]{};
	SpriteRendererComponent* reticleSprite[3]{};
	RectTransformComponent* reticleTransform[3]{};
	Vector3 reticlePosition = { 960.0f, 540.0f, 0.0f };
	Vector3 reticleSize = { 700.0f, 700.0f, 0.0f };
	float reticleRotationMultiplier[3] = { -1.0f, -1.0f, -1.0f };
	// コックピット連動オフセット用（追加）
	Vector2 reticleCockpitRotScale_ = { 300.0f, 300.0f }; // 回転角(rad)に対する最大移動ピクセル係数
	Vector2 reticleCockpitPosScale_ = { 15.0f, 15.0f };  // G力オフセットに対する移動ピクセル係数
	float reticleParallaxMultiplier_[3] = { 0.0f, -0.5f, -1.0f }; // 各パーツの移動量倍率
	float reticleCockpitFollowSpeed_[3] = { 7.0f, 5.5f, 4.5f }; // コックピット(8.0f)より遅くして慣性遅れを出す
	float reticleRotFollowSpeed_[3] = { 7.0f, 5.5f, 4.5f };     // 回転の追従速度
	Vector2 currentCockpitReticleOffset_[3]{};
	float currentReticleRotation_[3]{};                         // 現在のレティクル回転角
	Vector2 currentLockOffset_ = { 0.0f, 0.0f };

	// 赤ロックオン演出用
	GameObject* lockOnObject_ = nullptr;
	RectTransformComponent* lockOnTransform_ = nullptr;
	EasingComponent* lockOnEasing_ = nullptr;

	// 目盛り
	GameObject* scaleObject[3]{};
	SpriteRendererComponent* scaleSprite[3]{};

	// 矢印
	Enemy* indicatorTarget = nullptr;
	GameObject* arrowObject = nullptr;
	RectTransformComponent* arrowTransform = nullptr;
	bool isArrowActive_ = true;

	// コックピット
	GameObject* cockpitObject = nullptr;
	TransformComponent* cockpitModel = nullptr;
	Vector3 cockpitLocalRotate_ = { 0.0f, 0.0f, 0.0f };
	float cockpitRotFollowSpeed_ = 8.0f;

	// 被弾
	bool isHit = false;
	float hitTimer_ = 0.0f;

	// ロックオン
	Enemy* lockedTarget = nullptr;
	float lockOnRange = 300.0f;
	float lockOnAreaX = 300.0f;
	float lockOnAreaY = 300.0f;
	float lockOnGaugeSpeed = 0.7f; // 1秒あたりに減る割合

	// 6連射ミサイル制御用
	Enemy* previousLockedTarget = nullptr;
	float lockOnTimer = 0.0f; // ロックオン時間の計測
	float requiredLockOnTime_ = 2.0f; // ロックオンに必要な時間（秒）
	int remainingMissiles = 0;
	float missileBurstTimer = 0.0f;
	float missileInterval = 0.3f;
	bool isNextRight = true;
	Enemy* burstTarget = nullptr;
	float deltaTime_ = 1.0f / 60.0f;

	// 操作
	bool isMoveEnabled_ = true; // 操作入力を受け付けるかどうか
	bool isShotEnabled_ = true; // 通常射撃入力を受け付けるか
	bool isMissileEnabled_ = true; // ミサイル入力を受け付けるか
	bool isUltEnabled_ = true; // リミッター解除を受け付けるか


	float MouseSensitivity = 0.1f; // マウス感度
	float PadSensitivity = 2.0f; // ゲームパッド感度
	bool isOneHand_ = false; // 片手モード
	bool isBlindfold_ = false; // 目隠しモード


	// 強化状態
	float ultPoint = 100.0f;
	const float ultPointMax = 100.0f;
	bool isUltActive_ = false;
	float ultActiveTimerMax_ = 10.0f;
	float ultActiveTimer_ = ultActiveTimerMax_;

	// ゲージ
	float hpGauge_ = 1.0f;
	float hpDamage_ = 1.0f;
	float ultGauge_ = 1.0f;
	const float hpGaugeSpeed = 0.3f; // 1秒あたりに減る割合
	const float ultGaugeSpeed = 0.1f; // 1秒あたりに減る割合
	float lockOnRatio = 0.0f;

	float ultMaxEmiisive_ = 0.0f;

	// --- エイムアシスト用パラメーター ---
	float aimAssistStrength = 0.25f; // 追従する度合い (0.0f: なし ～ 1.0f: 完全にターゲットを向く)
	float aimAssistSpeed = 8.0f;     // ターゲットへ引き寄せる滑らかさ（追従速度）
	float assistPitch_ = 0.0f;
	float assistYaw_ = 0.0f;

	// 回避
	enum AvoidState {
		AvoidNone,
		AvoidLeft,
		AvoidRight,
		AvoidReturning,
	};
	AvoidState avoidState_ = AvoidNone;
	float avoidTimer_ = 0.0f;
	float avoidRollTimer_ = 0.0f;      // 回避開始〜復帰完了まで通しで進むタイマー
	float avoidDuration_ = 0.45f;      // 往路（飛び出し）にかかる時間（秒）
	float avoidRollDuration_ = 1.0f;   // 1回転にかかる合計時間（秒）
	float avoidDistance_ = 6.0f;       // 1回の回避で移動する距離
	float maxAvoidOffsetX_ = 10.0f;    // ベース座標からの最大移動制限
	float avoidReturnSpeed_ = 4.0f;    // 回避後にベース座標へ戻る速さ
	float avoidStartX_ = 0.0f;         // 回避開始時のXオフセット
	float avoidTargetX_ = 0.0f;        // 回避目標のXオフセット

	// 回避ロール用
	float avoidRollAmount_ = 6.2831853f; // 1回転（2πラジアン）
	float avoidRollOffset_ = 0.0f;       // 現在の回避ロール角
	float avoidStartRoll_ = 0.0f;        // 回避開始時のロール角
	float avoidTargetRoll_ = 0.0f;       // 回避目標のロール角

	void Move();
	void UpdateNormal(float deltaTime);
	void UpdateDeath(float deltaTime);
	Vector3 CalculateLeadTargetPosition(const Vector3& muzzlePos, float bulletSpeed) const;
};