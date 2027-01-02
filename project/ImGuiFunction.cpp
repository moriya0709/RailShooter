#include "ImGuiFunction.h"

// Dock layout is stored separately because Dear ImGui's imgui.ini only persists window bounds.
#include "GameObject.h"
#include "Level.h"
#include "LevelEditorCommon.h"
#include "PostEffect.h"
#include "Input.h"
#include "CameraManager.h"
#include "Camera.h"
#include "ModelManager.h"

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
#include "StringUtility.h"
#include "ButtonComponent.h"
#include "SpriteRendererComponent.h"
#include "TextRendererComponent.h"
#include "TextMeshEditorGizmo.h"
#include "RectTransformComponent.h"
#include "ColliderComponent.h"
#include "FighterJet.h"
#include "MachineGun.h"
#include "MissileEnemy.h"
#include "Tank.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <filesystem>
#include <cwctype>
#include <fstream>
#include <sstream>
#include <unordered_map>

#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif

std::unique_ptr <ImGuiFunction> ImGuiFunction::instance = nullptr;

namespace {
constexpr const char* kDockLayoutFilePath = "imgui_dock_layout.ini";

std::string GetScopedDockLayoutFilePath(const std::string& scope) {
	return scope.empty() ? kDockLayoutFilePath : "imgui_dock_layout_" + scope + ".ini";
}
}

void ImGuiFunction::SetDockLayoutScope(const char* scope) {
	const std::string requestedScope = scope ? scope : "";
	if (dockLayoutScope == requestedScope) {
		return;
	}

	if (isDockLayoutLoaded) {
		SaveDockLayout();
	}

	dockLayoutScope = requestedScope;
	isDockLayoutLoaded = false;
	dockDragWindow.clear();
	dockGuideTarget = DockGuideTarget::None;
	isDockGuideVisible = false;
	dockMergeTarget.clear();
	dockWindowInfos.clear();
	mergedWindowTabs.clear();
	activeMergedWindow.clear();
	mergedTabDragWindow.clear();
}

void ImGuiFunction::EnsureDockLayoutLoaded() {
	if (isDockLayoutLoaded) {
		return;
	}
	isDockLayoutLoaded = true;

	const std::string scopedPath = GetScopedDockLayoutFilePath(dockLayoutScope);
	std::ifstream input(scopedPath);
	// 既存の GamePlayScene 用レイアウトは、初回だけ従来の共通ファイルから移行する。
	// Rail Presets を持たない TITLE / SELECT シーンには引き継がない。
	if (!input && dockLayoutScope == "gamePlayScene") {
		input.open(kDockLayoutFilePath);
	}
	if (!input) {
		return;
	}

	std::string line;
	while (std::getline(input, line)) {
		constexpr const char* kActivePrefix = "active=";
		constexpr const char* kTabsPrefix = "tabs=";
		if (line.rfind(kActivePrefix, 0) == 0) {
			activeMergedWindow = line.substr(std::char_traits<char>::length(kActivePrefix));
		} else if (line.rfind(kTabsPrefix, 0) == 0) {
			std::stringstream tabStream(line.substr(std::char_traits<char>::length(kTabsPrefix)));
			std::string tabName;
			while (std::getline(tabStream, tabName, '|')) {
				if (!tabName.empty()) {
					mergedWindowTabs.push_back(tabName);
				}
			}
		}
	}

	if (mergedWindowTabs.size() < 2) {
		mergedWindowTabs.clear();
		activeMergedWindow.clear();
		return;
	}
	if (std::find(mergedWindowTabs.begin(), mergedWindowTabs.end(), activeMergedWindow) == mergedWindowTabs.end()) {
		activeMergedWindow = mergedWindowTabs.front();
	}
}

void ImGuiFunction::SaveDockLayout() const {
	std::ofstream output(GetScopedDockLayoutFilePath(dockLayoutScope), std::ios::trunc);
	if (!output) {
		return;
	}
	output << "active=" << activeMergedWindow << '\n';
	output << "tabs=";
	for (size_t i = 0; i < mergedWindowTabs.size(); ++i) {
		if (i != 0) {
			output << '|';
		}
		output << mergedWindowTabs[i];
	}
	output << '\n';
}

void ImGuiFunction::ClearSceneSelection() {
	selectedObject = nullptr;
#ifdef USE_IMGUI
	selectedTextMeshVertex_ = -1;
#endif
}

#ifdef USE_IMGUI

namespace {
const std::vector<std::string>& SoundFiles(bool refresh = false) {
	static std::vector<std::string> files;
	static bool loaded = false;
	if (loaded && !refresh) return files;
	loaded = true;
	files.clear();
	const std::filesystem::path root = "Resource/Sounds";
	std::error_code error;
	for (std::filesystem::recursive_directory_iterator it(root, error), end;
		!error && it != end; it.increment(error)) {
		if (!it->is_regular_file(error)) continue;
		auto ext = it->path().extension().wstring();
		std::transform(ext.begin(), ext.end(), ext.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
		if (ext == L".wav" || ext == L".mp3" || ext == L".aac" || ext == L".m4a" || ext == L".wma") {
			files.push_back(StringUtility::ConvertString(it->path().lexically_relative(root).generic_wstring()));
		}
	}
	std::sort(files.begin(), files.end());
	return files;
}

void DrawSoundInspector(SoundComponent& sound, ObjectData& data) {
	ImGui::PushID(&sound);
	auto settings = sound.GetSettings();
	bool changed = false;
	if (ImGui::BeginCombo("Clip", settings.file.empty() ? "None (drop sound here)" : settings.file.c_str())) {
		if (ImGui::Selectable("None", settings.file.empty())) {
			settings.file.clear();
			changed = true;
		}
		for (const auto& file : SoundFiles()) {
			if (ImGui::Selectable(file.c_str(), settings.file == file)) {
				settings.file = file;
				changed = true;
			}
		}
		ImGui::EndCombo();
	}
	if (ImGui::BeginDragDropTarget()) {
		if (const auto* payload = ImGui::AcceptDragDropPayload("DND_SOUND_FILE")) {
			settings.file = static_cast<const char*>(payload->Data);
			changed = true;
		}
		ImGui::EndDragDropTarget();
	}
	int type = settings.type == SoundType::BGM ? 1 : 0;
	if (ImGui::Combo("Type", &type, "SE\0BGM\0")) {
		settings.type = type == 1 ? SoundType::BGM : SoundType::SE;
		changed = true;
	}
	changed |= ImGui::SliderFloat("Volume", &settings.volume, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
	constexpr int pitchLimit = SoundComponentData::kPitchLimit;
	changed |= ImGui::SliderInt("Pitch", &settings.pitchSemitones, -pitchLimit, pitchLimit, "%+d semitones", ImGuiSliderFlags_AlwaysClamp);
	if (ImGui::IsItemHovered()) ImGui::SetTooltip("12 semitones = 1 octave. Pitch also changes playback speed.");
	ImGui::SameLine();
	if (ImGui::SmallButton("Reset##Pitch")) {
		settings.pitchSemitones = 0;
		changed = true;
	}
	changed |= ImGui::SliderFloat("Pan", &settings.pan, -1.0f, 1.0f, "%+.2f", ImGuiSliderFlags_AlwaysClamp);
	if (ImGui::IsItemHovered()) ImGui::SetTooltip("-1 = left only, 0 = original mix, +1 = right only");
	if (ImGui::Button("Left only")) { settings.pan = -1.0f; changed = true; }
	ImGui::SameLine();
	if (ImGui::Button("Center")) { settings.pan = 0.0f; changed = true; }
	ImGui::SameLine();
	if (ImGui::Button("Right only")) { settings.pan = 1.0f; changed = true; }
	changed |= ImGui::Checkbox("Loop", &settings.loop);
	ImGui::SameLine();
	changed |= ImGui::Checkbox("Play On Start", &settings.playOnStart);
	if (settings.loop) {
		ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.52f);
		changed |= ImGui::InputFloat("Loop Interval (s)", &settings.loopIntervalSeconds, 0.1f, 1.0f, "%.3f");
		if (ImGui::IsItemHovered()) ImGui::SetTooltip("Wait after the clip ends. 0 = continuous loop.");
	}
	if (changed) {
		sound.Configure(settings);
		data.sound = sound.GetSettings();
	}
	ImGui::BeginDisabled(settings.file.empty() || !sound.IsEnabled() || !sound.GetGameObject()->IsActive());
	const bool running = sound.IsPlaying() || sound.IsWaitingForLoop();
	if (ImGui::Button(running ? "Restart" : "Play")) sound.Play();
	ImGui::EndDisabled();
	ImGui::SameLine();
	ImGui::BeginDisabled(!running);
	if (ImGui::Button("Stop")) sound.Stop();
	ImGui::EndDisabled();
	if (sound.IsWaitingForLoop()) {
		ImGui::SameLine();
		ImGui::TextDisabled("Waiting for loop");
	}
	if (sound.HasPlaybackError()) ImGui::TextWrapped("Playback failed. Check the file and audio device.");
	ImGui::PopID();
}
}

SceneEditorLayout ImGuiFunction::BeginSceneEditor(Level& level,
	std::vector<std::unique_ptr<GameObject>>& levelObjects, const char* defaultLevelName) {

	SetDockLayoutScope(defaultLevelName);
	ImGuiIO& editorIO = ImGui::GetIO();
	layout.hierarchyHeight = (std::max)(180.0f, (editorIO.DisplaySize.y - layout.topBarHeight) * 0.42f);

	ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
	ImGui::SetNextWindowSize(ImVec2(editorIO.DisplaySize.x, layout.topBarHeight), ImGuiCond_Always);
	ImGui::Begin("Editor Toolbar", nullptr,
		ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
		ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);
	static std::unordered_map<std::string, std::array<char, 128>> levelFileNames;
	auto [entry, inserted] = levelFileNames.try_emplace(defaultLevelName);
	if (inserted) {
		strncpy_s(entry->second.data(), entry->second.size(), defaultLevelName, _TRUNCATE);
	}
	LevelEditorCommon::DrawToolbar(level, levelObjects, entry->second.data(), entry->second.size());
	ImGui::End();

	if (ShouldDrawDockableWindow("Game")) {
		const ImVec2 initialPosition(layout.leftPaneWidth, layout.topBarHeight);
		const ImVec2 initialSize(
			(std::max)(100.0f, editorIO.DisplaySize.x - layout.leftPaneWidth - layout.rightPaneWidth),
			(std::max)(100.0f, editorIO.DisplaySize.y - layout.topBarHeight - layout.bottomPaneHeight));
		ImGui::SetNextWindowPos(initialPosition, ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowSize(initialSize, ImGuiCond_FirstUseEver);
		ImGui::Begin("Game", nullptr,
			ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoBackground |
			ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
		TrackDockableWindow("Game");
		DrawMergedWindowTabs("Game");
		const ImVec2 contentMin = ImGui::GetCursorScreenPos();
		const ImVec2 windowPosition = ImGui::GetWindowPos();
		const ImVec2 contentRegionMax = ImGui::GetWindowContentRegionMax();
		const ImVec2 contentMax(windowPosition.x + contentRegionMax.x, windowPosition.y + contentRegionMax.y);
		gameViewPosition = { contentMin.x, contentMin.y };
		gameViewSize = {
			(std::max)(1.0f, contentMax.x - contentMin.x),
			(std::max)(1.0f, contentMax.y - contentMin.y)
		};
		PostEffect::GetInstance()->SetOutputViewport(gameViewPosition.x, gameViewPosition.y,
			gameViewSize.x, gameViewSize.y);
		isGameViewHovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows);
		ImGui::GetWindowDrawList()->AddRect(contentMin, contentMax, IM_COL32(115, 160, 210, 210));
		ImGui::End();
	} else {
		PostEffect::GetInstance()->SetOutputViewport(0.0f, 0.0f, 1.0f, 1.0f);
		isGameViewHovered = false;
	}

	layout.gameWindowPosition = gameViewPosition;
	layout.gameWindowSize = gameViewSize;
	Input::GetInstance()->SetGameViewport(gameViewPosition, gameViewSize);
	return layout;
}

void ImGuiFunction::TrackDockableWindow(const char* windowName) {
	EnsureDockLayoutLoaded();
	const ImVec2 windowPosition = ImGui::GetWindowPos();
	const ImVec2 windowSize = ImGui::GetWindowSize();
	auto windowInfo = std::find_if(dockWindowInfos.begin(), dockWindowInfos.end(), [windowName](const DockWindowInfo& info) {
		return info.name == windowName;
		});
	if (windowInfo == dockWindowInfos.end()) {
		dockWindowInfos.push_back({ windowName, { windowPosition.x, windowPosition.y }, { windowSize.x, windowSize.y } });
	} else {
		windowInfo->position = { windowPosition.x, windowPosition.y };
		windowInfo->size = { windowSize.x, windowSize.y };
	}

	if (!dockDragWindow.empty() || !ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows)) {
		return;
	}

	// タイトルバーからドラッグを始めた時だけガイドを出す。通常のボタン操作とは干渉しない。
	const ImVec2 mousePosition = ImGui::GetMousePos();
	const float titleBarHeight = ImGui::GetFrameHeight();
	const bool isMouseOnTitleBar =
		mousePosition.x >= windowPosition.x && mousePosition.x < windowPosition.x + windowSize.x &&
		mousePosition.y >= windowPosition.y && mousePosition.y < windowPosition.y + titleBarHeight;
	if (isMouseOnTitleBar && ImGui::IsMouseClicked(0)) {
		dockDragWindow = windowName;
		dockGuideTarget = DockGuideTarget::None;
		isDockGuideVisible = false;
	}

	// ドラッグ操作に加え、タイトルバーの右クリックからも結合先を明示して選べる。
	// 画面が狭くて中央ガイドへドロップしにくい場合にも確実にタブ結合できる。
	ImGui::PushID(windowName);
	if (isMouseOnTitleBar && ImGui::IsMouseClicked(1)) {
		ImGui::OpenPopup("##WindowMergeMenu");
	}
	if (ImGui::BeginPopup("##WindowMergeMenu")) {
		ImGui::Text("Merge '%s' with:", windowName);
		ImGui::Separator();
		for (const DockWindowInfo& info : dockWindowInfos) {
			if (info.name == windowName || !ShouldDrawDockableWindow(info.name.c_str())) {
				continue;
			}
			if (ImGui::MenuItem(info.name.c_str())) {
				MergeDockableWindows(info.name.c_str(), windowName);
			}
		}
		ImGui::EndPopup();
	}
	ImGui::PopID();
}

bool ImGuiFunction::ShouldDrawDockableWindow(const char* windowName)  {
	EnsureDockLayoutLoaded();
	if (mergedWindowTabs.empty()) {
		return true;
	}
	const bool isMergedWindow = std::find(mergedWindowTabs.begin(), mergedWindowTabs.end(), windowName) != mergedWindowTabs.end();
	return !isMergedWindow || activeMergedWindow == windowName;
}

void ImGuiFunction::DrawMergedWindowTabs(const char* windowName) {
	EnsureDockLayoutLoaded();
	if (mergedWindowTabs.size() < 2 ||
		std::find(mergedWindowTabs.begin(), mergedWindowTabs.end(), windowName) == mergedWindowTabs.end()) {
		return;
	}

	// 親ウィンドウがフレームごとに切り替わっても確実に動作する、明示的なタブボタン。
	// BeginTabBar の内部選択状態へ依存せず、activeMergedWindow を直接更新する。
	ImGui::TextUnformatted("Tabs:");
	ImGui::SameLine();
	for (size_t i = 0; i < mergedWindowTabs.size(); ++i) {
		const std::string& tabName = mergedWindowTabs[i];
		const bool isSelected = activeMergedWindow == tabName;
		ImGui::PushID(tabName.c_str());
		if (isSelected) {
			ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.42f, 0.72f, 1.0f));
		}
		if (ImGui::Button(tabName.c_str())) {
			activeMergedWindow = tabName;
			SaveDockLayout();
		}
		if (mergedTabDragWindow.empty() && ImGui::IsItemActive() && ImGui::IsMouseDragging(0, 4.0f)) {
			const ImVec2 mousePosition = ImGui::GetMousePos();
			const ImVec2 itemMin = ImGui::GetItemRectMin();
			const ImVec2 sourcePosition = ImGui::GetWindowPos();
			const ImVec2 sourceSize = ImGui::GetWindowSize();
			mergedTabDragWindow = tabName;
			mergedTabDragOffset = { mousePosition.x - itemMin.x, mousePosition.y - itemMin.y };
			mergedTabDragSourcePosition = { sourcePosition.x, sourcePosition.y };
			mergedTabDragSourceSize = { sourceSize.x, sourceSize.y };
		}
		if (isSelected) {
			ImGui::PopStyleColor();
		}
		ImGui::PopID();
		if (i + 1 < mergedWindowTabs.size()) {
			ImGui::SameLine();
		}
	}
	ImGui::Separator();
}

void ImGuiFunction::DetachMergedWindow(const std::string& windowName, const Vector2& position, const Vector2& size) {
	const auto tab = std::find(mergedWindowTabs.begin(), mergedWindowTabs.end(), windowName);
	if (tab == mergedWindowTabs.end()) {
		return;
	}

	mergedWindowTabs.erase(tab);
	if (mergedWindowTabs.size() < 2) {
		mergedWindowTabs.clear();
		activeMergedWindow.clear();
	} else if (activeMergedWindow == windowName) {
		activeMergedWindow = mergedWindowTabs.front();
	}

	const ImVec2 displaySize = ImGui::GetIO().DisplaySize;
	const float maxX = (std::max)(0.0f, displaySize.x - size.x);
	const float maxY = (std::max)(0.0f, displaySize.y - size.y);
	const ImVec2 detachedPosition(
		(std::clamp)(position.x, 0.0f, maxX),
		(std::clamp)(position.y, 0.0f, maxY));
	ImGui::SetWindowPos(windowName.c_str(), detachedPosition, ImGuiCond_Always);
	ImGui::SetWindowSize(windowName.c_str(), ImVec2(size.x, size.y), ImGuiCond_Always);
	SaveDockLayout();
}

void ImGuiFunction::MergeDockableWindows(const char* targetWindow, const char* sourceWindow) {
	EnsureDockLayoutLoaded();
	if (std::string(targetWindow) == sourceWindow) {
		return;
	}
	const auto addTab = [this](const char* windowName) {
		if (std::find(mergedWindowTabs.begin(), mergedWindowTabs.end(), windowName) == mergedWindowTabs.end()) {
			mergedWindowTabs.push_back(windowName);
		}
		};
	addTab(targetWindow);
	addTab(sourceWindow);
	activeMergedWindow = targetWindow;

	const auto targetInfo = std::find_if(dockWindowInfos.begin(), dockWindowInfos.end(), [targetWindow](const DockWindowInfo& info) {
		return info.name == targetWindow;
		});
	if (targetInfo != dockWindowInfos.end()) {
		ImGui::SetWindowPos(sourceWindow, ImVec2(targetInfo->position.x, targetInfo->position.y), ImGuiCond_Always);
		ImGui::SetWindowSize(sourceWindow, ImVec2(targetInfo->size.x, targetInfo->size.y), ImGuiCond_Always);
	}
	SaveDockLayout();
}

void ImGuiFunction::UpdateDockingGuide() {
	if (!mergedTabDragWindow.empty() && !ImGui::IsMouseDown(0)) {
		if (ImGui::IsMouseReleased(0)) {
			const ImVec2 mousePosition = ImGui::GetMousePos();
			const bool droppedOutsideSource =
				mousePosition.x < mergedTabDragSourcePosition.x ||
				mousePosition.x >= mergedTabDragSourcePosition.x + mergedTabDragSourceSize.x ||
				mousePosition.y < mergedTabDragSourcePosition.y ||
				mousePosition.y >= mergedTabDragSourcePosition.y + mergedTabDragSourceSize.y;
			if (droppedOutsideSource) {
				DetachMergedWindow(mergedTabDragWindow,
					{ mousePosition.x - mergedTabDragOffset.x, mousePosition.y - mergedTabDragOffset.y },
					mergedTabDragSourceSize);
			}
		}
		mergedTabDragWindow.clear();
	}

	if (dockDragWindow.empty()) {
		return;
	}

	if (!ImGui::IsMouseDown(0)) {
		if (ImGui::IsMouseReleased(0) && isDockGuideVisible && dockGuideTarget != DockGuideTarget::None) {
			if (dockGuideTarget == DockGuideTarget::Center && !dockMergeTarget.empty()) {
				MergeDockableWindows(dockMergeTarget.c_str(), dockDragWindow.c_str());
			} else {
				SnapWindowToDockTarget(dockDragWindow.c_str(), dockGuideTarget);
			}
		}
		dockDragWindow.clear();
		dockGuideTarget = DockGuideTarget::None;
		dockMergeTarget.clear();
		isDockGuideVisible = false;
		return;
	}

	if (!ImGui::IsMouseDragging(0, 4.0f)) {
		return;
	}

	isDockGuideVisible = true;
	const ImVec2 displaySize = ImGui::GetIO().DisplaySize;
	const ImVec2 mousePosition = ImGui::GetMousePos();
	dockMergeTarget.clear();
	ImVec2 center(displaySize.x * 0.5f, displaySize.y * 0.5f);
	for (auto it = dockWindowInfos.rbegin(); it != dockWindowInfos.rend(); ++it) {
		if (it->name == dockDragWindow || !ShouldDrawDockableWindow(it->name.c_str())) {
			continue;
		}
		const bool isMouseOverWindow =
			mousePosition.x >= it->position.x && mousePosition.x < it->position.x + it->size.x &&
			mousePosition.y >= it->position.y && mousePosition.y < it->position.y + it->size.y;
		if (isMouseOverWindow) {
			dockMergeTarget = it->name;
			center = ImVec2(it->position.x + it->size.x * 0.5f, it->position.y + it->size.y * 0.5f);
			break;
		}
	}
	const float guideSize = 38.0f;
	const float guideOffset = 48.0f;
	const ImVec2 guidePositions[] = {
		ImVec2(center.x - guideOffset, center.y),
		ImVec2(center.x + guideOffset, center.y),
		ImVec2(center.x, center.y - guideOffset),
		ImVec2(center.x, center.y + guideOffset),
		center,
	};
	const DockGuideTarget guideTargets[] = {
		DockGuideTarget::Left,
		DockGuideTarget::Right,
		DockGuideTarget::Top,
		DockGuideTarget::Bottom,
		DockGuideTarget::Center,
	};

	dockGuideTarget = DockGuideTarget::None;
	constexpr size_t guideCount = sizeof(guidePositions) / sizeof(guidePositions[0]);
	for (size_t i = 0; i < guideCount; ++i) {
		const ImVec2 min(guidePositions[i].x - guideSize * 0.5f, guidePositions[i].y - guideSize * 0.5f);
		const ImVec2 rectMax(guidePositions[i].x + guideSize * 0.5f, guidePositions[i].y + guideSize * 0.5f);
		if (mousePosition.x >= min.x && mousePosition.x <= rectMax.x && mousePosition.y >= min.y && mousePosition.y <= rectMax.y) {
			dockGuideTarget = guideTargets[i];
			break;
		}
	}

	ImDrawList* drawList = ImGui::GetForegroundDrawList();
	drawList->AddRectFilled(ImVec2(center.x - 76.0f, center.y - 76.0f), ImVec2(center.x + 76.0f, center.y + 76.0f), IM_COL32(15, 23, 34, 215), 6.0f);
	drawList->AddRect(ImVec2(center.x - 76.0f, center.y - 76.0f), ImVec2(center.x + 76.0f, center.y + 76.0f), IM_COL32(105, 145, 185, 230), 6.0f, 0, 1.5f);

	for (size_t i = 0; i < guideCount; ++i) {
		const ImVec2 iconCenter = guidePositions[i];
		const ImVec2 min(iconCenter.x - guideSize * 0.5f, iconCenter.y - guideSize * 0.5f);
		const ImVec2 rectMax(iconCenter.x + guideSize * 0.5f, iconCenter.y + guideSize * 0.5f);
		const bool isHovered = dockGuideTarget == guideTargets[i];
		const ImU32 fillColor = isHovered ? IM_COL32(58, 142, 223, 245) : IM_COL32(37, 57, 77, 235);
		drawList->AddRectFilled(min, rectMax, fillColor, 3.0f);
		drawList->AddRect(min, rectMax, IM_COL32(165, 205, 240, 245), 3.0f);

		const ImU32 iconColor = IM_COL32(230, 242, 255, 255);
		const float arrow = 9.0f;
		switch (guideTargets[i]) {
		case DockGuideTarget::Left:
		drawList->AddTriangleFilled(ImVec2(iconCenter.x - arrow, iconCenter.y), ImVec2(iconCenter.x + arrow, iconCenter.y - arrow), ImVec2(iconCenter.x + arrow, iconCenter.y + arrow), iconColor);
		break;
		case DockGuideTarget::Right:
		drawList->AddTriangleFilled(ImVec2(iconCenter.x + arrow, iconCenter.y), ImVec2(iconCenter.x - arrow, iconCenter.y - arrow), ImVec2(iconCenter.x - arrow, iconCenter.y + arrow), iconColor);
		break;
		case DockGuideTarget::Top:
		drawList->AddTriangleFilled(ImVec2(iconCenter.x, iconCenter.y - arrow), ImVec2(iconCenter.x - arrow, iconCenter.y + arrow), ImVec2(iconCenter.x + arrow, iconCenter.y + arrow), iconColor);
		break;
		case DockGuideTarget::Bottom:
		drawList->AddTriangleFilled(ImVec2(iconCenter.x, iconCenter.y + arrow), ImVec2(iconCenter.x - arrow, iconCenter.y - arrow), ImVec2(iconCenter.x + arrow, iconCenter.y - arrow), iconColor);
		break;
		case DockGuideTarget::Center:
		drawList->AddRect(ImVec2(iconCenter.x - 10.0f, iconCenter.y - 10.0f), ImVec2(iconCenter.x + 10.0f, iconCenter.y + 10.0f), iconColor, 1.0f, 0, 2.0f);
		break;
		default:
		break;
		}
	}
}

void ImGuiFunction::SnapWindowToDockTarget(const char* windowName, DockGuideTarget target) {
	const ImVec2 displaySize = ImGui::GetIO().DisplaySize;
	const float topBarHeight = 30.0f;
	const float usableHeight = (std::max)(120.0f, displaySize.y - topBarHeight);
	const float sideWidth = (std::max)(260.0f, displaySize.x * 0.22f);
	const float centerWidth = (std::max)(320.0f, displaySize.x - sideWidth * 2.0f);
	const float centerHeight = (std::max)(220.0f, usableHeight * 0.70f);
	ImVec2 position;
	ImVec2 size;

	switch (target) {
	case DockGuideTarget::Left:
	position = ImVec2(0.0f, topBarHeight);
	size = ImVec2(sideWidth, usableHeight);
	break;
	case DockGuideTarget::Right:
	position = ImVec2(displaySize.x - sideWidth, topBarHeight);
	size = ImVec2(sideWidth, usableHeight);
	break;
	case DockGuideTarget::Top:
	position = ImVec2(sideWidth, topBarHeight);
	size = ImVec2(centerWidth, usableHeight * 0.30f);
	break;
	case DockGuideTarget::Bottom:
	position = ImVec2(sideWidth, topBarHeight + usableHeight * 0.70f);
	size = ImVec2(centerWidth, usableHeight * 0.30f);
	break;
	case DockGuideTarget::Center:
	position = ImVec2(sideWidth, topBarHeight);
	size = ImVec2(centerWidth, centerHeight);
	break;
	default:
	return;
	}

	ImGui::SetWindowPos(windowName, position, ImGuiCond_Always);
	ImGui::SetWindowSize(windowName, size, ImGuiCond_Always);
}

void ImGuiFunction::GizmoUpdate(
	Level& level,
	std::vector<std::unique_ptr<GameObject>>& levelObjects,
	std::vector<std::unique_ptr<GameObject>>& spawnerPreviewObjects,
	std::vector<std::unique_ptr<GameObject>>& pathPreviewObjects,
	bool showEditorControls
) {
	auto input = Input::GetInstance();
	const ImGuiIO& editorIO = ImGui::GetIO();
	const ImVec2 gameWindowPosition(gameViewPosition.x, gameViewPosition.y);
	const ImVec2 gameWindowSize(gameViewSize.x, gameViewSize.y);

	// 操作モードの切り替えラジオボタン
	if (showEditorControls) {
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
		auto* camera = CameraManager::GetInstance()->GetActiveCamera();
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
				float radius = (std::max)({ transformComp->GetScale().x, transformComp->GetScale().y, transformComp->GetScale().z }) * baseModelSize;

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
			auto* camera = CameraManager::GetInstance()->GetActiveCamera();
			Matrix4x4 viewMat = isSpriteObject ? MakeIdentity4x4() : camera->GetViewMatrix();
			Matrix4x4 projMat = isSpriteObject ? MakeOrthographicMatrix(0.0f, 0.0f, 1920.0f, 1080.0f, 0.0f, 100.0f) : camera->GetProjectionMatrix();
			Matrix4x4 worldMat = isSpriteObject
				? MakeAffineMatrix(Vector3{ rectTransform->GetScale().x, rectTransform->GetScale().y, 1.0f }, Vector3{ 0.0f, 0.0f, rectTransform->GetRotation() }, Vector3{ rectTransform->GetPosition().x, rectTransform->GetPosition().y, 0.0f })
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
								level.GetLevelData()->objects[index].textMeshOffsets = textRenderer->GetMeshOffsets();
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
							transformComp->GetRotate().y + rotation[1] * (3.14159265f / 180.0f) ,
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

		if (selectedIndex != -1 && selectedIndex < level.GetLevelData()->objects.size()) {
			auto& currentObjData = level.GetLevelData()->objects[selectedIndex];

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
						spawnerTransform->GetTranslate().y + currentObjData.spawnDataList[i].offset.y,
						spawnerTransform->GetTranslate().z + currentObjData.spawnDataList[i].offset.z
						});

					// 回転・スケールはスポナーに合わせる（または固定値）
					previewTransform->SetRotate(spawnerTransform->GetRotate());
					previewTransform->SetScale({ 1.0f, 1.0f, 1.0f });

					// (応用) 敵の type に応じて表示モデルを切り替えることも可能です			
					auto renderer = spawnerPreviewObjects[i]->GetComponent<ModelRendererComponent>();

					if (currentObjData.spawnDataList[i].type == "FighterJet")
						renderer->SetModel("F-16A_FightingFalcon.dat.obj");
					if (currentObjData.spawnDataList[i].type == "MachineGun")
						renderer->SetModel("cube.gltf");
					if (currentObjData.spawnDataList[i].type == "Tank")
						renderer->SetModel("cube.gltf");
					if (currentObjData.spawnDataList[i].type == "MissileEnemy")
						renderer->SetModel("cube.gltf");
					if (currentObjData.spawnDataList[i].type == "BOSS")
						renderer->SetModel("F-16A_FightingFalcon.dat.obj");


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

void ImGuiFunction::RailPresets(
	Level& level,
	std::vector<std::unique_ptr<GameObject>>& levelObjects, 
	RailCamera& railCamera, 
	std::string activeRailGroupName,
	bool& isDebugCamera
) {
	if (ImGuiFunction::GetInstance()->ShouldDrawDockableWindow("Rail Presets")) {
		ImGui::Begin("Rail Presets");
		ImGuiFunction::GetInstance()->TrackDockableWindow("Rail Presets");
		ImGuiFunction::GetInstance()->DrawMergedWindowTabs("Rail Presets");

		static char newPresetName[128] = "";
		ImGui::InputTextWithHint("##NewPreset", "Preset Name", newPresetName, IM_ARRAYSIZE(newPresetName));
		ImGui::SameLine();
		if (ImGui::Button("Save Active Group as Preset") && newPresetName[0] != '\0') {
			CreateRailPresetFromGroup(level, levelObjects,activeRailGroupName, newPresetName);
			newPresetName[0] = '\0';
			level.SaveRailPresetsJson();
		}

		if (ImGui::Button("Reload Presets")) {
			level.LoadRailPresetsJson();
		}

		ImGui::Separator();
		ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.4f, 1.0f), "Track Editor");
		RailCameraGroupData& speedSettings = GetOrCreateRailCameraGroup(*level.GetLevelData(), activeRailGroupName);
		if (ImGui::DragFloat("Rail Speed", &speedSettings.railSpeed, 0.1f, 0.0f, 1000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp)) {
			railCamera.SetRailSpeed(speedSettings.railSpeed);
		}

		if (!activeRailGroupName.empty()) {
			RailCameraGroupData& activeGroupSettings = GetOrCreateRailCameraGroup(*level.GetLevelData(), activeRailGroupName);
			bool sequenceChanged = false;

			ImGui::Text("Sequence for [%s]", activeRailGroupName.c_str());
			ImGui::Indent();

			// プリセットごとの開始ポイントのインデックスを追跡する変数
			int currentPointIndex = 0;
			std::vector<size_t> railPointIndices;
			for (size_t index = 0; index < levelObjects.size() && index < level.GetLevelData()->objects.size(); ++index) {
				if (level.GetLevelData()->objects[index].groupName == activeRailGroupName &&
					levelObjects[index]->GetComponent<RailPointComponent>()) {
					railPointIndices.push_back(index);
				}
			}

			// 配置済みプリセットのリスト表示・置き換え・並び替え
			for (size_t i = 0; i < activeGroupSettings.presetSequence.size(); ++i) {
				ImGui::PushID(static_cast<int>(i));

				auto& item = activeGroupSettings.presetSequence[i];

				// コンボボックスで別のプリセットに置き換え
				ImGui::SetNextItemWidth(150.0f);
				if (ImGui::BeginCombo("##ChangePreset", item.presetName.c_str())) {
					for (const auto& preset : level.GetRailPresets()) {
						bool isSelected = (item.presetName == preset.presetName);
						if (ImGui::Selectable(preset.presetName.c_str(), isSelected)) {
							item.presetName = preset.presetName;
							sequenceChanged = true;
						}
						if (isSelected) ImGui::SetItemDefaultFocus();
					}
					ImGui::EndCombo();
				}

				constexpr float rad2deg = 180.0f / 3.14159265f;
				constexpr float deg2rad = 3.14159265f / 180.0f;
				const bool hasStartPoint = currentPointIndex < static_cast<int>(railPointIndices.size());
				Vector3 startRotation = {};
				if (hasStartPoint) {
					startRotation = levelObjects[railPointIndices[currentPointIndex]]->GetTransformComponent()->GetRotate();
				}
				Vector3 rotationDegrees = { startRotation.x * rad2deg, startRotation.y * rad2deg, startRotation.z * rad2deg };
				bool rotationChanged = false;
				ImGui::BeginDisabled(!hasStartPoint);
				ImGui::SameLine();
				ImGui::SetNextItemWidth(80.0f);
				rotationChanged |= ImGui::DragFloat("X", &rotationDegrees.x, 1.0f, -360.0f, 360.0f, "%.0f deg");

				// Y軸回転（Yaw: 左右）の調整
				ImGui::SameLine();
				ImGui::SetNextItemWidth(80.0f);
				rotationChanged |= ImGui::DragFloat("Y", &rotationDegrees.y, 1.0f, -360.0f, 360.0f, "%.0f deg");

				// Z軸回転（Roll: 傾き）の調整
				ImGui::SameLine();
				ImGui::SetNextItemWidth(80.0f);
				rotationChanged |= ImGui::DragFloat("Z", &rotationDegrees.z, 1.0f, -360.0f, 360.0f, "%.0f deg");
				ImGui::EndDisabled();
				if (rotationChanged) {
					if (i == 0) {
						const Vector3 rotation = { rotationDegrees.x * deg2rad, rotationDegrees.y * deg2rad, rotationDegrees.z * deg2rad };
						levelObjects[railPointIndices[0]]->GetTransformComponent()->SetRotate(rotation);
						level.GetLevelData()->objects[railPointIndices[0]].transform.rotate = rotation;
						item.localRotate = { 0.0f, 0.0f, 0.0f };
					} else {
						item.localRotate.x += rotationDegrees.x - startRotation.x * rad2deg;
						item.localRotate.y += rotationDegrees.y - startRotation.y * rad2deg;
						item.localRotate.z += rotationDegrees.z - startRotation.z * rad2deg;
					}
					sequenceChanged = true;
				}

				// ここから再生するボタン
				ImGui::SameLine();
				if (ImGui::Button("Play")) {
					// 現在のインデックスから再生スタート
					railCamera.StartRail(static_cast<float>(currentPointIndex));
				}

				ImGui::SameLine();
				if (ImGui::Button("Up") && i > 0) {
					std::swap(activeGroupSettings.presetSequence[i], activeGroupSettings.presetSequence[i - 1]);
					sequenceChanged = true;
				}
				ImGui::SameLine();
				if (ImGui::Button("Down") && i < activeGroupSettings.presetSequence.size() - 1) {
					std::swap(activeGroupSettings.presetSequence[i], activeGroupSettings.presetSequence[i + 1]);
					sequenceChanged = true;
				}
				ImGui::SameLine();
				if (ImGui::Button("Delete")) {
					activeGroupSettings.presetSequence.erase(activeGroupSettings.presetSequence.begin() + i);
					ImGui::PopID();
					sequenceChanged = true;
					break;
				}

				// 次のプリセットの開始インデックスを計算
				const RailPresetData* targetPreset = nullptr;
				for (const auto& p : level.GetRailPresets()) {
					if (p.presetName == item.presetName) {
						targetPreset = &p;
						break;
					}
				}
				if (targetPreset && !targetPreset->localTransforms.empty()) {
					currentPointIndex += (static_cast<int>(targetPreset->localTransforms.size()) - 1);
				}

				ImGui::PopID();

				if (sequenceChanged) break; // リスト操作後は安全のためループを抜ける
			}
			ImGui::Unindent();

			ImGui::Spacing();
			ImGui::Text("Append Preset:");
			ImGui::BeginDisabled(railPointIndices.empty());
			for (const auto& preset : level.GetRailPresets()) {
				if (ImGui::Button(("+ " + preset.presetName).c_str()) && !sequenceChanged) {
					// 文字列の代わりに TrackSequenceItem を作成して追加する
					TrackSequenceItem newItem;
					newItem.presetName = preset.presetName;
					newItem.localRotate = { 0.0f, 0.0f, 0.0f };

					activeGroupSettings.presetSequence.push_back(newItem);
					// 既存の区間を再生成せず、終点から新しい区間だけを追加する。
					AppendRailPreset(level,levelObjects,preset,activeRailGroupName);
					railCamera.StopRail();
				}
				ImGui::SameLine();
			}
			ImGui::EndDisabled();
			ImGui::NewLine();

			// シーケンスに変更があった場合、自動的にレールを再構築する
			if (sequenceChanged) {
				RebuildRailGroupFromSequence(level, levelObjects,activeRailGroupName);
				railCamera.StopRail(); // 再構築されたのでプレビューを停止
			}

			ImGui::Spacing();
			ImGui::Separator();
			ImGui::Text("Preview Controls");

			// 再生ボタン
			if (ImGui::Button("Play Rail Camera")) {
				if (!activeRailGroupName.empty()) {
					// 1. アクティブなグループのポイントデータを収集する
					std::vector<ObjectData*> groupPoints;
					for (auto& objData : level.GetLevelData()->objects) {
						if (objData.groupName == activeRailGroupName &&
							std::find(objData.components.begin(), objData.components.end(), "RailPoint") != objData.components.end()) {
							groupPoints.push_back(&objData);
						}
					}

					// 2. Catmull-Rom 補間には最低4点必要なためチェック
					if (groupPoints.size() >= 4) {
						// 既存のカメラポイントをリセット
						railCamera.ClearPoints();

						// 収集したポイントの座標と回転をカメラにセット
						for (auto* p : groupPoints) {
							railCamera.AddPoint(p->transform.translate, p->transform.rotate);
						}

						// 再生開始
						railCamera.StartRail();
					} else {
						// ポイントが4つ未満の場合は警告を出す
						OutputDebugStringA("RailCamera requires at least 4 points to start!\n");
					}
				}
			}

			ImGui::SameLine();

			// 停止ボタン
			if (ImGui::Button("Stop")) {
				railCamera.StopRail();
				isDebugCamera = true;
			}

		} else {
			ImGui::TextDisabled("Select an active Rail Camera Group to use Track Editor.");
		}
		ImGui::End();
	}
}

void ImGuiFunction::Hierarchy(
	Level& level,
	std::vector<std::unique_ptr<GameObject>>& levelObjects,
	RailCamera& railCamera,
	std::string activeRailGroupName,
	GameObject*& cameraObject
) {
	if (ImGuiFunction::GetInstance()->ShouldDrawDockableWindow("Hierarchy")) {
		ImGui::SetNextWindowPos(ImVec2(0.0f, layout.topBarHeight), ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowSize(ImVec2(layout.leftPaneWidth, layout.hierarchyHeight), ImGuiCond_FirstUseEver);
		ImGui::Begin("Hierarchy");
		ImGuiFunction::GetInstance()->TrackDockableWindow("Hierarchy");
		ImGuiFunction::GetInstance()->DrawMergedWindowTabs("Hierarchy");
		LevelEditorCommon::DrawObjectTemplates(level, levelObjects, selectedObject, railCamera);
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
			level.GetLevelData()->objects.push_back(emptyData);
		}
		ImGui::SameLine();
		static char newGroupName[128]{};
		ImGui::SetNextItemWidth(160.0f);
		ImGui::InputTextWithHint("##NewGroup", "New group name", newGroupName, IM_ARRAYSIZE(newGroupName));
		ImGui::SameLine();
		if (ImGui::Button("Create Group") && newGroupName[0] != '\0') {
			const std::string groupName = newGroupName;
			auto& groups = level.GetLevelData()->groups;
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
				!object->GetComponent<SoundComponent>() &&
				!object->GetComponent<SpriteRendererComponent>() &&
				!object->GetComponent<TextRendererComponent>() &&
				!object->GetComponent<RailPointComponent>() &&
				!object->GetComponent<EnemySpawnerComponent>() &&
				!object->GetComponent<Player>() &&
				!object->GetComponent<Enemy>();
			const char* icon = object->GetComponent<Player>() ? "[P]" : (isEmpty ? "[E]" : "[O]");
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
			const bool isPlayerObject = object->GetComponent<Player>() != nullptr;
			// 右クリックでオブジェクト操作メニューを開く。
			if (ImGui::BeginPopupContextItem()) {
				if (ImGui::MenuItem("Duplicate Object", nullptr, false, !isPlayerObject)) {
					objectToDuplicate = static_cast<int>(index);
				}
				if (ImGui::MenuItem("Delete Object", nullptr, false, !isPlayerObject)) {
					objectToDelete = static_cast<int>(index);
				}
				if (isPlayerObject) ImGui::TextDisabled("The active player cannot be duplicated or deleted here.");
				ImGui::EndPopup();
			}
			};
		for (const std::string& groupName : level.GetLevelData()->groups) {
			const bool groupOpen = ImGui::TreeNodeEx(
				groupName.c_str(), ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth);
			if (ImGui::BeginDragDropTarget()) {
				if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("DND_OBJECT_TO_GROUP")) {
					const size_t index = *static_cast<const size_t*>(payload->Data);
					if (index < level.GetLevelData()->objects.size()) {
						level.GetLevelData()->objects[index].groupName = groupName;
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
				const bool isActiveRailGroup = activeRailGroupName == groupName;
				if (ImGui::Button(isActiveRailGroup ? "Active Rail Camera" : "Use as Rail Camera")) {
					activeRailGroupName = groupName;
					level.GetLevelData()->activeRailCameraGroup = groupName;
					railCamera.StopRail();
				}
				if (isActiveRailGroup) {
					RailCameraGroupData& railSettings = GetOrCreateRailCameraGroup(*level.GetLevelData(), groupName);
					int directionMode = static_cast<int>(railSettings.directionMode);
					const char* directionModes[] = { "Follow Path", "Look At Target", "Use Point Rotation" };
					if (ImGui::Combo("Camera Direction", &directionMode, directionModes, IM_ARRAYSIZE(directionModes))) {
						railSettings.directionMode = static_cast<RailCameraDirectionMode>(directionMode);
					}
					ImGui::Checkbox("Enable Enemy Spawning", &railSettings.enableEnemySpawning);
					if (railSettings.directionMode == RailCameraDirectionMode::LookAtTarget) {
						ImGui::DragFloat3("Look At Target", &railSettings.targetPosition.x, 0.1f);
						const char* targetPreview = railSettings.targetObjectName.empty()
							? "<Fixed Position>" : railSettings.targetObjectName.c_str();
						if (ImGui::BeginCombo("Look At Object", targetPreview)) {
							if (ImGui::Selectable("<Fixed Position>", railSettings.targetObjectName.empty())) {
								railSettings.targetObjectName.clear();
							}
							for (size_t targetIndex = 0; targetIndex < level.GetLevelData()->objects.size(); ++targetIndex) {
								const std::string& targetName = level.GetLevelData()->objects[targetIndex].name;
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
					if (level.GetLevelData()->objects[index].groupName == groupName) {
						drawHierarchyObject(index);
					}
				}
				ImGui::TreePop();
			}
		}
		if (ImGui::TreeNodeEx("Ungrouped", ImGuiTreeNodeFlags_DefaultOpen)) {
			ImGui::PushID("UngroupedRailCamera");
			const bool isActiveRailGroup = activeRailGroupName.empty();
			if (ImGui::Button(isActiveRailGroup ? "Active Rail Camera" : "Use as Rail Camera")) {
				activeRailGroupName.clear();
				level.GetLevelData()->activeRailCameraGroup.clear();
				railCamera.StopRail();
			}
			if (isActiveRailGroup) {
				RailCameraGroupData& railSettings = GetOrCreateRailCameraGroup(*level.GetLevelData(), "");
				int directionMode = static_cast<int>(railSettings.directionMode);
				const char* directionModes[] = { "Follow Path", "Look At Target", "Use Point Rotation" };
				if (ImGui::Combo("Camera Direction", &directionMode, directionModes, IM_ARRAYSIZE(directionModes))) {
					railSettings.directionMode = static_cast<RailCameraDirectionMode>(directionMode);
				}
				ImGui::Checkbox("Enable Enemy Spawning", &railSettings.enableEnemySpawning);
				if (railSettings.directionMode == RailCameraDirectionMode::LookAtTarget) {
					ImGui::DragFloat3("Look At Target", &railSettings.targetPosition.x, 0.1f);
					const char* targetPreview = railSettings.targetObjectName.empty()
						? "<Fixed Position>" : railSettings.targetObjectName.c_str();
					if (ImGui::BeginCombo("Look At Object", targetPreview)) {
						if (ImGui::Selectable("<Fixed Position>", railSettings.targetObjectName.empty())) {
							railSettings.targetObjectName.clear();
						}
						for (size_t targetIndex = 0; targetIndex < level.GetLevelData()->objects.size(); ++targetIndex) {
							const std::string& targetName = level.GetLevelData()->objects[targetIndex].name;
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
				if (level.GetLevelData()->objects[index].groupName.empty()) {
					drawHierarchyObject(index);
				}
			}
			ImGui::TreePop();
		}
		if (reorderSource < levelObjects.size() && reorderTarget < levelObjects.size()) {
			LevelEditorCommon::MoveLevelObject(level, levelObjects, reorderSource, reorderTarget, reorderAfter);
		}
		if (!groupToDelete.empty()) {
			if (activeRailGroupName == groupToDelete) {
				activeRailGroupName.clear();
				level.GetLevelData()->activeRailCameraGroup.clear();
				railCamera.StopRail();
			}
			for (auto& objectData : level.GetLevelData()->objects) {
				if (objectData.groupName == groupToDelete) objectData.groupName.clear();
			}
			auto& groups = level.GetLevelData()->groups;
			groups.erase(std::remove(groups.begin(), groups.end(), groupToDelete), groups.end());
			auto& railGroups = level.GetLevelData()->railCameraGroups;
			railGroups.erase(std::remove_if(railGroups.begin(), railGroups.end(),
				[&groupToDelete](const RailCameraGroupData& group) { return group.groupName == groupToDelete; }), railGroups.end());
		}
		if (objectToDuplicate >= 0) {
			ObjectData copyData = level.GetLevelData()->objects[objectToDuplicate];
			const std::string sourceName = copyData.name;
			copyData.name = sourceName + " Copy";
			int suffix = 2;
			while (std::any_of(level.GetLevelData()->objects.begin(), level.GetLevelData()->objects.end(),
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
			if (sourceObject->GetComponent<SoundComponent>()) {
				copyObject->AddComponent<SoundComponent>(copyData.sound);
			}
			if (sourceObject->GetComponent<EnemySpawnerComponent>()) {
				auto* spawner = copyObject->AddComponent<EnemySpawnerComponent>();
				spawner->Configure(copyData.spawnDataList, copyData.spawnDistance, &railCamera);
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
			level.GetLevelData()->objects.push_back(std::move(copyData));
		}
		if (objectToDelete >= 0 && levelObjects[objectToDelete].get() == cameraObject) {
			OutputDebugStringA("The active camera Empty cannot be deleted.\n");
			objectToDelete = -1;
		}
		if (objectToDelete >= 0) {
			if (selectedObject == levelObjects[objectToDelete].get()) {
				selectedObject = nullptr;
			}
			levelObjects.erase(levelObjects.begin() + objectToDelete);
			level.GetLevelData()->objects.erase(level.GetLevelData()->objects.begin() + objectToDelete);
		}
		ImGui::End();
	}
}

void ImGuiFunction::Asset(Level& level,std::vector<std::unique_ptr<GameObject>>& levelObjects) {
	if (ImGuiFunction::GetInstance()->ShouldDrawDockableWindow("Asset Browser")) {
		ImGui::SetNextWindowPos(ImVec2(0.0f, layout.topBarHeight + layout.hierarchyHeight), ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowSize(ImVec2(layout.leftPaneWidth, (std::max)(100.0f, ImGui::GetIO().DisplaySize.y - layout.topBarHeight - layout.hierarchyHeight)), ImGuiCond_FirstUseEver);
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

		if (ImGui::CollapsingHeader("Sounds", ImGuiTreeNodeFlags_DefaultOpen)) {
			const auto& files = SoundFiles(ImGui::SmallButton("Refresh Sounds"));
			ImGui::TextDisabled("Resource/Sounds");
			ImGui::TextWrapped("Drag to the viewport or a Sound clip.");
			for (const auto& file : files) {
				ImGui::Selectable(file.c_str());
				if (ImGui::BeginDragDropSource()) {
					ImGui::SetDragDropPayload("DND_SOUND_FILE", file.c_str(), file.size() + 1);
					ImGui::TextUnformatted(file.c_str());
					ImGui::EndDragDropSource();
				}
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

		ImGui::End();
	}
	LevelEditorCommon::DrawCityGenerator(level, levelObjects, selectedObject);
	// ★ ドラッグ操作中（マウスで何かを掴んでいる時）だけドロップ処理を有効化する
	if (ImGui::GetDragDropPayload() != nullptr) {

		const ImVec2 gameViewWindowPosition(layout.gameWindowPosition.x, layout.gameWindowPosition.y);
		const ImVec2 gameViewWindowSize(layout.gameWindowSize.x, layout.gameWindowSize.y);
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
				auto* camera = CameraManager::GetInstance()->GetActiveCamera();
				auto transformComp = newObject->AddComponent<TransformComponent>();
				Vector3 spawnPos = camera->GetTranslate();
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

				level.GetLevelData()->objects.push_back(newObjectData);

				OutputDebugStringA(("★★★ Spawned: " + droppedFileName + "\n").c_str());
			}
			if (const auto* payload = ImGui::AcceptDragDropPayload("DND_SOUND_FILE")) {
				ObjectData data{};
				data.type = "EMPTY";
				data.sound.file = static_cast<const char*>(payload->Data);
				data.name = "Sound_" + std::to_string(levelObjects.size() + 1);
				data.components = { "Sound" };
				auto object = std::make_unique<GameObject>(data.name);
				data.transform = object->GetTransformComponent()->GetTransform();
				object->AddComponent<SoundComponent>(data.sound);
				object->Initialize();
				selectedObject = object.get();
				levelObjects.push_back(std::move(object));
				level.GetLevelData()->objects.push_back(std::move(data));
			}
			ImGui::EndDragDropTarget();
		}

		ImGui::End();
	}
}

void ImGuiFunction::Inspector(
	Level& level,
	std::vector<std::unique_ptr<GameObject>>& levelObjects,
	RailCamera& railCamera,
	CameraComponent*& camera,
	GameObject*& cameraObject
) {
	if (ImGuiFunction::GetInstance()->ShouldDrawDockableWindow("Inspector")) {
		ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x - layout.rightPaneWidth, layout.topBarHeight), ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowSize(ImVec2(layout.rightPaneWidth, (std::max)(100.0f, ImGui::GetIO().DisplaySize.y - layout.topBarHeight)), ImGuiCond_FirstUseEver);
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
			if (selectedIndex != -1 && selectedIndex < level.GetLevelData()->objects.size()) {
				std::string objType = level.GetLevelData()->objects[selectedIndex].type;
				std::string objName = level.GetLevelData()->objects[selectedIndex].name;
				std::string objFile = level.GetLevelData()->objects[selectedIndex].file_name;

				char nameBuffer[256]{};
				strncpy_s(nameBuffer, selectedObject->GetName().c_str(), _TRUNCATE);
				if (ImGui::InputText("Name", nameBuffer, IM_ARRAYSIZE(nameBuffer))) {
					selectedObject->SetName(nameBuffer);
					level.GetLevelData()->objects[selectedIndex].name = nameBuffer;
				}

				bool isActive = selectedObject->IsActive();
				if (ImGui::Checkbox("Active", &isActive)) {
					selectedObject->SetActive(isActive);
					level.GetLevelData()->objects[selectedIndex].active = isActive;
				}

				ImGui::Text("Type: %s", objType.c_str());
				if (!objFile.empty()) {
					ImGui::Text("File: %s", objFile.c_str());
				}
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
					if (selectedIndex != -1) level.GetLevelData()->objects[selectedIndex].transform = transform;
				}
			}

			if (selectedIndex != -1 && selectedIndex < level.GetLevelData()->objects.size() &&
				ImGui::CollapsingHeader("Group", ImGuiTreeNodeFlags_DefaultOpen)) {
				auto& objectData = level.GetLevelData()->objects[selectedIndex];
				const char* groupPreview = objectData.groupName.empty() ? "<Ungrouped>" : objectData.groupName.c_str();
				if (ImGui::BeginCombo("Group", groupPreview)) {
					if (ImGui::Selectable("<Ungrouped>", objectData.groupName.empty())) {
						objectData.groupName.clear();
					}
					for (const std::string& groupName : level.GetLevelData()->groups) {
						if (ImGui::Selectable(groupName.c_str(), objectData.groupName == groupName)) {
							objectData.groupName = groupName;
						}
					}
					ImGui::EndCombo();
				}
				ImGui::TextDisabled("Groups organize the editor only; transforms are unchanged.");
			}

			if (auto* rectTransform = selectedObject->GetComponent<RectTransformComponent>()) {
				auto position = rectTransform->GetPosition();
				auto rotation = rectTransform->GetRotation();
				auto scale = rectTransform->GetScale();
				if (ImGui::CollapsingHeader("Rect Transform", ImGuiTreeNodeFlags_DefaultOpen)) {
					if (ImGui::DragFloat2("Position (px)", &position.x, 1.0f)) {
						rectTransform->SetPosition(position);
						if (selectedIndex != -1) level.GetLevelData()->objects[selectedIndex].rectPosition = position;
					}
					if (ImGui::DragFloat("Rotation (rad)", &rotation, 0.01f)) {
						rectTransform->SetRotation(rotation);
						if (selectedIndex != -1) level.GetLevelData()->objects[selectedIndex].rectRotation = rotation;
					}
					if (ImGui::DragFloat2("Scale", &scale.x, 0.01f, 0.01f, 100.0f)) {
						rectTransform->SetScale(scale);
						if (selectedIndex != -1) level.GetLevelData()->objects[selectedIndex].rectScale = scale;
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
						if (selectedIndex != -1 && selectedIndex < level.GetLevelData()->objects.size()) {
							level.GetLevelData()->objects[selectedIndex].enablePostEffect = enablePostEffect;
						}
					}
					if (ImGui::Checkbox("Outline OnOff##ModelRenderer", &outlineEnabled)) {
						renderer->SetOutlineEnabled(outlineEnabled);
						if (selectedIndex != -1 && selectedIndex < level.GetLevelData()->objects.size()) {
							level.GetLevelData()->objects[selectedIndex].modelOutlineEnabled = outlineEnabled;
						}
					}
					ImGui::BeginDisabled(!outlineEnabled);
					float outlineThickness = renderer->GetOutlineThickness();
					if (ImGui::DragFloat("Outline Thickness##ModelRenderer", &outlineThickness, 0.001f, 0.0f, 1.0f)) {
						renderer->SetOutlineThickness(outlineThickness);
						if (selectedIndex != -1 && selectedIndex < level.GetLevelData()->objects.size()) {
							level.GetLevelData()->objects[selectedIndex].modelOutlineThickness = renderer->GetOutlineThickness();
						}
					}
					Vector4 outlineColor = renderer->GetOutlineColor();
					if (ImGui::ColorEdit4("Outline Color##ModelRenderer", &outlineColor.x)) {
						renderer->SetOutlineColor(outlineColor);
						if (selectedIndex != -1 && selectedIndex < level.GetLevelData()->objects.size()) {
							level.GetLevelData()->objects[selectedIndex].modelOutlineColor = outlineColor;
						}
					}
					ImGui::EndDisabled();
					bool colorOverrideEnabled = renderer->IsColorOverrideEnabled();
					if (ImGui::Checkbox("Color Override##ModelRenderer", &colorOverrideEnabled)) {
						renderer->SetColorOverrideEnabled(colorOverrideEnabled);
						if (selectedIndex != -1) level.GetLevelData()->objects[selectedIndex].modelColorOverrideEnabled = colorOverrideEnabled;
					}
					ImGui::BeginDisabled(!colorOverrideEnabled);
					Vector4 colorOverride = renderer->GetColorOverride();
					if (ImGui::ColorEdit4("Override Color##ModelRenderer", &colorOverride.x)) {
						renderer->SetColorOverride(colorOverride);
						if (selectedIndex != -1) level.GetLevelData()->objects[selectedIndex].modelColorOverride = colorOverride;
					}
					bool colorOverrideUnlit = renderer->IsColorOverrideUnlit();
					if (ImGui::Checkbox("Flat / Silhouette##ModelRenderer", &colorOverrideUnlit)) {
						renderer->SetColorOverrideUnlit(colorOverrideUnlit);
						if (selectedIndex != -1) level.GetLevelData()->objects[selectedIndex].modelColorOverrideUnlit = colorOverrideUnlit;
					}
					ImGui::EndDisabled();
					int lightingStyle = renderer->IsToonShadingEnabled() ? 0 : 1;
					if (ImGui::Combo("Lighting Style##ModelRenderer", &lightingStyle, "Toon\0Realistic\0")) {
						renderer->SetToonShadingEnabled(lightingStyle == 0);
						if (selectedIndex != -1 && selectedIndex < level.GetLevelData()->objects.size()) {
							level.GetLevelData()->objects[selectedIndex].modelToonShading = renderer->IsToonShadingEnabled();
						}
					}
					bool motionBlurEnabled = renderer->IsMotionBlurEnabled();
					if (ImGui::Checkbox("Motion Blur##ModelRenderer", &motionBlurEnabled)) {
						renderer->SetMotionBlurEnabled(motionBlurEnabled);
						if (selectedIndex != -1 && selectedIndex < level.GetLevelData()->objects.size()) {
							level.GetLevelData()->objects[selectedIndex].modelMotionBlurEnabled = motionBlurEnabled;
						}
					}

					char modelPath[260]{};
					strncpy_s(modelPath, renderer->GetModelPath().c_str(), _TRUNCATE);
					if (ImGui::InputText("Model", modelPath, IM_ARRAYSIZE(modelPath))) {
						renderer->SetModel(modelPath);
						if (selectedIndex != -1 && selectedIndex < level.GetLevelData()->objects.size()) {
							auto& objectData = level.GetLevelData()->objects[selectedIndex];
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
							if (selectedIndex != -1 && selectedIndex < level.GetLevelData()->objects.size()) {
								auto& objectData = level.GetLevelData()->objects[selectedIndex];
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
						if (selectedIndex != -1 && selectedIndex < level.GetLevelData()->objects.size()) {
							level.GetLevelData()->objects[selectedIndex].modelTextureOverride = textureOverridePath;
						}
					}
					if (ImGui::BeginDragDropTarget()) {
						if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("DND_TEXTURE_FILE")) {
							const std::string droppedTexture = static_cast<const char*>(payload->Data);
							renderer->SetTextureOverride(droppedTexture);
							if (selectedIndex != -1 && selectedIndex < level.GetLevelData()->objects.size()) {
								level.GetLevelData()->objects[selectedIndex].modelTextureOverride = droppedTexture;
							}
						}
						ImGui::EndDragDropTarget();
					}
					ImGui::TextDisabled("Leave empty to use the model's original texture.");
					float maxDrawDistance = renderer->GetMaxDrawDistance();
					if (ImGui::DragFloat("Max Draw Distance", &maxDrawDistance, 1.0f, 0.0f, 10000.0f)) {
						renderer->SetMaxDrawDistance(maxDrawDistance);
						if (selectedIndex != -1 && selectedIndex < level.GetLevelData()->objects.size()) {
							level.GetLevelData()->objects[selectedIndex].maxDrawDistance = maxDrawDistance;
						}
					}
					if (selectedIndex != -1 && selectedIndex < level.GetLevelData()->objects.size()) {
						LevelEditorCommon::DrawBuildingLodInspector(*renderer, level.GetLevelData()->objects[selectedIndex]);
					}
				}
			}

			if (auto* spriteRenderer = selectedObject->GetComponent<SpriteRendererComponent>()) {
				if (ImGui::CollapsingHeader("Sprite Renderer", ImGuiTreeNodeFlags_DefaultOpen)) {
					LevelEditorCommon::DrawRadialGaugeInspector(*spriteRenderer,
						selectedIndex >= 0 && static_cast<size_t>(selectedIndex) < level.GetLevelData()->objects.size()
						? &level.GetLevelData()->objects[selectedIndex] : nullptr);
					bool enabled = spriteRenderer->IsEnabled();
					if (ImGui::Checkbox("Enabled##SpriteRenderer", &enabled)) {
						spriteRenderer->SetEnabled(enabled);
					}
					bool enablePostEffect = spriteRenderer->IsPostEffectEnabled();
					if (ImGui::Checkbox("Enable Post Effect##SpriteRenderer", &enablePostEffect)) {
						spriteRenderer->SetEnablePostEffect(enablePostEffect);
						// OFF 時も 0 のマスクを書けるよう、オブジェクト側のマスク経路は有効に保つ。
						selectedObject->SetEnablePostEffect(true);
						if (selectedIndex != -1 && selectedIndex < level.GetLevelData()->objects.size()) {
							level.GetLevelData()->objects[selectedIndex].spriteEnablePostEffect = enablePostEffect;
						}
					}

					char texturePath[260]{};
					strncpy_s(texturePath, spriteRenderer->GetTexturePath().c_str(), _TRUNCATE);
					if (ImGui::InputText("Texture", texturePath, IM_ARRAYSIZE(texturePath))) {
						spriteRenderer->SetTexture(texturePath);
						if (selectedIndex != -1 && selectedIndex < level.GetLevelData()->objects.size()) {
							level.GetLevelData()->objects[selectedIndex].sprite_file_name = texturePath;
						}
					}
					if (ImGui::BeginDragDropTarget()) {
						if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("DND_TEXTURE_FILE")) {
							const std::string droppedTexture = static_cast<const char*>(payload->Data);
							spriteRenderer->SetTexture(droppedTexture);
							if (selectedIndex != -1 && selectedIndex < level.GetLevelData()->objects.size()) {
								level.GetLevelData()->objects[selectedIndex].sprite_file_name = droppedTexture;
							}
						}
						ImGui::EndDragDropTarget();
					}

					Vector2 spriteSize = spriteRenderer->GetSize();
					if (ImGui::DragFloat2("Size", &spriteSize.x, 1.0f, 1.0f, 4096.0f)) {
						spriteRenderer->SetSize(spriteSize);
						if (selectedIndex != -1) level.GetLevelData()->objects[selectedIndex].spriteSize = spriteSize;
					}
					Vector4 spriteColor = spriteRenderer->GetColor();
					if (ImGui::ColorEdit4("Color##SpriteRenderer", &spriteColor.x)) {
						spriteRenderer->SetColor(spriteColor);
						if (selectedIndex != -1) level.GetLevelData()->objects[selectedIndex].spriteColor = spriteColor;
					}
					Vector3 emissiveColor = spriteRenderer->GetEmissiveColor();
					float emissiveIntensity = spriteRenderer->GetEmissiveIntensity();
					bool emissiveChanged = ImGui::ColorEdit3("Emissive Color##SpriteRenderer", &emissiveColor.x);
					emissiveChanged |= ImGui::DragFloat("Emissive Intensity##SpriteRenderer", &emissiveIntensity, 0.05f, 0.0f, 10.0f);
					if (emissiveChanged) {
						spriteRenderer->SetEmissive(emissiveColor, emissiveIntensity);
						if (selectedIndex != -1) {
							auto& objectData = level.GetLevelData()->objects[selectedIndex];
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
							auto& objectData = level.GetLevelData()->objects[selectedIndex];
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
						// OFF時も黒いマスクを描いて背後の値を消すため、共通フラグは有効に保つ。
						selectedObject->SetEnablePostEffect(true);
						if (selectedIndex != -1 && selectedIndex < level.GetLevelData()->objects.size()) {
							level.GetLevelData()->objects[selectedIndex].textEnablePostEffect = enablePostEffect;
						}
					}

					char textBuffer[1024]{};
					strncpy_s(textBuffer, textRenderer->GetText().c_str(), _TRUNCATE);
					if (ImGui::InputTextMultiline("Text", textBuffer, IM_ARRAYSIZE(textBuffer), ImVec2(-1.0f, 72.0f))) {
						textRenderer->SetText(textBuffer);
						if (selectedIndex != -1) level.GetLevelData()->objects[selectedIndex].text = textBuffer;
					}

					char fontFamilyBuffer[256]{};
					strncpy_s(fontFamilyBuffer, textRenderer->GetFontFamilyUtf8().c_str(), _TRUNCATE);
					if (ImGui::InputText("Font Family", fontFamilyBuffer, IM_ARRAYSIZE(fontFamilyBuffer))) {
						textRenderer->SetFontFamilyUtf8(fontFamilyBuffer);
						if (selectedIndex != -1) level.GetLevelData()->objects[selectedIndex].textFontFamily = fontFamilyBuffer;
					}
					const std::string currentFontFamily = textRenderer->GetFontFamilyUtf8();
					const auto& fontPresets = TextRendererComponent::GetInstalledFontFamilies();
					if (ImGui::BeginCombo("Font Preset", currentFontFamily.c_str())) {
						for (const auto& fontPreset : fontPresets) {
							const bool selected = currentFontFamily == fontPreset;
							if (ImGui::Selectable(fontPreset.c_str(), selected)) {
								textRenderer->SetFontFamilyUtf8(fontPreset);
								if (selectedIndex != -1) level.GetLevelData()->objects[selectedIndex].textFontFamily = fontPreset;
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
						if (selectedIndex != -1) level.GetLevelData()->objects[selectedIndex].textBold = bold;
					}
					bool outlineEnabled = textRenderer->IsOutlineEnabled();
					if (ImGui::Checkbox("Outline", &outlineEnabled)) {
						textRenderer->SetOutlineEnabled(outlineEnabled);
						if (selectedIndex != -1) level.GetLevelData()->objects[selectedIndex].textOutlineEnabled = outlineEnabled;
					}
					if (outlineEnabled) {
						float outlineThickness = textRenderer->GetOutlineThickness();
						if (ImGui::DragFloat("Outline Thickness", &outlineThickness, 0.1f, 0.0f, 10.0f)) {
							textRenderer->SetOutlineThickness(outlineThickness);
							if (selectedIndex != -1) level.GetLevelData()->objects[selectedIndex].textOutlineThickness = outlineThickness;
						}
						Vector4 outlineColor = textRenderer->GetOutlineColor();
						if (ImGui::ColorEdit4("Outline Color", &outlineColor.x)) {
							textRenderer->SetOutlineColor(outlineColor);
							if (selectedIndex != -1) level.GetLevelData()->objects[selectedIndex].textOutlineColor = outlineColor;
						}
					}

					Vector3 emissiveColor = textRenderer->GetEmissiveColor();
					float emissiveIntensity = textRenderer->GetEmissiveIntensity();
					bool emissiveChanged = ImGui::ColorEdit3("Emissive Color", &emissiveColor.x);
					emissiveChanged |= ImGui::DragFloat("Emissive Intensity", &emissiveIntensity, 0.05f, 0.0f, 10.0f);
					if (emissiveChanged) {
						textRenderer->SetEmissive(emissiveColor, emissiveIntensity);
						if (selectedIndex != -1) {
							auto& objectData = level.GetLevelData()->objects[selectedIndex];
							objectData.textEmissiveColor = emissiveColor;
							objectData.textEmissiveIntensity = emissiveIntensity;
						}
					}
					float characterSpacing = textRenderer->GetCharacterSpacing();
					if (ImGui::DragFloat("Character Spacing", &characterSpacing, 0.1f, -10.0f, 50.0f)) {
						textRenderer->SetCharacterSpacing(characterSpacing);
						if (selectedIndex != -1) level.GetLevelData()->objects[selectedIndex].textCharacterSpacing = characterSpacing;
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
						if (selectedIndex != -1) level.GetLevelData()->objects[selectedIndex].textMeshOffsets = meshOffsets;
					}

					int fontSize = textRenderer->GetFontSize();
					if (ImGui::DragInt("Font Size", &fontSize, 1.0f, 1, 256)) {
						textRenderer->SetFontSize(fontSize);
						if (selectedIndex != -1) level.GetLevelData()->objects[selectedIndex].textFontSize = fontSize;
					}
					float maxWidth = textRenderer->GetMaxWidth();
					if (ImGui::DragFloat("Max Width (0 = no wrap)", &maxWidth, 1.0f, 0.0f, 1920.0f)) {
						textRenderer->SetMaxWidth(maxWidth);
						if (selectedIndex != -1) level.GetLevelData()->objects[selectedIndex].textMaxWidth = maxWidth;
					}
					Vector4 color = textRenderer->GetColor();
					if (ImGui::ColorEdit4("Color##TextRenderer", &color.x)) {
						textRenderer->SetColor(color);
						if (selectedIndex != -1) level.GetLevelData()->objects[selectedIndex].textColor = color;
					}
				}
			}

			if (auto* easing = selectedObject->GetComponent<EasingComponent>()) {
				if (ImGui::CollapsingHeader("Easing", ImGuiTreeNodeFlags_DefaultOpen)) {
					if (DrawEasingComponentInspector(*easing) && selectedIndex != -1) {
						level.GetLevelData()->objects[selectedIndex].easings = easing->GetSettings();
					}
				}
			}
			if (auto* particle = selectedObject->GetComponent<ParticleComponent>()) {
				if (ImGui::CollapsingHeader("Particle", ImGuiTreeNodeFlags_DefaultOpen)) {
					if (DrawParticleComponentInspector(*particle) && selectedIndex != -1) {
						auto& data = level.GetLevelData()->objects[selectedIndex];
						data.particles = particle->GetSettings();
						data.particle = data.particles.front();
					}
				}
			}
			if (auto* sound = selectedObject->GetComponent<SoundComponent>(); sound && selectedIndex >= 0 &&
				static_cast<size_t>(selectedIndex) < level.GetLevelData()->objects.size() &&
				ImGui::CollapsingHeader("Sound", ImGuiTreeNodeFlags_DefaultOpen)) {
				DrawSoundInspector(*sound, level.GetLevelData()->objects[selectedIndex]);
			}
			if (auto* trail = selectedObject->GetComponent<TrailComponent>()) {
				if (ImGui::CollapsingHeader("Trail", ImGuiTreeNodeFlags_DefaultOpen)) {
					if (DrawTrailComponentInspector(*trail) && selectedIndex != -1) {
						level.GetLevelData()->objects[selectedIndex].trails = trail->GetSettings();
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
						if (selectedIndex != -1) level.GetLevelData()->objects[selectedIndex].objectRailSpeed = railMovement->GetSpeed();
					}
					bool loop = railMovement->IsLooping();
					if (ImGui::Checkbox("Loop##ObjectRailMovement", &loop)) {
						railMovement->SetLooping(loop);
						if (selectedIndex != -1) level.GetLevelData()->objects[selectedIndex].objectRailLoop = loop;
					}
					bool orient = railMovement->IsOrientToPath();
					if (ImGui::Checkbox("Orient To Path##ObjectRailMovement", &orient)) {
						railMovement->SetOrientToPath(orient);
						if (selectedIndex != -1) level.GetLevelData()->objects[selectedIndex].objectRailOrientToPath = orient;
					}
					bool usePointRotations = railMovement->UsesPointRotations();
					if (ImGui::Checkbox("Use Point Rotations##ObjectRailMovement", &usePointRotations)) {
						railMovement->SetUsePointRotations(usePointRotations);
						if (selectedIndex != -1) level.GetLevelData()->objects[selectedIndex].objectRailUsePointRotations = usePointRotations;
					}
					auto points = railMovement->GetPoints();
					auto rotations = railMovement->GetPointRotations();
					auto syncControlPoints = [&]() {
						railMovement->SetControlPoints(points, rotations);
						if (selectedIndex != -1) {
							level.GetLevelData()->objects[selectedIndex].objectRailPoints = points;
							level.GetLevelData()->objects[selectedIndex].objectRailPointRotations = rotations;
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
			if (auto* cameraComponent = selectedObject->GetComponent<CameraComponent>()) {
				if (ImGui::CollapsingHeader("Camera")) {
					bool enabled = cameraComponent->IsEnabled();
					if (ImGui::Checkbox("Enabled##Camera", &enabled)) {
						cameraComponent->SetEnabled(enabled);
					}
					if (ImGui::Button("Set as Main Camera")) {
						camera = cameraComponent;
						cameraObject = selectedObject;
						CameraManager::GetInstance()->AddCamera("main", camera->GetCamera());
						CameraManager::GetInstance()->SetActiveCamera("main");
					}
				}
			}

			if (auto* collider = selectedObject->GetComponent<ColliderComponent>()) {
				if (selectedIndex != -1) {
					LevelEditorCommon::DrawColliderInspector(*collider, level.GetLevelData()->objects[selectedIndex]);
				}
			}

			// ボタンのエディタ
			if (auto* button = selectedObject->GetComponent<ButtonComponent>()) {
				if (ImGui::CollapsingHeader("Button", ImGuiTreeNodeFlags_DefaultOpen)) {
					auto* rectTransform = selectedObject->GetComponent<RectTransformComponent>();
					button->SetPosition(rectTransform->GetPosition());
					Vector2 size = button->GetSize();
					float rotation = button->GetRotation();

					if (ImGui::DragFloat2("Button Size", &size.x)) {
						button->SetSize(size);

						if (selectedIndex != -1) {
							level.GetLevelData()->objects[selectedIndex].buttonSize = size;
						}
					}
					if (ImGui::DragFloat("Button Rotation", &rotation, 0.01f)) {
						button->SetRotation(rotation);

						if (selectedIndex != -1) {
							level.GetLevelData()->objects[selectedIndex].buttonRotation = rotation;
						}
					}

					ImGui::Text("Mouse: %s", button->IsMouseInside() ? "Inside" : "Outside");
				}
			}


			// =========================================================================
			// SPAWNER 専用のタイムライン編集 UI
			// =========================================================================
			if (selectedIndex != -1 && selectedIndex < level.GetLevelData()->objects.size()) {
				// 参照として取得し、直接書き換えられるようにする
				ObjectData& currentObjData = level.GetLevelData()->objects[selectedIndex];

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
							spawnerComponent->Configure(currentObjData.spawnDataList, currentObjData.spawnDistance, &railCamera);
						}
						if (ImGui::IsItemHovered()) {
							ImGui::SetTooltip("Apply the edited spawn list and activation range to the running spawner.");
						}

						if (ImGui::Button("Add Enemy to Spawner")) {
							// 初期値として追加
							currentObjData.spawnDataList.push_back({ 0.0f,{ 0.0f, 0.0f, 0.0f }, "FighterJet" });
						}

						ImGui::Spacing();

						// プルダウン（Combo）に表示する敵の種類のリスト
						const char* enemyTypes[] = { "FighterJet","MachineGun", "Tank", "MissileEnemy", "BOSS" };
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

							// 複数オブジェクトの敵用。先頭を本体、以降を本体へ追従する
							// 見た目部品としてスポーンする。MachineGun の銃身は "Barrel"
							// という部品名にすると、照準に合わせて個別回転する。
							if (ImGui::TreeNode("Template Parts (Multi Object)")) {
								ImGui::TextDisabled("When set, this list overrides Enemy Template (EMPTY).");
								if (ImGui::Button("+ Add Template Part")) {
									EnemyTemplatePart part;
									part.name = sData.enemyTemplateParts.empty() ? "Body" : "Barrel";
									sData.enemyTemplateParts.push_back(std::move(part));
								}

								for (size_t partIndex = 0; partIndex < sData.enemyTemplateParts.size(); ++partIndex) {
									ImGui::PushID(static_cast<int>(partIndex));
									auto& part = sData.enemyTemplateParts[partIndex];
									ImGui::Separator();
									ImGui::Text("Part [%zu]", partIndex);

									char partName[128]{};
									strncpy_s(partName, part.name.c_str(), _TRUNCATE);
									if (ImGui::InputText("Part Name", partName, IM_ARRAYSIZE(partName))) {
										part.name = partName;
									}

									char templateName[128]{};
									strncpy_s(templateName, part.templateName.c_str(), _TRUNCATE);
									if (ImGui::InputText("Source EMPTY", templateName, IM_ARRAYSIZE(templateName))) {
										part.templateName = templateName;
									}

									ImGui::DragFloat3("Local Position", &part.localTransform.translate.x, 0.1f);
									ImGui::DragFloat3("Local Rotation Offset", &part.localTransform.rotate.x, 0.05f);
									ImGui::DragFloat3("Local Scale Multiplier", &part.localTransform.scale.x, 0.1f);
									if (ImGui::Button("Delete Template Part")) {
										sData.enemyTemplateParts.erase(sData.enemyTemplateParts.begin() + partIndex);
										ImGui::PopID();
										break;
									}
									ImGui::PopID();
								}
								ImGui::TreePop();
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
								ImGui::DragFloat("Path Speed Multiplier", &sData.pathSpeed, 0.001f, 0.0f, 100.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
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

			if (selectedIndex != -1 && selectedIndex < level.GetLevelData()->objects.size()) {
				LevelEditorCommon::DrawComponentRemovalInspector(*selectedObject, level.GetLevelData()->objects[selectedIndex]);
			}

			if (selectedIndex != -1 && selectedIndex < level.GetLevelData()->objects.size() &&
				ImGui::CollapsingHeader("Add Component")) {
				auto& objectData = level.GetLevelData()->objects[selectedIndex];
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
						easingData.startPosition = easingData.goalPosition = { rectTransform->GetPosition().x, rectTransform->GetPosition().y, 0.0f };
						easingData.startRotation = easingData.goalRotation = { 0.0f, 0.0f, rectTransform->GetRotation() };
						easingData.startScale = easingData.goalScale = { rectTransform->GetScale().x, rectTransform->GetScale().y, 1.0f };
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
				if (!selectedObject->GetComponent<SoundComponent>() && ImGui::Button("Sound")) {
					selectedObject->AddComponent<SoundComponent>(objectData.sound);
					addSerializedComponent("Sound");
				}
				if (!selectedObject->GetComponent<TrailComponent>() && ImGui::Button("Trail")) {
					objectData.trails = { TrailComponentData{} };
					selectedObject->AddComponent<TrailComponent>()->Configure(objectData.trails);
					addSerializedComponent("Trail");
				}
				if ((objectData.type == "EMPTY" || objectData.type == "empty") &&
					!selectedObject->GetComponent<CameraComponent>() && ImGui::Button("Camera")) {
					selectedObject->AddComponent<CameraComponent>();
					addSerializedComponent("Camera");
				}
				if (!selectedObject->GetComponent<EnemySpawnerComponent>() && ImGui::Button("Enemy Spawner")) {
					auto* spawner = selectedObject->AddComponent<EnemySpawnerComponent>();
					spawner->Configure(objectData.spawnDataList, objectData.spawnDistance, &railCamera);
					addSerializedComponent("EnemySpawner");
				}
				if ((objectData.type == "EMPTY" || objectData.type == "empty") &&
					!selectedObject->GetComponent<ColliderComponent>() && ImGui::Button("Collider")) {
					auto* collider = selectedObject->AddComponent<ColliderComponent>();
					objectData.colliderSize = collider->GetSize();
					objectData.colliderCenterOffset = collider->GetCenterOffset();
					addSerializedComponent("Collider");
				}
				if (!selectedObject->GetComponent<Player>() && ImGui::Button("Player Controller")) {
					selectedObject->AddComponent<Player>();
					addSerializedComponent("Player");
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
}

#else

// Release builds do not link Dear ImGui.  Keep the editor helper callable so
// gameplay code can be shared across configurations, while making every UI
// operation a harmless no-op.
void ImGuiFunction::TrackDockableWindow([[maybe_unused]] const char* windowName) {}

bool ImGuiFunction::ShouldDrawDockableWindow([[maybe_unused]] const char* windowName) {
	return true;
}

void ImGuiFunction::DrawMergedWindowTabs([[maybe_unused]] const char* windowName) {}

void ImGuiFunction::MergeDockableWindows([[maybe_unused]] const char* targetWindow,
	[[maybe_unused]] const char* sourceWindow) {}

void ImGuiFunction::UpdateDockingGuide() {}

void ImGuiFunction::SnapWindowToDockTarget([[maybe_unused]] const char* windowName,
	[[maybe_unused]] DockGuideTarget target) {}

SceneEditorLayout ImGuiFunction::BeginSceneEditor([[maybe_unused]] Level& level,
	[[maybe_unused]] std::vector<std::unique_ptr<GameObject>>& levelObjects,
	[[maybe_unused]] const char* defaultLevelName) {
	gameViewPosition = { 0.0f, 0.0f };
	gameViewSize = { 1.0f, 1.0f };
	isGameViewHovered = false;
	return {};
}

#endif

ImGuiFunction* ImGuiFunction::GetInstance() {
	if (instance == nullptr) {
		instance = std::make_unique <ImGuiFunction>();
	}
	return instance.get();
}

#ifdef USE_IMGUI
void ImGuiFunction::CreateRailPresetFromGroup(Level& level,std::vector<std::unique_ptr<GameObject>>& levelObjects, const std::string& groupName, const std::string& presetName) {
	RailPresetData preset;
	preset.presetName = presetName;

	// グループに属するレールポイントを抽出
	std::vector<Transform> groupTransforms;
	for (size_t i = 0; i < levelObjects.size(); ++i) {
		if (level.GetLevelData()->objects[i].groupName == groupName) {
			if (levelObjects[i]->GetComponent<RailPointComponent>()) {
				groupTransforms.push_back(levelObjects[i]->GetTransformComponent()->GetTransform());
			}
		}
	}

	if (groupTransforms.empty()) return;

	// 始点のワールド行列とその逆行列を計算
	Matrix4x4 startMat = MakeRotateMatrix(groupTransforms[0].rotate) * MakeTranslateMatrix(groupTransforms[0].translate);
	Matrix4x4 invStartMat = Inverse(startMat);

	// 始点を基準としたローカル座標に変換して保存
	Vector3 previousLocalRotation{};
	for (const auto& worldTransform : groupTransforms) {
		Matrix4x4 worldMat = MakeRotateMatrix(worldTransform.rotate) * MakeTranslateMatrix(worldTransform.translate);
		Matrix4x4 localMat = worldMat * invStartMat;

		Transform localTransform;
		// ※ localMatから translate と rotate を抽出する処理（ImGuizmo::DecomposeMatrixToComponents 等を使用）
		float translation[3], rotation[3], scale[3];
		ImGuizmo::DecomposeMatrixToComponents(&localMat.m[0][0], translation, rotation, scale);

		localTransform.translate = { translation[0], translation[1], translation[2] };
		localTransform.rotate = RailRotationFromMatrix(localMat, previousLocalRotation);
		previousLocalRotation = localTransform.rotate;
		localTransform.scale = { 1.0f, 1.0f, 1.0f };
		preset.localTransforms.push_back(localTransform);
	}

	level.GetRailPresets().push_back(preset);

}

void ImGuiFunction::AppendRailPreset(Level& level,std::vector<std::unique_ptr<GameObject>>& levelObjects, const RailPresetData& preset, std::string activeRailGroupName) {
	if (preset.localTransforms.empty()) return;

	Transform baseTransform;
	baseTransform.translate = { 0,0,0 };
	baseTransform.rotate = { 0,0,0 };
	baseTransform.scale = { 1,1,1 };

	// アクティブなレールグループの終端ポイントを検索
	for (auto it = levelObjects.rbegin(); it != levelObjects.rend(); ++it) {
		auto* obj = it->get();
		// インデックス取得用（LevelDataとの同期のため）
		int64_t idx = std::distance(levelObjects.begin(), it.base()) - 1;
		if (level.GetLevelData()->objects[idx].groupName == activeRailGroupName &&
			obj->GetComponent<RailPointComponent>()) {
			baseTransform = obj->GetTransformComponent()->GetTransform();
			break;
		}
	}

	Matrix4x4 baseMat = MakeRotateMatrix(baseTransform.rotate) * MakeTranslateMatrix(baseTransform.translate);

	// プリセットの始点は baseTransform と重なるため、インデックス1から生成する
	Vector3 previousRotation = baseTransform.rotate;
	for (size_t i = 1; i < preset.localTransforms.size(); ++i) {
		Matrix4x4 localMat = MakeRotateMatrix(preset.localTransforms[i].rotate) * MakeTranslateMatrix(preset.localTransforms[i].translate);
		Matrix4x4 newWorldMat = localMat * baseMat;

		float translation[3], rotation[3], scale[3];
		ImGuizmo::DecomposeMatrixToComponents(&newWorldMat.m[0][0], translation, rotation, scale);

		// 新しいGameObjectの生成（GamePlaySceneの「Add Rail Point」相当の処理）
		const std::string objectName = "RailPoint_" + preset.presetName + "_" + std::to_string(levelObjects.size() + 1);
		auto newObject = std::make_unique<GameObject>(objectName);
		auto transformComp = newObject->AddComponent<TransformComponent>();

		transformComp->SetTranslate({ translation[0], translation[1], translation[2] });
		previousRotation = RailRotationFromMatrix(newWorldMat, previousRotation);
		transformComp->SetRotate(previousRotation);
		transformComp->SetScale({ 1.0f, 1.0f, 1.0f });

		auto modelRenderer = newObject->AddComponent<ModelRendererComponent>();
		modelRenderer->SetModel("rail.obj");
		newObject->AddComponent<RailPointComponent>();
		newObject->Initialize();

		// LevelDataへの登録
		ObjectData newObjectData;
		newObjectData.type = "RAIL";
		newObjectData.name = objectName;
		newObjectData.file_name = "rail.obj";
		newObjectData.groupName = activeRailGroupName;
		newObjectData.transform = transformComp->GetTransform();
		newObjectData.components = { "ModelRenderer", "RailPoint" };

		level.GetLevelData()->objects.push_back(newObjectData);
		levelObjects.push_back(std::move(newObject));
	}
}

void ImGuiFunction::RebuildRailGroupFromSequence(Level& level,std::vector<std::unique_ptr<GameObject>>& levelObjects, const std::string& groupName) {
	if (groupName.empty()) return;

	// 1. 指定グループの RailPoint をすべて収集し、インデックスを記録[cite: 10]
	std::vector<int> groupPointIndices;
	for (size_t i = 0; i < level.GetLevelData()->objects.size(); ++i) { //[cite: 10]
		auto& objData = level.GetLevelData()->objects[i]; //[cite: 10]
		if (objData.groupName == groupName &&
			std::find(objData.components.begin(), objData.components.end(), "RailPoint") != objData.components.end()) { //[cite: 10]
			groupPointIndices.push_back(static_cast<int>(i)); //[cite: 10]
		}
	}

	if (groupPointIndices.empty()) return; // 基準となる開始ポイントがない場合は何もしない[cite: 10]

	// 2. 最初のポイント(基準点)の Transform を保存[cite: 10]
	Transform baseStartTransform = level.GetLevelData()->objects[groupPointIndices[0]].transform; //[cite: 10]

	// 3. 基準点(0番目) 以外の古いポイントを後ろから削除（インデックスずれ防止）[cite: 10]
	for (int i = static_cast<int>(groupPointIndices.size()) - 1; i >= 1; --i) { //[cite: 10]
		int deleteIdx = groupPointIndices[i]; //[cite: 10]
		if (selectedObject == levelObjects[deleteIdx].get()) { //[cite: 10]
			selectedObject = nullptr; // 削除対象を選択中なら解除[cite: 10]
		}
		level.GetLevelData()->objects.erase(level.GetLevelData()->objects.begin() + deleteIdx); //[cite: 10]
		levelObjects.erase(levelObjects.begin() + deleteIdx); //[cite: 10]
	}

	// 4. シーケンスに従ってプリセットを再生成
	RailCameraGroupData& railSettings = GetOrCreateRailCameraGroup(*level.GetLevelData(), groupName);
	Transform currentEndTransform = baseStartTransform;
	size_t currentEndIndex = static_cast<size_t>(groupPointIndices[0]);

	constexpr float deg2rad = 3.14159265f / 180.0f;

	// 一番最初のプリセットかどうかを判定するフラグ
	bool isFirstPreset = true;

	for (auto& item : railSettings.presetSequence) {
		const RailPresetData* targetPreset = nullptr;
		for (const auto& p : level.GetRailPresets()) {
			if (p.presetName == item.presetName) {
				targetPreset = &p;
				break;
			}
		}
		if (!targetPreset || targetPreset->localTransforms.empty()) continue;

		// 追加回転角（度数法→ラジアン）を加算した基準姿勢を作成
		if (isFirstPreset) {
			// 始点の姿勢は既に実際の回転なので、再構築時に加算し直さない。
			item.localRotate = { 0.0f, 0.0f, 0.0f };
		}
		Vector3 sectionRotate = {
			currentEndTransform.rotate.x + item.localRotate.x * deg2rad,
			currentEndTransform.rotate.y + item.localRotate.y * deg2rad,
			currentEndTransform.rotate.z + item.localRotate.z * deg2rad
		};

		// ★追加: 一番最初のプリセットの場合、グループの基準点（0番目の制御点）の回転もこれに合わせて上書きする
		if (isFirstPreset) {
			level.GetLevelData()->objects[groupPointIndices[0]].transform.rotate = sectionRotate;
			if (auto* transformComp = levelObjects[groupPointIndices[0]]->GetComponent<TransformComponent>()) {
				transformComp->SetRotate(sectionRotate);
			}
			isFirstPreset = false;
		} else {
			// 接続点は前の区間の終点と共有する。
			level.GetLevelData()->objects[currentEndIndex].transform.rotate = sectionRotate;
			levelObjects[currentEndIndex]->GetTransformComponent()->SetRotate(sectionRotate);
		}

		Matrix4x4 baseMat = MakeRotateMatrix(sectionRotate) * MakeTranslateMatrix(currentEndTransform.translate);

		// インデックス1以降のポイントをワールド座標に変換して追加
		Vector3 previousRotation = sectionRotate;
		for (size_t i = 1; i < targetPreset->localTransforms.size(); ++i) {
			Matrix4x4 localMat = MakeRotateMatrix(targetPreset->localTransforms[i].rotate) * MakeTranslateMatrix(targetPreset->localTransforms[i].translate);
			Matrix4x4 newWorldMat = localMat * baseMat;

			float translation[3], rotation[3], scale[3];
			ImGuizmo::DecomposeMatrixToComponents(&newWorldMat.m[0][0], translation, rotation, scale);

			Transform newTrans;
			newTrans.translate = { translation[0], translation[1], translation[2] };
			newTrans.rotate = RailRotationFromMatrix(newWorldMat, previousRotation);
			previousRotation = newTrans.rotate;
			newTrans.scale = { 1.0f, 1.0f, 1.0f };

			// 新規 GameObject の生成
			const std::string objectName = "RailPoint_" + targetPreset->presetName + "_" + std::to_string(levelObjects.size() + 1);
			auto newObject = std::make_unique<GameObject>(objectName);
			auto transformComp = newObject->AddComponent<TransformComponent>();
			transformComp->SetTransform(newTrans);

			auto modelRenderer = newObject->AddComponent<ModelRendererComponent>();
			modelRenderer->SetModel("rail.obj");
			newObject->AddComponent<RailPointComponent>();
			newObject->Initialize();

			// LevelData に登録
			ObjectData newObjectData;
			newObjectData.type = "RAIL";
			newObjectData.name = objectName;
			newObjectData.file_name = "rail.obj";
			newObjectData.groupName = groupName;
			newObjectData.transform = newTrans;
			newObjectData.components = { "ModelRenderer", "RailPoint" };

			level.GetLevelData()->objects.push_back(newObjectData);
			levelObjects.push_back(std::move(newObject));
			currentEndIndex = levelObjects.size() - 1;

			// 繋いだ最後のポイントを、次のプリセットの基準点として更新
			currentEndTransform = newTrans;
		}
		if (targetPreset->localTransforms.size() == 1) currentEndTransform.rotate = sectionRotate;
	}
}

Vector3 ImGuiFunction::RailRotationFromMatrix(const Matrix4x4& matrix, const Vector3& reference) {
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

#endif

