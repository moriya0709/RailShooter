#pragma once
#include <memory>
#include <vector>
#include <string>
#include <utility>
#include "Calc.h"
#include "Enemy.h"
#include "CommonStructs.h"
#include "GameObject.h"

class RailCamera;

class EnemySpawner {
public:
	// 初期化（リストを受け取るように変更）
	void Initialize(const Transform& transform, const std::vector<SpawnData>& spawnList, float distance = 20.0f);

	std::vector<std::unique_ptr<GameObject>> Update(float deltaTime, const Vector3& cameraPos);
	void SetTransform(const Transform& transform) { transform_ = transform; }
#if defined(_DEBUG) || defined(USE_IMGUI)
	void SetDiagnosticName(const std::string& name) { diagnosticName_ = name; }
	bool IsDiagnosticTriggered() const { return isTriggered_; }
	size_t GetDiagnosticIndex() const { return currentSpawnIndex_; }
	size_t GetDiagnosticCount() const { return spawnList_.size(); }
#endif

	// 全ての敵を出し切ったか
	bool IsFinished() const { return currentSpawnIndex_ >= spawnList_.size(); }
	// レールカメラの制御点を取得
	void SetRailCamera(RailCamera* railCamera) { railCamera_ = railCamera; }

private:
	Transform transform_;

	std::vector<SpawnData> spawnList_; // 出現リスト
	size_t currentSpawnIndex_ = 0;     // 次に出現させるリストのインデックス

	float timer_ = 0.0f;          // 起動してからの経過時間
	float spawnDistance_ = 20.0f; // カメラとの起動距離
	bool isTriggered_ = false;    // 起動フラグ
	float previousForwardDistance_ = 0.0f;
	bool hasPreviousForwardDistance_ = false;
	struct RailSample {
		Vector3 position;
		float progress;
		float distance;
	};
	std::vector<Vector3> cachedRailPoints_;
	std::vector<RailSample> railSamples_;
	Vector3 cachedSpawnerPosition_{};
	float closestRailDistance_ = 0.0f;
	float previousRailDistance_ = 0.0f;
	bool hasPreviousRailDistance_ = false;
	bool hasCheckedRailStart_ = false;
	void UpdateRailSamples();
	float GetRailDistance(float progress) const;
#if defined(_DEBUG) || defined(USE_IMGUI)
	std::string diagnosticName_;
	float diagnosticTimer_ = 0.0f;
#endif

	// レールカメラ
	RailCamera* railCamera_ = nullptr;

};

