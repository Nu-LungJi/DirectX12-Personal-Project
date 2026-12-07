#include "RenderManager.h"

#include "EngineLogger.h"
#include "EngineDebugger.h"
#include "EngineGPUProfiler.h"

#include "MeshResource.h"
#include "ShaderManager.h"
#include "ToneMappingPass.h"

#include <DirectXTK/ResourceUploadBatch.h>
ENGINE_USE

namespace {
    constexpr UINT MaterialRootIndex = 2;
    constexpr UINT MaterialConstantCount = static_cast<UINT>(sizeof(MaterialConstants) / sizeof(uint32_t));
}

HRESULT GeometryPass::Initialize(class RenderManager& Manager, const class ShaderManager& Shaders, const std::wstring& ShaderPath) {
    if (m_RootSignature || m_PipelineState) return E_UNEXPECTED;

    if (!Manager.m_pGraphicDevice || !Manager.m_pGraphicDevice->Get_Device()) return E_UNEXPECTED;

    HRESULT Result = Compile_Shaders(Shaders, ShaderPath);
    if (SUCCEEDED(Result)) Result = Create_RootSignature(Manager.m_pGraphicDevice->Get_Device());
    if (SUCCEEDED(Result)) Result = Create_PipelineState(Manager);
    if (SUCCEEDED(Result)) Result = Initialize_TransformBuffer(*Manager.m_pGraphicDevice);
    if (SUCCEEDED(Result)) Result = Initialize_CheckerTexture(*Manager.m_pGraphicDevice);
    
    if (FAILED(Result)) ShutDown();
    
    return Result;
}

HRESULT GeometryPass::Render(class RenderManager& RM, std::span<const GeometryDrawItem> Items) {
    if (!m_RootSignature || !m_PipelineState || !RM.m_pGraphicDevice)
        return E_UNEXPECTED;

    auto& Device = *RM.m_pGraphicDevice;
    auto* CommandList = RM.m_pGraphicDevice->Get_CommandList();
    if (!CommandList) return E_UNEXPECTED;
    
    const uint32_t FrameIndex = Device.Get_FrameIndex();
    
    HRESULT Result = Prepare_Draws(FrameIndex, Items);
    if (FAILED(Result)) return Result;
    
    Result = RM.Begin_Pass(ColorTargets, DepthTargetID::SceneDepth);
    if (FAILED(Result)) return Result;

    CommandList->SetPipelineState(m_PipelineState.Get());
    CommandList->SetGraphicsRootSignature(m_RootSignature.Get());
    CommandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    const uint32_t BaseSlot = FrameIndex * MaxGeometryDrawCount;
    
    ID3D12DescriptorHeap* Heaps[] = { Device.Get_ResourceAllocator().Get_Heap() };

    CommandList->SetDescriptorHeaps(_countof(Heaps), Heaps);
    
    for (uint32_t i = 0; i < Items.size(); ++i) {
        const auto& Item = Items[i];

        Bind_Transform(CommandList, BaseSlot + i);
        const auto TextureSRV = Item.BaseColorSRV.ptr != 0 ? Item.BaseColorSRV : m_CheckerSRV.GPU;
        CommandList->SetGraphicsRootDescriptorTable(1, TextureSRV);
        
        const auto MRSRV = Item.MetallicRoughnessSRV.ptr != 0 ? Item.MetallicRoughnessSRV : m_CheckerSRV.GPU;

        CommandList->SetGraphicsRootDescriptorTable(3, MRSRV);
        
        CommandList->SetGraphicsRoot32BitConstants(MaterialRootIndex, MaterialConstantCount,
            &Item.Material, 0);
        Bind_Mesh(CommandList, *Items[i].Mesh);
        Draw_Mesh(CommandList, *Items[i].Mesh);
    }
    
    return S_OK;
}

void GeometryPass::ShutDown() {
    m_TransformBuffer.ShutDown();
    
    m_PipelineState .Reset();
    m_RootSignature .Reset();
    m_VertexShader  .reset();
    m_PixelShader   .reset();
    
    if (m_CheckerAllocator) {
        (void)m_CheckerAllocator->Free(m_CheckerSRV);
        m_CheckerAllocator = nullptr;
    }

    m_CheckerSRV = {};
    m_CheckerTexture.Reset();
}

HRESULT GeometryPass::Compile_Shaders(const ShaderManager& Shaders, const std::wstring& ShaderPath) {
    m_VertexShader  = std::make_unique<ShaderResource>(ShaderDesc{ ShaderPath, VertexShader_MainEntryPoint, VertexShader_DefaultProfile });

    HRESULT Result = Shaders.Compile_Shader(*m_VertexShader);
    if (FAILED(Result)) return Result;
    
    m_PixelShader   = std::make_unique<ShaderResource>(ShaderDesc{ ShaderPath, PixelShader_MainEntryPoint, PixelShader_DefaultProfile });
    
    Result = Shaders.Compile_Shader(*m_PixelShader);
    if (FAILED(Result)) return Result;

    return Result;
}

HRESULT GeometryPass::Create_RootSignature(ID3D12Device* Device) {
    CD3DX12_DESCRIPTOR_RANGE BaseColorRange;
    BaseColorRange.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0); // t0

    CD3DX12_DESCRIPTOR_RANGE MetallicRoughnessRange;
    MetallicRoughnessRange.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 1); // t1

    CD3DX12_ROOT_PARAMETER Parameters[4];
    Parameters[0].InitAsConstantBufferView(0, 0, D3D12_SHADER_VISIBILITY_VERTEX);
    Parameters[1].InitAsDescriptorTable(
        1, &BaseColorRange, D3D12_SHADER_VISIBILITY_PIXEL);
    Parameters[MaterialRootIndex].InitAsConstants(
        MaterialConstantCount, 1, 0, D3D12_SHADER_VISIBILITY_PIXEL);
    Parameters[3].InitAsDescriptorTable(
        1, &MetallicRoughnessRange, D3D12_SHADER_VISIBILITY_PIXEL);
    CD3DX12_STATIC_SAMPLER_DESC Sampler(0);
    Sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_POINT;
    Sampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
    Sampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
    Sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
    Sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

    CD3DX12_ROOT_SIGNATURE_DESC Desc;
    Desc.Init(_countof(Parameters), Parameters, 1, &Sampler,
        D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);
    
    ComPtr<ID3DBlob> Blob;
    ComPtr<ID3DBlob> Errors;

    const HRESULT Result = D3D12SerializeRootSignature(&Desc, D3D_ROOT_SIGNATURE_VERSION_1,
        Blob.GetAddressOf(), Errors.GetAddressOf());

    if (FAILED(Result)) {
        std::string_view Detail;
        if (Errors && Errors->GetBufferSize() > 0) {
            Detail = { static_cast<const char*>(Errors->GetBufferPointer()), Errors->GetBufferSize() };
            if (!Detail.empty() && Detail.back() == '\0') Detail.remove_suffix(1);
        }

        (void)EngineLogger::Error(LogChannels::Graphics,
            "GeometryPass: D3D12SerializeRootSignature failed (0x{:08X}) | {}", static_cast<uint32_t>(Result),
            Detail.empty() ? std::string_view{"No serializer diagnostic"} : Detail);
        return Result;
    }

    return DX_CHECK(Device->CreateRootSignature(
        0, Blob->GetBufferPointer(), Blob->GetBufferSize(),
        IID_PPV_ARGS(m_RootSignature.GetAddressOf())));
}

HRESULT GeometryPass::Create_PipelineState(RenderManager& Manager) {
    constexpr D3D12_INPUT_ELEMENT_DESC InputLayout[] = {
        {
            "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0,
            static_cast<UINT>(offsetof(Vertex, Position)),
            D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0
        },
        {
            "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0,
            static_cast<UINT>(offsetof(Vertex, Normal)),
            D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0
        },
        {
            "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0,
            static_cast<UINT>(offsetof(Vertex, TexCoord)),
            D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0
        }
    };

    D3D12_GRAPHICS_PIPELINE_STATE_DESC Desc{};
    Desc.pRootSignature = m_RootSignature.Get();
    Desc.VS = m_VertexShader->Get_ByteCode();
    Desc.PS = m_PixelShader->Get_ByteCode();

    Desc.InputLayout = {
        InputLayout,
        static_cast<UINT>(_countof(InputLayout))
    };

    Desc.BlendState                  = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
    Desc.RasterizerState             = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
    Desc.DepthStencilState           = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);
    Desc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS;

    Desc.SampleMask                  = UINT_MAX;
    Desc.SampleDesc.Count            = 1;
    Desc.PrimitiveTopologyType       = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    Desc.NumRenderTargets            = static_cast<UINT>(ColorTargets.size());

    for (UINT i = 0; i < Desc.NumRenderTargets; ++i) {
        const auto* Target = Manager.Get_RenderTarget(ColorTargets[i]);
        if (!Target) return E_UNEXPECTED;

        Desc.RTVFormats[i] = Target->Get_RenderTargetDesc().RenderTargetFormat;
    }

    if (!Manager.Get_DepthTarget(DepthTargetID::SceneDepth))
        return E_UNEXPECTED;

    // 현재 DepthTargetResource의 DSV 포맷.
    Desc.DSVFormat = DXGI_FORMAT_D32_FLOAT;
    return DX_CHECK(Manager.m_pGraphicDevice->Get_Device()->CreateGraphicsPipelineState(
        &Desc, IID_PPV_ARGS(m_PipelineState.GetAddressOf())));
}

HRESULT GeometryPass::Initialize_TransformBuffer(const GraphicDevice& Device) {
    const uint32_t SlotCount = static_cast<uint32_t>(Device.Get_GraphicDeviceDesc().m_iBackBufferCount) * MaxGeometryDrawCount;
    
    return m_TransformBuffer.Initialize(Device.Get_Device(), static_cast<uint32_t>(sizeof(TransformConstants)), SlotCount);
}

HRESULT GeometryPass::Upload_Transform(uint32_t SlotIndex, const TransformConstants& Transform) {
    return m_TransformBuffer.Write(SlotIndex, &Transform, static_cast<uint32_t>(sizeof(TransformConstants)));
}

void GeometryPass::Bind_Transform(ID3D12GraphicsCommandList* CommandList, uint32_t SlotIndex) const{
    CommandList->SetGraphicsRootConstantBufferView(0, m_TransformBuffer.Get_GPUAddress(SlotIndex));
}

HRESULT GeometryPass::Prepare_Draws(uint32_t SlotIndex, std::span<const GeometryDrawItem> Items) {
    if (Items.size() > MaxGeometryDrawCount) return E_INVALIDARG;

    const uint32_t BaseSlot = SlotIndex * MaxGeometryDrawCount;

    for (uint32_t i = 0; i < Items.size(); ++i) {
        const auto& Item = Items[i];
        if (!Item.Mesh) return E_INVALIDARG;

        HRESULT Result = Validate_Mesh(*Item.Mesh);
        if (FAILED(Result)) return Result;

        Result = Upload_Transform(BaseSlot + i, Item.Transform);
        if (FAILED(Result)) return Result;
    }

    return S_OK;
}

HRESULT GeometryPass::Validate_Mesh(const MeshResource& Mesh) const {
    const auto VertexView = Mesh.Get_VertexBufferView();

    if (Mesh.Get_VertexCount() == 0 || VertexView.BufferLocation == 0 || VertexView.StrideInBytes != sizeof(Vertex))
        return E_INVALIDARG;

    if (Mesh.Get_IndexCount() > 0) {
        const auto IndexView = Mesh.Get_IndexBufferView();

        if (IndexView.BufferLocation == 0 || IndexView.Format != DXGI_FORMAT_R32_UINT)
            return E_INVALIDARG;
    }

    return S_OK;
}

void GeometryPass::Bind_Mesh(ID3D12GraphicsCommandList* CommandList, const MeshResource& Mesh) const {
    const auto VertexView = Mesh.Get_VertexBufferView();
    CommandList->IASetVertexBuffers(0, 1, &VertexView);

    if (Mesh.Get_IndexCount() > 0) {
        const auto IndexView = Mesh.Get_IndexBufferView();
        CommandList->IASetIndexBuffer(&IndexView);
    }
    else {
        CommandList->IASetIndexBuffer(nullptr);
    }
}

void GeometryPass::Draw_Mesh(ID3D12GraphicsCommandList* CommandList, const MeshResource& Mesh) const {
    if (Mesh.Get_IndexCount() > 0) 
        CommandList->DrawIndexedInstanced(Mesh.Get_IndexCount(), 1, 0, 0, 0);
    else {
        CommandList->DrawInstanced(Mesh.Get_VertexCount(), 1, 0, 0);
    }
}

HRESULT GeometryPass::Initialize_CheckerTexture(GraphicDevice& Device) {
    constexpr UINT Size = 8;
    constexpr DXGI_FORMAT Format = DXGI_FORMAT_R8G8B8A8_UNORM;

    std::array<uint32_t, Size * Size> Pixels{};
    for (UINT y = 0; y < Size; ++y) {
        for (UINT x = 0; x < Size; ++x) {
            const bool White = ((x + y) % 2) == 0;
            Pixels[y * Size + x] = White ? 0xFFFFFFFFu : 0xFF000000u;
        }
    }

    auto* NativeDevice = Device.Get_Device();
    const CD3DX12_HEAP_PROPERTIES Heap(D3D12_HEAP_TYPE_DEFAULT);
    const auto Desc = CD3DX12_RESOURCE_DESC::Tex2D(Format, Size, Size, 1, 1);

    HRESULT Result = NativeDevice->CreateCommittedResource(
        &Heap, D3D12_HEAP_FLAG_NONE, &Desc,
        D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
        IID_PPV_ARGS(m_CheckerTexture.ReleaseAndGetAddressOf()));
    if (FAILED(Result))
        return Result;

    D3D12_SUBRESOURCE_DATA Source{};
    Source.pData = Pixels.data();
    Source.RowPitch = Size * sizeof(uint32_t);
    Source.SlicePitch = Source.RowPitch * Size;

    try {
        DirectX::ResourceUploadBatch Upload(NativeDevice);
        Upload.Begin();
        Upload.Upload(m_CheckerTexture.Get(), 0, &Source, 1);
        Upload.Transition(
            m_CheckerTexture.Get(),
            D3D12_RESOURCE_STATE_COPY_DEST,
            D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

        auto Completion = Upload.End(Device.Get_CommandQueue());
        Completion.get();
    }
    catch (const std::exception& Error) {
        (void)EngineLogger::Error(
            LogChannels::Graphics, "Checker texture upload failed: {}", Error.what());
        return E_FAIL;
    }

    auto& Allocator = Device.Get_ResourceAllocator();
    Result = Allocator.Allocate(m_CheckerSRV);
    if (FAILED(Result))
        return Result;

    m_CheckerAllocator = &Allocator;
    NativeDevice->CreateShaderResourceView(
        m_CheckerTexture.Get(), nullptr, m_CheckerSRV.CPU);

    return S_OK;
}

RenderManager::~RenderManager() { ShutDown(); }

HRESULT RenderManager::Initialize(GraphicDevice& Device, const ShaderManager& Shaders, const std::wstring& GeometryShaderPath) {
    if (m_pGraphicDevice)     return E_UNEXPECTED;

    if (!Device.Get_Device()) return E_INVALIDARG;

    m_pGraphicDevice = &Device;
    
    HRESULT Result = Initialize_DefaultTargets();
    
    if (SUCCEEDED(Result)) Result = m_GeometryPass.Initialize(*this, Shaders, GeometryShaderPath);
    if (SUCCEEDED(Result)) {
        auto Path = std::filesystem::path(GeometryShaderPath);
        Path.replace_filename(L"DebugView.hlsl");

        Result = m_DebugViewPass.Initialize(Device, Shaders, Path.wstring());
    }
    
    if (SUCCEEDED(Result)) {
        auto Path = std::filesystem::path(GeometryShaderPath);
        Path.replace_filename(L"LightPass.hlsl");

        const auto* Target = Get_RenderTarget(RenderTargetID::SceneColor);

        Result = Target ? m_LightingPass.Initialize(Device, Shaders, Path.wstring(),
                Target->Get_RenderTargetDesc().RenderTargetFormat) : E_UNEXPECTED;
    }
    
    if (SUCCEEDED(Result)) {
        auto Path = std::filesystem::path(GeometryShaderPath);
        Path.replace_filename(L"ToneMapping.hlsl");

        Result = m_ToneMappingPass.Initialize(Device, Shaders, Path.wstring());
    }
    
    if (SUCCEEDED(Result))
        m_DebugViewPass.Set_Mode(DebugViewMode::SceneColor);
    
    if (FAILED(Result)) ShutDown();

    return Result;
}

HRESULT RenderManager::Initialize_DefaultTargets() {
    struct TargetDefinition {
        RenderTargetID ID;
        DXGI_FORMAT Format;
    };

    constexpr TargetDefinition Targets[] = {
        { RenderTargetID::Albedo,     DXGI_FORMAT_R8G8B8A8_UNORM },
        { RenderTargetID::Normal,     DXGI_FORMAT_R16G16B16A16_FLOAT },
        { RenderTargetID::Material,   DXGI_FORMAT_R8G8B8A8_UNORM },
        { RenderTargetID::SceneColor, DXGI_FORMAT_R16G16B16A16_FLOAT }
    };

    for (const auto& Target : Targets) {
        RenderTargetRegistration Desc{};
        Desc.m_RenderTargetDesc.RenderTargetFormat = Target.Format;

        const HRESULT Result = Register_RenderTarget(Desc, Target.ID);
        if (FAILED(Result)) return Result;
    }

    DepthTargetRegistration DepthDesc{};
    return Register_DepthTarget(DepthDesc, DepthTargetID::SceneDepth);
}

void RenderManager::Update() {
    
}

HRESULT RenderManager::Render(EngineGPUProfiler* Profiler) {
    //if (!m_pGraphicDevice || !m_pGraphicDevice->Get_CommandList()) return E_UNEXPECTED;
    
    //const HRESULT Result = m_GeometryPass.Render(*this, std::span<const GeometryDrawItem>(m_DrawItems.data(), m_DrawCount));
    
    //Clear_DrawList();
    
    //if (FAILED(Result)) return Result;

    //return m_DebugViewPass.Render(*this);
    
    if (!m_pGraphicDevice) return E_UNEXPECTED;

    auto* List = m_pGraphicDevice->Get_CommandList();
    if (!List) return E_UNEXPECTED;

    if (Profiler) Profiler->Begin_Pass(List, GPUProfilePass::Geometry);

    HRESULT Result = m_GeometryPass.Render(
        *this, std::span<const GeometryDrawItem>(m_DrawItems.data(), m_DrawCount));

    Clear_DrawList();
    if (FAILED(Result)) return Result;

    if (Profiler) Profiler->End_Pass(List, GPUProfilePass::Geometry);

    if (Profiler) Profiler->Begin_Pass(List, GPUProfilePass::Light);

    Result = m_LightingPass.Render(*this, m_LightingConstants);
    if (FAILED(Result)) return Result;

    if (Profiler) Profiler->End_Pass(List, GPUProfilePass::Light);

    const bool UsedDebugView = m_DebugViewEnabled;
    if (Profiler) Profiler->Begin_Pass(List, GPUProfilePass::Output);

    if (UsedDebugView)
        Result = m_DebugViewPass.Render(*this);
    else
        Result = m_ToneMappingPass.Render(*this);

    if (FAILED(Result)) return Result;

    if (Profiler) {
        Profiler->End_Pass(List, GPUProfilePass::Output);
        Profiler->Resolve_Frame(List, UsedDebugView);
    }

    return S_OK;
}

HRESULT RenderManager::Resolve_TargetSize(const TargetSizeDesc& Desc, GraphicsQuality Quality, uint32_t& Width, uint32_t& Height) const {
    double TargetWidth = 0;
    double TargetHeight = 0;
    
    switch (Desc.m_Policy) {
    case TargetSizePolicy::Fixed: {
            TargetWidth  = Desc.m_iWidth;
            TargetHeight = Desc.m_iHeight;
            break;
        }
        

    case TargetSizePolicy::Relative: {
            if (!m_pGraphicDevice || !m_pGraphicDevice->Get_Device()) return E_UNEXPECTED;

            if (!std::isfinite(Desc.m_fRenderTargetScale) || Desc.m_fRenderTargetScale <= 0.f) return E_INVALIDARG;

            const auto& DeviceDesc = m_pGraphicDevice->Get_GraphicDeviceDesc();
            if (DeviceDesc.m_iWindowWidth == 0 || DeviceDesc.m_iWindowHeight == 0) return E_INVALIDARG;

            const auto PresetIndex = static_cast<size_t>(Quality);
            if (PresetIndex >= GraphicsPresetLookUp.size()) return E_INVALIDARG;

            const double Scale = static_cast<double>(Desc.m_fRenderTargetScale)
                               * GraphicsPresetLookUp[PresetIndex].m_fRenderScale;

            TargetWidth  = std::ceil(DeviceDesc.m_iWindowWidth  * Scale);
            TargetHeight = std::ceil(DeviceDesc.m_iWindowHeight * Scale);
            break;
        }

    default: return E_INVALIDARG;
    }

    constexpr double MaxSize = D3D12_REQ_TEXTURE2D_U_OR_V_DIMENSION;

    if (TargetWidth < 1 || TargetHeight < 1 || TargetWidth > MaxSize || TargetHeight > MaxSize)
        return E_INVALIDARG;

    Width   = static_cast<uint32_t>(TargetWidth);
    Height  = static_cast<uint32_t>(TargetHeight);

    return S_OK;
}

HRESULT RenderManager::Create_RenderTarget(RenderTargetEntry& Entry, GraphicsQuality Quality) const {
    if (!m_pGraphicDevice || !m_pGraphicDevice->Get_Device()) return E_UNEXPECTED;

    if (Entry.m_pRenderTargetResource) return E_UNEXPECTED;

    auto Desc = Entry.m_Desc.m_RenderTargetDesc;

    HRESULT Result = Resolve_TargetSize(Entry.m_Desc.m_SizeDesc, Quality, Desc.RenderTargetWidth, Desc.RenderTargetHeight);
    if (FAILED(Result)) return Result;

    auto Resource = std::make_unique<RenderTargetResource>();

    Result = Resource->Initialize(*m_pGraphicDevice, Desc);
    if (FAILED(Result)) return Result;

    Entry.m_pRenderTargetResource = std::move(Resource);
    
    return S_OK;
}

HRESULT RenderManager::Create_DepthTarget(DepthTargetEntry& Entry, GraphicsQuality Quality) const {
    if (!m_pGraphicDevice || !m_pGraphicDevice->Get_Device()) return E_UNEXPECTED;

    if (Entry.m_pDepthTargetResource) return E_UNEXPECTED;

    auto Desc = Entry.m_Desc.m_RenderTargetDesc;

    HRESULT Result = Resolve_TargetSize(Entry.m_Desc.m_SizeDesc, Quality, Desc.DepthTargetWidth, Desc.DepthTargetHeight);
    if (FAILED(Result))return Result;

    auto Resource = std::make_unique<DepthTargetResource>();
    
    Result = Resource->Initialize(*m_pGraphicDevice, Desc);
    if (FAILED(Result)) return Result;

    Entry.m_pDepthTargetResource = std::move(Resource);

    return S_OK;   
}

HRESULT RenderManager::Begin_Pass(std::span<const RenderTargetID> ColorTargets, DepthTargetID DepthTarget, bool Clear) {
    if (!m_pGraphicDevice) return E_UNEXPECTED;

    auto* CommandList = m_pGraphicDevice->Get_CommandList();
    if (!CommandList) return E_UNEXPECTED;

    PassTargets Targets{};

    const HRESULT Result = Resolve_PassTargets(ColorTargets, DepthTarget, Targets);
    if (FAILED(Result)) return Result;

    Bind_PassTargets(CommandList, Targets);

    if (Clear) Clear_PassTargets(Targets);

    return S_OK;
}

HRESULT RenderManager::Resolve_PassTargets(std::span<const RenderTargetID> ColorTargets, DepthTargetID DepthTarget, PassTargets& Targets) const {
    if (ColorTargets.size() > Targets.Colors.size()) return E_INVALIDARG;

    const auto MatchSize = [&Targets](uint32_t Width, uint32_t Height) {
        if (Width == 0 || Height == 0) return false;

        if (Targets.Width == 0) {
            Targets.Width = Width;
            Targets.Height = Height;
        }

        return Targets.Width == Width && Targets.Height == Height;
    };

    for (const auto ID : ColorTargets) {
        if (static_cast<size_t>(ID) >= m_RenderTargetList.size()) return E_INVALIDARG;

        auto* Resource = Get_RenderTarget(ID);
        if (!Resource) return E_UNEXPECTED;

        for (uint32_t i = 0; i < Targets.ColorCount; ++i)
            if (Targets.Colors[i] == Resource) return E_INVALIDARG;

        const auto& Desc = Resource->Get_RenderTargetDesc();
        if (!MatchSize(Desc.RenderTargetWidth, Desc.RenderTargetHeight))
            return E_INVALIDARG;

        Targets.Colors[Targets.ColorCount++] = Resource;
    }

    if (DepthTarget != DepthTargetID::Count) {
        if (static_cast<size_t>(DepthTarget) >= m_DepthTargetList.size())
            return E_INVALIDARG;

        Targets.Depth = Get_DepthTarget(DepthTarget);
        if (!Targets.Depth) return E_UNEXPECTED;

        const auto& Desc = Targets.Depth->Get_DepthTargetDesc();
        if (!MatchSize(Desc.DepthTargetWidth, Desc.DepthTargetHeight))
            return E_INVALIDARG;
    }

    return Targets.Width != 0 ? S_OK : E_INVALIDARG;
}

void RenderManager::Bind_PassTargets(ID3D12GraphicsCommandList* CommandList, const PassTargets& Targets) {
    std::array<D3D12_CPU_DESCRIPTOR_HANDLE, D3D12_SIMULTANEOUS_RENDER_TARGET_COUNT> RTVs{};

    for (uint32_t i = 0; i < Targets.ColorCount; ++i) {
        Targets.Colors[i]->Transition(D3D12_RESOURCE_STATE_RENDER_TARGET);
        RTVs[i] = Targets.Colors[i]->Get_RTV();
    }

    D3D12_CPU_DESCRIPTOR_HANDLE DSV{};

    if (Targets.Depth) {
        Targets.Depth->Transition(D3D12_RESOURCE_STATE_DEPTH_WRITE);
        DSV = Targets.Depth->Get_DSV();
    }

    CommandList->OMSetRenderTargets(Targets.ColorCount, Targets.ColorCount ? RTVs.data() : nullptr,
        FALSE, Targets.Depth ? &DSV : nullptr);

    const D3D12_VIEWPORT Viewport{
        0.f, 0.f,
        static_cast<float>(Targets.Width),
        static_cast<float>(Targets.Height),
        0.f, 1.f
    };

    const D3D12_RECT Scissor{
        0, 0,
        static_cast<LONG>(Targets.Width),
        static_cast<LONG>(Targets.Height)
    };

    CommandList->RSSetViewports(1, &Viewport);
    CommandList->RSSetScissorRects(1, &Scissor);
}

void RenderManager::Clear_PassTargets(const PassTargets& Targets) {
    for (uint32_t i = 0; i < Targets.ColorCount; ++i) Targets.Colors[i]->Clear();
    
    if (Targets.Depth) Targets.Depth->Clear();
}

HRESULT RenderManager::Register_RenderTarget(const RenderTargetRegistration& Desc, RenderTargetID ID) {
    if (!m_pGraphicDevice || !m_pGraphicDevice->Get_Device()) return E_UNEXPECTED;
    
    const size_t Index = static_cast<size_t>(ID);
    
    if (Index >= m_RenderTargetList.size()) return E_INVALIDARG;
    
    // When Resource is already exist, returns unexpected.
    if (m_RenderTargetList[Index].m_pRenderTargetResource)
        return E_UNEXPECTED;
    
    RenderTargetEntry Entry{};
    Entry.m_Desc = Desc;
    
    // Create, Register RenderTarget on RTVList.
    HRESULT Result = Create_RenderTarget(Entry, m_AppliedQuality);
    if (FAILED(Result)) return Result;
    
    m_RenderTargetList[Index] = std::move(Entry);
    
    return S_OK;
}

HRESULT RenderManager::Register_DepthTarget(const DepthTargetRegistration& Desc, DepthTargetID ID) {
    if (!m_pGraphicDevice || !m_pGraphicDevice->Get_Device()) return E_UNEXPECTED;
    
    const size_t Index = static_cast<size_t>(ID);

    if (Index >= m_DepthTargetList.size()) return E_INVALIDARG;
    
    // When Resource is already exist, returns unexpected.
    if (m_DepthTargetList[Index].m_pDepthTargetResource)
        return E_UNEXPECTED;
    
    DepthTargetEntry Entry{};
    Entry.m_Desc = Desc;
    
    // Create, Register DepthTarget on DSVList.
    HRESULT Result = Create_DepthTarget(Entry, m_AppliedQuality);
    if (FAILED(Result)) return Result;
    
    m_DepthTargetList[Index] = std::move(Entry);
    
    return S_OK;
}

RenderTargetResource* RenderManager::Get_RenderTarget(const RenderTargetID ID) const {
    const size_t Index = static_cast<size_t>(ID);

    return Index < m_RenderTargetList.size() ? m_RenderTargetList[Index].m_pRenderTargetResource.get() : nullptr;
}

DepthTargetResource*  RenderManager::Get_DepthTarget(const DepthTargetID ID) const {
    const size_t Index = static_cast<size_t>(ID);

    return Index < m_DepthTargetList.size() ? m_DepthTargetList[Index].m_pDepthTargetResource.get() : nullptr;
}

HRESULT RenderManager::Submit_Mesh(const MeshResource& Mesh, const TransformConstants& Transform,
    const MaterialConstants& Material, D3D12_GPU_DESCRIPTOR_HANDLE BaseColorSRV, D3D12_GPU_DESCRIPTOR_HANDLE MetallicRoughnessSRV) {
    if (!m_pGraphicDevice) return E_UNEXPECTED;

    if (m_DrawCount >= MaxGeometryDrawCount) return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);

    m_DrawItems[m_DrawCount++] = GeometryDrawItem{
        &Mesh, Transform, Material, BaseColorSRV, MetallicRoughnessSRV
    };
    return S_OK;
}

void RenderManager::ShutDown() {
    m_GeometryPass.ShutDown();
    m_DebugViewPass.ShutDown();
    m_LightingPass.ShutDown();
    m_ToneMappingPass.ShutDown();
    m_DebugViewEnabled = false;
    Clear_DrawList();
    
    for (auto& Entry : m_RenderTargetList)  Entry = {};
    for (auto& Entry : m_DepthTargetList)   Entry = {};
    
    m_pGraphicDevice = nullptr;
}

HRESULT RenderManager::Resize() {
    if (!m_pGraphicDevice || !m_pGraphicDevice->Get_Device())
        return E_UNEXPECTED;

    const GraphicsQuality Quality = m_RequestedQuality;

    decltype(m_RenderTargetList) NewColors{};
    decltype(m_DepthTargetList) NewDepths{};
    bool HasReplacements = false;

    for (size_t i = 0; i < m_RenderTargetList.size(); ++i) {
        const auto& Entry = m_RenderTargetList[i];
        const auto& SizeDesc = Entry.m_Desc.m_SizeDesc;

        if (!Entry.m_pRenderTargetResource || SizeDesc.m_Policy == TargetSizePolicy::Fixed)
            continue;

        uint32_t Width = 0;
        uint32_t Height = 0;
        DX_TRY(Resolve_TargetSize(SizeDesc, Quality, Width, Height));

        const auto& Current = Entry.m_pRenderTargetResource->Get_RenderTargetDesc();
        if (Current.RenderTargetWidth == Width && Current.RenderTargetHeight == Height)
            continue;

        NewColors[i].m_Desc = Entry.m_Desc;
        DX_TRY(Create_RenderTarget(NewColors[i], Quality));
        HasReplacements = true;
    }

    for (size_t i = 0; i < m_DepthTargetList.size(); ++i) {
        const auto& Entry = m_DepthTargetList[i];
        const auto& SizeDesc = Entry.m_Desc.m_SizeDesc;

        if (!Entry.m_pDepthTargetResource || SizeDesc.m_Policy == TargetSizePolicy::Fixed)
            continue;

        uint32_t Width = 0;
        uint32_t Height = 0;
        DX_TRY(Resolve_TargetSize(SizeDesc, Quality, Width, Height));

        const auto& Current = Entry.m_pDepthTargetResource->Get_DepthTargetDesc();
        if (Current.DepthTargetWidth == Width && Current.DepthTargetHeight == Height)
            continue;

        NewDepths[i].m_Desc = Entry.m_Desc;
        DX_TRY(Create_DepthTarget(NewDepths[i], Quality));
        HasReplacements = true;
    }

    if (HasReplacements) {
        DX_TRY(m_pGraphicDevice->Wait_ForGPU());

        for (size_t i = 0; i < NewColors.size(); ++i) {
            if (NewColors[i].m_pRenderTargetResource) {
                m_RenderTargetList[i].m_pRenderTargetResource =
                    std::move(NewColors[i].m_pRenderTargetResource);
            }
        }

        for (size_t i = 0; i < NewDepths.size(); ++i) {
            if (NewDepths[i].m_pDepthTargetResource) {
                m_DepthTargetList[i].m_pDepthTargetResource =
                    std::move(NewDepths[i].m_pDepthTargetResource);
            }
        }
    }

    m_AppliedQuality = Quality;
    return S_OK;
}