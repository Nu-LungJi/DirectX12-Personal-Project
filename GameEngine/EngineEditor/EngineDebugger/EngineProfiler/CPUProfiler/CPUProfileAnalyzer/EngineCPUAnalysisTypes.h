#pragma once

#include "Engine_Default.h"
#include "EngineCPUProfileTypes.h"

ENGINE_START

// CPUProfileFrameAnalysis > CPUProfileThreadAnalysis > CPUProfileScopeTiming

using CPUProfileDuration = std::chrono::nanoseconds;

// Analysis result for one record in a frame.
struct CPUProfileScopeTiming final {
    CPUProfileDuration m_InclusiveTime{};   // the duration from func start to end. (Include lower func calling)
    CPUProfileDuration m_ExclusiveTime{};   // the duration func execute only. (not include lower func calling)
    
    bool m_ValidHierarchy = true;
};

// Preserves the index order of the original thread snapshot.
struct CPUProfileThreadAnalysis final {
    std::thread::id m_ThreadID{};
    
    std::vector<CPUProfileScopeTiming> m_ScopeTimeList;
};

// Analysis results for a single completed frame.
struct CPUProfileFrameAnalysis final {
    std::uint64_t m_FrameID = 0;
    
    CPUProfileDuration m_FrameTime{};   // Time Result
    
    bool m_bHasDroppedSegments = false;
    bool m_bHasInvalidHierarchy = false;
    
    std::vector<CPUProfileThreadAnalysis> m_ThreadAnalysisList;
};

// Aggregated results for a scope's source location
// on a particular thread.
struct CPUProfileFunctionStatistics final {
    std::string_view        m_sName{};
    std::source_location    m_Location{};
    std::thread::id         m_ThreadID{};
    
    std::uint64_t           m_iStartedCalls = 0;
    std::uint64_t           m_iSegmentCount = 0;
    std::uint64_t           m_iActiveFrames = 0;
    
    CPUProfileDuration      m_TotalInclusive{};
    CPUProfileDuration      m_TotalExclusive{};
    
    CPUProfileDuration      m_AverageFrameInclusive{};
    CPUProfileDuration      m_MinFrameInclusive{};
    CPUProfileDuration      m_MaxFrameInclusive{};
};

ENGINE_END