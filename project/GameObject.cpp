#include "GameObject.h"

void GameObject::SetActive(bool active) {
    bool wasActive = IsActive();

    activeSelf_ = active;

    NotifyActiveChanged(wasActive);
}

void GameObject::SetGroupActive(bool active) {
    bool wasActive = IsActive();
    groupActive_ = active;

    NotifyActiveChanged(wasActive);
}

void GameObject::NotifyActiveChanged(bool wasActive) {
    if (wasActive == IsActive()) {
        return;
    }

    for (auto& component : components_) {
        if (IsActive()) {
            component->OnEnable();
        } else {
            component->OnDisable();
        }
    }
}
