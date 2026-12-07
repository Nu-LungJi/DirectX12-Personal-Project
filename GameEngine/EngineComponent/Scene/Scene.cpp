#include "Scene.h"
ENGINE_USE

GameObject& Scene::Create_Object(std::string Name, ObjectID ParentID) {
    if (ParentID != InvalidObjectID && Find_Object(ParentID) == nullptr)
        throw std::invalid_argument("Scene parent does not exist");

    if (m_NextObjectID == InvalidObjectID)
        throw std::overflow_error("Scene object IDs exhausted");

    auto Object = std::make_unique<GameObject>();
    Object->m_ID = m_NextObjectID++;
    Object->m_ParentID = ParentID;
    Object->m_Name = std::move(Name);

    auto& Destination = m_FrameInProgress ? m_PendingObjects : m_Objects;
    GameObject& Result = *Object;
    Destination.push_back(std::move(Object));

    Mark_Dirty();
    return Result;
}

GameObject* Scene::Find_Object(ObjectID ID) noexcept {
    if (ID == InvalidObjectID)
        return nullptr;

    const auto FindIn = [ID](const auto& Objects) -> GameObject* {
        for (const auto& Object : Objects) {
            if (Object->Get_ID() == ID && !Object->Is_DestroyRequested())
                return Object.get();
        }
        return nullptr;
    };

    if (auto* Object = FindIn(m_Objects))
        return Object;

    return FindIn(m_PendingObjects);
}

void Scene::Update(const float& DT) {
    if (!m_PendingObjects.empty()) {
        m_Objects.reserve(m_Objects.size() + m_PendingObjects.size());

        for (auto& Object : m_PendingObjects)
            m_Objects.push_back(std::move(Object));

        m_PendingObjects.clear();
    }
    
    m_FrameInProgress = true;

    for (const auto& Object : m_Objects) {
        if (!Object->Is_DestroyRequested())
            Object->Update(DT);
    }
}

void Scene::Late_Update(const float& DT) {
    for (const auto& Object : m_Objects) {
        if (!Object->Is_DestroyRequested())
            Object->Late_Update(DT);
    }

    const auto ShouldDestroy = [](const auto& Object) {
        return Object->Is_DestroyRequested();
    };

    const auto RemovedActive = std::erase_if(m_Objects, ShouldDestroy);
    const auto RemovedPending = std::erase_if(m_PendingObjects, ShouldDestroy);

    if (RemovedActive != 0 || RemovedPending != 0) {
        const auto RepairParents = [this](auto& Objects) {
            for (auto& Object : Objects) {
                const ObjectID ParentID = Object->Get_ParentID();
                if (ParentID != InvalidObjectID && !Find_Object(ParentID))
                    Object->m_ParentID = InvalidObjectID;
            }
        };

        RepairParents(m_Objects);
        RepairParents(m_PendingObjects);
        Mark_Dirty();
    }

    m_FrameInProgress = false;
}
    
void Scene::Clear() noexcept {
    m_PendingObjects.clear();
    m_Objects.clear();
    m_FrameInProgress = false;
    m_IsDirty = false;
}
