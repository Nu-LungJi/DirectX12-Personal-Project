#pragma once
#include "Engine_Default.h"
#include "Engine_Debug.h"
#include "Engine_Interface.h"

ENGINE_START
class ENGINE_DLL GameObject : public Interface::EngineObject, public Interface::Uncopyable {
public:
    virtual void Update(const float& DT);
    virtual void Late_Update(const float& DT);
    
public:
    void Request_Destroy() noexcept { m_bDestroyRequested = true; }
    
    [[nodiscard]] 
    bool Is_DestroyRequested() const noexcept { return m_bDestroyRequested; }
    
private:
    bool m_bDestroyRequested = false; 
};
ENGINE_END