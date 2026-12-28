#pragma once
#include <DirectXMath.h>
#include <cstdint>
#include <string>
#include <vector>
#include "CameraComponent.h"
#include "Sprite.h"
#include "Object.h"
#include "ParticleEmitter.h"
#include "CameraManager.h"
#include "ParticleManager.h"
#include "ModelManager.h"
#include "SoundManager.h"
#include "Input.h"
#include "ImGuiManager.h"
#include "ImGuiFunction.h"
#include "BaseScene.h"
#include "PostEffect.h"
#include "RailCamera.h"
#include "Level.h"
#include "GameObject.h"
#include "TrailEffect.h"
#include "Calc.h"
#include "EnemySpawner.h"
#include "Enemy.h"
#include "CollisionManager.h"
#include "Line.h"

using namespace DirectX;

class SpriteCommon;
class ObjectCommon;

class SelectScene : public BaseScene {
public:
	// 初期化
	void Initialize() override;
	// 更新
	void Update(float deltaTime, float unscaledDeltaTime) override;
	// 描画
	void Draw2D() override;
	void DrawPostEffectExcluded2D() override;
	void Draw3D() override;
	void DrawPostEffectMask() override;
	// 終了
	void Finalize() override;

private:


	Transform cameraTransform{
	   { 1.0f, 1.0f, 1.0f }, // scale
	   { 0.0f, 0.0f, 0.0f }, // rotate
	   { 0.0f, 1.0f, -60.0f } // translate
	};
	// パーティクル
	Transform transformParticle
	{
		{1.0f,1.0f,1.0f},
		{0.0f,0.0f,0.0f},
		{0.0f,0.0f,0.0f}
	};


	// *ライティング* //

	// 平行光
	bool isDirectionalLight = false;
	Vector4 DirectionalLightColor = { 1.0f, 1.0f, 1.0f, 1.0f };
	Vector3 DirectionalLightDirection = { 0.0f, -1.0f, 0.0f };
	float DirectionalLightIntensity = 1.0f;
	// 環境光
	bool isAmbientLight = true;
	Vector4 AmbientLightColor = { 0.2f, 0.2f, 0.2f,1.0f };
	float AmbientLightIntensity = 1.0f;
	// ポイントライト
	bool isPointLight = false;
	Vector4 PointLightColor = { 1.0f, 1.0f, 1.0f, 1.0f };
	Vector3 PointLightPosition = { 1.0f, 1.0f, 0.0f };
	float PointLightIntensity = 1.0f;
	// スポットライト
	bool isSpotLight = false;
	Vector4 SpotLightColor = { 1.0f, 1.0f, 1.0f, 1.0f };
	Vector3 SpotLightPosition = { 0.0f, 0.0f, 0.0f };
	Vector3 SpotLightDirection = { 0.0f, 0.0f, 0.0f };
	float SpotLightRange = 10.0f;
	float SpotLightIntensity = 1.0f;
	// 太陽のライティング
	bool isSunLight = true;

	// *ポストエフェクト* //

	// 反転
	bool isInversion = false;
	// グレースケール
	bool isGrayscale = false;


	// 放射線ブラー
	bool isRadialBlur = false;
	Vector2 blurCenter = { 0.5f,0.5f };
	float blurWidth = 0.01f;
	int blurSamples = 10;

	// ディスタンスフォグ
	bool isDistanceFog = false;
	Vector3 distanceFogColor = { 0.5f,0.5f,0.5f };
	float distanceStart = 5.0f;
	float distanceEnd = 20.0f;

	// ハイトフォグ
	bool isHeightFog = false;
	Vector3 heightFogColor = { 0.5f,0.5f,0.5f };
	float heightFogTop = 0.0f;
	float heightFogBottom = -5.0f;
	float heightFogDensity = 1.0f;

	// DOF
	bool isDOF = false;
	float focusDistance = 5.0f;
	float focusRange = 5.0f;
	float bokehRadius = 5.0f;

	// ブルーム
	float bloomThreshold = 1.0f;
	float bloomIntensity = 2.0f;
	float bloomBlurRadius = 1.0f;

	// レンズフレア
	bool isLensFlare = true;           // レンズフレアのON/OFF
	int lensFlareGhostCount = 6;   // ゴーストの数（例: 4～8）
	float lensFlareHaloWidth = 0.57f;      // ヘイロー（輪っか）の大きさ
	bool isACES = true;                 // ACESトーンマッピングをONにする
	float caIntensity = 0.05f;          // 色収差の強さ（最初は弱めに）

	// モーションブラー
	bool isMotionBlur = true;    // モーションブラーのON/OFF
	int motionBlurSamples = 16; // サンプル数（例：8〜16）
	float motionBlurScale = 1.0f;   // ブラーの強さ

	// エフェクトの強さ
	float intensity = 1.0f;

	// レイマーチング
	//float rayMarchingTime = 0.0f; ;
	Vector3 rayMarchingSunDir = { 0.33f, -0.1f, -1.0f };
	float rayMarchingCloudCoverage = 0.22f;
	float rayMarchingCloudBottom = -330.0f;
	float rayMarchingCloudTop = -1000.0f;
	bool rayMarchingIsRialLight = false;
	bool rayMarchingIsAnimeLight = true;
	// レイマーチング用コンピュートシェーダーの速度バッファを既定で生成する。
	bool  rayMarchingIsMotionBlur = false;
	float  rayMarchingCloudOpacity = 0.002f;
	bool isStorm = false;
	float thunderFrequency = 0.3f;
	float thunderBrightness = 120.0f;
	float horizonHeight = 0.2f;
	float fogDensity = 0.0f;
	float fogHeight = 0.0f;
	float fogScattering = 0.5f;
	Vector3 fogColor = { 0.8f, 0.85f, 0.9f };

	// コントローラー
	int padX;
	int padY;

	// カメラモード
	bool isDebugCamera = true;
	uint64_t lastRailStartRevision_ = 0;

	// ギズモの操作モード
#ifdef USE_IMGUI
	ImGuizmo::OPERATION currentGizmoOperation = ImGuizmo::TRANSLATE;
	int selectedTextMeshVertex_ = -1;
#endif
	// 現在選択されているオブジェクト（とりあえず0番目のオブジェクト用）
	GameObject* selectedObject = nullptr;
	// Game ウィンドウの現在位置。ImGui の移動・リサイズに合わせて毎フレーム更新する。
	Vector2 gameViewPosition = { 300.0f, 30.0f };
	Vector2 gameViewSize = { 1260.0f, 790.0f };
	bool isGameViewHovered = false;

	// カメラ
	GameObject* cameraObject = nullptr;
	std::unique_ptr<GameObject> fallbackCameraObject = nullptr;
	CameraComponent* camera = nullptr;
	std::unique_ptr<RailCamera> railCamera = nullptr;
	float fovY_ = 0.45f;
	// 空文字列は従来どおり未グループの RailPoint をレールとして使う。
	std::string activeRailGroupName_;
	// 3Dオブジェクト
	std::unique_ptr <Object> object[2]{};
	// レベル
	std::unique_ptr <Level> level = nullptr;
	std::vector<std::unique_ptr <GameObject>> levelObjects;
	// スポナーのプレビュー用オブジェクト
	std::vector<std::unique_ptr<GameObject>> spawnerPreviewObjects;
	// スポーンする距離
	float spawnDistance = 20.0f;

	// 敵
	std::vector<std::unique_ptr<GameObject>> enemies;
	std::vector<std::unique_ptr<GameObject>> pathPreviewObjects; // パス移動の制御点のオブジェクト

	// セレクトテキストの表示時間
	float logoAlphaTime = 0.8f;
	bool isStartFadeIn = true;
	// 選択中のテキスト
	enum SelectionText {
		None,
		Tutorial,
		Stage1,
		Title
	};
	SelectionText selectedText_ = Tutorial;
	SelectionText preSelectedText_ = None;
	bool isInput = false;
	bool isTransisonEasing = false;

	// トランジション中
	bool isTransition = false;

	// 当たり判定の線
	std::unique_ptr<Line> debugLineNormal;
	std::unique_ptr<Line> debugLineHit;

	std::shared_ptr<TrailEffect> trailEffect;
	Transform trailTransform = {
	{0.0f, 0.0f, 0.0f }, // translate
	{ 0.0f, 0.0f, 0.0f }, // rotate
	{ 1.0f, 1.0f, 1.0f }  // scale
	};
	float width = 0.1f; // 弾の幅
	float trailMaxLifeTime = 1.0f; // トレイルの寿命

	// レベルデータからオブジェクト生成、配置
	void CreateLevel();
	void ResetEnemySpawning();
	// Gizmo
	void GizmoUpdate(bool showEditorControls);

	// レベルに含まれていなくてもエラーにならないよう
	void ActiveSwicth(GameObject* object, bool isActive);

};
