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
    
private:
    std::vector<std::unique_ptr<GameObject>> m_Objects;
};
ENGINE_END