#pragma once
#include "Engine_Default.h"
#include "Engine_Debug.h"
#include "Engine_Interface.h"

#include "EngineCPUAnalysisTypes.h"

ENGINE_START
    class ENGINE_DLL EngineCPUAnalyzer final : public Interface::EngineEditor {
public:
    // Analyze inclusive/exclusive times of one frame.
    [[nodiscard]]
    static CPUProfileFrameAnalysis Analyze_Frame(const CPUProfileFrame& Frame);
    
    // Aggregate statistics over selected frames.
    [[nodiscard]]
    static std::vector<CPUProfileFunctionStatistics> Analyze_FrameList(const std::vector<std::shared_ptr<const CPUProfileFrame>>& FrameList);
};
ENGINE_END
