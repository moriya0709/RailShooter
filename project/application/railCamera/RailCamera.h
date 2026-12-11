#pragma once
#define NOMINMAX

#include <vector>
#include <algorithm>
#include <cstdint>
#include <memory>
#include <numbers>
#include <string>

#include "Object.h"
#include "Calc.h"
#include "ImGuiManager.h"
#include "CommonStructs.h"
#include "CameraManager.h"
#include "Line.h"

class Camera;

struct RailPoint {
    Vector3 position;
    Vector3 rotate;
    float roll;        // バンク
    float fov;         // FOV変更用
    float eventID;     // イベント識別
};

class RailCamera {
public:
    std::vector<RailPoint> points;
    // カメラ
    std::unique_ptr <Camera> camera = nullptr;

	void Initialize();
    void Update();
    void EditorUpdate();
    void EditorDraw();
    Vector3 Evaluate(float distance);
    Vector3 EvaluateRotate(float distance);
    Vector3 GetForward(float distance);

    Vector3 GetPos()const { return pos; }
    Vector3 GetBasePosition() const { return cameraTransform.translate; }
    Vector3 GetBaseRotation() const { return cameraTransform.rotate; }
	// 制御点の取得
	const std::vector<RailPoint>& GetPoints() const { return points; }
	bool IsRailActive() const { return isRail; }
	// Catmull-Rom 補間には最低 4 点必要。
	bool CanStartRail() const { return points.size() >= 4; }
	bool IsRailFinished() const {
		return isRail && CanStartRail() &&
			railT >= static_cast<float>(points.size() - 1) - 0.001f;
	}
	// StartRail が成功した回数。再スタートも含めて外部イベントを検出するために使う。
	uint64_t GetStartRevision() const { return startRevision_; }
	// 先頭からレール移動を開始する。Catmull-Rom のため制御点は 4 個以上必要。
	void StartRail(float startDistance = 0.0f);
	void StopRail() { isRail = false; }
	void SetDeltaTime(float value) { deltaTime = (std::max)(0.0f, value); }
    // 進行度 (railT) を取得する関数
    float GetRailT() const { return railT; }
	float GetStartProgress() const { return startProgress_; }
    float GetRailSpeed() const { return railSpeed; }

	// 注視点を設定する関数
    void SetTargetPosition(const Vector3& target) { targetPosition = target; }
	// 名前を指定すると、Look At Target 中はその GameObject の現在位置を注視する。
	// 見つからない場合は SetTargetPosition で設定した固定座標を使用する。
	void SetTargetObjectName(const std::string& name) { targetObjectName_ = name; }
	void SetDirectionMode(RailCameraDirectionMode mode) { cameraMode = static_cast<CameraMode>(mode); }
	RailCameraDirectionMode GetDirectionMode() const { return static_cast<RailCameraDirectionMode>(cameraMode); }

    // レールの再生速度を設定
    void SetRailSpeed(float speed) { railSpeed = speed; }

    // 制御点追加
    void AddPoint(Vector3 pos, Vector3 rotate);

	// ポイントをリセットする関数
    void ClearPoints();

private:
	enum class CameraMode {
		Direction = static_cast<int>(RailCameraDirectionMode::FollowPath),
		Target = static_cast<int>(RailCameraDirectionMode::LookAtTarget),
        Specified = static_cast<int>(RailCameraDirectionMode::UsePointRotation)
	};
	CameraMode cameraMode = CameraMode::Direction;

    Transform cameraTransform
    {
        { 1.0f, 1.0f, 1.0f }, // scale
        { 0.005f, -6.395f, 0.0f }, // rotate
        { 1998.308f, 113.211f, -91.868f  } // translate
    };

	float t = 1.0f; // レール上の位置
    // RailCamera.h
    bool isRail = false;
	uint64_t startRevision_ = 0;
    float railT = 0.0f;    // 現在位置
	float startProgress_ = 0.0f;
    float railSpeed = 1.0f;    // 速度
    float deltaTime = 1 / 60.0f; // フレーム時間
    // ロール制御用変数
    float currentRoll = 0.0f;
    float previousYaw = 0.0f;
	float rollSensitivity = 15.0f; // 係数
    float maxRollAngle = 0.5f; // 最大ロール角（ラジアン）約30度弱

    Vector3 pos;

    // 選択中
    int selectedPoint;

    // 指定したい注視点座標
    Vector3 targetPosition = { 0.0f, 0.0f, 0.0f };
	std::string targetObjectName_;

    // 3Dオブジェクト
    std::vector<std::unique_ptr<Object>> spheres;
    std::unique_ptr<Line> railLine = nullptr;

    // DirectXCommonのポインタ
    DirectXCommon* dxCommon_ = nullptr;
    // WindowAPIのポインタ
    std::unique_ptr <WindowAPI> windowAPI_ = nullptr;

    void DrawRailLine();

    void UpdateGizmo();
    void SelectPointByMouse();

    Vector3 CatmullRom(Vector3 p0, Vector3 p1, Vector3 p2, Vector3 p3, float t);

    // 進行方向
	void UpdateCameraDirection();
    // 注視
	void UpdateCameraTarget();
    // 指定
	void UpdateCameraSpecified();

};

