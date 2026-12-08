#pragma once

#include <memory>
#include <vector>

#include "CommonStructs.h"
#include "GameObject.h"

class CameraComponent;
class RailCamera;

// Shared construction point for GameObjects and components stored in level JSON.
class LevelObjectFactory {
public:
	static void CreateObjects(std::vector<ObjectData>& objectDataList,
		RailCamera& railCamera,
		float spawnDistance,
		std::vector<std::unique_ptr<GameObject>>& destination,
		CameraComponent*& sceneCamera,
		GameObject*& sceneCameraObject);
	static void CreateObjects(std::vector<ObjectData>& objectDataList,
		RailCamera* railCamera, float spawnDistance,
		std::vector<std::unique_ptr<GameObject>>& destination,
		CameraComponent*& sceneCamera, GameObject*& sceneCameraObject);
};

// Load once and instantiate as often as needed. Reload explicitly to pick up edits.
class ObjectTemplate {
public:
	bool Load(const std::string& name, std::string* error = nullptr);
	bool IsLoaded() const { return loaded_; }
	std::unique_ptr<GameObject> Instantiate(const std::string& name = {},
		const Transform* transform = nullptr, RailCamera* railCamera = nullptr) const;
private:
	ObjectData data_{};
	bool loaded_ = false;
};
