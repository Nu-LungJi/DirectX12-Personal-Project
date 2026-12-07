#include "EngineCPUProfilerGUI.h"
#include "EngineCPUAnalyzer.h"
#include "EngineCPUProfiler.h"
ENGINE_USE

namespace {
    double To_Milliseconds(CPUProfileDuration Duration) noexcept {
        return std::chrono::duration<double, std::milli>(Duration).count();
    }
    
}

void EngineCPUProfilerGUI::Render(const EngineGPUProfiler& GPUProfiler) {
    if (!m_bOpen) return;
    ImGui::SetNextWindowSize(ImVec2(1150.f, 850.f), ImGuiCond_FirstUseEver);
    
    if (!ImGui::Begin("CPU Profiler", &m_bOpen)) {
        ImGui::End();
        return;
    }
    
    auto& Profiler = EngineCPUProfiler::GetInstance();
    
    // Read immutable completed frames only.
    const auto Frames = Profiler.Get_Recent_Frames(240);
    const auto Storage = Profiler.Get_StorageStats();
    
    // Rebuild the graph data.
    m_FrameIDs.clear();
    m_FrameTimesMs.clear();

    m_FrameIDs.reserve(Frames.size());
    m_FrameTimesMs.reserve(Frames.size());
    
    for (const auto& Frame : Frames) {
        if (!Frame) continue;

        if (Frame->m_EndTime < Frame->m_StartTime) continue;

        const double FrameTimeMs = std::chrono::duration<double, std::milli>(
                Frame->m_EndTime - Frame->m_StartTime ).count();

        m_FrameIDs.emplace_back(static_cast<double>(Frame->m_FrameID));
        m_FrameTimesMs.emplace_back(FrameTimeMs);
    }

    // --------------------------------------------------
    // 1. Profiler status
    // --------------------------------------------------
    
    const bool Enabled = Profiler.Is_Enabled();

    ImGui::SameLine();

    if (ImGui::SmallButton(Enabled ? "Pause Scopes" : "Resume Scopes")) Profiler.Set_Enabled(!Enabled);
    
    const ImVec4 StatusColor = Enabled ? ImVec4(0.35f, 0.85f, 0.55f, 1.f) : ImVec4(0.90f, 0.55f, 0.35f, 1.f);

    ImGui::TextColored(StatusColor, "Scope recording: %s", Enabled ? "Enabled" : "Disabled");
    ImGui::SameLine();

    if (!Frames.empty() && Frames.back()) {
        ImGui::Text("| Frame #%llu", static_cast<unsigned long long>(Frames.back()->m_FrameID));
    }

    ImGui::Separator();
    
    // --------------------------------------------------
    // 2. Statistics range
    // --------------------------------------------------
    
    ImGui::SliderInt("Statistics Window", &m_StatisticsWindow, 1, 240);

    if (m_FrameTimesMs.empty()) {
        ImGui::Spacing();
        ImGui::TextDisabled("No completed CPU profiling frames.");
        ImGui::TextDisabled("Check Begin_Frame() and End_Frame().");

        ImGui::End();
        return;
    }
    
    const auto Now = CPUProfileClock::now();

    if (m_LastOverviewUpdate == CPUProfileTimePoint{} || Now - m_LastOverviewUpdate >= std::chrono::seconds(1)) {
        const std::size_t Count = std::min(m_FrameTimesMs.size(), static_cast<std::size_t>(m_StatisticsWindow));

        const auto First = m_FrameTimesMs.end() - static_cast<std::ptrdiff_t>(Count);

        const double Total = std::accumulate(First, m_FrameTimesMs.end(), 0.0);

        const auto [MinIt, MaxIt] 
            = std::minmax_element(First, m_FrameTimesMs.end());

        m_CachedCurrentFrameTimeMs = m_FrameTimesMs.back();
        m_CachedAverageFrameTimeMs = Total / static_cast<double>(Count);

        m_CachedMinimumFrameTimeMs = *MinIt;
        m_CachedMaximumFrameTimeMs = *MaxIt;

        m_CachedUIFPS = ImGui::GetIO().Framerate;

        m_LastOverviewUpdate = Now;
    }

    const double Current = m_CachedCurrentFrameTimeMs;
    const double Average = m_CachedAverageFrameTimeMs;
    const double Minimum = m_CachedMinimumFrameTimeMs;
    const double Maximum = m_CachedMaximumFrameTimeMs;

    const float UIFPS = m_CachedUIFPS;

    
    // --------------------------------------------------
    // 3. Overview metrics
    // --------------------------------------------------

    if (ImGui::BeginTable("##CPUOverviewMetrics", 4, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_BordersInnerV)) {
        ImGui::TableNextColumn();
        ImGui::TextDisabled("UI FPS");
        ImGui::Text("%.1f", UIFPS);

        ImGui::TableNextColumn();
        ImGui::TextDisabled("CPU Frame");
        ImGui::Text("%.3f ms", Current);

        ImGui::TableNextColumn();
        ImGui::TextDisabled("Average");
        ImGui::Text("%.3f ms", Average);

        ImGui::TableNextColumn();
        ImGui::TextDisabled("Min / Max");
        ImGui::Text("%.2f / %.2f ms", Minimum, Maximum);

        ImGui::EndTable();
    }

    ImGui::Spacing();
    ImGui::Separator();
    
    // --------------------------------------------------
    // 4. CPU frame time graph
    // --------------------------------------------------

    ImGui::TextUnformatted("CPU Frame Time History");


constexpr std::size_t GraphFrameCount = 120;
constexpr double BarWidth = 0.8;
constexpr double BudgetMs = 1000.0 / 60.0;

std::vector<std::shared_ptr<const CPUProfileFrame>> GraphFrames;
std::vector<double> Positions;
std::vector<double> Durations;

const auto First = Frames.end() - std::min(Frames.size(), GraphFrameCount);
for (auto It = First; It != Frames.end(); ++It) {
    const auto& Frame = *It;
    if (!Frame || Frame->m_EndTime < Frame->m_StartTime)
        continue;

    Positions.push_back(static_cast<double>(GraphFrames.size()));
    Durations.push_back(To_Milliseconds(Frame->m_EndTime - Frame->m_StartTime));
    GraphFrames.push_back(Frame);
}

if (!GraphFrames.empty() &&
    ImPlot::BeginPlot("##CPUFrameTimeGraph", ImVec2(-1.f, 280.f),
                     ImPlotFlags_NoTitle)) {
    ImPlot::SetupAxes("Recent frames", "CPU time (ms)",
                      ImPlotAxisFlags_AutoFit, ImPlotAxisFlags_AutoFit);

    ImPlot::PlotBars("CPU Frame Time", Positions.data(), Durations.data(),
                     static_cast<int>(GraphFrames.size()), BarWidth);

    const double LineX[] = { -0.5, Positions.back() + 0.5 };
    const double LineY[] = { BudgetMs, BudgetMs };
    ImPlot::PlotLine("60 FPS budget", LineX, LineY, 2);

    if (ImPlot::IsPlotHovered()) {
        const ImPlotPoint Mouse = ImPlot::GetPlotMousePos();

        for (std::size_t Index = 0; Index < GraphFrames.size(); ++Index) {
            if (std::abs(Mouse.x - Positions[Index]) > BarWidth / 2.0 ||
                Mouse.y < 0.0 || Mouse.y > Durations[Index])
                continue;

            const auto& Frame = GraphFrames[Index];
            ImGui::SetTooltip("Frame #%llu\nCPU: %.3f ms",
                              static_cast<unsigned long long>(Frame->m_FrameID),
                              Durations[Index]);

            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
                Select_InspectionFrame(Frame);

            break;
        }
    }
    
    ImPlot::EndPlot();
}
    
    // --------------------------------------------------
    // 5. Storage information
    // --------------------------------------------------

    ImGui::Separator();

    const double HistoryMiB = static_cast<double>(Storage.m_HistoryBytes) / (1024.0 * 1024.0);

    ImGui::Text("History: %zu frames | %.2f MiB | Threads: %zu", Storage.m_StoredFrames, HistoryMiB, 
        Storage.m_RegisteredThreadContexts);

    if (Storage.m_DroppedScopeStarts > 0) {
        ImGui::TextColored(ImVec4(1.f, 0.70f, 0.35f, 1.f), "Dropped scope starts: %llu",
            static_cast<unsigned long long>(Storage.m_DroppedScopeStarts));
    }

    if (!Frames.empty() && Frames.back() && Frames.back()->m_DroppedRecordSegments > 0) {
        ImGui::TextColored(ImVec4(1.f, 0.70f, 0.35f, 1.f), "Dropped frame segments: %llu",
            static_cast<unsigned long long>(Frames.back()->m_DroppedRecordSegments));
    }

    // ----------------------------------------------------
    // 6. Analysis Panels
    // ----------------------------------------------------

    ImGui::Spacing();
    ImGui::Separator();

    Render_AnalysisPanels(Frames, GPUProfiler);

    ImGui::End();
}

void EngineCPUProfilerGUI::Update_ComparisonCapture(
    const EngineGPUProfiler& GPUProfiler) {
    if (m_ActiveCapture < 0)
        return;

    auto& Capture = m_ComparisonCaptures[m_ActiveCapture];

    if (Capture.Frames.size() < Capture.TargetCount) {
        const auto Recent = EngineCPUProfiler::GetInstance().Get_Recent_Frames(240);

        for (const auto& Frame : Recent) {
            if (!Frame || Frame->m_FrameID <= Capture.LastCPUFrameID)
                continue;

            if (Frame->m_FrameID != Capture.LastCPUFrameID + 1) {
                Capture.Interrupted = true;
                m_ActiveCapture = -1;
                return;
            }

            Capture.Frames.push_back({ Frame, std::nullopt, false });
            Capture.LastCPUFrameID = Frame->m_FrameID;

            if (Capture.Frames.size() == Capture.TargetCount)
                break;
        }
    }

    bool AllGPUResolved = true;
    for (auto& Frame : Capture.Frames) {
        if (!Frame.GPUResolved) {
            const auto ID = Frame.CPU->m_FrameID;
            Frame.GPU = GPUProfiler.Find_ByCPUFrameID(ID);
            Frame.GPUResolved = Frame.GPU.has_value() ||
                                !GPUProfiler.Is_ReadbackPending(ID);
        }

        AllGPUResolved &= Frame.GPUResolved;
    }

    if (Capture.Frames.size() == Capture.TargetCount && AllGPUResolved)
        m_ActiveCapture = -1;
}

void EngineCPUProfilerGUI::Render_ComparisonControls(std::uint64_t LastCompletedCPUFrameID) {
    ImGui::SliderInt("Capture frames", &m_ComparisonFrameCount, 1, 120);

    ImGui::BeginDisabled(m_ActiveCapture >= 0);
    const bool StartA = ImGui::Button("Capture A");
    ImGui::SameLine();
    const bool StartB = ImGui::Button("Capture B");
    ImGui::EndDisabled();

    if (StartA || StartB) {
        m_ActiveCapture = StartA ? 0 : 1;
        auto& Capture = m_ComparisonCaptures[m_ActiveCapture];
        Capture = {};
        Capture.TargetCount = static_cast<std::size_t>(m_ComparisonFrameCount);

        const auto ActiveCPUFrameID = EngineCPUProfiler::GetInstance().Get_ActiveFrameID();
        Capture.LastCPUFrameID = (std::max)(ActiveCPUFrameID, LastCompletedCPUFrameID);
    }

    for (int Index = 0; Index < 2; ++Index) {
        const auto& Capture = m_ComparisonCaptures[Index];
        if (Capture.TargetCount == 0)
            continue;

        const auto GPUReady = std::count_if(
            Capture.Frames.begin(), Capture.Frames.end(),
            [](const CapturedFrame& Frame) { return Frame.GPU.has_value(); });

        ImGui::Text("%c  CPU %zu/%zu  GPU %zu/%zu%s",
                    'A' + Index, Capture.Frames.size(), Capture.TargetCount,
                    static_cast<std::size_t>(GPUReady), Capture.TargetCount,
                    Capture.Interrupted ? "  (history gap)" :
                    m_ActiveCapture == Index ? "  (capturing)" : "  (finished)");
    }

    const auto& A = m_ComparisonCaptures[0];
const auto& B = m_ComparisonCaptures[1];

if (m_ActiveCapture >= 0 || A.Interrupted || B.Interrupted ||
    A.Frames.empty() || B.Frames.empty())
    return;

auto DrawMetric = [&](const char* Label, auto ReadMs) {
    auto Average = [&](const ComparisonCapture& Capture) {
        double Total = 0.0;
        std::size_t Count = 0;

        for (const auto& Frame : Capture.Frames) {
            if (const auto Value = ReadMs(Frame)) {
                Total += *Value;
                ++Count;
            }
        }

        return std::pair{ Count ? Total / static_cast<double>(Count) : 0.0,
                          Count };
    };

    const auto [MeanA, CountA] = Average(A);
    const auto [MeanB, CountB] = Average(B);

    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(Label);

    ImGui::TableNextColumn();
    if (CountA) ImGui::Text("%.3f ms (%zu)", MeanA, CountA);
    else ImGui::TextUnformatted("-");

    ImGui::TableNextColumn();
    if (CountB) ImGui::Text("%.3f ms (%zu)", MeanB, CountB);
    else ImGui::TextUnformatted("-");

    ImGui::TableNextColumn();
    if (CountA && CountB) ImGui::Text("%+.3f ms", MeanB - MeanA);
    else ImGui::TextUnformatted("-");
};

if (ImGui::BeginTable("##ProfilerComparison", 4, ImGuiTableFlags_Borders)) {
    ImGui::TableSetupColumn("Metric");
    ImGui::TableSetupColumn("A (samples)");
    ImGui::TableSetupColumn("B (samples)");
    ImGui::TableSetupColumn("B - A");
    ImGui::TableHeadersRow();

    DrawMetric("CPU Frame", [](const CapturedFrame& Frame) {
        return std::optional<double>{
            To_Milliseconds(Frame.CPU->m_EndTime - Frame.CPU->m_StartTime)
        };
    });

    auto DrawGPU = [&](const char* Label, double GPUFrameTiming::* Member) {
        DrawMetric(Label, [&](const CapturedFrame& Frame) -> std::optional<double> {
            if (Frame.GPU)
                return (*Frame.GPU).*Member;
            return std::nullopt;
        });
    };

    DrawGPU("Geometry", &GPUFrameTiming::m_dGeometryMs);
    DrawGPU("Light", &GPUFrameTiming::m_dLightMs);
    DrawGPU("Output", &GPUFrameTiming::m_dOutputMs);

    ImGui::EndTable();
}
}

// 분석할 프레임 선택, 분석 결과 캐싱, Statistics 갱신, 3개 패널 배치.
void EngineCPUProfilerGUI::Render_AnalysisPanels(const std::vector<std::shared_ptr<const CPUProfileFrame>>& Frames, const EngineGPUProfiler& GPUProfiler) {
    if (Frames.empty() || !Frames.back())
        return;

    const auto& LatestFrame = Frames.back();

    Render_CaptureControls(Frames);

    const auto Frame = m_InspectionFrame ? m_InspectionFrame : LatestFrame;

    // Analyze only when the inspected frame changes.
    if (m_AnalyzedFrame != Frame)
    {
        m_FrameAnalysis = EngineCPUAnalyzer::Analyze_Frame(*Frame);
        m_AnalyzedFrame = Frame;

        if (!m_InspectionFrame)
            m_bHasSelectedScope = false;
    }

    ImGui::Text(
        "Analyzed Frame: #%llu",
        static_cast<unsigned long long>(Frame->m_FrameID)
    );

    if (m_FrameAnalysis.m_bHasDroppedSegments)
        ImGui::TextDisabled("Warning: Dropped scope segments.");

    if (m_FrameAnalysis.m_bHasInvalidHierarchy)
        ImGui::TextDisabled("Warning: Invalid scope hierarchy.");

    // Refresh function statistics every second,
    // or immediately when the statistics window changes.
    const auto Now = CPUProfileClock::now();

    const bool WindowChanged =
        m_LastStatisticsWindow != m_StatisticsWindow;

    const bool RefreshDue =
        m_LastStatisticsUpdate == CPUProfileTimePoint{} ||
        Now - m_LastStatisticsUpdate >= std::chrono::seconds(1);

    if (WindowChanged || RefreshDue)
    {
        const std::size_t Count = std::min(
            Frames.size(),
            static_cast<std::size_t>(m_StatisticsWindow)
        );

        const auto First = Frames.end() -
            static_cast<std::ptrdiff_t>(Count);

        std::vector<std::shared_ptr<const CPUProfileFrame>>
            StatisticsFrames(First, Frames.end());

        m_FunctionStatistics =
            EngineCPUAnalyzer::Analyze_FrameList(StatisticsFrames);

        m_LastStatisticsUpdate = Now;
        m_LastStatisticsWindow = m_StatisticsWindow;
    }

    
        // STEP 09 : CPU Timeline
        ImGui::Spacing();
        ImGui::Separator();

        Render_Timeline(*Frame, m_FrameAnalysis);

        const auto CPUFrameID = Frame->m_FrameID;
        auto Timing = GPUProfiler.Find_ByCPUFrameID(CPUFrameID);

        if (m_InspectionFrame) {
            if (Timing)
                m_InspectionGPUTiming = Timing;

            if (m_InspectionGPUTiming &&
                m_InspectionGPUTiming->m_iCPUFrameID == CPUFrameID) {
                Timing = m_InspectionGPUTiming;
                }
        }

    if (Timing) {
        Draw_CPUFrameGPUTimeline(*Timing);
    } else if (GPUProfiler.Is_ReadbackPending(CPUFrameID)) {
        ImGui::TextDisabled("Waiting for GPU timing...");
    } else {
        ImGui::TextDisabled("No GPU timing for this frame.");
    }
        
        ImGui::Spacing();
        ImGui::Separator();
    
    
    // Arrange three panels horizontally.
    constexpr ImGuiTableFlags Flags =
        ImGuiTableFlags_Resizable |
        ImGuiTableFlags_BordersInnerV |
        ImGuiTableFlags_SizingStretchProp;

    if (ImGui::BeginTable("##CPUAnalysisLayout", 3, Flags))
    {
        ImGui::TableSetupColumn("Hierarchy", 0, 1.4f);
        ImGui::TableSetupColumn("Statistics", 0, 1.4f);
        ImGui::TableSetupColumn("Detail", 0, 1.0f);

        ImGui::TableNextRow();

        // Call Hierarchy
        ImGui::TableSetColumnIndex(0);
        ImGui::TextUnformatted("Call Hierarchy");

        if (ImGui::BeginChild(
            "##CPUCallHierarchy", ImVec2(0.f, 340.f), true))
        {
            Render_CallHierarchy(*Frame, m_FrameAnalysis);
        }
        ImGui::EndChild();

        // Statistics
        ImGui::TableSetColumnIndex(1);
        ImGui::TextUnformatted("Statistics");

        if (ImGui::BeginChild(
            "##CPUStatistics", ImVec2(0.f, 340.f), true))
        {
            Render_Statistics();
        }
        ImGui::EndChild();

        // Detail
        ImGui::TableSetColumnIndex(2);
        ImGui::TextUnformatted("Detail");

        if (ImGui::BeginChild(
            "##CPUDetail", ImVec2(0.f, 340.f), true))
        {
            Render_Detail(*Frame, m_FrameAnalysis);
        }
        ImGui::EndChild();

        ImGui::EndTable();
    }
}

// ParentIndex를 이용해 Scope 계층을 구성하고, 선택한 Scope 정보를 Detail에 전달.
void EngineCPUProfilerGUI::Render_CallHierarchy(const CPUProfileFrame& Frame, const CPUProfileFrameAnalysis& Analysis) {
    if (Frame.m_Threads.empty()) {
        ImGui::TextDisabled("No scopes captured.");
        return;
    }

    for (std::size_t t = 0; t < Frame.m_Threads.size(); ++t) {
        if (t >= Analysis.m_ThreadAnalysisList.size()) break;

        const auto& Thread = Frame.m_Threads[t];
        const auto& Records = Thread.m_Records;

        const auto& Timings = Analysis.m_ThreadAnalysisList[t].m_ScopeTimeList;

        if (Records.empty()) continue;

        // Reconstruct parent-child relationships.
        std::vector<std::vector<std::size_t>> Children(Records.size());

        std::vector<std::size_t> Roots;

        for (std::size_t i = 0; i < Records.size(); ++i) {
            const auto Parent = Records[i].m_iParentIndex;

            if (Parent != InvalidCPUProfileIndex && Parent < i) Children[Parent].emplace_back(i);
            else  Roots.emplace_back(i);
        }

        ImGui::PushID(static_cast<int>(t));

        const bool ThreadOpen = ImGui::TreeNodeEx(
            "Thread",
            ImGuiTreeNodeFlags_DefaultOpen,
            "Thread #%zu (%zu scopes)",
            t + 1,
            Records.size()
        );

        if (ThreadOpen)
        {
            std::function<void(std::size_t, std::size_t)>
                DrawRecord;

            DrawRecord = [&](std::size_t Index, std::size_t Depth)
            {
                if (Index >= Timings.size())
                    return;

                const auto& Record = Records[Index];
                const auto& Timing = Timings[Index];

                const bool HasChildren =
                    !Children[Index].empty();

                ImGui::PushID(static_cast<int>(Index));

                ImGuiTreeNodeFlags Flags =
                    ImGuiTreeNodeFlags_SpanAvailWidth |
                    ImGuiTreeNodeFlags_OpenOnArrow;

                if (!HasChildren)
                {
                    Flags |= ImGuiTreeNodeFlags_Leaf |
                             ImGuiTreeNodeFlags_NoTreePushOnOpen;
                }

                if (m_bHasSelectedScope &&
                    m_SelectedThreadIndex == t &&
                    m_SelectedRecordIndex == Index)
                {
                    Flags |= ImGuiTreeNodeFlags_Selected;
                }

                const bool Open = ImGui::TreeNodeEx(
                    "##Scope",
                    Flags,
                    "%.*s | I %.3f ms | E %.3f ms",
                    static_cast<int>(Record.m_sWorkName.size()),
                    Record.m_sWorkName.data(),
                    To_Milliseconds(Timing.m_InclusiveTime),
                    To_Milliseconds(Timing.m_ExclusiveTime)
                );

                // Select a scope and preserve its frame.
                if (ImGui::IsItemClicked() &&
                    !ImGui::IsItemToggledOpen())
                {
                    m_SelectedThreadIndex = t;
                    m_SelectedRecordIndex = Index;
                    m_bHasSelectedScope = true;

                    m_InspectionFrame = m_AnalyzedFrame;
                }

                if (Open && HasChildren)
                {
                    if (Depth >= 128)
                    {
                        ImGui::TextDisabled(
                            "Hierarchy depth limit reached."
                        );
                    }
                    else
                    {
                        for (const auto Child : Children[Index])
                            DrawRecord(Child, Depth + 1);
                    }

                    ImGui::TreePop();
                }

                ImGui::PopID();
            };

            for (const auto Root : Roots)
                DrawRecord(Root, 0);

            ImGui::TreePop();
        }

        ImGui::PopID();
    }
}


// Analyze_FrameList()가 계산한 함수별 Inclusive/Exclusive Time, 평균·최소·최대, 호출 횟수를 테이블로 표시.
void EngineCPUProfilerGUI::Render_Statistics() {
    ImGui::TextDisabled("Latest %d frames | refresh ~1s", m_StatisticsWindow);

    if (m_FunctionStatistics.empty()) {
        ImGui::TextDisabled("No function statistics.");
        return;
    }

    constexpr ImGuiTableFlags Flags =
        ImGuiTableFlags_Borders |
        ImGuiTableFlags_RowBg |
        ImGuiTableFlags_Resizable |
        ImGuiTableFlags_ScrollX |
        ImGuiTableFlags_ScrollY |
        ImGuiTableFlags_SizingFixedFit;

    if (ImGui::BeginTable("##CPUFunctionStatistics", 8, Flags, ImVec2(0.f, 285.f), 850.f)) {
        ImGui::TableSetupColumn("Scope", 0, 190.f);
        ImGui::TableSetupColumn("Total I", 0, 85.f);
        ImGui::TableSetupColumn("Total E", 0, 85.f);
        ImGui::TableSetupColumn("Avg", 0, 85.f);
        ImGui::TableSetupColumn("Min", 0, 85.f);
        ImGui::TableSetupColumn("Max", 0, 85.f);
        ImGui::TableSetupColumn("Calls", 0, 75.f);
        ImGui::TableSetupColumn("Frames", 0, 75.f);

        ImGui::TableHeadersRow();

        ImGuiListClipper Clipper;
        Clipper.Begin(static_cast<int>(m_FunctionStatistics.size()));

        while (Clipper.Step()) {
            for (int i = Clipper.DisplayStart; i < Clipper.DisplayEnd; ++i) {
                const auto& Stats = m_FunctionStatistics[i];

                ImGui::TableNextRow();

                ImGui::TableSetColumnIndex(0);
                ImGui::Text("%.*s", static_cast<int>(Stats.m_sName.size()), Stats.m_sName.data());

                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%.3f", To_Milliseconds(Stats.m_TotalInclusive));

                ImGui::TableSetColumnIndex(2);
                ImGui::Text("%.3f", To_Milliseconds(Stats.m_TotalExclusive));

                ImGui::TableSetColumnIndex(3);
                ImGui::Text("%.3f", To_Milliseconds(Stats.m_AverageFrameInclusive));

                ImGui::TableSetColumnIndex(4);
                ImGui::Text("%.3f", To_Milliseconds(Stats.m_MinFrameInclusive));

                ImGui::TableSetColumnIndex(5);
                ImGui::Text("%.3f", To_Milliseconds(Stats.m_MaxFrameInclusive));
                
                ImGui::TableSetColumnIndex(6);
                ImGui::Text("%llu", static_cast<unsigned long long>(Stats.m_iStartedCalls));

                ImGui::TableSetColumnIndex(7);
                ImGui::Text("%llu", static_cast<unsigned long long>(Stats.m_iActiveFrames));
            }
        }

        ImGui::EndTable();
    }
}

// Call Hierarchy에서 선택한 Scope의 실행 시간, 부모 관계, 프레임 상태, 코드 위치를 표시.
void EngineCPUProfilerGUI::Render_Detail(const CPUProfileFrame& Frame, const CPUProfileFrameAnalysis& Analysis) {
    if (!m_bHasSelectedScope) {
        ImGui::TextDisabled("Select a scope in Call Hierarchy.");
        return;
    }

    if (m_SelectedThreadIndex >= Frame.m_Threads.size() || 
        m_SelectedThreadIndex >= Analysis.m_ThreadAnalysisList.size()) return;
    
    const auto& Thread = Frame.m_Threads[m_SelectedThreadIndex];
    const auto& ThreadAnalysis = Analysis.m_ThreadAnalysisList[m_SelectedThreadIndex];

    if (m_SelectedRecordIndex >= Thread.m_Records.size() ||
        m_SelectedRecordIndex >= ThreadAnalysis.m_ScopeTimeList.size()) return;

    const auto& Record = Thread.m_Records[m_SelectedRecordIndex];
    const auto& Timing = ThreadAnalysis.m_ScopeTimeList[m_SelectedRecordIndex];

    ImGui::Text("%.*s", static_cast<int>(Record.m_sWorkName.size()), Record.m_sWorkName.data());
    ImGui::Separator();

    // Scope identity
    ImGui::Text("Frame: #%llu", static_cast<unsigned long long>(Frame.m_FrameID));

    ImGui::Text("Thread: #%zu", m_SelectedThreadIndex + 1);
    ImGui::Text("Record Index: %zu", m_SelectedRecordIndex);
    ImGui::Text("Depth: %u", Record.m_iDepth);

    Record.m_iParentIndex == InvalidCPUProfileIndex ? ImGui::TextUnformatted("Parent: Root") 
        : ImGui::Text("Parent Index: %u", Record.m_iParentIndex);
    
    // Execution times
    ImGui::Spacing();
    ImGui::SeparatorText("Execution Time");

    ImGui::Text("Inclusive: %.3f ms", To_Milliseconds(Timing.m_InclusiveTime));
    ImGui::Text("Exclusive: %.3f ms", To_Milliseconds(Timing.m_ExclusiveTime));

    // Frame segment state
    ImGui::Spacing();
    ImGui::SeparatorText("Scope Status");

    ImGui::Text("Started in Frame: %s", Record.m_bStartedInFrame ? "Yes" : "No");
    ImGui::Text("Completed in Frame: %s", Record.m_bCompleted ? "Yes" : "No");
    ImGui::Text("Valid Hierarchy: %s", Timing.m_ValidHierarchy ? "Yes" : "No");

    // Source location
    ImGui::Spacing();
    ImGui::SeparatorText("Source Location");

    ImGui::TextWrapped("File: %s", Record.m_CodeLocation.file_name());
    ImGui::Text("Line: %u", Record.m_CodeLocation.line());
    ImGui::Text("Column: %u", Record.m_CodeLocation.column());
    ImGui::TextWrapped("Function: %u", Record.m_CodeLocation.function_name());
}

void EngineCPUProfilerGUI::Render_Timeline(const CPUProfileFrame& Frame, const CPUProfileFrameAnalysis& Analysis) {
    ImGui::TextUnformatted("CPU Thread Timeline");
    ImGui::SameLine();

    if (ImGui::SmallButton("Fit Frame"))
        m_bTimelineAutoFit = true;

    ImGui::TextDisabled(
        "Ctrl + Wheel: Zoom | Middle Drag: Pan | Left Click: Select"
    );

    if (Frame.m_Threads.empty())
    {
        ImGui::TextDisabled("No recorded threads.");
        return;
    }

    const double FrameMs = std::max(
        0.001,
        std::chrono::duration<double, std::milli>(
            Frame.m_EndTime - Frame.m_StartTime
        ).count()
    );

    // Initialize or fit the visible time range.
    if (m_bTimelineAutoFit || m_dTimelineViewSpanMs <= 0.0)
    {
        m_dTimelineViewStartMs = 0.0;
        m_dTimelineViewSpanMs = FrameMs;
    }
    else
    {
        const double MinSpan = FrameMs / 2000.0;

        m_dTimelineViewSpanMs = std::clamp(
            m_dTimelineViewSpanMs, MinSpan, FrameMs
        );

        m_dTimelineViewStartMs = std::clamp(
            m_dTimelineViewStartMs,
            0.0,
            FrameMs - m_dTimelineViewSpanMs
        );
    }

    constexpr float LabelWidth = 145.f;
    constexpr float AxisHeight = 28.f;
    constexpr float HeaderHeight = 23.f;
    constexpr float LaneHeight = 23.f;
    constexpr float ThreadGap = 10.f;

    constexpr std::uint32_t MaxVisibleDepth = 32;

    // Calculate content height for vertical scrolling.
    float ContentHeight = AxisHeight;
    bool HasHiddenDepth = false;

    for (const auto& Thread : Frame.m_Threads)
    {
        std::uint32_t Rows = 1;

        for (const auto& Record : Thread.m_Records)
        {
            if (Record.m_iDepth >= MaxVisibleDepth)
            {
                HasHiddenDepth = true;
                continue;
            }

            Rows = std::max(Rows, Record.m_iDepth + 1);
        }

        ContentHeight +=
            HeaderHeight + Rows * LaneHeight + ThreadGap;
    }

    // Create a vertically and horizontally scrollable canvas.
    if (ImGui::BeginChild(
        "##CPUTimelineWindow",
        ImVec2(0.f, 300.f),
        true,
        ImGuiWindowFlags_HorizontalScrollbar))
    {
        const float Width = std::max(
            620.f, ImGui::GetContentRegionAvail().x
        );

        const float Height = std::max(
            ContentHeight, ImGui::GetContentRegionAvail().y
        );

        ImGui::InvisibleButton(
            "##CPUTimelineCanvas",
            ImVec2(Width, Height),
            ImGuiButtonFlags_MouseButtonLeft |
            ImGuiButtonFlags_MouseButtonMiddle
        );

        const ImVec2 CanvasMin = ImGui::GetItemRectMin();
        const ImVec2 CanvasMax = ImGui::GetItemRectMax();

        ImDrawList* Draw = ImGui::GetWindowDrawList();

        const float PlotLeft = CanvasMin.x + LabelWidth;
        const float PlotRight = CanvasMax.x - 12.f;
        const float PlotWidth = PlotRight - PlotLeft;

        const ImVec2 Mouse = ImGui::GetIO().MousePos;
        const bool Hovered = ImGui::IsItemHovered();

        // ----------------------------------------------
        // Zoom around the mouse cursor.
        // ----------------------------------------------

        if (Hovered &&
            ImGui::GetIO().KeyCtrl &&
            ImGui::GetIO().MouseWheel != 0.f &&
            Mouse.x >= PlotLeft && Mouse.x <= PlotRight)
        {
            const double Ratio = std::clamp(
                static_cast<double>(
                    (Mouse.x - PlotLeft) / PlotWidth
                ),
                0.0, 1.0
            );

            const double Anchor =
                m_dTimelineViewStartMs +
                Ratio * m_dTimelineViewSpanMs;

            const double Factor = std::pow(
                1.2, -ImGui::GetIO().MouseWheel
            );

            const double NewSpan = std::clamp(
                m_dTimelineViewSpanMs * Factor,
                FrameMs / 2000.0,
                FrameMs
            );

            m_dTimelineViewStartMs = std::clamp(
                Anchor - Ratio * NewSpan,
                0.0,
                FrameMs - NewSpan
            );

            m_dTimelineViewSpanMs = NewSpan;
            m_bTimelineAutoFit = false;
        }

        // ----------------------------------------------
        // Horizontal panning using middle mouse drag.
        // ----------------------------------------------

        if (ImGui::IsItemActive() &&
            ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0.f))
        {
            const double DeltaMs =
                static_cast<double>(ImGui::GetIO().MouseDelta.x) /
                PlotWidth * m_dTimelineViewSpanMs;

            m_dTimelineViewStartMs = std::clamp(
                m_dTimelineViewStartMs - DeltaMs,
                0.0,
                FrameMs - m_dTimelineViewSpanMs
            );

            m_bTimelineAutoFit = false;
        }

        const double ViewEnd =
            m_dTimelineViewStartMs + m_dTimelineViewSpanMs;

        const auto TimeToX = [&](double TimeMs) -> float
        {
            return PlotLeft + static_cast<float>(
                (TimeMs - m_dTimelineViewStartMs) /
                m_dTimelineViewSpanMs * PlotWidth
            );
        };

        // Keep drawing within the canvas.
        Draw->PushClipRect(CanvasMin, CanvasMax, true);

        Draw->AddRectFilled(
            CanvasMin, CanvasMax, IM_COL32(22, 25, 31, 255)
        );

        // ----------------------------------------------
        // Timeline ruler and time grid.
        // ----------------------------------------------

        for (int i = 0; i <= 5; ++i)
        {
            const double Ratio = static_cast<double>(i) / 5.0;
            const double TimeMs =
                m_dTimelineViewStartMs +
                Ratio * m_dTimelineViewSpanMs;

            const float X = PlotLeft +
                static_cast<float>(Ratio * PlotWidth);

            Draw->AddLine(
                ImVec2(X, CanvasMin.y + AxisHeight),
                ImVec2(X, CanvasMax.y),
                IM_COL32(75, 81, 94, 85)
            );

            char Label[48]{};

            std::snprintf(
                Label, sizeof(Label), "%.3f ms", TimeMs
            );

            Draw->AddText(
                ImVec2(X + 3.f, CanvasMin.y + 5.f),
                IM_COL32(195, 200, 210, 255),
                Label
            );
        }

        constexpr ImU32 ThreadColors[] =
        {
            IM_COL32(91, 105, 228, 255),
            IM_COL32(15, 155, 190, 255),
            IM_COL32(33, 167, 116, 255),
            IM_COL32(192, 128, 50, 255),
            IM_COL32(159, 99, 194, 255)
        };

        // ----------------------------------------------
        // Draw one group for each thread.
        // ----------------------------------------------

        float Y = CanvasMin.y + AxisHeight;

        for (std::size_t t = 0; t < Frame.m_Threads.size(); ++t)
        {
            if (t >= Analysis.m_ThreadAnalysisList.size())
                break;

            const auto& Thread = Frame.m_Threads[t];
            const auto& Records = Thread.m_Records;
            const auto& Timings =
                Analysis.m_ThreadAnalysisList[t].m_ScopeTimeList;

            std::uint32_t Rows = 1;

            for (const auto& Record : Records)
            {
                if (Record.m_iDepth < MaxVisibleDepth)
                {
                    Rows = std::max(
                        Rows, Record.m_iDepth + 1
                    );
                }
            }

            const bool IsMain =
                Thread.m_ThreadID == Frame.m_FrameOwnerThreadID;

            char ThreadLabel[64]{};

            std::snprintf(
                ThreadLabel,
                sizeof(ThreadLabel),
                "%s #%zu",
                IsMain ? "Main Thread" : "Worker Thread",
                t + 1
            );

            Draw->AddRectFilled(
                ImVec2(CanvasMin.x, Y),
                ImVec2(CanvasMax.x, Y + HeaderHeight),
                IM_COL32(48, 53, 65, 255)
            );

            Draw->AddText(
                ImVec2(CanvasMin.x + 8.f, Y + 4.f),
                IM_COL32(235, 238, 243, 255),
                ThreadLabel
            );

            const float ScopeTop = Y + HeaderHeight;

            // Draw horizontal depth lanes.
            for (std::uint32_t Depth = 0; Depth < Rows; ++Depth)
            {
                const float RowY =
                    ScopeTop + Depth * LaneHeight;

                Draw->AddLine(
                    ImVec2(PlotLeft, RowY + LaneHeight),
                    ImVec2(PlotRight, RowY + LaneHeight),
                    IM_COL32(75, 81, 94, 55)
                );
            }

            for (std::size_t i = 0; i < Records.size(); ++i)
            {
                const auto& Record = Records[i];

                if (Record.m_iDepth >= MaxVisibleDepth ||
                    i >= Timings.size())
                {
                    continue;
                }

                const double StartMs =
                    std::chrono::duration<double, std::milli>(
                        Record.m_StartTime - Frame.m_StartTime
                    ).count();

                const double EndMs =
                    std::chrono::duration<double, std::milli>(
                        Record.m_EndTime - Frame.m_StartTime
                    ).count();

                if (EndMs <= m_dTimelineViewStartMs ||
                    StartMs >= ViewEnd ||
                    EndMs <= StartMs)
                {
                    continue;
                }

                const float X0 = std::clamp(
                    TimeToX(StartMs), PlotLeft, PlotRight
                );

                const float X1 = std::clamp(
                    TimeToX(EndMs), PlotLeft, PlotRight
                );

                if (X1 <= X0)
                    continue;

                const float ScopeY =
                    ScopeTop + Record.m_iDepth * LaneHeight + 2.f;

                const ImVec2 RectMin(X0, ScopeY);
                const ImVec2 RectMax(
                    std::min(X1, PlotRight),
                    ScopeY + LaneHeight - 4.f
                );

                const bool Selected =
                    m_bHasSelectedScope &&
                    m_SelectedThreadIndex == t &&
                    m_SelectedRecordIndex == i;

                Draw->AddRectFilled(
                    RectMin, RectMax,
                    ThreadColors[t % 5],
                    3.f
                );

                if (Selected)
                {
                    Draw->AddRect(
                        RectMin, RectMax,
                        IM_COL32(255, 230, 135, 255),
                        3.f, 0, 2.f
                    );
                }

                // Show the scope name when there is enough space.
                const auto Name = Record.m_sWorkName;

                if (!Name.empty() &&
                    RectMax.x - RectMin.x >
                    ImGui::CalcTextSize(
                        Name.data(),
                        Name.data() + Name.size()
                    ).x + 10.f)
                {
                    Draw->AddText(
                        ImVec2(RectMin.x + 5.f, RectMin.y + 2.f),
                        IM_COL32(255, 255, 255, 255),
                        Name.data(),
                        Name.data() + Name.size()
                    );
                }

                // --------------------------------------
                // Mouse hover and scope selection.
                // --------------------------------------

                const bool ScopeHovered =
                    Hovered &&
                    Mouse.x >= RectMin.x &&
                    Mouse.x <= RectMax.x &&
                    Mouse.y >= RectMin.y &&
                    Mouse.y <= RectMax.y;

                if (!ScopeHovered)
                    continue;

                const auto& Timing = Timings[i];

                ImGui::BeginTooltip();

                ImGui::TextUnformatted(
                    Name.data(), Name.data() + Name.size()
                );

                ImGui::Separator();

                ImGui::Text(
                    "Inclusive: %.3f ms",
                    To_Milliseconds(Timing.m_InclusiveTime)
                );

                ImGui::Text(
                    "Exclusive: %.3f ms",
                    To_Milliseconds(Timing.m_ExclusiveTime)
                );

                ImGui::Text("Start: %.3f ms", StartMs);
                ImGui::Text("End: %.3f ms", EndMs);
                ImGui::Text("Depth: %u", Record.m_iDepth);

                ImGui::EndTooltip();

                if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
                {
                    m_SelectedThreadIndex = t;
                    m_SelectedRecordIndex = i;
                    m_bHasSelectedScope = true;

                    // Reuse STEP 08 frame inspection.
                    m_InspectionFrame = m_AnalyzedFrame;
                }
            }

            Y += HeaderHeight +
                Rows * LaneHeight + ThreadGap;
        }

        Draw->PopClipRect();
    }

    ImGui::EndChild();

    if (HasHiddenDepth)
    {
        ImGui::TextDisabled(
            "Scopes deeper than level 31 are hidden in the timeline."
        );
    }
}


void EngineCPUProfilerGUI::Render_CaptureControls(const std::vector<std::shared_ptr<const CPUProfileFrame>>& Frames) {
    if (Frames.empty() || !Frames.back())
        return;

    const auto& LatestFrame = Frames.back();

    // --------------------------------------------------
    // 1. Freeze / Follow Latest
    // --------------------------------------------------

    if (m_InspectionFrame)
    {
        if (ImGui::Button("Follow Latest"))
        {
            m_InspectionFrame.reset();
            m_bHasSelectedScope = false;
            m_bTimelineAutoFit = true;
        }
    }
    else
    {
        if (ImGui::Button("Freeze View"))
            Select_InspectionFrame(LatestFrame);
    }

    auto SelectedFrame = m_InspectionFrame
        ? m_InspectionFrame
        : LatestFrame;

    ImGui::SameLine();

    // --------------------------------------------------
    // 2. Find selected frame in live history
    // --------------------------------------------------

    std::size_t HistoryIndex = Frames.size();

    for (std::size_t i = 0; i < Frames.size(); ++i)
    {
        if (Frames[i] == SelectedFrame)
        {
            HistoryIndex = i;
            break;
        }
    }

    const bool InHistory = HistoryIndex < Frames.size();

    const bool HasPrevious =
        InHistory && HistoryIndex > 0;

    const bool HasNext =
        InHistory && HistoryIndex + 1 < Frames.size();

    // --------------------------------------------------
    // 3. Previous / Next
    // --------------------------------------------------

    ImGui::BeginDisabled(!HasPrevious);

    if (ImGui::Button("< Previous"))
        Select_InspectionFrame(Frames[HistoryIndex - 1]);

    ImGui::EndDisabled();

    ImGui::SameLine();

    ImGui::BeginDisabled(!HasNext);

    if (ImGui::Button("Next >"))
        Select_InspectionFrame(Frames[HistoryIndex + 1]);

    ImGui::EndDisabled();

    // --------------------------------------------------
    // 4. Frame selection combo
    // --------------------------------------------------

    SelectedFrame = m_InspectionFrame
        ? m_InspectionFrame
        : LatestFrame;

    char SelectedLabel[64]{};

    std::snprintf(
        SelectedLabel,
        sizeof(SelectedLabel),
        "Frame #%llu",
        static_cast<unsigned long long>(
            SelectedFrame->m_FrameID
        )
    );

    ImGui::SetNextItemWidth(220.f);

    if (ImGui::BeginCombo("Frame History", SelectedLabel))
    {
        // Show newest frames first.
        for (std::size_t i = Frames.size(); i-- > 0;)
        {
            if (!Frames[i])
                continue;

            char Label[64]{};

            std::snprintf(
                Label,
                sizeof(Label),
                "Frame #%llu",
                static_cast<unsigned long long>(
                    Frames[i]->m_FrameID
                )
            );

            ImGui::PushID(static_cast<int>(i));

            const bool IsSelected =
                Frames[i] == SelectedFrame;

            if (ImGui::Selectable(Label, IsSelected))
                Select_InspectionFrame(Frames[i]);

            if (IsSelected)
                ImGui::SetItemDefaultFocus();

            ImGui::PopID();
        }

        ImGui::EndCombo();
    }

    // --------------------------------------------------
    // 5. Capture selected frame
    // --------------------------------------------------

    SelectedFrame = m_InspectionFrame
        ? m_InspectionFrame
        : LatestFrame;

    const bool AlreadyCaptured =
        std::find(
            m_CapturedFrames.begin(),
            m_CapturedFrames.end(),
            SelectedFrame
        ) != m_CapturedFrames.end();

    const bool CanCapture =
        !AlreadyCaptured &&
        m_CapturedFrames.size() < MaxCapturedFrames;

    ImGui::BeginDisabled(!CanCapture);

    if (ImGui::Button("Capture Frame"))
        m_CapturedFrames.emplace_back(SelectedFrame);

    ImGui::EndDisabled();

    ImGui::SameLine();

    ImGui::TextDisabled(
        "Captures: %zu / %zu",
        m_CapturedFrames.size(),
        MaxCapturedFrames
    );

    if (AlreadyCaptured)
    {
        ImGui::SameLine();
        ImGui::TextDisabled("Already captured");
    }

    // --------------------------------------------------
    // 6. Captured frame list
    // --------------------------------------------------

    if (ImGui::TreeNode(
        "##CapturedFrames",
        "Captured Frames (%zu)",
        m_CapturedFrames.size()))
    {
        for (std::size_t i = 0;
             i < m_CapturedFrames.size();
             ++i)
        {
            const auto Captured = m_CapturedFrames[i];

            ImGui::PushID(static_cast<int>(i));

            ImGui::Text(
                "Frame #%llu",
                static_cast<unsigned long long>(
                    Captured->m_FrameID
                )
            );

            ImGui::SameLine();

            if (ImGui::SmallButton("Inspect"))
                Select_InspectionFrame(Captured);

            ImGui::SameLine();

            if (ImGui::SmallButton("Remove"))
            {
                // Release the inspected reference as well.
                if (m_InspectionFrame == Captured)
                {
                    m_InspectionFrame.reset();
                    m_bHasSelectedScope = false;
                    m_bTimelineAutoFit = true;
                }

                m_CapturedFrames.erase(
                    m_CapturedFrames.begin() +
                    static_cast<std::ptrdiff_t>(i)
                );

                ImGui::PopID();
                break;
            }

            ImGui::PopID();
        }

        ImGui::TreePop();
    }

    // History may evict a captured or inspected frame.
    if (m_InspectionFrame &&
        std::find(
            Frames.begin(),
            Frames.end(),
            m_InspectionFrame
        ) == Frames.end())
    {
        ImGui::TextDisabled(
            "Selected frame is outside live history."
        );
    }

    ImGui::Separator();
}


void EngineCPUProfilerGUI::Select_InspectionFrame(const std::shared_ptr<const CPUProfileFrame>& Frame) {
    if (!Frame) return;

    m_InspectionFrame = Frame;

    // Previous scope selection belongs to another frame.
    m_bHasSelectedScope = false;

    // Reset timeline zoom for the newly selected frame.
    m_bTimelineAutoFit = true;
}
