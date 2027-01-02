#include "Player.h"
#include "Input.h"
#include "KeyConfig.h"
#include "PlayerBulletNormal.h"
#include "PlayerBulletMissile.h"
#include "PostEffect.h"
#include "Enemy.h"
#include "Camera.h"
#include "CameraManager.h"
#include "ParticleComponent.h"

void Player::Initialize() {
	// レティクル
	reticleObject[0] = GameObject::FindByName("reticle_1");
	reticleObject[1] = GameObject::FindByName("reticle_2");
	reticleObject[2] = GameObject::FindByName("reticle_3");

	for (int index = 0; index < 3; ++index) {
		if (!reticleObject[index]) {
			OutputDebugStringA("Player: reticle object is missing from the level.\n");
			continue;
		}
		reticleSprite[index] = reticleObject[index]->GetComponent<SpriteRendererComponent>();
		reticleTransform[index] = reticleObject[index]->GetComponent<RectTransformComponent>();
	}

	// 赤ロックオン用レティクル
	lockOnObject_ = GameObject::FindByName("RockOn_Reticle");
	if (lockOnObject_) {
		lockOnTransform_ = lockOnObject_->GetComponent<RectTransformComponent>();
		lockOnEasing_ = lockOnObject_->GetComponent<EasingComponent>();
	}

	// 目盛り
	scaleObject[0] = GameObject::FindByName("scale_1");
	scaleObject[1] = GameObject::FindByName("scale_2");
	scaleObject[2] = GameObject::FindByName("scale_3");

	for (int index = 0; index < 3; ++index) {
		if (!scaleObject[index]) {
			OutputDebugStringA("Player: scale object is missing from the level.\n");
			continue;
		}
		scaleSprite[index] = scaleObject[index]->GetComponent<SpriteRendererComponent>();
	}

	// 矢印
	arrowObject = GameObject::FindByName("arrow");
	if (arrowObject) {
		arrowTransform = arrowObject->GetComponent<RectTransformComponent>();
	}

	// コックピット
	cockpitObject = GameObject::FindByName("cockpit");
	if (cockpitObject) {
		cockpitModel = cockpitObject->GetComponent<TransformComponent>();
	}

	currentState = Normal;
	hp_ = kHpMax_;

	if (isOneHand_) {
		KeyConfig::GetInstance()->OneHandResetDefault();
	} else {
		KeyConfig::GetInstance()->ResetDefault();
	}
}

void Player::Update() {
	Update(deltaTime_);
}

void Player::Update(float deltaTime) {
	switch (currentState) {
	case Player::Normal:
	UpdateNormal(deltaTime);
	break;
	case Player::Death:
	UpdateDeath(deltaTime);
	break;
	}
}

void Player::ResetRailOffset() {
	playerInput = {};
	currentPitch = 0.0f;
	currentYaw = 0.0f;
	currentRoll = 0.0f;
	assistPitch_ = 0.0f;
	assistYaw_ = 0.0f;
	angularVelocity = {};
	currentLocalOffset = {};
	playerPositionOffset = {};
	velocity = {};
	launchVelocity_ = {};
	avoidState_ = AvoidNone;
	avoidTimer_ = 0.0f;
	avoidStartX_ = 0.0f;
	avoidTargetX_ = 0.0f;
	avoidRollOffset_ = 0.0f;
	avoidStartRoll_ = 0.0f;
	avoidTargetRoll_ = 0.0f;
	avoidRollTimer_ = 0.0f;
	cockpitLocalRotate_ = {};
	currentLockOffset_ = {};
	for (int i = 0; i < 3; ++i) {
		currentCockpitReticleOffset_[i] = {};
	}
	cockpitLocalRotate_ = {};
	currentLockOffset_ = {};
	for (int i = 0; i < 3; ++i) {
		currentCockpitReticleOffset_[i] = {};
		currentReticleRotation_[i] = baseRot.z * reticleRotationMultiplier[i];
	}

	translate_ = basePos;
	rotate_ = baseRot;
	if (GetGameObject()) {
		GetGameObject()->GetTransformComponent()->SetTranslate(translate_);
		GetGameObject()->GetTransformComponent()->SetRotate(rotate_);
	}
}

void Player::Draw() {}

void Player::UpdateReticle() {
	Camera* camera = CameraManager::GetInstance()->GetActiveCamera();
	const Matrix4x4 viewProjMat = Multiply(
		camera->GetViewMatrix(),
		camera->GetProjectionMatrix()
	);

	// 目盛りスクロール
	if (scaleSprite[0]) scaleSprite[0]->SetUVOffset({ rotate_.y, 0.0f });
	if (scaleSprite[1]) scaleSprite[1]->SetUVOffset({ rotate_.x, 0.0f });
	if (scaleSprite[2]) scaleSprite[2]->SetUVOffset({ rotate_.x, 0.0f });

	// --- コックピットの傾き・G力ズレに応じた目標オフセット ---
	const Vector2 targetCockpitOffset = {
		cockpitLocalRotate_.y * reticleCockpitRotScale_.x - currentLocalOffset.x * reticleCockpitPosScale_.x,
		cockpitLocalRotate_.x * reticleCockpitRotScale_.y + currentLocalOffset.y * reticleCockpitPosScale_.y
	};

	// コックピットの慣性に合わせて各レティクルを遅れて追従させる
	for (int i = 0; i < 3; ++i) {
		const float followT = 1.0f - std::exp(-reticleCockpitFollowSpeed_[i] * deltaTime_);
		const Vector2 layerTarget = {
			targetCockpitOffset.x * reticleParallaxMultiplier_[i],
			targetCockpitOffset.y * reticleParallaxMultiplier_[i]
		};
		currentCockpitReticleOffset_[i].x = Lerp(currentCockpitReticleOffset_[i].x, layerTarget.x, followT);
		currentCockpitReticleOffset_[i].y = Lerp(currentCockpitReticleOffset_[i].y, layerTarget.y, followT);
	}

	// 追従レティクル（2）の基準座標
	const Vector2 baseReticlePos = {
		960.0f + currentCockpitReticleOffset_[2].x,
		540.0f + currentCockpitReticleOffset_[2].y
	};

	const bool isLockedOn = (lockOnTimer >= requiredLockOnTime_ && lockedTarget != nullptr);

	// 基準位置（baseReticlePos）からのロックオン移動差分
	Vector2 targetLockOffset = { 0.0f, 0.0f };
	Vector3 targetReticleSize = { 700.0f, 700.0f, 0.0f };

	// ※白ロック中も敵へ飛ばす場合は isLockedOn を (lockedTarget != nullptr) に変更
	if (lockedTarget && !lockedTarget->IsDead()) {
		const Vector3 targetPos = lockedTarget->GetTransform().translate;
		const float clipX = targetPos.x * viewProjMat.m[0][0] + targetPos.y * viewProjMat.m[1][0] + targetPos.z * viewProjMat.m[2][0] + viewProjMat.m[3][0];
		const float clipY = targetPos.x * viewProjMat.m[0][1] + targetPos.y * viewProjMat.m[1][1] + targetPos.z * viewProjMat.m[2][1] + viewProjMat.m[3][1];
		const float clipW = targetPos.x * viewProjMat.m[0][3] + targetPos.y * viewProjMat.m[1][3] + targetPos.z * viewProjMat.m[2][3] + viewProjMat.m[3][3];

		if (clipW > 0.0f) {
			const float ndcX = clipX / clipW;
			const float ndcY = clipY / clipW;

			const float enemyScreenX = (ndcX + 1.0f) * 0.5f * 1920.0f;
			const float enemyScreenY = (1.0f - ndcY) * 0.5f * 1080.0f;

			targetLockOffset = {
				enemyScreenX - baseReticlePos.x,
				enemyScreenY - baseReticlePos.y
			};
			targetReticleSize = { 150.0f, 150.0f, 0.0f };
		}
	}

	const float reticleSpeed = 15.0f;
	const float reticleT = 1.0f - std::exp(-reticleSpeed * deltaTime_);
	currentLockOffset_.x = Lerp(currentLockOffset_.x, targetLockOffset.x, reticleT);
	currentLockOffset_.y = Lerp(currentLockOffset_.y, targetLockOffset.y, reticleT);

	reticlePosition.x = baseReticlePos.x + currentLockOffset_.x;
	reticlePosition.y = baseReticlePos.y + currentLockOffset_.y;
	reticleSize.x = Lerp(reticleSize.x, targetReticleSize.x, reticleT);
	reticleSize.y = Lerp(reticleSize.y, targetReticleSize.y, reticleT);

	Vector4 reticleColor = isLockedOn
		? Vector4{ 1.0f, 0.0f, 0.0f, 1.0f }
	: Vector4{ 0.58f, 0.58f, 1.0f, 1.0f };

	// 外枠（0, 1）
	for (int i = 0; i < 2; ++i) {
		if (reticleTransform[i]) {
			reticleTransform[i]->SetPosition({
				960.0f + currentCockpitReticleOffset_[i].x,
				540.0f + currentCockpitReticleOffset_[i].y
				});
		}
	}

	// 追従レティクル（2）
	if (reticleTransform[2]) {
		constexpr Vector2 kReticle2BaseSize = { 700.0f, 700.0f };
		reticleTransform[2]->SetPosition({ reticlePosition.x, reticlePosition.y });
		reticleTransform[2]->SetScale({
			reticleSize.x / kReticle2BaseSize.x,
			reticleSize.y / kReticle2BaseSize.y,
			});
	}

	// コックピットのロール角をベースにした目標回転角
	const float cockpitRoll = baseRot.z + cockpitLocalRotate_.z;
	for (int i = 0; i < 3; ++i) {
		if (!reticleSprite[i] || !reticleTransform[i]) {
			continue;
		}
		const float rotFollowT = 1.0f - std::exp(-reticleRotFollowSpeed_[i] * deltaTime_);
		const float targetRot = cockpitRoll * reticleRotationMultiplier[i];
		currentReticleRotation_[i] = Lerp(currentReticleRotation_[i], targetRot, rotFollowT);

		reticleSprite[i]->SetColor(reticleColor);
		reticleTransform[i]->SetRotation(currentReticleRotation_[i]);
		reticleSprite[i]->Update();
	}

	// 赤ロックオン時
	if (lockOnObject_) {
		if (isLockedOn) {
			lockOnObject_->SetActive(true);
			if (lockOnTransform_ && reticleTransform[2]) {
				lockOnTransform_->SetPosition(reticleTransform[2]->GetPosition());
			}
		} else {
			lockOnObject_->SetActive(false);
			if (lockOnEasing_) {
				lockOnEasing_->Play(0);
			}
		}
	}

	// 矢印はロックオン完了前だけ、レティクル範囲外の最寄りの敵を指す
	if (!arrowObject || !arrowTransform || !isArrowActive_) {
		return;
	}

	const Vector2 center = { 960.0f, 540.0f };
	const float arrowRadius = 400.0f;

	arrowObject->SetActive(false);
	if (!isLockedOn && indicatorTarget && !indicatorTarget->IsDead()) {
		const Vector3 targetPos = indicatorTarget->GetTransform().translate;
		const float clipX = targetPos.x * viewProjMat.m[0][0] + targetPos.y * viewProjMat.m[1][0] + targetPos.z * viewProjMat.m[2][0] + viewProjMat.m[3][0];
		const float clipY = targetPos.x * viewProjMat.m[0][1] + targetPos.y * viewProjMat.m[1][1] + targetPos.z * viewProjMat.m[2][1] + viewProjMat.m[3][1];
		const float clipW = targetPos.x * viewProjMat.m[0][3] + targetPos.y * viewProjMat.m[1][3] + targetPos.z * viewProjMat.m[2][3] + viewProjMat.m[3][3];

		Vector2 direction = { clipX, -clipY };
		if (clipW < 0.0f) {
			direction.x = -direction.x;
			direction.y = -direction.y;
		}

		bool isOutsideReticle = clipW <= 0.0f;
		if (clipW > 0.0f) {
			const Vector2 screenPos = {
				(clipX / clipW + 1.0f) * 0.5f * 1920.0f,
				(1.0f - clipY / clipW) * 0.5f * 1080.0f,
			};
			isOutsideReticle =
				std::abs(screenPos.x - center.x) > lockOnAreaX ||
				std::abs(screenPos.y - center.y) > lockOnAreaY;
		}

		const float length = std::sqrt(direction.x * direction.x + direction.y * direction.y);
		if (isOutsideReticle && length > 0.001f) {
			direction.x /= length;
			direction.y /= length;

			arrowTransform->SetPosition({
				center.x + direction.x * arrowRadius,
				center.y + direction.y * arrowRadius,
				});
			arrowTransform->SetRotation(std::atan2(direction.y, direction.x));
			arrowObject->SetActive(true);
			arrowObject->Update();
		}
	}
}

void Player::UpdateLockOn(const std::vector<Enemy*>& enemies) {
	Camera* camera = CameraManager::GetInstance()->GetActiveCamera();
	Matrix4x4 viewProjMat = Multiply(camera->GetViewMatrix(), camera->GetProjectionMatrix());

	// 赤ロックオン完了状態なら、生存＆カメラ前方にいる限りターゲットを維持する
	bool isLockOnCompleted = (lockOnTimer >= requiredLockOnTime_) && (lockedTarget != nullptr);
	if (isLockOnCompleted) {
		if (!lockedTarget->IsDead()) {
			Vector3 targetPos = lockedTarget->GetTransform().translate;
			float w = targetPos.x * viewProjMat.m[0][3] + targetPos.y * viewProjMat.m[1][3] + targetPos.z * viewProjMat.m[2][3] + viewProjMat.m[3][3];
			if (w > 0.0f) {
				return;
			}
		}
		// 死亡またはカメラ後方へ行って解除されたフレームは、即座に別の敵へ切り替えない
		lockedTarget = nullptr;
		return;
	}

	// --- 以降はロックオン完了前（未ロック・白ロック計測中）の判定 ---
	lockedTarget = nullptr;
	float closestDist = lockOnRange;

	indicatorTarget = nullptr;
	float closestIndicatorDist = FLT_MAX;

	const float lockOnRadiusSq = lockOnAreaX * lockOnAreaX;

	for (Enemy* enemy : enemies) {
		if (!enemy || enemy->IsDead()) continue;

		const Vector3 targetPos = enemy->GetTransform().translate;
		const Vector3 diff = targetPos - translate_;
		const float distSq = Dot(diff, diff);

		if (distSq < closestIndicatorDist) {
			closestIndicatorDist = distSq;
			indicatorTarget = enemy;
		}

		float w = targetPos.x * viewProjMat.m[0][3] + targetPos.y * viewProjMat.m[1][3] + targetPos.z * viewProjMat.m[2][3] + viewProjMat.m[3][3];
		if (w > 0.0f) {
			float ndcX = (targetPos.x * viewProjMat.m[0][0] + targetPos.y * viewProjMat.m[1][0] + targetPos.z * viewProjMat.m[2][0] + viewProjMat.m[3][0]) / w;
			float ndcY = (targetPos.x * viewProjMat.m[0][1] + targetPos.y * viewProjMat.m[1][1] + targetPos.z * viewProjMat.m[2][1] + viewProjMat.m[3][1]) / w;

			float screenX = (ndcX + 1.0f) * 0.5f * 1920.0f;
			float screenY = (1.0f - ndcY) * 0.5f * 1080.0f;

			const float dx = screenX - reticleTransform[1]->GetPosition().x;
			const float dy = screenY - reticleTransform[1]->GetPosition().y;
			if (dx * dx + dy * dy <= lockOnRadiusSq) {
				float dist = std::sqrt(distSq);
				if (dist < closestDist) {
					closestDist = dist;
					lockedTarget = enemy;
				}
			}
		}
	}
}

void Player::RemoveBulletTarget(const Enemy* enemy) {
	if (lockedTarget == enemy) {
		lockedTarget = nullptr;
	}
	if (previousLockedTarget == enemy) {
		previousLockedTarget = nullptr;
	}
	if (indicatorTarget == enemy) {
		indicatorTarget = nullptr;
	}
	if (burstTarget == enemy) {
		burstTarget = nullptr;
	}

	for (auto* bullet : bullets_) {
		bullet->RemoveTarget(enemy);
	}
}

void Player::SetOneHand(bool isOneHand) {
	isOneHand_ = isOneHand;
	if (isOneHand_) {
		KeyConfig::GetInstance()->OneHandResetDefault();
	} else {
		KeyConfig::GetInstance()->ResetDefault();
	}
}

void Player::OnCollision(int damage) {
	hitTimer_ = 0.2f;

	hp_ = (std::max)(0, hp_ - damage);
	if (hp_ == 0) {
		currentState = Death;
		return;
	}

	PostEffect::GetInstance()->SetDamageEffectRatio(0.4f);
	CameraManager::GetInstance()->GetActiveCamera()->StartShake(0.5f, 0.2f);
}

OBB Player::GetOBB() {
	OBB obb;
	obb.center = translate_;
	obb.halfExtents = {
		scale_.x * 0.5f,
		scale_.y * 0.5f,
		scale_.z * 0.5f
	};

	Matrix4x4 rotMat = MakeRotateMatrix(rotate_);
	obb.axes[0] = { rotMat.m[0][0], rotMat.m[0][1], rotMat.m[0][2] };
	obb.axes[1] = { rotMat.m[1][0], rotMat.m[1][1], rotMat.m[1][2] };
	obb.axes[2] = { rotMat.m[2][0], rotMat.m[2][1], rotMat.m[2][2] };

	return obb;
}

void Player::Move() {
	auto* input = Input::GetInstance();
	auto keyConfig = KeyConfig::GetInstance();

	playerInput.axisX = 0.0f;
	playerInput.axisY = 0.0f;

	// キーボード入力

	// 回避
	if (avoidState_ == AvoidNone) {
		if (!isOneHand_) {
			if (keyConfig->Trigger(InputAction::AvoidLeft)) {
				avoidState_ = AvoidLeft;
				avoidTimer_ = 0.0f;
				avoidRollTimer_ = 0.0f;
				avoidStartX_ = playerPositionOffset.x;
				avoidTargetX_ = std::clamp(playerPositionOffset.x - avoidDistance_, -maxAvoidOffsetX_, maxAvoidOffsetX_);
				avoidStartRoll_ = avoidRollOffset_;
				avoidTargetRoll_ = avoidRollAmount_;  // 左回避：反時計回り（+）
			} else if (keyConfig->Trigger(InputAction::AvoidRight)) {
				avoidState_ = AvoidRight;
				avoidTimer_ = 0.0f;
				avoidRollTimer_ = 0.0f;
				avoidStartX_ = playerPositionOffset.x;
				avoidTargetX_ = std::clamp(playerPositionOffset.x + avoidDistance_, -maxAvoidOffsetX_, maxAvoidOffsetX_);
				avoidStartRoll_ = avoidRollOffset_;
				avoidTargetRoll_ = -avoidRollAmount_; // 右回避：時計回り（-）
			}
		} else {
			if (keyConfig->DoubleTrigger(InputAction::AvoidLeft)) {
				avoidState_ = AvoidLeft;
				avoidTimer_ = 0.0f;
				avoidRollTimer_ = 0.0f;
				avoidStartX_ = playerPositionOffset.x;
				avoidTargetX_ = std::clamp(playerPositionOffset.x - avoidDistance_, -maxAvoidOffsetX_, maxAvoidOffsetX_);
				avoidStartRoll_ = avoidRollOffset_;
				avoidTargetRoll_ = avoidRollAmount_;  // 左回避：反時計回り（+）
			} else if (keyConfig->DoubleTrigger(InputAction::AvoidRight)) {
				avoidState_ = AvoidRight;
				avoidTimer_ = 0.0f;
				avoidRollTimer_ = 0.0f;
				avoidStartX_ = playerPositionOffset.x;
				avoidTargetX_ = std::clamp(playerPositionOffset.x + avoidDistance_, -maxAvoidOffsetX_, maxAvoidOffsetX_);
				avoidStartRoll_ = avoidRollOffset_;
				avoidTargetRoll_ = -avoidRollAmount_; // 右回避：時計回り（-）
			}
		}
	}

	// マウス入力
	float mouseDX = static_cast<float>(input->GetMouseX());
	float mouseDY = static_cast<float>(input->GetMouseY());
	playerInput.axisX += mouseDX * MouseSensitivity;
	playerInput.axisY -= mouseDY * MouseSensitivity;

	// ゲームパッド入力
	float padX= static_cast<float>(input->GetPadLeftAxisX(0));
	float padY = static_cast<float>(input->GetPadLeftAxisY(0));
	playerInput.axisX += padX * PadSensitivity;
	playerInput.axisY -= padY * PadSensitivity;

	if (bulletCoolTime > 0.0f) {
		bulletCoolTime -= deltaTime_;
	}

	// 弾の生成(通常)
	if (isShotEnabled_) {
		if (keyConfig->Push(InputAction::Shot)) {
			if (bulletCoolTime <= 0.0f) {
				Camera* camera = CameraManager::GetInstance()->GetActiveCamera();
				Matrix4x4 cameraWorld = camera->GetWorldMatrix();

				Vector3 right = { cameraWorld.m[0][0], cameraWorld.m[0][1], cameraWorld.m[0][2] };
				Vector3 up = { cameraWorld.m[1][0], cameraWorld.m[1][1], cameraWorld.m[1][2] };
				Vector3 forward = { cameraWorld.m[2][0], cameraWorld.m[2][1], cameraWorld.m[2][2] };

				const float offsetRight = 1.5f;
				const float offsetDown = 0.8f;
				const float offsetBack = 1.0f;
				const float sideSign = isNextNormalRight ? 1.0f : -1.0f;

				const Vector3 muzzlePos = {
					translate_.x - up.x * offsetDown - forward.x * offsetBack + right.x * offsetRight * sideSign,
					translate_.y - up.y * offsetDown - forward.y * offsetBack + right.y * offsetRight * sideSign,
					translate_.z - up.z * offsetDown - forward.z * offsetBack + right.z * offsetRight * sideSign
				};

				auto bulletObject = std::make_unique<GameObject>("PlayerBullet");
				auto* bullet = bulletObject->AddComponent<PlayerBulletNormal>();

				if (lockedTarget && !lockedTarget->IsDead()) {
					const Vector3 leadTargetPos = CalculateLeadTargetPosition(muzzlePos, bullet->GetSpeedperSecond());
					bullet->Initialize(muzzlePos, leadTargetPos, launchVelocity_);
				} else {
					bullet->Initialize(muzzlePos, launchVelocity_);
				}

				bulletObject->Initialize();
				bullets_.push_back(bullet);
				bulletObjects_.push_back(std::move(bulletObject));

				isNextNormalRight = !isNextNormalRight;
				bulletCoolTime = kBulletCoolTime;
			}
		}
	}
	
	// 弾の生成(ミサイル)
	if (isMissileEnabled_) {
		if (keyConfig->Push(InputAction::Missile)) {
			if (lockOnTimer >= requiredLockOnTime_ && lockedTarget != nullptr) {
				remainingMissiles = 6;
				missileBurstTimer = 0.0f;
				isNextRight = true;
				burstTarget = lockedTarget;
				lockOnTimer = 0.0f;
			}
			bulletCoolTime = kBulletCoolTime;
		}
	}

	// 強化状態の発動
	if (isUltEnabled_) {
		if (keyConfig->Trigger(InputAction::Ultimate)) {
			if (ultPoint >= ultPointMax) {
				if (!isUltActive_) {
					isUltActive_ = true;
					ultPoint = 0;
					requiredLockOnTime_ = 0.0f;
				}
			}
		}
	}

}

void Player::UpdateNormal(float deltaTime) {
	const Vector3 previousTranslate = translate_;

	if (hitTimer_ > 0.0f) {
		hitTimer_ -= deltaTime;
		isHit = true;
	} else {
		isHit = false;
	}

	// 強化状態
	if (isUltActive_) {
		ultActiveTimer_ -= deltaTime;
		if (ultActiveTimer_ <= 0.0f) {
			isUltActive_ = false;
			ultActiveTimer_ = ultActiveTimerMax_;
			requiredLockOnTime_ = 2.0f;
		}
	}

	// ロックオン時間と敵速度の計測
	if (lockedTarget != nullptr && !lockedTarget->IsDead()) {
		const Vector3 currentTargetPos = lockedTarget->GetTransform().translate;

		if (lockedTarget == previousLockedTarget) {
			lockOnTimer = (std::min)(requiredLockOnTime_, lockOnTimer + deltaTime);
			if (hasPreviousLockedTargetPos_ && deltaTime > 0.0001f) {
				lockedTargetVelocity_ = {
					(currentTargetPos.x - previousLockedTargetPos_.x) / deltaTime,
					(currentTargetPos.y - previousLockedTargetPos_.y) / deltaTime,
					(currentTargetPos.z - previousLockedTargetPos_.z) / deltaTime
				};
			}
		} else {
			lockedTargetVelocity_ = { 0.0f, 0.0f, 0.0f };
		}

		previousLockedTargetPos_ = currentTargetPos;
		hasPreviousLockedTargetPos_ = true;
	} else {
		lockOnTimer = (std::max)(0.0f, lockOnTimer - lockOnGaugeSpeed * deltaTime);;
		lockedTargetVelocity_ = { 0.0f, 0.0f, 0.0f };
		hasPreviousLockedTargetPos_ = false;
	}
	previousLockedTarget = lockedTarget;

	if (isMoveEnabled_ && deltaTime > 0.0f) {
		Move();
	}

	// 左右交互の6連射ミサイル発射処理
	if (remainingMissiles > 0) {
		missileBurstTimer -= deltaTime;
		if (missileBurstTimer <= 0.0f) {
			auto missileObject = std::make_unique<GameObject>("PlayerMissile");
			auto* missile = missileObject->AddComponent<PlayerBulletMissile>();
			missile->Initialize(translate_, burstTarget, launchVelocity_);
			missile->SetInitAngle(isNextRight);
			missile->SetSpiralDirection(isNextRight);

			missileObject->Initialize();
			bullets_.push_back(missile);
			bulletObjects_.push_back(std::move(missileObject));

			isNextRight = !isNextRight;
			remainingMissiles--;
			missileBurstTimer = missileInterval;
		}
	}

	// 姿勢制御
	float pitchInput = -playerInput.axisY;
	float yawInput = playerInput.axisX;
	float rollInput = -playerInput.axisX;

	auto CalcLimitRatio = [](float current, float maxAngle, float input) {
		if (input == 0.0f) return 1.0f;
		float ratio = (input > 0.0f) ? (current / maxAngle) : (current / -maxAngle);
		return 1.0f - std::clamp(ratio, 0.0f, 1.0f);
		};

	angularVelocity.x += pitchInput * CalcLimitRatio(currentPitch, maxPitchAngle, pitchInput) * rotAccel * deltaTime;
	angularVelocity.y += yawInput * CalcLimitRatio(currentYaw, maxYawAngle, yawInput) * rotAccel * deltaTime;
	angularVelocity.z += rollInput * CalcLimitRatio(currentRoll, maxRollAngle, rollInput) * rotAccel * deltaTime;

	float frictionT = 1.0f - std::exp(-rotFriction * deltaTime);
	angularVelocity.x = Lerp(angularVelocity.x, 0.0f, frictionT);
	angularVelocity.y = Lerp(angularVelocity.y, 0.0f, frictionT);
	angularVelocity.z = Lerp(angularVelocity.z, 0.0f, frictionT);

	currentPitch += angularVelocity.x * deltaTime;
	currentYaw += angularVelocity.y * deltaTime;
	currentRoll += angularVelocity.z * deltaTime;

	if (currentPitch <= -maxPitchAngle || currentPitch >= maxPitchAngle) {
		currentPitch = std::clamp(currentPitch, -maxPitchAngle, maxPitchAngle);
		angularVelocity.x = 0.0f;
	}
	if (currentYaw <= -maxYawAngle || currentYaw >= maxYawAngle) {
		currentYaw = std::clamp(currentYaw, -maxYawAngle, maxYawAngle);
		angularVelocity.y = 0.0f;
	}
	if (currentRoll <= -maxRollAngle || currentRoll >= maxRollAngle) {
		currentRoll = std::clamp(currentRoll, -maxRollAngle, maxRollAngle);
		angularVelocity.z = 0.0f;
	}

	// G力による位置ズレ
	Vector3 targetOffset = {
		-playerInput.axisX * maxGForceOffset.x,
		-playerInput.axisY * maxGForceOffset.y,
		0.0f
	};
	float posT = 1.0f - std::exp(-positionSpeed * deltaTime);
	currentLocalOffset = Lerp(currentLocalOffset, targetOffset, posT);

	// 回避
	if (avoidState_ == AvoidLeft || avoidState_ == AvoidRight) {
		avoidTimer_ += deltaTime;
		float t = std::clamp(avoidTimer_ / avoidDuration_, 0.0f, 1.0f);

		// Ease-Out Cubic（初速が速く、終わり際に減速して緩急をつける）
		float invT = 1.0f - t;
		float easedT = 1.0f - (invT * invT * invT);

		playerPositionOffset.x = Lerp(avoidStartX_, avoidTargetX_, easedT);

		if (t >= 1.0f) {
			avoidState_ = AvoidReturning; // 復帰状態へ移行（avoidRollTimer_はリセットしない）
			avoidTimer_ = 0.0f;
		}
	} else if (avoidState_ == AvoidReturning) {
		// 回避後はベースの座標（オフセット0）へ徐々に戻す
		float returnT = 1.0f - std::exp(-avoidReturnSpeed_ * deltaTime);
		playerPositionOffset.x = Lerp(playerPositionOffset.x, 0.0f, returnT);

		constexpr float kReturnCompleteThreshold = 0.1f;
		bool isPosReturned = (std::abs(playerPositionOffset.x) <= kReturnCompleteThreshold);
		bool isRollFinished = (avoidRollTimer_ >= avoidRollDuration_);

		if (isPosReturned) {
			playerPositionOffset.x = 0.0f;
		}

		// 位置と1回転の両方が完了したら待機状態へ戻す
		if (isPosReturned && isRollFinished) {
			avoidRollOffset_ = 0.0f;
			avoidState_ = AvoidNone;
		}
	}

	// 回避ロール（開始から戻りきるまで1本のカーブで連続回転）
	if (avoidState_ != AvoidNone) {
		avoidRollTimer_ += deltaTime;
		float rollT = std::clamp(avoidRollTimer_ / avoidRollDuration_, 0.0f, 1.0f);

		// Ease-Out Quint（5乗）：sinよりも初速と終速の差が極端に大きくなる
		float invT = 1.0f - rollT;
		float easedRollT = 1.0f - (invT * invT * invT * invT * invT);

		avoidRollOffset_ = Lerp(avoidStartRoll_, avoidTargetRoll_, easedRollT);
	}

	Vector3 combinedOffset = {
		playerPositionOffset.x + currentLocalOffset.x,
		playerPositionOffset.y + currentLocalOffset.y,
		playerPositionOffset.z + currentLocalOffset.z
	};

	// 基準姿勢の回転行列（エイムアシストとローカル移動で共通使用）
	Matrix4x4 matBaseRot = MakeRotateMatrix(baseRot);
	Vector3 worldOffset = VectorTransform(combinedOffset, matBaseRot);

	translate_.x = basePos.x + worldOffset.x;
	translate_.y = basePos.y + worldOffset.y;
	translate_.z = basePos.z + worldOffset.z;

	launchVelocity_ = translate_ - previousTranslate;

	// --- エイムアシスト計算 ---
	float desiredAssistPitch = 0.0f;
	float desiredAssistYaw = 0.0f;

	if (lockedTarget != nullptr && !lockedTarget->IsDead() && aimAssistStrength > 0.0f) {
		const Vector3 targetPos = lockedTarget->GetTransform().translate;
		const Vector3 toTarget = {
			targetPos.x - translate_.x,
			targetPos.y - translate_.y,
			targetPos.z - translate_.z
		};

		// 基準姿勢のローカル空間へターゲット方向を変換
		const Vector3 baseRight = { matBaseRot.m[0][0], matBaseRot.m[0][1], matBaseRot.m[0][2] };
		const Vector3 baseUp = { matBaseRot.m[1][0], matBaseRot.m[1][1], matBaseRot.m[1][2] };
		const Vector3 baseForward = { matBaseRot.m[2][0], matBaseRot.m[2][1], matBaseRot.m[2][2] };

		const float localX = Dot(toTarget, baseRight);
		const float localY = Dot(toTarget, baseUp);
		const float localZ = Dot(toTarget, baseForward);

		// ターゲットが前方にいる場合のみ角度を算出
		if (localZ > 0.001f) {
			const float horizontalDist = std::sqrt(localX * localX + localZ * localZ);
			float targetPitch = -std::atan2(localY, horizontalDist);
			float targetYaw = std::atan2(localX, localZ);

			// 自機の最大回転角を超えないように制限
			targetPitch = std::clamp(targetPitch, -maxPitchAngle, maxPitchAngle);
			targetYaw = std::clamp(targetYaw, -maxYawAngle, maxYawAngle);

			// 現在の操作角とターゲット角の差分から、指定した割合分だけ補正角を求める
			desiredAssistPitch = (targetPitch - currentPitch) * aimAssistStrength;
			desiredAssistYaw = (targetYaw - currentYaw) * aimAssistStrength;
		}
	}

	const float assistT = 1.0f - std::exp(-aimAssistSpeed * deltaTime);
	assistPitch_ = Lerp(assistPitch_, desiredAssistPitch, assistT);
	assistYaw_ = Lerp(assistYaw_, desiredAssistYaw, assistT);

	// 最終的な姿勢にアシスト角を加算
	rotate_.x = baseRot.x + currentPitch + assistPitch_;
	rotate_.y = baseRot.y + currentYaw + assistYaw_;
	rotate_.z = baseRot.z + currentRoll + avoidRollOffset_;

	// 弾の更新
	for (auto& bulletObject : bulletObjects_) {
		if (auto* bullet = bulletObject->GetComponent<PlayerBullet>()) {
			bullet->SetDeltaTime(deltaTime);
		}
		bulletObject->Update();
	}

	bullets_.remove_if([](const PlayerBullet* bullet) { return bullet->IsDead(); });
	bulletObjects_.remove_if([](const std::unique_ptr<GameObject>& bulletObject) {
		auto* bullet = bulletObject->GetComponent<PlayerBullet>();
		return bullet && bullet->IsDead();
		});

	// コックピット追従
	if (cockpitObject && cockpitModel) {
		float cockpitRotT = 1.0f - std::exp(-cockpitRotFollowSpeed_ * deltaTime);
		Vector3 targetLocalRot = { currentPitch + assistPitch_, currentYaw + assistYaw_, currentRoll };
		if (avoidState_ != AvoidNone) {
			// 回避から復帰完了までは追従遅れをなくす。
			cockpitLocalRotate_ = targetLocalRot;
		} else {
			cockpitLocalRotate_ = Lerp(cockpitLocalRotate_, targetLocalRot, cockpitRotT);
		}

		cockpitModel->SetTranslate(translate_);
		cockpitModel->SetRotate({
			baseRot.x + cockpitLocalRotate_.x,
			baseRot.y + cockpitLocalRotate_.y,
			baseRot.z + cockpitLocalRotate_.z + avoidRollOffset_
			});
	}

	// ゲージ更新
	// 枠
	if (auto* object = GameObject::FindByName("Gauge")) {
		if (auto* sprite = object->GetComponent<RectTransformComponent>()) {
			sprite->SetPosition(reticleTransform[1]->GetPosition());
			sprite->SetRotation(reticleTransform[1]->GetRotation());
		}
	}
	// hp
	float hpRatio = static_cast<float>(hp_) / static_cast<float>(kHpMax_);
	hpGauge_ = (std::max)(hpRatio, hpGauge_ - hpGaugeSpeed * deltaTime);
	if (auto* object = GameObject::FindByName("HpGauge")) {
		if (auto* sprite = object->GetComponent<SpriteRendererComponent>()) {
			sprite->SetRadialGaugeProgress(hpGauge_);
		}
		if (auto* sprite = object->GetComponent<RectTransformComponent>()) {
			sprite->SetPosition(reticleTransform[1]->GetPosition());
			sprite->SetRotation(reticleTransform[1]->GetRotation());
		}
	}
	// ダメージ
	if (!isHit) {
		hpDamage_ = (std::max)(hpRatio, hpDamage_ - hpGaugeSpeed * deltaTime);
		if (auto* object = GameObject::FindByName("HpGauge_Damage")) {
			if (auto* sprite = object->GetComponent<SpriteRendererComponent>()) {
				sprite->SetRadialGaugeProgress(hpDamage_);
			}
		}
	}
	if (auto* object = GameObject::FindByName("HpGauge_Damage")) {
		if (auto* sprite = object->GetComponent<RectTransformComponent>()) {
			sprite->SetPosition(reticleTransform[1]->GetPosition());
			sprite->SetRotation(reticleTransform[1]->GetRotation());
		}
	}

	// ult
	float ultRatio = static_cast<float>(ultPoint) / static_cast<float>(ultPointMax);
	const float step = ultGaugeSpeed * deltaTime;

	if (ultGauge_ < ultRatio) {
		// 増加：目標値を超えないようにする
		ultGauge_ = (std::min)(ultRatio, ultGauge_ + step);
	} else {
		// 減少：目標値を下回らないようにする
		ultGauge_ = (std::max)(ultRatio, ultGauge_ - step);
	}

	if (auto* object = GameObject::FindByName("UltGauge")) {
		if (auto* sprite = object->GetComponent<SpriteRendererComponent>()) {
			sprite->SetRadialGaugeProgress(ultGauge_);

			// ultゲージが満タンの時に赤く光らせる
			if (ultGauge_ >= 1.0f) {
				ultMaxEmiisive_ = 20.0f;
			} else {
				ultMaxEmiisive_ = 0.0f;
			}

			sprite->SetEmissive({ 1.0f, 0.0f, 0.0f }, ultMaxEmiisive_);
		}
		if (auto* sprite = object->GetComponent<RectTransformComponent>()) {
			sprite->SetPosition(reticleTransform[1]->GetPosition());
			sprite->SetRotation(reticleTransform[1]->GetRotation());
		}
	}

	// ロックオン
	float lockOnRatio = lockOnTimer / requiredLockOnTime_;
	constexpr Vector2 kReticle2BaseSize = { 700.0f, 700.0f };
	if (auto* object = GameObject::FindByName("LockOnGauge")) {
		if (auto* sprite = object->GetComponent<SpriteRendererComponent>()) {
			sprite->SetRadialGaugeProgress(lockOnRatio);
		}

		if(auto* transform = object->GetComponent<RectTransformComponent>()) {
			transform->SetPosition({reticlePosition.x, reticlePosition.y});
			transform->SetScale({reticleSize.x / kReticle2BaseSize.x, reticleSize.y / kReticle2BaseSize.y});
		}
	}

	if (GetGameObject()) {
		GetGameObject()->GetTransformComponent()->SetTranslate(translate_);
		GetGameObject()->GetTransformComponent()->SetRotate(rotate_);
		GetGameObject()->GetTransformComponent()->SetScale(scale_);
	}
}

void Player::UpdateDeath(float deltaTime) {
	Camera* camera = CameraManager::GetInstance()->GetActiveCamera();
	Matrix4x4 cameraWorld = camera->GetWorldMatrix();

	Vector3 forward = {
		cameraWorld.m[2][0],
		cameraWorld.m[2][1],
		cameraWorld.m[2][2]
	};

	const float forwardSpeed = 10.0f;
	const float fallSpeed = 5.0f;
	const float spinSpeed = 5.0f;

	translate_.x += forward.x * forwardSpeed * deltaTime;
	translate_.y += (forward.y * forwardSpeed - fallSpeed) * deltaTime;
	translate_.z += forward.z * forwardSpeed * deltaTime;

	rotate_.x = Lerp(rotate_.x, 0.3f, 0.01f);
	rotate_.z += spinSpeed * deltaTime;

	// デス演出中は機体と一体で落下・回転させる。
	if (cockpitObject && cockpitModel) {
		cockpitModel->SetTranslate(translate_);
		cockpitModel->SetRotate(rotate_);
	}

	// ゲージ更新
	// hp
	if (auto* object = GameObject::FindByName("HpGauge")) {
		if (auto* sprite = object->GetComponent<SpriteRendererComponent>()) {
			sprite->SetRadialGaugeProgress(0.0f);
		}
	}
	// ダメージ
	if (auto* object = GameObject::FindByName("HpGauge_Damage")) {
		if (auto* sprite = object->GetComponent<SpriteRendererComponent>()) {
			sprite->SetRadialGaugeProgress(0.0f);
		}
	}

	if (GetGameObject()) {
		GetGameObject()->GetTransformComponent()->SetTranslate(translate_);
		GetGameObject()->GetTransformComponent()->SetRotate(rotate_);
		GetGameObject()->GetTransformComponent()->SetScale(scale_);
	}
}

Vector3 Player::CalculateLeadTargetPosition(const Vector3& muzzlePos, float bulletSpeed) const {
	if (!lockedTarget || lockedTarget->IsDead() || bulletSpeed <= 0.0001f) {
		return muzzlePos;
	}

	const Vector3 targetPos = lockedTarget->GetTransform().translate;

	Vector3 playerVelocity = { 0.0f, 0.0f, 0.0f };
	if (deltaTime_ > 0.0001f) {
		playerVelocity = {
			launchVelocity_.x / deltaTime_,
			launchVelocity_.y / deltaTime_,
			launchVelocity_.z / deltaTime_
		};
	}

	const Vector3 relativeVelocity = {
		lockedTargetVelocity_.x - playerVelocity.x,
		lockedTargetVelocity_.y - playerVelocity.y,
		lockedTargetVelocity_.z - playerVelocity.z
	};

	Vector3 aimTarget = targetPos;
	for (int i = 0; i < 2; ++i) {
		const Vector3 toAim = {
			aimTarget.x - muzzlePos.x,
			aimTarget.y - muzzlePos.y,
			aimTarget.z - muzzlePos.z
		};
		const float dist = std::sqrt(toAim.x * toAim.x + toAim.y * toAim.y + toAim.z * toAim.z);
		const float travelTime = dist / bulletSpeed;

		aimTarget = {
			targetPos.x + relativeVelocity.x * travelTime,
			targetPos.y + relativeVelocity.y * travelTime,
			targetPos.z + relativeVelocity.z * travelTime
		};
	}

	return aimTarget;
}
