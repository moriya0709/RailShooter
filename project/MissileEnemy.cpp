#include "MissileEnemy.h"
#include "CameraManager.h"
#include "MissileEnemyBullet.h"
#include "GameObject.h"
#include "ModelRendererComponent.h"
#include "ScoreManager.h"
#include "EasingComponent.h"
#include "SceneManager.h"
#include "HitStopManager.h"
#include <Windows.h>
#include <limits>

namespace {

	// RailCamera::Evaluate と同じ区間定義で Catmull-Rom を評価する。
	// レールカメラは t=0 で points[1] にいるため、通常のパス補間
	// （t=0 で points[0]）を使うと敵がカメラの後方へずれてしまう。
	Vector3 EvaluateRailPath(const std::vector<Vector3>& points, float railT) {
		if (points.size() < 4) {
			return { 0.0f, 0.0f, 0.0f };
		}

		const float maxT = static_cast<float>(points.size() - 3);
		railT = std::clamp(railT, 0.0f, maxT - 0.001f);
		const size_t index = static_cast<size_t>(railT);
		const float localT = railT - static_cast<float>(index);

		return CatmullRomSpline(
			points[index], points[index + 1], points[index + 2], points[index + 3], localT);
	}

} // namespace

void MissileEnemy::Initialize() {
	// 描画・Transform は同じ GameObject のコンポーネントに委譲する。
	if (GetGameObject()) {
		GetGameObject()->GetTransformComponent()->SetTransform(transform);
		auto* renderer = GetGameObject()->GetComponent<ModelRendererComponent>();
		if (!renderer) {
			renderer = GetGameObject()->AddComponent<ModelRendererComponent>();
			renderer->SetModel("ball.gltf");
		}
	}

	// 初期位置を保持
	initialPosition = transform.translate;
	hasPreviousPathYaw_ = false;
	BuildPathRoute();
}

void MissileEnemy::SetControlPoints(const std::vector<Vector3>& points) {
	controlPoints = points;
	pathProgress = 0.0f;
	pathReachedEnd_ = false;
	hasPreviousPathYaw_ = false;
	BuildPathRoute();
}

void MissileEnemy::BuildPathRoute() {
	pathRoutePoints = controlPoints;
	if (pathRoutePoints.empty()) {
		return;
	}

	// スポーン地点が最初の制御点と異なる場合、そこから最初の制御点までを
	// PATH の最初の区間として追加する。これにより開始位置への瞬間移動を防ぐ。
	const Vector3 delta = transform.translate - pathRoutePoints.front();
	const float distanceSquared = delta.x * delta.x + delta.y * delta.y + delta.z * delta.z;
	if (distanceSquared > 0.000001f) {
		pathRoutePoints.insert(pathRoutePoints.begin(), transform.translate);
	}
}

void MissileEnemy::SpawnMissile(const Vector3& playerPosition, int missileIndex) {
	// プレイヤーへの基準方向と、それに直交する Right / Up 軸を算出
	Vector3 toPlayer = {
		playerPosition.x - transform.translate.x,
		playerPosition.y - transform.translate.y,
		playerPosition.z - transform.translate.z
	};
	Vector3 forward = Normalize(toPlayer);
	if (forward.x * forward.x + forward.y * forward.y + forward.z * forward.z < 0.000001f) {
		forward = { 0.0f, 0.0f, 1.0f };
	}

	Vector3 worldUp = { 0.0f, 1.0f, 0.0f };
	if (std::abs(forward.y) > 0.99f) {
		worldUp = { 1.0f, 0.0f, 0.0f };
	}

	Vector3 right = Normalize(Vector3{
		worldUp.y * forward.z - worldUp.z * forward.y,
		worldUp.z * forward.x - worldUp.x * forward.z,
		worldUp.x * forward.y - worldUp.y * forward.x
		});

	Vector3 up = {
		forward.y * right.z - forward.z * right.y,
		forward.z * right.x - forward.x * right.z,
		forward.x * right.y - forward.y * right.x
	};

	for (const auto& ring : rings) {
		if (missileIndex >= ring.count) {
			missileIndex -= ring.count;
			continue;
		}
		{
			const int i = missileIndex;
			float theta = ring.angleOffset + (2.0f * PI * static_cast<float>(i)) / static_cast<float>(ring.count);
			float cosT = std::cos(theta);
			float sinT = std::sin(theta);

			// リング上の放射ベクトル
			Vector3 radialDir = {
				right.x * cosT + up.x * sinT,
				right.y * cosT + up.y * sinT,
				right.z * cosT + up.z * sinT
			};

			// 1. 発射座標を円周上に分散させる（重なり防止）
			Vector3 spawnPos = {
				transform.translate.x + radialDir.x * ring.muzzleRadius,
				transform.translate.y + radialDir.y * ring.muzzleRadius,
				transform.translate.z + radialDir.z * ring.muzzleRadius
			};

			// 2. 発射初速を外側へ放射状に傾ける
			float cosS = std::cos(ring.spreadAngle);
			float sinS = std::sin(ring.spreadAngle);
			Vector3 launchDir = Normalize(Vector3{
				forward.x * cosS + radialDir.x * sinS,
				forward.y * cosS + radialDir.y * sinS,
				forward.z * cosS + radialDir.z * sinS
				});

			auto bulletObject = std::make_unique<GameObject>("EnemyBullet");
			auto bullet = bulletObject->AddComponent<MissileEnemyBullet>();
			bullet->Initialize(spawnPos, playerPosition);
			bullet->SetInitialDirection(launchDir);
			bullet->SetHomingDelay(ring.homingDelay);

			bulletObject->Initialize();
			bullets_.push_back(bullet);
			bulletObjects_.push_back(std::move(bulletObject));
		}
		break;
	}
}

void MissileEnemy::UpdateMissileBarrage(const Vector3& playerPosition, float deltaTime) {
	if (pendingBarrageCount_ <= 0) return;
	missileTimer_ -= deltaTime;
	while (pendingBarrageCount_ > 0 && missileTimer_ <= 0.0f) {
		SpawnMissile(playerPosition, nextMissileIndex_++);
		if (nextMissileIndex_ >= rings[0].count + rings[1].count) {
			nextMissileIndex_ = 0;
			--pendingBarrageCount_;
		}
		missileTimer_ += kMissileInterval;
	}
	if (pendingBarrageCount_ == 0) missileTimer_ = 0.0f;
}

void MissileEnemy::Update(Vector3 playerPosition, float currentPlayerProgress) {
	const float deltaTime = deltaTime_;
	aliveTime += deltaTime;

	// 当たり判定リセット
	if (hitTimer_ > 0.0f) {
		hitTimer_ -= deltaTime;
		isHit = true;
	} else {
		isHit = false;
	}

	// =========================================================
	// ★移動パターンの計算
	// =========================================================

	// 移動前の座標を保持
	Vector3 oldPos = transform.translate;
	int pathAttackCount = UpdatePendingPathAttacks(deltaTime);

	if (movePattern == "IDRE") {
	} else if (movePattern == "STRAIGHT") {
		// まっすぐ奥から手前（Z軸マイナス方向）へ進む
		transform.translate.z -= speed * deltaTime;

	} else if (movePattern == "WAVE") {
		// 手前に進みながら、X軸をサイン波で左右に揺らす
		transform.translate.z -= speed * deltaTime;
		transform.translate.x = initialPosition.x + std::sin(aliveTime * 5.0f) * 3.0f;

	} else if (movePattern == "HOMING") {
		// プレイヤーの位置に向かって少しずつ接近する
		Vector3 dir = playerPosition - transform.translate;
		float length = std::sqrt(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);
		if (length > 0.001f) {
			dir.x /= length; dir.y /= length; dir.z /= length; // 正規化
			transform.translate.x += dir.x * (speed * 0.5f) * deltaTime;
			transform.translate.y += dir.y * (speed * 0.5f) * deltaTime;
			transform.translate.z += dir.z * (speed * 0.5f) * deltaTime;
		}
	} else if (movePattern == "PATH" && pathRoutePoints.size() >= 2) {

		const float finalProgress = static_cast<float>(pathRoutePoints.size() - 1);
		if (pathReachedEnd_) {
			// 最後の制御点を少なくとも 1 フレーム描画してから従来どおり終了する。
			if (!railPoints.empty() && pendingBarrageCount_ == 0 && bullets_.empty() &&
				!ShouldRetainPathEnd(false) && pathAttackCount == 0) {
				isDead_ = true;

				// コンボリセット
				ScoreManager::GetInstance()->ResetCombo();
			}
		} else {
			const float previousProgress = pathProgress;
			pathProgress += (speed * pathSpeed) * deltaTime;

			// フレーム間で制御点をまたいだ場合も、その点を一度は正確に通過する。
			const int previousSection = static_cast<int>(previousProgress);
			const int currentSection = static_cast<int>(pathProgress);
			if (currentSection > previousSection && currentSection < static_cast<int>(finalProgress)) {
				pathProgress = static_cast<float>(currentSection);
			}

			if (pathProgress >= finalProgress) {
				pathProgress = finalProgress;
				transform.translate = pathRoutePoints.back();
				pathReachedEnd_ = true;
			} else {
				const int index = static_cast<int>(pathProgress);
				const float t = pathProgress - static_cast<float>(index);

				// スプライン計算に必要な前後の 4 つの制御点インデックスを算出（端のオーバーフロー防止）
				size_t p0_idx = (index == 0) ? 0 : index - 1;
				size_t p1_idx = index;
				size_t p2_idx = index + 1;
				size_t p3_idx = (index + 2 < pathRoutePoints.size()) ? index + 2 : p2_idx;

				// 4つの制御点を取得
				const Vector3& p0 = pathRoutePoints[p0_idx];
				const Vector3& p1 = pathRoutePoints[p1_idx];
				const Vector3& p2 = pathRoutePoints[p2_idx];
				const Vector3& p3 = pathRoutePoints[p3_idx];

				// ★ スプライン曲線上の座標を設定
				transform.translate = CatmullRomSpline(p0, p1, p2, p3, t);
			}
			const size_t routeOffset = pathRoutePoints.size() - controlPoints.size();
			pathAttackCount += SchedulePathAttackEvents(previousProgress, pathProgress,
				controlPoints.size(), routeOffset);
			if (pathReachedEnd_) RetainPathEndForAttacks(pathAttackCount);
		}
	} else if (movePattern == "RAIL_FORWARD") {
		if (!railPoints.empty()) {
			float enemyProgress = currentPlayerProgress + railOffsetProgress;
			Vector3 basePos = EvaluateRailPath(railPoints, enemyProgress);

			transform.translate.x = basePos.x;
			transform.translate.y = basePos.y;
			transform.translate.z = basePos.z;
		}
	}

	// =========================================================
	// ★向き・傾きの計算
	// =========================================================
	// 移動前後の差分から進行方向(velocity)を求める
	Vector3 velocity = {
		transform.translate.x - oldPos.x,
		transform.translate.y - oldPos.y,
		transform.translate.z - oldPos.z
	};

	// 移動している場合のみ向きを更新
	float speedSq = velocity.x * velocity.x + velocity.y * velocity.y + velocity.z * velocity.z;
	if (speedSq > 0.000001f) {
		// Y軸回転 (Yaw: 左右の向き) 
		transform.rotate.y = std::atan2(velocity.x, velocity.z);

		// X軸回転 (Pitch: 上下の向き) 
		float xzLen = std::sqrt(velocity.x * velocity.x + velocity.z * velocity.z);
		transform.rotate.x = std::atan2(-velocity.y, xzLen);

		// Z軸回転 (Roll: 機体の傾き)
		if (movePattern == "PATH" || movePattern == "RAIL_FORWARD") {
			// 世界座標の X 移動量ではなく、進行方向そのものの変化量を使う。
			// 右旋回（Yaw が増加）では負の Roll、左旋回では正の Roll となり、
			// 常に曲線の内側へ傾く。±π 境界をまたぐ旋回も正しく扱う。
			float targetRoll = 0.0f;
			if (hasPreviousPathYaw_ && deltaTime > 0.0f) {
				float deltaYaw = transform.rotate.y - previousPathYaw_;
				if (deltaYaw > PI) {
					deltaYaw -= 2.0f * PI;
				} else if (deltaYaw < -PI) {
					deltaYaw += 2.0f * PI;
				}

				const float turnRate = deltaYaw / deltaTime;
				targetRoll = std::clamp(-turnRate * kBankSensitivity,
					-kMaxBankAngle, kMaxBankAngle);
			}
			previousPathYaw_ = transform.rotate.y;
			hasPreviousPathYaw_ = true;

			const float bankLerp = std::clamp(deltaTime * 8.0f, 0.0f, 1.0f);
			transform.rotate.z = std::lerp(transform.rotate.z, targetRoll, bankLerp);
		} else {
			// 曲線追従以外の動きの場合は水平(0.0f)に戻す
			transform.rotate.z = std::lerp(transform.rotate.z, 0.0f, 0.1f);
			hasPreviousPathYaw_ = false;
		}
	} else if (movePattern == "PATH" || movePattern == "RAIL_FORWARD") {
		// 終点で停止した後も最後のバンク角が残らないよう、水平へ戻す。
		transform.rotate.z = std::lerp(transform.rotate.z, 0.0f,
			std::clamp(deltaTime * 8.0f, 0.0f, 1.0f));
		hasPreviousPathYaw_ = false;
	}

	// 座標変更後に 3D オブジェクトへセットして更新
	if (GetGameObject()) {
		GetGameObject()->GetTransformComponent()->SetTransform(transform);
	}

	// =========================================================
	// ★弾の発射処理（元のコードのまま）
	// =========================================================
	// 毎フレームクールダウンを減らす
	if (shotCoolTime > 0.0f) {
		shotCoolTime -= deltaTime;
	}

	// 弾の生成
	if (isShot) ++pathAttackCount;
	isShot = false;
	while (pathAttackCount-- > 0) {
		++pendingBarrageCount_;
		shotCoolTime = 2.5f; // クールタイムをリセット
	}
	UpdateMissileBarrage(playerPosition, deltaTime);

	// 全ての弾を更新
	for (auto& bulletObject : bulletObjects_) {
		if (auto bullet = bulletObject->GetComponent<EnemyBullet>()) {
			bullet->SetDeltaTime(deltaTime);
			if (auto* missile = dynamic_cast<MissileEnemyBullet*>(bullet)) {
				missile->SetTargetPosition(playerPosition);
				missile->SetHoming(isHoming_);
			}
		}
		bulletObject->Update();
	}

	bullets_.remove_if([](EnemyBullet* bullet) { return bullet->IsDead(); });
	bulletObjects_.remove_if([](const std::unique_ptr<GameObject>& bulletObject) {
		auto bullet = bulletObject->GetComponent<EnemyBullet>();
		return bullet && bullet->IsDead();
		});
}

void MissileEnemy::Draw() {
	// ModelRendererComponent が GameObject::Draw() で描画する。
}

Vector3 MissileEnemy::GetSplinePosition(const std::vector<Vector3>& points, float progress) {
	if (points.empty()) return { 0.0f, 0.0f, 0.0f };
	if (points.size() == 1) return points[0];

	// 進行度がオーバーしないように丸める
	float maxProgress = static_cast<float>(points.size() - 1);
	if (progress <= 0.0f) progress = 0.0f;
	if (progress >= maxProgress) progress = maxProgress - 0.001f; // 終点を超えないよう微小値を引く

	int index = static_cast<int>(progress);
	float t = progress - index;

	size_t p0_idx = (index == 0) ? 0 : index - 1;
	size_t p1_idx = index;
	size_t p2_idx = index + 1;
	size_t p3_idx = (index + 2 < points.size()) ? index + 2 : p2_idx;

	return CatmullRomSpline(points[p0_idx], points[p1_idx], points[p2_idx], points[p3_idx], t);
}

void MissileEnemy::OnCollisionBullet(int damage) {
	hitTimer_ = 0.2f; // 衝突時に0.2秒間（60FPSで約12フレーム）タイマーをセット

	hp -= damage;
	if (hp <= 0) {
		isDead_ = true;
		isDefeated_ = true;

		// キルの速度に応じた評価を設定
		if (aliveTime < kRatingChangeTime[0]) {
			ScoreManager::GetInstance()->SetRating("Perfect");
		} else if (aliveTime < kRatingChangeTime[1]) {
			ScoreManager::GetInstance()->SetRating("Great");
		} else if (aliveTime < kRatingChangeTime[2]) {
			ScoreManager::GetInstance()->SetRating("Good");
		} else {
			ScoreManager::GetInstance()->SetRating("Normal");
		}

		// スコア加算(死亡時)
		ScoreManager::GetInstance()->AddScore(scoreValueDeath, 1);
		// コンボ加算
		ScoreManager::GetInstance()->AddCombo();
		// ヒットストップ
		HitStopManager::GetInstance()->Request(20, 0.25f);

		// スコア演出
		if (auto* comboObject = GameObject::FindByName("ComboText")) {
			comboObject->SetActive(true);
			if (auto* comboEasing = comboObject->GetComponent<EasingComponent>()) {
				comboEasing->Play(0);
			}
		}
		if (auto* comboValueObject = GameObject::FindByName("ComboValueText")) {
			comboValueObject->SetActive(true);
			if (auto* comboValueEasing = comboValueObject->GetComponent<EasingComponent>()) {
				comboValueEasing->Play(0);
			}
		}
		if (auto* killScoreObject = GameObject::FindByName("KillScore")) {
			killScoreObject->SetActive(true);
			if (auto* killScoreEasing = killScoreObject->GetComponent<EasingComponent>()) {
				killScoreEasing->Play(0);
			}
		}
		if (auto* ratingObject = GameObject::FindByName("Rating")) {
			ratingObject->SetActive(true);
			if (auto* ratingEasing = ratingObject->GetComponent<EasingComponent>()) {
				ratingEasing->Play(0);
			}
		}
		if (auto* ratingScoreObject = GameObject::FindByName("RatingScore")) {
			ratingScoreObject->SetActive(true);
			if (auto* ratingScoreEasing = ratingScoreObject->GetComponent<EasingComponent>()) {
				ratingScoreEasing->Play(0);
			}
		}

	} else {
		// スコア加算(ヒット時)
		ScoreManager::GetInstance()->AddScore(scoreValueHit);
	}
}

float MissileEnemy::GetShortestTimeToPlayer(
	const Vector3& playerPosition) const {

	float shortestTime = (std::numeric_limits<float>::max)();

	for (auto* bullet : bullets_) {
		auto* missile = dynamic_cast<MissileEnemyBullet*>(bullet);
		if (!missile || missile->IsDead()) {
			continue;
		}

		const Vector3 toPlayer =
			playerPosition - missile->GetTranslate();

		const float distance = std::sqrt(
			toPlayer.x * toPlayer.x +
			toPlayer.y * toPlayer.y +
			toPlayer.z * toPlayer.z);

		if (distance <= 0.001f) {
			return 0.0f;
		}

		const Vector3 direction = {
			toPlayer.x / distance,
			toPlayer.y / distance,
			toPlayer.z / distance
		};

		const Vector3 velocity = missile->GetVelocity();

		// プレイヤー方向へ近づく速度だけを使う
		const float closingSpeed =
			velocity.x * direction.x +
			velocity.y * direction.y +
			velocity.z * direction.z;

		if (closingSpeed <= 0.0f) {
			continue; // 遠ざかる弾は危険度対象外
		}

		// このプロジェクトの velocity は 60fps 基準なので秒へ換算する。
		const float timeToImpact = distance / (closingSpeed * 60.0f);

		shortestTime = (std::min)(shortestTime, timeToImpact);
	}

	return shortestTime;
}

OBB MissileEnemy::GetOBB() {
	OBB obb;
	// 1. 中心座標
	obb.center = transform.translate;

	// 2. ハーフサイズ（TransformのScaleを適用）
	obb.halfExtents = {
		hitRadius.x,
		hitRadius.y,
		hitRadius.z
	};

	// 3. 回転行列から正規化された3軸を取得 (Rotateから回転行列を作成)
	Matrix4x4 rotMat = MakeRotateMatrix(transform.rotate);

	obb.axes[0] = { rotMat.m[0][0], rotMat.m[0][1], rotMat.m[0][2] }; // X軸
	obb.axes[1] = { rotMat.m[1][0], rotMat.m[1][1], rotMat.m[1][2] }; // Y軸
	obb.axes[2] = { rotMat.m[2][0], rotMat.m[2][1], rotMat.m[2][2] }; // Z軸

	return obb;
}
