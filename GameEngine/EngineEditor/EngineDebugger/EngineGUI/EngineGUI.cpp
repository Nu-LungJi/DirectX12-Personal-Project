#include "EngineGUI.h"
#include "GraphicDevice.h"
#include "GraphicsTypes.h"
#include "RenderManager.h"
#include "EngineGPUProfiler.h"
#include "EngineComponent/Scene/Scene.h"
#include "EngineComponent/LightComponent/LightComponent.h"
#include "EngineComponent/MeshRenderer/MeshRenderer.h"

ENGINE_USE
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

namespace {
    void Draw_GPUFrameHistory(const EngineGPUProfiler& Profiler, std::optional<GPUFrameTiming>& PinnedFrame) {
        const auto& History = Profiler.Get_FrameHistory();
        if (History.empty())
            return;

        static std::vector<double> FrameIDs;
        static std::vector<double> PassTotalsMs;
        FrameIDs.clear();
        PassTotalsMs.clear();
        FrameIDs.reserve(History.size());
        PassTotalsMs.reserve(History.size());

        for (const auto& Frame : History) {
            FrameIDs.push_back(static_cast<double>(Frame.m_iFrameID));
            PassTotalsMs.push_back(Frame.Get_MeasuredPassTotalMs());
        }

        ImGui::Text("GPU Frame History (%zu frames)", History.size());

        if (ImPlot::BeginPlot("##GPUFrameHistory", ImVec2(-1.f, 200.f), ImPlotFlags_NoTitle)) {
            ImPlot::SetupAxes("GPU Frame ID", "Time (ms)",
                              ImPlotAxisFlags_AutoFit, ImPlotAxisFlags_AutoFit);

            ImPlot::PlotBars("Measured passes", FrameIDs.data(), PassTotalsMs.data(),
                             static_cast<int>(History.size()), 0.8);

            const double BudgetMs = 1000.0 / 60.0;
            const double LineX[] = { FrameIDs.front() - 0.5, FrameIDs.back() + 0.5 };
            const double LineY[] = { BudgetMs, BudgetMs };
            ImPlot::PlotLine("60 FPS budget", LineX, LineY, 2);
            
            if (ImPlot::IsPlotHovered()) {
                const ImPlotPoint Mouse = ImPlot::GetPlotMousePos();
                constexpr double HalfBarWidth = 0.4;  // 기존 PlotBars 너비가 0.8

                for (const auto& Frame : History) {
                    const double CenterX = static_cast<double>(Frame.m_iFrameID);
                    const double Height = Frame.Get_MeasuredPassTotalMs();

                    if (std::abs(Mouse.x - CenterX) > HalfBarWidth)
                        continue;

                    if (Mouse.y < 0.0 || Mouse.y > Height)
                        continue;

                    ImGui::SetTooltip(
                        "GPU frame #%llu\nMeasured passes: %.3f ms\nClick to pin",
                        static_cast<unsigned long long>(Frame.m_iFrameID),
                        Height);

                    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
                        PinnedFrame = Frame;

                    break;
                }
            }
            
            ImPlot::EndPlot();
        }
    }
    
    void Draw_GPUPassTimeline(const GPUFrameTiming& Frame, bool IsPinned) {
    struct PassRow {
        const char* Name;
        double StartMs;
        double DurationMs;
        ImU32 Color;
    };
        
    const PassRow Rows[] = {
        { "Geometry", Frame.m_dGeometryStartMs, Frame.m_dGeometryMs,
          IM_COL32(75, 155, 225, 255) },

        { "Light", Frame.m_dLightStartMs, Frame.m_dLightMs,
          IM_COL32(235, 175, 70, 255) },

        { Frame.m_bUsedDebugView ? "Debug View" : "Tone Mapping",
          Frame.m_dOutputStartMs, Frame.m_dOutputMs,
          IM_COL32(95, 190, 135, 255) }
    };

    double EndMs = 0.0;
    for (const auto& Row : Rows)
        EndMs = (std::max)(EndMs, Row.StartMs + Row.DurationMs);

    ImGui::TextUnformatted("GPU Pass Timeline");

    if (EndMs <= 0.0) {
        ImGui::TextDisabled("No measurable GPU pass duration.");
        return;
    }

    // 마지막으로 그린 고정 프레임. 0은 Live 상태를 뜻한다.
    static uint64_t LastPinnedFrameID = 0;

    bool FitRequested = false;
    if (IsPinned) {
        ImGui::SameLine();
        FitRequested = ImGui::SmallButton("Fit Frame");
    }

    if (!ImPlot::BeginPlot("##GPUPassTimeline", ImVec2(-1.f, 160.f),
                           ImPlotFlags_NoTitle | ImPlotFlags_NoLegend))
        return;

    const ImPlotAxisFlags XFlags =
        IsPinned ? ImPlotAxisFlags_None : ImPlotAxisFlags_Lock;

    ImPlot::SetupAxes("Time from Geometry start (ms)", nullptr,
                      XFlags,
                      ImPlotAxisFlags_Lock | ImPlotAxisFlags_Invert);

    const bool NewPinnedFrame = IsPinned && LastPinnedFrameID != Frame.m_iFrameID;

    if (!IsPinned || NewPinnedFrame || FitRequested) {
        ImPlot::SetupAxisLimits(ImAxis_X1, 0.0, EndMs * 1.03, ImGuiCond_Always);
    }

    // 세 패스의 행 위치는 고정한다.
    ImPlot::SetupAxisLimits(ImAxis_Y1, -0.5, 2.5, ImGuiCond_Always);

    LastPinnedFrameID = IsPinned ? Frame.m_iFrameID : 0;

    const double Ticks[] = { 0.0, 1.0, 2.0 };
    const char* Labels[] = { Rows[0].Name, Rows[1].Name, Rows[2].Name };
    ImPlot::SetupAxisTicks(ImAxis_Y1, Ticks, 3, Labels);

    ImDrawList* DrawList = ImPlot::GetPlotDrawList();
    const ImPlotPoint Mouse = ImPlot::GetPlotMousePos();
    const bool Hovered = ImPlot::IsPlotHovered();

    ImPlot::PushPlotClipRect();

    for (int i = 0; i < 3; ++i) {
        const auto& Row = Rows[i];
        const double PassEndMs = Row.StartMs + Row.DurationMs;
        const double Top = i - 0.28;
        const double Bottom = i + 0.28;

        const ImVec2 Min = ImPlot::PlotToPixels(Row.StartMs, Top);
        const ImVec2 Max = ImPlot::PlotToPixels(PassEndMs, Bottom);
        DrawList->AddRectFilled(Min, Max, Row.Color);

        if (Hovered && Mouse.x >= Row.StartMs && Mouse.x <= PassEndMs &&
            Mouse.y >= Top && Mouse.y <= Bottom) {
            ImGui::SetTooltip("%s\nStart: %.3f ms\nEnd: %.3f ms\nDuration: %.3f ms",
                              Row.Name, Row.StartMs, PassEndMs, Row.DurationMs);
        }
    }

    ImPlot::PopPlotClipRect();
    ImPlot::EndPlot();
}
    
    struct GPUPassStats {
        std::size_t SampleCount = 0;
        double TotalMs = 0.0;
        double MaxMs = 0.0;
        GPUFrameTiming WorstFrame{};

        void Add(const GPUFrameTiming& Frame, double DurationMs) {
            if (SampleCount == 0 || DurationMs > MaxMs) {
                MaxMs = DurationMs;
                WorstFrame = Frame;
            }

            TotalMs += DurationMs;
            ++SampleCount;
        }
    };
    
    template <typename FrameRange>
    std::array<GPUPassStats, 5> Calculate_GPUStats(const FrameRange& Frames) {
        std::array<GPUPassStats, 5> Stats{};

        for (const auto& Frame : Frames) {
            Stats[0].Add(Frame, Frame.m_dGeometryMs);
            Stats[1].Add(Frame, Frame.m_dLightMs);

            const std::size_t OutputRow = Frame.m_bUsedDebugView ? 3 : 2;
            Stats[OutputRow].Add(Frame, Frame.m_dOutputMs);

            Stats[4].Add(Frame, Frame.Get_MeasuredPassTotalMs());
        }

        return Stats;
    }
    
    void Draw_GPUPassStatistics(const EngineGPUProfiler& Profiler, std::optional<GPUFrameTiming>& PinnedFrame) {
    const auto& History = Profiler.Get_FrameHistory();

    static std::array<GPUPassStats, 5> Stats{};
    static std::size_t FrameCount = 0;
    static uint64_t LastSampledFrameID = 0;
    static double NextRefreshTime = 0.0;

    if (History.empty()) {
        FrameCount = 0;
        LastSampledFrameID = 0;
        NextRefreshTime = 0.0;
        return;
    }

    const double Now = ImGui::GetTime();
    const uint64_t LatestID = History.back().m_iFrameID;

    if (FrameCount == 0 || LatestID < LastSampledFrameID || Now >= NextRefreshTime) {
        Stats = Calculate_GPUStats<std::deque<GPUFrameTiming>>(History);
        
        FrameCount = History.size();
        LastSampledFrameID = LatestID;
        NextRefreshTime = Now + 1.0;
    }

    ImGui::Text("Pass Statistics | Latest %zu frames", FrameCount);

    constexpr ImGuiTableFlags Flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp;

    if (!ImGui::BeginTable("##GPUPassStatistics", 5, Flags))
        return;

    ImGui::TableSetupColumn("Pass");
    ImGui::TableSetupColumn("Samples");
    ImGui::TableSetupColumn("Avg (ms)");
    ImGui::TableSetupColumn("Max (ms)");
    ImGui::TableSetupColumn("Peak frame");
    ImGui::TableHeadersRow();

    const char* Names[] = { "Geometry", "Light", "Tone Mapping", "Debug View", "Measured Pass Total" };

    for (std::size_t i = 0; i < Stats.size(); ++i) {
        const auto& Row = Stats[i];
        ImGui::TableNextRow();

        ImGui::TableSetColumnIndex(0);
        ImGui::TextUnformatted(Names[i]);

        ImGui::TableSetColumnIndex(1);
        ImGui::Text("%zu", Row.SampleCount);

        if (Row.SampleCount == 0) {
            for (int Column = 2; Column < 5; ++Column) {
                ImGui::TableSetColumnIndex(Column);
                ImGui::TextDisabled("-");
            }
            continue;
        }

        ImGui::TableSetColumnIndex(2);
        ImGui::Text("%.3f", Row.TotalMs / static_cast<double>(Row.SampleCount));

        ImGui::TableSetColumnIndex(3);
        ImGui::Text("%.3f", Row.MaxMs);

        ImGui::TableSetColumnIndex(4);
        char Label[64];
        std::snprintf(Label, sizeof(Label), "#%llu",
                      static_cast<unsigned long long>(Row.WorstFrame.m_iFrameID));

        // 여러 패스가 같은 프레임에서 최대가 되어도 버튼 ID는 행마다 고유하다.
        ImGui::PushID(static_cast<int>(i));
        if (ImGui::SmallButton(Label))
            PinnedFrame = Row.WorstFrame;
        ImGui::PopID();
    }

    ImGui::EndTable();
}
    
    void Draw_GPUTimingPanel(const EngineGPUProfiler& Profiler, std::optional<GPUFrameTiming>& PinnedFrame) {
        Draw_GPUFrameHistory(Profiler, PinnedFrame);
        
        ImGui::Separator();
        Draw_GPUPassStatistics(Profiler, PinnedFrame);
        
        const auto& Latest = Profiler.Get_LatestTiming();
        if (Latest.m_iFrameID == 0) {
            PinnedFrame.reset();
            ImGui::TextDisabled("Waiting for the first completed GPU frame...");
            return;
        }

        if (PinnedFrame.has_value()) {
            if (ImGui::SmallButton("Live"))
                PinnedFrame.reset();

            ImGui::SameLine();
        }

        static GPUFrameTiming LiveTiming{};
        static double NextRefreshTime = 0.0;

        const double Now = ImGui::GetTime();

        if (PinnedFrame.has_value()) {
            // Live 버튼을 누르면 그 프레임에 바로 최신 결과를 가져온다.
            NextRefreshTime = 0.0;
        }
        else if (LiveTiming.m_iFrameID == 0 ||  Latest.m_iFrameID < LiveTiming.m_iFrameID || Now >= NextRefreshTime) {
            LiveTiming = Latest;
            NextRefreshTime = Now + 1.0;
        }

        const GPUFrameTiming& Timing = PinnedFrame ? *PinnedFrame : LiveTiming;

        ImGui::Text("%s | GPU frame #%llu",
                    PinnedFrame ? "Pinned" : "Live",
                    static_cast<unsigned long long>(Timing.m_iFrameID));

        Draw_GPUPassTimeline(Timing, PinnedFrame.has_value());
        constexpr ImGuiTableFlags Flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH;

        if (ImGui::BeginTable("##GPUProfilerPasses", 2, Flags)) {
            ImGui::TableSetupColumn("Render pass", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("GPU time (ms)", ImGuiTableColumnFlags_WidthFixed);
            ImGui::TableHeadersRow();

            const auto DrawRow = [](const char* Name, double Milliseconds) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted(Name);
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%.4f", Milliseconds);
            };

            DrawRow("Geometry", Timing.m_dGeometryMs);
            DrawRow("Light", Timing.m_dLightMs);
            DrawRow(Timing.m_bUsedDebugView ? "Debug View" : "Tone Mapping", Timing.m_dOutputMs);

            ImGui::EndTable();
        }

        const double PassTotalMs = Timing.m_dGeometryMs + Timing.m_dLightMs + Timing.m_dOutputMs;

        ImGui::Text("Measured Pass Total: %.4f ms", PassTotalMs);
    }
} // namespace

void ENGINE::Draw_CPUFrameGPUTimeline(const GPUFrameTiming& Frame) {
    Draw_GPUPassTimeline(Frame, false);
}

HRESULT EngineGUI::Initialize(GraphicDevice& Device) {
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

void EngineGUI::Draw_Hierarchy(Scene& scene)
{
    if (ImGui::Begin("Hierarchy")) {
        ImGui::TextUnformatted(scene.Is_Dirty() ? "Scene *" : "Scene");

        for (const auto& object : scene.Get_Objects()) {
            if (!object->Is_DestroyRequested() &&
                object->Get_ParentID() == InvalidObjectID) {
                Draw_ObjectNode(scene, *object);
                }
        }
    }
    ImGui::End();
}
void EngineGUI::Draw_Detail(Scene& scene)
{
    GameObject* selected = scene.Find_Object(m_SelectedObjectID);
    if (!selected)
        Clear_Selection();

    if (ImGui::Begin("Detail")) {
        if (selected) {
            ImGui::TextUnformatted(selected->Get_Name().c_str());
            ImGui::Separator();
            if (ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen)) {
                if (Draw_TransformEditor(selected->Get_Transform()))
                    scene.Mark_Dirty();
            }
            
            bool componentChanged = false;
            constexpr float maxLightValue = std::numeric_limits<float>::max();

            if (auto* point = selected->Get_Component<PointLight>();
                point && ImGui::CollapsingHeader("Point Light")) {
                ImGui::PushID("PointLight");

                componentChanged |= ImGui::Checkbox("Enabled", &point->Enabled);
                componentChanged |= ImGui::ColorEdit3("Color", &point->Color.x);
                componentChanged |= ImGui::DragFloat(
                    "Intensity", &point->Intensity, 0.05f,
                    0.0f, maxLightValue, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                componentChanged |= ImGui::DragFloat(
                    "Range", &point->Range, 0.05f,
                    0.0f, maxLightValue, "%.2f", ImGuiSliderFlags_AlwaysClamp);

                ImGui::PopID();
                }

            if (auto* sun = selected->Get_Component<DirectionalLight>();
                sun && ImGui::CollapsingHeader("Directional Light")) {
                ImGui::PushID("DirectionalLight");

                componentChanged |= ImGui::Checkbox("Enabled", &sun->Enabled);
                componentChanged |= ImGui::ColorEdit3("Color", &sun->Color.x);
                componentChanged |= ImGui::DragFloat(
                    "Intensity", &sun->Intensity, 0.05f,
                    0.0f, maxLightValue, "%.2f", ImGuiSliderFlags_AlwaysClamp);

                ImGui::PopID();
                }

            if (selected->Get_Component<MeshRenderer>() &&
                ImGui::CollapsingHeader("Mesh Renderer")) {
                ImGui::TextUnformatted("Mesh renderer attached");
                }

            if (componentChanged)
                scene.Mark_Dirty();
            
        } else {
            ImGui::TextDisabled("Select an object in Hierarchy.");
        }
    }
    ImGui::End();
}
void EngineGUI::Draw_ObjectNode(const Scene& scene, const GameObject& object)
{
    const auto isChild = [&](const auto& candidate) {
        return !candidate->Is_DestroyRequested() &&
               candidate->Get_ParentID() == object.Get_ID();
    };

    const auto& objects = scene.Get_Objects();
    const bool hasChildren = std::any_of(objects.begin(), objects.end(), isChild);

    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow |
                               ImGuiTreeNodeFlags_SpanAvailWidth;

    if (!hasChildren)
        flags |= ImGuiTreeNodeFlags_Leaf;

    if (m_SelectedObjectID == object.Get_ID())
        flags |= ImGuiTreeNodeFlags_Selected;

    const std::string widgetID = std::to_string(object.Get_ID());
    const bool open = ImGui::TreeNodeEx(
        widgetID.c_str(), flags, "%s", object.Get_Name().c_str());

    if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen())
        m_SelectedObjectID = object.Get_ID();

    if (open) {
        if (hasChildren) {
            for (const auto& child : objects) {
                if (isChild(child))
                    Draw_ObjectNode(scene, *child);
            }
        }
        ImGui::TreePop();
    }
}

void EngineGUI::Shutdown() {
    m_PinnedGPUFrame.reset();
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

void ENGINE::EngineGUI::Draw_DebugWindow(RenderManager& Renderer, const EngineGPUProfiler& GPUProfiler) {
    if (!m_bInitialized) return;
    if (ImGui::Begin("Engine Debugger")) {
        ImGui::TextUnformatted("ImGui Connected.");
        ImGui::Separator();

        if (ImGui::Button("Open CPU Profiler")) {
            m_CPUProfilerPanel.Set_Open(true);
        }
        if (ImGui::Button("Open GPU Profiler")) {
            m_bGPUProfilerOpen = true;
        }
        if (ImGui::Button("Open Material Editor")) {
            m_MaterialEditor.Set_Open(true);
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

        if (const auto* SceneColor = Renderer.Get_RenderTarget(RenderTargetID::SceneColor))
        {
            const auto& Desc = SceneColor->Get_RenderTargetDesc();
            ImGui::Text("Render resolution: %u x %u", Desc.RenderTargetWidth, Desc.RenderTargetHeight);
        }
    }
    
    ImGui::End();
    
    // Draw the profiler as an independent ImGui window.
    m_CPUProfilerPanel.Render(GPUProfiler);
    if (m_bGPUProfilerOpen) {
        ImGui::SetNextWindowSize(ImVec2(360.0f, 220.0f), ImGuiCond_FirstUseEver);
        if (ImGui::Begin("GPU Profiler", &m_bGPUProfilerOpen)) {
            Draw_GPUTimingPanel(GPUProfiler, m_PinnedGPUFrame);

            ImGui::SeparatorText("Capture Comparison");

            const auto& History = GPUProfiler.Get_FrameHistory();

            ImGui::BeginDisabled(History.empty());

            if (ImGui::Button("Capture recent frames as A"))
                m_GPUCaptureA.assign(History.begin(), History.end());

            ImGui::SameLine();

            if (ImGui::Button("Capture recent frames as B"))
                m_GPUCaptureB.assign(History.begin(), History.end());

            ImGui::EndDisabled();

            ImGui::Text("A: %zu frames   B: %zu frames",
                        m_GPUCaptureA.size(), m_GPUCaptureB.size());
        }

        ImGui::End();  // GPU Profiler 창 끝
    }
    m_MaterialEditor.Draw(m_pNodeEditor);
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

void EngineGUI::Draw_SelectedGizmo(Scene& ActiveScene, const DirectX::XMFLOAT4X4& View,
    const DirectX::XMFLOAT4X4& Projection) {
    using namespace DirectX;

    auto* Selected = ActiveScene.Find_Object(m_SelectedObjectID);
    if (!Selected)
        return;

    auto& Target = Selected->Get_Transform();

    XMFLOAT4X4 Before{};
    XMStoreFloat4x4(&Before, Target.Get_WorldMatrix());

    XMFLOAT4X4 Edited = Before;
    Draw_Gizmo(View, Projection, Edited);

    bool Changed = false;
    for (size_t Row = 0; Row < 4; ++Row) {
        for (size_t Col = 0; Col < 4; ++Col) {
            if (Before.m[Row][Col] != Edited.m[Row][Col])
                Changed = true;
        }
    }

    if (!Changed)
        return;

    XMVECTOR Scale;
    XMVECTOR Rotation;
    XMVECTOR Position;
    if (!XMMatrixDecompose(&Scale, &Rotation, &Position, XMLoadFloat4x4(&Edited)))
        return;

    Target.Set_Scale(Scale);
    Target.Set_Rotation(XMQuaternionNormalize(Rotation));
    Target.Set_Position(Position);
    ActiveScene.Mark_Dirty();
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

bool EngineGUI::Draw_TransformEditor(Transform& target)
{
    using namespace DirectX;

    bool changed = false;

    auto position = target.Get_Position();
    if (ImGui::DragFloat3("Position", &position.x, 0.05f)) {
        target.Set_Position(position);
        changed = true;
    }

    auto rotation = target.Get_Rotation();
    if (ImGui::DragFloat4("Rotation (Quaternion)", &rotation.x, 0.01f)) {
        const XMVECTOR q = XMLoadFloat4(&rotation);
        if (XMVectorGetX(XMVector4LengthSq(q)) > 1e-8f) {
            target.Set_Rotation(XMQuaternionNormalize(q));
            changed = true;
        }
    }

    auto scale = target.Get_Scale();
    if (ImGui::DragFloat3("Scale", &scale.x, 0.01f)) {
        target.Set_Scale(scale);
        changed = true;
    }

    return changed;
}