#include "LevelObjectFactory.h"

#include <algorithm>
#include "Level.h"

#include "CameraComponent.h"
#include "ColliderComponent.h"
#include "FighterJet.h"
#include "EnemySpawnerComponent.h"
#include "EasingComponent.h"
#include "LevelEditorCommon.h"
#include "ModelRendererComponent.h"
#include "ObjectRailMovementComponent.h"
#include "ParticleComponent.h"
#include "TrailComponent.h"
#include "SoundComponent.h"
#include "RailCamera.h"
#include "RailPointComponent.h"
#include "RectTransformComponent.h"
#include "SpriteRendererComponent.h"
#include "Sprite.h"
#include "TextRendererComponent.h"
#include "buttonComponent.h"

namespace {

bool HasComponent(const ObjectData& objectData, const char* componentName) {
	return std::find(objectData.components.begin(), objectData.components.end(), componentName) != objectData.components.end();
}

void ConfigureModelRenderer(ModelRendererComponent& renderer, ObjectData& objectData, const std::string& fallbackModel) {
	LevelEditorCommon::ConfigureBuildingLod(renderer, objectData);
	if (!renderer.HasLod()) {
		renderer.SetModel(objectData.file_name.empty() ? fallbackModel : objectData.file_name);
	}
	renderer.SetMaxDrawDistance(objectData.maxDrawDistance);
	renderer.SetOutlineEnabled(objectData.modelOutlineEnabled);
	renderer.SetOutlineThickness(objectData.modelOutlineThickness);
	renderer.SetOutlineColor(objectData.modelOutlineColor);
	renderer.SetColorOverrideEnabled(objectData.modelColorOverrideEnabled);
	renderer.SetColorOverride(objectData.modelColorOverride);
	renderer.SetColorOverrideUnlit(objectData.modelColorOverrideUnlit);
	renderer.SetToonShadingEnabled(objectData.modelToonShading);
	renderer.SetMotionBlurEnabled(objectData.modelMotionBlurEnabled);
	renderer.SetTextureOverride(objectData.modelTextureOverride);

	// レールカメラ制御点のモデルはエディタでのみ可視にする。
	// Release では GameObject 自体を無効化せず、レールやカメラの制御には使い続ける。
#ifndef USE_IMGUI
	const bool isRail = objectData.type == "RAIL" || objectData.type == "rail";
	if (isRail || HasComponent(objectData, "RailPoint")) {
		renderer.SetEnabled(false);
	}
#endif
}

void ConfigureRailMovement(GameObject& gameObject, const ObjectData& objectData) {
	if (!HasComponent(objectData, "ObjectRailMovement")) {
		return;
	}

	auto* railMovement = gameObject.AddComponent<ObjectRailMovementComponent>();
	railMovement->Configure(objectData.objectRailPoints, objectData.objectRailSpeed,
		objectData.objectRailLoop, objectData.objectRailOrientToPath, objectData.objectRailPlayOnStart,
		objectData.objectRailPointRotations, objectData.objectRailUsePointRotations);
}

void ConfigureRectTransform(GameObject& gameObject, const ObjectData& objectData) {
	auto* rectTransform = gameObject.AddComponent<RectTransformComponent>();
	rectTransform->SetPosition(objectData.rectPosition);
	rectTransform->SetRotation(objectData.rectRotation);
	rectTransform->SetScale(objectData.rectScale);
}

void ConfigureEasing(GameObject& gameObject, const ObjectData& objectData) {
	if (!HasComponent(objectData, "Easing")) {
		return;
	}
	gameObject.AddComponent<EasingComponent>()->Configure(objectData.easings);
}

void ConfigureParticle(GameObject& gameObject, const ObjectData& objectData) {
	if (!HasComponent(objectData, "Particle")) {
		return;
	}
	gameObject.AddComponent<ParticleComponent>()->Configure(
		objectData.particles.empty() ? std::vector<ParticleComponentData>{ objectData.particle } : objectData.particles);
}

void ConfigureTrail(GameObject& gameObject, const ObjectData& objectData) {
	if (!HasComponent(objectData, "Trail")) {
		return;
	}
	gameObject.AddComponent<TrailComponent>()->Configure(objectData.trails);
}

} // namespace

void LevelObjectFactory::CreateObjects(std::vector<ObjectData>& objectDataList,
	RailCamera& railCamera,
	float spawnDistance,
	std::vector<std::unique_ptr<GameObject>>& destination,
	CameraComponent*& sceneCamera,
	GameObject*& sceneCameraObject) {
	CreateObjects(objectDataList, &railCamera, spawnDistance, destination, sceneCamera, sceneCameraObject);
}

void LevelObjectFactory::CreateObjects(std::vector<ObjectData>& objectDataList,
	RailCamera* railCamera, float spawnDistance,
	std::vector<std::unique_ptr<GameObject>>& destination,
	CameraComponent*& sceneCamera, GameObject*& sceneCameraObject) {
	// 起動範囲は ObjectData ごとに保存する。引数は既存の呼び出し互換用。
	(void)spawnDistance;
	for (ObjectData& objectData : objectDataList) {
		const bool isMesh = objectData.type == "MESH" || objectData.type == "mesh";
		const bool isRail = objectData.type == "RAIL" || objectData.type == "rail";
		const bool isSpawner = objectData.type == "SPAWNER" || objectData.type == "spawner";
		const bool isEmpty = objectData.type == "EMPTY" || objectData.type == "empty";
		if (!isMesh && !isRail && !isSpawner && !isEmpty) {
			continue;
		}
		if (!railCamera && (isRail || isSpawner || HasComponent(objectData, "EnemySpawner"))) continue;

		if (isRail) {
			railCamera->AddPoint(objectData.transform.translate, objectData.transform.rotate);
		}

		auto gameObject = std::make_unique<GameObject>(objectData.name);
		gameObject->GetTransformComponent()->SetTransform(objectData.transform);

		if (isMesh) {
			ConfigureModelRenderer(*gameObject->AddComponent<ModelRendererComponent>(), objectData, "cube.gltf");
			ConfigureRailMovement(*gameObject, objectData);
		} else if (isRail) {
			ConfigureModelRenderer(*gameObject->AddComponent<ModelRendererComponent>(), objectData, "rail.obj");
			gameObject->AddComponent<RailPointComponent>();
			ConfigureRailMovement(*gameObject, objectData);
		} else if (isSpawner) {
			ConfigureModelRenderer(*gameObject->AddComponent<ModelRendererComponent>(), objectData, "cube.gltf");
			auto* spawner = gameObject->AddComponent<EnemySpawnerComponent>();
			spawner->Configure(objectData.spawnDataList, objectData.spawnDistance, railCamera);
			ConfigureRailMovement(*gameObject, objectData);
		} else {
			if (HasComponent(objectData, "ModelRenderer")) {
				ConfigureModelRenderer(*gameObject->AddComponent<ModelRendererComponent>(), objectData, "cube.gltf");
			}
			if (HasComponent(objectData, "RectTransform")) {
				ConfigureRectTransform(*gameObject, objectData);
			}
			if (HasComponent(objectData, "Collider")) {
				auto* collider = gameObject->AddComponent<ColliderComponent>();
				collider->SetSize(objectData.colliderSize);
				collider->SetCenterOffset(objectData.colliderCenterOffset);
			}
			if (HasComponent(objectData, "SpriteRenderer")) {
				if (!gameObject->GetComponent<RectTransformComponent>()) {
					ConfigureRectTransform(*gameObject, objectData);
				}
				auto* spriteRenderer = gameObject->AddComponent<SpriteRendererComponent>();
				spriteRenderer->SetRadialGauge(objectData.radialGauge);
				spriteRenderer->SetTexture(objectData.sprite_file_name.empty() ? "Resource/title/title.png" : objectData.sprite_file_name);
				spriteRenderer->SetSize(objectData.spriteSize);
				spriteRenderer->SetEmissive(objectData.spriteEmissiveColor, objectData.spriteEmissiveIntensity);
				spriteRenderer->SetColor(objectData.spriteColor);
				spriteRenderer->SetUVScale(objectData.spriteUVScale);
				spriteRenderer->SetUVOffset(objectData.spriteUVOffset);
				spriteRenderer->SetUVRotation(objectData.spriteUVRotation);
				spriteRenderer->SetEnablePostEffect(objectData.spriteEnablePostEffect);
			}
			if (HasComponent(objectData, "TextRenderer")) {
				if (!gameObject->GetComponent<RectTransformComponent>()) {
					ConfigureRectTransform(*gameObject, objectData);
				}
				auto* textRenderer = gameObject->AddComponent<TextRendererComponent>();
				textRenderer->SetText(objectData.text);
				textRenderer->SetFontFamilyUtf8(objectData.textFontFamily);
				textRenderer->SetFontSize(objectData.textFontSize);
				textRenderer->SetColor(objectData.textColor);
				textRenderer->SetMaxWidth(objectData.textMaxWidth);
				textRenderer->SetBold(objectData.textBold);
				textRenderer->SetOutlineEnabled(objectData.textOutlineEnabled);
				textRenderer->SetOutlineThickness(objectData.textOutlineThickness);
				textRenderer->SetOutlineColor(objectData.textOutlineColor);
				textRenderer->SetEmissive(objectData.textEmissiveColor, objectData.textEmissiveIntensity);
				textRenderer->SetCharacterSpacing(objectData.textCharacterSpacing);
				textRenderer->SetEnablePostEffect(objectData.textEnablePostEffect);
				textRenderer->SetMeshOffsets(objectData.textMeshOffsets);
			}
			if (HasComponent(objectData, "RailPoint")) {
				gameObject->AddComponent<RailPointComponent>();
			}
			ConfigureRailMovement(*gameObject, objectData);
			if (HasComponent(objectData, "Camera")) {
				auto* camera = gameObject->AddComponent<CameraComponent>();
				if (!sceneCamera) {
					sceneCamera = camera;
					sceneCameraObject = gameObject.get();
				}
			}
			if (HasComponent(objectData, "EnemySpawner")) {
				auto* spawner = gameObject->AddComponent<EnemySpawnerComponent>();
				spawner->Configure(objectData.spawnDataList, objectData.spawnDistance, railCamera);
			}
			if (HasComponent(objectData, "FighterJet")) {
				auto* enemy = gameObject->AddComponent<FighterJet>();
				enemy->SetTransform(objectData.transform);
			}
			if (HasComponent(objectData, "Button")) {
				if (!gameObject->GetComponent<RectTransformComponent>()) {
					ConfigureRectTransform(*gameObject, objectData);
				}

				auto* button = gameObject->AddComponent<ButtonComponent>();
				const auto* rect = gameObject->GetComponent<RectTransformComponent>();

				button->SetPosition(rect->GetPosition());
				button->SetRotation(objectData.buttonRotation);
				button->SetSize(objectData.buttonSize);
			}
		}

		ConfigureEasing(*gameObject, objectData);
		ConfigureParticle(*gameObject, objectData);
		ConfigureTrail(*gameObject, objectData);
		if (HasComponent(objectData, "Sound")) {
			gameObject->AddComponent<SoundComponent>(objectData.sound);
		}

		gameObject->SetActive(objectData.active);
		gameObject->SetEnablePostEffect(objectData.enablePostEffect);
		gameObject->Initialize();
		destination.push_back(std::move(gameObject));
	}
}

bool ObjectTemplate::Load(const std::string& name, std::string* error) {
	loaded_ = false;
	if (error) error->clear();
	const auto fail = [error](const char* message) {
		if (error) *error = message;
		return false;
	};
	if (name.empty() || !std::all_of(name.begin(), name.end(), [](unsigned char c) {
		return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
			(c >= '0' && c <= '9') || c == '_' || c == '-';
	})) return fail("Invalid template name.");

	const std::string relativeName = "object_templates/" + name;
	std::ifstream input("Resource/levels/" + relativeName + ".json");
	if (!input) return fail("Template file not found.");
	try {
		const auto json = nlohmann::json::parse(input);
		if (!json.is_object() || json.value("name", std::string{}) != "scene" ||
			!json.contains("objects") || !json["objects"].is_array() || json["objects"].size() != 1 ||
			!json["objects"][0].is_object() || !json["objects"][0].contains("type") ||
			!json["objects"][0]["type"].is_string()) return fail("Invalid template file.");
		Level level;
		try {
			level.LoadJson(relativeName);
		} catch (...) {
			delete level.GetLevelData();
			throw;
		}
		std::unique_ptr<LevelData> data(level.GetLevelData());
		if (!data || data->objects.size() != 1) return fail("Unsupported template object.");
		data_ = std::move(data->objects.front());
		loaded_ = true;
		return true;
	} catch (const std::exception&) {
		return fail("Could not read template file.");
	}
}

std::unique_ptr<GameObject> ObjectTemplate::Instantiate(const std::string& name,
	const Transform* transform, RailCamera* railCamera) const {
	if (!loaded_) return nullptr;
	std::vector<ObjectData> data{ data_ };
	if (!name.empty()) data.front().name = name;
	if (transform) data.front().transform = *transform;
	std::vector<std::unique_ptr<GameObject>> objects;
	CameraComponent* camera = nullptr;
	GameObject* cameraObject = nullptr;
	LevelObjectFactory::CreateObjects(data, railCamera, 0.0f, objects, camera, cameraObject);
	return objects.empty() ? nullptr : std::move(objects.front());
}
