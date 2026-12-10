#include "PlayerBulletNormal.h"
#include "Camera.h"
#include "CameraManager.h"
#include "TrailEffectManager.h"
#include "GameObject.h"
#include "TransformComponent.h"
#include "ModelRendererComponent.h"
#include <string>
#include <Windows.h>

void PlayerBulletNormal::Initialize(const Vector3& position, const Vector3& inheritedVelocity) {
	// アクティブカメラの前方向(Z軸)を抽出
	Camera* camera = CameraManager::GetInstance()->GetActiveCamera();
	Matrix4x4 cameraWorld = camera->GetWorldMatrix();
	Vector3 forward = {
		cameraWorld.m[2][0],
		cameraWorld.m[2][1],
		cameraWorld.m[2][2]
	};

	InitializeWithDirection(position, forward, inheritedVelocity);
}

void PlayerBulletNormal::Initialize(const Vector3& position, const Vector3& targetPosition, const Vector3& inheritedVelocity) {
	Vector3 forward = targetPosition - position;
	InitializeWithDirection(position, forward, inheritedVelocity);
}

void PlayerBulletNormal::InitializeWithDirection(const Vector3& position, const Vector3& forward, const Vector3& inheritedVelocity) {
	transform.translate = position;
	previousTranslate_ = position;
	if (GetGameObject()) {
		GetGameObject()->GetTransformComponent()->SetTransform(transform);
	}
	inheritedVelocity_ = inheritedVelocity;

	// 正規化して拡散を適用してから速度を掛ける
	const float forwardLength = std::sqrt(forward.x * forward.x + forward.y * forward.y + forward.z * forward.z);
	if (forwardLength > 0.001f) {
		Vector3 dir = {
			forward.x / forwardLength,
			forward.y / forwardLength,
			forward.z / forwardLength
		};

		if (spreadAngleDeg_ > 0.0f) {
			static std::mt19937 rng{ std::random_device{}() };
			std::uniform_real_distribution<float> distAngle(0.0f, 2.0f * 3.14159265f);
			std::uniform_real_distribution<float> distRadius(0.0f, 1.0f);

			Vector3 worldUp = (std::abs(dir.y) < 0.99f) ? Vector3{ 0.0f, 1.0f, 0.0f } : Vector3{ 1.0f, 0.0f, 0.0f };
			Vector3 right = {
				worldUp.y * dir.z - worldUp.z * dir.y,
				worldUp.z * dir.x - worldUp.x * dir.z,
				worldUp.x * dir.y - worldUp.y * dir.x
			};
			const float rightLen = std::sqrt(right.x * right.x + right.y * right.y + right.z * right.z);
			if (rightLen > 0.001f) {
				right.x /= rightLen;
				right.y /= rightLen;
				right.z /= rightLen;
			}

			Vector3 up = {
				dir.y * right.z - dir.z * right.y,
				dir.z * right.x - dir.x * right.z,
				dir.x * right.y - dir.y * right.x
			};

			const float spreadRad = spreadAngleDeg_ * (3.14159265f / 180.0f);
			const float maxRadius = std::tan(spreadRad);
			const float theta = distAngle(rng);
			const float r = maxRadius * std::sqrt(distRadius(rng));

			dir.x += (right.x * std::cos(theta) + up.x * std::sin(theta)) * r;
			dir.y += (right.y * std::cos(theta) + up.y * std::sin(theta)) * r;
			dir.z += (right.z * std::cos(theta) + up.z * std::sin(theta)) * r;

			const float dirLen = std::sqrt(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);
			if (dirLen > 0.001f) {
				dir.x /= dirLen;
				dir.y /= dirLen;
				dir.z /= dirLen;
			}
		}

		projectileVelocity_.x = dir.x * speed;
		projectileVelocity_.y = dir.y * speed;
		projectileVelocity_.z = dir.z * speed;
	}

	// オブジェクトを生成
	std::string templateError;
	if (!bulletTemplate_.Load("Player_NormalBullet", &templateError)) {
		OutputDebugStringA(("Player_NormalBullet template: " + templateError + "\n").c_str());
	}
	bulletObject_ = bulletTemplate_.Instantiate("PlayerNormalBullet");
}

void PlayerBulletNormal::Update() {
	const float frameScale = GetDeltaTime() * 60.0f;
	if (frameScale <= 0.0f) {
		return;
	}

	previousTranslate_ = transform.translate;
	deathTimer += GetDeltaTime();
	if (deathTimer >= kLifeTime) {
		SetDead(true);
	}

	const Vector3 velocity = {
		projectileVelocity_.x + inheritedVelocity_.x,
		projectileVelocity_.y + inheritedVelocity_.y,
		projectileVelocity_.z + inheritedVelocity_.z
	};

	transform.translate.x += velocity.x * frameScale;
	transform.translate.y += velocity.y * frameScale;
	transform.translate.z += velocity.z * frameScale;
	if (GetGameObject()) {
		GetGameObject()->GetTransformComponent()->SetTransform(transform);
	}

	auto* bulletTransform = bulletObject_->GetComponent<TransformComponent>();
	if (bulletTransform) {
		bulletTransform->SetTransform(transform);
	}
	bulletObject_->Update();
}

void PlayerBulletNormal::Draw() {
	auto* bulletRender = bulletObject_->GetComponent<ModelRendererComponent>();
	if (bulletRender) {
		bulletRender->Draw();
	}
}

OBB PlayerBulletNormal::GetOBB() {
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