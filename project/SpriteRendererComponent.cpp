#include "SpriteRendererComponent.h"
#include "GameObject.h"
#include "RectTransformComponent.h"
#include "Sprite.h"
#include "SpriteCommon.h"
#include <algorithm>

void SpriteRendererComponent::Initialize() {
	// テクスチャパスを保持してから生成するため、初期化前の SetTexture にも対応する。
	sprite_ = std::make_unique<Sprite>();
	sprite_->Initialize(texturePath_);
}

void SpriteRendererComponent::Update() {
	if (!sprite_ || !GetGameObject()) {
		return;
	}

	if (const auto* rectTransform = GetGameObject()->GetComponent<RectTransformComponent>()) {
		// UI 用の変換があるオブジェクトは、ワールド座標ではなく画面座標で描画する。
		sprite_->SetPosition(rectTransform->GetPosition());
		sprite_->SetRotation(rectTransform->GetRotation());
		const Vector2 scale = rectTransform->GetScale();
		sprite_->SetSize({ size_.x * scale.x, size_.y * scale.y });
	} else {
		// RectTransform を持たない既存オブジェクトとの互換用フォールバック。
		const Transform transform = GetGameObject()->GetTransformComponent()->GetTransform();
		sprite_->SetPosition({ transform.translate.x, transform.translate.y });
		sprite_->SetRotation(transform.rotate.z);
		sprite_->SetSize({ size_.x * transform.scale.x, size_.y * transform.scale.y });
	}
	sprite_->SetEmissive({ emissiveColor_.x * emissiveIntensity_, emissiveColor_.y * emissiveIntensity_,
		emissiveColor_.z * emissiveIntensity_ });
	sprite_->SetColor(color_);
	sprite_->SetUVTransform(uvScale_, uvRotation_, uvOffset_);
	sprite_->SetRadialGauge(radialGauge_);
	sprite_->Update();
}

void SpriteRendererComponent::SetRadialGauge(const RadialGaugeData& gauge) {
	radialGauge_ = gauge;
	radialGauge_.progress = std::clamp(gauge.progress, 0.0f, 1.0f);
	radialGauge_.barThickness = std::clamp(gauge.barThickness, 0.01f, 1.0f);
	radialGauge_.innerRadius = std::clamp(gauge.innerRadius, 0.0f, 0.99f);
	radialGauge_.sweepDegrees = std::clamp(gauge.sweepDegrees, 0.0f, 360.0f);
}

void SpriteRendererComponent::SetRadialGaugeProgress(float progress) {
	radialGauge_.progress = std::clamp(progress, 0.0f, 1.0f);
}

void SpriteRendererComponent::DrawSprite() {
	if (sprite_) {
		sprite_->Draw();
	}
}

void SpriteRendererComponent::DrawPostEffectMask() {
	if (!sprite_) {
		return;
	}
	// OFF 時は透明部分を除いて 0 のマスクを書き、背後のマスク値を打ち消す。
	SpriteCommon::GetInstance()->SetPostEffectMaskPipelineState(enablePostEffect_);
	sprite_->DrawPostEffectMask();
}

void SpriteRendererComponent::SetTexture(const std::string& texturePath) {
	texturePath_ = texturePath;
	if (sprite_) {
		// 無効な入力でも編集値は残し、描画には直前の有効なテクスチャを使い続ける。
		sprite_->ChangeTexture(texturePath_);
	}
}

void SpriteRendererComponent::SetEmissive(const Vector3& color, float intensity) {
	emissiveColor_ = color;
	emissiveIntensity_ = (std::max)(0.0f, intensity);
}
