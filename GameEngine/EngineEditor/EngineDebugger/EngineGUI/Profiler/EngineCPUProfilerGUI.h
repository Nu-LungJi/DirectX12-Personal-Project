#pragma once
#include "EngineCPUAnalysisTypes.h"
#include "EngineCPUProfileTypes.h"
#include "Engine_Default.h"
#include "Engine_Debug.h"
#include "Engine_Interface.h"

#include "EngineGPUProfiler.h"

ENGINE_START

void Draw_CPUFrameGPUTimeline(const GPUFrameTiming& Frame);

class ENGINE_DLL EngineCPUProfilerGUI final : public Interface::EngineEditor {
public:
    void Render(const EngineGPUProfiler& GPUProfiler);

    void Set_Open(bool Open) noexcept { m_bOpen = Open; }

    [[nodiscard]]
    bool Is_Open() const noexcept { return m_bOpen; }
    
    void Update_ComparisonCapture(const EngineGPUProfiler& GPUProfiler);
    
private:
    // STEP 08: Analysis panels.
    void Render_AnalysisPanels(const std::vector<std::shared_ptr<const CPUProfileFrame>>& Frames);

    void Render_CallHierarchy(const CPUProfileFrame& Frame, const CPUProfileFrameAnalysis& Analysis);

    void Render_Statistics();
    
    void Render_Detail(const CPUProfileFrame& Frame, const CPUProfileFrameAnalysis& Analysis);

    void Render_Timeline(const CPUProfileFrame& Frame, const CPUProfileFrameAnalysis& Analysis);
    
    // STEP 10 : Capture and frame navigation.
    void Render_CaptureControls(const std::vector<std::shared_ptr<const CPUProfileFrame>>& Frames);

    void Select_InspectionFrame(const std::shared_ptr<const CPUProfileFrame>& Frame);
    
    void Render_AnalysisPanels(const std::vector<std::shared_ptr<const CPUProfileFrame>>& Frames,
        const EngineGPUProfiler& GPUProfiler);
    
    void Render_ComparisonControls(std::uint64_t LastCompletedCPUFrameID);
    
private:
    bool m_bOpen = true;

    // Number of recent frames used for statistics.
    int m_StatisticsWindow = 120;

    // Data passed to ImPlot. two array correspond to each other (Same array size)
    std::vector<double> m_FrameIDs;         // = [100, 101, 102, 103]
    std::vector<double> m_FrameTimesMs;     // = [6.2, 7.1, 8.4, 6.8]
    
private:
    // STEP 08: Pinned frame for scope inspection.
    std::shared_ptr<const CPUProfileFrame> m_InspectionFrame;

    // Cached single-frame analysis.
    std::shared_ptr<const CPUProfileFrame> m_AnalyzedFrame;
    CPUProfileFrameAnalysis m_FrameAnalysis;

    // Selected scope within the analyzed snapshot.
    bool m_bHasSelectedScope = false;

    std::size_t m_SelectedThreadIndex = 0;
    std::size_t m_SelectedRecordIndex = 0;
    
private:
    // Cached multi-frame statistics.
    std::vector<CPUProfileFunctionStatistics> m_FunctionStatistics;

    CPUProfileTimePoint m_LastStatisticsUpdate{};

    int m_LastStatisticsWindow = 0;
    
private:
    double m_dTimelineViewStartMs = 0.0;
    double m_dTimelineViewSpanMs = 0.0;

    bool m_bTimelineAutoFit = true;

private:
    // Overview statistics cache
    double m_CachedCurrentFrameTimeMs = 0.0;
    double m_CachedAverageFrameTimeMs = 0.0;
    double m_CachedMinimumFrameTimeMs = 0.0;
    double m_CachedMaximumFrameTimeMs = 0.0;

    float m_CachedUIFPS = 0.f;

    CPUProfileTimePoint m_LastOverviewUpdate{};
    
private:
    // Capture storage.
    static constexpr std::size_t MaxCapturedFrames = 16;

    std::vector<std::shared_ptr<const CPUProfileFrame>> m_CapturedFrames;
    
private:
    std::optional<GPUFrameTiming> m_InspectionGPUTiming;
    
    struct CapturedFrame {
        std::shared_ptr<const CPUProfileFrame> CPU;
        std::optional<GPUFrameTiming> GPU;
        bool GPUResolved = false;
    };

    struct ComparisonCapture {
        std::size_t TargetCount = 0;
        std::uint64_t LastCPUFrameID = 0;
        bool Interrupted = false;
        std::vector<CapturedFrame> Frames;
    };
    
    ComparisonCapture m_ComparisonCaptures[2];
    int m_ActiveCapture = -1;
    int m_ComparisonFrameCount = 120;
};
ENGINE_END

/*

m_InspectionFrame: 사용자가 Scope를 선택했을 때 해당 Frame Snapshot을 유지.

m_AnalyzedFrame: 마지막으로 Analyze_Frame()을 실행한 프레임을 기억.

m_FrameAnalysis: 해당 프레임의 Inclusive/Exclusive 결과를 캐싱.

m_SelectedThreadIndex, m_SelectedRecordIndex: 선택한 Scope가 Snapshot의 어느 위치인지 식별.

m_FunctionStatistics: 최근 N프레임의 함수별 통계 결과.

m_LastStatisticsUpdate: 통계를 매 렌더링마다 다시 계산하지 않도록 갱신 시각 관리.

 */