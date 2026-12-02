#include "EngineGUI.h"
#include "GraphicDevice.h"
#include "GraphicsTypes.h"
#include "RenderManager.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

HRESULT ENGINE::EngineGUI::Initialize(GraphicDevice& Device) {
    if (m_pGraphicDevice) return E_UNEXPECTED;
    
    const auto& Desc = Device.Get_GraphicDeviceDesc();
    
    if (!Device.Get_Device() || !Device.Get_CommandQueue() || !Device.Get_ResourceAllocator().Get_Heap() ||
            !Desc.m_hWnd || Desc.m_iBackBufferCount == 0)
        return E_INVALIDARG;
    
    m_pGraphicDevice = &Device;
    
    HRESULT Result = Initialize_Context();
    if (SUCCEEDED(Result))  Result = Initialize_Platform(Desc.m_hWnd);
    if (SUCCEEDED(Result))  Result = Initialize_Renderer();

    if (FAILED(Result)) {
        Shutdown();
        return Result;
    }

    m_bInitialized = true;
    
    // Editor Default Font
    auto io = ImGui::GetIO();
    io.Fonts->AddFontFromFileTTF("Asset/NotoSansKR-Regular.ttf", 18.0f, nullptr, io.Fonts->GetGlyphRangesKorean());
    
    return S_OK;
}


HRESULT ENGINE::EngineGUI::Initialize_Context() {
    IMGUI_CHECKVERSION();

    m_pImGuiContext = ImGui::CreateContext();
    if (!m_pImGuiContext) return E_OUTOFMEMORY;

    ImGui::SetCurrentContext(m_pImGuiContext);
    ImGui::StyleColorsDark();
    
    m_pImPlotContext = ImPlot::CreateContext();
    if (!m_pImPlotContext) return E_OUTOFMEMORY;

    ImPlot::SetCurrentContext(m_pImPlotContext);

    ax::NodeEditor::Config Config{};
    Config.SettingsFile = nullptr; // 노드 배치는 실행 중에만 유지

    m_pNodeEditor = ax::NodeEditor::CreateEditor(&Config);
    return m_pNodeEditor ? S_OK : E_OUTOFMEMORY;
}

HRESULT ENGINE::EngineGUI::Initialize_Platform(HWND Window) {
    m_bPlatformInitialized = ImGui_ImplWin32_Init(Window);
    return m_bPlatformInitialized ? S_OK : E_FAIL;
}

HRESULT ENGINE::EngineGUI::Initialize_Renderer() {
    const auto& Desc = m_pGraphicDevice->Get_GraphicDeviceDesc();

    ImGui_ImplDX12_InitInfo Info{};
    Info.Device         = m_pGraphicDevice->Get_Device();
    Info.CommandQueue   = m_pGraphicDevice->Get_CommandQueue();
    Info.NumFramesInFlight = Desc.m_iBackBufferCount;
    Info.RTVFormat      = Desc.m_BackBufferFormat;
    Info.DSVFormat      = DXGI_FORMAT_UNKNOWN;

    Info.UserData = this;
    Info.SrvDescriptorHeap      = m_pGraphicDevice->Get_ResourceAllocator().Get_Heap();
    Info.SrvDescriptorAllocFn   = &EngineGUI::Allocate_SRV;
    Info.SrvDescriptorFreeFn    = &EngineGUI::Free_SRV;

    m_bRendererInitialized = ImGui_ImplDX12_Init(&Info);
    return m_bRendererInitialized ? S_OK : E_FAIL;
}

void ENGINE::EngineGUI::Allocate_SRV(ImGui_ImplDX12_InitInfo* Info, D3D12_CPU_DESCRIPTOR_HANDLE* OutCPU,
    D3D12_GPU_DESCRIPTOR_HANDLE* OutGPU) {
    auto& Allocator = static_cast<EngineGUI*>(Info->UserData)->m_pGraphicDevice->Get_ResourceAllocator();

    DescriptorAllocation Allocation{};
    if (FAILED(Allocator.Allocate(Allocation))) {
        OutputDebugStringW(L"EngineGUI: SRV allocation failed.\n");
        std::terminate();
    }

    *OutCPU = Allocation.CPU;
    *OutGPU = Allocation.GPU;
}

void ENGINE::EngineGUI::Free_SRV(ImGui_ImplDX12_InitInfo* Info, D3D12_CPU_DESCRIPTOR_HANDLE CPU,
    D3D12_GPU_DESCRIPTOR_HANDLE GPU) {
    auto& Allocator = static_cast<EngineGUI*>(Info->UserData)->m_pGraphicDevice->Get_ResourceAllocator();

    const auto* Device = Info->Device;
    const auto Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    const auto Start = Info->SrvDescriptorHeap->GetCPUDescriptorHandleForHeapStart();
    const UINT Stride = Info->Device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

    DescriptorAllocation Allocation{ static_cast<uint32_t>((CPU.ptr - Start.ptr) / Stride), CPU, GPU };

    if (FAILED(Allocator.Free(Allocation))) {
        OutputDebugStringW(L"EngineGUI: invalid SRV returned by DX12 backend.\n");
        std::terminate();
    }
}

void ENGINE::EngineGUI::Shutdown() {
    if (!m_pGraphicDevice) return;

    m_bInitialized = false;

    if (m_pImGuiContext) ImGui::SetCurrentContext(m_pImGuiContext);

    if (m_pNodeEditor) {
        ax::NodeEditor::SetCurrentEditor(nullptr);
        ax::NodeEditor::DestroyEditor(m_pNodeEditor);
        m_pNodeEditor = nullptr;
    }

    if (m_bRendererInitialized) {
        ImGui_ImplDX12_Shutdown();
        m_bRendererInitialized = false;
    }

    if (m_bPlatformInitialized) {
        ImGui_ImplWin32_Shutdown();
        m_bPlatformInitialized = false;
    }

    if (m_pImPlotContext) {
        ImPlot::DestroyContext(m_pImPlotContext);
        m_pImPlotContext = nullptr;
    }

    if (m_pImGuiContext) {
        ImGui::DestroyContext(m_pImGuiContext);
        m_pImGuiContext = nullptr;
    }
    
    m_pGraphicDevice = nullptr;
}

void ENGINE::EngineGUI::Begin_Frame() {
    ImGui_ImplDX12_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    
    ImGuizmo::BeginFrame();
}

void ENGINE::EngineGUI::Draw_DebugWindow(RenderManager& Renderer) {
    if (!m_bInitialized) return;
    if (ImGui::Begin("Engine Debugger")) {
        ImGui::TextUnformatted("ImGui Connected.");
        ImGui::Separator();

        if (ImGui::Button("Open CPU Profiler")) {
            m_CPUProfilerPanel.Set_Open(true);
        }
        ImGui::Separator();

        const auto Requested = Renderer.Get_RequestedGraphicsQuality();
        const auto& Preset = GraphicsPresetLookUp[static_cast<size_t>(Requested)];

        if (ImGui::BeginCombo("Graphics Quality", Preset.m_Name)) {
            for (size_t i = 0; i < GraphicsPresetLookUp.size(); ++i) {
                const auto Quality = static_cast<GraphicsQuality>(i);
                const bool Selected = Quality == Requested;

                if (ImGui::Selectable(GraphicsPresetLookUp[i].m_Name, Selected))
                    Renderer.Request_GraphicsQuality(Quality);

                if (Selected)
                    ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }

        if (const auto* SceneColor = Renderer.Get_RenderTarget(RenderTargetID::SceneColor)) {
            const auto& Desc = SceneColor->Get_RenderTargetDesc();
            ImGui::Text("Render resolution: %u x %u", Desc.RenderTargetWidth, Desc.RenderTargetHeight);
        }
    }
    
    ImGui::End();
    
    // Draw the profiler as an independent ImGui window.
    m_CPUProfilerPanel.Render();
}

void ENGINE::EngineGUI::Render() const {
    ImGui::Render();

    auto* CommandList   = m_pGraphicDevice->Get_CommandList();
    const auto View     = m_pGraphicDevice->Get_CurrentView();

    CommandList->OMSetRenderTargets(1, &View.RTV, FALSE, nullptr);
    CommandList->RSSetViewports(1, &View.Viewport);
    CommandList->RSSetScissorRects(1, &View.ScissorRect);

    ID3D12DescriptorHeap* Heaps[] = {
        m_pGraphicDevice->Get_ResourceAllocator().Get_Heap()
    };
    CommandList->SetDescriptorHeaps(1, Heaps);

    ImGui_ImplDX12_RenderDrawData(ImGui::GetDrawData(), CommandList);
}

LRESULT ENGINE::EngineGUI::Handle_Message(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam) {
    return m_bPlatformInitialized ? ImGui_ImplWin32_WndProcHandler(Window, Message, WParam, LParam) : 0;
}

void ENGINE::EngineGUI::Draw_Gizmo(const DirectX::XMFLOAT4X4& View, const DirectX::XMFLOAT4X4& Projection, DirectX::XMFLOAT4X4& World) {
    Draw_GizmoControls();

    const auto* Viewport = ImGui::GetMainViewport();
    if (Viewport->Size.x <= 0.f || Viewport->Size.y <= 0.f) return;

    constexpr ImGuizmo::OPERATION Operations[] = { ImGuizmo::TRANSLATE, ImGuizmo::ROTATE, ImGuizmo::SCALE };

    ImGuizmo::SetOrthographic(false);
    ImGuizmo::SetDrawlist(ImGui::GetForegroundDrawList());
    ImGuizmo::SetRect(Viewport->Pos.x, Viewport->Pos.y, Viewport->Size.x, Viewport->Size.y);

    auto EditedWorld = World;

    if (!ImGuizmo::Manipulate(&View._11, &Projection._11, Operations[m_iGizmoOperation],
        ImGuizmo::LOCAL, &EditedWorld._11)) return;

    // 크기가 0에 가까워 역행렬을 만들 수 없는 변경은 적용하지 않음.
    const float Determinant = DirectX::XMVectorGetX(DirectX::XMMatrixDeterminant(DirectX::XMLoadFloat4x4(&EditedWorld)));

    if (std::isfinite(Determinant) && std::abs(Determinant) > FLT_EPSILON) World = EditedWorld;
}

void ENGINE::EngineGUI::Draw_GizmoControls() {
    if (ImGui::Begin("Transform")) {
        ImGui::TextUnformatted("Target: Test Mesh 1");

        ImGui::RadioButton("Translate",   &m_iGizmoOperation, 0);
        ImGui::SameLine();
        ImGui::RadioButton("Rotate", &m_iGizmoOperation, 1);
        ImGui::SameLine();
        ImGui::RadioButton("Scale",  &m_iGizmoOperation, 2);
    }
    ImGui::End();
}

