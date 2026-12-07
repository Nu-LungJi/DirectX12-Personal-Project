#pragma once
#include "EngineComponent/Scene/Scene.h"

namespace ENGINE {
    struct ModelResource;
}
    
class MainScene final : public ENGINE::Scene {
public:
    HRESULT Initialize(const ENGINE::ModelResource& HelmetModel);
    
    HRESULT Release();
};
