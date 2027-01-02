#pragma once
#include <windows.h>
#include <cstdint>
#include <string>
#include <vector>
#include <map>
#include <optional>
#include <span>
#include <array>
#include <wrl.h>
#include <D3d12.h>

#include "Calc.h"
#include "SoundSettings.h"
#include <utility>

// 座標変換行列データ
struct TransformationMatrix {
    Matrix4x4 WVP;
    Matrix4x4 World;
    Matrix4x4 prevWVP;
	Matrix4x4 LightWVP;
};
// テクスチャ
struct MaterialData {
	std::string textureFilePath;
	uint32_t textureIndex = 0;
	// テクスチャの有無にかかわらず使うマテリアル固有の基本色（MTL の Kd）。
	// テクスチャ無しでは白テクスチャと組み合わせ、単色として描画する。
	Vector4 baseColor = { 1.0f, 1.0f, 1.0f, 1.0f };
	std::string normalTextureFilePath = "__pbr_flat_normal";
	std::string roughnessTextureFilePath = "__pbr_roughness";
	std::string metallicTextureFilePath = "__pbr_metallic";
	std::string emissionTextureFilePath = "__pbr_black";
	Vector3 emissive = { 0.0f, 0.0f, 0.0f };
	bool isGlass = false;
	bool isTransparent = false;
};
// 1つのメッシュを描画するための、インデックス範囲と使用マテリアルの対応
struct MaterialRange {
	uint32_t indexOffset = 0;
	uint32_t indexCount = 0;
	uint32_t materialIndex = 0;
};
// 頂点データ
struct VertexData {
	Vector4 position; // 頂点座標
	Vector2 texcoord; // テクスチャ座標
	Vector3 normal; // 正規化座標
	Vector3 outlineNormal;   // 第二法線
	// xyz は接線、w はビット接線の向き。ノーマルマップの TBN 行列に使用する。
	Vector4 tangent;
};
struct EulerTransform {
    Vector3 scale;
    Vector3 rotate;
    Vector3 translate;
};
struct QuaternionTransform {
    Vector3 scale;
    Quaternion rotate;
    Vector3 translate;
};
// ノードデータ
struct Node {
    QuaternionTransform transform;
    Matrix4x4 localMatrix; // ローカル変換行列
    std::string name; // ノードの名前
    std::vector<Node> children; // 子ノードのリスト
};
struct VertexWeightData {
    float weight;
    uint32_t vertexIndex;
};
struct JointWeightData {
    Matrix4x4 inverseBindPoseMatrix;
    std::vector<VertexWeightData> vertexWeights;
};
// モデルデータ
struct ModelData {
    std::map<std::string, JointWeightData> skinClusterData;
	std::vector<VertexData> vertices;
	std::vector<uint32_t> indices;
	std::vector<MaterialData> materials;
	std::vector<MaterialRange> materialRanges;
	// 既存の呼び出し元との互換用。materials[0] と同じ内容を保持する。
	MaterialData material;
	Node rootNode;
};
// マテリアルデータ
struct Material {
    Vector4 color;             // 16バイト (0-15)
    int32_t enableLighting;    // 4バイト (16-19)
    int32_t enableToonShading; // 4バイト (20-23)
    int32_t useNoise;
    float pad1;              // 8バイト (24-31) - 16バイト境界に合わせる
    Matrix4x4 uvTransform;     // 64バイト (32-95)
    Vector3 emissive;          // 12バイト (96-107)
    float shininess;           // 4バイト (108-111)

    Vector4 fresnelColor;      // 16バイト (112-127)
    float fresnelPower;        // 4バイト (128-131)
    Vector3 pad2;             // 12バイト (132-143) - rimColorを16倍数へ押し出し

    Vector4 rimColor;          // 16バイト (144-159)
    float rimThreshold;        // 4バイト (160-163)
    Vector3 pad3;             // 12バイト (164-175) - 次の変数を16倍数へ押し出し

    // ★ enviromentTexture を削除

    float environmentCoefficient; // 4バイト (176-179)
    Vector3 pad4;                // 12バイト (180-191) - 構造体末尾を16の倍数に合わせる

    Vector3 burnColor;
    float pad5;

};
// ModelRenderer ごとの色上書き。共有 Model のマテリアルには書き込まない。
struct ModelColorOverride {
	Vector4 color = { 1.0f, 1.0f, 1.0f, 1.0f };
	int32_t enabled = 0;
	int32_t unlit = 0;
	Vector2 padding = { 0.0f, 0.0f };
};
// カメラデータ
struct ViewData {
    Vector3 cameraPos;
    float pad;
};
struct Joint {
    QuaternionTransform transform;  // Transform情報
    Matrix4x4 localMatrix;
    Matrix4x4 skeletonSpaceMatrix;  // skeletonSpaceでの変換行列
    std::string name;               // 名前
    std::vector<int32_t> children;  // 子JointのIndexのリスト
    int32_t index;                  // 自身のIndex
    std::optional<int32_t> parent;  // 親JointのIndex
};
struct Skeleton {
    int32_t root;                               // RootJointのINdex
    std::map<std::string, int32_t> jointMap;    // Joint名とIndexとの辞書
    std::vector<Joint> joints;                 // 所属しているジョイント
};
const uint32_t kNumMaxInfluence = 4;
struct VertexInfluence {
    std::array<float, kNumMaxInfluence> weights;
    std::array<int32_t, kNumMaxInfluence> jointIndices;
};
struct WellForGPU {
    Matrix4x4 skeletonSpaceMatrix; // 位置用
	Matrix4x4 skeletonSpaceInverseTransposeMatrix; // 法線用
};
struct SkinCluster {
    std::vector<Matrix4x4> inverseBindPoseMatrices;
    Microsoft::WRL::ComPtr<ID3D12Resource> influeceResouce;
    D3D12_VERTEX_BUFFER_VIEW influenceBufferView;
    std::span<VertexInfluence> mappedInfluence;
    Microsoft::WRL::ComPtr<ID3D12Resource> paletteResource;
    std::span<WellForGPU> mappedPalette;
    std::pair<D3D12_CPU_DESCRIPTOR_HANDLE, D3D12_GPU_DESCRIPTOR_HANDLE> paletteSrvHandle;
};

struct Emitter {
    Vector4 color;
    Vector2 uvScale;	// UVスケール
    Vector2 uvOffset;	// UVオフセット

    // --- 更新計算用パラメータ ---
    Vector3 translate;
    float pad1;
    Vector3 scale;
    float pad2;
    Vector3 rotate;
    float pad3;
    Vector3Int isRandPosition;	// ランダムな座標にするかどうか
    float pad5;
    Vector3Int isRandScale;	// ランダムなスケールにするかどうか
    float pad6;
    Vector3Int isRandRotate;	// ランダムな回転にするかどうか
    float pad7;
    Vector3Int isRandVelocity;	// ランダムに動かすかどうか
    float pad8;
    Vector3Int isScaleChange;	// スケール変更するかどうか
    float pad9;

    Vector4Int isColorChange;	// 色変更するかどうか
    Vector4 finalColor;

    float lifeTime;
    float currentTime;
    float colorChangeSpeed;
    float scaleAdd;			// スケール変更量

    float emissive;			// エミッシブ
    Vector2 uvScrollSpeed;	// UVスクロール速度
    int32_t isBillboard = 1;	// 1: カメラ正面を向く, 0: エミッタの回転を使う

    int32_t useNoise;		// 0:通常 1:ノイズテクスチャ 2:両方
    Vector3 burnColor;		// ふちの色

    uint32_t count; //!< 発生数
    float frequency; //!< 発生頻度
    float frequencyTime; //!< 頻度用時刻
    int32_t isInfiniteLifetime = 0; // 1: 寿命で消えない

    Vector2 randPosition;
    Vector2 randScale;
    Vector2 randRotate;
    Vector2 randVelocity;

    Vector2 randLifeTime;
    Vector2 pad12;

    // 親オブジェクト追従。emitterId は実行時に ParticleEmitter が割り当てる。
    int32_t followsParent = 0;
    uint32_t emitterId = 0;
    Vector2 pad13;
	// 親の回転。パーティクル固有の rotate とは分け、追従時の差分計算にだけ使う。
	Vector3 parentRotation;
	float pad14;

};

// アウトラインデータ
struct Outline {
    float thickness; // 太さ
    float padding[3];   // color を次の 16 バイト境界へ合わせる
    Vector4 color; // 色
};

struct MotionBlur {
    int isMotionBlur;
    float pad[3];
};

// 追加の見た目部品。templateName はレベル上の EMPTY の名前で、
// localTransform は敵本体から見た部品ごとの相対 Transform。
struct EnemyTemplatePart {
	std::string name;
	std::string templateName;
	Transform localTransform{
		{ 1.0f, 1.0f, 1.0f },
		{ 0.0f, 0.0f, 0.0f },
		{ 0.0f, 0.0f, 0.0f },
	};
};

// 出現情報をまとめた構造体
struct SpawnData {
    float spawnTime;   // スポナー起動からの経過時間（秒）
    Vector3 offset;    // スポナーの中心座標からのズレ（X, Y, Z）
	// 旧レベル互換用。enemyTemplate が空の場合だけ使用する。
    std::string type;
	// 見た目を複製する EMPTY オブジェクトの名前。指定時はこのテンプレートを複製してスポーンする。
	std::string enemyTemplate;
	// 複数部品の敵用。先頭は本体、2 個目以降は本体に追従する見た目部品。
	// 各 localTransform は、本体からの部品ごとの調整量。テンプレートを
	// エディタ上で退避させた位置はスポーン位置に使用しない。
	// 空なら従来どおり enemyTemplate だけを使用する。
	std::vector<EnemyTemplatePart> enemyTemplateParts;
	std::string movePattern; // 敵の移動パターン
	float pathSpeed = 0.125f; // PATH移動の速度倍率（FighterJet の speed=8 と合わせて1区間/秒）
    std::vector<Vector3> controlPoints;   // パス移動用の制御点リスト
	// controlPoints と同じ添字の、通過時に 1 回だけ攻撃するイベント。
	std::vector<bool> pathAttackEvents;
	std::vector<float> pathAttackDelays; // 制御点通過から発射までの秒数
};

// レールカメラの向きの決め方。グループ単位でレベルファイルに保存する。
enum class RailCameraDirectionMode : int {
	FollowPath = 0,
	LookAtTarget = 1,
	UsePointRotation = 2,
};

// シーケンス項目の構造体を新設
struct TrackSequenceItem {
    std::string presetName;
    Vector3 localRotate = { 0.0f, 0.0f, 0.0f }; // このブロックの追加回転（度数法）
};

struct RailCameraGroupData {
	std::string groupName;
	RailCameraDirectionMode directionMode = RailCameraDirectionMode::FollowPath;
	Vector3 targetPosition = { 0.0f, 0.0f, 0.0f };
	// 空文字列なら targetPosition を使用し、指定時は同名の GameObject を動的に追従する。
	std::string targetObjectName;
    std::vector<TrackSequenceItem> presetSequence;
    float railSpeed = 1.0f;
	// このレールカメラグループがアクティブな間、敵スポナーを更新するか。
	bool enableEnemySpawning = true;
};

// EasingComponent が保持する、レベル保存可能なアニメーション設定。
// ベジェ曲線の端点は常に (0, 0) と (1, 1) で、編集対象は 2 つの制御点だけ。
struct EasingData {
	bool animatePosition = true;
	bool animateRotation = false;
	bool animateScale = false;
	bool animateColor = false;
	Vector3 startPosition = { 0.0f, 0.0f, 0.0f };
	Vector3 goalPosition = { 0.0f, 0.0f, 0.0f };
	Vector3 startRotation = { 0.0f, 0.0f, 0.0f };
	Vector3 goalRotation = { 0.0f, 0.0f, 0.0f };
	Vector3 startScale = { 1.0f, 1.0f, 1.0f };
	Vector3 goalScale = { 1.0f, 1.0f, 1.0f };
	Vector4 startColor = { 1.0f, 1.0f, 1.0f, 1.0f };
	Vector4 goalColor = { 1.0f, 1.0f, 1.0f, 1.0f };
	Vector2 controlPoint1 = { 0.25f, 0.25f };
	Vector2 controlPoint2 = { 0.75f, 0.75f };
	float duration = 1.0f;
	// true: シーンの timeScale を反映したゲーム時間、false: timeScale の影響を受けない実時間。
	bool useGameTime = true;
	bool loop = false;
	bool playOnStart = true;
};

// ParticleComponent のレベル保存用設定。描画形状・マテリアルは
// ParticleManager に登録された particleGroup で共有し、CSV は任意の見た目プリセット。
struct ParticleComponentData {
	std::string particleGroup = "obj";
	std::string presetPath;
	// Add Component 直後にも確認できる、目視しやすい既定の発生量。
	uint32_t count = 8;
	float frequency = 0.1f;
	// false の場合、CSVプリセットに記録した count / frequency を使用する。
	bool overrideEmissionSettings = false;
	bool playOnStart = true;
	Vector3 localOffset = { 0.0f, 0.0f, 0.0f };
};

// TrailComponent のレベル保存用設定。1 設定につき 1 本のトレイルを生成する。
struct TrailComponentData {
	std::string texturePath = "Resource/trail/trail.png";
	std::string presetPath;
	Vector4 color = { 1.0f, 1.0f, 1.0f, 1.0f };
	Vector4 finalColor = { 1.0f, 1.0f, 1.0f, 1.0f };
	float width = 1.5f;
	float lifetime = 1.5f;
	float minDistance = 0.1f;
	float emissive = 50.0f;
	// パーティクルと同様に、各 RGBA 要素を終了色へ補間するか指定する。
	Vector4Int isColorChange = { 0, 0, 0, 0 };
	float colorChangeSpeed = 1.0f;
	bool playOnStart = true;
	Vector3 localOffset = { 0.0f, 0.0f, 0.0f };
	// 機体のノズルなど、オフセットをオーナーの姿勢に追従させる。
	bool localOffsetFollowsOwnerRotation = true;
};

enum class GaugeShape { Circular, Bar };

// Sprite gauge. Circular angles are clockwise from the top.
struct RadialGaugeData {
	bool enabled = false;
	float progress = 1.0f;
	float innerRadius = 0.7f;
	float startDegrees = 0.0f;
	float sweepDegrees = 360.0f;
	bool clockwise = true;
	GaugeShape shape = GaugeShape::Circular;
	float barThickness = 0.1f; // Fraction of the sprite height.
};

struct ObjectData {
    std::string type;
    std::string name;
	// GameObject の有効状態。古いレベルファイルでは true として読み込む。
	bool active = true;
	// 実行時のTransformには影響しない、エディタ整理用のグループ名。
	std::string groupName;
	std::string file_name;
	std::string sprite_file_name;
	// SpriteRenderer の元サイズ。RectTransform の scale とは別に保存する。
	Vector2 spriteSize = { 128.0f, 128.0f };
	RadialGaugeData radialGauge;
	Vector3 spriteEmissiveColor = { 1.0f, 1.0f, 1.0f };
	float spriteEmissiveIntensity = 0.0f;
	Vector4 spriteColor = { 1.0f, 1.0f, 1.0f, 1.0f };
	Vector2 spriteUVScale = { 1.0f, 1.0f };
	Vector2 spriteUVOffset = { 0.0f, 0.0f };
	float spriteUVRotation = 0.0f;
	// スプライト単位のポストエフェクト対象設定。false の場合は最終合成後に UI として重ねる。
	bool spriteEnablePostEffect = true;
	std::string text = "New Text";
	std::string textFontFamily = "Meiryo UI";
	int textFontSize = 32;
	Vector4 textColor = { 1.0f, 1.0f, 1.0f, 1.0f };
	float textMaxWidth = 0.0f;
	bool textBold = false;
	bool textOutlineEnabled = false;
	float textOutlineThickness = 1.0f;
	Vector4 textOutlineColor = { 0.0f, 0.0f, 0.0f, 1.0f };
	Vector3 textEmissiveColor = { 1.0f, 1.0f, 1.0f };
	float textEmissiveIntensity = 0.0f;
	float textCharacterSpacing = 0.0f;
	// テキスト単位のポストエフェクト対象設定。通常描画は常に行う。
	bool textEnablePostEffect = true;
	// Pixel offsets for a 4x4 grid, in row-major order from top-left to bottom-right.
	std::array<Vector2, 16> textMeshOffsets = {};
    Transform transform;
	Vector2 rectPosition = { 960.0f, 540.0f };
	float rectRotation = 0.0f;
	Vector2 rectScale = { 1.0f, 1.0f };
	// Editable local-space OBB data for the Collider component.
	Vector3 colliderSize = { 1.0f, 1.0f, 1.0f };
	Vector3 colliderCenterOffset = { 0.0f, 0.0f, 0.0f };
	// 0 は無制限。正の値の場合、カメラからこの距離より遠いモデルは描画しない。
	float maxDrawDistance = 0.0f;
	// LOD を有効にする場合のモデルと切り替え距離。high が空なら通常の単一モデル描画。
	std::string lodHighModel;
	std::string lodMediumModel;
	std::string lodLowModel;
	float lodMediumDistance = 300.0f;
	float lodLowDistance = 600.0f;
	// ModelRenderer のモデル輪郭を描画するかどうか。
	bool modelOutlineEnabled = false;
	// true のとき、通常描画後に深度付きマスクへ描かれ、ポストエフェクト対象になる。
	bool enablePostEffect = true;
	float modelOutlineThickness = 0.01f;
	Vector4 modelOutlineColor = { 1.0f, 0.0f, 0.0f, 1.0f };
	// Shared model data is never modified: this is a per-GameObject render override.
	bool modelColorOverrideEnabled = false;
	Vector4 modelColorOverride = { 1.0f, 1.0f, 1.0f, 1.0f };
	bool modelColorOverrideUnlit = false;
	// true: セル調、false: 通常のライティング。既存レベルとの互換性のため既定はセル調。
	bool modelToonShading = true;
	// true の場合のみ、このモデルの速度をモーションブラー合成に使用する。
	bool modelMotionBlurEnabled = false;
	// ModelRenderer ごとのベースカラーテクスチャ上書き。空文字列ならモデル定義を使用。
	std::string modelTextureOverride;
	// Unity のように複数の機能を 1 つの GameObject に追加するための型一覧。
	std::vector<std::string> components;
	// ObjectRailMovement 専用。RailCamera / RailPoint のデータとは完全に独立する。
	std::vector<Vector3> objectRailPoints;
	std::vector<Vector3> objectRailPointRotations;
	float objectRailSpeed = 1.0f;
	bool objectRailLoop = true;
	bool objectRailOrientToPath = true;
	bool objectRailUsePointRotations = false;
	bool objectRailPlayOnStart = true;
	// EasingComponent 専用。1 オブジェクトに複数の設定を持てる。
	std::vector<EasingData> easings;
	// ParticleComponent 専用。
	// 1 オブジェクトに複数の発生設定を持てる。particle は旧レベル互換用の先頭設定。
	std::vector<ParticleComponentData> particles;
	ParticleComponentData particle;
	// TrailComponent 専用。1 オブジェクトに複数の設定を持てる。
	std::vector<TrailComponentData> trails;
	SoundComponentData sound;

	// スポナー専用。カメラがこの距離まで近づくと出現タイマーを開始する。
	float spawnDistance = 20.0f;
	// スポナー専用の敵配置データリスト
    std::vector<SpawnData> spawnDataList;

	// ボタン
	Vector2 buttonSize = { 100.0f,100.0f };
	float buttonRotation = 0.0f;
};

// 使用デバイス
enum InputState {
	Keyboard,
	Pad
};

