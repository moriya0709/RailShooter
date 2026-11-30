#include "TextureManager.h"
#include "DirectXCommon.h"
#include "SrvManager.h"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <stdexcept>

namespace {
std::string NormalizeTextureKey(const std::string& key) {
	// LOD ごとに "Higth/../Textures" のような異なる表記になる同一ファイルを
	// 1 枚のテクスチャとして共有する。仮想キー（__pbr_* 等）もそのまま扱える。
	return std::filesystem::path(key).lexically_normal().generic_string();
}

bool IsDdsTexturePath(const std::string& filePath) {
	std::string extension = std::filesystem::path(filePath).extension().string();
	std::transform(extension.begin(), extension.end(), extension.begin(),
		[](unsigned char character) { return static_cast<char>(std::tolower(character)); });
	return extension == ".dds";
}
}

std::unique_ptr <TextureManager> TextureManager::instance = nullptr;
// ImGuiで0番を使用するため、1番から使用
uint32_t TextureManager::kSRVIndexTop = 1;

void TextureManager::Initialize(DirectXCommon* dxCommon, SrvManager* srvManager) {
	dxCommon_ = dxCommon;
	srvManager_ = srvManager;

	// SRVの数と同数
	textureDatas.reserve(DirectXCommon::kMaxSRVCount);
}

// シングルトンインスタンスの取得
TextureManager* TextureManager::GetInstance() {
	if (instance == nullptr) {
		instance = std::make_unique <TextureManager>();
	}
	return instance.get();
}

void TextureManager::LoadTexture(const std::string& filePath, bool isSRGB) {
	const std::string key = NormalizeTextureKey(filePath);
	// 読み込み済みテクスチャを検索
	if (textureDatas.contains(key)) {
		OutputDebugStringA(("LoadTexture SKIP: [" + key + "]\n").c_str());
		return;
	}
	// テクスチャ枚数上限チェック
	assert(srvManager_->CanAllocate());
	OutputDebugStringA(("LoadTexture NEW: [" + key + "]\n").c_str());

	// ファイル読み込み
	DirectX::ScratchImage image{};
	std::wstring filePathW = ConvertString(key);
	HRESULT hr;

	if (IsDdsTexturePath(key)) {
		// DDS は WIC の対象外なので DirectXTex の DDS ローダーを使う。
		// 拡張子の大文字小文字には依存しない。
		hr = DirectX::LoadFromDDSFile(filePathW.c_str(), DirectX::DDS_FLAGS_NONE,nullptr,image);
	} else {
		// WICの読み込み
		const DirectX::WIC_FLAGS flags = isSRGB
			? DirectX::WIC_FLAGS_FORCE_SRGB
			: DirectX::WIC_FLAGS_IGNORE_SRGB;
		hr = DirectX::LoadFromWICFile(filePathW.c_str(), flags, nullptr, image);
	}

	if (FAILED(hr)) {
		throw std::runtime_error(std::format("Failed to load texture '{}': HRESULT=0x{:08X}", key, static_cast<uint32_t>(hr)));
	}
	// 都市モデルは数百枚の大きな写真を同時に使用するため、読み込み時の
	// GPU バッファと転送用メモリが枯渇しないよう最大寸法を制限する。
	std::string lowerKey = key;
	std::transform(lowerKey.begin(), lowerKey.end(), lowerKey.begin(),
		[](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	const auto& imageMetadata = image.GetMetadata();
	constexpr size_t kCityTextureMaxDimension = 512;
	const size_t maxDimension = (std::max)(imageMetadata.width, imageMetadata.height);
	if (lowerKey.starts_with("resource/city/") && !DirectX::IsCompressed(imageMetadata.format) &&
		imageMetadata.arraySize == 1 && maxDimension > kCityTextureMaxDimension) {
		const size_t width = (std::max)(size_t{1}, imageMetadata.width * kCityTextureMaxDimension / maxDimension);
		const size_t height = (std::max)(size_t{1}, imageMetadata.height * kCityTextureMaxDimension / maxDimension);
		DirectX::ScratchImage resized;
		const auto filter = isSRGB ? DirectX::TEX_FILTER_SRGB : DirectX::TEX_FILTER_DEFAULT;
		hr = DirectX::Resize(image.GetImages(), image.GetImageCount(), imageMetadata, width, height, filter, resized);
		if (FAILED(hr)) {
			throw std::runtime_error(std::format("Failed to resize city texture '{}': HRESULT=0x{:08X}", key, static_cast<uint32_t>(hr)));
		}
		image = std::move(resized);
	}
	CreateTextureData(key, image, isSRGB);

}

void TextureManager::LoadTextureFromRGBA8(const std::string& key, uint32_t width, uint32_t height,
	const std::vector<uint8_t>& pixels, bool isSRGB) {
	const std::string normalizedKey = NormalizeTextureKey(key);
	if (width == 0 || height == 0 || pixels.size() != static_cast<size_t>(width) * height * 4) {
		throw std::runtime_error(std::format("Invalid RGBA texture dimensions or pixel data: '{}' ({}x{})", normalizedKey, width, height));
	}

	DirectX::ScratchImage image{};
	const DXGI_FORMAT format = isSRGB ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB : DXGI_FORMAT_R8G8B8A8_UNORM;
	const HRESULT hr = image.Initialize2D(format, width, height, 1, 1);
	if (FAILED(hr)) {
		throw std::runtime_error(std::format("Failed to initialize texture '{}': HRESULT=0x{:08X}", normalizedKey, static_cast<uint32_t>(hr)));
	}
	const DirectX::Image* destination = image.GetImage(0, 0, 0);
	assert(destination != nullptr);
	std::memcpy(destination->pixels, pixels.data(), pixels.size());
	CreateTextureData(normalizedKey, image, isSRGB);
}

void TextureManager::ReleaseDeferredResources() {
	deferredReleaseResources_.clear();
	// この関数はフレームの GPU 完了を待った後に呼ばれる。
	// アップロード用バッファは転送後に不要なので保持し続けない。
	for (auto& [key, texture] : textureDatas) {
		texture.intermediateResource.Reset();
	}
}

bool TextureManager::HasTexture(const std::string& key) const {
	return textureDatas.contains(NormalizeTextureKey(key));
}

void TextureManager::CreateTextureData(const std::string& key, DirectX::ScratchImage& image, bool isSRGB) {
	DirectX::ScratchImage mipImages{};
	HRESULT hr = S_OK;
	const DirectX::TexMetadata& metadata = image.GetMetadata();
	// 1x1 の既定値テクスチャにミップは存在しない。DirectXTex へ生成を依頼すると
	// 空の ScratchImage になり、後段の GPU リソース生成が失敗するためそのまま使う。
	if (DirectX::IsCompressed(metadata.format) || (metadata.width == 1 && metadata.height == 1)) {
		mipImages = std::move(image);
	} else {
		const DirectX::TEX_FILTER_FLAGS filter = isSRGB ? DirectX::TEX_FILTER_SRGB : DirectX::TEX_FILTER_DEFAULT;
		hr = DirectX::GenerateMipMaps(image.GetImages(), image.GetImageCount(), image.GetMetadata(), filter, 4, mipImages);
	}
	if (FAILED(hr)) {
		Logger::Log(std::format("Mip generation failed for '{}' ({}x{}, HRESULT=0x{:08X}); using the original image.\n", key, metadata.width, metadata.height, static_cast<uint32_t>(hr)));
		mipImages = std::move(image);
	}
	if (mipImages.GetImageCount() == 0 || mipImages.GetMetadata().width == 0 || mipImages.GetMetadata().height == 0) {
		throw std::runtime_error(std::format("Texture '{}' contains no image data", key));
	}

	TextureData textureData{};
	textureData.metadata = mipImages.GetMetadata();
	try {
		textureData.resource = dxCommon_->CreateTextureResource(textureData.metadata);
	} catch (const std::exception& error) {
		Logger::Log(std::format("Texture '{}' creation failed: {}\n", key, error.what()));
		throw;
	}
	textureData.intermediateResource = dxCommon_->UploadTextureData(textureData.resource, mipImages);
	const auto existing = textureDatas.find(key);
	if (existing != textureDatas.end()) {
		// 同一フレーム内の差し替えでは、旧リソースを使うコピー／描画コマンドが
		// すでに commandList に積まれている可能性がある。フェンス完了まで保持する。
		deferredReleaseResources_.push_back(existing->second.resource);
		deferredReleaseResources_.push_back(existing->second.intermediateResource);
		// 動的テキストを更新してもディスクリプタを増やさない。
		textureData.srvIndex = existing->second.srvIndex;
		textureData.srvHandleCPU = existing->second.srvHandleCPU;
		textureData.srvHandleGPU = existing->second.srvHandleGPU;
	} else {
		assert(srvManager_->CanAllocate());
		textureData.srvIndex = srvManager_->Allocate(1);
		textureData.srvHandleCPU = srvManager_->GetCPUDescriptorHandle(textureData.srvIndex);
		textureData.srvHandleGPU = srvManager_->GetGPUDescriptorHandle(textureData.srvIndex);
	}

	D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc{};
	srvDesc.Format = textureData.metadata.format;
	srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	if (textureData.metadata.IsCubemap()) {
		srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURECUBE;
		srvDesc.TextureCube.MostDetailedMip = 0;
		srvDesc.TextureCube.MipLevels = UINT_MAX;
		srvDesc.TextureCube.ResourceMinLODClamp = 0.0f;
	} else {
		srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
		srvDesc.Texture2D.MipLevels = UINT(textureData.metadata.mipLevels);
	}
	dxCommon_->GetDevice()->CreateShaderResourceView(textureData.resource.Get(), &srvDesc, textureData.srvHandleCPU);
	textureDatas.insert_or_assign(key, std::move(textureData));
}

// SRVインデックスの開始番号
uint32_t TextureManager::GetSrvIndex(const std::string& filePath) {
	auto it = textureDatas.find(NormalizeTextureKey(filePath));
	assert(it != textureDatas.end()); // LoadTexture済み前提
	return it->second.srvIndex;
}

// テクスチャ番号からGPUハンドルを取得
D3D12_GPU_DESCRIPTOR_HANDLE TextureManager::GetSrvHandleGPU(const std::string& filePath) {
	auto it = textureDatas.find(NormalizeTextureKey(filePath));
	assert(it != textureDatas.end());
	return it->second.srvHandleGPU;
}

// メタデータ取得
const DirectX::TexMetadata& TextureManager::GetMetaData(const std::string& filePath) {
	auto it = textureDatas.find(NormalizeTextureKey(filePath));
	assert(it != textureDatas.end());
	return it->second.metadata;
}
