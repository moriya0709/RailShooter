#include "GameObject.h"

void GameObject::SetActive(bool active) {
    if (activeSelf_ == active) {
        return;
    }

    activeSelf_ = active;

    for (auto& component : components_) {
        if (activeSelf_) {
            component->OnEnable();
        } else {
            component->OnDisable();
        }
    }
}
