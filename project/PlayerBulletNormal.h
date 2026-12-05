#pragma once
#include <memory>
#include <random>
#include <cmath>

#include "PlayerBullet.h"
#include "TrailEffect.h"
#include "Calc.h"

class Enemy;

class PlayerBulletNormal : public PlayerBullet {
public:
	// 未ロックオン時（カメラ正面へ発射）
	void Initialize(const Vector3& position, const Vector3& inheritedVelocity);
	// ロックオン時（先読み座標へ発射）
	void Initialize(const Vector3& position, const Vector3& targetPosition, const Vector3& inheritedVelocity);
	void Update() override;

	Vector3 GetTranslate() const override { return transform.translate; }
	void SetInheritedVelocity(const Vector3& inheritedVelocity) override { inheritedVelocity_ = inheritedVelocity; }
	Vector3 GetPreviousTranslate() const override { return previousTranslate_; }
	// 拡散角度の設定
	void SetSpreadAngle(float angleDeg) { spreadAngleDeg_ = angleDeg; }

	// OBBを取得
	OBB GetOBB() override;

	// ダメージ量を取得
	int GetDamage() const override { return damage; }
	// 弾の速度（1秒あたりの移動距離）を取得
	float GetSpeedperSecond() const { return speed * 60.0f; }

private:
	// 共通の初期化処理（進行方向を受け取って拡散・速度・トレイルを設定）
	void InitializeWithDirection(const Vector3& position, const Vector3& forward, const Vector3& inheritedVelocity);

	Transform transform = {
	{0.0f, 0.0f, 0.0f }, // translate
	{ 0.0f, 0.0f, 0.0f }, // rotate
	{ 1.0f, 1.0f, 1.0f }  // scale
	};
	Vector3 previousTranslate_ = { 0.0f, 0.0f, 0.0f };
	float width = 0.1f; // 弾の幅
	float trailMaxLifeTime = 0.1f; // トレイルの寿命
	Vector3 velocity = { 0.0f, 0.0f, 30.0f }; // 弾の速度
	Vector3 projectileVelocity_ = { 0.0f, 0.0f, 0.5f };
	Vector3 inheritedVelocity_ = { 0.0f, 0.0f, 0.0f };
	float speed = 3.0f; // 弾の移動速度
	float deathTimer = 0.0f; // 消滅までの時間
	static constexpr float kLifeTime = 5.0f; // 弾の寿命（秒）
	int damage = 1; // 弾のダメージ量
	float spreadAngleDeg_ = 1.0f; // 拡散角度

	std::shared_ptr<TrailEffect> trailEffect;
};

