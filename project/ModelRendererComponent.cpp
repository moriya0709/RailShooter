#include "ModelRendererComponent.h"
#include "GameObject.h"
#include "TransformComponent.h"
#include "DirectXCommon.h"
#include "CameraManager.h"
#include "ModelManager.h"
#include "ObjectCommon.h"
#include "Camera.h"
#include "LightManager.h"
#include "TextureManager.h"
#include "ShadowMap.h"

#include <algorithm>
#include <cstddef>
#include <filesystem>

void ModelRendererComponent::Initialize() {
	// 引数で受け取ってメンバ変数に記録する
	dxCommon_ = DirectXCommon::GetInstance();
	// デフォルトカメラをセット
	camera_ = CameraManager::GetInstance()->GetActiveCamera();


	// *座標変換行列* //
	// 5 個の小さな committed resource を作ると、大量配置時に確保失敗しやすい。
	// 各定数を 256 バイト境界に置いた 1 個の upload buffer にまとめる。
	rendererDataResource = dxCommon_->CreateBufferResource(kRendererDataBufferSize);
	if (!rendererDataResource) {
		Logger::Log("ModelRendererComponent: failed to create the per-renderer constant buffer.\n");
		SetEnabled(false);
		return;
	}

	std::byte* mappedData = nullptr;
	const HRESULT hr = rendererDataResource->Map(0, nullptr, reinterpret_cast<void**>(&mappedData));
	if (FAILED(hr) || !mappedData) {
		Logger::Log(std::format("ModelRendererComponent: failed to map the per-renderer constant buffer (HRESULT=0x{:08X}).\n", static_cast<uint32_t>(hr)));
		rendererDataResource.Reset();
		SetEnabled(false);
		return;
	}
	transformationMatrixData = reinterpret_cast<TransformationMatrix*>(mappedData + kTransformationMatrixOffset);
	outlineData = reinterpret_cast<Outline*>(mappedData + kOutlineOffset);
	viewData = reinterpret_cast<ViewData*>(mappedData + kViewOffset);
	motionBlurData = reinterpret_cast<MotionBlur*>(mappedData + kMotionBlurOffset);
	colorOverrideData = reinterpret_cast<ModelColorOverride*>(mappedData + kColorOverrideOffset);
	// 単位行列を書き込んでおく
	transformationMatrixData->WVP = MakeIdentity4x4();
	transformationMatrixData->World = MakeIdentity4x4();

	// アウトライン
	outlineData->thickness = outlineThickness_;
	outlineData->color = outlineColor_;

	// カメラ

	// モーションブラー
	motionBlurData->isMotionBlur = motionBlurEnabled_ ? 1 : 0;

	// Per-renderer data keeps color changes isolated from other instances of the same Model.
	UpdateColorOverrideData();

	// *Transform* //
	cameraTransform = {
		{1.0f,1.0f,1.0f},
		{0.3f,0.0f,0.0f},
		{0.0f,4.0f,-10.0f}
	};
}

void ModelRendererComponent::Update() {
	// Transformコンポーネントからワールド行列を取得して計算
	auto transform = owner_->GetComponent<TransformComponent>();
	if (transform) {
		// Transformの更新
		camera_ = CameraManager::GetInstance()->GetActiveCamera();
		viewData->cameraPos = camera_->GetTranslate();

		// 新しいWVPを計算する前に、現在のWVPを「過去のWVP」として退避させる
		transformationMatrixData->prevWVP = currentWVP_;

		// 通常通り、現在のワールド行列を計算
		Matrix4x4 worldMatrix = transform->GetWorldMatrix();
		transformationMatrixData->World = worldMatrix;

		// 現在のWVP行列を計算
		currentWVP_ = Multiply(worldMatrix, camera_->GetViewProjectionMatrix());
		transformationMatrixData->WVP = currentWVP_;
		UpdateLodModel();
		if (model_) {
			ShadowMap::GetInstance()->IncludeBounds(model_->GetBoundsMin(), model_->GetBoundsMax(), worldMatrix);
		}
	}
}

void ModelRendererComponent::Draw() {
	if (!model_ || IsCulledByDistance()) {
		return;
	}

	if (model_->IsSkinning()) {
		// アニメーション
		ObjectCommon::GetInstance()->SetAnimationPipelineState();
	} else {
		// 3Dオブジェクトの描画準備
		ObjectCommon::GetInstance()->SetCommonPipelineState();
	}

	// SetGraphicsRootSignature でリセットされたルートパラメータをここで再設定します
	LightManager::GetInstance()->Bind(
		dxCommon_->GetCommandList(), 4, 5, 6, 7
	);

	// wvp用とWorld用のCBufferの場所を設定
	const D3D12_GPU_VIRTUAL_ADDRESS rendererDataAddress = rendererDataResource->GetGPUVirtualAddress();
	dxCommon_->GetCommandList()->SetGraphicsRootConstantBufferView(1, rendererDataAddress + kTransformationMatrixOffset);
	// アウトライン
	dxCommon_->GetCommandList()->SetGraphicsRootConstantBufferView(3, rendererDataAddress + kOutlineOffset);
	// カメラ(ビュー)情報
	dxCommon_->GetCommandList()->SetGraphicsRootConstantBufferView(8, rendererDataAddress + kViewOffset);
	// モーションブラー
	dxCommon_->GetCommandList()->SetGraphicsRootConstantBufferView(9, rendererDataAddress + kMotionBlurOffset);
	// Pixel shader b8. The animated root signature reserves 15 for its palette SRV.
	const UINT colorOverrideRootParameter = model_->IsSkinning() ? 16u : 15u;
	dxCommon_->GetCommandList()->SetGraphicsRootConstantBufferView(
		colorOverrideRootParameter, rendererDataAddress + kColorOverrideOffset);

	if (model_->IsSkinning()) {
		dxCommon_->GetCommandList()->SetGraphicsRootShaderResourceView(
			15,
			model_->GetSkinCluster().paletteResource->GetGPUVirtualAddress()
		);
	}

	// 3Dモデルが割り当てられていれば描画する
	if (model_) {
		model_->SetToonShading(toonShadingEnabled_);
		model_->Draw(activeTextureOverridePath_);
	}

}

void ModelRendererComponent::DrawShadow() {
	if (!model_) {
		return;
	}

	// 通常描画と同じワールド行列に、ShadowMap::Update で算出したライト VP を掛ける。
	transformationMatrixData->LightWVP = Multiply(
		transformationMatrixData->World, ShadowMap::GetInstance()->GetLightVP());
	dxCommon_->GetCommandList()->SetGraphicsRootConstantBufferView(
		0, rendererDataResource->GetGPUVirtualAddress() + kTransformationMatrixOffset);
	model_->DrawShadow();
}

void ModelRendererComponent::DrawOutline() {
	if (!IsEnabled() || !outlineEnabled_ || !model_ || IsCulledByDistance()) {
		return;
	}

	// SetOutlinePipelineState() はシーン側で一度だけ設定済み。
	const D3D12_GPU_VIRTUAL_ADDRESS rendererDataAddress = rendererDataResource->GetGPUVirtualAddress();
	dxCommon_->GetCommandList()->SetGraphicsRootConstantBufferView(1, rendererDataAddress + kTransformationMatrixOffset);
	dxCommon_->GetCommandList()->SetGraphicsRootConstantBufferView(3, rendererDataAddress + kOutlineOffset);
	model_->Draw(activeTextureOverridePath_, false);
}

void ModelRendererComponent::DrawPostEffectMask() {
	if (!model_ || IsCulledByDistance()) {
		return;
	}

	if (model_->IsSkinning()) {
		ObjectCommon::GetInstance()->SetPostEffectMaskAnimationPipelineState();
		dxCommon_->GetCommandList()->SetGraphicsRootShaderResourceView(
			15, model_->GetSkinCluster().paletteResource->GetGPUVirtualAddress());
	} else {
		ObjectCommon::GetInstance()->SetPostEffectMaskPipelineState();
	}

	// マスク用 PS は位置だけを使うが、同じ VS / WVP を使い通常描画と深度値を一致させる。
	dxCommon_->GetCommandList()->SetGraphicsRootConstantBufferView(
		1, rendererDataResource->GetGPUVirtualAddress() + kTransformationMatrixOffset);
	model_->Draw({}, false);
}

void ModelRendererComponent::SetOutlineThickness(float thickness) {
	outlineThickness_ = (std::max)(0.0f, thickness);
	if (outlineData) {
		outlineData->thickness = outlineThickness_;
	}
}

void ModelRendererComponent::SetOutlineColor(const Vector4& color) {
	outlineColor_ = color;
	if (outlineData) {
		outlineData->color = outlineColor_;
	}
}

void ModelRendererComponent::SetColorOverrideEnabled(bool enabled) {
	colorOverrideEnabled_ = enabled;
	UpdateColorOverrideData();
}

void ModelRendererComponent::SetColorOverride(const Vector4& color) {
	colorOverride_ = color;
	UpdateColorOverrideData();
}

void ModelRendererComponent::SetColorOverrideUnlit(bool unlit) {
	colorOverrideUnlit_ = unlit;
	UpdateColorOverrideData();
}

void ModelRendererComponent::UpdateColorOverrideData() {
	if (!colorOverrideData) {
		return;
	}
	colorOverrideData->color = colorOverride_;
	colorOverrideData->enabled = colorOverrideEnabled_ ? 1 : 0;
	colorOverrideData->unlit = colorOverrideUnlit_ ? 1 : 0;
}

bool ModelRendererComponent::IsCulledByDistance() const {
	if (maxDrawDistance_ <= 0.0f || !owner_ || !camera_) {
		return false;
	}

	const auto* transform = owner_->GetComponent<TransformComponent>();
	if (!transform) {
		return false;
	}

	const Vector3 cameraPosition = camera_->GetTranslate();
	const float deltaX = transform->GetTranslate().x - cameraPosition.x;
	const float deltaY = transform->GetTranslate().y - cameraPosition.y;
	const float deltaZ = transform->GetTranslate().z - cameraPosition.z;
	const float distanceSquared = deltaX * deltaX + deltaY * deltaY + deltaZ * deltaZ;
	return distanceSquared > maxDrawDistance_ * maxDrawDistance_;
}

void ModelRendererComponent::SetModel(const std::string& filePath) {
	// モデルを検索してセットする
	modelPath_ = filePath;
	model_ = ModelManager::GetInstance()->FindModel(filePath);
	highLodModel_ = nullptr;
	mediumLodModel_ = nullptr;
	lowLodModel_ = nullptr;
	lodHighModelPath_.clear();
	lodMediumModelPath_.clear();
	lodLowModelPath_.clear();
}

void ModelRendererComponent::SetTextureOverride(const std::string& filePath) {
	textureOverridePath_ = filePath;
	activeTextureOverridePath_.clear();
	if (!textureOverridePath_.empty()) {
		std::error_code error;
		if (!std::filesystem::is_regular_file(textureOverridePath_, error)) {
			return;
		}
		TextureManager::GetInstance()->LoadTexture(textureOverridePath_);
		activeTextureOverridePath_ = textureOverridePath_;
	}
}

void ModelRendererComponent::SetLodModels(const std::string& highModelPath, const std::string& mediumModelPath,
	const std::string& lowModelPath) {
	if (highModelPath.empty()) {
		SetModel(mediumModelPath.empty() ? lowModelPath : mediumModelPath);
		return;
	}

	lodHighModelPath_ = highModelPath;
	lodMediumModelPath_ = mediumModelPath;
	lodLowModelPath_ = lowModelPath;
	modelPath_ = highModelPath;
	highLodModel_ = ModelManager::GetInstance()->FindModel(highModelPath);
	mediumLodModel_ = mediumModelPath.empty() ? nullptr : ModelManager::GetInstance()->FindModel(mediumModelPath);
	lowLodModel_ = lowModelPath.empty() ? nullptr : ModelManager::GetInstance()->FindModel(lowModelPath);
	// Initialize 前は camera_ が未設定なので、少なくとも High（なければ次の品質）を描画可能にしておく。
	model_ = highLodModel_ ? highLodModel_ : (mediumLodModel_ ? mediumLodModel_ : lowLodModel_);
	UpdateLodModel();
}

void ModelRendererComponent::SetLodDistances(float mediumDistance, float lowDistance) {
	lodMediumDistance_ = (std::max)(0.0f, mediumDistance);
	lodLowDistance_ = (std::max)(lodMediumDistance_, lowDistance);
	UpdateLodModel();
}

void ModelRendererComponent::UpdateLodModel() {
	if (lodHighModelPath_.empty() || !camera_ || !owner_) {
		return;
	}

	const auto* transform = owner_->GetComponent<TransformComponent>();
	if (!transform) {
		return;
	}
	const Vector3 cameraPosition = camera_->GetTranslate();
	const float deltaX = transform->GetTranslate().x - cameraPosition.x;
	const float deltaY = transform->GetTranslate().y - cameraPosition.y;
	const float deltaZ = transform->GetTranslate().z - cameraPosition.z;
	const float distanceSquared = deltaX * deltaX + deltaY * deltaY + deltaZ * deltaZ;

	Model* selectedModel = highLodModel_;
	if (distanceSquared >= lodLowDistance_ * lodLowDistance_) {
		selectedModel = lowLodModel_ ? lowLodModel_ : (mediumLodModel_ ? mediumLodModel_ : highLodModel_);
	} else if (distanceSquared >= lodMediumDistance_ * lodMediumDistance_) {
		selectedModel = mediumLodModel_ ? mediumLodModel_ : highLodModel_;
	}
	model_ = selectedModel;
}
