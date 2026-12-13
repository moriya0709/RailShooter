#include "MissileEnemyBullet.h"
#include <cmath>
#include <algorithm>
#include "TrailEffectManager.h"
#include "GameObject.h"

void MissileEnemyBullet::Initialize(Vector3 position, Vector3 playerPosition) {
	transform.translate = position;
	targetPosition_ = playerPosition;
	isHoming_ = true;

	if (GetGameObject()) {
		GetGameObject()->GetTransformComponent()->SetTransform(transform);
	}

	// デフォルトの初期方向（SetInitialDirection で上書き可能）
	Vector3 direction = {
		playerPosition.x - position.x,
		playerPosition.y - position.y,
		playerPosition.z - position.z
	};
	SetInitialDirection(direction);

	std::string templateError;
	if (!bulletTemplate_.Load("MissileEnemy_Bullet", &templateError)) {
		OutputDebugStringA(("MissileEnemy_Bullet template: " + templateError + "\n").c_str());
	}
	bulletObject_ = bulletTemplate_.Instantiate("MissileEnemy_Bullet");
}

void MissileEnemyBullet::SetInitialDirection(const Vector3& direction) {
	Vector3 normDir = Normalize(direction);
	projectileVelocity_.x = normDir.x * speed;
	projectileVelocity_.y = normDir.y * speed;
	projectileVelocity_.z = normDir.z * speed;
	velocity = projectileVelocity_;
}

void MissileEnemyBullet::Update() {
	const float deltaTime = GetDeltaTime();
	const float frameScale = deltaTime * 60.0f;
	if (frameScale <= 0.0f) {
		return;
	}

	deathTimer += deltaTime;
	if (deathTimer >= kLifeTime) {
		SetDead(true);
		return;
	}


	// 1. 拡散時間（homingDelay_）経過後にプレイヤーへホーミング開始
	if (isHoming_ && deathTimer >= homingDelay_) {
		Vector3 dir = {
			targetPosition_.x - transform.translate.x,
			targetPosition_.y - transform.translate.y,
			targetPosition_.z - transform.translate.z
		};
		float length = std::sqrt(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);

		if (length > 0.001f) {
			dir.x /= length;
			dir.y /= length;
			dir.z /= length;

			Vector3 currentDir = {
				projectileVelocity_.x / speed,
				projectileVelocity_.y / speed,
				projectileVelocity_.z / speed
			};

			// 現在の向きと目標方向の角度を算出
			float dot = std::clamp(
				currentDir.x * dir.x + currentDir.y * dir.y + currentDir.z * dir.z, -1.0f, 1.0f);
			float angle = std::acos(dot);

			if (angle > 0.0001f) {
				// 1フレームで曲がれる最大角度までに制限する
				float turnLimit = maxTurnAngle * frameScale;
				float t = (std::min)(1.0f, turnLimit / angle);

				Vector3 newDir;
				if (dot < -0.999f) {
					// 完全に真逆（180度）のときは横方向へわずかに軸をずらす
					newDir = { currentDir.x + 0.05f, currentDir.y + 0.05f, currentDir.z };
				} else {
					// 球面線形補間（Slerp）で一定の角速度で滑らかに曲げる
					float sinAngle = std::sin(angle);
					float w1 = std::sin((1.0f - t) * angle) / sinAngle;
					float w2 = std::sin(t * angle) / sinAngle;
					newDir = {
						currentDir.x * w1 + dir.x * w2,
						currentDir.y * w1 + dir.y * w2,
						currentDir.z * w1 + dir.z * w2
					};
				}

				float newLen = std::sqrt(newDir.x * newDir.x + newDir.y * newDir.y + newDir.z * newDir.z);
				if (newLen > 0.001f) {
					projectileVelocity_.x = (newDir.x / newLen) * speed;
					projectileVelocity_.y = (newDir.y / newLen) * speed;
					projectileVelocity_.z = (newDir.z / newLen) * speed;
				}
			}
		}
	}
	velocity = projectileVelocity_;

	// 2. 弾を速度に従って移動
	transform.translate.x += velocity.x * frameScale;
	transform.translate.y += velocity.y * frameScale;
	transform.translate.z += velocity.z * frameScale;

	if (GetGameObject()) {
		GetGameObject()->GetTransformComponent()->SetTransform(transform);
	}

	if (bulletObject_) {
		auto* bulletTransform = bulletObject_->GetComponent<TransformComponent>();
		if (bulletTransform) {
			bulletTransform->SetTransform(transform);
		}
		bulletObject_->Update();
	}
}

OBB MissileEnemyBullet::GetOBB() {
	OBB obb;
	obb.center = transform.translate;
	obb.halfExtents = {
		transform.scale.x * 0.5f,
		transform.scale.y * 0.5f,
		transform.scale.z * 0.5f
	};

	Matrix4x4 rotMat = MakeRotateMatrix(transform.rotate);
	obb.axes[0] = { rotMat.m[0][0], rotMat.m[0][1], rotMat.m[0][2] };
	obb.axes[1] = { rotMat.m[1][0], rotMat.m[1][1], rotMat.m[1][2] };
	obb.axes[2] = { rotMat.m[2][0], rotMat.m[2][1], rotMat.m[2][2] };

	return obb;
}
