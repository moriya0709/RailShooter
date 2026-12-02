#pragma once
#include <memory>

#include "EnemyBullet.h"
#include "Calc.h"
#include "TrailEffect.h"

class MachineGunBullet : public EnemyBullet {
public:
	// Update() が 1 フレームを 60 FPS 換算で処理するため、実効弾速は毎秒 180 ユニット。
	// 発射側の先読み計算もこの値を使い、弾速と照準予測がずれないようにする。
	static constexpr float kSpeedPerSecond = 180.0f;

	void Initialize(Vector3 position, Vector3 playerPosition) override;
	void Update() override;

	// ダメージ量を取得
	int GetDamage() const override { return damage; }

	// OBBを取得
	OBB GetOBB() override;

private:
	Transform transform{
		{ 1.0f, 1.0f, 1.0f }, // scale
		{ 0.0f, 0.0f, 0.0f }, // rotate
		{ 0.0f, 0.0f, 0.0f }  // translate
	};

	float width = 0.1f; // 弾の幅
	float trailMaxLifeTime = 0.1f; // トレイルの寿命
	Vector3 velocity = { 0.0f, 0.0f, 10.0f }; // 弾の速度
	float speed = kSpeedPerSecond / 60.0f; // 弾の移動速度（60 FPS 換算）
	float deathTimer = 0.0f; // 消滅までの時間
	static constexpr float kLifeTime = 5.0f; // 弾の寿命（秒）
	int damage = 1; // 弾のダメージ量

	std::shared_ptr<TrailEffect> trailEffect;
};

