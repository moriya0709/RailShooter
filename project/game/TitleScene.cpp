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
		*level, levelObjects, "TitleScene");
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
	ImGuiFunction::GetInstance()->ClearSceneSelection();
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

