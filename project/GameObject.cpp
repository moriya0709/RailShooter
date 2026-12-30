#include "GameObject.h"

void GameObject::SetActive(bool active) {
    if (activeSelf_ == active) {
        return;
    }

    activeSelf_ = active;

    if (!activeSelf_) {
        for (auto& component : components_) {
            component->OnDisable();
        }
    }
}
