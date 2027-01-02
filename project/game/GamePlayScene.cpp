#include "GamePlayScene.h"
#include "ObjectCommon.h"
#include "SpriteCommon.h"
#include "SceneManager.h"
#include "LightManager.h"
#include "TransformComponent.h"
#include "ModelRendererComponent.h"
#include "AnimatorComponent.h"
#include "RailPointComponent.h"
#include "ObjectRailMovementComponent.h"
#include "EnemySpawnerComponent.h"
#include "EasingComponent.h"
#include "ParticleComponent.h"
#include "TrailComponent.h"
#include "SoundComponent.h"
#include "ButtonComponent.h"
#include "FighterJet.h"
#include "MachineGun.h"
#include "MissileEnemy.h"
#include "Tank.h"
#include "SpriteRendererComponent.h"
#include "TextRendererComponent.h"
#include "TextMeshEditorGizmo.h"
#include "RectTransformComponent.h"
#include "ColliderComponent.h"
#include "LevelEditorCommon.h"
#include "SkyBox.h"
#include "LineCommon.h"
#include "ModelManager.h"
#include "ScoreManager.h"
#include "EnemyBoss.h"
#include "WindowAPI.h"
#include "HitStopManager.h"
#include "Input.h"
#include "KeyConfig.h"
#include <algorithm>
#include <cstring>
#include <cctype>
#include <filesystem>
#include <iterator>
#include <cmath>
#include <random>
#if defined(_DEBUG) || defined(USE_IMGUI)
#include <cstdio>
#include <unordered_map>
#include <string>
#include <iomanip>
#include <ios>
namespace {
	std::unordered_map<const GameObject*, std::string> spawnDiagnosticOwners;
	float spawnDiagnosticStatusTimer = 0.0f;
}
#endif

#ifdef USE_IMGUI
namespace {
	// MakeRotateMatrix uses Z * X * Y; ImGuizmo decomposes in a different order.
	Vector3 RailRotationFromMatrix(const Matrix4x4& matrix, const Vector3& reference) {
		constexpr float pi = 3.14159265358979323846f;
		auto nearAngle = [pi](float value, float target) {
			return target + std::remainder(value - target, 2.0f * pi);
			};
		const float sinX = std::clamp(-matrix.m[2][1], -1.0f, 1.0f);
		const float cosX = std::hypot(matrix.m[2][0], matrix.m[2][2]);
		Vector3 result{};
		if (cosX < 0.00001f) {
			result.x = std::atan2(sinX, cosX);
			result.z = reference.z;
			result.y = sinX >= 0.0f
				? result.z - std::atan2(matrix.m[0][2], matrix.m[0][0])
				: std::atan2(-matrix.m[0][2], matrix.m[0][0]) - result.z;
		} else {
			result = { std::atan2(sinX, cosX), std::atan2(matrix.m[2][0], matrix.m[2][2]),
				std::atan2(matrix.m[0][1], matrix.m[1][1]) };
			Vector3 alternate = { pi - result.x, result.y + pi, result.z + pi };
			auto distance = [&](const Vector3& value) {
				const float x = std::remainder(value.x - reference.x, 2.0f * pi);
				const float y = std::remainder(value.y - reference.y, 2.0f * pi);
				const float z = std::remainder(value.z - reference.z, 2.0f * pi);
				return x * x + y * y + z * z;
				};
			if (distance(alternate) < distance(result)) result = alternate;
		}
		return { nearAngle(result.x, reference.x), nearAngle(result.y, reference.y), nearAngle(result.z, reference.z) };
	}
}
#endif

#if defined(ENABLE_PATH_DEBUG_VISUALS)
namespace {

	constexpr int kPathDebugSegmentsPerSection = 16;

	// FighterJet::Update の PATH 補間と同じ端点処理で、曲線上の座標を取得する。
	Vector3 EvaluateEnemyPath(const std::vector<Vector3>& controlPoints, float progress) {
		const float maxProgress = static_cast<float>(controlPoints.size() - 1);
		progress = std::clamp(progress, 0.0f, maxProgress);

		const size_t index = (std::min)(
			static_cast<size_t>(progress), controlPoints.size() - 2);
		const float t = progress - static_cast<float>(index);
		const size_t p0Index = index == 0 ? 0 : index - 1;
		const size_t p3Index = (std::min)(index + 2, controlPoints.size() - 1);

		return CatmullRomSpline(
			controlPoints[p0Index], controlPoints[index],
			controlPoints[index + 1], controlPoints[p3Index], t);
	}

	void AddEnemyPathDebugLine(Line& line, const std::vector<Vector3>& controlPoints) {
		if (controlPoints.size() < 2) {
			return;
		}

		const int segmentCount =
			static_cast<int>(controlPoints.size() - 1) * kPathDebugSegmentsPerSection;
		Vector3 previous = EvaluateEnemyPath(controlPoints, 0.0f);
		for (int segment = 1; segment <= segmentCount; ++segment) {
			const float progress = static_cast<float>(controlPoints.size() - 1) *
				static_cast<float>(segment) / static_cast<float>(segmentCount);
			const Vector3 current = EvaluateEnemyPath(controlPoints, progress);
			line.AddLine(previous, current);
			previous = current;
		}
	}

	void AddSpawnerPathDebugLines(Line& line,
		const std::vector<std::unique_ptr<GameObject>>& levelObjects, const LevelData& levelData) {
		const size_t count = (std::min)(levelObjects.size(), levelData.objects.size());
		for (size_t index = 0; index < count; ++index) {
			const auto& object = levelObjects[index];
			const auto* spawner = object->GetComponent<EnemySpawnerComponent>();
			if (!spawner) {
				continue;
			}

			// Editor changes live in LevelData until "Apply Changes to Spawner".
			for (const SpawnData& spawnData : levelData.objects[index].spawnDataList) {
				if (spawnData.movePattern == "PATH" && !spawnData.controlPoints.empty()) {
					// FighterJet と同様、スポーン地点が最初の制御点と違う場合は
					// その間も経路として可視化する。
					std::vector<Vector3> pathRoutePoints = spawnData.controlPoints;
					Vector3 spawnPosition = object->GetTransformComponent()->GetTranslate();
					spawnPosition.x += spawnData.offset.x;
					spawnPosition.y += spawnData.offset.y;
					spawnPosition.z += spawnData.offset.z;
					const Vector3 delta = spawnPosition - pathRoutePoints.front();
					const float distanceSquared = delta.x * delta.x + delta.y * delta.y + delta.z * delta.z;
					if (distanceSquared > 0.000001f) {
						pathRoutePoints.insert(pathRoutePoints.begin(), spawnPosition);
					}
					AddEnemyPathDebugLine(line, pathRoutePoints);
				}
			}
		}
	}

} // namespace
#endif

void GamePlayScene::Initialize() {
	attackWarnings_.clear();
	attackWarningTargets_.clear();
	std::string templateError;
	if (!errorWindowTemplate_.Load("ErrorWindow", &templateError)) {
		OutputDebugStringA(("ErrorWindow template: " + templateError + "\n").c_str());
	}
	if (!attackWarningsTemplate_.Load("Warning", &templateError)) {
		OutputDebugStringA(("Warning template: " + templateError + "\n").c_str());
	}
	errorWindows_.clear();
	closingErrorWindows_.clear();
	nextErrorWindow_ = 0;
	wasUltActive_ = false;
	isNoiseFadingOut_ = false;
	noiseFadeElapsed_ = 0.0f;
	noiseFadeStartIntensity_ = 0.0f;

	railCamera = std::make_unique<RailCamera>();
	railCamera->Initialize();

	// ステージ
	if (stage == StageId::Tutorial) {
		stageFilePath = "Tutorial";

		rayMarchingSunDir = { 0.02f, -0.17f, 1.0f };
		rayMarchingCloudCoverage = 0.23f;
		rayMarchingCloudBottom = 360.0f;
		rayMarchingCloudTop = -360.0f;
		fogDensity = 0.0f;
	} else if (stage == StageId::Stage1) {
		stageFilePath = "Stage1";

		rayMarchingSunDir = { -0.13f, -0.15f, 1.0f };
		rayMarchingCloudCoverage = 0.16f;
		rayMarchingCloudBottom = 5000.0f;
		rayMarchingCloudTop = 4000.0f;
		fogDensity = 0.005f;
	}

	// レベル
	level = std::make_unique<Level>();
	level->LoadJson(stageFilePath);

	// プリセットの読み込み
	level->LoadRailPresetsJson();
	activeRailGroupName_ = level->GetLevelData()->activeRailCameraGroup;
	// スタート演出中は、レベルの通常ステージ用設定ではなく開始用レールを使う。
	// これを先に切り替えておかないと、前回のレール進行度で終了判定だけが走り得る。
	const auto& railGroups = level->GetLevelData()->railCameraGroups;
	const bool hasStartRailCameraGroup = std::any_of(
		railGroups.begin(), railGroups.end(),
		[](const RailCameraGroupData& group) { return group.groupName == "StartRailCamera"; });
	if (isStartAction && hasStartRailCameraGroup) {
		activeRailGroupName_ = "StartRailCamera";
		level->GetLevelData()->activeRailCameraGroup = activeRailGroupName_;
	}
	CreateLevel();

	// Use an EMPTY + CameraComponent from the level. Keep the previous behavior
	// as a fallback for old levels without a Camera component.
	if (!camera) {
		fallbackCameraObject = std::make_unique<GameObject>("MainCamera");
		fallbackCameraObject->GetTransformComponent()->SetTransform(cameraTransform);
		camera = fallbackCameraObject->AddComponent<CameraComponent>();
		fallbackCameraObject->Initialize();
		cameraObject = fallbackCameraObject.get();
	}

	// シーンで定義した初期位置・回転
	camera->SetTranslate(cameraTransform.translate);
	camera->SetRotate(cameraTransform.rotate);
	camera->SetFovY(fovY_);

	// カメラマネージャ登録
	CameraManager::GetInstance()->AddCamera("main", camera->GetCamera());
	CameraManager::GetInstance()->SetActiveCamera("main");


	// 3Dオブジェクト
	for (int i = 0; i < 2; i++) {
		object[i] = std::make_unique <Object>();
		object[i]->Initialize(camera->GetCamera());
	}

	// 初期化済みの3Dオブジェクトにモデルを紐づける
	object[0]->SetModel("cube.gltf");
	object[1]->SetModel("cube.gltf");

	// 音声再生
	//SoundManager::GetInstance()->Play("bgm");

	// プレイヤー
	playerObject = GameObject::FindByName("Player");
	player = playerObject->GetComponent<Player>();
	playerObject->Initialize();
	player->SetMoveEnabled(false); // プレイヤーの移動を無効化

	// 当たり判定の線
	debugLineNormal = std::make_unique<Line>();
	debugLineNormal->Initialize(camera->GetCamera());
	debugLineNormal->SetColor({ 0.0f, 1.0f, 0.0f, 1.0f }); // 緑色を固定セット

	debugLineHit = std::make_unique<Line>();
	debugLineHit->Initialize(camera->GetCamera());
	debugLineHit->SetColor({ 1.0f, 0.0f, 0.0f, 1.0f }); // 赤色を固定セット

#if defined(ENABLE_PATH_DEBUG_VISUALS)
	pathDebugLine = std::make_unique<Line>();
	pathDebugLine->Initialize(camera->GetCamera());
	pathDebugLine->SetColor({ 0.0f, 0.8f, 1.0f, 1.0f }); // PATH は水色で表示
#endif

	// トレイルエフェクト
	trailEffect = std::make_shared<TrailEffect>();
	trailEffect->Initialize("Resource/trail/trail.png", trailTransform, width, trailMaxLifeTime);

	// フェードイン
	StartFadeIn(isFadeIn, isFadeOut);
	isGlitch = true;
	PostEffect::GetInstance()->SetGlitch(isGlitch);

	// 過去のランキングを読み込んだ上で、今回プレイ分のスコアだけを初期化する。
	auto* scoreManager = ScoreManager::GetInstance();
	scoreManager->LoadJSON("score");
	scoreManager->Initialize();

	// 片手モード
	isOneHand = player->IsOneHand();
	// 目隠しモード
	isBlindfold = player->IsBlindfold();

}

void GamePlayScene::Update(float deltaTime, float unscaledDeltaTime) {
	// 入力取得
	auto input = Input::GetInstance();
	auto keyConfig = KeyConfig::GetInstance();
	// カメラ更新
	CameraManager::GetInstance()->Update();
	// スコア更新
	ScoreManager::GetInstance()->Update();

	trailEffect->Editor();

	// 1. レールカメラの更新（レール上の現在位置・回転を計算）
	// 2. ★ GameObject の座標を RailCamera の制御点として毎フレーム上書き（同期）する
	if (railCamera) {
		RailCameraGroupData& railSettings = GetOrCreateRailCameraGroup(*level->GetLevelData(), activeRailGroupName_);
		railCamera->SetRailSpeed(railSettings.railSpeed);
		railCamera->SetDirectionMode(railSettings.directionMode);
		railCamera->SetTargetPosition(railSettings.targetPosition);
		railCamera->SetTargetObjectName(railSettings.targetObjectName);
		railCamera->points.clear(); // 一旦リセット

		for (size_t index = 0; index < levelObjects.size(); ++index) {
			if (index >= level->GetLevelData()->objects.size() ||
				level->GetLevelData()->objects[index].groupName != activeRailGroupName_) continue;
			const auto& levelObject = levelObjects[index];
			if (auto* railPoint = levelObject->GetComponent<RailPointComponent>(); railPoint && railPoint->IsEnabled() && levelObject->IsActive()) {
				auto* transformComp = levelObject->GetTransformComponent();
				RailPoint p{};
				p.position = transformComp->GetTranslate();
				p.rotate = transformComp->GetRotate();
				railCamera->points.push_back(p);
			}
		}

	}

	// 3. その後、RailCamera自身の更新処理を呼ぶ
	if (railCamera) {
		railCamera->EditorUpdate();
		if (railCamera->GetStartRevision() != lastRailStartRevision_) {
			ResetEnemySpawning();
			lastRailStartRevision_ = railCamera->GetStartRevision();
		}
		const bool isRailActive = railCamera->IsRailActive();

		// レール開始時はデバッグカメラよりレールカメラを優先する。
		if (isRailActive) {
			isDebugCamera = false;
			// Stop Rail Camera で停止した瞬間は、操作可能なデバッグカメラへ戻す。
		}
		wasRailCameraActive = isRailActive;
		railCamera->SetDeltaTime(deltaTime);
		railCamera->Update();
	}

	// 2. レールカメラからベースとなる「座標」と「回転」を取得
	Vector3 basePos = railCamera->GetBasePosition();
	Vector3 baseRot = railCamera->GetBaseRotation();

	// 3. プレイヤーの入力による傾きなどのローカル更新
	player->SetTranslate(basePos);
	player->SetRotate(baseRot);



	// ロックオン処理の為に敵のポインタをまとめて渡す
	std::vector<Enemy*> enemyTargets;
	enemyTargets.reserve(enemies.size() + levelObjects.size());
	for (const auto& enemyObject : enemies) {
		if (auto* enemy = enemyObject->GetComponent<Enemy>()) {
			enemyTargets.push_back(enemy);
		}
	}
	for (const auto& levelObject : levelObjects) {
		if (levelObject->IsActive()) {
			if (auto* enemy = levelObject->GetComponent<Enemy>()) {
				enemyTargets.push_back(enemy);
			}
		}
	}
	player->SetDeltaTime(deltaTime);
	playerObject->Update();

	// デバックカメラ処理
#ifdef USE_IMGUI
	if (isDebugCamera) {
		const Vector2 mousePosition = input->GetMouseScreen();
		const Vector2 gameViewPosition = ImGuiFunction::GetInstance()->GetGameViewPosition();
		const Vector2 gameViewSize = ImGuiFunction::GetInstance()->GetGameViewSize();
		const bool isMouseInGameView = ImGuiFunction::GetInstance()->ShouldDrawDockableWindow("Game") &&
			mousePosition.x >= gameViewPosition.x && mousePosition.x < gameViewPosition.x + gameViewSize.x &&
			mousePosition.y >= gameViewPosition.y && mousePosition.y < gameViewPosition.y + gameViewSize.y;
		// カメラは中ドラッグ／ホイール操作中だけ入力を読む。これにより、カメラを
		// 動かした後に ImGui 側へ移ったマウス操作を DirectInput が継続して扱わない。
		const bool isDebugCameraInputActive = input->IsMouseButtonPressed(2) ||
			input->GetMouseWheel() != 0;
		if (isMouseInGameView && isDebugCameraInputActive) {
			camera->DebugCameraUpdate();
		}
	} else
	#endif
	{
		camera->SetTranslate(player->GetTranslate());
		camera->SetRotate(player->GetRotate());
		camera->Update();
	}
	// DebugCameraUpdate で変更された Transform も含め、コンポーネントを更新する。
	cameraObject->Update();

	// *スポナーの距離判定と敵の更新* //

	// ActiveRailCamera グループごとの設定で、敵スポナーを更新するか決める。
	bool canUpdateSpawners = GetOrCreateRailCameraGroup(
		*level->GetLevelData(), activeRailGroupName_).enableEnemySpawning;

	// エディタカメラ操作中ではない（ゲームプレイ中）場合のみ起動・生成を進める
#ifdef USE_IMGUI
	canUpdateSpawners = canUpdateSpawners && !isDebugCamera;
#endif
#if defined(_DEBUG) || defined(USE_IMGUI)
	spawnDiagnosticStatusTimer -= unscaledDeltaTime;
	if (spawnDiagnosticStatusTimer <= 0.0f) {
		for (const auto& object : levelObjects) {
			if (object->GetName() != "Spawner_3" && object->GetName() != "Spawner_4") continue;
			const auto* spawner = object->GetComponent<EnemySpawnerComponent>();
			char message[384];
			std::snprintf(message, sizeof(message),
				"[SpawnDiag] %s status canUpdate=%d objectActive=%d component=%d enabled=%d triggered=%d index=%zu count=%zu railT=%.3f liveEnemies=%zu\n",
				object->GetName().c_str(), canUpdateSpawners, object->IsActive(), spawner != nullptr,
				spawner && spawner->IsEnabled(), spawner && spawner->IsDiagnosticTriggered(),
				spawner ? spawner->GetDiagnosticIndex() : size_t{ 0 }, spawner ? spawner->GetDiagnosticCount() : size_t{ 0 },
				railCamera->GetRailT(), enemies.size());
			OutputDebugStringA(message);
		}
		spawnDiagnosticStatusTimer = 1.0f;
	}
#endif
	if (canUpdateSpawners) {
		// レールカメラ上のプレイヤー座標（またはカメラ座標）を基準にする
		Vector3 targetPos = player->GetTranslate();

		for (auto& levelObject : levelObjects) {
			auto* spawner = levelObject->GetComponent<EnemySpawnerComponent>();
			if (!spawner || !spawner->IsEnabled() || !levelObject->IsActive()) continue;
			// 一定距離に入ったら起動し、時間経過で敵が生成されて返ってくる
			auto spawnedEnemies = spawner->Spawn(deltaTime, targetPos);

			// 返ってきた敵をシーンの敵リストに移動
			for (auto& newEnemy : spawnedEnemies) {
			#if defined(_DEBUG) || defined(USE_IMGUI)
				if (levelObject->GetName() == "Spawner_3" || levelObject->GetName() == "Spawner_4") {
					spawnDiagnosticOwners[newEnemy.get()] = levelObject->GetName();
				}
			#endif
				enemies.push_back(std::move(newEnemy));
			}
		}
	}

	// カメラの現在の進行度を取得
	float cameraProgress = railCamera->GetRailT();

	// プレイヤー・カメラ・敵の座標が全て確定した後にロックオンを更新する。
	// 描画に使うカメラ行列と同じ行列で照準を投影するため、レール移動中もずれない。
	player->UpdateLockOn(enemyTargets);
	player->UpdateReticle();

	// 当たり判定
	LevelEditorCommon::UpdateEnemyCollisions(*player, enemies, levelObjects);

	// 視野角
	float targetFovY = kDefaultFovY_;
	if (player->IsUltActive()) {
		// リミッター解除中
		targetFovY = kUltFovY_;
	} else if (player->IsAvoidActive()) {
		// 回避中
		targetFovY = kAvoidFovY_;
	}
	// 視野角の補間速度を設定
	if (targetFovY > fovY_) {
		fovSpeed_ = 12.0f;
	} else {
		fovSpeed_ = 1.0f;
	}
	float t = 1.0f - std::exp(-fovSpeed_ * deltaTime);
	fovY_ = Lerp(fovY_, targetFovY, t);
	camera->SetFovY(fovY_);

	// プレイヤーの死亡判定
	auto* deathParticle1 = GameObject::FindByName("DeathParticle1");
	auto* deathParticle2 = GameObject::FindByName("DeathParticle2");
	if (player->IsDeath() && !isDeathAction) {
		railCamera->StopRail();
		isDeathAction = true;
		deathParticleElapsed_ = 0.0f;
		isRadialBlur = true;
		isGrayscale = true;
		// HUD非表示
		HudInactive();
		// 矢印の処理無効化
		player->SetArrowActive(false);
		if (deathParticle1) {
			deathParticle1->SetActive(true);
			if (auto* particle = deathParticle1->GetComponent<ParticleComponent>()) {
				particle->SetLocalOffsetFollowsOwnerRotation(true);
			}
		}
		if (deathParticle2) {
			deathParticle2->SetActive(true);
			if (auto* particle = deathParticle2->GetComponent<ParticleComponent>()) {
				particle->SetLocalOffsetFollowsOwnerRotation(true);
			}
		}
	}

	// デス演出
	if (isDeathAction) {
		deathParticleElapsed_ += deltaTime;

		// 放射線ブラー
		if (blurWidth <= 0.01f) {
			blurWidth += 0.01f / 60.0f;
		}

		// スローモーション
		if (deathSlowTime_ > 0.0f) {
			deathSlowTime_ -= 1.0f / 180.0f;
		}
		SceneManager::GetInstance()->SetTimeScale(deathSlowTime_);
		// グレースケール
		if (grayscaleProgress < 1.0f) {
			grayscaleProgress += 1.0f / 180.0f;
		}

		if (grayscaleProgress >= 0.8f) {
			// ゲームオーバーテキスト
			auto* deathTextObject1 = GameObject::FindByName("GameOverText_1");// 影
			auto* deathTextObject2 = GameObject::FindByName("GameOverText_2");// G
			auto* deathTextObject3 = GameObject::FindByName("GameOverText_3");// A
			auto* deathTextObject4 = GameObject::FindByName("GameOverText_4");// M
			auto* deathTextObject5 = GameObject::FindByName("GameOverText_5");// E
			auto* deathTextObject6 = GameObject::FindByName("GameOverText_6");// O
			auto* deathTextObject7 = GameObject::FindByName("GameOverText_7");// V
			auto* deathTextObject8 = GameObject::FindByName("GameOverText_8");// E
			auto* deathTextObject9 = GameObject::FindByName("GameOverText_9");// R
			deathTextObject2->SetActive(true);
			deathTextObject3->SetActive(true);
			deathTextObject4->SetActive(true);
			deathTextObject5->SetActive(true);
			deathTextObject6->SetActive(true);
			deathTextObject7->SetActive(true);
			deathTextObject8->SetActive(true);
			deathTextObject9->SetActive(true);
			auto* deathText9 = deathTextObject9 ? deathTextObject9->GetComponent<EasingComponent>() : nullptr;

			if (deathText9->IsFinished(0)) {
				deathTextObject1->SetActive(true);
			}

			if (grayscaleProgress >= 1.0f) {
				if (keyConfig->Trigger(InputAction::Decide)) {
					isMonitorOff = true;
				}

				if (isMonitorOff) {
					monitorOffProgress += 1.0f / 20.0f;
					// 同じGamePlaySceneを部分的に再初期化すると、死亡済みの
					// プレイヤーやパーティクルが残る。新しいシーンとして作り直す。
					if (monitorOffProgress >= 1.0f) {
						SceneManager::GetInstance()->ChangeScene(SceneManager::GetInstance()->GetCurrentSceneName());
						return;
					}
				}
			}

		}

		// パーティクル
		if (deathParticle1) {
			if (auto* transform = deathParticle1->GetTransformComponent()) {
				transform->SetTranslate(player->GetTranslate());
				transform->SetRotate(player->GetRotate());
			}
		}
		if (deathParticle2) {
			if (auto* transform = deathParticle2->GetTransformComponent()) {
				transform->SetTranslate(player->GetTranslate());
				transform->SetRotate(player->GetRotate());
			}
		}

	}

	// シーンに存在するすべての敵の更新処理
	for (auto& enemyObject : enemies) {
		if (auto* enemy = enemyObject->GetComponent<Enemy>()) {
			enemy->SetUpdateContext(player->GetTranslate(), cameraProgress);
			enemy->SetPlayerMissileTargets(player->GetBullets());
			enemy->SetDeltaTime(deltaTime);

			// 回避中は誘導されない
			enemy->SetHoming(!player->IsAvoidActive());

			enemyObject->Update();
		}
	}

	// 敵ミサイルの最短到達時間を計算
	shortestMissileTime_ = (std::numeric_limits<float>::max)();

	for (const auto& enemyObject : enemies) {
		auto* missileEnemy = enemyObject->GetComponent<MissileEnemy>();
		if (!missileEnemy || missileEnemy->IsDead()) {
			continue;
		}

		const float timeToImpact =
			missileEnemy->GetShortestTimeToPlayer(player->GetTranslate());

		shortestMissileTime_ = (std::min)(shortestMissileTime_, timeToImpact);
	}

	// 敵ミサイルの警告表示
	if (isMissileWarningActive) {
		auto* warningObject = GameObject::FindByName("MissileWarning");
		auto* missileDistanceObject = GameObject::FindByName("MissileWarningText");
		if (shortestMissileTime_ <= kDodgeWarningTime_) {
			warningObject->SetActive(true);
			missileDistanceObject->SetActive(true);

			auto* missileDistanceText = missileDistanceObject->GetComponent<TextRendererComponent>();
			missileDistanceText->SetText("BREAK!");
		} else if (shortestMissileTime_ <= kMissileWarningTime_) {
			auto* missileDistanceText = missileDistanceObject->GetComponent<TextRendererComponent>();
			missileDistanceText->SetText("WARNING");
		} else {
			warningObject->SetActive(false);
			missileDistanceObject->SetActive(false);
		}
	}

	// レベルオブジェクト
	for (auto& object : levelObjects) {
		if (auto* railMovement = object->GetComponent<ObjectRailMovementComponent>()) {
			railMovement->SetDeltaTime(deltaTime);
		}
		if (auto* easing = object->GetComponent<EasingComponent>()) {
			easing->SetDeltaTime(deltaTime, unscaledDeltaTime);
		}
		if (object.get() == playerObject) {
			continue; // 操作対象プレイヤーは上で一度だけ更新する。
		}
		if (object.get() == cameraObject) {
			continue; // 通常カメラは入力反映直後に一度だけ更新する。
		}
		if (auto* enemy = object->GetComponent<Enemy>()) {
			enemy->SetUpdateContext(player->GetTranslate(), cameraProgress);
			enemy->SetPlayerMissileTargets(player->GetBullets());
			enemy->SetDeltaTime(deltaTime);
		}
		object->Update();
	}

	// 強化状態の更新
	const bool ultActive = player->IsUltActive();
	if (ultActive && !wasUltActive_) {
		colorFadeStart_ = cgColorFilter;
		colorFadeTarget_ = ultActive
			? Vector3{ 1.0f, 0.6f, 0.6f }  // 強化中：赤系
		: Vector3{ 1.0f, 1.0f, 1.f }; // 通常時：緑系

		colorFadeElapsed_ = 0.0f;
		isColorFading_ = true;

		isNoiseFadingOut_ = false;
		isRandomNoise = true;
		randomNoiseIntensity = 0.2f;
		errorWindows_.clear();
		nextErrorWindow_ = 0;
		static std::mt19937 randomEngine{ std::random_device{}() };
		for (int i = 0; i < 5; ++i) {
			auto window = errorWindowTemplate_.Instantiate("UltErrorWindow_" + std::to_string(i + 1));
			if (!window) break;
			window->SetActive(false);
			auto* rect = window->GetComponent<RectTransformComponent>();
			auto* sprite = window->GetComponent<SpriteRendererComponent>();
			if (rect && sprite) {
				const Vector2 size = sprite->GetSize();
				const Vector2 scale = rect->GetScale();
				const float halfWidth = (std::min)(960.0f, std::abs(size.x * scale.x) * 0.5f);
				const float halfHeight = (std::min)(540.0f, std::abs(size.y * scale.y) * 0.5f);
				std::uniform_real_distribution<float> x(halfWidth, 1920.0f - halfWidth);
				std::uniform_real_distribution<float> y(halfHeight, 1080.0f - halfHeight);
				const Vector2 original = rect->GetPosition();
				const Vector2 position{ x(randomEngine), y(randomEngine) };
				rect->SetPosition(position);
				if (auto* easing = window->GetComponent<EasingComponent>()) {
					for (size_t settingIndex = 0; settingIndex < easing->GetSettings().size(); ++settingIndex) {
						EasingData setting = easing->GetSettings()[settingIndex];
						setting.startPosition.x += position.x - original.x;
						setting.startPosition.y += position.y - original.y;
						setting.goalPosition.x += position.x - original.x;
						setting.goalPosition.y += position.y - original.y;
						if (settingIndex == 0) setting.duration = (std::min)(setting.duration, 0.4f);
						setting.loop = false;
						easing->SetSettings(settingIndex, setting);
					}
				}
			}
			errorWindows_.push_back(std::move(window));
		}
	}

	if (ultActive) {
		if (player->GetUltActiveTimerMax() - player->GetUltActiveTimer() >= 0.5f) {
			randomNoiseIntensity = 0.05f;
		}

		PostEffect::GetInstance()->SetGlitch(true);
		PostEffect::GetInstance()->SetGlitchIntensity(glitchIntensity);
		PostEffect::GetInstance()->SetGlitchWaveSpeed(glitchWaveSpeed);
		PostEffect::GetInstance()->SetGlitchWaveThreshold(glitchWaveThreshold);

		for (auto& window : errorWindows_) {
			if (auto* easing = window->GetComponent<EasingComponent>()) {
				easing->SetDeltaTime(deltaTime, unscaledDeltaTime);
			}
			window->Update();
		}
		if (nextErrorWindow_ < errorWindows_.size()) {
			auto& window = errorWindows_[nextErrorWindow_];
			auto* easing = window->GetComponent<EasingComponent>();
			if (!window->IsActive()) {
				window->SetActive(true);
				if (easing) {
					easing->Play(0);
					easing->SetDeltaTime(0.0f, 0.0f);
				}
				window->Update();
			}
			if (!easing || easing->IsFinished(0)) ++nextErrorWindow_;
		}
	} else {
		if (wasUltActive_) {
			if (!errorWindows_.empty()) {
				ClosingErrorWindows closing;
				closing.windows = std::move(errorWindows_);
				closingErrorWindows_.push_back(std::move(closing));
			}
			nextErrorWindow_ = 0;
			isNoiseFadingOut_ = true;
			noiseFadeElapsed_ = 0.0f;
			noiseFadeStartIntensity_ = (std::max)(0.0f, randomNoiseIntensity);

			colorFadeStart_ = cgColorFilter;
			colorFadeTarget_ = ultActive
				? Vector3{ 1.0f, 0.6f, 0.6f }  // 強化中：赤系
			: Vector3{ 1.0f, 1.0f, 1.0f }; // 通常時：緑系

			colorFadeElapsed_ = 0.0f;
			isColorFading_ = true;
		}
		PostEffect::GetInstance()->SetGlitch(false);
		if (isNoiseFadingOut_) {
			constexpr float kNoiseFadeDuration = 1.0f;
			noiseFadeElapsed_ += (std::max)(0.0f, deltaTime);
			const float progress = (std::min)(noiseFadeElapsed_ / kNoiseFadeDuration, 1.0f);
			randomNoiseIntensity = noiseFadeStartIntensity_ * (1.0f - progress);

			// カラーグレーディング変化
			const Vector3 startColor = { 1.0f, 0.6f, 0.6f };
			const Vector3 endColor = { 0.6f, 1.0f, 0.6f };

			cgColorFilter = {
				startColor.x + (endColor.x - startColor.x) * progress,
				startColor.y + (endColor.y - startColor.y) * progress,
				startColor.z + (endColor.z - startColor.z) * progress
			};

			if (progress >= 1.0f) {
				isNoiseFadingOut_ = false;
				isRandomNoise = false;
			}
		}
	}

	if (isColorFading_) {
		constexpr float kColorFadeDuration = 1.0f;

		colorFadeElapsed_ += (std::max)(0.0f, deltaTime);
		const float t = (std::min)(colorFadeElapsed_ / kColorFadeDuration, 1.0f);

		cgColorFilter = {
			colorFadeStart_.x + (colorFadeTarget_.x - colorFadeStart_.x) * t,
			colorFadeStart_.y + (colorFadeTarget_.y - colorFadeStart_.y) * t,
			colorFadeStart_.z + (colorFadeTarget_.z - colorFadeStart_.z) * t
		};

		if (t >= 1.0f) {
			isColorFading_ = false;
		}
	}

	wasUltActive_ = ultActive; // 既存の行

	// Each finished boost keeps its own closing sequence, including on reactivation.
	for (auto& closing : closingErrorWindows_) {
		for (auto& window : closing.windows) {
			if (auto* easing = window->GetComponent<EasingComponent>()) {
				easing->SetDeltaTime(deltaTime, unscaledDeltaTime);
			}
			window->Update();
		}
		while (closing.index < closing.windows.size()) {
			auto& window = closing.windows[closing.index];
			if (!window->IsActive()) {
				++closing.index;
				continue;
			}
			auto* easing = window->GetComponent<EasingComponent>();
			if (!closing.easingStarted) {
				if (!easing) {
					window->SetActive(false);
					++closing.index;
					continue;
				}
				easing->SetPlaying(false);
				if (!easing->Play(1)) {
					window->SetActive(false);
					++closing.index;
					continue;
				}
				closing.easingStarted = true;
			}
			if (easing->IsPlaying(1)) break;
			window->SetActive(false);
			closing.easingStarted = false;
			++closing.index;
		}
	}
	std::erase_if(closingErrorWindows_, [](const ClosingErrorWindows& closing) {
		return closing.index >= closing.windows.size();
		});

	auto* scoreObject = GameObject::FindByName("ScoreValueText");
	auto* comboObject = GameObject::FindByName("ComboText");
	auto* comboValueObject = GameObject::FindByName("ComboValueText");
	auto* killScoreObject = GameObject::FindByName("KillScore");
	auto* ratingObject = GameObject::FindByName("Rating");
	auto* ratingScoreObject = GameObject::FindByName("RatingScore");

	if (comboObject && killScoreObject && comboObject->IsActive() && ratingObject->IsActive() && killScoreObject->IsActive() && ratingScoreObject->IsActive() && !isScoreAction) {
		isScoreAction = true;
		isScoreEasing_ = false;
		scoreActiveTime_ = 1.0f; // スコア演出の表示時間をリセット
	}

	// スコアの更新
	if (scoreObject) {
		if (auto* scoreText = scoreObject->GetComponent<TextRendererComponent>()) {
			scoreText->SetText(std::to_string(ScoreManager::GetInstance()->GetScore()));
		}
	}

	if (isScoreAction && comboObject && comboValueObject && killScoreObject) {
		if (scoreActiveTime_ > 0.0f) {
			scoreActiveTime_ -= deltaTime;
		}

		// コンボの更新
		if (auto* comboValueText = comboValueObject->GetComponent<TextRendererComponent>()) {
			comboValueText->SetText(std::to_string(ScoreManager::GetInstance()->GetCombo()));
		}

		// キルスコアの更新
		if (auto* killScoreText = killScoreObject->GetComponent<TextRendererComponent>()) {
			killScoreText->SetText(std::to_string(ScoreManager::GetInstance()->GetKillScore()));
		}
		// 評価テキストは演出終了時ではなく、撃破された同じフレームで更新する。
		if (auto* ratingText = ratingObject->GetComponent<TextRendererComponent>()) {
			ratingText->SetText(ScoreManager::GetInstance()->GetRating());
		}
		if (auto* ratingScoreText = ratingScoreObject->GetComponent<TextRendererComponent>()) {
			ratingScoreText->SetText(std::to_string(ScoreManager::GetInstance()->GetRatingScore()));
		}

		// スコア演出の終了演出
		if (scoreActiveTime_ <= 0.0f) {
			auto* comboEasing = comboObject->GetComponent<EasingComponent>();
			auto* comboValueEasing = comboValueObject->GetComponent<EasingComponent>();
			auto* killScoreEasing = killScoreObject->GetComponent<EasingComponent>();
			auto* ratingEasing = ratingObject->GetComponent<EasingComponent>();
			auto* ratingScoreEasing = ratingScoreObject->GetComponent<EasingComponent>();

			// IsPlaying() は状態確認だけなので、終了用（2番目）の設定を一度だけ明示的に再生する。
			if (!isScoreEasing_ && comboEasing && comboValueEasing && killScoreEasing && ratingEasing && ratingScoreEasing) {
				comboEasing->Play(1);
				comboValueEasing->Play(1);
				killScoreEasing->Play(1);
				ratingEasing->Play(1);
				ratingScoreEasing->Play(1);
				isScoreEasing_ = true;
			}

			if (!comboEasing || !comboValueEasing || !killScoreEasing || !ratingEasing || !ratingScoreEasing ||
				(isScoreEasing_ && comboEasing->IsFinished(1) && comboValueEasing->IsFinished(1) && killScoreEasing->IsFinished(1) && ratingEasing->IsFinished(1) && ratingScoreEasing->IsFinished(1))) {
				isScoreAction = false;
				isScoreEasing_ = false;
				comboObject->SetActive(false);
				comboValueObject->SetActive(false);
				killScoreObject->SetActive(false);
				ratingObject->SetActive(false);
				ratingScoreObject->SetActive(false);
			}

			// キルスコアの更新
			if (auto* killScoreText = killScoreObject->GetComponent<TextRendererComponent>()) {
				killScoreText->SetText(std::to_string(ScoreManager::GetInstance()->GetKillScore()));
			}

			// キル速度評価の更新
			if (auto* ratingText = ratingObject->GetComponent<TextRendererComponent>()) {
				ratingText->SetText(ScoreManager::GetInstance()->GetRating());
			}
			// キル速度評価スコアの更新
			if (auto* ratingScoreText = ratingScoreObject->GetComponent<TextRendererComponent>()) {
				ratingScoreText->SetText(std::to_string(ScoreManager::GetInstance()->GetRatingScore()));
			}

			// スコア演出の終了演出
			if (scoreActiveTime_ <= 0.0f) {
				auto* comboEasing = comboObject->GetComponent<EasingComponent>();
				auto* comboValueEasing = comboValueObject->GetComponent<EasingComponent>();
				auto* killScoreEasing = killScoreObject->GetComponent<EasingComponent>();
				auto* ratingEasing = ratingObject->GetComponent<EasingComponent>();
				auto* ratingScoreEasing = ratingScoreObject->GetComponent<EasingComponent>();

				// IsPlaying() は状態確認だけなので、終了用（2番目）の設定を一度だけ明示的に再生する。
				if (!isScoreEasing_ && comboEasing && comboValueEasing && killScoreEasing && ratingEasing && ratingScoreEasing) {
					comboEasing->Play(1);
					comboValueEasing->Play(1);
					killScoreEasing->Play(1);
					ratingEasing->Play(1);
					ratingScoreEasing->Play(1);
					isScoreEasing_ = true;
				}

				if (!comboEasing || !comboValueEasing || !killScoreEasing ||
					(isScoreEasing_ && comboEasing->IsFinished(1) && comboValueEasing->IsFinished(1) && killScoreEasing->IsFinished(1)) && ratingEasing->IsFinished(1) && ratingScoreEasing->IsFinished(1)) {
					isScoreAction = false;
					isScoreEasing_ = false;
					comboObject->SetActive(false);
					comboValueObject->SetActive(false);
					killScoreObject->SetActive(false);
					ratingObject->SetActive(false);
					ratingScoreObject->SetActive(false);
				}
			}
		}
	}

	// スタート演出

	// HUDの演出
	if (isStartAction) {
		auto* reticle_1 = GameObject::FindByName("reticle_1");
		auto* reticle_2 = GameObject::FindByName("reticle_2");
		auto* reticle_3 = GameObject::FindByName("reticle_3");
		auto* monitor_1 = GameObject::FindByName("monitor_1");

		auto* reticle_1Easing = reticle_1->GetComponent<EasingComponent>();
		auto* reticle_2Easing = reticle_2->GetComponent<EasingComponent>();
		auto* reticle_3Easing = reticle_3->GetComponent<EasingComponent>();

		if (!isGlitch) {
			reticle_1->SetActive(true);
		}
		if (reticle_1Easing && !reticle_1Easing->IsPlaying()) {
			reticle_2->SetActive(true);
		}
		if (reticle_2Easing && !reticle_2Easing->IsPlaying()) {
			reticle_3->SetActive(true);
		}

		// グリッチノイズ
		//if (isGlitch) {
		//	if (glitchIntensity > 0.0f) {
		//		glitchIntensity -= 1.0f / fadeTime;
		//	} else {
		//		isGlitch = false;
		//		PostEffect::GetInstance()->SetGlitch(isGlitch);
		//	}
		//	PostEffect::GetInstance()->SetGlitchIntensity(glitchIntensity);
		//}

		if (reticle_3Easing && !reticle_3Easing->IsPlaying() && !StartRailFirst_ && !railCamera->IsRailActive()) {
			railCamera->StartRail();
			StartRailFirst_ = railCamera->IsRailActive();
			if (StartRailFirst_) {
				isRadialBlur = true;
			}
			fadeTime = 30.0f;
		}

		const std::string& groupName = level->GetLevelData()->activeRailCameraGroup;

		if (groupName == "StartRailCamera") {
			if (railCamera->IsRailActive()) {
				// 放射線ブラー
				if (blurWidth <= 0.01f) {
					blurWidth += 0.01f / 60.0f;
				}
			}

			// レールを開始できなかった場合や開始前の古い進行度では、
			// スタート演出を終了させない。
			if (StartRailFirst_ && railCamera->GetRailT() >= 3.5f) {
				if (intensity <= 0.0f) {
					// そのままステージに切り換え
					activeRailGroupName_ = "StageRailCamera";
					level->GetLevelData()->activeRailCameraGroup = activeRailGroupName_;
					railCamera->StopRail();

					railCamera->StartRail();
					player->SetMoveEnabled(true); // プレイヤーの移動を有効化
					isStartAction = false;
					isRadialBlur = false;
					blurWidth = 0.0f;


					StartFadeIn(isFadeIn, isFadeOut);
				} else {
					// フェードアウト
					StartFadeOut(isFadeIn, isFadeOut);
				}

			}
		}

		// スキップ処理
		if (isSkipStartAction) {
			// そのままステージに切り換え
			activeRailGroupName_ = "StageRailCamera";
			level->GetLevelData()->activeRailCameraGroup = activeRailGroupName_;
			ResetEnemySpawning();

			railCamera->StartRail();
			player->SetMoveEnabled(true); // プレイヤーの移動を有効化
			isStartAction = false;
			isRadialBlur = false;
			blurWidth = 0.0f;
			isGlitch = false;
			PostEffect::GetInstance()->SetGlitch(isGlitch);
			fadeTime = 30.0f;

			// HUDを表示
			reticle_1->SetActive(true);
			reticle_2->SetActive(true);
			reticle_3->SetActive(true);

			StartFadeIn(isFadeIn, isFadeOut);
		}
	}

	// チュートリアル
	if (stage == StageId::Tutorial) {
		auto* cameraMissionText = GameObject::FindByName("CameraMissionText");
		auto* shotMissionText = GameObject::FindByName("ShotMissionText");
		auto* missileMissionText = GameObject::FindByName("MissileMissionText");
		auto* avoidMissionText = GameObject::FindByName("AvoidMissionText");
		auto* ultMissionText = GameObject::FindByName("UltMissionText");

		auto* cameraIconMouse = GameObject::FindByName("CameraIconMouse");
		auto* shotIconMouse = GameObject::FindByName("ShotIconMouse");
		auto* missileIconMouse = GameObject::FindByName("MissileIconMouse");
		auto* avoidIconMouse = GameObject::FindByName("AvoidIconMouse");
		auto* ultIconMouse = GameObject::FindByName("UltIconMouse");

		auto* cameraIconPad = GameObject::FindByName("CameraIconPad");
		auto* shotIconPad = GameObject::FindByName("ShotIconPad");
		auto* missileIconPad = GameObject::FindByName("MissileIconPad");
		auto* avoidIconPad_L = GameObject::FindByName("AvoidIconPad_L");
		auto* avoidIconPad_R = GameObject::FindByName("AvoidIconPad_R");
		auto* ultIconPad_L = GameObject::FindByName("UltIconPad_L");
		auto* ultIconPad_R = GameObject::FindByName("UltIconPad_R");



		if (input->GetInputState() == Keyboard) {
			ActiveSwicth(cameraIconMouse, tutorialState == CameraAction);
			ActiveSwicth(shotIconMouse, tutorialState == ShotAction);
			ActiveSwicth(missileIconMouse, tutorialState == MissileAction);
			ActiveSwicth(avoidIconMouse, tutorialState == AvoidAction);
			ActiveSwicth(ultIconMouse, tutorialState == UltAction);

			ActiveSwicth(cameraIconPad, false);
			ActiveSwicth(shotIconPad, false);
			ActiveSwicth(missileIconPad, false);
			ActiveSwicth(avoidIconPad_L, false);
			ActiveSwicth(avoidIconPad_R, false);
			ActiveSwicth(ultIconPad_L, false);
			ActiveSwicth(ultIconPad_R, false);
		}
		if (input->GetInputState() == Pad) {
			ActiveSwicth(cameraIconMouse, false);
			ActiveSwicth(shotIconMouse, false);
			ActiveSwicth(missileIconMouse, false);
			ActiveSwicth(avoidIconMouse, false);
			ActiveSwicth(ultIconMouse, false);

			ActiveSwicth(cameraIconPad, tutorialState == CameraAction);
			ActiveSwicth(shotIconPad, tutorialState == ShotAction);
			ActiveSwicth(missileIconPad, tutorialState == MissileAction);
			ActiveSwicth(avoidIconPad_L, tutorialState == AvoidAction);
			ActiveSwicth(avoidIconPad_R, tutorialState == AvoidAction);
			ActiveSwicth(ultIconPad_L, tutorialState == UltAction);
			ActiveSwicth(ultIconPad_R, tutorialState == UltAction);
		}

		if (isActionClear) {
			auto* cameraText = GameObject::FindByName("CameraText");
			auto* shotText = GameObject::FindByName("ShotText");
			auto* missileText = GameObject::FindByName("MissileText");
			auto* avoidText = GameObject::FindByName("AvoidText");
			auto* ultText = GameObject::FindByName("UltText");
			auto* frameText = GameObject::FindByName("Frame");
			auto* missionFrameText = GameObject::FindByName("MissionFrame");

			ActiveSwicth(cameraText, tutorialState == CameraAction);
			ActiveSwicth(shotText, tutorialState == ShotAction);
			ActiveSwicth(missileText, tutorialState == MissileAction);
			ActiveSwicth(avoidText, tutorialState == AvoidAction);
			ActiveSwicth(ultText, tutorialState == UltAction);
			ActiveSwicth(frameText, tutorialState != Clear);

			ActiveSwicth(cameraMissionText, tutorialState == CameraAction);
			ActiveSwicth(shotMissionText, tutorialState == ShotAction);
			ActiveSwicth(missileMissionText, tutorialState == MissileAction);
			ActiveSwicth(avoidMissionText, tutorialState == AvoidAction);
			ActiveSwicth(ultMissionText, tutorialState == UltAction);
			ActiveSwicth(missionFrameText, tutorialState != Clear);

			// 操作を制限
			if (tutorialState == ShotAction || tutorialState == UltAction) {
				player->SetShotEnabled(true);
			} else {
				player->SetShotEnabled(false);
			}
			if (tutorialState == MissileAction || tutorialState == UltAction) {
				player->SetMissileEnabled(true);
			} else {
				player->SetMissileEnabled(false);
			}
			player->SetUltEnabled(tutorialState == UltAction);

			// ロックオン完了時間
			if (tutorialState == CameraAction) {
				player->SetRequiredLockOnTime(kClearlockOnTime);
			} else {
				player->SetRequiredLockOnTime(2.0f);
			}

			isActionClear = false;

		} else {
			switch (tutorialState) {
			case CameraAction:
			if (railCamera->GetRailT() >= restartDistance[0]) {
				if (player->GetLockOnTimer() >= kClearlockOnTime) {
					tutorialState = ShotAction;
					isActionClear = true;
				} else {
					railCamera->StartRail();
				}
			}
			if (player->GetLockOnTimer() >= kClearlockOnTime) {
				auto* missionText = cameraMissionText->GetComponent<TextRendererComponent>();
				if (missionText) {
					missionText->SetColor({ 1.0f,1.0f,0.0f,1.0f });
				}

			}
			break;

			case ShotAction:
			for (const auto& enemyObject : enemies) {
				auto* enemy = enemyObject->GetComponent<Enemy>();
				if (enemy && enemy->IsDefeated()) {
					isEnemyKill = true;

					auto* missionText = shotMissionText->GetComponent<TextRendererComponent>();
					if (missionText) {
						missionText->SetColor({ 1.0f,1.0f,0.0f,1.0f });
					}
				}
			}

			if (railCamera->GetRailT() >= restartDistance[1]) {
				if (isEnemyKill) {
					tutorialState = MissileAction;
					isActionClear = true;
					isEnemyKill = false;
				} else {
					railCamera->StartRail(restartDistance[0]);
				}
			}
			break;

			case MissileAction:
			for (const auto& enemyObject : enemies) {
				auto* enemy = enemyObject->GetComponent<Enemy>();
				if (enemy && enemy->IsDefeated()) {
					isEnemyKill = true;

					auto* missionText = missileMissionText->GetComponent<TextRendererComponent>();
					if (missionText) {
						missionText->SetColor({ 1.0f,1.0f,0.0f,1.0f });
					}
				}
			}

			if (railCamera->GetRailT() >= restartDistance[2]) {
				if (isEnemyKill) {
					tutorialState = AvoidAction;
					isActionClear = true;
					isEnemyKill = false;
				} else {
					railCamera->StartRail(restartDistance[1]);
				}
			}
			break;

			case AvoidAction:
			if (railCamera->GetRailT() >= restartDistance[3]) {
				if (player->GetHp() == player->GetMaxHp()) {
					tutorialState = UltAction;
					isActionClear = true;
				} else {
					railCamera->StartRail(restartDistance[2]);
					player->SetHp(player->GetMaxHp());
				}
			}

			if (player->GetHp() == player->GetMaxHp()) {
				auto* missionText = avoidMissionText->GetComponent<TextRendererComponent>();
				if (missionText) {
					missionText->SetColor({ 1.0f,1.0f,0.0f,1.0f });
				}
			} else {
				auto* missionText = avoidMissionText->GetComponent<TextRendererComponent>();
				if (missionText) {
					missionText->SetColor({ 0.58f,0.58f,1.0f,1.0f });
				}
			}
			break;

			case UltAction:
			if (player->IsUltActive()) {
				isUltActive = true;
				auto* missionText = ultMissionText->GetComponent<TextRendererComponent>();
				if (missionText) {
					missionText->SetColor({ 1.0f,1.0f,0.0f,1.0f });
				}
			}

			if (railCamera->GetRailT() >= restartDistance[4]) {
				if (isUltActive) {
					tutorialState = Clear;
					isActionClear = true;
					isUltActive = false;
				} else {
					railCamera->StartRail(restartDistance[3]);
				}
			}
			break;

			case Clear:
			isClearAction = true;
			break;

			};
		}
	}

	// クリア演出
	for (const auto& enemyObject : enemies) {
		auto* boss = enemyObject->GetComponent<EnemyBoss>();
		if (boss && boss->IsDefeated()) {
			isClearAction = true;
			break;
		}
	}

	// 残骸
	if (!isDebrisActive) {
		for (const auto& enemyObject : enemies) {
			auto* fighterJet = enemyObject->GetComponent<FighterJet>();
			if (fighterJet && fighterJet->IsDefeated()) {
				if (auto* debris = GameObject::FindByName("FighterJet_Death")) {
					debris->SetActive(true);
					if (auto* debrisTransform = debris->GetComponent<TransformComponent>()) {
						debrisTransform->SetTranslate(fighterJet->GetTransform().translate);
						debrisTransform->SetRotate(fighterJet->GetTransform().rotate);
						debrisTransform->SetScale(fighterJet->GetTransform().scale);
					}
					debrisActiveTime = 1.0f;
					isDebrisActive = true;
				}
			}

			auto* machineGun = enemyObject->GetComponent<MachineGun>();
			if (machineGun && machineGun->IsDefeated()) {
				if (auto* debris = GameObject::FindByName("MachineGun_Death")) {
					debris->SetActive(true);
					if (auto* debrisTransform = debris->GetComponent<TransformComponent>()) {
						debrisTransform->SetTranslate(machineGun->GetTransform().translate);
						debrisTransform->SetRotate(machineGun->GetTransform().rotate);
						debrisTransform->SetScale(machineGun->GetTransform().scale);
					}
					debrisActiveTime = 1.0f;
					isDebrisActive = true;
				}
			}
		}
	} else {
		// 持続時間
		if (debrisActiveTime > 0.0f) {
			debrisActiveTime -= deltaTime;
		} else {
			isDebrisActive = false;
		}

		if (auto* debris = GameObject::FindByName("FighterJet_Death")) {
			if (auto* debrisTransform = debris->GetComponent<TransformComponent>()) {
				Vector3 rotation = debrisTransform->GetRotate();
				rotation.z = std::remainder(
					rotation.z + 6.28f * deltaTime,
					2.0f * 3.14f);
				debrisTransform->SetRotate(rotation);
			}

			// 持続時間
			if (debrisActiveTime <= 0.0f) {
				debris->SetActive(false);
			}
		}

		if (auto* debris = GameObject::FindByName("MachineGun_Death")) {
			// 持続時間
			if (debrisActiveTime <= 0.0f) {
				debris->SetActive(false);
			}
		}
	}

	// 終点でセレクト
	if (activeRailGroupName_ == "StageRailCamera") {
		if (railCamera->IsRailFinished()) {
			// SceneManager::GetInstance()->ChangeScene("SELECT");
		}
	}

	if (isClearAction) {
		if (activeRailGroupName_ == "StageRailCamera") {
			if (clearActiveTime_ > 0.0f) {
				clearActiveTime_ -= 1.0f / 60.0f;

				// テキスト
				auto* missionclearObject1 = GameObject::FindByName("ClearText_1");

				if (clearActiveTime_ <= 1.0f) {
					// フェードアウト
					StartFadeOut(isFadeIn, isFadeOut);

					// プレイヤーの強化状態を解除
					player->SetUltActive(false);

					// HUD非表示
					HudInactive();
					// 矢印の処理無効化
					player->SetArrowActive(false);

				}
			} else {
				// クリア演出の開始
				activeRailGroupName_ = "Clear";
				level->GetLevelData()->activeRailCameraGroup = activeRailGroupName_;
				railCamera->StartRail();
				clearTextIndex_ = 12;
				clearTextCompleted_ = false;

				// プレイヤーの移動を無効化
				player->SetMoveEnabled(false);
				player->ResetRailOffset();

				// 非表示にする
				auto* cockpit = GameObject::FindByName("cockpit");
				ActiveSwicth(cockpit, false);

			}
		} else if (activeRailGroupName_ == "Clear") {
			auto* clearPlayerObject = GameObject::FindByName("ClearPlayer");
			if (clearPlayerObject) {
				clearPlayerObject->SetActive(true);

				if (railCamera->GetRailT() >= 2.0f && !clearTextCompleted_) {
					// イージングの更新は次フレームに行われるため、待機ループを作らず
					// 1文字ずつ有効化する。
					if (clearTextIndex_ > 0) {
						auto* missionClearObject = GameObject::FindByName(
							"MissionClear_" + std::to_string(clearTextIndex_));
						if (!missionClearObject) {
							--clearTextIndex_;
						} else {
							missionClearObject->SetActive(true);
							auto* easing = missionClearObject->GetComponent<EasingComponent>();
							if (!easing || easing->GetProgress() >= 0.2f) {
								--clearTextIndex_;
							}
						}
					}

					if (clearTextIndex_ == 0) {
						clearTextCompleted_ = true;
					}

				}

				if (clearTextCompleted_ && railCamera->GetRailT() >= 4.0f) {
					// テキストを非表示にする
					for (int i = 1; i <= 12; ++i) {
						auto* missionClearObject = GameObject::FindByName(
							"MissionClear_" + std::to_string(i));
						if (missionClearObject) {
							missionClearObject->SetActive(false);
						}
					}

					// フェードアウト
					StartFadeOut(isFadeIn, isFadeOut);
				} else {
					// フェードイン
					StartFadeIn(isFadeIn, isFadeOut);
				}

				auto* clearPlayerAnimation = clearPlayerObject->GetComponent<ObjectRailMovementComponent>();
				if (clearPlayerAnimation && !clearPlayerAnimation->IsPlaying()) {
					if (stage != StageId::Tutorial) {
						// スコアを保存
						ScoreManager::GetInstance()->AddHighScore("PLAYER", ScoreManager::GetInstance()->GetScore());
						ScoreManager::GetInstance()->SaveJSON("score");

						// リザルト画面へ遷移
						SceneManager::GetInstance()->ChangeScene("RESULTS");
					} else {
						// セレクト画面へ遷移
						SceneManager::GetInstance()->ChangeScene("SELECT");
					}
				}
			}
		}
	}

	// ポーズ
	auto* menuObject = GameObject::FindByName("MenuText");
	auto* retryText_1 = GameObject::FindByName("RetryText_1");
	auto* systemText_1 = GameObject::FindByName("SystemText_1");
	auto* selectText_1 = GameObject::FindByName("SelectText_1");
	auto* titleText_1 = GameObject::FindByName("TitleText_1");
	auto* sensitivityText_1 = GameObject::FindByName("SensitivityText_1");
	auto* bgmText_1 = GameObject::FindByName("BgmText_1");
	auto* seText_1 = GameObject::FindByName("SeText_1");
	auto* oneHandText_1 = GameObject::FindByName("OneHandText_1");
	auto* oneHandOnText_1 = GameObject::FindByName("OneHandOnText_1");
	auto* oneHandOffText_1 = GameObject::FindByName("OneHandOffText_1");
	auto* blindfoldText_1 = GameObject::FindByName("BlindfoldText_1");
	auto* blindfoldOnText_1 = GameObject::FindByName("BlindfoldOnText_1");
	auto* blindfoldOffText_1 = GameObject::FindByName("BlindfoldOffText_1");
	auto* sensitivityGauge_1 = GameObject::FindByName("SensitivityGauge_1");
	auto* bgmGauge_1 = GameObject::FindByName("BgmGauge_1");
	auto* seGauge_1 = GameObject::FindByName("SeGauge_1");

	auto* retryText_2 = GameObject::FindByName("RetryText_2");
	auto* systemText_2 = GameObject::FindByName("SystemText_2");
	auto* selectText_2 = GameObject::FindByName("SelectText_2");
	auto* titleText_2 = GameObject::FindByName("TitleText_2");
	auto* sensitivityText_2 = GameObject::FindByName("SensitivityText_2");
	auto* bgmText_2 = GameObject::FindByName("BgmText_2");
	auto* seText_2 = GameObject::FindByName("SeText_2");
	auto* oneHandText_2 = GameObject::FindByName("OneHandText_2");
	auto* oneHandOnText_2 = GameObject::FindByName("OneHandOnText_2");
	auto* oneHandOffText_2 = GameObject::FindByName("OneHandOffText_2");
	auto* blindfoldText_2 = GameObject::FindByName("BlindfoldText_2");
	auto* blindfoldOnText_2 = GameObject::FindByName("BlindfoldOnText_2");
	auto* blindfoldOffText_2 = GameObject::FindByName("BlindfoldOffText_2");
	auto* sensitivityGauge_2 = GameObject::FindByName("SensitivityGauge_2");
	auto* bgmGauge_2 = GameObject::FindByName("BgmGauge_2");
	auto* seGauge_2 = GameObject::FindByName("SeGauge_2");

	auto* menuEasing = menuObject->GetComponent<EasingComponent>();
	auto* retryEasing_1 = retryText_1->GetComponent<EasingComponent>();
	auto* systemEasing_1 = systemText_1->GetComponent<EasingComponent>();
	auto* selectEasing_1 = selectText_1->GetComponent<EasingComponent>();
	auto* titleEasing_1 = titleText_1->GetComponent<EasingComponent>();
	auto* sensitivityEasing_1 = sensitivityText_1->GetComponent<EasingComponent>();
	auto* bgmEasing_1 = bgmText_1->GetComponent<EasingComponent>();
	auto* seEasing_1 = seText_1->GetComponent<EasingComponent>();
	auto* oneHandEasing_1 = oneHandText_1->GetComponent<EasingComponent>();
	auto* oneHandOnEasing_1 = oneHandOnText_1->GetComponent<EasingComponent>();
	auto* oneHandOffEasing_1 = oneHandOffText_1->GetComponent<EasingComponent>();
	auto* blindfoldEasing_1 = blindfoldText_1->GetComponent<EasingComponent>();
	auto* blindfoldOnEasing_1 = blindfoldOnText_1->GetComponent<EasingComponent>();
	auto* blindfoldOffEasing_1 = blindfoldOffText_1->GetComponent<EasingComponent>();
	auto* sensitivityGaugeEasing_1 = sensitivityGauge_1->GetComponent<EasingComponent>();
	auto* bgmGaugeEasing_1 = bgmGauge_1->GetComponent<EasingComponent>();
	auto* seGaugeEasing_1 = seGauge_1->GetComponent<EasingComponent>();

	auto* retryEasing_2 = retryText_2->GetComponent<EasingComponent>();
	auto* systemEasing_2 = systemText_2->GetComponent<EasingComponent>();
	auto* selectEasing_2 = selectText_2->GetComponent<EasingComponent>();
	auto* titleEasing_2 = titleText_2->GetComponent<EasingComponent>();
	auto* sensitivityEasing_2 = sensitivityText_2->GetComponent<EasingComponent>();
	auto* bgmEasing_2 = bgmText_2->GetComponent<EasingComponent>();
	auto* seEasing_2 = seText_2->GetComponent<EasingComponent>();
	auto* oneHandEasing_2 = oneHandText_2->GetComponent<EasingComponent>();
	auto* oneHandOnEasing_2 = oneHandOnText_2->GetComponent<EasingComponent>();
	auto* oneHandOffEasing_2 = oneHandOffText_2->GetComponent<EasingComponent>();
	auto* blindfoldEasing_2 = blindfoldText_2->GetComponent<EasingComponent>();
	auto* blindfoldOnEasing_2 = blindfoldOnText_2->GetComponent<EasingComponent>();
	auto* blindfoldOffEasing_2 = blindfoldOffText_2->GetComponent<EasingComponent>();
	auto* sensitivityGaugeEasing_2 = sensitivityGauge_2->GetComponent<EasingComponent>();
	auto* bgmGaugeEasing_2 = bgmGauge_2->GetComponent<EasingComponent>();
	auto* seGaugeEasing_2 = seGauge_2->GetComponent<EasingComponent>();

	if (keyConfig->Trigger(InputAction::Pause)) {
		if (!isPauseEnd) {
			if (!isPause) {
				isPause = true;
				easingTimeDifference = 0.0f;
				pauseState = Retry;
				isInputEnabled = false;
				preCgColorFilter = cgColorFilter;
				SceneManager::GetInstance()->SetTimeScale(0.0f);

				ActiveSwicth(menuObject, true);
				menuEasing->Play(0);

				// 視認性のため一部HUD非表示
				SetGroupActive("PlayerHUD", false);
				if (stage == StageId::Tutorial) {
					SetGroupActive("TutorialText", false);
				}

			} else if (isInputEnabled) {
				if (!isSystem) {
					if (retryEasing_2->IsFinished(0) && systemEasing_2->IsFinished(0) && selectEasing_2->IsFinished(0) && titleEasing_2->IsFinished(0)) {
						isPauseEnd = true;
						easingTimeDifference = 0.0f;

						if (pauseState == Retry) {
							retryEasing_2->Play(1);
						} else if (pauseState == System) {
							systemEasing_2->Play(1);
						} else if (pauseState == Select) {
							selectEasing_2->Play(1);
						} else if (pauseState == Title) {
							titleEasing_2->Play(1);
						}
					}
				} else {
					if (retryEasing_2->IsFinished(0) && systemEasing_2->IsFinished(0) && selectEasing_2->IsFinished(0) && titleEasing_2->IsFinished(0) &&
						sensitivityEasing_2->IsFinished(0) && bgmEasing_2->IsFinished(0) && seEasing_2->IsFinished(0) && oneHandEasing_2->IsFinished(0) && blindfoldEasing_2->IsFinished(0) &&
						oneHandOnEasing_2->IsFinished(0) && oneHandOffEasing_2->IsFinished(0) && blindfoldOnEasing_2->IsFinished(0) && blindfoldOffEasing_2->IsFinished(0)) {
						isPauseEnd = true;
						easingTimeDifference = 0.0f;
						player->SetOneHand(isOneHand);
						player->SetBlindfold(isBlindfold);

						if (pauseState == Sensitivity) {
							sensitivityEasing_2->Play(1);
						} else if (pauseState == Bgm) {
							bgmEasing_2->Play(1);
						} else if (pauseState == Se) {
							seEasing_2->Play(1);
						} else if (pauseState == OneHand) {
							oneHandEasing_2->Play(1);
						} else if (pauseState == Blindfold) {
							blindfoldEasing_2->Play(1);
						}

						if (isOneHand) {
							oneHandOnEasing_2->Play(1);
						} else {
							oneHandOffEasing_2->Play(1);
						}

						if (isBlindfold) {
							blindfoldOnEasing_2->Play(1);
						} else {
							blindfoldOffEasing_2->Play(1);
						}
					}
				}

			}
		}
	}

	if (isPause) {
		cgColorFilter = { 0.2f,0.2f,0.2f };
		if (isInputEnabled) {
			if (retryEasing_2->IsFinished(0) && systemEasing_2->IsFinished(0) && selectEasing_2->IsFinished(0) && titleEasing_2->IsFinished(0) &&
				sensitivityEasing_2->IsFinished(0) && bgmEasing_2->IsFinished(0) && seEasing_2->IsFinished(0) && oneHandEasing_2->IsFinished(0) && blindfoldEasing_2->IsFinished(0) &&
				oneHandOnEasing_2->IsFinished(0) && oneHandOffEasing_2->IsFinished(0) && blindfoldOnEasing_2->IsFinished(0) && blindfoldOffEasing_2->IsFinished(0)) {
				if (keyConfig->Trigger(InputAction::Up)) {
					prePauseState_ = pauseState;
					if (pauseState == Retry) {
						pauseState = Title;
					} else if (pauseState == System) {
						pauseState = Retry;
					} else if (pauseState == Select) {
						pauseState = System;
					} else if (pauseState == Title) {
						pauseState = Select;
					} else if (pauseState == Sensitivity) {
						pauseState = Blindfold;
					} else if (pauseState == Bgm) {
						pauseState = Sensitivity;
					} else if (pauseState == Se) {
						pauseState = Bgm;
					} else if (pauseState == OneHand) {
						pauseState = Se;
					} else if (pauseState == Blindfold) {
						pauseState = OneHand;
					}

					isInput = true;
				} else if (keyConfig->Trigger(InputAction::Down)) {
					prePauseState_ = pauseState;
					if (pauseState == Retry) {
						pauseState = System;
					} else if (pauseState == System) {
						pauseState = Select;
					} else if (pauseState == Select) {
						pauseState = Title;
					} else if (pauseState == Title) {
						pauseState = Retry;
					} else if (pauseState == Sensitivity) {
						pauseState = Bgm;
					} else if (pauseState == Bgm) {
						pauseState = Se;
					} else if (pauseState == Se) {
						pauseState = OneHand;
					} else if (pauseState == OneHand) {
						pauseState = Blindfold;
					} else if (pauseState == Blindfold) {
						pauseState = Sensitivity;
					}

					isInput = true;
				} else if (keyConfig->Trigger(InputAction::Right)) {
					if (pauseState == Sensitivity) {
						if (input->GetInputState() == Keyboard) {
							if (MouseSensitivity > 0.0f) {
								MouseSensitivity -= 0.01f;
							}
						} else if (input->GetInputState() == Pad) {
							if (PadSensitivity > 0.0f) {
								PadSensitivity -= 0.1f;
							}
						}
					} else if (pauseState == Bgm) {
						if (bgmVolume > 0.0f) {
							bgmVolume -= 0.01f;
						}
					} else if (pauseState == Se) {
						if (seVolume > 0.0f) {
							seVolume -= 0.01f;
						}
					} else if (pauseState == OneHand) {
						if (!isOneHand) {
							isOneHand = true;
							oneHandOnEasing_2->Play(0);
							oneHandOffEasing_2->Play(1);
						}
					} else if (pauseState == Blindfold) {
						if (!isBlindfold) {
							isBlindfold = true;
							blindfoldOnEasing_2->Play(0);
							blindfoldOffEasing_2->Play(1);
						}
					}

				} else if (keyConfig->Trigger(InputAction::Left)) {
					if (pauseState == Sensitivity) {
						if (input->GetInputState() == Keyboard) {
							if (MouseSensitivity < 1.0f) {
								MouseSensitivity += 0.01f;
							}
						} else if (input->GetInputState() == Pad) {
							if (PadSensitivity < 10.0f) {
								PadSensitivity += 0.1f;
							}
						}
					} else if (pauseState == Bgm) {
						if (bgmVolume < 1.0f) {
							bgmVolume += 0.01f;
						}
					} else if (pauseState == Se) {
						if (seVolume < 1.0f) {
							seVolume += 0.01f;
						}
					} else if (pauseState == OneHand) {
						if (isOneHand) {
							isOneHand = false;
							oneHandOnEasing_2->Play(1);
							oneHandOffEasing_2->Play(0);
						}
					} else if (pauseState == Blindfold) {
						if (isBlindfold) {
							isBlindfold = false;
							blindfoldOnEasing_2->Play(1);
							blindfoldOffEasing_2->Play(0);
						}
					}

				}

				if (keyConfig->Trigger(InputAction::Decide)) {
					if (pauseState == Retry) {
						if (stage == StageId::Tutorial) {
							SceneManager::GetInstance()->ChangeScene("GAMEPLAY_TUTORIAL");
						} else if (stage == StageId::Stage1) {
							SceneManager::GetInstance()->ChangeScene("GAMEPLAY_STAGE1");
						}
					} else if (pauseState == System) {
						prePauseState_ = pauseState;
						pauseState = Sensitivity;
						isInput = true;
						isInputEnabled = false;
						isSystem = true;
						easingTimeDifference = 0.0f;
					} else if (pauseState == Select) {
						SceneManager::GetInstance()->ChangeScene("SELECT");
					} else if (pauseState == Title) {
						SceneManager::GetInstance()->ChangeScene("TITLE");
					}
				}

				// 強調テキストのイージング
				if (isInput) {
					// 切り換え前の選択
					if (prePauseState_ == Retry) {
						retryEasing_2->Play(1);
					} else if (prePauseState_ == System) {
						systemEasing_2->Play(1);
					} else if (prePauseState_ == Select) {
						selectEasing_2->Play(1);
					} else if (prePauseState_ == Title) {
						titleEasing_2->Play(1);
					} else if (prePauseState_ == Sensitivity) {
						sensitivityEasing_2->Play(1);
					} else if (prePauseState_ == Bgm) {
						bgmEasing_2->Play(1);
					} else if (prePauseState_ == Se) {
						seEasing_2->Play(1);
					} else if (prePauseState_ == OneHand) {
						oneHandEasing_2->Play(1);
					} else if (prePauseState_ == Blindfold) {
						blindfoldEasing_2->Play(1);
					}

					// 切り換え後の選択
					if (pauseState == Retry) {
						retryEasing_2->Play(0);
					} else if (pauseState == System) {
						systemEasing_2->Play(0);
					} else if (pauseState == Select) {
						selectEasing_2->Play(0);
					} else if (pauseState == Title) {
						titleEasing_2->Play(0);
					} else if (pauseState == Sensitivity) {
						sensitivityEasing_2->Play(0);
					} else if (pauseState == Bgm) {
						bgmEasing_2->Play(0);
					} else if (pauseState == Se) {
						seEasing_2->Play(0);
					} else if (pauseState == OneHand) {
						oneHandEasing_2->Play(0);
					} else if (pauseState == Blindfold) {
						blindfoldEasing_2->Play(0);
					}

					isInput = false;
				}
			}


		} else {
			if (menuEasing->IsFinished(0)) {
				if (!isSystem) {
					if (easingTimeDifference <= 0.0f) {
						ActiveSwicth(retryText_1, true);
						retryEasing_1->Play(0);
					} else if (easingTimeDifference <= 0.1f) {
						ActiveSwicth(systemText_1, true);
						systemEasing_1->Play(0);
					} else if (easingTimeDifference <= 0.2f) {
						ActiveSwicth(selectText_1, true);
						selectEasing_1->Play(0);
					} else if (easingTimeDifference <= 0.3f) {
						ActiveSwicth(titleText_1, true);
						titleEasing_1->Play(0);
					} else {
						if (titleEasing_1->IsFinished(0)) {
							isInputEnabled = true;

							ActiveSwicth(retryText_2, true);
							ActiveSwicth(systemText_2, true);
							ActiveSwicth(selectText_2, true);
							ActiveSwicth(titleText_2, true);
							retryEasing_2->Play(0);
						}
					}

				} else {
					if (easingTimeDifference <= 0.0f) {
						ActiveSwicth(sensitivityText_1, true);
						sensitivityEasing_1->Play(0);
					} else if (easingTimeDifference <= 0.1f) {
						ActiveSwicth(bgmText_1, true);
						bgmEasing_1->Play(0);
					} else if (easingTimeDifference <= 0.2f) {
						ActiveSwicth(seText_1, true);
						seEasing_1->Play(0);
					} else if (easingTimeDifference <= 0.3f) {
						ActiveSwicth(oneHandText_1, true);
						oneHandEasing_1->Play(0);
					} else if (easingTimeDifference <= 0.4f) {
						ActiveSwicth(blindfoldText_1, true);
						blindfoldEasing_1->Play(0);
					} else if (easingTimeDifference <= 0.5f) {
						ActiveSwicth(sensitivityGauge_1, true);
						ActiveSwicth(sensitivityGauge_2, true);
						sensitivityGaugeEasing_1->Play(0);
						sensitivityGaugeEasing_2->Play(0);
					} else if (easingTimeDifference <= 0.6f) {
						ActiveSwicth(bgmGauge_1, true);
						ActiveSwicth(bgmGauge_2, true);
						bgmGaugeEasing_1->Play(0);
						bgmGaugeEasing_2->Play(0);
					} else if (easingTimeDifference <= 0.7f) {
						ActiveSwicth(seGauge_1, true);
						ActiveSwicth(seGauge_2, true);
						seGaugeEasing_1->Play(0);
						seGaugeEasing_2->Play(0);
					} else if (easingTimeDifference <= 0.8f) {
						ActiveSwicth(oneHandOnText_1, true);
						oneHandOnEasing_1->Play(0);
					} else if (easingTimeDifference <= 0.9f) {
						ActiveSwicth(oneHandOffText_1, true);
						oneHandOffEasing_1->Play(0);
					} else if (easingTimeDifference <= 1.0f) {
						ActiveSwicth(blindfoldOnText_1, true);
						blindfoldOnEasing_1->Play(0);
					} else if (easingTimeDifference <= 1.1f) {
						ActiveSwicth(blindfoldOffText_1, true);
						blindfoldOffEasing_1->Play(0);
					} else {
						if (blindfoldOffEasing_1->IsFinished(0)) {
							isInputEnabled = true;

							ActiveSwicth(sensitivityText_2, true);
							ActiveSwicth(bgmText_2, true);
							ActiveSwicth(seText_2, true);
							ActiveSwicth(oneHandText_2, true);
							ActiveSwicth(oneHandOnText_2, true);
							ActiveSwicth(oneHandOffText_2, true);
							ActiveSwicth(blindfoldText_2, true);
							ActiveSwicth(blindfoldOnText_2, true);
							ActiveSwicth(blindfoldOffText_2, true);
							sensitivityEasing_2->Play(0);

							if (isOneHand) {
								oneHandOnEasing_2->Play(0);
							} else {
								oneHandOffEasing_2->Play(0);
							}

							if (isBlindfold) {
								blindfoldOnEasing_2->Play(0);
							} else {
								blindfoldOffEasing_2->Play(0);
							}
						}
					}
				}

				easingTimeDifference += 1.0f / 60.0f;

			}
		}

		if (isPauseEnd) {
			if (retryEasing_2->IsFinished(1) && systemEasing_2->IsFinished(1) && selectEasing_2->IsFinished(1) && titleEasing_2->IsFinished(1) &&
				sensitivityEasing_2->IsFinished(1) && bgmEasing_2->IsFinished(1) && seEasing_2->IsFinished(1) && oneHandEasing_2->IsFinished(1) && blindfoldEasing_2->IsFinished(1)) {

				if (!isSystem) {
					ActiveSwicth(retryText_2, false);
					ActiveSwicth(systemText_2, false);
					ActiveSwicth(selectText_2, false);
					ActiveSwicth(titleText_2, false);

					if (easingTimeDifference <= 0.0f) {
						retryEasing_1->Play(1);
					} else if (easingTimeDifference <= 0.1f) {
						systemEasing_1->Play(1);
					} else if (easingTimeDifference <= 0.2f) {
						selectEasing_1->Play(1);
					} else if (easingTimeDifference <= 0.3f) {
						titleEasing_1->Play(1);
					} else if (easingTimeDifference <= 0.4f) {
						menuEasing->Play(1);
					} else {
						if (menuEasing->IsFinished(1)) {
							isPause = false;
							isPauseEnd = false;
							cgColorFilter = preCgColorFilter;

							ActiveSwicth(retryText_1, false);
							ActiveSwicth(systemText_1, false);
							ActiveSwicth(selectText_1, false);
							ActiveSwicth(titleText_1, false);
							SceneManager::GetInstance()->SetTimeScale(1.0f);

							// HUD再表示
							SetGroupActive("PlayerHUD", true);
							if (stage == StageId::Tutorial) {
								SetGroupActive("TutorialText", true);
							}
						}
					}

				} else {
					ActiveSwicth(sensitivityText_2, false);
					ActiveSwicth(bgmText_2, false);
					ActiveSwicth(seText_2, false);
					ActiveSwicth(oneHandText_2, false);
					ActiveSwicth(oneHandOnText_2, false);
					ActiveSwicth(oneHandOffText_2, false);
					ActiveSwicth(blindfoldText_2, false);
					ActiveSwicth(blindfoldOnText_2, false);
					ActiveSwicth(blindfoldOffText_2, false);

					if (easingTimeDifference <= 0.0f) {
						sensitivityEasing_1->Play(1);
					} else if (easingTimeDifference <= 0.1f) {
						bgmEasing_1->Play(1);
					} else if (easingTimeDifference <= 0.2f) {
						seEasing_1->Play(1);
					} else if (easingTimeDifference <= 0.3f) {
						oneHandEasing_1->Play(1);
					} else if (easingTimeDifference <= 0.4f) {
						blindfoldEasing_1->Play(1);
					} else if (easingTimeDifference <= 0.5f) {
						sensitivityGaugeEasing_1->Play(1);
						sensitivityGaugeEasing_2->Play(1);
					} else if (easingTimeDifference <= 0.6f) {
						bgmGaugeEasing_1->Play(1);
						bgmGaugeEasing_2->Play(1);
					} else if (easingTimeDifference <= 0.7f) {
						seGaugeEasing_1->Play(1);
						seGaugeEasing_2->Play(1);
					} else if (easingTimeDifference <= 0.8f) {
						oneHandOnEasing_1->Play(1);
					} else if (easingTimeDifference <= 0.9f) {
						oneHandOffEasing_1->Play(1);
					} else if (easingTimeDifference <= 1.0f) {
						blindfoldOnEasing_1->Play(1);
					} else if (easingTimeDifference <= 1.1f) {
						blindfoldOffEasing_1->Play(1);
					} else {
						if (blindfoldOffEasing_1->IsFinished(1)) {
							isPauseEnd = false;
							isSystem = false;
							systemEasing_2->Play(0);
							pauseState = System;
							ActiveSwicth(sensitivityText_1, false);
							ActiveSwicth(bgmText_1, false);
							ActiveSwicth(seText_1, false);
							ActiveSwicth(oneHandText_1, false);
							ActiveSwicth(oneHandOnText_1, false);
							ActiveSwicth(oneHandOffText_1, false);
							ActiveSwicth(blindfoldText_1, false);
							ActiveSwicth(blindfoldOnText_1, false);
							ActiveSwicth(blindfoldOffText_1, false);
							ActiveSwicth(sensitivityGauge_1, false);
							ActiveSwicth(sensitivityGauge_2, false);
							ActiveSwicth(bgmGauge_1, false);
							ActiveSwicth(bgmGauge_2, false);
							ActiveSwicth(seGauge_1, false);
							ActiveSwicth(seGauge_2, false);
						}
					}
				}

				easingTimeDifference += 1.0f / 60.0f;
			}
		}

		// 押したゲージだけを、左ボタンを離すまで追跡する。
		if (!isSystem || !isInputEnabled || isPauseEnd || !input->IsMouseButtonPressed(0)) {
			draggedGauge_ = None;
		} else {
			Vector2 mouse{};
			const bool pressed = input->IsMouseButtonTrigger(0);
			if (pressed) draggedGauge_ = None;
			if (input->TryGetMouseGameScreen(mouse)) {
				const auto dragGauge = [&](GameObject* gauge, PauseState target, float& value) {
					if (!gauge || !gauge->IsActive()) return;
					auto* button = gauge->GetComponent<ButtonComponent>();
					if (!button || !button->IsEnabled() || button->GetSize().x <= 0.0f) return;
					if (auto* rect = gauge->GetComponent<RectTransformComponent>()) {
						button->SetPosition(rect->GetPosition());
					}
					if (pressed && draggedGauge_ == None && button->Contains(mouse)) {
						draggedGauge_ = target;
					}
					if (draggedGauge_ == target) {
						value = std::round(button->GetHorizontalRatio(mouse) * 100.0f) / 100.0f;
					}
					};
				dragGauge(sensitivityGauge_1, Sensitivity, MouseSensitivity);
				dragGauge(bgmGauge_1, Bgm, bgmVolume);
				dragGauge(seGauge_1, Se, seVolume);
			}
		}

		// パラメーター更新
		if (auto* sprite = sensitivityGauge_1->GetComponent<SpriteRendererComponent>()) {
			if (input->GetInputState() == Keyboard) {
				sprite->SetRadialGaugeProgress(MouseSensitivity);

				if (auto* text = sensitivityGauge_1->GetComponent<TextRendererComponent>()) {
					const auto percent = std::lround(sprite->GetRadialGauge().progress * 100.0f);
					text->SetText(std::to_string(percent) + "%");
				}
			}
			if (input->GetInputState() == Pad) {
				sprite->SetRadialGaugeProgress(PadSensitivity * 0.1f);

				if (auto* text = sensitivityGauge_1->GetComponent<TextRendererComponent>()) {
					const auto percent = std::lround(sprite->GetRadialGauge().progress * 100.0f);
					text->SetText(std::to_string(percent) + "%");
				}
			}
		}
		if (auto* sprite = bgmGauge_1->GetComponent<SpriteRendererComponent>()) {
			sprite->SetRadialGaugeProgress(bgmVolume);

			if (auto* text = bgmGauge_1->GetComponent<TextRendererComponent>()) {
				const auto percent = std::lround(sprite->GetRadialGauge().progress * 100.0f);
				text->SetText(std::to_string(percent) + "%");
			}
		}
		if (auto* sprite = seGauge_1->GetComponent<SpriteRendererComponent>()) {
			sprite->SetRadialGaugeProgress(seVolume);

			if (auto* text = seGauge_1->GetComponent<TextRendererComponent>()) {
				const auto percent = std::lround(sprite->GetRadialGauge().progress * 100.0f);
				text->SetText(std::to_string(percent) + "%");
			}
		}
	}


	// --- 撃破された敵の削除 ---
	for (auto it = enemies.begin(); it != enemies.end();) {
		auto* enemy = (*it)->GetComponent<Enemy>();
		if (enemy && enemy->IsDead() &&
			(!dynamic_cast<MissileEnemy*>(enemy) || enemy->GetBullets().empty())) {
		#if defined(_DEBUG) || defined(USE_IMGUI)
			if (const auto found = spawnDiagnosticOwners.find(it->get()); found != spawnDiagnosticOwners.end()) {
				const Vector3 position = enemy->GetTransform().translate;
				char message[256];
				std::snprintf(message, sizeof(message), "[SpawnDiag] %s removed object=%p defeated=%d railT=%.3f position=(%.1f,%.1f,%.1f)\n",
					found->second.c_str(), static_cast<void*>(it->get()), enemy->IsDefeated(), railCamera->GetRailT(), position.x, position.y, position.z);
				OutputDebugStringA(message);
				spawnDiagnosticOwners.erase(found);
			}
		#endif
			// 削除(erase)する直前に、プレイヤーと弾へ通知してポインタを外させる
			player->RemoveBulletTarget(enemy);

			it = enemies.erase(it); // 実際の削除処理
		} else {
			++it;
		}
	}
	for (auto& levelObject : levelObjects) {
		if (auto* enemy = levelObject->GetComponent<Enemy>(); enemy && enemy->IsDead() &&
			(!dynamic_cast<MissileEnemy*>(enemy) || enemy->GetBullets().empty())) {
			player->RemoveBulletTarget(enemy);
			levelObject->SetActive(false);
		}
	}
	UpdateAttackWarnings(deltaTime, unscaledDeltaTime);

	// フェード処理
	UpdateFade(isFadeIn, isFadeOut, intensity, fadeTime);

#pragma region ライティング
	// *ライティング* //
	auto lightManager = LightManager::GetInstance();
	// 平行光
	lightManager->SetDirectionalLightActive(isDirectionalLight);
	lightManager->SetDirectionalLightDirection(DirectionalLightDirection);
	lightManager->SetDirectionalLightColor(DirectionalLightColor);
	lightManager->SetDirectionalLightIntensity(DirectionalLightIntensity);
	// 環境光
	lightManager->SetAmbientLightActive(isAmbientLight);
	lightManager->SetAmbientLightColor(AmbientLightColor);
	lightManager->SetAmbientLightIntensity(AmbientLightIntensity);
	// ポイントライト
	lightManager->SetPointLightActive(isPointLight);
	lightManager->SetPointLightColor(PointLightColor);
	lightManager->SetPointLightPosition(PointLightPosition);
	lightManager->SetPointLightIntensity(PointLightIntensity);
	// スポットライト
	lightManager->SetSpotLightActive(isSpotLight);
	lightManager->SetSpotLightColor(SpotLightColor);
	lightManager->SetSpotLightPosition(SpotLightPosition);
	lightManager->SetSpotLightDirection(SpotLightDirection);
	lightManager->SetSpotLightRange(SpotLightRange);
	lightManager->SetSpotLightIntensity(SpotLightIntensity);
	// 太陽のライティング
	lightManager->SetUseSunLight(isSunLight);

	lightManager->Update();
	lightManager->UpdateSunLight();
#pragma endregion

#pragma region ポストエフェクト
	// *ポストエフェクト* //
	PostEffect::GetInstance()->Update(camera->GetCamera());

	// 反転
	PostEffect::GetInstance()->SetInversion(isInversion);
	// グレースケール
	PostEffect::GetInstance()->SetGrayscale(isGrayscale);
	// 放射線ブラー
	PostEffect::GetInstance()->SetRadialBlur(isRadialBlur);
	PostEffect::GetInstance()->SetBlurCenter(blurCenter);
	PostEffect::GetInstance()->SetBlurWidth(blurWidth);
	PostEffect::GetInstance()->SetBlurSamples(blurSamples);
	// ディスタンスフォグ
	PostEffect::GetInstance()->SetDistanceFog(isDistanceFog);
	PostEffect::GetInstance()->SetDistanceFogColor(distanceFogColor);
	PostEffect::GetInstance()->SetDistanceFogStart(distanceStart);
	PostEffect::GetInstance()->SetDistanceFogEnd(distanceEnd);
	// ハイトフォグ
	PostEffect::GetInstance()->SetHeightFog(isHeightFog);
	PostEffect::GetInstance()->SetHeightFogColor(heightFogColor);
	PostEffect::GetInstance()->SetHeightFogTop(heightFogTop);
	PostEffect::GetInstance()->SetHeightFogBottom(heightFogBottom);
	PostEffect::GetInstance()->SetHeightFogDensity(heightFogDensity);
	PostEffect::GetInstance()->HightFogUpdate(camera->GetCamera());
	// DOF
	PostEffect::GetInstance()->SetDOF(isDOF);
	PostEffect::GetInstance()->SetFocusDistance(focusDistance);
	PostEffect::GetInstance()->SetBokehRadius(bokehRadius);
	PostEffect::GetInstance()->SetFocusRange(focusRange);
	// ブルーム
	PostEffect::GetInstance()->SetBloomIntensity(bloomIntensity);
	PostEffect::GetInstance()->SetBloomThreshold(bloomThreshold);
	PostEffect::GetInstance()->SetBloomBlurRadius(bloomBlurRadius);
	// レンズフレア
	PostEffect::GetInstance()->SetLensFlare(isLensFlare);
	PostEffect::GetInstance()->SetLensFlareGhostCount(lensFlareGhostCount);
	PostEffect::GetInstance()->SetLensFlareHaloWidth(lensFlareHaloWidth);
	PostEffect::GetInstance()->SetIsACES(isACES);
	PostEffect::GetInstance()->SetCAIntensity(caIntensity);
	// モーションブラー
	PostEffect::GetInstance()->SetMotionBlur(isMotionBlur);
	PostEffect::GetInstance()->SetMotionBlurSamples(motionBlurSamples);
	PostEffect::GetInstance()->SetMotionBlurScale(motionBlurScale);
	// 色収差
	//PostEffect::GetInstance()->SetFullScreenCA(isFullScreenCA);
	//PostEffect::GetInstance()->SetFullScreenCAIntensity(fullScreenCAIntensity);
	// ビネット
	//PostEffect::GetInstance()->SetVignette(isVignette);
	//PostEffect::GetInstance()->SetVignetteIntensity(vignetteIntensity);
	PostEffect::GetInstance()->SetVignetteColor(vignetteColor);
	// スピードディストーション
	PostEffect::GetInstance()->SetSpeedDistortion(isSpeedDistortion);
	PostEffect::GetInstance()->SetSpeedDistortionStrength(speedDistortionStrength);
	// 集中線
	PostEffect::GetInstance()->SetConcentrationLines(isConcentrationLines);
	PostEffect::GetInstance()->SetConcentrationLineIntensity(concentrationLineIntensity);
	PostEffect::GetInstance()->SetConcentrationLineCenter(concentrationLineCenter);
	PostEffect::GetInstance()->SetConcentrationLineDensity(concentrationLineDensity);
	PostEffect::GetInstance()->SetConcentrationLineLength(concentrationLineLength);
	PostEffect::GetInstance()->SetConcentrationLineSpeed(concentrationLineSpeed);
	// ピンチエフェクト
	PostEffect::GetInstance()->SetPinch(isPinch);
	PostEffect::GetInstance()->SetPinchStrength(pinchStrength);
	PostEffect::GetInstance()->SetPinchCenter(pinchCenter);
	PostEffect::GetInstance()->SetPinchRadius(pinchRadius);
	// モノクロ
	PostEffect::GetInstance()->SetTwoColor(isTwoColor);
	PostEffect::GetInstance()->SetThreshold(threshold);
	PostEffect::GetInstance()->SetContrast(contrast);
	PostEffect::GetInstance()->SetGrayscaleProgress(grayscaleProgress);
	// アウトライン
	PostEffect::GetInstance()->SetOutline(isOutline);
	PostEffect::GetInstance()->SetOutlineThreshold(outlineThreshold);
	PostEffect::GetInstance()->SetOutlineColor(outlineColor);
	// 平滑化
	PostEffect::GetInstance()->SetBoxFilter(isBoxFilter);
	// ディゾルブ
	PostEffect::GetInstance()->SetDissolve(isDissolve);
	PostEffect::GetInstance()->SetDissolveThreshold(dissolveThreshold);
	PostEffect::GetInstance()->SetDissolveEdgeWidth(dissolveEdgeWidth);
	PostEffect::GetInstance()->SetDissolveNoiseScale(dissolveNoiseScale);
	PostEffect::GetInstance()->SetDissolveNoiseColor(dissolveNoiseColor);
	PostEffect::GetInstance()->SetDissolveEdgeColor(dissolveEdgeColor);
	// ランダムノイズ
	PostEffect::GetInstance()->SetRandomNoise(isRandomNoise);
	PostEffect::GetInstance()->SetRandomNoiseIntensity(randomNoiseIntensity);
	// 目を閉じるエフェクト (アイブリンク)
	PostEffect::GetInstance()->SetEyeBlink(isEyeBlink);
	PostEffect::GetInstance()->SetEyeBlinkProgress(eyeBlinkProgress);
	// モニターオフ
	PostEffect::GetInstance()->SetMonitorOff(isMonitorOff);
	PostEffect::GetInstance()->SetMonitorOffProgress(monitorOffProgress);
	PostEffect::GetInstance()->SetMonitorOffCenter(monitorOffCenter);
	// カラーグレーディング
	PostEffect::GetInstance()->SetColorGrading(isColorGrading);
	PostEffect::GetInstance()->SetCGExposure(cgExposure);
	PostEffect::GetInstance()->SetCGContrast(cgContrast);
	PostEffect::GetInstance()->SetCGSaturation(cgSaturation);
	PostEffect::GetInstance()->SetCGTemperature(cgTemperature);
	PostEffect::GetInstance()->SetCGTint(cgTint);
	PostEffect::GetInstance()->SetCGColorFilter(cgColorFilter);
	// CRTエフェクト
	PostEffect::GetInstance()->SetCRT(isCRT);
	PostEffect::GetInstance()->SetCRTCurvature(crtCurvature);
	PostEffect::GetInstance()->SetCRTScanlineIntensity(crtScanlineIntensity);
	PostEffect::GetInstance()->SetCRTScanlineCount(crtScanlineCount);
	PostEffect::GetInstance()->SetCRTRGBShift(crtRGBShift);
	PostEffect::GetInstance()->SetCRTVignette(crtVignette);

	// エフェクトの強さ
	PostEffect::GetInstance()->SetIntensity(intensity);

#pragma endregion

#pragma region レイマーチング
	// レイマーチング
	RayMarching::GetInstance()->Update(camera->GetCamera());
	//rayMarching->SetTime(rayMarchingTime);
	RayMarching::GetInstance()->SetSunDir(rayMarchingSunDir);
	RayMarching::GetInstance()->SetCloudCoverage(rayMarchingCloudCoverage);
	RayMarching::GetInstance()->SetCloudTop(rayMarchingCloudBottom);
	RayMarching::GetInstance()->SetCloudBottom(rayMarchingCloudTop);
	RayMarching::GetInstance()->SetRialLight(rayMarchingIsRialLight);
	RayMarching::GetInstance()->SetAnimeLight(rayMarchingIsAnimeLight);
	RayMarching::GetInstance()->SetMotionBlur(rayMarchingIsMotionBlur);
	RayMarching::GetInstance()->SetCloudOpacity(rayMarchingCloudOpacity);
	RayMarching::GetInstance()->SetStorm(isStorm);
	RayMarching::GetInstance()->SetThunderFrequency(thunderFrequency);
	RayMarching::GetInstance()->SetThunderBrightness(thunderBrightness);
	RayMarching::GetInstance()->SetHorizonHeight(horizonHeight);
	RayMarching::GetInstance()->SetFogDensity(fogDensity);
	RayMarching::GetInstance()->SetFogHeight(fogHeight);
	RayMarching::GetInstance()->SetFogScattering(fogScattering);
	RayMarching::GetInstance()->SetFogColor(fogColor);

#pragma endregion

#ifdef USE_IMGUI
	const SceneEditorLayout editorLayout = ImGuiFunction::GetInstance()->BeginSceneEditor(
		*level, levelObjects, stageFilePath.c_str());
	ImGuiIO& editorIO = ImGui::GetIO();
	const float editorLeftPaneWidth = editorLayout.leftPaneWidth;
	const float editorBottomPaneHeight = editorLayout.bottomPaneHeight;
	const ImVec2 gameViewWindowPosition(editorLayout.gameWindowPosition.x, editorLayout.gameWindowPosition.y);
	const ImVec2 gameViewWindowSize(editorLayout.gameWindowSize.x, editorLayout.gameWindowSize.y);

	if (ImGuiFunction::GetInstance()->ShouldDrawDockableWindow("Settings")) {
		ImGui::SetNextWindowPos(ImVec2(editorLeftPaneWidth, editorIO.DisplaySize.y - editorBottomPaneHeight), ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowSize(ImVec2(gameViewWindowSize.x, editorBottomPaneHeight), ImGuiCond_FirstUseEver);
		ImGui::Begin("Settings");
		ImGuiFunction::GetInstance()->TrackDockableWindow("Settings");
		ImGuiFunction::GetInstance()->DrawMergedWindowTabs("Settings");

		// フレームレートの取得と表示
		float fps = ImGui::GetIO().Framerate;
		ImGui::Text("Application average %.3f ms/frame (%.1f FPS)", fps > 0.0f ? 1000.0f / fps : 0.0f, fps);

		Transform cameraTransform = cameraObject->GetTransformComponent()->GetTransform();
		ImGui::DragFloat3("cameraTranslate", &cameraTransform.translate.x, 0.1f, -500.0f, 500.0f);
		ImGui::DragFloat3("cameraRotate", &cameraTransform.rotate.x, 0.01f, -10.0f, 10.0f);

		ImGui::Checkbox("isDebugCamera", &isDebugCamera);


	#pragma region ポストエフェクト
		// *ポストエフェクト* //
		ImGui::Text("PostEffect"); // ポストエフェクトのテキスト

		// 反転
		if (ImGui::TreeNode("inversion")) {
			ImGui::Checkbox("OnOff", &isInversion);

			ImGui::TreePop();
		}
		// グレースケール
		if (ImGui::TreeNode("grayscale")) {
			ImGui::Checkbox("OnOff", &isGrayscale);
			if (isGrayscale) {
				// モノクロ
				ImGui::Checkbox("isTwoColor", &isTwoColor);
				ImGui::DragFloat("grayscaleProgress", &grayscaleProgress, 0.01f, 0.0f, 1.0f);
				if (isTwoColor) {
					ImGui::DragFloat("threshold", &threshold, 0.01f, 0.0f, 1.0f);
					ImGui::DragFloat("contrast", &contrast, 0.01f, 0.0f, 10.0f);
				}
			}

			ImGui::TreePop();
		}
		// 放射線ブラー
		if (ImGui::TreeNode("radialBlur")) {
			ImGui::Checkbox("OnOff", &isRadialBlur);

			if (isRadialBlur) {
				ImGui::DragFloat2("blurCenter", &blurCenter.x, 0.01f, 0.0f, 1.0f);
				ImGui::DragFloat("blurWidth", &blurWidth, 0.001f, 0.0f, 0.1f);
				ImGui::DragInt("blurSamples", &blurSamples, 1, 1, 100);
			}

			ImGui::TreePop();
		}
		// ディスタンスフォグ
		if (ImGui::TreeNode("distanceFog")) {
			ImGui::Checkbox("OnOff", &isDistanceFog);

			if (isDistanceFog) {
				ImGui::ColorEdit3("fogColor", &distanceFogColor.x);
				ImGui::DragFloat("fogStart", &distanceStart, 0.1f, 0.0f, 100.0f);
				ImGui::DragFloat("fogEnd", &distanceEnd, 0.1f, 0.0f, 100.0f);
			}

			ImGui::TreePop();
		}
		// ハイトフォグ
		if (ImGui::TreeNode("heightFog")) {
			ImGui::Checkbox("OnOff", &isHeightFog);

			if (isHeightFog) {
				ImGui::ColorEdit3("heightFogColor", &heightFogColor.x);
				ImGui::DragFloat("heightFogTop", &heightFogTop, 0.1f, -100.0f, 100.0f);
				ImGui::DragFloat("heightFogBottom", &heightFogBottom, 0.1f, -100.0f, 100.0f);
				ImGui::DragFloat("heightFogDensity", &heightFogDensity, 0.01f, 0.0f, 10.0f);
			}

			ImGui::TreePop();
		}
		// DOF
		if (ImGui::TreeNode("DOF")) {
			ImGui::Checkbox("OnOff", &isDOF);

			if (isDOF) {
				ImGui::DragFloat("focusDistance", &focusDistance, 0.1f, 0.0f, 100.0f);
				ImGui::DragFloat("bokehRadius", &bokehRadius, 0.1f, 0.0f, 100.0f);
				ImGui::DragFloat("focusRange", &focusRange, 0.1f, 0.0f, 100.0f);
			}

			ImGui::TreePop();
		}
		// ブルーム
		if (ImGui::TreeNode("Bloom")) {
			ImGui::DragFloat("bloomThreshold", &bloomThreshold, 0.01f, 0.0f, 10.0f);
			ImGui::DragFloat("bloomIntensity", &bloomIntensity, 0.01f, 0.0f, 10.0f);
			ImGui::DragFloat("bloomRadius", &bloomBlurRadius, 0.01f, 0.0f, 10.0f);

			ImGui::TreePop();
		}
		// レンズフレア
		if (ImGui::TreeNode("LensFlare")) {
			ImGui::Checkbox("OnOff", &isLensFlare);

			if (isLensFlare) {
				ImGui::DragInt("lensFlareGhostCount", &lensFlareGhostCount, 1, 0, 10);
				ImGui::DragFloat("lensFlareHaloWidth", &lensFlareHaloWidth, 0.01f, 0.0f, 10.0f);
				ImGui::Checkbox("isACES", &isACES);
				ImGui::DragFloat("caIntensity", &caIntensity, 0.001f, 0.0f, 10.0f);
			}
			ImGui::Text("%.3f", PostEffect::GetInstance()->GetLensFlareGhostDispersal());

			ImGui::TreePop();
		}
		// モーションブラー
		if (ImGui::TreeNode("MotionBlur")) {
			ImGui::Checkbox("OnOff", &isMotionBlur);

			if (isMotionBlur) {
				ImGui::DragInt("motionBlurSamples", &motionBlurSamples, 1, 0, 20);
				ImGui::DragFloat("motionBlurScale", &motionBlurScale, 0.01f, 0.0f, 10.0f);
			}

			ImGui::TreePop();
		}
		// 色収差
		if (ImGui::TreeNode("FullScreenCA")) {
			ImGui::Checkbox("OnOff", &isFullScreenCA);
			if (isFullScreenCA) {
				ImGui::DragFloat("chromaticAberrationIntensity", &fullScreenCAIntensity, 0.001f, 0.0f, 10.0f);
			}
			ImGui::TreePop();
		}
		// ビネット
		if (ImGui::TreeNode("Vignette")) {
			ImGui::Checkbox("OnOff", &isVignette);
			if (isVignette) {
				ImGui::DragFloat("vignetteIntensity", &vignetteIntensity, 0.001f, 0.0f, 1.0f);
				ImGui::ColorEdit3("vignetteColor", &vignetteColor.x);
			}
			ImGui::TreePop();
		}
		// スピードディストーション
		if (ImGui::TreeNode("SpeedDistortion")) {
			ImGui::Checkbox("OnOff", &isSpeedDistortion);
			if (isSpeedDistortion) {
				ImGui::DragFloat("speedDistortionIntensity", &speedDistortionStrength, 0.001f, 0.0f, 10.0f);
			}
			ImGui::TreePop();
		}
		// 集中線
		if (ImGui::TreeNode("ConcentrationLines")) {
			ImGui::Checkbox("OnOff", &isConcentrationLines);
			if (isConcentrationLines) {
				ImGui::DragFloat("concentrationLineIntensity", &concentrationLineIntensity, 0.001f, 0.0f, 10.0f);
				ImGui::DragFloat3("concentrationLineCenter", &concentrationLineCenter.x, 0.01f, -1.0f, 1.0f);
				ImGui::DragFloat("concentrationLineDensity", &concentrationLineDensity, 1.0f, 0.0f, 500.0f);
				ImGui::DragFloat("concentrationLineLength", &concentrationLineLength, 0.01f, 0.0f, 1.0f);
				ImGui::DragFloat("concentrationLineSpeed", &concentrationLineSpeed, 0.01f, 0.0f, 10.0f);
			}
			ImGui::TreePop();
		}
		// ピンチエフェクト
		if (ImGui::TreeNode("isPinch")) {
			ImGui::Checkbox("OnOff", &isPinch);
			if (isPinch) {
				ImGui::DragFloat("pinchStrength", &pinchStrength, 0.001f, -10.0f, 10.0f);
				ImGui::DragFloat2("pinchCenter", &pinchCenter.x, 0.01f, -1.0f, 1.0f);
				ImGui::DragFloat("pinchRadius", &pinchRadius, 0.01f, 0.0f, 100.0f);
			}
			ImGui::TreePop();
		}
		// アウトライン
		if (ImGui::TreeNode("isOutline")) {
			ImGui::Checkbox("OnOff", &isOutline);
			if (isOutline) {
				ImGui::DragFloat("outlineThreshold", &outlineThreshold, 0.01f, 0.0f, 1.0f);
				ImGui::ColorEdit4("outlineColor", &outlineColor.x);
			}
			ImGui::TreePop();
		}
		// 平滑化
		if (ImGui::TreeNode("isBoxFilter")) {
			ImGui::Checkbox("OnOff", &isBoxFilter);
			ImGui::TreePop();
		}
		// ディゾルブ
		if (ImGui::TreeNode("isDissolve")) {
			ImGui::Checkbox("OnOff", &isDissolve);
			if (isDissolve) {
				ImGui::DragFloat("dissolveThreshold", &dissolveThreshold, 0.01f, 0.0f, 1.0f);
				ImGui::DragFloat("dissolveEdgeWidth", &dissolveEdgeWidth, 0.01f, 0.0f, 1.0f);
				ImGui::DragFloat("dissolveNoiseScale", &dissolveNoiseScale, 0.01f, 0.0f, 100.0f);
				ImGui::ColorEdit3("dissolveNoiseColor", &dissolveNoiseColor.x);
				ImGui::ColorEdit3("dissolveEdgeColor", &dissolveEdgeColor.x);
			}
			ImGui::TreePop();
		}
		// ランダムノイズ
		if (ImGui::TreeNode("isRandomNoise")) {
			ImGui::Checkbox("OnOff", &isRandomNoise);
			if (isRandomNoise) {
				ImGui::DragFloat("randomNoiseIntensity", &randomNoiseIntensity, 0.01f, 0.0f, 1.0f);
			}
			ImGui::TreePop();
		}
		// 目を閉じるエフェクト (アイブリンク)
		if (ImGui::TreeNode("isEyeBlink")) {
			ImGui::Checkbox("OnOff", &isEyeBlink);
			if (isEyeBlink) {
				ImGui::DragFloat("eyeBlinkProgress", &eyeBlinkProgress, 0.01f, -1.0f, 2.0f);
			}
			ImGui::TreePop();
		}
		// モニターオフ
		if (ImGui::TreeNode("isMonitorOff")) {
			ImGui::Checkbox("OnOff", &isMonitorOff);
			if (isMonitorOff) {
				ImGui::DragFloat("monitorOffProgress", &monitorOffProgress, 0.01f, 0.0f, 1.0f);
				ImGui::DragFloat2("monitorOffCenter", &monitorOffCenter.x, 0.01f, 0.0f, 1.0f);
			}
			ImGui::TreePop();
		}
		// カラーグレーディング
		if (ImGui::TreeNode("ColorGrading")) {
			ImGui::Checkbox("OnOff", &isColorGrading);
			if (isColorGrading) {
				ImGui::DragFloat("cgExposure", &cgExposure, 0.01f, -2.0f, 2.0f);
				ImGui::DragFloat("cgContrast", &cgContrast, 0.01f, 0.0f, 2.0f);
				ImGui::DragFloat("cgSaturation", &cgSaturation, 0.01f, 0.0f, 2.0f);
				ImGui::DragFloat("cgTemperature", &cgTemperature, 0.01f, -1.0f, 1.0f);
				ImGui::DragFloat("cgTint", &cgTint, 0.01f, -1.0f, 1.0f);
				ImGui::ColorEdit3("cgColorFilter", &cgColorFilter.x);
			}
			ImGui::TreePop();
		}
		// CRT
		if (ImGui::TreeNode("CRT")) {
			ImGui::Checkbox("OnOff", &isCRT);
			if (isCRT) {
				ImGui::DragFloat("crtCurvature", &crtCurvature, 0.01f, 0.0f, 1.0f);
				ImGui::DragFloat("crtScanlineIntensity", &crtScanlineIntensity, 0.01f, 0.0f, 1.0f);
				ImGui::DragFloat("crtScanlineCount", &crtScanlineCount, 0.01f, 0.0f, 500.0f);
				ImGui::DragFloat("crtRGBShift", &crtRGBShift, 0.001f, 0.0f, 1.0f);
				ImGui::DragFloat("crtVignette", &crtVignette, 0.01f, 0.0f, 1.0f);
			}
			ImGui::TreePop();
		}

	#pragma endregion

	#pragma region レイマーチング
		// レイマーチング
		//ImGui::DragFloat("rayMarchingTime", &rayMarchingTime, 0.1f,0.0f,10.0f);
		ImGui::DragFloat3("rayMarchingSunDir", &rayMarchingSunDir.x, 0.01f, -1.0f, 1.0f);
		ImGui::DragFloat("rayMarchingCloudCoverage", &rayMarchingCloudCoverage, 0.01f, -5.0f, 10.0f);
		ImGui::DragFloat("rayMarchingCloudBottom", &rayMarchingCloudBottom, 10.0f, -5000.0f, 5000.0f);
		ImGui::DragFloat("rayMarchingCloudTop", &rayMarchingCloudTop, 10.0f, -5000.0f, 5000.0f);
		ImGui::Checkbox("rayMarchingIsRialLight", &rayMarchingIsRialLight);
		ImGui::Checkbox("rayMarchingIsAnimeLight", &rayMarchingIsAnimeLight);
		ImGui::Checkbox("rayMarchingIsMotionBlur", &rayMarchingIsMotionBlur);
		bool rayMarchingPostEffect = RayMarching::GetInstance()->IsPostEffectEnabled();
		if (ImGui::Checkbox("RayMarching Post Effect", &rayMarchingPostEffect)) {
			RayMarching::GetInstance()->SetEnablePostEffect(rayMarchingPostEffect);
		}
		ImGui::DragFloat("rayMarchingCloudOpacity", &rayMarchingCloudOpacity, 0.001f, 0.0f, 0.1f);
		ImGui::Checkbox("isStorm", &isStorm);
		ImGui::DragFloat("thunderFrequency", &thunderFrequency, 0.001f, 0.0f, 10.0f);
		ImGui::DragFloat("thunderBrightness", &thunderBrightness, 0.01f, 0.0f, 300.0f);
		ImGui::DragFloat("horizonHeight", &horizonHeight, 0.01f, 0.0f, 1.0f);
		ImGui::DragFloat("fogDensity", &fogDensity, 0.01f, 0.0f, 1.0f);
		ImGui::DragFloat("fogHeight", &fogHeight, 1.0f, 0.0f, 100.0f);
		ImGui::DragFloat("fogScattering", &fogScattering, 0.01f, 0.0f, 1.0f);
		ImGui::ColorEdit3("fogColor", &fogColor.x);

	#pragma endregion

		// Gizmo
		ImGuiFunction::GetInstance()->GizmoUpdate(*level, levelObjects, spawnerPreviewObjects, pathPreviewObjects, true);
		ImGui::End();
	}

	// --- レールプリセットウィンドウ ---
	ImGuiFunction::GetInstance()->RailPresets(*level, levelObjects, *railCamera, activeRailGroupName_, isDebugCamera);

	// --- Unity 風 Hierarchy ウィンドウ ---
	ImGuiFunction::GetInstance()->Hierarchy(*level, levelObjects, *railCamera, activeRailGroupName_, cameraObject);

	// --- アセットブラウザ ウィンドウ ---
	ImGuiFunction::GetInstance()->Asset(*level, levelObjects);

	// --- インスペクター ウィンドウ ---
	ImGuiFunction::GetInstance()->Inspector(*level, levelObjects, *railCamera, camera, cameraObject);

	if (!ImGuiFunction::GetInstance()->ShouldDrawDockableWindow("Settings")) {
		// Settings が別タブでも、Game 上のギズモは常に操作できるようにする。
		ImGuiFunction::GetInstance()->GizmoUpdate(*level, levelObjects, spawnerPreviewObjects, pathPreviewObjects, false);
	}
	ImGuiFunction::GetInstance()->UpdateDockingGuide();

#endif

}

void GamePlayScene::Draw2D() {
	// 2Dオブジェクトの描画準備
	SpriteCommon::GetInstance()->SetCommonPipelineState();

	// スプライト描画
	for (const auto& levelObject : levelObjects) {
		if (auto* spriteRenderer = levelObject->GetComponent<SpriteRendererComponent>()) {
			if (levelObject->IsActive() && spriteRenderer->IsEnabled() && spriteRenderer->IsPostEffectEnabled()) {
				spriteRenderer->DrawSprite();
			}
		}
		if (auto* textRenderer = levelObject->GetComponent<TextRendererComponent>()) {
			if (levelObject->IsActive() && textRenderer->IsEnabled() && textRenderer->IsPostEffectEnabled()) {
				textRenderer->DrawTextSprite();
			}
		}
	}
}

void GamePlayScene::DrawPostEffectExcluded2D() {
	// 対象外 UI は HDR シーンバッファへは描かない。最終合成後に描くことで、
	// マスク方式では防げないブルームのにじみや画面全体エフェクトも受けなくなる。
	for (const auto& levelObject : levelObjects) {
		if (auto* spriteRenderer = levelObject->GetComponent<SpriteRendererComponent>()) {
			if (levelObject->IsActive() && spriteRenderer->IsEnabled() && !spriteRenderer->IsPostEffectEnabled()) {
				spriteRenderer->DrawSprite();
			}
		}
		if (auto* textRenderer = levelObject->GetComponent<TextRendererComponent>()) {
			if (levelObject->IsActive() && textRenderer->IsEnabled() && !textRenderer->IsPostEffectEnabled()) {
				textRenderer->DrawTextSprite();
			}
		}
	}

	if (!isClearAction || !player->IsDeath()) {
		for (const auto& warning : attackWarnings_) {
			if (!warning->IsActive()) continue;
			if (auto* sprite = warning->GetComponent<SpriteRendererComponent>(); sprite && sprite->IsEnabled()) {
				sprite->DrawSprite();
			}
		}

		auto drawErrorWindows = [](const auto& windows) {
			for (const auto& window : windows) {
				if (!window->IsActive()) continue;
				if (auto* sprite = window->GetComponent<SpriteRendererComponent>()) {
					if (sprite->IsEnabled()) sprite->DrawSprite();
				}
			}
			};
		for (const auto& closing : closingErrorWindows_) drawErrorWindows(closing.windows);
		drawErrorWindows(errorWindows_);
	}
}

void GamePlayScene::UpdateAttackWarnings(float deltaTime, float unscaledDeltaTime) {
	struct VisibleWarning {
		const GameObject* target;
		Vector2 position;
	};
	std::vector<VisibleWarning> visibleWarnings;
	const Camera* activeCamera = CameraManager::GetInstance()->GetActiveCamera();
	if (!activeCamera) {
		for (size_t i = 0; i < attackWarnings_.size(); ++i) {
			attackWarnings_[i]->SetActive(false);
			attackWarningTargets_[i] = nullptr;
		}
		return;
	}
	const Matrix4x4& viewProjection = activeCamera->GetViewProjectionMatrix();
	auto collectWarning = [&](const std::unique_ptr<GameObject>& object) {
		if (!object->IsActive()) return;
		const auto* enemy = object->GetComponent<Enemy>();
		if (!enemy || !enemy->IsEnabled()) return;
		const float remaining = enemy->GetNextPathAttackDelay();
		if (remaining < 0.0f) return;

		const Vector3 position = enemy->GetTransform().translate;
		const float w = position.x * viewProjection.m[0][3] + position.y * viewProjection.m[1][3] +
			position.z * viewProjection.m[2][3] + viewProjection.m[3][3];
		if (w <= 0.0001f) return;
		const Vector3 ndc = VectorTransform(position, viewProjection);
		if (ndc.x < -1.0f || ndc.x > 1.0f || ndc.y < -1.0f || ndc.y > 1.0f ||
			ndc.z < 0.0f || ndc.z > 1.0f) return;

		const float x = (ndc.x + 1.0f) * 0.5f * WindowAPI::kClientWidth;
		const float y = (1.0f - ndc.y) * 0.5f * WindowAPI::kClientHeight;
		visibleWarnings.push_back({ object.get(),{
			(std::clamp)(x + 100.0f, 100.0f, static_cast<float>(WindowAPI::kClientWidth) - 100.0f),
			(std::clamp)(y + 100.0f, 100.0f, static_cast<float>(WindowAPI::kClientHeight) - 100.0f) } });
		};
	for (const auto& object : enemies) collectWarning(object);
	for (const auto& object : levelObjects) collectWarning(object);

	// 引き続き表示する敵には同じインスタンスを使い、イージングを毎フレーム再開しない。
	for (size_t i = 0; i < attackWarnings_.size(); ++i) {
		const auto found = std::find_if(visibleWarnings.begin(), visibleWarnings.end(), [&](const VisibleWarning& visible) {
			return visible.target == attackWarningTargets_[i];
			});
		if (found == visibleWarnings.end()) {
			attackWarnings_[i]->SetActive(false);
			attackWarningTargets_[i] = nullptr;
		}
	}
	for (const VisibleWarning& visible : visibleWarnings) {
		auto target = std::find(attackWarningTargets_.begin(), attackWarningTargets_.end(), visible.target);
		if (target == attackWarningTargets_.end()) {
			target = std::find(attackWarningTargets_.begin(), attackWarningTargets_.end(), nullptr);
			if (target == attackWarningTargets_.end()) {
				auto warning = attackWarningsTemplate_.Instantiate("PathAttackWarning");
				if (!warning) continue;
				if (!warning->GetComponent<RectTransformComponent>() || !warning->GetComponent<SpriteRendererComponent>()) {
					OutputDebugStringA("Warning template requires RectTransform and SpriteRenderer.\n");
					continue;
				}
				attackWarnings_.push_back(std::move(warning));
				attackWarningTargets_.push_back(nullptr);
				target = attackWarningTargets_.end() - 1;
			}
			*target = visible.target;
			const size_t index = static_cast<size_t>(target - attackWarningTargets_.begin());
			attackWarnings_[index]->SetActive(true);
			if (auto* easing = attackWarnings_[index]->GetComponent<EasingComponent>()) easing->Play(0);
		}
		const size_t index = static_cast<size_t>(target - attackWarningTargets_.begin());
		auto& warning = attackWarnings_[index];
		warning->GetComponent<RectTransformComponent>()->SetPosition(visible.position);
		if (auto* easing = warning->GetComponent<EasingComponent>()) easing->SetDeltaTime(deltaTime, unscaledDeltaTime);
		warning->Update();
	}
}

void GamePlayScene::Draw3D() {
	// スカイボックス
	//Skybox::GetInstance()->Draw();

	// 3Dオブジェクトの描画準備
	ObjectCommon::GetInstance()->SetCommonPipelineState();

	// レベルオブジェクト
	for (auto& object : levelObjects) {
		object->Draw();
	}
	// スポナーの敵出現プレビューの描画
	for (auto& preview : spawnerPreviewObjects) {
		preview->Draw();
	}
	// 敵の移動制御点プレビューの描画
	for (auto& preview : pathPreviewObjects) {
		preview->Draw();
	}

	// 敵の描画
	for (auto& enemyObject : enemies) {
		enemyObject->Draw();
	}

#ifdef _DEBUG
	// 1. Line専用のグラフィックスパイプラインとルートシグネイチャを設定
	LineCommon::GetInstance()->SetCommonPipelineState(); //[cite: 18, 19]

	// 2. 蓄積された線の描画コマンドを発行
	debugLineNormal->Update();
	debugLineNormal->Draw();

	debugLineHit->Update();
	debugLineHit->Draw();

#endif

#if defined(ENABLE_PATH_DEBUG_VISUALS)
	LineCommon::GetInstance()->SetCommonPipelineState();
	pathDebugLine->Clear();
	AddSpawnerPathDebugLines(*pathDebugLine, levelObjects, *level->GetLevelData());
	pathDebugLine->Update();
	pathDebugLine->Draw();
#endif

	railCamera->EditorDraw();

	// 3Dオブジェクト描画
	//for (int i = 0; i < 2; i++) {
	//	object[i]->Draw();
	//}


	// アウトライン描画準備
	ObjectCommon::GetInstance()->SetOutlinePipelineState();

	// アウトラインを有効化したレベルオブジェクトのみを描画する。
	for (const auto& object : levelObjects) {
		if (auto* renderer = object->GetComponent<ModelRendererComponent>()) {
			renderer->DrawOutline();
		}
	}

}

void GamePlayScene::DrawShadow() {
	for (auto& object : levelObjects) {
		object->DrawShadow();
	}
	for (auto& preview : spawnerPreviewObjects) {
		preview->DrawShadow();
	}
	for (auto& preview : pathPreviewObjects) {
		preview->DrawShadow();
	}
	for (auto& enemyObject : enemies) {
		enemyObject->DrawShadow();
	}
}

void GamePlayScene::DrawPostEffectMask() {
	for (const auto& object : levelObjects) {
		object->DrawPostEffectMask();
	}
	for (const auto& preview : spawnerPreviewObjects) {
		preview->DrawPostEffectMask();
	}
	for (const auto& preview : pathPreviewObjects) {
		preview->DrawPostEffectMask();
	}
	for (const auto& enemyObject : enemies) {
		enemyObject->DrawPostEffectMask();
	}
}

void GamePlayScene::Finalize() {
	ImGuiFunction::GetInstance()->ClearSceneSelection();
	CameraManager::GetInstance()->RemoveCamera("main");
}

void GamePlayScene::ResetEnemySpawning() {
#if defined(_DEBUG) || defined(USE_IMGUI)
	OutputDebugStringA("[SpawnDiag] reset all spawners and remove existing enemies\n");
	spawnDiagnosticOwners.clear();
	spawnDiagnosticStatusTimer = 0.0f;
#endif
	for (const auto& levelObject : levelObjects) {
		if (auto* spawner = levelObject->GetComponent<EnemySpawnerComponent>()) {
			spawner->ResetSpawnState();
		}
	}

	// 既存の敵を破棄する前に、プレイヤーが保持するロックオン参照を解除する。
	for (const auto& enemyObject : enemies) {
		if (player) {
			player->RemoveBulletTarget(enemyObject->GetComponent<Enemy>());
		}
	}
	enemies.clear();
}

void GamePlayScene::CreateLevel() {
	auto configureEasing = [](GameObject& gameObject, const ObjectData& objectData) {
		if (std::find(objectData.components.begin(), objectData.components.end(), "Easing") != objectData.components.end()) {
			gameObject.AddComponent<EasingComponent>()->Configure(objectData.easings);
		}
		};
	auto configureParticle = [](GameObject& gameObject, const ObjectData& objectData) {
		if (std::find(objectData.components.begin(), objectData.components.end(), "Particle") != objectData.components.end()) {
			gameObject.AddComponent<ParticleComponent>()->Configure(
				objectData.particles.empty() ? std::vector<ParticleComponentData>{ objectData.particle } : objectData.particles);
		}
		};
	auto configureEffects = [](GameObject& gameObject, const ObjectData& objectData) {
		if (std::find(objectData.components.begin(), objectData.components.end(), "Sound") != objectData.components.end()) {
			gameObject.AddComponent<SoundComponent>(objectData.sound);
		}
		if (std::find(objectData.components.begin(), objectData.components.end(), "Trail") != objectData.components.end()) {
			gameObject.AddComponent<TrailComponent>()->Configure(objectData.trails);
		}
		};
	auto hideEditorOnlyModelInRelease = [](ModelRendererComponent& renderer, const ObjectData& objectData) {
	#ifndef USE_IMGUI
		const bool isRail = objectData.type == "RAIL" || objectData.type == "rail";
		const bool isRailPoint = std::find(objectData.components.begin(), objectData.components.end(), "RailPoint") != objectData.components.end();
		if (isRail || isRailPoint) {
			renderer.SetEnabled(false);
		}
	#else
		(void)renderer;
		(void)objectData;
	#endif
		};

	for (auto& objectData : level->GetLevelData()->objects) {
		if (objectData.type == "MESH" || objectData.type == "mesh") {
			// 1. GameObject の生成
			auto gameObject = std::make_unique<GameObject>(objectData.name);

			// 2. TransformComponent を追加してトランスフォーム情報をセット
			auto transform = gameObject->AddComponent<TransformComponent>();
			transform->SetTranslate(objectData.transform.translate);
			transform->SetRotate(objectData.transform.rotate);
			transform->SetScale(objectData.transform.scale);

			// 3. ModelRendererComponent を追加して 3D モデルをセット
			auto modelRenderer = gameObject->AddComponent<ModelRendererComponent>();
			LevelEditorCommon::ConfigureBuildingLod(*modelRenderer, objectData);
			if (!modelRenderer->HasLod()) {
				modelRenderer->SetModel(objectData.file_name);
			}
			modelRenderer->SetMaxDrawDistance(objectData.maxDrawDistance);
			modelRenderer->SetOutlineEnabled(objectData.modelOutlineEnabled);
			modelRenderer->SetOutlineThickness(objectData.modelOutlineThickness);
			modelRenderer->SetOutlineColor(objectData.modelOutlineColor);
			modelRenderer->SetColorOverrideEnabled(objectData.modelColorOverrideEnabled);
			modelRenderer->SetColorOverride(objectData.modelColorOverride);
			modelRenderer->SetColorOverrideUnlit(objectData.modelColorOverrideUnlit);
			modelRenderer->SetToonShadingEnabled(objectData.modelToonShading);
			modelRenderer->SetMotionBlurEnabled(objectData.modelMotionBlurEnabled);
			modelRenderer->SetTextureOverride(objectData.modelTextureOverride);
			hideEditorOnlyModelInRelease(*modelRenderer, objectData);
			if (std::find(objectData.components.begin(), objectData.components.end(), "ObjectRailMovement") != objectData.components.end()) {
				auto* railMovement = gameObject->AddComponent<ObjectRailMovementComponent>();
				railMovement->Configure(objectData.objectRailPoints, objectData.objectRailSpeed,
					objectData.objectRailLoop, objectData.objectRailOrientToPath, objectData.objectRailPlayOnStart,
					objectData.objectRailPointRotations, objectData.objectRailUsePointRotations);
			}

			// 4. アタッチされたコンポーネントを一括初期化
			configureEasing(*gameObject, objectData);
			configureParticle(*gameObject, objectData);
			configureEffects(*gameObject, objectData);
			gameObject->SetActive(objectData.active);
			gameObject->SetEnablePostEffect(objectData.enablePostEffect);
			gameObject->Initialize();

			// 5. コンテナに登録
			levelObjects.push_back(std::move(gameObject));

			std::string debugMsg = "LevelObject File: [" + objectData.file_name + "]\n";
			OutputDebugStringA(debugMsg.c_str());
		} else if (objectData.type == "RAIL" || objectData.type == "rail") {
			// ★ JSONから読み込んだ座標と回転を RailCamera の制御点として追加
			railCamera->AddPoint(objectData.transform.translate, objectData.transform.rotate);

			// ★ ここから追加: 実体のGameObjectを生成してシーンに配置する
			auto gameObject = std::make_unique<GameObject>(objectData.name);
			auto transform = gameObject->AddComponent<TransformComponent>();

			transform->SetTranslate(objectData.transform.translate);
			transform->SetRotate(objectData.transform.rotate);
			transform->SetScale(objectData.transform.scale);

			// モデルのセット (JSONにファイル名がない場合は "rail.obj" をデフォルトにする)
			auto modelRenderer = gameObject->AddComponent<ModelRendererComponent>();
			std::string modelName = objectData.file_name.empty() ? "rail.obj" : objectData.file_name;
			modelRenderer->SetModel(modelName);
			modelRenderer->SetOutlineEnabled(objectData.modelOutlineEnabled);
			modelRenderer->SetOutlineThickness(objectData.modelOutlineThickness);
			modelRenderer->SetOutlineColor(objectData.modelOutlineColor);
			modelRenderer->SetColorOverrideEnabled(objectData.modelColorOverrideEnabled);
			modelRenderer->SetColorOverride(objectData.modelColorOverride);
			modelRenderer->SetColorOverrideUnlit(objectData.modelColorOverrideUnlit);
			modelRenderer->SetToonShadingEnabled(objectData.modelToonShading);
			modelRenderer->SetMotionBlurEnabled(objectData.modelMotionBlurEnabled);
			modelRenderer->SetTextureOverride(objectData.modelTextureOverride);
			hideEditorOnlyModelInRelease(*modelRenderer, objectData);
			gameObject->AddComponent<RailPointComponent>();
			if (std::find(objectData.components.begin(), objectData.components.end(), "ObjectRailMovement") != objectData.components.end()) {
				auto* railMovement = gameObject->AddComponent<ObjectRailMovementComponent>();
				railMovement->Configure(objectData.objectRailPoints, objectData.objectRailSpeed,
					objectData.objectRailLoop, objectData.objectRailOrientToPath, objectData.objectRailPlayOnStart,
					objectData.objectRailPointRotations, objectData.objectRailUsePointRotations);
			}

			configureEasing(*gameObject, objectData);
			configureParticle(*gameObject, objectData);
			configureEffects(*gameObject, objectData);
			gameObject->SetActive(objectData.active);
			gameObject->SetEnablePostEffect(objectData.enablePostEffect);
			gameObject->Initialize();
			levelObjects.push_back(std::move(gameObject));

		} else if (objectData.type == "SPAWNER" || objectData.type == "spawner") {
			// SPAWNER の実体オブジェクトを生成して levelObjects に登録する
			auto gameObject = std::make_unique<GameObject>(objectData.name);

			auto transform = gameObject->AddComponent<TransformComponent>();
			transform->SetTranslate(objectData.transform.translate);
			transform->SetRotate(objectData.transform.rotate);
			transform->SetScale(objectData.transform.scale);

			// エディタ表示用のモデルをアタッチ
			auto modelRenderer = gameObject->AddComponent<ModelRendererComponent>();
			modelRenderer->SetModel("cube.gltf");
			modelRenderer->SetOutlineEnabled(objectData.modelOutlineEnabled);
			modelRenderer->SetOutlineThickness(objectData.modelOutlineThickness);
			modelRenderer->SetOutlineColor(objectData.modelOutlineColor);
			modelRenderer->SetColorOverrideEnabled(objectData.modelColorOverrideEnabled);
			modelRenderer->SetColorOverride(objectData.modelColorOverride);
			modelRenderer->SetColorOverrideUnlit(objectData.modelColorOverrideUnlit);
			modelRenderer->SetToonShadingEnabled(objectData.modelToonShading);
			modelRenderer->SetMotionBlurEnabled(objectData.modelMotionBlurEnabled);
			modelRenderer->SetTextureOverride(objectData.modelTextureOverride);

			// ゲームロジック用のスポナーも同じ GameObject にアタッチする。
			auto* spawner = gameObject->AddComponent<EnemySpawnerComponent>();
			spawner->Configure(objectData.spawnDataList, objectData.spawnDistance, railCamera.get());
			if (std::find(objectData.components.begin(), objectData.components.end(), "ObjectRailMovement") != objectData.components.end()) {
				auto* railMovement = gameObject->AddComponent<ObjectRailMovementComponent>();
				railMovement->Configure(objectData.objectRailPoints, objectData.objectRailSpeed,
					objectData.objectRailLoop, objectData.objectRailOrientToPath, objectData.objectRailPlayOnStart,
					objectData.objectRailPointRotations, objectData.objectRailUsePointRotations);
			}

			configureEasing(*gameObject, objectData);
			configureParticle(*gameObject, objectData);
			configureEffects(*gameObject, objectData);
			gameObject->SetActive(objectData.active);
			gameObject->SetEnablePostEffect(objectData.enablePostEffect);
			gameObject->Initialize();
			levelObjects.push_back(std::move(gameObject));
		} else if (objectData.type == "EMPTY" || objectData.type == "empty") {
			// Empty は Transform だけを持つ、Hierarchy 用の GameObject。
			auto gameObject = std::make_unique<GameObject>(objectData.name);
			gameObject->GetTransformComponent()->SetTransform(objectData.transform);

			const auto hasComponent = [&objectData](const char* componentName) {
				return std::find(objectData.components.begin(), objectData.components.end(), componentName) != objectData.components.end();
				};
			if (hasComponent("ModelRenderer")) {
				auto* renderer = gameObject->AddComponent<ModelRendererComponent>();
				LevelEditorCommon::ConfigureBuildingLod(*renderer, objectData);
				if (!renderer->HasLod()) {
					renderer->SetModel(objectData.file_name.empty() ? "cube.gltf" : objectData.file_name);
				}
				renderer->SetMaxDrawDistance(objectData.maxDrawDistance);
				renderer->SetOutlineEnabled(objectData.modelOutlineEnabled);
				renderer->SetOutlineThickness(objectData.modelOutlineThickness);
				renderer->SetOutlineColor(objectData.modelOutlineColor);
				renderer->SetColorOverrideEnabled(objectData.modelColorOverrideEnabled);
				renderer->SetColorOverride(objectData.modelColorOverride);
				renderer->SetColorOverrideUnlit(objectData.modelColorOverrideUnlit);
				renderer->SetToonShadingEnabled(objectData.modelToonShading);
				renderer->SetMotionBlurEnabled(objectData.modelMotionBlurEnabled);
				renderer->SetTextureOverride(objectData.modelTextureOverride);
				hideEditorOnlyModelInRelease(*renderer, objectData);
			}
			if (hasComponent("RectTransform") || hasComponent("Button")) {
				auto* rectTransform = gameObject->AddComponent<RectTransformComponent>();
				rectTransform->SetPosition(objectData.rectPosition);
				rectTransform->SetRotation(objectData.rectRotation);
				rectTransform->SetScale(objectData.rectScale);
			}
			if (hasComponent("Button")) {
				auto* button = gameObject->AddComponent<ButtonComponent>();
				button->SetPosition(objectData.rectPosition);
				button->SetSize(objectData.buttonSize);
				button->SetRotation(objectData.buttonRotation);
			}
			if (hasComponent("Collider")) {
				auto* collider = gameObject->AddComponent<ColliderComponent>();
				collider->SetSize(objectData.colliderSize);
				collider->SetCenterOffset(objectData.colliderCenterOffset);
			}
			if (hasComponent("SpriteRenderer")) {
				if (!gameObject->GetComponent<RectTransformComponent>()) {
					gameObject->AddComponent<RectTransformComponent>();
				}
				auto* spriteRenderer = gameObject->AddComponent<SpriteRendererComponent>();
				spriteRenderer->SetTexture(objectData.sprite_file_name.empty() ? "Resource/title/title.png" : objectData.sprite_file_name);
				spriteRenderer->SetSize(objectData.spriteSize);
				spriteRenderer->SetRadialGauge(objectData.radialGauge);
				spriteRenderer->SetEmissive(objectData.spriteEmissiveColor, objectData.spriteEmissiveIntensity);
				spriteRenderer->SetColor(objectData.spriteColor);
				spriteRenderer->SetUVScale(objectData.spriteUVScale);
				spriteRenderer->SetUVOffset(objectData.spriteUVOffset);
				spriteRenderer->SetUVRotation(objectData.spriteUVRotation);
				spriteRenderer->SetEnablePostEffect(objectData.spriteEnablePostEffect);
			}
			if (hasComponent("TextRenderer")) {
				if (!gameObject->GetComponent<RectTransformComponent>()) {
					gameObject->AddComponent<RectTransformComponent>();
				}
				auto* textRenderer = gameObject->AddComponent<TextRendererComponent>();
				textRenderer->SetText(objectData.text);
				textRenderer->SetFontFamilyUtf8(objectData.textFontFamily);
				textRenderer->SetFontSize(objectData.textFontSize);
				textRenderer->SetColor(objectData.textColor);
				textRenderer->SetMaxWidth(objectData.textMaxWidth);
				textRenderer->SetBold(objectData.textBold);
				textRenderer->SetOutlineEnabled(objectData.textOutlineEnabled);
				textRenderer->SetOutlineThickness(objectData.textOutlineThickness);
				textRenderer->SetOutlineColor(objectData.textOutlineColor);
				textRenderer->SetEmissive(objectData.textEmissiveColor, objectData.textEmissiveIntensity);
				textRenderer->SetCharacterSpacing(objectData.textCharacterSpacing);
				textRenderer->SetEnablePostEffect(objectData.textEnablePostEffect);
				textRenderer->SetMeshOffsets(objectData.textMeshOffsets);
			}
			if (hasComponent("RailPoint")) {
				gameObject->AddComponent<RailPointComponent>();
			}
			if (hasComponent("ObjectRailMovement")) {
				auto* railMovement = gameObject->AddComponent<ObjectRailMovementComponent>();
				railMovement->Configure(objectData.objectRailPoints, objectData.objectRailSpeed,
					objectData.objectRailLoop, objectData.objectRailOrientToPath, objectData.objectRailPlayOnStart,
					objectData.objectRailPointRotations, objectData.objectRailUsePointRotations);
			}
			if (hasComponent("Camera")) {
				auto* cameraComponent = gameObject->AddComponent<CameraComponent>();
				// The first Camera component in the level is the default main camera.
				if (!camera) {
					camera = cameraComponent;
					cameraObject = gameObject.get();
				}
			}
			if (hasComponent("EnemySpawner")) {
				auto* spawner = gameObject->AddComponent<EnemySpawnerComponent>();
				spawner->Configure(objectData.spawnDataList, objectData.spawnDistance, railCamera.get());
			}
			if (hasComponent("Player")) {
				player = gameObject->AddComponent<Player>();
				defaultPlayerObject.reset();
				playerObject = gameObject.get();
			}
			if (hasComponent("FighterJet")) {
				auto* enemy = gameObject->AddComponent<FighterJet>();
				enemy->SetTransform(objectData.transform);
			}

			configureEasing(*gameObject, objectData);
			configureParticle(*gameObject, objectData);
			configureEffects(*gameObject, objectData);
			gameObject->SetActive(objectData.active);
			gameObject->SetEnablePostEffect(objectData.enablePostEffect);
			gameObject->Initialize();
			levelObjects.push_back(std::move(gameObject));
		}

	}

}

// ゲーム進行中にも使うため、エディタ専用の USE_IMGUI ブロック外で定義する。
void GamePlayScene::ActiveSwicth(GameObject* object, bool isActive) {
	if (object) {
		object->SetActive(isActive);
	}
}

void GamePlayScene::SetGroupActive(const std::string& groupName, bool active) {
	if (!level || !level->GetLevelData()) {
		return;
	}

	const auto& objects = level->GetLevelData()->objects;

	for (size_t i = 0;i < levelObjects.size() && i < objects.size(); ++i) {

		if (objects[i].groupName == groupName && levelObjects[i]) {
			levelObjects[i]->SetGroupActive(active);
		}
	}
}

void GamePlayScene::HudInactive() {
	// hud非表示
	auto* reticle_1 = GameObject::FindByName("reticle_1");
	auto* reticle_2 = GameObject::FindByName("reticle_2");
	auto* reticle_3 = GameObject::FindByName("reticle_3");
	auto* LockOn_Reticle = GameObject::FindByName("LockOn_Reticle");
	auto* arrow = GameObject::FindByName("arrow");
	auto* gauge = GameObject::FindByName("Gauge");
	auto* hpGauge = GameObject::FindByName("HpGauge");
	auto* hpGauge_Damage = GameObject::FindByName("HpGauge_Damage");
	auto* ultGauge = GameObject::FindByName("UltGauge");
	auto* lockOnGauge = GameObject::FindByName("LockOnGauge");
	auto* missileWarning = GameObject::FindByName("MissileWarning");
	auto* missileWarningText = GameObject::FindByName("MissileWarningText");
	auto* scoreText = GameObject::FindByName("ScoreText");
	auto* scoreValueText = GameObject::FindByName("ScoreValueText");
	auto* comboTex = GameObject::FindByName("ComboTex");
	auto* comboValueText = GameObject::FindByName("ComboValueText");
	auto* killScore = GameObject::FindByName("KillScore");
	auto* scoreLine = GameObject::FindByName("ScoreLine");
	auto* rating = GameObject::FindByName("Rating");
	auto* ratingScore = GameObject::FindByName("RatingScore");

	ActiveSwicth(reticle_1, false);
	ActiveSwicth(reticle_2, false);
	ActiveSwicth(reticle_3, false);
	ActiveSwicth(LockOn_Reticle, false);
	ActiveSwicth(arrow, false);
	ActiveSwicth(gauge, false);
	ActiveSwicth(hpGauge, false);
	ActiveSwicth(hpGauge_Damage, false);
	ActiveSwicth(ultGauge, false);
	ActiveSwicth(lockOnGauge, false);
	ActiveSwicth(missileWarning, false);
	ActiveSwicth(missileWarningText, false);
	ActiveSwicth(scoreText, false);
	ActiveSwicth(scoreValueText, false);
	ActiveSwicth(comboTex, false);
	ActiveSwicth(comboValueText, false);
	ActiveSwicth(killScore, false);
	ActiveSwicth(scoreLine, false);
	ActiveSwicth(rating, false);
	ActiveSwicth(ratingScore, false);

	isMissileWarningActive = false;
}

