#pragma once

#include <cstddef>
#include <memory>
#include <vector>

#include "CommonStructs.h"

class GameObject;
class Level;
class Player;
class ColliderComponent;
class ModelRendererComponent;
class SpriteRendererComponent;
class RailCamera;
struct OBB;

namespace LevelEditorCommon {

void DrawRadialGaugeInspector(SpriteRendererComponent& sprite, ObjectData* objectData);

void DrawObjectTemplates(Level& level, std::vector<std::unique_ptr<GameObject>>& levelObjects,
	GameObject*& selectedObject, RailCamera& railCamera);

// Moves an object immediately before or after another hierarchy entry. Runtime
// objects and their serialized ObjectData are moved together so Draw2D and
// SaveJson keep using the same order.
bool MoveLevelObject(Level& level, std::vector<std::unique_ptr<GameObject>>& levelObjects,
	size_t sourceIndex, size_t targetIndex, bool placeAfter);

// Shared toolbar for every level-editing scene. Keeping it here prevents UI drift.
void DrawToolbar(Level& level, const std::vector<std::unique_ptr<GameObject>>& levelObjects,
	char* levelFileName, size_t levelFileNameCapacity);

// Draws the city-generation controls and appends the generated buildings to the level.
// The generated objects use random positions within the user-specified 3D bounds.
void DrawCityGenerator(Level& level, std::vector<std::unique_ptr<GameObject>>& levelObjects,GameObject*& selectedObject);

std::vector<std::string> GetCityBuildingModelsL();
std::vector<std::string> GetCityBuildingModelsM();
std::vector<std::string> GetCityBuildingModelsS();
std::vector<std::string> GetModelsFromDirectory(const std::string& directoryPath);


// Applies saved LOD settings. Legacy objects in the city group also receive the
// conventional city/Higth, city/Medium and city/Low variants automatically.
void ConfigureBuildingLod(ModelRendererComponent& renderer, ObjectData& objectData);
// Draws and persists the per-object LOD controls in the shared inspector.
void DrawBuildingLodInspector(ModelRendererComponent& renderer, ObjectData& objectData);

// Copies runtime editor state to LevelData before serializing it to JSON.
void SaveLevel(Level& level, const std::vector<std::unique_ptr<GameObject>>& levelObjects,
	const char* fileName);

// Runs the common player/enemy collision checks used by gameplay-like scenes.
// A ColliderComponent, when attached, overrides the legacy Player/Enemy OBB.
void UpdateEnemyCollisions(Player& player,
	const std::vector<std::unique_ptr<GameObject>>& spawnedEnemies,
	const std::vector<std::unique_ptr<GameObject>>& levelObjects);
OBB GetColliderOBB(const GameObject* object, const OBB& fallback);
// Draws the shared collider property UI and mirrors changed values into level data.
void DrawColliderInspector(ColliderComponent& collider, ObjectData& objectData);

// Shows removal controls for optional editor-added components and also removes
// their serialized names, so the change persists when the level is saved.
void DrawComponentRemovalInspector(GameObject& object, ObjectData& objectData);

}
