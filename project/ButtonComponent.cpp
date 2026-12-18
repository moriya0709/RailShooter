#include "ButtonComponent.h"

#include <algorithm>

#include "Input.h"
#include "WindowAPI.h"

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"

void ButtonComponent::DrawDebugRange(const Vector2& gameViewPosition, const Vector2& gameViewSize) const {
	// RectTransform / Sprite と同じく rotation_ はラジアンで保持される。
	const float cosine = std::cos(rotation_);
	const float sine = std::sin(rotation_);
	const float halfWidth = size_.x * 0.5f;
	const float halfHeight = size_.y * 0.5f;

	auto rotateAroundCenter = [&](float x, float y) {
		return Vector2{ position_.x + x * cosine - y * sine, position_.y + x * sine + y * cosine };
	};
	auto toScreen = [&](const Vector2& point) {
		return ImVec2(gameViewPosition.x + point.x * gameViewSize.x / WindowAPI::kClientWidth,
			gameViewPosition.y + point.y * gameViewSize.y / WindowAPI::kClientHeight);
	};

	const ImVec2 topLeft = toScreen(rotateAroundCenter(-halfWidth, -halfHeight));
	const ImVec2 topRight = toScreen(rotateAroundCenter(halfWidth, -halfHeight));
	const ImVec2 bottomRight = toScreen(rotateAroundCenter(halfWidth, halfHeight));
	const ImVec2 bottomLeft = toScreen(rotateAroundCenter(-halfWidth, halfHeight));

	ImDrawList* drawList = ImGui::GetForegroundDrawList();
	drawList->PushClipRect(ImVec2(gameViewPosition.x, gameViewPosition.y),
		ImVec2(gameViewPosition.x + gameViewSize.x, gameViewPosition.y + gameViewSize.y), true);
	const ImU32 fillColor = IsMouseInside() ? IM_COL32(70, 255, 120, 85) : IM_COL32(60, 170, 255, 65);
	drawList->AddQuadFilled(topLeft, topRight, bottomRight, bottomLeft, fillColor);
	drawList->AddQuad(topLeft, topRight, bottomRight, bottomLeft, IM_COL32(255, 255, 255, 230), 2.0f);
	drawList->PopClipRect();
}
#endif

bool ButtonComponent::Contains(const Vector2& point) const {
    // マウスを中心基準にする
    const float dx = point.x - position_.x;
    const float dy = point.y - position_.y;

    // ボタンの回転を打ち消す（逆回転）
    const float rad = -rotation_;
    const float localX = dx * std::cos(rad) - dy * std::sin(rad);
    const float localY = dx * std::sin(rad) + dy * std::cos(rad);

    const float halfWidth = size_.x * 0.5f;
    const float halfHeight = size_.y * 0.5f;

    return std::abs(localX) <= halfWidth &&
        std::abs(localY) <= halfHeight;
}

bool ButtonComponent::Contains(float x, float y) const {
	return Contains({ x, y });
}

bool ButtonComponent::IsMouseInside() const {
	Vector2 mouse{};
	return Input::GetInstance()->TryGetMouseGameScreen(mouse) && Contains(mouse);
}

bool ButtonComponent::IsClicked() const {
	return IsMouseInside() && Input::GetInstance()->IsMouseButtonTrigger(0);
}
