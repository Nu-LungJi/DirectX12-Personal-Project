#pragma once
#include "Engine_Default.h"
#include "Engine_Debug.h"
#include "Engine_Interface.h"
#include "EngineComponent/Transform/Transform.h"

ENGINE_START
    using ObjectID = std::uint64_t;
inline constexpr ObjectID InvalidObjectID = 0;
class ENGINE_DLL GameObject : public Interface::EngineObject, public Interface::Uncopyable {
public:
    GameObject();

    template<typename T, typename... Args>
    T& Add_Component(Args&&... Arguments) {
        static_assert(std::is_base_of_v<Interface::EngineComponent, T>);

        if constexpr (std::is_same_v<T, Transform>) {
            static_assert(sizeof...(Args) == 0);
            return m_Transform;
        } else {
            auto NewComponent =
                std::make_unique<T>(std::forward<Args>(Arguments)...);

            T& Result = *NewComponent;
            NewComponent->m_Owner = this;
            m_Components.push_back(std::move(NewComponent));
            return Result;
        }
    }

    template<typename T>
    T* Get_Component() noexcept {
        static_assert(std::is_base_of_v<Interface::EngineComponent, T>);

        if (auto* Match = dynamic_cast<T*>(&m_Transform))
            return Match;

        for (const auto& Component : m_Components) {
            if (auto* Match = dynamic_cast<T*>(Component.get()))
                return Match;
        }

        return nullptr;
    }
    
public:
    virtual void Update(const float& DT);
    virtual void Late_Update(const float& DT);
    
public:
    ObjectID Get_ID() const noexcept { return m_ID; }
    ObjectID Get_ParentID() const noexcept { return m_ParentID; }
    const std::string& Get_Name() const noexcept { return m_Name; }

    Transform& Get_Transform() noexcept { return m_Transform; }
    const Transform& Get_Transform() const noexcept { return m_Transform; }
    
public:
    void Request_Destroy() noexcept { m_bDestroyRequested = true; }
    
    [[nodiscard]] 
    bool Is_DestroyRequested() const noexcept { return m_bDestroyRequested; }
    
private:
    bool m_bDestroyRequested = false; 
    friend class Scene;

    ObjectID m_ID = InvalidObjectID;
    ObjectID m_ParentID = InvalidObjectID;
    std::string m_Name;
    Transform m_Transform;
    
    std::vector<std::unique_ptr<Interface::EngineComponent>> m_Components;
    size_t m_FrameComponentCount = 0;
};
ENGINE_END