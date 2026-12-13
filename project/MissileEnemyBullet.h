#pragma once
#include <memory>

#include "EnemyBullet.h"
#include "Calc.h"
#include "GameObject.h"
#include "LevelObjectFactory.h"

class MissileEnemyBullet : public EnemyBullet {
public:
	void Initialize(Vector3 position, Vector3 playerPosition) override;
	void Update() override;

	int GetDamage() const override { return damage; }
	OBB GetOBB() override;
	// 目標位置は更新するが、一度切れた誘導は再開しない。
	void SetTargetPosition(const Vector3& targetPos) { targetPosition_ = targetPos; }

	// 発射時の放射方向（正規化済みベクトル）を設定
	void SetInitialDirection(const Vector3& direction);

	// 座標を取得
	Vector3 GetTranslate() const { return transform.translate; }
	// 速度を取得
	Vector3 GetVelocity() const { return velocity; }

	// 発射直後に外側へ広がる時間（秒）
	void SetHomingDelay(float delay) { homingDelay_ = delay; }
	// 誘導弾かどうかを設定
	void SetHoming(bool isHoming) { isHoming_ = isHoming; }

private:
	Transform transform{
		{ 1.0f, 1.0f, 1.0f }, // scale
		{ 0.0f, 0.0f, 0.0f }, // rotate
		{ 0.0f, 0.0f, 0.0f }  // translate
	};
	ObjectTemplate bulletTemplate_;
	std::unique_ptr<GameObject> bulletObject_;

	Vector3 velocity = { 0.0f, 0.0f, 10.0f };
	Vector3 projectileVelocity_ = { 0.0f, 0.0f, 0.5f };
	float speed = 3.0f;                     // 弾の移動速度
	float deathTimer = 0.0f;                 // 経過時間（寿命管理兼用）
	static constexpr float kLifeTime = 10.0f; // 弾の寿命（秒）
	int damage = 10;
	
	Vector3 targetPosition_ = { 0.0f, 0.0f, 0.0f };
	bool isHoming_ = false;
	float homingDelay_ = 0.1f;              // 誘導開始までの拡散時間

	// ホーミング用パラメータ
	float homingPower = 0.07f;// 誘導の強さ
	float maxTurnAngle = 0.045f; // 1フレームあたりの最大旋回角（ラジアン：約2.5度）
};
