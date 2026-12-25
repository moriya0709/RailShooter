#pragma once
#include <string>
#include <vector>
#include <memory>

#include "ImGuiManager.h"
#include "Calc.h"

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
		const char* defaultLevelName, Vector2& gameViewPosition, Vector2& gameViewSize, bool& isGameViewHovered);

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

	// ImGui 標準の位置・サイズ保存とは別に、結合タブの構成を保存する。
	void SetDockLayoutScope(const char* scope);
	void EnsureDockLayoutLoaded();
	void SaveDockLayout() const;
	void DetachMergedWindow(const std::string& windowName, const Vector2& position, const Vector2& size);

	// シングルトンインスタンス
	static std::unique_ptr <ImGuiFunction> instance;

};
