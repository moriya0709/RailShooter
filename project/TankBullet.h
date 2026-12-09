#pragma once
#include <memory>

#include "EnemyBullet.h"
#include "Calc.h"
#include "TrailEffect.h"

class TankBullet : public EnemyBullet {
public:
	// 60 FPS 換算の移動速度を、先読み計算と共有する。
	static constexpr float kSpeedPerSecond = 600.0f;
	void Initialize(Vector3 position, Vector3 playerPosition) override;
	void Update() override;

	// ダメージ量を取得
	int GetDamage() const override { return damage; }

	// OBBを取得
	OBB GetOBB() override;

private:
	Transform transform{
		{ 2.0f, 2.0f, 20.0f }, // scale
		{ 0.0f, 0.0f, 0.0f }, // rotate
		{ 0.0f, 0.0f, 0.0f }  // translate
	};

	float width = 5.0f; // 弾の幅
	float trailMaxLifeTime = 2.0f; // トレイルの寿命
	Vector3 velocity = { 0.0f, 0.0f, 10.0f }; // 弾の速度
	float speed = kSpeedPerSecond / 60.0f; // 弾の移動速度（60 FPS 換算）
	float deathTimer = 0.0f; // 消滅までの時間
	static constexpr float kLifeTime = 5.0f; // 弾の寿命（秒）
	int damage = 10; // 弾のダメージ量

	std::shared_ptr<TrailEffect> trailEffect;
};

