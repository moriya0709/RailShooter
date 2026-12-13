#include "ParticlePreviewEditor.h"

#include "Camera.h"
#include "DirectXCommon.h"
#include "Input.h"
#include "ParticleEmitter.h"
#include "ParticleManager.h"
#include "SrvManager.h"

#ifdef USE_IMGUI
#include <externals/imgui/imgui.h>
#endif

#include <filesystem>
#include <iterator>

namespace {

// ゲーム中のパーティクルと混ざらない、プレビュー専用のメッシュグループ。
// 同じメッシュを使う通常グループを選択すると、プレビューの Emit がゲーム画面に
// 漏れてしまうため、エディタ専用のグループを別に持つ。
constexpr const char* kPreviewMeshLabels[] = {
	"Plane",
	"Ring",
	"Cylinder",
	"Cone",
	"Sphere",
};

constexpr const char* kPreviewMeshGroupNames[] = {
	"ParticlePreviewPlane",
	"ParticlePreviewRing",
	"ParticlePreviewCylinder",
	"ParticlePreviewCone",
	"ParticlePreviewSphere",
};

constexpr size_t kPreviewMeshCount = std::size(kPreviewMeshGroupNames);

#ifdef USE_IMGUI
bool ProjectToPreview(const Vector3& worldPosition, const Camera& camera,
	const ImVec2& origin, const ImVec2& size, ImVec2& screenPosition) {
	const Matrix4x4& viewProjection = camera.GetViewProjectionMatrix();
	const float clipX = worldPosition.x * viewProjection.m[0][0] + worldPosition.y * viewProjection.m[1][0] +
		worldPosition.z * viewProjection.m[2][0] + viewProjection.m[3][0];
	const float clipY = worldPosition.x * viewProjection.m[0][1] + worldPosition.y * viewProjection.m[1][1] +
		worldPosition.z * viewProjection.m[2][1] + viewProjection.m[3][1];
	const float clipZ = worldPosition.x * viewProjection.m[0][2] + worldPosition.y * viewProjection.m[1][2] +
		worldPosition.z * viewProjection.m[2][2] + viewProjection.m[3][2];
	const float clipW = worldPosition.x * viewProjection.m[0][3] + worldPosition.y * viewProjection.m[1][3] +
		worldPosition.z * viewProjection.m[2][3] + viewProjection.m[3][3];
	if (clipW <= 0.001f) {
		return false;
	}

	const float ndcX = clipX / clipW;
	const float ndcY = clipY / clipW;
	const float ndcZ = clipZ / clipW;
	if (ndcZ < 0.0f || ndcZ > 1.0f) {
		return false;
	}
	screenPosition = {
		origin.x + (ndcX * 0.5f + 0.5f) * size.x,
		origin.y + (-ndcY * 0.5f + 0.5f) * size.y,
	};
	return true;
}

void DrawPreviewGrid(const Camera& camera, ImDrawList* drawList, const ImVec2& origin, const ImVec2& size) {
	constexpr int kGridHalfLineCount = 10;
	constexpr float kGridSpacing = 1.0f;
	const ImU32 gridColor = IM_COL32(105, 130, 155, 100);
	const ImU32 axisXColor = IM_COL32(210, 92, 92, 175);
	const ImU32 axisZColor = IM_COL32(88, 165, 225, 175);

	drawList->PushClipRect(origin, { origin.x + size.x, origin.y + size.y }, true);
	for (int line = -kGridHalfLineCount; line <= kGridHalfLineCount; ++line) {
		const float coordinate = static_cast<float>(line) * kGridSpacing;
		ImVec2 start{};
		ImVec2 end{};
		const ImU32 color = line == 0 ? axisXColor : gridColor;
		if (ProjectToPreview({ -kGridHalfLineCount * kGridSpacing, 0.0f, coordinate }, camera, origin, size, start) &&
			ProjectToPreview({ kGridHalfLineCount * kGridSpacing, 0.0f, coordinate }, camera, origin, size, end)) {
			drawList->AddLine(start, end, color, line == 0 ? 1.5f : 1.0f);
		}

		const ImU32 perpendicularColor = line == 0 ? axisZColor : gridColor;
		if (ProjectToPreview({ coordinate, 0.0f, -kGridHalfLineCount * kGridSpacing }, camera, origin, size, start) &&
			ProjectToPreview({ coordinate, 0.0f, kGridHalfLineCount * kGridSpacing }, camera, origin, size, end)) {
			drawList->AddLine(start, end, perpendicularColor, line == 0 ? 1.5f : 1.0f);
		}
	}
	drawList->PopClipRect();
}
#endif

} // namespace

ParticlePreviewEditor::~ParticlePreviewEditor() = default;

void ParticlePreviewEditor::Initialize(DirectXCommon* dxCommon, SrvManager* srvManager) {
	dxCommon_ = dxCommon;
	srvManager_ = srvManager;
	CreateRenderTargets();

	ParticleManager* particleManager = ParticleManager::GetInstance();
	particleManager->CreateParticleGroup(
		kPreviewMeshGroupNames[0],
		"Resource/plane",
		"plane.obj",
		"Resource/particle/particle.png",
		-1000);
	particleManager->CreateParticleGroup(
		kPreviewMeshGroupNames[1],
		particleManager->Ring(),
		"Resource/particle/gradationLine.png",
		-1000);
	particleManager->CreateParticleGroup(
		kPreviewMeshGroupNames[2],
		particleManager->Cylinder(),
		"Resource/particle/gradationLine.png",
		-1000);
	particleManager->CreateParticleGroup(
		kPreviewMeshGroupNames[3],
		particleManager->Cone(),
		"Resource/particle/gradationLine.png",
		-1000);
	particleManager->CreateParticleGroup(
		kPreviewMeshGroupNames[4],
		particleManager->Sphere(),
		"Resource/particle/gradationLine.png",
		-1000);
	for (size_t index = 0; index < kPreviewMeshCount; ++index) {
		particleManager->SetGroupEditorOnly(kPreviewMeshGroupNames[index], true);
	}
	previewGroupName_ = kPreviewMeshGroupNames[previewMeshIndex_];

	camera_ = std::make_unique<Camera>();
	camera_->SetAspectRatio(static_cast<float>(kPreviewWidth) / static_cast<float>(kPreviewHeight));
	camera_->SetNearClip(0.1f);
	camera_->SetFarClip(1000.0f);
	ResetPreviewCamera();

	Transform transform{};
	transform.scale = { 1.0f, 1.0f, 1.0f };
	transform.rotate = { 0.0f, 0.0f, 0.0f };
	transform.translate = { 0.0f, 0.0f, 0.0f };
	emitter_ = std::make_unique<ParticleEmitter>();
	emitter_->Initialize(previewGroupName_, transform, 8, 0.1f);
	if (std::filesystem::exists("Resource/Particle/test.csv")) {
		emitter_->LoadParticle("Resource/Particle/test.csv");
	}
}

void ParticlePreviewEditor::Update() {
	DrawWindow();
	if (isOpen_ && isPlaying_ && emitter_) {
		emitter_->Update();
	}
}

void ParticlePreviewEditor::Render() {
	if (!isOpen_ || !colorResource_ || !depthResource_ || !camera_) {
		return;
	}

	ID3D12GraphicsCommandList* commandList = dxCommon_->GetCommandList();
	TransitionColorTarget(D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
	commandList->OMSetRenderTargets(1, &colorRtvHandle_, FALSE, &depthDsvHandle_);
	const float clearColor[] = { 0.025f, 0.035f, 0.055f, 1.0f };
	commandList->ClearRenderTargetView(colorRtvHandle_, clearColor, 0, nullptr);
	commandList->ClearDepthStencilView(depthDsvHandle_, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);

	D3D12_VIEWPORT viewport{};
	viewport.Width = static_cast<float>(kPreviewWidth);
	viewport.Height = static_cast<float>(kPreviewHeight);
	viewport.MinDepth = 0.0f;
	viewport.MaxDepth = 1.0f;
	D3D12_RECT scissor{ 0, 0, static_cast<LONG>(kPreviewWidth), static_cast<LONG>(kPreviewHeight) };
	commandList->RSSetViewports(1, &viewport);
	commandList->RSSetScissorRects(1, &scissor);
	ParticleManager::GetInstance()->DrawGroup(previewGroupName_, *camera_);
	TransitionColorTarget(D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

	// ImGui はバックバッファへ描画するため、描画先を戻す。
	D3D12_CPU_DESCRIPTOR_HANDLE backBufferRtv = dxCommon_->GetBackBufferRTVHandle();
	commandList->OMSetRenderTargets(1, &backBufferRtv, FALSE, nullptr);
}

void ParticlePreviewEditor::CreateRenderTargets() {
	ID3D12Device* device = dxCommon_->GetDevice();

	D3D12_HEAP_PROPERTIES heapProperties{};
	heapProperties.Type = D3D12_HEAP_TYPE_DEFAULT;

	D3D12_RESOURCE_DESC colorDesc{};
	colorDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
	colorDesc.Width = kPreviewWidth;
	colorDesc.Height = kPreviewHeight;
	colorDesc.DepthOrArraySize = 1;
	colorDesc.MipLevels = 1;
	colorDesc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
	colorDesc.SampleDesc.Count = 1;
	colorDesc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
	colorDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
	D3D12_CLEAR_VALUE colorClear{};
	colorClear.Format = colorDesc.Format;
	colorClear.Color[3] = 1.0f;
	HRESULT hr = device->CreateCommittedResource(
		&heapProperties, D3D12_HEAP_FLAG_NONE, &colorDesc,
		D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, &colorClear,
		IID_PPV_ARGS(&colorResource_));
	assert(SUCCEEDED(hr));

	const UINT rtvSize = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
	colorRtvHandle_ = dxCommon_->GetRtvHeap()->GetCPUDescriptorHandleForHeapStart();
	colorRtvHandle_.ptr += static_cast<SIZE_T>(kPreviewRtvIndex) * rtvSize;
	device->CreateRenderTargetView(colorResource_.Get(), nullptr, colorRtvHandle_);

	const uint32_t srvIndex = srvManager_->Allocate(1);
	srvManager_->CreateSRVforTexture2D(srvIndex, colorResource_.Get(), colorDesc.Format, 1);
	colorSrvHandle_ = srvManager_->GetGPUDescriptorHandle(srvIndex);

	D3D12_RESOURCE_DESC depthDesc{};
	depthDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
	depthDesc.Width = kPreviewWidth;
	depthDesc.Height = kPreviewHeight;
	depthDesc.DepthOrArraySize = 1;
	depthDesc.MipLevels = 1;
	depthDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
	depthDesc.SampleDesc.Count = 1;
	depthDesc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
	depthDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
	D3D12_CLEAR_VALUE depthClear{};
	depthClear.Format = depthDesc.Format;
	depthClear.DepthStencil.Depth = 1.0f;
	depthClear.DepthStencil.Stencil = 0;
	hr = device->CreateCommittedResource(
		&heapProperties, D3D12_HEAP_FLAG_NONE, &depthDesc,
		D3D12_RESOURCE_STATE_DEPTH_WRITE, &depthClear,
		IID_PPV_ARGS(&depthResource_));
	assert(SUCCEEDED(hr));

	const UINT dsvSize = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);
	depthDsvHandle_ = dxCommon_->GetDsvHeap()->GetCPUDescriptorHandleForHeapStart();
	depthDsvHandle_.ptr += static_cast<SIZE_T>(kPreviewDsvIndex) * dsvSize;
	device->CreateDepthStencilView(depthResource_.Get(), nullptr, depthDsvHandle_);
}

void ParticlePreviewEditor::DrawWindow() {
#ifdef USE_IMGUI
	if (!isOpen_) {
		ImGui::Begin("Editor Tools");
		if (ImGui::Button("Open Particle Preview")) {
			isOpen_ = true;
		}
		ImGui::End();
		return;
	}

	ImGui::SetNextWindowSize(ImVec2(900.0f, 650.0f), ImGuiCond_FirstUseEver);
	if (!ImGui::Begin("Particle Preview", &isOpen_)) {
		ImGui::End();
		return;
	}

	ImGui::BeginChild("PreviewViewport", ImVec2(530.0f, 0.0f), true);
	ImGui::TextUnformatted("3D Preview");
	const ImVec2 previewImagePosition = ImGui::GetCursorScreenPos();
	const ImVec2 previewImageSize(static_cast<float>(kPreviewWidth), static_cast<float>(kPreviewHeight));
	ImGui::Image(reinterpret_cast<ImTextureID>(colorSrvHandle_.ptr),
		previewImageSize);
	if (camera_) {
		DrawPreviewGrid(*camera_, ImGui::GetWindowDrawList(), previewImagePosition, previewImageSize);
	}
	const bool isViewportHovered = ImGui::IsItemHovered();
	if (isViewportHovered) {
		UpdatePreviewCameraControls();
	}
	ImGui::TextDisabled("Wheel: zoom / Middle drag: rotate / Shift + Middle drag: pan");
	ImGui::EndChild();

	ImGui::SameLine();
	ImGui::BeginChild("PreviewSettings", ImVec2(0.0f, 0.0f), true);
	if (ImGui::Button(isPlaying_ ? "Pause" : "Play")) {
		isPlaying_ = !isPlaying_;
	}
	ImGui::SameLine();
	if (ImGui::Button("Emit Once") && emitter_) {
		emitter_->Emit();
	}
	ImGui::SameLine();
	if (ImGui::Button("Reset Camera")) {
		ResetPreviewCamera();
	}
	ImGui::Separator();
	ImGui::TextUnformatted("Preview Mesh");
	if (ImGui::Combo("Mesh", &previewMeshIndex_, kPreviewMeshLabels, static_cast<int>(kPreviewMeshCount))) {
		previewGroupName_ = kPreviewMeshGroupNames[previewMeshIndex_];
		if (emitter_) {
			emitter_->SetActive(previewGroupName_);
			// メッシュを選択した瞬間に見た目を確認できるよう、新しいグループへ発生させる。
			emitter_->Emit();
		}
	}
	ImGui::Separator();
	ImGui::TextUnformatted("Particle Settings");
	if (emitter_) {
		emitter_->Editor(false, false);
	}
	ImGui::EndChild();
	ImGui::End();
#endif
}

void ParticlePreviewEditor::UpdatePreviewCamera() {
	if (!camera_) {
		return;
	}
	camera_->Update();
}

void ParticlePreviewEditor::UpdatePreviewCameraControls() {
	if (!camera_) {
		return;
	}

	// Camera::DebugCameraUpdate と同じ操作体系を、プレビュー領域に限定して適用する。
	Input* input = Input::GetInstance();
	const LONG mouseX = input->GetMouseX();
	const LONG mouseY = input->GetMouseY();
	const LONG mouseWheel = input->GetMouseWheel();
	Vector3 translate = camera_->GetTranslate();
	Vector3 rotate = camera_->GetRotate();
	const Matrix4x4& worldMatrix = camera_->GetWorldMatrix();

	if (mouseWheel != 0) {
		const Vector3 forward = { worldMatrix.m[2][0], worldMatrix.m[2][1], worldMatrix.m[2][2] };
		constexpr float kZoomSpeed = 0.05f;
		translate += forward * (mouseWheel * kZoomSpeed);
	}

	if (input->IsMouseButtonPressed(2)) {
		if (input->PushKey(DIK_LSHIFT)) {
			const Vector3 right = { worldMatrix.m[0][0], worldMatrix.m[0][1], worldMatrix.m[0][2] };
			const Vector3 up = { worldMatrix.m[1][0], worldMatrix.m[1][1], worldMatrix.m[1][2] };
			constexpr float kPanSpeed = 0.05f;
			translate += (-right * static_cast<float>(mouseX) + up * static_cast<float>(mouseY)) * kPanSpeed;
		} else {
			constexpr float kRotateSpeed = 0.005f;
			rotate.y += mouseX * kRotateSpeed;
			rotate.x += mouseY * kRotateSpeed;
		}
	}

	camera_->SetTranslate(translate);
	camera_->SetRotate(rotate);
	UpdatePreviewCamera();
}

void ParticlePreviewEditor::ResetPreviewCamera() {
	if (!camera_) {
		return;
	}
	// グリッドと発生位置を最初から見渡せる、少し上方からの初期位置。
	camera_->SetTranslate({ 0.0f, 5.0f, -10.0f });
	camera_->SetRotate({ -0.4f, 0.0f, 0.0f });
	UpdatePreviewCamera();
}

void ParticlePreviewEditor::TransitionColorTarget(D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after) {
	D3D12_RESOURCE_BARRIER barrier{};
	barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
	barrier.Transition.pResource = colorResource_.Get();
	barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
	barrier.Transition.StateBefore = before;
	barrier.Transition.StateAfter = after;
	dxCommon_->GetCommandList()->ResourceBarrier(1, &barrier);
}
