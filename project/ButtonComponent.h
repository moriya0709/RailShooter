#pragma once

#include "Component.h"
#include "CommonStructs.h"
#include "Calc.h"
#include <valarray>
#include <cmath>

// 画面座標上の矩形をヒット領域にする UI 用コンポーネント。
// position は中心、size は幅・高さ（ピクセル）で指定する。
class ButtonComponent : public Component {
public:
	// デバック時だけ Game View 上へヒット範囲を重ねて表示する。
#ifdef USE_IMGUI
	void DrawDebugRange(const Vector2& gameViewPosition, const Vector2& gameViewSize) const;
#endif

	Vector2 GetPosition() const { return position_; }
	Vector2 GetSize() const { return size_; }
	float GetRotation() const { return rotation_; }

	void SetPosition(const Vector2& position) { position_ = position; }
	void SetSize(const Vector2& size) { size_ = size; }
	void SetRotation(const float& rotation) { rotation_ = rotation; }

	// 指定した画面座標がボタンの範囲内かを返す。矩形の辺も範囲内に含める。
	bool Contains(const Vector2& point) const;
	bool Contains(float x, float y) const;
	// ボタンの左端を 0、右端を 1 とする。ドラッグで範囲を外れた場合は端に固定する。
	float GetHorizontalRatio(const Vector2& point) const;

	// 現在のマウスカーソルがボタンの範囲内かを返す。
	bool IsMouseInside() const;

	// 範囲内で左マウスボタンが押されたフレームだけ true を返す。
	bool IsClicked() const;

private:
	Vector2 ToLocalPoint(const Vector2& point) const;
	Vector2 position_ = { 0.0f, 0.0f };
	Vector2 size_ = { 0.0f, 0.0f };
	float rotation_ = 0.0f;
};
