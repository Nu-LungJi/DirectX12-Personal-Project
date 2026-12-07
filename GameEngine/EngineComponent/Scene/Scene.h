#pragma once
#include "Engine_Default.h"
#include "Engine_Debug.h"
#include "Engine_Interface.h"

#include "EngineComponent/GameObject/GameObject.h"

ENGINE_START
class ENGINE_DLL Scene : public Interface::EngineObject, public Interface::Uncopyable {
public:
    void Update(const float& DT);
    void Late_Update(const float& DT);
    
    void Clear() noexcept;
    
public:
    GameObject& Create_Object(std::string name,
                          ObjectID parentID = InvalidObjectID);

    GameObject* Find_Object(ObjectID id) noexcept;

    const std::vector<std::unique_ptr<GameObject>>&
    Get_Objects() const noexcept { return m_Objects; }

    void Mark_Dirty() noexcept      { m_IsDirty = true; }
    void Clear_Dirty() noexcept     { m_IsDirty = false; }
    bool Is_Dirty() const noexcept  { return m_IsDirty; }
    
private:
    std::vector<std::unique_ptr<GameObject>> m_Objects;
    bool m_IsDirty = false;
    
    std::vector<std::unique_ptr<GameObject>> m_PendingObjects;
    ObjectID m_NextObjectID = 1;
    bool m_FrameInProgress = false;
};
ENGINE_END