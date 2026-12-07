#pragma once
#include "Engine_Default.h"
#include "Engine_Interface.h"

ENGINE_START

class ENGINE_DLL DirectionalLight final : public Interface::EngineComponent {
public:
    DirectX::XMFLOAT3 Color{1.f, 1.f, 1.f};
    float Intensity = 3.f;
    bool Enabled = true;
};

class ENGINE_DLL PointLight final : public Interface::EngineComponent {
public:
    DirectX::XMFLOAT3 Color{1.f, 1.f, 1.f};
    float Intensity = 3.f;
    float Range = 2.f;
    bool Enabled = true;
};

ENGINE_END