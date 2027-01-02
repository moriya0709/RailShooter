#pragma once
#include <vector>
#include <memory>
#include <string>
#include <unordered_map>
#include <typeindex>
#include <type_traits>
#include <utility>
#include <algorithm>
#include "Component.h"
#include "TransformComponent.h"

// シーンに配置する最小単位。Transform は必ず 1 つ持ち、機能は
// Component として後から追加する（Unity の GameObject と同じ使い方）。
class GameObject {
public:
	explicit GameObject(std::string name = "GameObject") : name_(std::move(name)) {
		GetRegistry().push_back(this);
		transform_ = AddComponent<TransformComponent>();
	}

	GameObject(const GameObject&) = delete;
	GameObject& operator=(const GameObject&) = delete;
	GameObject(GameObject&&) = delete;
	GameObject& operator=(GameObject&&) = delete;
	~GameObject() {
		auto& registry = GetRegistry();
		std::erase(registry, this);
	}

	const std::string& GetName() const { return name_; }
	void SetName(std::string name) { name_ = std::move(name); }

	// Returns the first live GameObject with this name, or nullptr when absent.
	// Names are not required to be unique; use FindAllByName when every match is needed.
	static GameObject* FindByName(const std::string& name) {
		const auto& registry = GetRegistry();
		const auto found = std::find_if(registry.begin(), registry.end(),
			[&name](const GameObject* object) { return object->GetName() == name; });
		return found != registry.end() ? *found : nullptr;
	}

	static std::vector<GameObject*> FindAllByName(const std::string& name) {
		std::vector<GameObject*> results;
		for (GameObject* object : GetRegistry()) {
			if (object->GetName() == name) {
				results.push_back(object);
			}
		}
		return results;
	}

	void SetActive(bool active);
	void SetGroupActive(bool active);
	bool IsActive() const { return activeSelf_ && groupActive_; }
	bool IsGroupActive() const { return groupActive_; }
	// true のとき、このオブジェクトの可視ピクセルだけにポストエフェクトを適用する。
	void SetEnablePostEffect(bool enabled) { enablePostEffect_ = enabled; }
	bool IsPostEffectEnabled() const { return enablePostEffect_; }

	TransformComponent* GetTransformComponent() { return transform_; }
	const TransformComponent* GetTransformComponent() const { return transform_; }

	// 後方互換用。Start 前に何度呼んでも一度だけ開始する。
	void Initialize() {
		if (started_) {
			return;
		}

		started_ = true;
		for (size_t index = 0; index < components_.size(); ++index) {
			if (components_[index]->IsEnabled()) {
				components_[index]->StartIfNeeded();
			}
		}
	}

	void Update() {
		if (!IsActive()) {
			return;
		}
		Initialize();
		std::vector<Component*> updateComponents;
		updateComponents.reserve(components_.size());
		for (size_t index = 0; index < components_.size(); ++index) {
			if (components_[index]->IsEnabled()) {
				components_[index]->StartIfNeeded();
				updateComponents.push_back(components_[index].get());
			}
		}
		std::stable_sort(updateComponents.begin(), updateComponents.end(),
			[](const Component* lhs, const Component* rhs) {
				return lhs->GetUpdateOrder() < rhs->GetUpdateOrder();
			});
		for (Component* component : updateComponents) {
			component->Update();
		}
	}

	void Draw() {
		if (!IsActive()) {
			return;
		}
		Initialize();
		for (size_t index = 0; index < components_.size(); ++index) {
			if (components_[index]->IsEnabled()) {
				components_[index]->StartIfNeeded();
			}
			if (components_[index]->IsEnabled()) {
				components_[index]->Draw();
			}
		}
	}

	void DrawShadow() {
		if (!IsActive()) {
			return;
		}
		Initialize();
		for (const auto& component : components_) {
			if (component->IsEnabled()) {
				component->StartIfNeeded();
				component->DrawShadow();
			}
		}
	}

	// 通常シーンを描いた後、深度テストを使って可視部分だけをマスクへ描く。
	void DrawPostEffectMask() {
		if (!IsActive() || !enablePostEffect_) {
			return;
		}
		Initialize();
		for (const auto& component : components_) {
			if (component->IsEnabled()) {
				component->StartIfNeeded();
				component->DrawPostEffectMask();
			}
		}
	}

	// 同じ型の Component は 1 つだけ保持する。
	// Transform はコンストラクタで自動追加されるため、以前どおり
	// AddComponent<TransformComponent>() と書いても同じ Transform を返す。
	template <class T, typename... Args>
	T* AddComponent(Args&&... args) {
		static_assert(std::is_base_of_v<Component, T>, "T must derive from Component");

		if (auto* existing = GetComponent<T>()) {
			return existing;
		}

		auto comp = std::make_unique<T>(std::forward<Args>(args)...);
		comp->SetGameObject(this);
		T* rawPtr = comp.get();
		components_.push_back(std::move(comp));
		componentMap_[typeid(T)] = rawPtr;

		// Awake はアタッチ直後、Start は GameObject の開始後に呼ぶ。
		rawPtr->Awake();
		if (started_ && rawPtr->IsEnabled()) {
			rawPtr->StartIfNeeded();
		}
		return rawPtr;
	}

	template <class T>
	T* GetComponent() {
		auto it = componentMap_.find(typeid(T));
		if (it != componentMap_.end()) {
			return static_cast<T*>(it->second);
		}
		for (const auto& component : components_) {
			if (auto* result = dynamic_cast<T*>(component.get())) {
				return result;
			}
		}
		return nullptr;
	}

	template <class T>
	const T* GetComponent() const {
		auto it = componentMap_.find(typeid(T));
		if (it != componentMap_.end()) {
			return static_cast<const T*>(it->second);
		}
		for (const auto& component : components_) {
			if (auto* result = dynamic_cast<const T*>(component.get())) {
				return result;
			}
		}
		return nullptr;
	}

	// Transform は GameObject の必須コンポーネントなので削除不可。
	// それ以外は実行中でも安全に取り外せ、次回の Update / Draw から除外される。
	template <class T>
	bool RemoveComponent() {
		static_assert(std::is_base_of_v<Component, T>, "T must derive from Component");
		if constexpr (std::is_same_v<T, TransformComponent>) {
			return false;
		}

		const auto mapIt = componentMap_.find(typeid(T));
		if (mapIt == componentMap_.end()) {
			return false;
		}

		Component* component = mapIt->second;
		componentMap_.erase(mapIt);
		const auto componentIt = std::find_if(components_.begin(), components_.end(),
			[component](const std::unique_ptr<Component>& candidate) {
				return candidate.get() == component;
			});
		if (componentIt == components_.end()) {
			return false;
		}
		components_.erase(componentIt);
		return true;
	}

private:
	static std::vector<GameObject*>& GetRegistry() {
		static std::vector<GameObject*> registry;
		return registry;
	}

	std::string name_;
	bool activeSelf_ = true;
	bool groupActive_ = true;
	bool enablePostEffect_ = true;
	bool started_ = false;
	TransformComponent* transform_ = nullptr;
	std::vector<std::unique_ptr<Component>> components_;
	std::unordered_map<std::type_index, Component*> componentMap_;

	// アクティブ状態が変化した時
	void NotifyActiveChanged(bool wasActive);
};
