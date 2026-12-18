#include "TitleScene.h"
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
#include "ButtonComponent.h"
#include "FighterJet.h"
#include "SpriteRendererComponent.h"
#include "TextRendererComponent.h"
#include "TextMeshEditorGizmo.h"
#include "RectTransformComponent.h"
#include "ColliderComponent.h"
#include "LevelEditorCommon.h"
#include "LevelObjectFactory.h"
#include "SkyBox.h"
#include "LineCommon.h"
#include "ModelManager.h"
#include <cstring>
#include <cctype>
#include <filesystem>

void TitleScene::Initialize() {

	railCamera = std::make_unique<RailCamera>();
	railCamera->Initialize();

	// レベル
	level = std::make_unique<Level>();
	level->LoadJson("TitleScene");
	activeRailGroupName_ = level->GetLevelData()->activeRailCameraGroup;
	CreateLevel();
	if (!camera) {
		fallbackCameraObject = std::make_unique<GameObject>("MainCamera");
		fallbackCameraObject->GetTransformComponent()->SetTransform(cameraTransform);
		camera = fallbackCameraObject->AddComponent<CameraComponent>();
		fallbackCameraObject->Initialize();
		cameraObject = fallbackCameraObject.get();
	}
	// レベルに配置された MainCamera も、シーンで定義した初期位置・回転から開始する。
	// CameraComponent のセッター経由にして、GameObject の Transform と Camera 本体を同期する。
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

	// 当たり判定の線
	debugLineNormal = std::make_unique<Line>();
	debugLineNormal->Initialize(camera->GetCamera());
	debugLineNormal->SetColor({ 0.0f, 1.0f, 0.0f, 1.0f }); // 緑色を固定セット

	debugLineHit = std::make_unique<Line>();
	debugLineHit->Initialize(camera->GetCamera());
	debugLineHit->SetColor({ 1.0f, 0.0f, 0.0f, 1.0f }); // 赤色を固定セット

	// トレイルエフェクト
	trailEffect = std::make_shared<TrailEffect>();
	trailEffect->Initialize("Resource/trail/trail.png", trailTransform, width, trailMaxLifeTime);

}

void TitleScene::Update(float deltaTime, [[maybe_unused]] float unscaledDeltaTime) {
	// 入力取得
	auto input = Input::GetInstance();
	// カメラ更新
	CameraManager::GetInstance()->Update();

	trailEffect->Editor();

	// タイトルロゴ
	auto* logoAnimation = GameObject::FindByName("logoAnimation");
	auto* logoTextObject1 = GameObject::FindByName("logoText_1");
	auto* logoTextObject2 = GameObject::FindByName("logoText_2");
	auto* logoTextObject3 = GameObject::FindByName("logoText_3");
	auto* keyTextObject = GameObject::FindByName("keyText");

	// ロゴアニメーションが終わったらロゴテキストをフェードイン
	if (logoAnimation) {
		auto* rail = logoAnimation->GetComponent<ObjectRailMovementComponent>();
		if (rail && !rail->IsPlaying()) {
			auto* logoText1 = logoTextObject1 ? logoTextObject1->GetComponent<TextRendererComponent>() : nullptr;
			auto* logoText2 = logoTextObject2 ? logoTextObject2->GetComponent<TextRendererComponent>() : nullptr;
			auto* logoText3 = logoTextObject3 ? logoTextObject3->GetComponent<TextRendererComponent>() : nullptr;
			auto* keyText = keyTextObject ? keyTextObject->GetComponent<TextRendererComponent>() : nullptr;
			auto setAlpha = [logoText1, logoText2, logoText3, keyText](float alpha) {
				
				auto color = logoText1->GetColor();
				if (alpha < 0.1f) {
					color.w = alpha;
					logoText1->SetColor(color);
				}

				color = logoText2->GetColor();
				color.w = alpha;
				logoText2->SetColor(color);

				color = logoText3->GetColor();
				color.w = alpha;
				logoText3->SetColor(color);

				color = keyText->GetColor();
				color.w = alpha;
				keyText->SetColor(color);
			};

			float alpha = logoText2->GetColor().w;
			if (isTransition) {
				setAlpha(std::clamp(alpha - deltaTime * logoAlphaTime, 0.0f, 1.0f));
				if (auto* transition = GameObject::FindByName("transition"); transition && transition->IsActive()) {
					auto* transitionAnimation = transition->GetComponent<ObjectRailMovementComponent>();
					if (transitionAnimation && !transitionAnimation->IsPlaying()) {
						SceneManager::GetInstance()->ChangeScene("SELECT");
					}
				}
			} else if (isStartLogo) {
				alpha = std::clamp(alpha + deltaTime * logoAlphaTime, 0.0f, 1.0f);
				setAlpha(alpha);
				if (alpha >= 1.0f) {
					isStartLogo = false;
				}
			} else if (keyText) {
				alpha = keyText->GetColor().w;
				if (alpha >= 1.0f) {
					keyTextState_ = FADE_OUT;
				} else if (alpha <= 0.0f) {
					keyTextState_ = FADE_IN;
				}
				alpha = keyTextState_ == FADE_IN ?
					std::clamp(alpha + deltaTime * logoAlphaTime, 0.0f, 1.0f) :
					std::clamp(alpha - deltaTime * logoAlphaTime, 0.0f, 1.0f);
				auto color = keyText->GetColor();
				color.w = alpha;
				keyText->SetColor(color);
			}

			if (!isStartLogo && input->TriggerKey(DIK_SPACE) || input->TriggerPadButton(0,0)) {
				isTransition = true;
				if (auto* transition = GameObject::FindByName("transition"); transition && !transition->IsActive()) {
					logoAnimation->SetActive(false);
					transition->SetActive(true);
				}
			}


		}

	}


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
		// レール開始時はデバッグカメラよりレールカメラを優先する。
		if (railCamera->IsRailActive()) {
			isDebugCamera = false;
		}
		railCamera->SetDeltaTime(deltaTime);
		railCamera->Update();
	}

	// デバックカメラ処理
#ifdef USE_IMGUI
	if (isDebugCamera) {
		const Vector2 mousePosition = input->GetMouseScreen();
		const bool isMouseInGameView = ImGuiFunction::GetInstance()->ShouldDrawDockableWindow("Game") &&
			mousePosition.x >= gameViewPosition.x && mousePosition.x < gameViewPosition.x + gameViewSize.x &&
			mousePosition.y >= gameViewPosition.y && mousePosition.y < gameViewPosition.y + gameViewSize.y;
		// カメラは中ドラッグ／ホイール操作中だけ入力を読む。ImGui 上の操作を
		// DirectInput が継続して消費しないようにする。
		const bool isDebugCameraInputActive = input->IsMouseButtonPressed(2) ||
			input->GetMouseWheel() != 0;
		if (isMouseInGameView && isDebugCameraInputActive) {
			camera->DebugCameraUpdate();
		}
	} else
	#endif
	{
		// レール再生中だけ Empty のカメラをレール座標で動かす。
		// 非再生時は CameraComponent が Empty の Transform をそのまま使う。
		if (railCamera->IsRailActive()) {
			camera->SetTranslate(railCamera->GetBasePosition());
			camera->SetRotate(railCamera->GetBaseRotation());
		}
		camera->Update();
	}
	cameraObject->Update();

	// *スポナーの距離判定と敵の更新* //

	// エディタカメラ操作中ではない（ゲームプレイ中）場合のみ起動・生成を進める
#ifdef USE_IMGUI
	if (!isDebugCamera) {
	#endif
		// タイトルでは表示カメラの位置をスポナーの起動基準にする。
		Vector3 targetPos = camera->GetTranslate();

		for (auto& levelObject : levelObjects) {
			auto* spawner = levelObject->GetComponent<EnemySpawnerComponent>();
			if (!spawner || !spawner->IsEnabled() || !levelObject->IsActive()) continue;
			// 一定距離に入ったら起動し、時間経過で敵が生成されて返ってくる
			auto spawnedEnemies = spawner->Spawn(deltaTime, targetPos);

			// 返ってきた敵をシーンの敵リストに移動
			for (auto& newEnemy : spawnedEnemies) {
				enemies.push_back(std::move(newEnemy));
			}
		}
	#ifdef USE_IMGUI
	}
#endif

	// カメラの現在の進行度を取得
	float cameraProgress = railCamera->GetRailT();

	// シーンに存在するすべての敵の更新処理
	for (auto& enemyObject : enemies) {
		if (auto* enemy = enemyObject->GetComponent<Enemy>()) {
			enemy->SetUpdateContext(camera->GetTranslate(), cameraProgress);
			enemy->SetDeltaTime(deltaTime);
			enemyObject->Update();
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
		if (auto* enemy = object->GetComponent<Enemy>()) {
			enemy->SetUpdateContext(camera->GetTranslate(), cameraProgress);
			enemy->SetDeltaTime(deltaTime);
		}
		object->Update();
	}

	// ENTERキーを押したら
	//if (input->TriggerKey(DIK_RETURN)) {
	//	// ゲームプレイシーン(次シーン)を生成
	//	SceneManager::GetInstance()->ChangeScene("TITLE");
	//}

	// 数字の０キーが押されていたら
	if (input->TriggerKey(DIK_0)) {
		OutputDebugStringA("Hit 0\n"); // 出力ウィンドウに「Hit ０」と表示

		// エフェクト有効化(色反転)
		PostEffect::GetInstance()->SetInversion(true);
	}

	// * 3Dオブジェクト* //
	for (int i = 0; i < 2; i++) {
		object[i]->Update();
	}

	// --- 撃破された敵の削除 ---
	for (auto it = enemies.begin(); it != enemies.end();) {
		auto* enemy = (*it)->GetComponent<Enemy>();
		if (enemy && enemy->IsDead()) {
			it = enemies.erase(it); // 実際の削除処理
		} else {
			++it;
		}
	}
	for (auto& levelObject : levelObjects) {
		if (auto* enemy = levelObject->GetComponent<Enemy>(); enemy && enemy->IsDead()) {
			levelObject->SetActive(false);
		}
	}

	// *当たり判定の線* //
	// 毎フレーム描画前に前フレームの線データをクリア
	debugLineNormal->Clear();
	debugLineHit->Clear();
#ifdef _DEBUG
	// 敵キャラクターの当たり判定も一括登録可能
	for (const auto& enemyObject : enemies) {
		auto* enemy = enemyObject->GetComponent<Enemy>();
		if (!enemy) continue;
		if (enemy->IsHit()) {
			DrawOBB(debugLineHit.get(), LevelEditorCommon::GetColliderOBB(enemyObject.get(), enemy->GetOBB())); // 赤用のバッファに追加
		} else {
			DrawOBB(debugLineNormal.get(), LevelEditorCommon::GetColliderOBB(enemyObject.get(), enemy->GetOBB())); // 緑用のバッファに追加
		}
	}

	// Empty に追加した Collider も緑のOBBラインで表示する。
	for (const auto& levelObject : levelObjects) {
		const auto* collider = levelObject->GetComponent<ColliderComponent>();
		if (!collider || !collider->IsEnabled() || !levelObject->IsActive()) {
			continue;
		}
		DrawOBB(debugLineNormal.get(), collider->GetOBB());
	}

	for (const auto& enemyObject : enemies) {
		auto* enemy = enemyObject->GetComponent<Enemy>();
		if (!enemy) continue;
		for (const auto& bullet : enemy->GetBullets()) {
			DrawOBB(debugLineNormal.get(), bullet->GetOBB());
		}
	}

#endif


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

	lightManager->Update();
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
	PostEffect::GetInstance()->SetFullScreenCA(isFullScreenCA);
	PostEffect::GetInstance()->SetFullScreenCAIntensity(fullScreenCAIntensity);
	// ビネット
	PostEffect::GetInstance()->SetVignette(isVignette);
	PostEffect::GetInstance()->SetVignetteIntensity(vignetteIntensity);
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
	// アイブリンク
	PostEffect::GetInstance()->SetEyeBlink(isEyeBlink);
	PostEffect::GetInstance()->SetEyeBlinkProgress(eyeBlinkProgress);
	// モニターオフ
	PostEffect::GetInstance()->SetMonitorOff(isMonitorOff);
	PostEffect::GetInstance()->SetMonitorOffProgress(monitorOffProgress);
	PostEffect::GetInstance()->SetMonitorOffCenter(monitorOffCenter);
	// グリッチノイズ
	PostEffect::GetInstance()->SetGlitch(isGlitch);
	PostEffect::GetInstance()->SetGlitchIntensity(glitchIntensity);
	PostEffect::GetInstance()->SetGlitchWaveSpeed(glitchWaveSpeed);
	PostEffect::GetInstance()->SetGlitchWaveThreshold(glitchWaveThreshold);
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
		*level, levelObjects, "TitleScene", gameViewPosition, gameViewSize, isGameViewHovered);
	ImGuiIO& editorIO = ImGui::GetIO();
	const float editorTopBarHeight = editorLayout.topBarHeight;
	const float editorLeftPaneWidth = editorLayout.leftPaneWidth;
	const float editorRightPaneWidth = editorLayout.rightPaneWidth;
	const float editorBottomPaneHeight = editorLayout.bottomPaneHeight;
	const float hierarchyHeight = editorLayout.hierarchyHeight;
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

		ImGui::DragFloat3("cameraTranslate", &cameraTransform.translate.x, 0.1f, -500.0f, 500.0f);
		ImGui::DragFloat3("cameraRotate", &cameraTransform.rotate.x, 0.01f, -10.0f, 10.0f);

		ImGui::Checkbox("isDebugCamera", &isDebugCamera);

	#pragma region ライティング
		// *ライティング* //
		ImGui::Text("Lighting"); // ライティングのテキスト

		// 平行光
		if (ImGui::TreeNode("DirectionalLight")) {
			ImGui::Checkbox("OnOff", &isDirectionalLight);
			if (isDirectionalLight) {
				ImGui::ColorEdit4("Color", &DirectionalLightColor.x);
				ImGui::DragFloat3("Direction", &DirectionalLightDirection.x, 0.01f, -100.0f, 100.0f);
				ImGui::DragFloat("Intensity", &DirectionalLightIntensity, 0.01f, 0.0f, 10.0f);
			}
			ImGui::TreePop();
		}
		// 環境光
		if (ImGui::TreeNode("AmbientLight")) {
			ImGui::Checkbox("OnOff", &isAmbientLight);
			if (isAmbientLight) {
				ImGui::ColorEdit4("Color", &AmbientLightColor.x);
				ImGui::DragFloat("Intensity", &AmbientLightIntensity, 0.01f, 0.0f, 10.0f);
			}

			ImGui::TreePop();
		}
		// ポイントライト
		if (ImGui::TreeNode("PointLight")) {
			ImGui::Checkbox("OnOff", &isPointLight);
			if (isPointLight) {
				ImGui::ColorEdit4("Color", &PointLightColor.x);
				ImGui::DragFloat3("Position", &PointLightPosition.x, 0.01f, -100.0f, 100.0f);
				ImGui::DragFloat("Intensity", &PointLightIntensity, 0.01f, 0.0f, 10.0f);
			}

			ImGui::TreePop();
		}
		// スポットライト
		if (ImGui::TreeNode("SpotLight")) {
			ImGui::Checkbox("OnOff", &isSpotLight);
			if (isSpotLight) {
				ImGui::ColorEdit4("Color", &SpotLightColor.x);
				ImGui::DragFloat3("Position", &SpotLightPosition.x, 0.01f, -100.0f, 100.0f);
				ImGui::DragFloat3("Direction", &SpotLightDirection.x, 0.01f, -100.0f, 100.0f);
				ImGui::DragFloat("Range", &SpotLightRange, 0.01f, 0.0f, 100.0f);
				ImGui::DragFloat("Intensity", &SpotLightIntensity, 0.01f, 0.0f, 10.0f);
			}

			ImGui::TreePop();
		}

	#pragma endregion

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
		if (ImGui::TreeNode("Pinch")) {
			ImGui::Checkbox("OnOff", &isPinch);
			if (isPinch) {
				ImGui::DragFloat("pinchStrength", &pinchStrength, 0.001f, -10.0f, 10.0f);
				ImGui::DragFloat2("pinchCenter", &pinchCenter.x, 0.01f, -1.0f, 1.0f);
				ImGui::DragFloat("pinchRadius", &pinchRadius, 0.01f, 0.0f, 100.0f);
			}
			ImGui::TreePop();
		}
		// アウトライン
		if (ImGui::TreeNode("Outline")) {
			ImGui::Checkbox("OnOff", &isOutline);
			if (isOutline) {
				ImGui::DragFloat("outlineThreshold", &outlineThreshold, 0.01f, 0.0f, 1.0f);
				ImGui::ColorEdit4("outlineColor", &outlineColor.x);
			}
			ImGui::TreePop();
		}
		// 平滑化
		if (ImGui::TreeNode("BoxFilter")) {
			ImGui::Checkbox("OnOff", &isBoxFilter);
			ImGui::TreePop();
		}
		// ディゾルブ
		if (ImGui::TreeNode("Dissolve")) {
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
		if (ImGui::TreeNode("RandomNoise")) {
			ImGui::Checkbox("OnOff", &isRandomNoise);
			if (isRandomNoise) {
				ImGui::DragFloat("randomNoiseIntensity", &randomNoiseIntensity, 0.01f, 0.0f, 1.0f);
			}
			ImGui::TreePop();
		}
		// アイブリンク
		if (ImGui::TreeNode("EyeBlink")) {
			ImGui::Checkbox("OnOff", &isEyeBlink);
			if (isEyeBlink) {
				ImGui::DragFloat("eyeBlinkProgress", &eyeBlinkProgress, 0.01f, 0.0f, 1.0f);
			}
			ImGui::TreePop();
		}
		// モニターオフ
		if (ImGui::TreeNode("MonitorOff")) {
			ImGui::Checkbox("OnOff", &isMonitorOff);
			if (isMonitorOff) {
				ImGui::DragFloat("monitorOffProgress", &monitorOffProgress, 0.01f, 0.0f, 1.0f);
				ImGui::DragFloat2("monitorOffCenter", &monitorOffCenter.x, 0.01f, -1.0f, 1.0f);
			}
			ImGui::TreePop();
		}
		// グリッチノイズ
		if (ImGui::TreeNode("Glitch")) {
			ImGui::Checkbox("OnOff", &isGlitch);
			if (isGlitch) {
				ImGui::DragFloat("glitchIntensity", &glitchIntensity, 0.01f, 0.0f, 1.0f);
				ImGui::DragFloat("glitchWaveSpeed", &glitchWaveSpeed, 0.01f, 0.0f, 10.0f);
				ImGui::DragFloat("glitchWaveThreshold", &glitchWaveThreshold, 0.01f, 0.0f, 1.0f);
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
		GizmoUpdate(true);
		ImGui::End();
	}

	// --- Unity 風 Hierarchy ウィンドウ ---
	if (ImGuiFunction::GetInstance()->ShouldDrawDockableWindow("Hierarchy")) {
		ImGui::SetNextWindowPos(ImVec2(0.0f, editorTopBarHeight), ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowSize(ImVec2(editorLeftPaneWidth, hierarchyHeight), ImGuiCond_FirstUseEver);
		ImGui::Begin("Hierarchy");
		ImGuiFunction::GetInstance()->TrackDockableWindow("Hierarchy");
		ImGuiFunction::GetInstance()->DrawMergedWindowTabs("Hierarchy");
		LevelEditorCommon::DrawObjectTemplates(*level, levelObjects, selectedObject, *railCamera);
		if (ImGui::Button("Create Empty")) {
			const std::string objectName = "Empty_" + std::to_string(levelObjects.size() + 1);
			auto emptyObject = std::make_unique<GameObject>(objectName);
			emptyObject->Initialize();

			selectedObject = emptyObject.get();
			levelObjects.push_back(std::move(emptyObject));

			ObjectData emptyData{};
			emptyData.type = "EMPTY";
			emptyData.name = objectName;
			emptyData.transform = selectedObject->GetTransformComponent()->GetTransform();
			level->GetLevelData()->objects.push_back(emptyData);
		}
		ImGui::SameLine();
		static char newGroupName[128]{};
		ImGui::SetNextItemWidth(160.0f);
		ImGui::InputTextWithHint("##NewGroup", "New group name", newGroupName, IM_ARRAYSIZE(newGroupName));
		ImGui::SameLine();
		if (ImGui::Button("Create Group") && newGroupName[0] != '\0') {
			const std::string groupName = newGroupName;
			auto& groups = level->GetLevelData()->groups;
			if (std::find(groups.begin(), groups.end(), groupName) == groups.end()) {
				groups.push_back(groupName);
			}
			newGroupName[0] = '\0';
		}

		ImGui::Separator();
		std::string groupToDelete;
		int objectToDuplicate = -1;
		int objectToDelete = -1;
		size_t reorderSource = levelObjects.size();
		size_t reorderTarget = levelObjects.size();
		bool reorderAfter = false;
		auto drawHierarchyObject = [&](size_t index) {
			auto* object = levelObjects[index].get();
			const bool isEmpty = !object->GetComponent<ModelRendererComponent>() &&
				!object->GetComponent<SpriteRendererComponent>() &&
				!object->GetComponent<TextRendererComponent>() &&
				!object->GetComponent<RailPointComponent>() &&
				!object->GetComponent<EnemySpawnerComponent>() &&
				!object->GetComponent<Enemy>();
			const char* icon = isEmpty ? "[E]" : "[O]";
			const std::string label = std::string(icon) + " " + object->GetName() + "##Hierarchy" + std::to_string(index);
			if (ImGui::Selectable(label.c_str(), selectedObject == object)) {
				selectedObject = object;
			}
			if (ImGui::BeginDragDropTarget()) {
				if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("DND_OBJECT_TO_GROUP")) {
					const size_t sourceIndex = *static_cast<const size_t*>(payload->Data);
					if (sourceIndex < levelObjects.size() && sourceIndex != index) {
						reorderSource = sourceIndex;
						reorderTarget = index;
						const ImVec2 itemMin = ImGui::GetItemRectMin();
						const ImVec2 itemMax = ImGui::GetItemRectMax();
						reorderAfter = ImGui::GetMousePos().y >= (itemMin.y + itemMax.y) * 0.5f;
					}
				}
				ImGui::EndDragDropTarget();
			}
			if (ImGui::BeginDragDropSource()) {
				ImGui::SetDragDropPayload("DND_OBJECT_TO_GROUP", &index, sizeof(index));
				ImGui::Text("Move %s", object->GetName().c_str());
				ImGui::TextDisabled("Drop on upper/lower half to place before/after.");
				ImGui::EndDragDropSource();
			}
			// 右クリックでオブジェクト操作メニューを開く。
			if (ImGui::BeginPopupContextItem()) {
				if (ImGui::MenuItem("Duplicate Object")) {
					objectToDuplicate = static_cast<int>(index);
				}
				if (ImGui::MenuItem("Delete Object")) {
					objectToDelete = static_cast<int>(index);
				}
				ImGui::EndPopup();
			}
			};
		for (const std::string& groupName : level->GetLevelData()->groups) {
			const bool groupOpen = ImGui::TreeNodeEx(
				groupName.c_str(), ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth);
			if (ImGui::BeginDragDropTarget()) {
				if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("DND_OBJECT_TO_GROUP")) {
					const size_t index = *static_cast<const size_t*>(payload->Data);
					if (index < level->GetLevelData()->objects.size()) {
						level->GetLevelData()->objects[index].groupName = groupName;
					}
				}
				ImGui::EndDragDropTarget();
			}
			if (ImGui::BeginPopupContextItem()) {
				if (ImGui::MenuItem("Delete Group")) {
					groupToDelete = groupName;
				}
				ImGui::EndPopup();
			}
			if (groupOpen) {
				ImGui::PushID(groupName.c_str());
				const bool isActiveRailGroup = activeRailGroupName_ == groupName;
				if (ImGui::Button(isActiveRailGroup ? "Active Rail Camera" : "Use as Rail Camera")) {
					activeRailGroupName_ = groupName;
					level->GetLevelData()->activeRailCameraGroup = groupName;
					railCamera->StopRail();
				}
				if (isActiveRailGroup) {
					RailCameraGroupData& railSettings = GetOrCreateRailCameraGroup(*level->GetLevelData(), groupName);
					int directionMode = static_cast<int>(railSettings.directionMode);
					const char* directionModes[] = { "Follow Path", "Look At Target", "Use Point Rotation" };
					if (ImGui::Combo("Camera Direction", &directionMode, directionModes, IM_ARRAYSIZE(directionModes))) {
						railSettings.directionMode = static_cast<RailCameraDirectionMode>(directionMode);
					}
					if (railSettings.directionMode == RailCameraDirectionMode::LookAtTarget) {
						ImGui::DragFloat3("Look At Target", &railSettings.targetPosition.x, 0.1f);
					const char* targetPreview = railSettings.targetObjectName.empty()
						? "<Fixed Position>" : railSettings.targetObjectName.c_str();
					if (ImGui::BeginCombo("Look At Object", targetPreview)) {
						if (ImGui::Selectable("<Fixed Position>", railSettings.targetObjectName.empty())) {
							railSettings.targetObjectName.clear();
						}
						for (size_t targetIndex = 0; targetIndex < level->GetLevelData()->objects.size(); ++targetIndex) {
							const std::string& targetName = level->GetLevelData()->objects[targetIndex].name;
							const bool selected = railSettings.targetObjectName == targetName;
							const std::string label = targetName + "##LookAtTargetObject" + std::to_string(targetIndex);
							if (ImGui::Selectable(label.c_str(), selected)) {
								railSettings.targetObjectName = targetName;
							}
							if (selected) ImGui::SetItemDefaultFocus();
						}
						ImGui::EndCombo();
					}
					}
					ImGui::TextDisabled("Only Rail Camera Point objects in this group are used.");
				}
				ImGui::PopID();
				for (size_t index = 0; index < levelObjects.size(); ++index) {
					if (level->GetLevelData()->objects[index].groupName == groupName) {
						drawHierarchyObject(index);
					}
				}
				ImGui::TreePop();
			}
		}
		if (ImGui::TreeNodeEx("Ungrouped", ImGuiTreeNodeFlags_DefaultOpen)) {
			ImGui::PushID("UngroupedRailCamera");
			const bool isActiveRailGroup = activeRailGroupName_.empty();
			if (ImGui::Button(isActiveRailGroup ? "Active Rail Camera" : "Use as Rail Camera")) {
				activeRailGroupName_.clear();
				level->GetLevelData()->activeRailCameraGroup.clear();
				railCamera->StopRail();
			}
			if (isActiveRailGroup) {
				RailCameraGroupData& railSettings = GetOrCreateRailCameraGroup(*level->GetLevelData(), "");
				int directionMode = static_cast<int>(railSettings.directionMode);
				const char* directionModes[] = { "Follow Path", "Look At Target", "Use Point Rotation" };
				if (ImGui::Combo("Camera Direction", &directionMode, directionModes, IM_ARRAYSIZE(directionModes))) {
					railSettings.directionMode = static_cast<RailCameraDirectionMode>(directionMode);
				}
				if (railSettings.directionMode == RailCameraDirectionMode::LookAtTarget) {
					ImGui::DragFloat3("Look At Target", &railSettings.targetPosition.x, 0.1f);
					const char* targetPreview = railSettings.targetObjectName.empty()
						? "<Fixed Position>" : railSettings.targetObjectName.c_str();
					if (ImGui::BeginCombo("Look At Object", targetPreview)) {
						if (ImGui::Selectable("<Fixed Position>", railSettings.targetObjectName.empty())) {
							railSettings.targetObjectName.clear();
						}
						for (size_t targetIndex = 0; targetIndex < level->GetLevelData()->objects.size(); ++targetIndex) {
							const std::string& targetName = level->GetLevelData()->objects[targetIndex].name;
							const bool selected = railSettings.targetObjectName == targetName;
							const std::string label = targetName + "##LookAtTargetObject" + std::to_string(targetIndex);
							if (ImGui::Selectable(label.c_str(), selected)) {
								railSettings.targetObjectName = targetName;
							}
							if (selected) ImGui::SetItemDefaultFocus();
						}
						ImGui::EndCombo();
					}
				}
			}
			ImGui::PopID();
			for (size_t index = 0; index < levelObjects.size(); ++index) {
				if (level->GetLevelData()->objects[index].groupName.empty()) {
					drawHierarchyObject(index);
				}
			}
			ImGui::TreePop();
		}
		if (reorderSource < levelObjects.size() && reorderTarget < levelObjects.size()) {
			LevelEditorCommon::MoveLevelObject(*level, levelObjects, reorderSource, reorderTarget, reorderAfter);
		}
		if (!groupToDelete.empty()) {
			if (activeRailGroupName_ == groupToDelete) {
				activeRailGroupName_.clear();
				level->GetLevelData()->activeRailCameraGroup.clear();
				railCamera->StopRail();
			}
			for (auto& objectData : level->GetLevelData()->objects) {
				if (objectData.groupName == groupToDelete) objectData.groupName.clear();
			}
			auto& groups = level->GetLevelData()->groups;
			groups.erase(std::remove(groups.begin(), groups.end(), groupToDelete), groups.end());
			auto& railGroups = level->GetLevelData()->railCameraGroups;
			railGroups.erase(std::remove_if(railGroups.begin(), railGroups.end(),
				[&groupToDelete](const RailCameraGroupData& group) { return group.groupName == groupToDelete; }), railGroups.end());
		}
		if (objectToDuplicate >= 0) {
			ObjectData copyData = level->GetLevelData()->objects[objectToDuplicate];
			const std::string sourceName = copyData.name;
			copyData.name = sourceName + " Copy";
			int suffix = 2;
			while (std::any_of(level->GetLevelData()->objects.begin(), level->GetLevelData()->objects.end(),
				[&copyData](const ObjectData& objectData) { return objectData.name == copyData.name; })) {
				copyData.name = sourceName + " Copy " + std::to_string(suffix++);
			}
			copyData.transform.translate.x += 1.0f;
			auto copyObject = std::make_unique<GameObject>(copyData.name);
			copyObject->GetTransformComponent()->SetTransform(copyData.transform);
			const auto* sourceObject = levelObjects[objectToDuplicate].get();
			if (sourceObject->GetComponent<ModelRendererComponent>()) {
				auto* renderer = copyObject->AddComponent<ModelRendererComponent>();
				LevelEditorCommon::ConfigureBuildingLod(*renderer, copyData);
				if (!renderer->HasLod()) {
					const bool isRail = copyData.type == "RAIL" || copyData.type == "rail";
					const bool isSpawner = copyData.type == "SPAWNER" || copyData.type == "spawner";
					renderer->SetModel(isRail ? "rail.obj" : (isSpawner ? "cube.gltf" : (copyData.file_name.empty() ? "cube.gltf" : copyData.file_name)));
				}
				renderer->SetMaxDrawDistance(copyData.maxDrawDistance);
				renderer->SetOutlineEnabled(copyData.modelOutlineEnabled);
				renderer->SetOutlineThickness(copyData.modelOutlineThickness);
				renderer->SetOutlineColor(copyData.modelOutlineColor);
				renderer->SetColorOverrideEnabled(copyData.modelColorOverrideEnabled);
				renderer->SetColorOverride(copyData.modelColorOverride);
				renderer->SetColorOverrideUnlit(copyData.modelColorOverrideUnlit);
				renderer->SetToonShadingEnabled(copyData.modelToonShading);
				renderer->SetMotionBlurEnabled(copyData.modelMotionBlurEnabled);
				renderer->SetTextureOverride(copyData.modelTextureOverride);
			}
			if (sourceObject->GetComponent<RectTransformComponent>()) {
				auto* rectTransform = copyObject->AddComponent<RectTransformComponent>();
				rectTransform->SetPosition(copyData.rectPosition);
				rectTransform->SetRotation(copyData.rectRotation);
				rectTransform->SetScale(copyData.rectScale);
			}
			if (sourceObject->GetComponent<ColliderComponent>()) {
				auto* collider = copyObject->AddComponent<ColliderComponent>();
				collider->SetSize(copyData.colliderSize);
				collider->SetCenterOffset(copyData.colliderCenterOffset);
			}
			if (sourceObject->GetComponent<SpriteRendererComponent>()) {
				if (!copyObject->GetComponent<RectTransformComponent>()) copyObject->AddComponent<RectTransformComponent>();
				auto* spriteRenderer = copyObject->AddComponent<SpriteRendererComponent>();
				spriteRenderer->SetTexture(copyData.sprite_file_name.empty() ? "Resource/title/title.png" : copyData.sprite_file_name);
				spriteRenderer->SetSize(copyData.spriteSize);
				spriteRenderer->SetRadialGauge(copyData.radialGauge);
				spriteRenderer->SetEmissive(copyData.spriteEmissiveColor, copyData.spriteEmissiveIntensity);
				spriteRenderer->SetColor(copyData.spriteColor);
				spriteRenderer->SetUVScale(copyData.spriteUVScale);
				spriteRenderer->SetUVOffset(copyData.spriteUVOffset);
				spriteRenderer->SetUVRotation(copyData.spriteUVRotation);
				spriteRenderer->SetEnablePostEffect(copyData.spriteEnablePostEffect);
			}
			if (sourceObject->GetComponent<TextRendererComponent>()) {
				if (!copyObject->GetComponent<RectTransformComponent>()) copyObject->AddComponent<RectTransformComponent>();
				auto* textRenderer = copyObject->AddComponent<TextRendererComponent>();
				textRenderer->SetText(copyData.text);
				textRenderer->SetFontFamilyUtf8(copyData.textFontFamily);
				textRenderer->SetFontSize(copyData.textFontSize);
				textRenderer->SetColor(copyData.textColor);
				textRenderer->SetMaxWidth(copyData.textMaxWidth);
				textRenderer->SetBold(copyData.textBold);
				textRenderer->SetOutlineEnabled(copyData.textOutlineEnabled);
				textRenderer->SetOutlineThickness(copyData.textOutlineThickness);
				textRenderer->SetOutlineColor(copyData.textOutlineColor);
				textRenderer->SetEmissive(copyData.textEmissiveColor, copyData.textEmissiveIntensity);
				textRenderer->SetCharacterSpacing(copyData.textCharacterSpacing);
				textRenderer->SetEnablePostEffect(copyData.textEnablePostEffect);
				textRenderer->SetMeshOffsets(copyData.textMeshOffsets);
			}
			if (sourceObject->GetComponent<RailPointComponent>()) copyObject->AddComponent<RailPointComponent>();
			if (sourceObject->GetComponent<ObjectRailMovementComponent>()) {
				auto* railMovement = copyObject->AddComponent<ObjectRailMovementComponent>();
				railMovement->Configure(copyData.objectRailPoints, copyData.objectRailSpeed,
					copyData.objectRailLoop, copyData.objectRailOrientToPath, copyData.objectRailPlayOnStart,
					copyData.objectRailPointRotations, copyData.objectRailUsePointRotations);
			}
			if (sourceObject->GetComponent<EasingComponent>()) {
				copyObject->AddComponent<EasingComponent>()->Configure(copyData.easings);
			}
			if (sourceObject->GetComponent<ParticleComponent>()) {
				copyObject->AddComponent<ParticleComponent>()->Configure(
					copyData.particles.empty() ? std::vector<ParticleComponentData>{ copyData.particle } : copyData.particles);
			}
			if (sourceObject->GetComponent<TrailComponent>()) {
				copyObject->AddComponent<TrailComponent>()->Configure(copyData.trails);
			}
			if (sourceObject->GetComponent<EnemySpawnerComponent>()) {
				auto* spawner = copyObject->AddComponent<EnemySpawnerComponent>();
				spawner->Configure(copyData.spawnDataList, copyData.spawnDistance, railCamera.get());
			}
			if (sourceObject->GetComponent<Enemy>()) {
				auto* enemy = copyObject->AddComponent<FighterJet>();
				enemy->SetTransform(copyData.transform);
			}
			copyObject->SetActive(copyData.active);
		copyObject->SetEnablePostEffect(copyData.enablePostEffect);
			copyObject->Initialize();
			selectedObject = copyObject.get();
			levelObjects.push_back(std::move(copyObject));
			level->GetLevelData()->objects.push_back(std::move(copyData));
		}
		if (objectToDelete >= 0) {
			if (selectedObject == levelObjects[objectToDelete].get()) {
				selectedObject = nullptr;
			}
			levelObjects.erase(levelObjects.begin() + objectToDelete);
			level->GetLevelData()->objects.erase(level->GetLevelData()->objects.begin() + objectToDelete);
		}
		ImGui::End();
	}

	// --- アセットブラウザ ウィンドウ ---
	if (ImGuiFunction::GetInstance()->ShouldDrawDockableWindow("Asset Browser")) {
		ImGui::SetNextWindowPos(ImVec2(0.0f, editorTopBarHeight + hierarchyHeight), ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowSize(ImVec2(editorLeftPaneWidth, (std::max)(100.0f, editorIO.DisplaySize.y - editorTopBarHeight - hierarchyHeight)), ImGuiCond_FirstUseEver);
		ImGui::Begin("Asset Browser");
		ImGuiFunction::GetInstance()->TrackDockableWindow("Asset Browser");
		ImGuiFunction::GetInstance()->DrawMergedWindowTabs("Asset Browser");

		// アセットとして追加したいモデルのファイルリスト（本来はフォルダ内を自動全検索してもOK）
		std::vector<std::string> modelFiles = ModelManager::GetInstance()->GetLoadedModelNames();
		static std::vector<std::string> textureFiles;
		static bool textureFilesLoaded = false;
		if (!textureFilesLoaded) {
			textureFilesLoaded = true;
			try {
				for (const auto& entry : std::filesystem::recursive_directory_iterator("Resource")) {
					if (!entry.is_regular_file()) continue;
					std::string extension = entry.path().extension().string();
					std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
					if (extension == ".png" || extension == ".jpg" || extension == ".jpeg" || extension == ".dds") {
						textureFiles.push_back(entry.path().generic_string());
					}
				}
			} catch (const std::filesystem::filesystem_error&) {
				OutputDebugStringA("[Asset Browser] Resource directory could not be enumerated.\n");
			}
		}

		ImGui::Text("Models (drag to the viewport or a Model field):");
		ImGui::Separator();

		for (const auto& fileName : modelFiles) {
			// リスト項目（ツリーやselectable、ボタンなど）を表示
			ImGui::Selectable(fileName.c_str());

			// ★ 1. ドラッグのソース（送信側）の設定
			if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_None)) {
				// ペイロード（渡すデータ）の識別IDキー文字列を設定（例: "DND_MODEL_FILE"）
				// 渡すデータとして「ファイル名文字列」を指定
				ImGui::SetDragDropPayload("DND_MODEL_FILE", fileName.c_str(), fileName.size() + 1);

				// ドラッグ中にカーソル横に表示されるツールチップ
				ImGui::Text("Spawn: %s", fileName.c_str());

				ImGui::EndDragDropSource();
			}
		}

		ImGui::Separator();
		ImGui::Text("Textures (drag to a Sprite or Model Texture Override field):");
		for (const auto& texturePath : textureFiles) {
			ImGui::Selectable(texturePath.c_str());
			if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_None)) {
				ImGui::SetDragDropPayload("DND_TEXTURE_FILE", texturePath.c_str(), texturePath.size() + 1);
				ImGui::Text("Texture: %s", texturePath.c_str());
				ImGui::EndDragDropSource();
			}
		}

		// レールの制御点
		if (ImGui::Button("Add Rail Point")) {
			// 1. 新しい GameObject を生成
			const std::string objectName = "RailPoint_" + std::to_string(levelObjects.size() + 1);
			auto newObject = std::make_unique<GameObject>(objectName);

			// 2. TransformComponent の追加と配置設定
			auto transformComp = newObject->AddComponent<TransformComponent>();

			transformComp->SetTranslate(camera->GetTranslate());
			transformComp->SetRotate(camera->GetRotate());
			transformComp->SetScale({ 1.0f, 1.0f, 1.0f });

			// 3. ModelRendererComponent の追加（モデルは固定で "rail.obj" を指定）
			auto modelRenderer = newObject->AddComponent<ModelRendererComponent>();
			modelRenderer->SetModel("rail.obj");
			newObject->AddComponent<RailPointComponent>();

			// 4. 初期化
			newObject->Initialize();

			// 5. 生成したオブジェクトを即座に選択状態にする（ギズモですぐ動かせるように）
			selectedObject = newObject.get();

			// 6. ゲームシーンの更新リストに追加
			levelObjects.push_back(std::move(newObject));

			// 7. JSON保存用の LevelData にも「RAIL」タイプとして登録
			ObjectData newObjectData;
			newObjectData.type = "RAIL"; // ★ ここを RAIL にする
			newObjectData.name = objectName;
			newObjectData.file_name = "rail.obj";
			newObjectData.transform = transformComp->GetTransform();
			newObjectData.components = { "ModelRenderer", "RailPoint" };

			level->GetLevelData()->objects.push_back(newObjectData);

			OutputDebugStringA("★★★ Added New Rail Point!\n");
		}
		// 敵のスポーンイベント地点
		if (ImGui::Button("Add Enemy Spawner")) {
			const std::string objectName = "Spawner_" + std::to_string(levelObjects.size() + 1);
			auto newObject = std::make_unique<GameObject>(objectName);
			auto transformComp = newObject->AddComponent<TransformComponent>();

			// カメラの少し前に配置するなど、出しやすい位置に設定
			transformComp->SetTranslate({ camera->GetTranslate().x, camera->GetTranslate().y ,camera->GetTranslate().z + 10.0f });
			transformComp->SetRotate({ 0.0f, 0.0f, 0.0f });
			transformComp->SetScale({ 1.0f, 1.0f, 1.0f });

			// エディタ上で視認するためのダミーモデル（例: "cube.obj"）をセット
			auto modelRenderer = newObject->AddComponent<ModelRendererComponent>();
			modelRenderer->SetModel("cube.gltf");
			auto* spawner = newObject->AddComponent<EnemySpawnerComponent>();
			spawner->Configure({}, spawnDistance, railCamera.get());

			newObject->Initialize();
			selectedObject = newObject.get(); // 生成してすぐ選択状態に
			levelObjects.push_back(std::move(newObject));

			// LevelData に「SPAWNER」として登録
			ObjectData newObjectData;
			newObjectData.type = "SPAWNER"; // ★ タイプを SPAWNER にする
			newObjectData.name = objectName;
			// file_name に「どの敵を出すか」の情報を間借りして保存するのもオススメです
			newObjectData.file_name = "EnemyTypeA";
			newObjectData.transform = transformComp->GetTransform();
			newObjectData.components = { "ModelRenderer", "EnemySpawner" };

			level->GetLevelData()->objects.push_back(newObjectData);
		}

		ImGui::End();
	}
	LevelEditorCommon::DrawCityGenerator(*level, levelObjects, selectedObject);
	// ★ ドラッグ操作中（マウスで何かを掴んでいる時）だけドロップ処理を有効化する
	if (ImGui::GetDragDropPayload() != nullptr) {

		ImGui::SetNextWindowPos(gameViewWindowPosition, ImGuiCond_Always);
		ImGui::SetNextWindowSize(gameViewWindowSize, ImGuiCond_Always);
		ImGui::Begin("ViewportDropTarget", nullptr,
			ImGuiWindowFlags_NoTitleBar |
			ImGuiWindowFlags_NoResize |
			ImGuiWindowFlags_NoMove |
			ImGuiWindowFlags_NoScrollbar |
			ImGuiWindowFlags_NoSavedSettings |
			ImGuiWindowFlags_NoBackground |
			ImGuiWindowFlags_NoBringToFrontOnFocus
		);

		// 中央のゲーム画面だけをドロップ先にする。
		ImGui::InvisibleButton("##ViewportDropArea", gameViewWindowSize);

		// ドロップ判定
		if (ImGui::BeginDragDropTarget()) {
			if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("DND_MODEL_FILE")) {
				std::string droppedFileName = (const char*)payload->Data;

				// 1. 新しい GameObject を生成
				const std::string objectName = "SpawnedObject_" + std::to_string(levelObjects.size() + 1);
				auto newObject = std::make_unique<GameObject>(objectName);

				// 2. TransformComponent の追加と配置設定
				auto transformComp = newObject->AddComponent<TransformComponent>();
				Vector3 spawnPos = cameraTransform.translate;
				transformComp->SetTranslate({ spawnPos.x, spawnPos.y, spawnPos.z + 10.0f });
				transformComp->SetRotate({ 0.0f, 0.0f, 0.0f });
				transformComp->SetScale({ 1.0f, 1.0f, 1.0f });

				// 3. ModelRendererComponent の追加とモデル設定
				auto modelRenderer = newObject->AddComponent<ModelRendererComponent>();
				modelRenderer->SetModel(droppedFileName);

				// 4. 初期化
				newObject->Initialize();

				// 5. 選択対象を生成したオブジェクトにする
				selectedObject = newObject.get();

				// 6. ゲームシーンの更新・描画リストに追加
				levelObjects.push_back(std::move(newObject));

				// 7. JSON保存用の LevelData にも新しいデータを登録
				ObjectData newObjectData;
				newObjectData.type = "MESH";
				newObjectData.name = objectName;
				newObjectData.file_name = droppedFileName;
				newObjectData.transform = transformComp->GetTransform();
				newObjectData.components = { "ModelRenderer" };

				level->GetLevelData()->objects.push_back(newObjectData);

				OutputDebugStringA(("★★★ Spawned: " + droppedFileName + "\n").c_str());
			}
			ImGui::EndDragDropTarget();
		}

		ImGui::End();
	}

	// --- インスペクター ウィンドウ ---
	if (ImGuiFunction::GetInstance()->ShouldDrawDockableWindow("Inspector")) {
		ImGui::SetNextWindowPos(ImVec2(editorIO.DisplaySize.x - editorRightPaneWidth, editorTopBarHeight), ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowSize(ImVec2(editorRightPaneWidth, (std::max)(100.0f, editorIO.DisplaySize.y - editorTopBarHeight)), ImGuiCond_FirstUseEver);
		ImGui::Begin("Inspector");
		ImGuiFunction::GetInstance()->TrackDockableWindow("Inspector");
		ImGuiFunction::GetInstance()->DrawMergedWindowTabs("Inspector");

		if (selectedObject != nullptr) {
			// ★ 選択中のオブジェクトが levelObjects の何番目かを検索する
			int selectedIndex = -1;
			for (size_t i = 0; i < levelObjects.size(); ++i) {
				if (levelObjects[i].get() == selectedObject) {
					selectedIndex = (int)i;
					break;
				}
			}

			// ★ インデックスが見つかり、かつ LevelData の範囲内であれば情報を表示
			if (selectedIndex != -1 && selectedIndex < level->GetLevelData()->objects.size()) {
				std::string objType = level->GetLevelData()->objects[selectedIndex].type;
				std::string objName = level->GetLevelData()->objects[selectedIndex].name;
				std::string objFile = level->GetLevelData()->objects[selectedIndex].file_name;

				char nameBuffer[256]{};
				strncpy_s(nameBuffer, selectedObject->GetName().c_str(), _TRUNCATE);
				if (ImGui::InputText("Name", nameBuffer, IM_ARRAYSIZE(nameBuffer))) {
					selectedObject->SetName(nameBuffer);
					level->GetLevelData()->objects[selectedIndex].name = nameBuffer;
				}

				bool isActive = selectedObject->IsActive();
				if (ImGui::Checkbox("Active", &isActive)) {
					selectedObject->SetActive(isActive);
					level->GetLevelData()->objects[selectedIndex].active = isActive;
				}

				ImGui::Text("Type: %s", objType.c_str());
				if (!objFile.empty()) {
					ImGui::Text("File: %s", objFile.c_str());
				}
			} else {
				ImGui::TextUnformatted("Type: Runtime GameObject");
			}

			ImGui::Separator();

			// Transform は必須コンポーネント。Unity の Inspector と同じように常に表示する。
			auto transformComp = selectedObject->GetTransformComponent();
			if (transformComp && ImGui::CollapsingHeader(selectedObject->GetComponent<RectTransformComponent>() ? "Transform (3D - unused by Sprite)" : "Transform", ImGuiTreeNodeFlags_DefaultOpen)) {
				auto transform = transformComp->GetTransform();
				bool transformChanged = ImGui::DragFloat3("Position", &transform.translate.x, 0.1f);
				transformChanged |= ImGui::DragFloat3("Rotation", &transform.rotate.x, 0.05f);
				transformChanged |= ImGui::DragFloat3("Scale", &transform.scale.x, 0.1f);
				if (transformChanged) {
					transformComp->SetTransform(transform);
					if (selectedIndex != -1) level->GetLevelData()->objects[selectedIndex].transform = transform;
				}
			}

			if (selectedIndex != -1 && selectedIndex < level->GetLevelData()->objects.size() &&
				ImGui::CollapsingHeader("Group", ImGuiTreeNodeFlags_DefaultOpen)) {
				auto& objectData = level->GetLevelData()->objects[selectedIndex];
				const char* groupPreview = objectData.groupName.empty() ? "<Ungrouped>" : objectData.groupName.c_str();
				if (ImGui::BeginCombo("Group", groupPreview)) {
					if (ImGui::Selectable("<Ungrouped>", objectData.groupName.empty())) {
						objectData.groupName.clear();
					}
					for (const std::string& groupName : level->GetLevelData()->groups) {
						if (ImGui::Selectable(groupName.c_str(), objectData.groupName == groupName)) {
							objectData.groupName = groupName;
						}
					}
					ImGui::EndCombo();
				}
				ImGui::TextDisabled("Groups organize the editor only; transforms are unchanged.");
			}

			if (auto* rectTransform = selectedObject->GetComponent<RectTransformComponent>()) {
				if (ImGui::CollapsingHeader("Rect Transform", ImGuiTreeNodeFlags_DefaultOpen)) {
					auto position = rectTransform->GetPosition();
					auto rotation = rectTransform->GetRotation();
					auto scale = rectTransform->GetScale();
					if (ImGui::DragFloat2("Position (px)", &position.x, 1.0f)) {
						rectTransform->SetPosition(position);
						if (selectedIndex != -1) level->GetLevelData()->objects[selectedIndex].rectPosition = position;
					}
					if (ImGui::DragFloat("Rotation (rad)", &rotation, 0.01f)) {
						rectTransform->SetRotation(rotation);
						if (selectedIndex != -1) level->GetLevelData()->objects[selectedIndex].rectRotation = rotation;
					}
					if (ImGui::DragFloat2("Scale", &scale.x, 0.01f, 0.01f, 100.0f)) {
						rectTransform->SetScale(scale);
						if (selectedIndex != -1) level->GetLevelData()->objects[selectedIndex].rectScale = scale;
					}
				}
			}

			// 任意コンポーネントは有効状態と主要な設定を個別に編集する。
			if (auto* renderer = selectedObject->GetComponent<ModelRendererComponent>()) {
				if (ImGui::CollapsingHeader("Model Renderer", ImGuiTreeNodeFlags_DefaultOpen)) {
					bool enabled = renderer->IsEnabled();
					if (ImGui::Checkbox("Enabled##ModelRenderer", &enabled)) {
						renderer->SetEnabled(enabled);
					}
					bool outlineEnabled = renderer->IsOutlineEnabled();
					bool enablePostEffect = selectedObject->IsPostEffectEnabled();
					if (ImGui::Checkbox("Enable Post Effect##ModelRenderer", &enablePostEffect)) {
						selectedObject->SetEnablePostEffect(enablePostEffect);
						if (selectedIndex != -1 && selectedIndex < level->GetLevelData()->objects.size()) {
							level->GetLevelData()->objects[selectedIndex].enablePostEffect = enablePostEffect;
						}
					}
					if (ImGui::Checkbox("Outline OnOff##ModelRenderer", &outlineEnabled)) {
						renderer->SetOutlineEnabled(outlineEnabled);
						if (selectedIndex != -1 && selectedIndex < level->GetLevelData()->objects.size()) {
							level->GetLevelData()->objects[selectedIndex].modelOutlineEnabled = outlineEnabled;
						}
					}
					ImGui::BeginDisabled(!outlineEnabled);
					float outlineThickness = renderer->GetOutlineThickness();
					if (ImGui::DragFloat("Outline Thickness##ModelRenderer", &outlineThickness, 0.001f, 0.0f, 1.0f)) {
						renderer->SetOutlineThickness(outlineThickness);
						if (selectedIndex != -1 && selectedIndex < level->GetLevelData()->objects.size()) {
							level->GetLevelData()->objects[selectedIndex].modelOutlineThickness = renderer->GetOutlineThickness();
						}
					}
					Vector4 outlineColor = renderer->GetOutlineColor();
					if (ImGui::ColorEdit4("Outline Color##ModelRenderer", &outlineColor.x)) {
						renderer->SetOutlineColor(outlineColor);
						if (selectedIndex != -1 && selectedIndex < level->GetLevelData()->objects.size()) {
							level->GetLevelData()->objects[selectedIndex].modelOutlineColor = outlineColor;
						}
					}
					ImGui::EndDisabled();
					bool colorOverrideEnabled = renderer->IsColorOverrideEnabled();
					if (ImGui::Checkbox("Color Override##ModelRenderer", &colorOverrideEnabled)) {
						renderer->SetColorOverrideEnabled(colorOverrideEnabled);
						if (selectedIndex != -1) level->GetLevelData()->objects[selectedIndex].modelColorOverrideEnabled = colorOverrideEnabled;
					}
					ImGui::BeginDisabled(!colorOverrideEnabled);
					Vector4 colorOverride = renderer->GetColorOverride();
					if (ImGui::ColorEdit4("Override Color##ModelRenderer", &colorOverride.x)) {
						renderer->SetColorOverride(colorOverride);
						if (selectedIndex != -1) level->GetLevelData()->objects[selectedIndex].modelColorOverride = colorOverride;
					}
					bool colorOverrideUnlit = renderer->IsColorOverrideUnlit();
					if (ImGui::Checkbox("Flat / Silhouette##ModelRenderer", &colorOverrideUnlit)) {
						renderer->SetColorOverrideUnlit(colorOverrideUnlit);
						if (selectedIndex != -1) level->GetLevelData()->objects[selectedIndex].modelColorOverrideUnlit = colorOverrideUnlit;
					}
					ImGui::EndDisabled();
					int lightingStyle = renderer->IsToonShadingEnabled() ? 0 : 1;
					if (ImGui::Combo("Lighting Style##ModelRenderer", &lightingStyle, "Toon\0Realistic\0")) {
						renderer->SetToonShadingEnabled(lightingStyle == 0);
						if (selectedIndex != -1 && selectedIndex < level->GetLevelData()->objects.size()) {
							level->GetLevelData()->objects[selectedIndex].modelToonShading = renderer->IsToonShadingEnabled();
						}
					}
					bool motionBlurEnabled = renderer->IsMotionBlurEnabled();
					if (ImGui::Checkbox("Motion Blur##ModelRenderer", &motionBlurEnabled)) {
						renderer->SetMotionBlurEnabled(motionBlurEnabled);
						if (selectedIndex != -1 && selectedIndex < level->GetLevelData()->objects.size()) {
							level->GetLevelData()->objects[selectedIndex].modelMotionBlurEnabled = motionBlurEnabled;
						}
					}

					char modelPath[260]{};
					strncpy_s(modelPath, renderer->GetModelPath().c_str(), _TRUNCATE);
					if (ImGui::InputText("Model", modelPath, IM_ARRAYSIZE(modelPath))) {
						renderer->SetModel(modelPath);
						if (selectedIndex != -1 && selectedIndex < level->GetLevelData()->objects.size()) {
							auto& objectData = level->GetLevelData()->objects[selectedIndex];
							objectData.file_name = modelPath;
							objectData.lodHighModel.clear();
							objectData.lodMediumModel.clear();
							objectData.lodLowModel.clear();
						}
					}
					if (ImGui::BeginDragDropTarget()) {
						if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("DND_MODEL_FILE")) {
							const std::string droppedModel = static_cast<const char*>(payload->Data);
							renderer->SetModel(droppedModel);
							if (selectedIndex != -1 && selectedIndex < level->GetLevelData()->objects.size()) {
								auto& objectData = level->GetLevelData()->objects[selectedIndex];
								objectData.file_name = droppedModel;
								objectData.lodHighModel.clear();
								objectData.lodMediumModel.clear();
								objectData.lodLowModel.clear();
							}
						}
						ImGui::EndDragDropTarget();
					}
					char textureOverridePath[260]{};
					strncpy_s(textureOverridePath, renderer->GetTextureOverridePath().c_str(), _TRUNCATE);
					if (ImGui::InputText("Texture Override##ModelRenderer", textureOverridePath, IM_ARRAYSIZE(textureOverridePath))) {
						renderer->SetTextureOverride(textureOverridePath);
						if (selectedIndex != -1 && selectedIndex < level->GetLevelData()->objects.size()) {
							level->GetLevelData()->objects[selectedIndex].modelTextureOverride = textureOverridePath;
						}
					}
					if (ImGui::BeginDragDropTarget()) {
						if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("DND_TEXTURE_FILE")) {
							const std::string droppedTexture = static_cast<const char*>(payload->Data);
							renderer->SetTextureOverride(droppedTexture);
							if (selectedIndex != -1 && selectedIndex < level->GetLevelData()->objects.size()) {
								level->GetLevelData()->objects[selectedIndex].modelTextureOverride = droppedTexture;
							}
						}
						ImGui::EndDragDropTarget();
					}
					ImGui::TextDisabled("Leave empty to use the model's original texture.");
					float maxDrawDistance = renderer->GetMaxDrawDistance();
					if (ImGui::DragFloat("Max Draw Distance", &maxDrawDistance, 1.0f, 0.0f, 10000.0f)) {
						renderer->SetMaxDrawDistance(maxDrawDistance);
						if (selectedIndex != -1 && selectedIndex < level->GetLevelData()->objects.size()) {
							level->GetLevelData()->objects[selectedIndex].maxDrawDistance = maxDrawDistance;
						}
					}
					if (selectedIndex != -1 && selectedIndex < level->GetLevelData()->objects.size()) {
						LevelEditorCommon::DrawBuildingLodInspector(*renderer, level->GetLevelData()->objects[selectedIndex]);
					}
				}
			}

			if (auto* spriteRenderer = selectedObject->GetComponent<SpriteRendererComponent>()) {
				if (ImGui::CollapsingHeader("Sprite Renderer", ImGuiTreeNodeFlags_DefaultOpen)) {
					LevelEditorCommon::DrawRadialGaugeInspector(*spriteRenderer,
						selectedIndex >= 0 && static_cast<size_t>(selectedIndex) < level->GetLevelData()->objects.size()
						? &level->GetLevelData()->objects[selectedIndex] : nullptr);
					bool enabled = spriteRenderer->IsEnabled();
					if (ImGui::Checkbox("Enabled##SpriteRenderer", &enabled)) {
						spriteRenderer->SetEnabled(enabled);
					}
					bool enablePostEffect = spriteRenderer->IsPostEffectEnabled();
					if (ImGui::Checkbox("Enable Post Effect##SpriteRenderer", &enablePostEffect)) {
						spriteRenderer->SetEnablePostEffect(enablePostEffect);
						selectedObject->SetEnablePostEffect(true);
						if (selectedIndex != -1 && selectedIndex < level->GetLevelData()->objects.size()) {
							level->GetLevelData()->objects[selectedIndex].spriteEnablePostEffect = enablePostEffect;
						}
					}

					char texturePath[260]{};
					strncpy_s(texturePath, spriteRenderer->GetTexturePath().c_str(), _TRUNCATE);
					if (ImGui::InputText("Texture", texturePath, IM_ARRAYSIZE(texturePath))) {
						spriteRenderer->SetTexture(texturePath);
						if (selectedIndex != -1 && selectedIndex < level->GetLevelData()->objects.size()) {
							level->GetLevelData()->objects[selectedIndex].sprite_file_name = texturePath;
						}
					}
					if (ImGui::BeginDragDropTarget()) {
						if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("DND_TEXTURE_FILE")) {
							const std::string droppedTexture = static_cast<const char*>(payload->Data);
							spriteRenderer->SetTexture(droppedTexture);
							if (selectedIndex != -1 && selectedIndex < level->GetLevelData()->objects.size()) {
								level->GetLevelData()->objects[selectedIndex].sprite_file_name = droppedTexture;
							}
						}
						ImGui::EndDragDropTarget();
					}

					Vector2 spriteSize = spriteRenderer->GetSize();
					if (ImGui::DragFloat2("Size", &spriteSize.x, 1.0f, 1.0f, 4096.0f)) {
						spriteRenderer->SetSize(spriteSize);
						if (selectedIndex != -1) level->GetLevelData()->objects[selectedIndex].spriteSize = spriteSize;
					}
					Vector4 spriteColor = spriteRenderer->GetColor();
					if (ImGui::ColorEdit4("Color##SpriteRenderer", &spriteColor.x)) {
						spriteRenderer->SetColor(spriteColor);
						if (selectedIndex != -1) level->GetLevelData()->objects[selectedIndex].spriteColor = spriteColor;
					}
					Vector3 emissiveColor = spriteRenderer->GetEmissiveColor();
					float emissiveIntensity = spriteRenderer->GetEmissiveIntensity();
					bool emissiveChanged = ImGui::ColorEdit3("Emissive Color##SpriteRenderer", &emissiveColor.x);
					emissiveChanged |= ImGui::DragFloat("Emissive Intensity##SpriteRenderer", &emissiveIntensity, 0.05f, 0.0f, 10.0f);
					if (emissiveChanged) {
						spriteRenderer->SetEmissive(emissiveColor, emissiveIntensity);
						if (selectedIndex != -1) {
							auto& objectData = level->GetLevelData()->objects[selectedIndex];
							objectData.spriteEmissiveColor = emissiveColor;
							objectData.spriteEmissiveIntensity = emissiveIntensity;
						}
					}
					Vector2 uvScale = spriteRenderer->GetUVScale();
					Vector2 uvOffset = spriteRenderer->GetUVOffset();
					float uvRotation = spriteRenderer->GetUVRotation();
					bool uvChanged = ImGui::DragFloat2("UV Scale##SpriteRenderer", &uvScale.x, 0.01f, -10.0f, 10.0f);
					uvChanged |= ImGui::DragFloat2("UV Offset##SpriteRenderer", &uvOffset.x, 0.01f);
					uvChanged |= ImGui::DragFloat("UV Rotation##SpriteRenderer", &uvRotation, 0.01f, -6.28318f, 6.28318f);
					if (uvChanged) {
						spriteRenderer->SetUVScale(uvScale);
						spriteRenderer->SetUVOffset(uvOffset);
						spriteRenderer->SetUVRotation(uvRotation);
						if (selectedIndex != -1) {
							auto& objectData = level->GetLevelData()->objects[selectedIndex];
							objectData.spriteUVScale = uvScale;
							objectData.spriteUVOffset = uvOffset;
							objectData.spriteUVRotation = uvRotation;
						}
					}
				}
			}

			if (auto* textRenderer = selectedObject->GetComponent<TextRendererComponent>()) {
				if (ImGui::CollapsingHeader("Text Renderer", ImGuiTreeNodeFlags_DefaultOpen)) {
					bool enabled = textRenderer->IsEnabled();
					if (ImGui::Checkbox("Enabled##TextRenderer", &enabled)) {
						textRenderer->SetEnabled(enabled);
					}
				bool enablePostEffect = textRenderer->IsPostEffectEnabled();
				if (ImGui::Checkbox("Enable Post Effect##TextRenderer", &enablePostEffect)) {
					textRenderer->SetEnablePostEffect(enablePostEffect);
					// OFF時も黒いマスクを書き、背後のレイマーチングのマスクを消す。
					selectedObject->SetEnablePostEffect(true);
					if (selectedIndex != -1 && selectedIndex < level->GetLevelData()->objects.size()) {
						level->GetLevelData()->objects[selectedIndex].textEnablePostEffect = enablePostEffect;
					}
				}

					char textBuffer[1024]{};
					strncpy_s(textBuffer, textRenderer->GetText().c_str(), _TRUNCATE);
					if (ImGui::InputTextMultiline("Text", textBuffer, IM_ARRAYSIZE(textBuffer), ImVec2(-1.0f, 72.0f))) {
						textRenderer->SetText(textBuffer);
						if (selectedIndex != -1) level->GetLevelData()->objects[selectedIndex].text = textBuffer;
					}

					char fontFamilyBuffer[256]{};
					strncpy_s(fontFamilyBuffer, textRenderer->GetFontFamilyUtf8().c_str(), _TRUNCATE);
					if (ImGui::InputText("Font Family", fontFamilyBuffer, IM_ARRAYSIZE(fontFamilyBuffer))) {
						textRenderer->SetFontFamilyUtf8(fontFamilyBuffer);
						if (selectedIndex != -1) level->GetLevelData()->objects[selectedIndex].textFontFamily = fontFamilyBuffer;
					}
					const std::string currentFontFamily = textRenderer->GetFontFamilyUtf8();
					const auto& fontPresets = TextRendererComponent::GetInstalledFontFamilies();
					if (ImGui::BeginCombo("Font Preset", currentFontFamily.c_str())) {
						for (const auto& fontPreset : fontPresets) {
							const bool selected = currentFontFamily == fontPreset;
							if (ImGui::Selectable(fontPreset.c_str(), selected)) {
								textRenderer->SetFontFamilyUtf8(fontPreset);
								if (selectedIndex != -1) level->GetLevelData()->objects[selectedIndex].textFontFamily = fontPreset;
							}
							if (selected) {
								ImGui::SetItemDefaultFocus();
							}
						}
						ImGui::EndCombo();
					}

					bool bold = textRenderer->IsBold();
					if (ImGui::Checkbox("Bold", &bold)) {
						textRenderer->SetBold(bold);
						if (selectedIndex != -1) level->GetLevelData()->objects[selectedIndex].textBold = bold;
					}
					bool outlineEnabled = textRenderer->IsOutlineEnabled();
					if (ImGui::Checkbox("Outline", &outlineEnabled)) {
						textRenderer->SetOutlineEnabled(outlineEnabled);
						if (selectedIndex != -1) level->GetLevelData()->objects[selectedIndex].textOutlineEnabled = outlineEnabled;
					}
					if (outlineEnabled) {
						float outlineThickness = textRenderer->GetOutlineThickness();
						if (ImGui::DragFloat("Outline Thickness", &outlineThickness, 0.1f, 0.0f, 10.0f)) {
							textRenderer->SetOutlineThickness(outlineThickness);
							if (selectedIndex != -1) level->GetLevelData()->objects[selectedIndex].textOutlineThickness = outlineThickness;
						}
						Vector4 outlineColor = textRenderer->GetOutlineColor();
						if (ImGui::ColorEdit4("Outline Color", &outlineColor.x)) {
							textRenderer->SetOutlineColor(outlineColor);
							if (selectedIndex != -1) level->GetLevelData()->objects[selectedIndex].textOutlineColor = outlineColor;
						}
					}

					Vector3 emissiveColor = textRenderer->GetEmissiveColor();
					float emissiveIntensity = textRenderer->GetEmissiveIntensity();
					bool emissiveChanged = ImGui::ColorEdit3("Emissive Color", &emissiveColor.x);
					emissiveChanged |= ImGui::DragFloat("Emissive Intensity", &emissiveIntensity, 0.05f, 0.0f, 10.0f);
					if (emissiveChanged) {
						textRenderer->SetEmissive(emissiveColor, emissiveIntensity);
						if (selectedIndex != -1) {
							auto& objectData = level->GetLevelData()->objects[selectedIndex];
							objectData.textEmissiveColor = emissiveColor;
							objectData.textEmissiveIntensity = emissiveIntensity;
						}
					}
					float characterSpacing = textRenderer->GetCharacterSpacing();
					if (ImGui::DragFloat("Character Spacing", &characterSpacing, 0.1f, -10.0f, 50.0f)) {
						textRenderer->SetCharacterSpacing(characterSpacing);
						if (selectedIndex != -1) level->GetLevelData()->objects[selectedIndex].textCharacterSpacing = characterSpacing;
					}
					ImGui::Separator();
					ImGui::TextUnformatted("Mesh Deformation 4x4 (pixels)");
					ImGui::TextDisabled("Rows: top to bottom. Columns: left to right.");
					auto meshOffsets = textRenderer->GetMeshOffsets();
					bool meshChanged = false;
					for (size_t row = 0; row < TextRendererComponent::kMeshRowCount; ++row) {
						ImGui::Text("Row %d", static_cast<int>(row + 1));
						ImGui::Indent();
						for (size_t column = 0; column < TextRendererComponent::kMeshColumnCount; ++column) {
							ImGui::PushID(static_cast<int>(row * TextRendererComponent::kMeshColumnCount + column));
							meshChanged |= ImGui::DragFloat2("Point", &meshOffsets[row * TextRendererComponent::kMeshColumnCount + column].x,
								0.1f, -500.0f, 500.0f);
							ImGui::PopID();
						}
						ImGui::Unindent();
					}
					if (ImGui::Button("Reset Mesh Deformation")) {
						meshOffsets = {};
						meshChanged = true;
					}
					if (meshChanged) {
						textRenderer->SetMeshOffsets(meshOffsets);
						if (selectedIndex != -1) level->GetLevelData()->objects[selectedIndex].textMeshOffsets = meshOffsets;
					}

					int fontSize = textRenderer->GetFontSize();
					if (ImGui::DragInt("Font Size", &fontSize, 1.0f, 1, 256)) {
						textRenderer->SetFontSize(fontSize);
						if (selectedIndex != -1) level->GetLevelData()->objects[selectedIndex].textFontSize = fontSize;
					}
					float maxWidth = textRenderer->GetMaxWidth();
					if (ImGui::DragFloat("Max Width (0 = no wrap)", &maxWidth, 1.0f, 0.0f, 1920.0f)) {
						textRenderer->SetMaxWidth(maxWidth);
						if (selectedIndex != -1) level->GetLevelData()->objects[selectedIndex].textMaxWidth = maxWidth;
					}
					Vector4 color = textRenderer->GetColor();
					if (ImGui::ColorEdit4("Color##TextRenderer", &color.x)) {
						textRenderer->SetColor(color);
						if (selectedIndex != -1) level->GetLevelData()->objects[selectedIndex].textColor = color;
					}
				}
			}

			if (auto* easing = selectedObject->GetComponent<EasingComponent>()) {
				if (ImGui::CollapsingHeader("Easing", ImGuiTreeNodeFlags_DefaultOpen)) {
					if (DrawEasingComponentInspector(*easing) && selectedIndex != -1) {
						level->GetLevelData()->objects[selectedIndex].easings = easing->GetSettings();
					}
				}
			}
			if (auto* particle = selectedObject->GetComponent<ParticleComponent>()) {
				if (ImGui::CollapsingHeader("Particle", ImGuiTreeNodeFlags_DefaultOpen)) {
					if (DrawParticleComponentInspector(*particle) && selectedIndex != -1) {
						auto& data = level->GetLevelData()->objects[selectedIndex];
						data.particles = particle->GetSettings();
						data.particle = data.particles.front();
					}
				}
			}
			if (auto* trail = selectedObject->GetComponent<TrailComponent>()) {
				if (ImGui::CollapsingHeader("Trail", ImGuiTreeNodeFlags_DefaultOpen)) {
					if (DrawTrailComponentInspector(*trail) && selectedIndex != -1) {
						level->GetLevelData()->objects[selectedIndex].trails = trail->GetSettings();
					}
				}
			}

			if (auto* animatorComponent = selectedObject->GetComponent<AnimatorComponent>()) {
				if (ImGui::CollapsingHeader("Animator")) {
					bool enabled = animatorComponent->IsEnabled();
					if (ImGui::Checkbox("Enabled##Animator", &enabled)) {
						animatorComponent->SetEnabled(enabled);
					}
				}
			}

			if (auto* railPoint = selectedObject->GetComponent<RailPointComponent>()) {
				if (ImGui::CollapsingHeader("Rail Camera Point")) {
					bool enabled = railPoint->IsEnabled();
					if (ImGui::Checkbox("Enabled##RailPoint", &enabled)) {
						railPoint->SetEnabled(enabled);
					}
				}
			}
			if (auto* railMovement = selectedObject->GetComponent<ObjectRailMovementComponent>()) {
				if (ImGui::CollapsingHeader("Object Rail Movement", ImGuiTreeNodeFlags_DefaultOpen)) {
					bool enabled = railMovement->IsEnabled();
					if (ImGui::Checkbox("Enabled##ObjectRailMovement", &enabled)) railMovement->SetEnabled(enabled);
					bool playing = railMovement->IsPlaying();
					if (ImGui::Checkbox("Playing##ObjectRailMovement", &playing)) railMovement->SetPlaying(playing);
					ImGui::SameLine();
					if (ImGui::Button("Restart##ObjectRailMovement")) railMovement->Restart();
					float speed = railMovement->GetSpeed();
					if (ImGui::DragFloat("Speed (segments/sec)##ObjectRailMovement", &speed, 0.01f, 0.0f, 100.0f)) {
						railMovement->SetSpeed(speed);
						if (selectedIndex != -1) level->GetLevelData()->objects[selectedIndex].objectRailSpeed = railMovement->GetSpeed();
					}
					bool loop = railMovement->IsLooping();
					if (ImGui::Checkbox("Loop##ObjectRailMovement", &loop)) {
						railMovement->SetLooping(loop);
						if (selectedIndex != -1) level->GetLevelData()->objects[selectedIndex].objectRailLoop = loop;
					}
					bool orient = railMovement->IsOrientToPath();
					if (ImGui::Checkbox("Orient To Path##ObjectRailMovement", &orient)) {
						railMovement->SetOrientToPath(orient);
						if (selectedIndex != -1) level->GetLevelData()->objects[selectedIndex].objectRailOrientToPath = orient;
					}
					bool usePointRotations = railMovement->UsesPointRotations();
					if (ImGui::Checkbox("Use Point Rotations##ObjectRailMovement", &usePointRotations)) {
						railMovement->SetUsePointRotations(usePointRotations);
						if (selectedIndex != -1) level->GetLevelData()->objects[selectedIndex].objectRailUsePointRotations = usePointRotations;
					}
					auto points = railMovement->GetPoints();
					auto rotations = railMovement->GetPointRotations();
					auto syncControlPoints = [&]() {
						railMovement->SetControlPoints(points, rotations);
						if (selectedIndex != -1) {
							level->GetLevelData()->objects[selectedIndex].objectRailPoints = points;
							level->GetLevelData()->objects[selectedIndex].objectRailPointRotations = rotations;
						}
					};
					ImGui::Text("Control Points: %d", static_cast<int>(points.size()));
					for (size_t pointIndex = 0; pointIndex < points.size(); ++pointIndex) {
						ImGui::PushID(static_cast<int>(pointIndex));
						if (ImGui::DragFloat3("Point", &points[pointIndex].x, 0.1f)) {
							syncControlPoints();
						}
						if (ImGui::DragFloat3("Rotation", &rotations[pointIndex].x, 0.01f)) {
							syncControlPoints();
						}
						ImGui::SameLine();
						if (ImGui::SmallButton("Remove")) {
							points.erase(points.begin() + pointIndex);
							rotations.erase(rotations.begin() + pointIndex);
							syncControlPoints();
							ImGui::PopID();
							break;
						}
						ImGui::PopID();
					}
					if (ImGui::Button("Add Point At Object")) {
						points.push_back(selectedObject->GetTransformComponent()->GetTranslate());
						rotations.push_back(selectedObject->GetTransformComponent()->GetRotate());
						syncControlPoints();
					}
				}
			}

			if (auto* collider = selectedObject->GetComponent<ColliderComponent>()) {
				if (selectedIndex != -1) {
					LevelEditorCommon::DrawColliderInspector(*collider, level->GetLevelData()->objects[selectedIndex]);
				}
			}

			// ボタンのエディタ
			if (auto* button = selectedObject->GetComponent<ButtonComponent>()) {
				if (ImGui::CollapsingHeader("Button", ImGuiTreeNodeFlags_DefaultOpen)) {
					auto* RectTransform = selectedObject->GetComponent<RectTransformComponent>();
					button->SetPosition(RectTransform->GetPosition());
					Vector2 size = button->GetSize();
					float rotation = button->GetRotation();

					if (ImGui::DragFloat2("Button Size", &size.x)) {
						button->SetSize(size);

						if (selectedIndex != -1) {
							level->GetLevelData()->objects[selectedIndex].buttonSize = size;
						}
					}
					if (ImGui::DragFloat("Button Rotation", &rotation, 0.01f)) {
						button->SetRotation(rotation);

						if (selectedIndex != -1) {
							level->GetLevelData()->objects[selectedIndex].buttonRotation = rotation;
						}
					}

					ImGui::Text("Mouse: %s", button->IsMouseInside() ? "Inside" : "Outside");
				}
			}


			// =========================================================================
			// SPAWNER 専用のタイムライン編集 UI
			// =========================================================================
			if (selectedIndex != -1 && selectedIndex < level->GetLevelData()->objects.size()) {
				// 参照として取得し、直接書き換えられるようにする
				ObjectData& currentObjData = level->GetLevelData()->objects[selectedIndex];

				if (auto* spawnerComponent = selectedObject->GetComponent<EnemySpawnerComponent>()) {
					if (ImGui::CollapsingHeader("Enemy Spawner", ImGuiTreeNodeFlags_DefaultOpen)) {
						bool enabled = spawnerComponent->IsEnabled();
						if (ImGui::Checkbox("Enabled##EnemySpawner", &enabled)) {
							spawnerComponent->SetEnabled(enabled);
						}
						ImGui::Separator();
					ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.2f, 1.0f), "◆ Spawner Settings");
					if (ImGui::DragFloat("Activation Range", &currentObjData.spawnDistance, 0.5f, 0.0f, 10000.0f, "%.1f")) {
						spawnerComponent->SetSpawnDistance(currentObjData.spawnDistance);
					}
					ImGui::SameLine();
					ImGui::TextDisabled("camera distance");
					if (ImGui::Button("Apply Changes to Spawner")) {
						spawnerComponent->Configure(currentObjData.spawnDataList, currentObjData.spawnDistance, railCamera.get());
					}
					if (ImGui::IsItemHovered()) {
						ImGui::SetTooltip("Apply the edited spawn list and activation range to the running spawner.");
					}

					if (ImGui::Button("Add Enemy to Spawner")) {
						// 初期値として追加
						currentObjData.spawnDataList.push_back({ 0.0f, { 0.0f, 0.0f, 0.0f }, "NORMAL" });
					}

					ImGui::Spacing();

					// プルダウン（Combo）に表示する敵の種類のリスト
					const char* enemyTypes[] = { "NORMAL", "FAST", "BOSS" };
					// プルダウン（Combo）に表示する移動パターンのリスト
					const char* movePatterns[] = { "IDRE", "STRAIGHT", "WAVE", "HOMING", "PATH", "RAIL_FORWARD" };

					// 登録されている敵のリストをループ表示
					for (size_t i = 0; i < currentObjData.spawnDataList.size(); ++i) {
						ImGui::PushID(static_cast<int>(i));
						auto& sData = currentObjData.spawnDataList[i];

						ImGui::Text("Enemy [%zu]", i);

						// 1. 出現タイミング
						ImGui::DragFloat("Spawn Time(s)", &sData.spawnTime, 0.1f, 0.0f, 100.0f);
						// 2. 座標オフセット
						ImGui::DragFloat3("Offset XYZ", &sData.offset.x, 0.1f);
						// FighterJet を持つ EMPTY 名を指定すると、下の旧 Type より優先して
						// その EMPTY のモデル・見た目を複製してスポーンする。
						char enemyTemplateName[128]{};
						strncpy_s(enemyTemplateName, sData.enemyTemplate.c_str(), _TRUNCATE);
						if (ImGui::InputText("Enemy Template (EMPTY)", enemyTemplateName, IM_ARRAYSIZE(enemyTemplateName))) {
							sData.enemyTemplate = enemyTemplateName;
						}

						// 3. 敵のタイプ（Comboボックス）
						// 現在の sData.type が、配列の何番目と一致するかを探す
						int currentTypeIndex = 0;
						for (int j = 0; j < IM_ARRAYSIZE(enemyTypes); j++) {
							if (sData.type == enemyTypes[j]) {
								currentTypeIndex = j;
								break;
							}
						}

						// プルダウンのUIを表示し、変更があったら sData.type に文字列を書き戻す
						if (ImGui::Combo("Type", &currentTypeIndex, enemyTypes, IM_ARRAYSIZE(enemyTypes))) {
							sData.type = enemyTypes[currentTypeIndex];
						}

						// 2. ★移動パターンの選択 (PATH を選択すると制御点編集が展開)
						int currentPatternIndex = 0;
						for (int j = 0; j < IM_ARRAYSIZE(movePatterns); j++) {
							if (sData.movePattern == movePatterns[j]) { currentPatternIndex = j; break; }
						}
						if (ImGui::Combo("Move Pattern", &currentPatternIndex, movePatterns, IM_ARRAYSIZE(movePatterns))) {
							sData.movePattern = movePatterns[currentPatternIndex];
						}

						// 3. ★移動パターンが "PATH" の場合のみ制御点(controlPoints)の編集UIを表示
						if (sData.movePattern == "PATH") {
							if (ImGui::TreeNode("Path Control Points")) {

								sData.pathAttackEvents.resize(sData.controlPoints.size(), false);
								sData.pathAttackDelays.resize(sData.controlPoints.size(), 0.0f);

								// 制御点追加ボタン
								if (ImGui::Button("+ Add Control Point")) {
									Vector3 newPoint;

									if (sData.controlPoints.empty()) {
										// 制御点が0個の場合：スポナーの座標 ＋ エネミーのオフセット をワールド座標として算出
										newPoint.x = currentObjData.transform.translate.x + sData.offset.x;
										newPoint.y = currentObjData.transform.translate.y + sData.offset.y;
										newPoint.z = currentObjData.transform.translate.z + sData.offset.z;
									} else {
										// 既に制御点がある場合：最後の制御点をベースにする
										newPoint = sData.controlPoints.back();
									}

									sData.controlPoints.push_back(newPoint);
									sData.pathAttackEvents.push_back(false);
										sData.pathAttackDelays.push_back(0.0f);
								}

								// 各制御点の編集と削除
								sData.pathAttackEvents.resize(sData.controlPoints.size(), false);
								for (size_t cpIdx = 0; cpIdx < sData.controlPoints.size(); ++cpIdx) {
									ImGui::PushID(static_cast<int>(cpIdx));

									// 座標調整ドラッグバー
									std::string label = "P[" + std::to_string(cpIdx) + "]";
									ImGui::DragFloat3(label.c_str(), &sData.controlPoints[cpIdx].x, 0.1f);
									bool attackOnArrival = sData.pathAttackEvents[cpIdx];
									if (ImGui::Checkbox("Attack on Arrival", &attackOnArrival)) {
										sData.pathAttackEvents[cpIdx] = attackOnArrival;
									}
										if (attackOnArrival) {
											ImGui::DragFloat("Attack Delay (seconds)", &sData.pathAttackDelays[cpIdx], 0.05f, 0.0f, 3600.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
										}

									// 制御点削除ボタン
									ImGui::SameLine();
									if (ImGui::Button("Delete")) {
										sData.controlPoints.erase(sData.controlPoints.begin() + cpIdx);
										sData.pathAttackEvents.erase(sData.pathAttackEvents.begin() + cpIdx);
											sData.pathAttackDelays.erase(sData.pathAttackDelays.begin() + cpIdx);
										ImGui::PopID();
										break;
									}

									ImGui::PopID();
								}
								ImGui::TreePop();
							}
						}

						// 4. 削除ボタン
						if (ImGui::Button("Delete")) {
							currentObjData.spawnDataList.erase(currentObjData.spawnDataList.begin() + i);
							ImGui::PopID();
							break; // リストのサイズが変わるのでループを抜ける
						}

						ImGui::Separator();
						ImGui::PopID();
					}
					}
				}
			}

			if (selectedIndex != -1 && selectedIndex < level->GetLevelData()->objects.size()) {
				LevelEditorCommon::DrawComponentRemovalInspector(*selectedObject, level->GetLevelData()->objects[selectedIndex]);
			}

			if (selectedIndex != -1 && selectedIndex < level->GetLevelData()->objects.size() &&
				ImGui::CollapsingHeader("Add Component")) {
				auto& objectData = level->GetLevelData()->objects[selectedIndex];
				auto addSerializedComponent = [&objectData](const char* componentName) {
					if (std::find(objectData.components.begin(), objectData.components.end(), componentName) == objectData.components.end()) {
						objectData.components.push_back(componentName);
					}
					};

				if (!selectedObject->GetComponent<ModelRendererComponent>() && ImGui::Button("Model Renderer")) {
					auto* renderer = selectedObject->AddComponent<ModelRendererComponent>();
					renderer->SetModel("cube.gltf");
					objectData.file_name = "cube.gltf";
					addSerializedComponent("ModelRenderer");
				}
				if (!selectedObject->GetComponent<SpriteRendererComponent>() && ImGui::Button("Sprite Renderer")) {
					auto* rectTransform = selectedObject->AddComponent<RectTransformComponent>();
					rectTransform->SetPosition({ 960.0f, 540.0f });
					auto* spriteRenderer = selectedObject->AddComponent<SpriteRendererComponent>();
					spriteRenderer->SetTexture("Resource/title/title.png");
					objectData.sprite_file_name = "Resource/title/title.png";
					objectData.spriteSize = spriteRenderer->GetSize();
					objectData.spriteEmissiveColor = { 1.0f, 1.0f, 1.0f };
					objectData.spriteEmissiveIntensity = 0.0f;
					objectData.rectPosition = rectTransform->GetPosition();
					objectData.rectRotation = rectTransform->GetRotation();
					objectData.rectScale = rectTransform->GetScale();
					addSerializedComponent("RectTransform");
					addSerializedComponent("SpriteRenderer");
				}
				if (!selectedObject->GetComponent<TextRendererComponent>() && ImGui::Button("Text Renderer")) {
					auto* rectTransform = selectedObject->GetComponent<RectTransformComponent>();
					if (!rectTransform) {
						rectTransform = selectedObject->AddComponent<RectTransformComponent>();
						rectTransform->SetPosition({ 960.0f, 540.0f });
					}
					auto* textRenderer = selectedObject->AddComponent<TextRendererComponent>();
					textRenderer->SetText("New Text");
					textRenderer->SetFontFamilyUtf8("Meiryo UI");
					textRenderer->SetFontSize(32);
					objectData.text = "New Text";
					objectData.textFontFamily = "Meiryo UI";
					objectData.textFontSize = 32;
					objectData.textColor = { 1.0f, 1.0f, 1.0f, 1.0f };
					objectData.textMaxWidth = 0.0f;
					objectData.textBold = false;
					objectData.textOutlineEnabled = false;
					objectData.textOutlineThickness = 1.0f;
					objectData.textOutlineColor = { 0.0f, 0.0f, 0.0f, 1.0f };
					objectData.textEmissiveColor = { 1.0f, 1.0f, 1.0f };
					objectData.textEmissiveIntensity = 0.0f;
					objectData.textCharacterSpacing = 0.0f;
					objectData.rectPosition = rectTransform->GetPosition();
					objectData.rectRotation = rectTransform->GetRotation();
					objectData.rectScale = rectTransform->GetScale();
					addSerializedComponent("RectTransform");
					addSerializedComponent("TextRenderer");
				}
				if (!selectedObject->GetComponent<RailPointComponent>() && ImGui::Button("Rail Camera Point")) {
					selectedObject->AddComponent<RailPointComponent>();
					addSerializedComponent("RailPoint");
				}
				if (!selectedObject->GetComponent<ObjectRailMovementComponent>() && ImGui::Button("Object Rail Movement")) {
					auto* railMovement = selectedObject->AddComponent<ObjectRailMovementComponent>();
					const Vector3 start = selectedObject->GetTransformComponent()->GetTranslate();
					const std::vector<Vector3> points = { start, start + Vector3{ 0.0f, 0.0f, 5.0f } };
					const Vector3 rotation = selectedObject->GetTransformComponent()->GetRotate();
					const std::vector<Vector3> rotations = { rotation, rotation };
					railMovement->Configure(points, 1.0f, true, true, true, rotations, false);
					objectData.objectRailPoints = points;
					objectData.objectRailPointRotations = rotations;
					objectData.objectRailSpeed = 1.0f;
					objectData.objectRailLoop = true;
					objectData.objectRailOrientToPath = true;
					objectData.objectRailUsePointRotations = false;
					objectData.objectRailPlayOnStart = true;
					addSerializedComponent("ObjectRailMovement");
				}
				if (!selectedObject->GetComponent<EasingComponent>() && ImGui::Button("Easing")) {
					EasingData easingData{};
					if (auto* rectTransform = selectedObject->GetComponent<RectTransformComponent>()) {
						easingData.startPosition = easingData.goalPosition = { rectTransform->GetPosition().x, rectTransform->GetPosition().y, 0.0f};
						easingData.startRotation = easingData.goalRotation = { 0.0f, 0.0f, rectTransform->GetRotation()};
						easingData.startScale = easingData.goalScale = { rectTransform->GetScale().x, rectTransform->GetScale().y, 1.0f};
					} else {
						const Transform& transform = selectedObject->GetTransformComponent()->GetTransform();
						easingData.startPosition = easingData.goalPosition = transform.translate;
						easingData.startRotation = easingData.goalRotation = transform.rotate;
						easingData.startScale = easingData.goalScale = transform.scale;
					}
					if (auto* textRenderer = selectedObject->GetComponent<TextRendererComponent>()) {
						easingData.startColor = easingData.goalColor = textRenderer->GetColor();
					} else if (auto* spriteRenderer = selectedObject->GetComponent<SpriteRendererComponent>()) {
						easingData.startColor = easingData.goalColor = spriteRenderer->GetColor();
					} else if (auto* modelRenderer = selectedObject->GetComponent<ModelRendererComponent>(); modelRenderer && modelRenderer->IsColorOverrideEnabled()) {
						easingData.startColor = easingData.goalColor = modelRenderer->GetColorOverride();
					}
					objectData.easings = { easingData };
					selectedObject->AddComponent<EasingComponent>()->Configure(objectData.easings);
					addSerializedComponent("Easing");
				}
				if (!selectedObject->GetComponent<ParticleComponent>() && ImGui::Button("Particle")) {
					objectData.particles = { ParticleComponentData{} };
					objectData.particle = objectData.particles.front();
					selectedObject->AddComponent<ParticleComponent>()->Configure(objectData.particles);
					addSerializedComponent("Particle");
				}
				if (!selectedObject->GetComponent<TrailComponent>() && ImGui::Button("Trail")) {
					objectData.trails = { TrailComponentData{} };
					selectedObject->AddComponent<TrailComponent>()->Configure(objectData.trails);
					addSerializedComponent("Trail");
				}
				if (!selectedObject->GetComponent<EnemySpawnerComponent>() && ImGui::Button("Enemy Spawner")) {
					auto* spawner = selectedObject->AddComponent<EnemySpawnerComponent>();
					spawner->Configure(objectData.spawnDataList, objectData.spawnDistance, railCamera.get());
					addSerializedComponent("EnemySpawner");
				}
				if ((objectData.type == "EMPTY" || objectData.type == "empty") &&
					!selectedObject->GetComponent<ColliderComponent>() && ImGui::Button("Collider")) {
					auto* collider = selectedObject->AddComponent<ColliderComponent>();
					objectData.colliderSize = collider->GetSize();
					objectData.colliderCenterOffset = collider->GetCenterOffset();
					addSerializedComponent("Collider");
				}
				if (!selectedObject->GetComponent<Enemy>() && ImGui::Button("FighterJet")) {
					auto* enemy = selectedObject->AddComponent<FighterJet>();
					enemy->SetTransform(selectedObject->GetTransformComponent()->GetTransform());
					addSerializedComponent("FighterJet");
				}
				if (!selectedObject->GetComponent<ButtonComponent>() && ImGui::Button("Button")) {
					auto* button = selectedObject->AddComponent<ButtonComponent>();
					auto* rectTransform = selectedObject->AddComponent<RectTransformComponent>();
					button->SetPosition(rectTransform->GetPosition());
					button->SetSize({ 100.0f, 100.0f });
					button->SetRotation(rectTransform->GetRotation());

					objectData.buttonSize = button->GetSize();
					objectData.buttonRotation = button->GetRotation();
					addSerializedComponent("Button");
				}
			}


		} else {
			// オブジェクトが選択されていない時の表示
			ImGui::TextDisabled("No object selected.");
		}

		ImGui::End();
	}
	if (!ImGuiFunction::GetInstance()->ShouldDrawDockableWindow("Settings")) {
		// Settings が別タブでも、Game 上のギズモは常に操作できるようにする。
		GizmoUpdate(false);
	}
	ImGuiFunction::GetInstance()->UpdateDockingGuide();

#endif

}

void TitleScene::Draw2D() {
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

void TitleScene::DrawPostEffectExcluded2D() {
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
}

void TitleScene::Draw3D() {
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

void TitleScene::DrawShadow() {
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

void TitleScene::DrawPostEffectMask() {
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

void TitleScene::Finalize() {
	CameraManager::GetInstance()->RemoveCamera("main");
}

void TitleScene::ResetEnemySpawning() {
	for (const auto& levelObject : levelObjects) {
		if (auto* spawner = levelObject->GetComponent<EnemySpawnerComponent>()) {
			spawner->ResetSpawnState();
		}
	}
	enemies.clear();
}

void TitleScene::CreateLevel() {
	LevelObjectFactory::CreateObjects(level->GetLevelData()->objects, *railCamera, spawnDistance,
		levelObjects, camera, cameraObject);
}

#ifdef USE_IMGUI

void TitleScene::GizmoUpdate(bool showEditorControls) {
	auto input = Input::GetInstance();
	const ImGuiIO& editorIO = ImGui::GetIO();
	const ImVec2 gameWindowPosition(gameViewPosition.x, gameViewPosition.y);
	const ImVec2 gameWindowSize(gameViewSize.x, gameViewSize.y);

	if (showEditorControls) {
		// 操作モードの切り替えラジオボタン
		ImGui::Text("Gizmo Operation");
		if (ImGui::RadioButton("Translate", currentGizmoOperation == ImGuizmo::TRANSLATE)) {
			currentGizmoOperation = ImGuizmo::TRANSLATE;
		}
		ImGui::SameLine();
		if (ImGui::RadioButton("Rotate", currentGizmoOperation == ImGuizmo::ROTATE)) {
			currentGizmoOperation = ImGuizmo::ROTATE;
		}
		ImGui::SameLine();
		if (ImGui::RadioButton("Scale", currentGizmoOperation == ImGuizmo::SCALE)) {
			currentGizmoOperation = ImGuizmo::SCALE;
		}
	}

	// マウス左クリックの瞬間 ＆ ImGuizmoを操作中でない場合のみ判定
	const ImVec2 mousePosition = ImGui::GetMousePos();
	const bool isMouseInGameView =
		mousePosition.x >= gameWindowPosition.x && mousePosition.x < gameWindowPosition.x + gameWindowSize.x &&
		mousePosition.y >= gameWindowPosition.y && mousePosition.y < gameWindowPosition.y + gameWindowSize.y;
	// Game ウィンドウ自体も ImGui の入力を捕捉するため、領域内の操作はゲーム入力として許可する。
	const bool isEditorPanelHovered = editorIO.WantCaptureMouse && !isMouseInGameView;
#ifdef TEXT_MESH_EDITOR_OVERLAY
	bool isPointerOverTextMeshVertex = false;
	if (selectedObject) {
		if (auto* textRenderer = selectedObject->GetComponent<TextRendererComponent>()) {
			if (auto* rectTransform = selectedObject->GetComponent<RectTransformComponent>()) {
				isPointerOverTextMeshVertex = TextMeshEditorGizmo::DrawAndSelect(*textRenderer, *rectTransform,
					gameViewPosition, gameViewSize, selectedTextMeshVertex_);
			} else {
				selectedTextMeshVertex_ = -1;
			}
		} else {
			selectedTextMeshVertex_ = -1;
		}
	}
#else
	constexpr bool isPointerOverTextMeshVertex = false;
#endif
	if (ImGui::IsMouseClicked(0) && isMouseInGameView && !ImGuizmo::IsOver() && !isPointerOverTextMeshVertex && !isEditorPanelHovered) {
		Vector2 mousePos = input->GetMouseScreen(); // ※ご自身のInputクラスの関数に合わせる

		float windowWidth = 1920.0f; // 画面幅
		float windowHeight = 1080.0f; // 画面高さ
		// Game ウィンドウ内のマウス座標を、元のレンダーターゲット座標へ戻す。
		mousePos.x = (mousePos.x - gameWindowPosition.x) * windowWidth / gameWindowSize.x;
		mousePos.y = (mousePos.y - gameWindowPosition.y) * windowHeight / gameWindowSize.y;

		// Rayを生成
		Ray ray = ScreenToRay(mousePos, windowWidth, windowHeight, camera->GetViewMatrix(), camera->GetProjectionMatrix());

		GameObject* closestObject = nullptr;
		float closestDistance = (std::numeric_limits<float>::max)();

		// レベル内の全オブジェクトと当たり判定
		for (auto& obj : levelObjects) {
			auto transformComp = obj->GetComponent<TransformComponent>();
			if (transformComp) {
				Vector3 center = transformComp->GetTranslate();
				// スケールの最大値を半径の目安にする
				float baseModelSize = 5.0f;
				float radius = (std::max)({ transformComp->GetScale().x, transformComp->GetScale().y, transformComp->GetScale().z}) * baseModelSize;

				// ★既存のRaySphereIntersectを使用
				float hitDistance = RaySphereIntersect(ray.origin, ray.direction, center, radius);

				// hitDistance が 0以上なら当たっている (交差なしの場合は -1.0f が返る)
				if (hitDistance >= 0.0f) {
					// 複数重なっている場合は、距離が一番近い(手前にある)ものを選択
					if (hitDistance < closestDistance) {
						closestDistance = hitDistance;
						closestObject = obj.get();
					}
				}
			}
		}

		// 選択対象を更新
		selectedObject = closestObject;
	}

	// --- ImGuizmoの処理 ---

	// ★修正1: ImGuizmoに入力の受付を開始させる（毎フレーム必ず呼ぶ必要があります）
	ImGuizmo::BeginFrame();
	if (selectedObject) {
		if (const auto* button = selectedObject->GetComponent<ButtonComponent>()) {
			button->DrawDebugRange(gameViewPosition, gameViewSize);
		}
	}

	if (selectedObject) {
		auto transformComp = selectedObject->GetComponent<TransformComponent>();
		if (transformComp) {
			auto* rectTransform = selectedObject->GetComponent<RectTransformComponent>();
			const bool isSpriteObject = rectTransform != nullptr;
			// 1. ImGuizmoの初期設定
			ImGuizmo::SetOrthographic(isSpriteObject);

			// 中央の Game ビューにだけギズモを描画・判定する。
			// Foreground の描画リストは Game ウィンドウ自身のものではないため、
			// ImGuizmo に入力判定対象のウィンドウを明示的に渡す。
			ImGuizmo::SetAlternativeWindow(ImGui::FindWindowByName("Game"));
			ImGuizmo::SetDrawlist(ImGui::GetForegroundDrawList());

			ImGuizmo::SetRect(gameWindowPosition.x, gameWindowPosition.y, gameWindowSize.x, gameWindowSize.y);

			// ★追加：UI上にマウスがある、かつギズモをドラッグ中でない場合はギズモの操作を無効化する
			bool isUIHovered = editorIO.WantCaptureMouse && !isMouseInGameView;
			bool isGizmoDragging = ImGuizmo::IsUsing();
			ImGuizmo::Enable(!isUIHovered || isGizmoDragging);

			// 2. カメラの行列を取得
			Matrix4x4 viewMat = isSpriteObject ? MakeIdentity4x4() : camera->GetViewMatrix();
			Matrix4x4 projMat = isSpriteObject ? MakeOrthographicMatrix(0.0f, 0.0f, 1920.0f, 1080.0f, 0.0f, 100.0f) : camera->GetProjectionMatrix();
			Matrix4x4 worldMat = isSpriteObject
				? MakeAffineMatrix(Vector3{ rectTransform->GetScale().x, rectTransform->GetScale().y, 1.0f}, Vector3{0.0f, 0.0f, rectTransform->GetRotation()}, Vector3{rectTransform->GetPosition().x, rectTransform->GetPosition().y, 0.0f})
				: transformComp->GetWorldMatrix();

			// 動かした「差分」を受け取るための行列を用意
			Matrix4x4 deltaMat;
			bool isEditingTextMesh = false;
		#ifdef TEXT_MESH_EDITOR_OVERLAY
			if (isSpriteObject) {
				if (auto* textRenderer = selectedObject->GetComponent<TextRendererComponent>()) {
					isEditingTextMesh = selectedTextMeshVertex_ >= 0;
					if (isEditingTextMesh && TextMeshEditorGizmo::ManipulateSelected(*textRenderer, *rectTransform,
						viewMat, projMat, selectedTextMeshVertex_)) {
						for (size_t index = 0; index < levelObjects.size(); ++index) {
							if (levelObjects[index].get() == selectedObject) {
								level->GetLevelData()->objects[index].textMeshOffsets = textRenderer->GetMeshOffsets();
								break;
							}
						}
					}
				}
			}
		#endif

			// 3. ギズモの操作と行列の更新
			if (!isEditingTextMesh) {
				ImGuizmo::Manipulate(
					&viewMat.m[0][0],        // View行列のfloatポインタ
					&projMat.m[0][0],        // Projection行列のfloatポインタ
					currentGizmoOperation,   // 操作モード
					ImGuizmo::LOCAL,         // 座標系 (LOCAL or WORLD)
					&worldMat.m[0][0],       // World行列のfloatポインタ
					&deltaMat.m[0][0]       // 差分行列のfloatポインタ
				);

				// 4. ギズモによって操作が行われたら、TransformComponent に反映
				if (ImGuizmo::IsUsing()) {
					float translation[3] = { 0.0f };
					float rotation[3] = { 0.0f };
					float scale[3] = { 0.0f };

					if (isSpriteObject) {
						if (currentGizmoOperation == ImGuizmo::ROTATE) {
							ImGuizmo::DecomposeMatrixToComponents(&deltaMat.m[0][0], translation, rotation, scale);
							rectTransform->SetRotation(rectTransform->GetRotation() + rotation[2] * (3.14159265f / 180.0f));
						} else {
							ImGuizmo::DecomposeMatrixToComponents(&worldMat.m[0][0], translation, rotation, scale);
							if (currentGizmoOperation == ImGuizmo::TRANSLATE) {
								rectTransform->SetPosition({ translation[0], translation[1] });
							} else if (currentGizmoOperation == ImGuizmo::SCALE) {
								rectTransform->SetScale({ scale[0], scale[1] });
							}
						}
					} else if (currentGizmoOperation == ImGuizmo::TRANSLATE) {
						// 移動は今まで通り全体の行列から取り出す
						ImGuizmo::DecomposeMatrixToComponents(&worldMat.m[0][0], translation, rotation, scale);
						transformComp->SetTranslate({ translation[0], translation[1], translation[2] });
					} else if (currentGizmoOperation == ImGuizmo::ROTATE) {
						// ★回転の時だけ、全体の行列ではなく「差分(deltaMat)」を分解する！
						ImGuizmo::DecomposeMatrixToComponents(&deltaMat.m[0][0], translation, rotation, scale);

						// 差分(このフレームで動かした量)を、現在の角度に「足し算(+=)」する
						transformComp->SetRotate({ 
							transformComp->GetRotate().x + rotation[0] * (3.14159265f / 180.0f),
							transformComp->GetRotate().y + rotation[1] * (3.14159265f / 180.0f),
							transformComp->GetRotate().z + rotation[2] * (3.14159265f / 180.0f)
							});
					} else if (currentGizmoOperation == ImGuizmo::SCALE) {
						// 拡縮も今まで通り全体の行列から取り出す
						ImGuizmo::DecomposeMatrixToComponents(&worldMat.m[0][0], translation, rotation, scale);
						transformComp->SetScale({ scale[0], scale[1], scale[2] });
					}
				}
			}
		}
	}

	// Settings パネルが非表示でも、選択中スポナーの出現地点は Game ビューに表示し続ける。
	// 敵の出現地点のプレビュー表示
	if (selectedObject != nullptr) {
		// 選択中オブジェクトのインデックスを探す
		int selectedIndex = -1;
		for (size_t i = 0; i < levelObjects.size(); ++i) {
			if (levelObjects[i].get() == selectedObject) {
				selectedIndex = (int)i;
				break;
			}
		}

		if (selectedIndex != -1 && selectedIndex < level->GetLevelData()->objects.size()) {
			auto& currentObjData = level->GetLevelData()->objects[selectedIndex];

			// 選択中が SPAWNER の場合のみプレビューを生成・更新する
			if (selectedObject->GetComponent<EnemySpawnerComponent>()) {

				// プレビューオブジェクトの数が足りない場合は生成して追加
				while (spawnerPreviewObjects.size() < currentObjData.spawnDataList.size()) {
					auto previewObj = std::make_unique<GameObject>();
					previewObj->AddComponent<TransformComponent>();
					auto modelRenderer = previewObj->AddComponent<ModelRendererComponent>();

					// プレビュー用のモデル名（実際の敵モデルや半透明のモデルに変えてください）
					modelRenderer->SetModel("cube.gltf");

					previewObj->Initialize();
					spawnerPreviewObjects.push_back(std::move(previewObj));
				}

				// プレビューオブジェクトが多すぎる場合（敵を削除した時）は末尾を削除
				while (spawnerPreviewObjects.size() > currentObjData.spawnDataList.size()) {
					spawnerPreviewObjects.pop_back();
				}

				// 座標を「スポナーの座標 + 敵のオフセット座標」に更新
				auto spawnerTransform = selectedObject->GetComponent<TransformComponent>();
				for (size_t i = 0; i < currentObjData.spawnDataList.size(); ++i) {
					auto previewTransform = spawnerPreviewObjects[i]->GetComponent<TransformComponent>();

					// スポナーのワールド座標に offset を加算
					previewTransform->SetTranslate({
						spawnerTransform->GetTranslate().x + currentObjData.spawnDataList[i].offset.x,
						spawnerTransform->GetTranslate().y + currentObjData.spawnDataList[i].offset.x,
						spawnerTransform->GetTranslate().z + currentObjData.spawnDataList[i].offset.x
					});
					// 回転・スケールはスポナーに合わせる（または固定値）
					previewTransform->SetRotate(spawnerTransform->GetRotate());
					previewTransform->SetScale({ 1.0f, 1.0f, 1.0f });

					// (応用) 敵の type に応じて表示モデルを切り替えることも可能です			
					auto renderer = spawnerPreviewObjects[i]->GetComponent<ModelRendererComponent>();

					if (currentObjData.spawnDataList[i].type == "NORMAL")
						renderer->SetModel("cube.gltf");
					if (currentObjData.spawnDataList[i].type == "FAST")
						renderer->SetModel("cube.gltf");
					if (currentObjData.spawnDataList[i].type == "BOSS")
						renderer->SetModel("cube.gltf");


					spawnerPreviewObjects[i]->Update();
				}

				// =========================================================
				// ★追加: 2. 移動パターンの制御点(PATH)プレビュー処理
				// =========================================================
				size_t totalPathPoints = 0; // 表示中の制御点の総数

				for (size_t i = 0; i < currentObjData.spawnDataList.size(); ++i) {
					auto& sData = currentObjData.spawnDataList[i];

					// 移動パターンが PATH の場合のみ制御点モデルを生成・配置
					if (sData.movePattern == "PATH") {
						for (size_t j = 0; j < sData.controlPoints.size(); ++j) {

							// オブジェクトが足りなければ追加生成
							if (pathPreviewObjects.size() <= totalPathPoints) {
								auto previewObj = std::make_unique<GameObject>();
								previewObj->AddComponent<TransformComponent>();
								auto modelRenderer = previewObj->AddComponent<ModelRendererComponent>();

								// 制御点用モデル（敵と区別しやすいように設定）
								modelRenderer->SetModel("cube.gltf");
								previewObj->Initialize();
								pathPreviewObjects.push_back(std::move(previewObj));
							}

							// 制御点のワールド座標を適用（サイズは半分に縮小）
							auto pathTransform = pathPreviewObjects[totalPathPoints]->GetComponent<TransformComponent>();
							pathTransform->SetTranslate(sData.controlPoints[j]);
							pathTransform->SetScale({ 0.5f, 0.5f, 0.5f });

							pathPreviewObjects[totalPathPoints]->Update();
							totalPathPoints++;
						}
					}
				}

				// 不要になった（制御点が削除された）プレビューを削除
				while (pathPreviewObjects.size() > totalPathPoints) {
					pathPreviewObjects.pop_back();
				}

			} else {
				// SPAWNER以外を選択中の時はプレビューを消去
				spawnerPreviewObjects.clear();
				pathPreviewObjects.clear();
			}
		}
	} else {
		// 何も選択していない時もプレビューを消去
		spawnerPreviewObjects.clear();
		pathPreviewObjects.clear();
	}
}

#else

void TitleScene::GizmoUpdate([[maybe_unused]] bool showEditorControls) {}

#endif

