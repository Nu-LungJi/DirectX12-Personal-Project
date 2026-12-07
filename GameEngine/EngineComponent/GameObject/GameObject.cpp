#include "GameObject.h"
ENGINE_USE

GameObject::GameObject() {
    m_Transform.m_Owner = this;
}

void GameObject::Update(const float& DT) {
    m_FrameComponentCount = m_Components.size();

    for (size_t I = 0; I < m_FrameComponentCount; ++I) {
        if (Is_DestroyRequested()) break;
        m_Components[I]->Update(DT);
    }
}

void GameObject::Late_Update(const float& DT) {
    for (size_t I = 0; I < m_FrameComponentCount; ++I) {
        if (Is_DestroyRequested()) break;
        m_Components[I]->Late_Update(DT);
    }
}

