#pragma once
#include "EngineComponent/Scene/Scene.h"

class MainScene final : ENGINE::Scene {
public:
    HRESULT Initialize();
    
    void    Update(const float& DT);
    void    Late_Update(const float& DT);
    
    HRESULT Release();
};
