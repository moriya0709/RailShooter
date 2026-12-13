#pragma once
#include <string>
#include <vector>
#include <memory>
#include <list>
#include <algorithm>

#include "Calc.h"
#include "CollisionManager.h"
#include "EnemyBullet.h"
#include "Component.h"

class Enemy : public Component {
public:
	virtual ~Enemy() = default;
	void Update() override { Update(playerPosition_, playerProgress_); }
	void SetUpdateContext(const Vector3& playerPosition, float playerProgress) {
		playerPosition_ = playerPosition;
		playerProgress_ = playerProgress;
	}
	virtual void SetDeltaTime(float) {}
	// ミサイル迎撃を行う敵だけがオーバーライドして利用する。
	virtual void SetPlayerMissileTargets(const std::list<class PlayerBullet*>&) {}

	virtual void Initialize() = 0;
	virtual void Update(Vector3 playerPosition, float currentPlayerProgress) = 0;
	virtual void Draw() override {}

	// 指定した制御点リスト上の座標を算出する関数
	virtual Vector3 GetSplinePosition(const std::vector<Vector3>& points, float progress) = 0;

	virtual void SetTransform(const Transform& transform) = 0;

	virtual Transform GetTransform() const = 0;
	virtual bool IsDefeated() const = 0;
	virtual void OnCollisionBullet(int damage) = 0;
	virtual bool IsDead() const = 0;
	virtual bool IsHit() const = 0;

	// 移動パターンの設定
	virtual void SetMovePattern(const std::string& pattern) = 0;
	// 制御点の設定
	virtual void SetControlPoints(const std::vector<Vector3>& points) = 0;
	// レール追従用の制御点の設定
	virtual void SetRailPoints(const std::vector<Vector3>& points) = 0;
	// レール追従用のオフセットの設定
	virtual void SetRailOffsetProgress(float offset) = 0;
	// PATH移動の速度倍率
	virtual void SetPathSpeed(float speed) = 0;
	// 各制御点通過後の遅延攻撃。旧データは遅延 0 秒。
	void SetPathAttackEvents(const std::vector<bool>& events, const std::vector<float>& delays) {
		pathAttackEvents_ = events;
		pathAttackDelays_ = delays;
		pathAttackConsumed_.assign(events.size(), false);
		pendingPathAttacks_.clear();
		retainPathEnd_ = false;
	}
	// 複数の予約がある場合は、最も近い攻撃までの残り秒数を返す。
	// 負の値は予約なし。
	float GetNextPathAttackDelay() const {
		if (pendingPathAttacks_.empty() || IsDead()) return -1.0f;
		return *std::min_element(pendingPathAttacks_.begin(), pendingPathAttacks_.end());
	}

	// 誘導弾かどうかを設定
	virtual void SetHoming(bool isHoming) {}

	virtual const std::list<EnemyBullet*>& GetBullets() = 0;

	// OBBを取得
	virtual OBB GetOBB() = 0;

protected:
	// pathRoutePoints にスポーン地点が補われた場合も、編集上の controlPoints
	// と同じ添字でイベントを扱えるようにする。
	int SchedulePathAttackEvents(float previousProgress, float currentProgress,
		size_t controlPointCount, size_t routePointOffset) {
		int immediate = 0;
		const size_t count = (std::min)(controlPointCount, pathAttackEvents_.size());
		if (pathAttackConsumed_.size() != pathAttackEvents_.size()) {
			pathAttackConsumed_.assign(pathAttackEvents_.size(), false);
		}
		for (size_t index = 0; index < count; ++index) {
			if (!pathAttackEvents_[index] || pathAttackConsumed_[index]) continue;
			const float eventProgress = static_cast<float>(routePointOffset + index);
			// 最初の編集制御点がスポーン地点と同一の場合も、開始時に発火する。
			const bool isInitialPoint = eventProgress == 0.0f && previousProgress == 0.0f;
			if (isInitialPoint || (previousProgress < eventProgress && currentProgress >= eventProgress)) {
				pathAttackConsumed_[index] = true;
				const float delay = index < pathAttackDelays_.size()
					? (std::max)(0.0f, pathAttackDelays_[index]) : 0.0f;
				if (delay == 0.0f) ++immediate;
				else pendingPathAttacks_.push_back(delay);
			}
		}
		return immediate;
	}
	int UpdatePendingPathAttacks(float deltaTime) {
		int due = 0;
		for (auto it = pendingPathAttacks_.begin(); it != pendingPathAttacks_.end();) {
			*it -= (std::max)(0.0f, deltaTime);
			if (*it <= 0.0f) { ++due; it = pendingPathAttacks_.erase(it); }
			else ++it;
		}
		return due;
	}
	void RetainPathEndForAttacks(int due) {
		if (due > 0 || !pendingPathAttacks_.empty()) retainPathEnd_ = true;
	}
	bool ShouldRetainPathEnd(bool hasBullets) const {
		return retainPathEnd_ && (!pendingPathAttacks_.empty() || hasBullets);
	}
	bool IsRetainingPathEnd() const { return retainPathEnd_; }

private:
	Vector3 playerPosition_{};
	float playerProgress_ = 0.0f;
	std::vector<bool> pathAttackEvents_;
	std::vector<float> pathAttackDelays_;
	std::vector<bool> pathAttackConsumed_;
	std::vector<float> pendingPathAttacks_;
	bool retainPathEnd_ = false;

};
