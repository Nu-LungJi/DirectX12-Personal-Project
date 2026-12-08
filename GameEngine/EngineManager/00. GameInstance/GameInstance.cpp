#include "GameInstance.h"

#include "EngineCPUProfiler.h"
#include "EngineCPUProfileScope.h"
#include "GraphicDevice.h"
#include "TimeManager.h"
#include "SoundManager.h"
#include "GameController.h"
#include "MeshResource.h"

#include "EngineComponent/Scene/Scene.h"
#include "EngineComponent/MeshRenderer/MeshRenderer.h"
ENGINE_USE

GameInstance::~GameInstance()
{
    
    (void)ShutDown();
}

HRESULT GameInstance::Initialize(const GraphicDeviceDesc& GraphicDesc) {
    HRESULT Result = m_pGraphicDevice.Initialize(GraphicDesc);
    if (FAILED(Result)) return Result;
    
    DX_TRY(m_pEngineGPUProfiler.Initialize(m_pGraphicDevice));
    
    DX_TRY(Update_CameraProjection());
    
    DX_TRY(m_pGameController.Initialize());
    DX_TRY(m_pShaderManager .Initialize());
    DX_TRY(m_pSoundManager  .Initialize());
    DX_TRY(m_pRenderManager .Initialize(m_pGraphicDevice, m_pShaderManager, 
        L"C:/Users/Yun/Desktop/DirectX12-Personal-Project/GameEngine/EngineShader/Geometry.hlsl"));
    DX_TRY(m_pEngineGUI     .Initialize(m_pGraphicDevice));
    DX_TRY(EngineCPUProfiler::GetInstance().Initialize());
    
    //m_pRenderManager.Set_DebugView(DebugViewMode::Albedo);
    m_pRenderManager.Set_DebugViewEnabled(false);
    
    m_pTimeManager.Reset();
    
    return S_OK;
}

void GameInstance::Update() {
    const bool ResetTime = m_pTimeResetRequested.exchange(false, std::memory_order_acq_rel);
    ResetTime ? m_pTimeManager.Reset() : m_pTimeManager.Update();

    m_pGameController.Begin_Frame();
    m_pShaderManager.Update();
    m_pSoundManager.Update();
}

void GameInstance::LateUpdate() {
    
}

HRESULT GameInstance::Render(Scene& ActiveScene) noexcept {
    const bool WindowResizePending = m_bResizePending;
    const auto CPUFrameID = EngineCPUProfiler::GetInstance().Get_ActiveFrameID();
    
    if (WindowResizePending) {
        const HRESULT Result =  m_pGraphicDevice.Resize(m_iPendingWidth, m_iPendingHeight);

        if (Result == S_FALSE) return S_FALSE;
      
        if (FAILED(Result)) return Result;
    }

    if (WindowResizePending || m_pRenderManager.Has_PendingGraphicsQuality()) {
        DX_TRY(m_pRenderManager.Resize());
    }

    if (WindowResizePending) {
        DX_TRY(Update_CameraProjection());
        m_bResizePending = false;
    }

    HRESULT Result = m_pGraphicDevice.Begin_Frame();
    if (Result != S_OK) return Result;
    
    DX_TRY(m_pEngineGPUProfiler.Begin_Frame(m_pGraphicDevice.Get_FrameIndex()));
    
    auto* CommandList = m_pGraphicDevice.Get_CommandList();
    const auto View = m_pGraphicDevice.Get_CurrentView();

    CommandList->RSSetViewports(1, &View.Viewport);
    CommandList->RSSetScissorRects(1, &View.ScissorRect);
    CommandList->OMSetRenderTargets(1, &View.RTV, FALSE, nullptr);

    constexpr float ClearColor[4] = {0.05f, 0.08f, 1.00f, 1.f};

    CommandList->ClearRenderTargetView(View.RTV, ClearColor, 0, nullptr);
    
    DX_TRY(Ensure_HelmetModelLoaded());
    m_pRenderManager.Clear_DrawList();

    m_pEngineGUI.Begin_Frame();
    m_pEngineGUI.Draw_DebugWindow(m_pRenderManager, m_pEngineGPUProfiler);
    m_pEngineGUI.Draw_Hierarchy(ActiveScene);
    m_pEngineGUI.Draw_Detail(ActiveScene);
    m_pEngineGUI.Draw_SelectedGizmo(ActiveScene, m_pActiveCamera->Get_View(), m_pActiveCamera->Get_Projection());
    
    {
        CPU_PROFILE_SCOPE("Update_LightingConstants");
        Update_LightingConstants(ActiveScene);
    }
    
    DX_TRY(Submit_SceneMeshes(ActiveScene));
    
    {
        CPU_PROFILE_SCOPE("m_pRenderManager::Render");

        DX_TRY(m_pRenderManager.Render(&m_pEngineGPUProfiler));
    }
    

    m_pEngineGUI.Render();

    const HRESULT SubmitResult = m_pGraphicDevice.End_Frame();
    if (FAILED(SubmitResult)) return SubmitResult;

    m_pEngineGPUProfiler.On_FrameSubmitted(CPUFrameID);
    return SubmitResult;
}

HRESULT  GameInstance::ShutDown() {
    if (!m_pGraphicDevice.Get_Device()) return S_OK;
    bool CanReleaseResources = false;
    
    const HRESULT Result = m_pGraphicDevice.Prepare_Shutdown(CanReleaseResources);
    if (!CanReleaseResources) return Result;

    m_pEngineGPUProfiler.ShutDown();  
    m_pEngineGUI.Shutdown();
    Shutdown_TestMesh();
    m_bResizePending = false;
    
    m_bResizePending = false;
    
    m_pLightManager  .Shutdown();
    m_pSoundManager  .Shutdown();
    m_pGameController.Shutdown();
    m_pRenderManager .ShutDown();
    
    m_pGraphicDevice.Reset_Initialization();
    
    return Result;
}

GameInstance& GameInstance::Get_Instance() {
    static GameInstance instance;
    return instance;
}

HRESULT GameInstance::Ensure_HelmetModelLoaded()
{
    if (m_bModelLoaded)
        return S_OK;

    const std::filesystem::path ModelPath =
        LR"(C:\Users\Yun\Desktop\DirectX12-Personal-Project\Assets\DamagedHelmet.glb)";

    DX_TRY(EngineModelLoader::Load(
        ModelPath,
        m_pGraphicDevice,
        m_pGraphicDevice.Get_CommandList(),
        m_Model));

    m_bModelLoaded = true;
    return S_OK;
}
void GameInstance::Shutdown_TestMesh() {
    m_pRenderManager.Clear_DrawList();
    m_Model = {};
    m_bModelLoaded = false;
}

HRESULT GameInstance::Update_CameraProjection() {
    return Update_CameraProjection(*m_pActiveCamera);
}

HRESULT GameInstance::Update_CameraProjection(Camera& TargetCamera) {
    const auto& Desc = m_pGraphicDevice.Get_GraphicDeviceDesc();

    if (Desc.m_iWindowWidth == 0 || Desc.m_iWindowHeight == 0)
        return E_INVALIDARG;

    const float AspectRatio =
        static_cast<float>(Desc.m_iWindowWidth) /
        static_cast<float>(Desc.m_iWindowHeight);

    return TargetCamera.Set_Perspective(
        DirectX::XM_PIDIV4, AspectRatio, 0.1f, 1000.f);
}

HRESULT GameInstance::Submit_SceneMeshes(const Scene& ActiveScene) {
    using namespace DirectX;

    const auto EditorParams = m_pEngineGUI.Get_MaterialDrawParams();

    for (const auto& Object : ActiveScene.Get_Objects()) {
        if (Object->Is_DestroyRequested())
            continue;

        const auto* Renderer = Object->Get_Component<MeshRenderer>();
        if (!Renderer)
            continue;

        const auto& Model = Renderer->Get_Model();
        if (Model.MeshMaterials.size() != Model.Meshes.size())
            return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);

        const auto ObjectWorld = Object->Get_Transform().Get_WorldMatrix();

        for (const auto& Instance : Model.Instances) {
            const size_t MeshIndex = Instance.MeshIndex;
            if (MeshIndex >= Model.Meshes.size() || !Model.Meshes[MeshIndex])
                return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);

            const auto World = XMLoadFloat4x4(&Instance.NodeWorld) * ObjectWorld;
            if (XMVectorGetX(XMMatrixDeterminant(World)) == 0.f)
                continue;

            TransformConstants Transform{};
            XMStoreFloat4x4(&Transform.World, World);
            Transform.ViewProjection = m_pActiveCamera->Get_ViewProjection();
            XMStoreFloat4x4(
                &Transform.WorldInverseTranspose,
                XMMatrixTranspose(XMMatrixInverse(nullptr, World)));

            const auto& Source = Model.MeshMaterials[MeshIndex];

            const auto ResolveSRV = [](const auto& Textures,
                                       std::optional<size_t> Index,
                                       D3D12_GPU_DESCRIPTOR_HANDLE& Out) -> HRESULT {
                Out = {};
                if (!Index.has_value())
                    return S_OK;

                if (*Index >= Textures.size() || !Textures[*Index])
                    return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);

                Out = Textures[*Index]->SRV.GPU;
                return S_OK;
            };

            D3D12_GPU_DESCRIPTOR_HANDLE BaseColorSRV{};
            D3D12_GPU_DESCRIPTOR_HANDLE MetallicRoughnessSRV{};

            DX_TRY(ResolveSRV(Model.Textures,
                              Source.BaseColorImageIndex,
                              BaseColorSRV));

            DX_TRY(ResolveSRV(Model.MetallicRoughnessTextures,
                              Source.MetallicRoughnessImageIndex,
                              MetallicRoughnessSRV));

            MaterialConstants Material{};
            Material.BaseColorFactor = Source.BaseColorFactor;
            Material.UVScale = EditorParams.UVScale;
            Material.Metallic = Source.MetallicFactor;
            Material.Roughness = Source.RoughnessFactor;

            Material.UseBaseColorTexture =
                (EditorParams.UseBaseColorTexture != 0 && BaseColorSRV.ptr != 0) ? 1u : 0u;

            Material.UseMetallicRoughnessTexture =
                MetallicRoughnessSRV.ptr != 0 ? 1u : 0u;

            DX_TRY(m_pRenderManager.Submit_Mesh(
                *Model.Meshes[MeshIndex], Transform, Material,
                BaseColorSRV, MetallicRoughnessSRV));
        }
    }

    return S_OK;
}

void GameInstance::Update_LightingConstants(const Scene& ActiveScene) {
    using namespace DirectX;

    LightingConstants Constants{};

    const auto& ViewProjection =m_pActiveCamera->Get_ViewProjection();
    XMStoreFloat4x4(
        &Constants.InverseViewProjection,
        XMMatrixInverse(nullptr, XMLoadFloat4x4(&ViewProjection)));

    const auto& Position = m_pActiveCamera->Get_Position();
    Constants.CameraPosition = {Position.x, Position.y, Position.z, 0.f};

    m_pLightManager.Collect(ActiveScene, Constants);

    m_pRenderManager.Set_LightingConstants(Constants);
    m_pRenderManager.Set_DebugDepthRange(m_pActiveCamera->Get_NearZ(), m_pActiveCamera->Get_FarZ());
}

HRESULT GameInstance::Set_ActiveCamera(Camera& NewCamera) {
    DX_TRY(Update_CameraProjection(NewCamera));

    m_pActiveCamera = &NewCamera;
    return S_OK;
}

bool GameInstance::Try_GetSelectedObjectPosition(Scene& ActiveScene, DirectX::XMFLOAT3& OutPosition) const noexcept {
    const auto* Selected = ActiveScene.Find_Object(m_pEngineGUI.Get_SelectedObjectID());

    if (!Selected) return false;

    OutPosition = Selected->Get_Transform().Get_Position();
    return true;
}