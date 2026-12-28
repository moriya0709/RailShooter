#pragma once
#include <string>
#include <vector>
#include <memory>

#include "ImGuiManager.h"
#include "Calc.h"
#include "Camera.h"
#include "RailCamera.h"
#include "CameraComponent.h"
#include "Player.h"
#include "Level.h"

class Level;
class GameObject;

struct SceneEditorLayout {
	float topBarHeight = 30.0f;
	float leftPaneWidth = 300.0f;
	float rightPaneWidth = 360.0f;
	float bottomPaneHeight = 260.0f;
	float hierarchyHeight = 180.0f;
	Vector2 gameWindowPosition{};
	Vector2 gameWindowSize{};
};

// 標準版 ImGui 向けの簡易ドッキングガイド。Visual Studio の中央ガイドと同じ操作を提供する。
enum class DockGuideTarget {
	None,
	Left,
	Right,
	Top,
	Bottom,
	Center,
};

struct DockWindowInfo {
	std::string name;
	Vector2 position;
	Vector2 size;
};

class ImGuiFunction {
public:
	// パネルのタイトルバー移動中に表示する Visual Studio 風ドッキングガイド。
	void TrackDockableWindow(const char* windowName);
	void UpdateDockingGuide();
	void SnapWindowToDockTarget(const char* windowName, DockGuideTarget target);
	bool ShouldDrawDockableWindow(const char* windowName);
	void DrawMergedWindowTabs(const char* windowName);
	void MergeDockableWindows(const char* targetWindow, const char* sourceWindow);
	SceneEditorLayout BeginSceneEditor(Level& level, std::vector<std::unique_ptr<GameObject>>& levelObjects,
		const char* defaultLevelName);
	Vector2 GetGameViewPosition() const { return gameViewPosition; }
	Vector2 GetGameViewSize() const { return gameViewSize; }
	// Scene-owned GameObject pointers must not survive a scene transition.
	void ClearSceneSelection();

	// Gizmo
	void GizmoUpdate(
		Level& level,
		std::vector<std::unique_ptr<GameObject>>& levelObjects,
		std::vector<std::unique_ptr<GameObject>>& spawnerPreviewObjects,
		std::vector<std::unique_ptr<GameObject>>& pathPreviewObjects,
		bool showEditorControls
	);
	// レールエディター
	void RailPresets(
		Level& level,
		std::vector<std::unique_ptr<GameObject>>& levelObjects,
		RailCamera& railCamera,
		std::string activeRailGroupName,
		bool& isDebugCamera
	);
	// オブジェクト一覧
	void Hierarchy(
		Level& level,
		std::vector<std::unique_ptr<GameObject>>& levelObjects,
		RailCamera& railCamera,
		std::string activeRailGroupName,
		GameObject*& cameraObject
	);
	// アセット一覧
	void Asset(Level& level,std::vector<std::unique_ptr<GameObject>>& levelObjects);
	// オブジェクト設定
	void Inspector(
		Level& level,
		std::vector<std::unique_ptr<GameObject>>& levelObjects,
		RailCamera& railCamera,
		CameraComponent*& camera,
		GameObject*& cameraObject
	);

	// シングルトンインスタンスの取得
	static ImGuiFunction* GetInstance();

private:
	std::string dockDragWindow;
	DockGuideTarget dockGuideTarget = DockGuideTarget::None;
	bool isDockGuideVisible = false;
	std::string dockMergeTarget;
	std::vector<DockWindowInfo> dockWindowInfos;
	std::vector<std::string> mergedWindowTabs;
	std::string activeMergedWindow;
	std::string mergedTabDragWindow;
	Vector2 mergedTabDragOffset{};
	Vector2 mergedTabDragSourcePosition{};
	Vector2 mergedTabDragSourceSize{};
	std::string dockLayoutScope;
	bool isDockLayoutLoaded = false;
	SceneEditorLayout layout;

	// ゲーム画面
	Vector2 gameViewPosition = { 300.0f, 30.0f };
	Vector2 gameViewSize = { 1260.0f, 790.0f };
	bool isGameViewHovered = false;

	// ギズモの操作モード
#ifdef USE_IMGUI
	ImGuizmo::OPERATION currentGizmoOperation = ImGuizmo::TRANSLATE;
	int selectedTextMeshVertex_ = -1;
#endif

	// 現在選択されているオブジェクト
	GameObject* selectedObject = nullptr;

	// シングルトンインスタンス
	static std::unique_ptr <ImGuiFunction> instance;

	// ImGui 標準の位置・サイズ保存とは別に、結合タブの構成を保存する。
	void SetDockLayoutScope(const char* scope);
	void EnsureDockLayoutLoaded();
	void SaveDockLayout() const;
	void DetachMergedWindow(const std::string& windowName, const Vector2& position, const Vector2& size);

	// レールカメラのプリセットを作成する
	void CreateRailPresetFromGroup(Level& level,std::vector<std::unique_ptr<GameObject>>& levelObjects, const std::string& groupName, const std::string& presetName);
	// プリセットの接続・生成ロジック
	void AppendRailPreset(Level& level,std::vector<std::unique_ptr<GameObject>>& levelObjects, const RailPresetData& preset, std::string activeRailGroupName);
	// プリセットの順番をレールカメラグループに反映する
	void RebuildRailGroupFromSequence(Level& level,std::vector<std::unique_ptr<GameObject>>& levelObjects, const std::string& groupName);

	Vector3 RailRotationFromMatrix(const Matrix4x4& matrix, const Vector3& reference);

};
