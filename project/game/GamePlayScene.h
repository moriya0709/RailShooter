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
#include "ImGuiManager.h"
#include "ImGuiFunction.h"
#include "BaseScene.h"
#include "PostEffect.h"
#include "RailCamera.h"
#include "Level.h"
#include "LevelObjectFactory.h"
#include "GameObject.h"
#include "Player.h"
#include "Calc.h"
#include "EnemySpawner.h"
#include "Enemy.h"
#include "CollisionManager.h"
#include "Line.h"
#include <limits>
#include <Windows.h>

using namespace DirectX;

class SpriteCommon;
class ObjectCommon;

enum class StageId {
	Tutorial,
	Stage1
};

class GamePlayScene : public BaseScene {
public:
	explicit GamePlayScene(StageId stageId = StageId::Tutorial) : stage(stageId) {}
	// 初期化
	void Initialize() override;
	// 更新
	void Update(float deltaTime, float unscaledDeltaTime) override;
	// 描画
	void Draw2D() override;
	void DrawPostEffectExcluded2D() override;
	void Draw3D() override;
	void DrawShadow() override;
	void DrawPostEffectMask() override;
	// 終了
	void Finalize() override;

private:
	void UpdateAttackWarnings(float deltaTime, float unscaledDeltaTime);
	ObjectTemplate attackWarningsTemplate_;
	std::vector<std::unique_ptr<GameObject>> attackWarnings_;
	ObjectTemplate attackWarningTextsTemplate_;
	std::vector<std::unique_ptr<GameObject>> attackWarningTexts_;
	std::vector<const GameObject*> attackWarningTargets_;
	struct VisibleWarning {
		const GameObject* target;
		Vector2 position;
		float remainingTime;
	};
	std::vector<VisibleWarning> visibleWarnings;
	ObjectTemplate errorWindowTemplate_;
	std::vector<std::unique_ptr<GameObject>> errorWindows_;
	struct ClosingErrorWindows {
		std::vector<std::unique_ptr<GameObject>> windows;
		size_t index = 0;
		bool easingStarted = false;
	};
	std::vector<ClosingErrorWindows> closingErrorWindows_;
	size_t nextErrorWindow_ = 0;
	bool wasUltActive_ = false;
	bool isNoiseFadingOut_ = false;
	float noiseFadeElapsed_ = 0.0f;
	float noiseFadeStartIntensity_ = 0.0f;

	Transform cameraTransform{
	   { 1.0f, 1.0f, 1.0f }, // scale
		{ 0.005f, -6.395f, 0.0f }, // rotate
		{ 1998.308f, 113.211f, -91.868f  } // translate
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
	bool isDirectionalLight = true;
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
	float blurWidth = 0.0f;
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
	float bloomIntensity = 1.0f;
	float bloomBlurRadius = 3.5f;

	// レンズフレア
	bool isLensFlare = false;           // レンズフレアのON/OFF
	int lensFlareGhostCount = 6;   // ゴーストの数（例: 4～8）
	float lensFlareHaloWidth = 0.57f;      // ヘイロー（輪っか）の大きさ
	bool isACES = true;                 // ACESトーンマッピングをONにする
	float caIntensity = 0.05f;          // 色収差の強さ（最初は弱めに）

	// モーションブラー
	bool isMotionBlur = true;    // モーションブラーのON/OFF
	int motionBlurSamples = 16; // サンプル数（例：8〜16）
	float motionBlurScale = 1.0f;   // ブラーの強さ

	// 色収差
	bool isFullScreenCA = false; // 画面全体の色収差ON/OFF
	float fullScreenCAIntensity = 0.02f; // 画面全体の色収差の強さ
	// ビネット
	bool isVignette = false; // ビネットのON/OFF
	float vignetteIntensity = 0.5f; // ビネットの強さ
	Vector3 vignetteColor = { 1.0f, 0.0f, 0.0f };   // 色

	// スピードディストーション
	bool isSpeedDistortion = false; // スピードディストーションのON/OFF
	float speedDistortionStrength = 1.0f; // 歪みの強さ

	// 集中線
	bool isConcentrationLines = false; // ON/OFF
	float concentrationLineIntensity = 1.0f; // 線の濃さ
	Vector2 concentrationLineCenter = { 0.5f, 0.5f }; // 中心座標 (通常 0.5, 0.5)
	float concentrationLineDensity = 10.0f; // 線の密度（本数）
	float concentrationLineLength = 0.5f; // 線の長さ（中心からの開始距離 0.0〜1.0）
	float concentrationLineSpeed = 1.0f; // アニメーション速度

	// ピンチエフェクト
	bool isPinch = false; // ON/OFF
	float pinchStrength = 0.5f; // 歪みの強さ（正の値で吸い込み、負の値で膨張）
	Vector2 pinchCenter = { 0.5f, 0.5f }; // 歪みの中心 (通常 0.5, 0.5)
	float pinchRadius = 0.5f; // 歪みが影響する半径

	// モノクロ
	bool isTwoColor = false; // 二値化
	float threshold = 0.5f; // 白と黒の境界値 (0.0~1.0)
	float contrast = 1.0f; // コントラストの強さ
	float grayscaleProgress = 0.0f; // 白黒化の進行度 (0.0=カラー, 1.0=完全な白黒)

	// アウトライン
	bool isOutline = false;  // ON/OFF
	float outlineThreshold = 0.5f; // 境界値
	Vector4 outlineColor = { 1.0f, 1.0f, 1.0f, 1.0f };    // 色

	// 平滑化
	bool isBoxFilter = false;   // ON/OFF

	// ディゾルブ
	bool isDissolve = false;     // ON/OFF
	float dissolveThreshold = 0.5f;    // 境界値
	float dissolveEdgeWidth = 0.1f;    // エッジの幅
	float dissolveNoiseScale = 1.0f;   // ノイズの細かさ

	Vector3 dissolveNoiseColor = { 0.5f, 0.5f, 0.5f }; // ノイズの色
	Vector3 dissolveEdgeColor = { 0.0f, 0.0f, 0.0f };   // エッジの色

	// ランダムノイズ
	bool isRandomNoise = false;  // ON/OFF
	float randomNoiseIntensity = 0.2f; // ノイズの強さ

	// 目を閉じるエフェクト (アイブリンク)
	bool isEyeBlink = false; // ON/OFF
	float eyeBlinkProgress = 1.5f; // 閉じる進行度 (0.0 = 全開, 1.0 = 完全に閉じる)

	// モニターオフ (ブラウン管)
	bool isMonitorOff = false; // ON/OFF
	float monitorOffProgress = 0.0f; // 進行度 (0.0 = 通常, 1.0 = 完全に消える)
	Vector2 monitorOffCenter = { 0.5f, 0.5f }; // 消える最終地点 (X, Y 共に 0.0 ～ 1.0。中央は 0.5, 0.5)

	// グリッチノイズ
	bool isGlitch = false; // ON/OFF
	float glitchIntensity = 0.1f; // 歪みと色ズレの強さ (0.0 ～ 1.0)
	float glitchWaveSpeed = 5.0f;      // アニメーションの波の速さ (目安: 5.0f 程度)
	float glitchWaveThreshold = 0.0f;  // エフェクトが止まる境界値 (0.0fにすると常に止まらない)


	// カラーグレーディング
	bool isColorGrading = true;         // ON/OFF
	float cgExposure = 0.0f;           // 露出 (デフォルト: 0.0f / -2.0f ～ 2.0f)
	float cgContrast = 1.0f;           // コントラスト (デフォルト: 1.0f / 0.0f ～ 2.0f)
	float cgSaturation = 1.0f;         // 彩度 (デフォルト: 1.0f / 0.0f ～ 2.0f)
	float cgTemperature = 0.0f;        // 色温度 (デフォルト: 0.0f / -1.0f ～ 1.0f)
	float cgTint = 0.0f;               // 色合い (デフォルト: 0.0f / -1.0f ～ 1.0f)
	Vector3 cgColorFilter = { 1.0f, 1.0f, 1.0f };     // カラーフィルター (デフォルト: 1.0f, 1.0f, 1.0f)

	// CRTエフェクト
	bool isCRT = false;                  // ON/OFF
	float crtCurvature = 0.2f;         // 画面の湾曲の強さ (目安: 0.15f ～ 0.35f)
	float crtScanlineIntensity = 0.3f; // 走査線の濃さ (0.0f ～ 1.0f / 目安: 0.3f)
	float crtScanlineCount = 360.0f;     // 走査線の本数 (目安: 240.0f ～ 480.0f)
	float crtRGBShift = 0.002f;          // RGBの色ズレ幅 (目安: 0.002f)
	float crtVignette = 0.25f;          // 四隅の暗がり (目安: 0.25f)

	float intensity = 0.0f; // エフェクトの強さ

	// レイマーチング
	//float rayMarchingTime = 0.0f; ;
	Vector3 rayMarchingSunDir = { -0.13f, -0.15f, 1.0f };
	float rayMarchingCloudCoverage = 0.16f;
	float rayMarchingCloudBottom = 5000.0f;
	float rayMarchingCloudTop = 4000.0f;
	bool rayMarchingIsRialLight = false;
	bool rayMarchingIsAnimeLight = true;
	// レイマーチング用コンピュートシェーダーの速度バッファを既定で生成する。
	bool  rayMarchingIsMotionBlur = false;
	float  rayMarchingCloudOpacity = 0.002f;
	bool isStorm = false;
	float thunderFrequency = 0.3f;
	float thunderBrightness = 120.0f;
	float horizonHeight = 0.2f;
	float fogDensity = 0.005f;
	float fogHeight = 500.000f;
	float fogScattering = 0.5f;
	Vector3 fogColor = { 0.8f, 0.85f, 0.9f };

	// カメラモード
	bool isDebugCamera = true;
	// 直前フレームのレール再生状態。停止遷移の検出に使う。
	bool wasRailCameraActive = false;
	uint64_t lastRailStartRevision_ = 0;


	// 現在選択されているオブジェクト（とりあえず0番目のオブジェクト用）
	GameObject* selectedObject = nullptr;

	// カメラ
	// The normal camera belongs to an EMPTY in levelObjects. The fallback is
	// only used when loading older levels that do not contain a Camera component.
	GameObject* cameraObject = nullptr;
	std::unique_ptr<GameObject> fallbackCameraObject = nullptr;
	CameraComponent* camera = nullptr;
	std::unique_ptr<RailCamera> railCamera = nullptr;
	float fovY_ = 0.87f; // デフォルトの視野角（ラジアン）
	const float kDefaultFovY_ = 0.87f; // デフォルトの視野角（ラジアン）
	const float kAvoidFovY_ = 0.96f; // 回避時の視野角（ラジアン）
	const float kUltFovY_ = 1.13f; // 回避時の視野角（ラジアン）
	float fovSpeed_ = 0.0f; // 視野角の補間速度（ラジアン/秒）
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
	// プレイヤー
	std::unique_ptr<GameObject> defaultPlayerObject = nullptr;
	GameObject* playerObject = nullptr;
	Player* player = nullptr;

	// 当たり判定の線
	std::unique_ptr<Line> debugLineNormal;
	std::unique_ptr<Line> debugLineHit;
	// PATH 移動する敵の経路を可視化する開発用ライン。
#if defined(ENABLE_PATH_DEBUG_VISUALS)
	std::unique_ptr<Line> pathDebugLine;
#endif

	std::shared_ptr<TrailEffect> trailEffect;
	Transform trailTransform = {
	{0.0f, 0.0f, 0.0f }, // translate
	{ 0.0f, 0.0f, 0.0f }, // rotate
	{ 1.0f, 1.0f, 1.0f }  // scale
	};
	float width = 0.1f; // 弾の幅
	float trailMaxLifeTime = 1.0f; // トレイルの寿命

	// スタート演出
	bool isStartAction = true;
	bool isSkipStartAction = true;
	// 開始レールの再生が実際に開始された後だけ、終了判定を有効にする。
	bool StartRailFirst_ = false;
	bool isFadeIn = false;
	bool isFadeOut = false;
	float fadeTime = 120.0f;

	// デス演出
	bool isDeathAction = false;
	float deathParticleElapsed_ = 0.0f;
	float deathSlowTime_ = 1.0f;
	float alpha = 0.0f;
	float textAlphaTime = 0.8f;
	float effectTime = 0.0f;

	// スコア演出
	bool isScoreAction = false;
	bool isScoreEasing_ = false;
	float scoreActiveTime_ = 1.0f;

	// クリア演出
	bool isClearAction = false;
	float clearActiveTime_ = 2.0f;
	int clearTextIndex_ = 12;
	bool clearTextCompleted_ = false;

	// 残骸
	bool isDebrisActive = false;
	float debrisActiveTime = 0.0f;

	// 強化状態
	// カラーグレーディング
	Vector3 colorFadeStart_ = { 0.6f, 1.0f, 0.6f };
	Vector3 colorFadeTarget_ = { 0.6f, 1.0f, 0.6f };
	float colorFadeElapsed_ = 0.0f;
	bool isColorFading_ = false;

	// 敵の攻撃誘導対象
	Vector3 playerTranslate = { 0.0f, 0.0f, 0.0f };

	// 最も近いミサイルの到達時間
	float shortestMissileTime_ = 0.0f;
	const float kMissileWarningTime_ = 2.0f; // 警告表示を出す時間の閾値
	const float kDodgeWarningTime_ = 0.8f; // 回避警告表示を出す時間の閾値
	bool isMissileWarningActive = true;

	// ステージ
	StageId stage = StageId::Tutorial;
	std::string stageFilePath;

	// チュートリアル
	enum TutorialState {
		CameraAction,
		ShotAction,
		MissileAction,
		AvoidAction,
		UltAction,
		Clear
	};
	TutorialState tutorialState = CameraAction;
	bool isActionClear = true; // 条件クリアしたか
	const float kClearlockOnTime = 5.0f; // ロックオン必要時間
	bool isEnemyKill = false; // 敵を倒したか
	bool isUltActive = false; // リミッター解除したか
	const float restartDistance[5] = { 12.0f,24.0f,36.0f,48.0f,60.0f };

	// ポーズ
	bool isPause = false;
	bool isPauseEnd = false;
	enum PauseState {
		None,
		Retry,
		System,
		Select,
		Title,
		Sensitivity,
		Bgm,
		Se,
		OneHand,
		Blindfold
	};
	PauseState pauseState = Retry;
	PauseState prePauseState_ = None;
	PauseState draggedGauge_ = None;
	bool isInput = false;
	float easingTimeDifference = 0.0f;
	bool isInputEnabled = false;
	bool isSystem = false;
	float MouseSensitivity = 0.1f; // マウス感度
	float PadSensitivity = 2.0f; // ゲームパッド感度
	float bgmVolume = 1.0f;
	float seVolume = 1.0f;
	Vector3 preCgColorFilter = { 1.0f,1.0f,1.0f };
	bool isOneHand = false; // 片手モード
	bool isBlindfold = false; // 目隠しモード

	// レベルデータからオブジェクト生成、配置
	void CreateLevel();
	void ResetEnemySpawning();

	// レベルに含まれていなくてもエラーにならないよう
	void ActiveSwicth(GameObject* object,bool isActive);
	// グループ名でまとめてアクティブ状態を切り替える
	void SetGroupActive(const std::string& groupName, bool active);
	// HUD非表示
	void HudInactive();


};
