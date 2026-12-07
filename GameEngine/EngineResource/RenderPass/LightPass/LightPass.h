#pragma once
#include "Engine_Default.h"
#include "Engine_Interface.h"
#include "ShaderResource.h"

ENGINE_START
class GraphicDevice;
class ShaderManager;
class RenderManager;

struct PointLightConstants {
    DirectX::XMFLOAT4 PositionRange{};   // xyz = 월드 위치, w = 범위
    DirectX::XMFLOAT4 ColorIntensity{};  // rgb = 색상, w = 세기
};

struct LightingConstants {
    DirectX::XMFLOAT4X4 InverseViewProjection{};
    DirectX::XMFLOAT4 CameraPosition{};

    // xyz = 빛이 진행하는 방향, w = 세기
    DirectX::XMFLOAT4 LightDirectionIntensity{0.f, 0.f, 1.f, 0.f};

    // rgb = 방향광 색상, w = 장면의 환경광 세기
    DirectX::XMFLOAT4 LightColorAmbient{1.f, 1.f, 1.f, 0.03f};

    PointLightConstants Points[2]{};
};

static_assert(sizeof(PointLightConstants) == 32);
static_assert(sizeof(LightingConstants) == 176);

inline constexpr UINT LightingConstantCount =
    static_cast<UINT>(sizeof(LightingConstants) / sizeof(uint32_t));


class ENGINE_DLL LightPass final : public Interface::EngineResource, public  Interface::Uncopyable {
public:
    LightPass() = default;
    ~LightPass() override;
    
public:
    HRESULT Initialize(const GraphicDevice& Device, const ShaderManager& Shaders, const std::wstring& ShaderPath, DXGI_FORMAT OutputFormat);

    HRESULT Render(RenderManager& Manager, const LightingConstants& Constants);

    void ShutDown();
private:
    HRESULT Compile_Shaders(const ShaderManager& Shaders, const std::wstring& ShaderPath);

    HRESULT Create_RootSignature(ID3D12Device* Device);

    HRESULT Create_PipelineState(const GraphicDevice& Device, DXGI_FORMAT OutputFormat);

    HRESULT Bind_Inputs(RenderManager& Manager, ID3D12GraphicsCommandList* CommandList);
    
private:
    std::unique_ptr<ShaderResource> m_VertexShader;
    std::unique_ptr<ShaderResource> m_PixelShader;

    ComPtr<ID3D12RootSignature> m_RootSignature;
    ComPtr<ID3D12PipelineState> m_PipelineState;
};
ENGINE_END