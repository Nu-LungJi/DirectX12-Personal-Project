#pragma once
#include "Engine_Default.h"

ENGINE_START 
using CPUProfileClock = std::chrono::steady_clock;          // Clocks for measure StartTime / EndTime
using CPUProfileTimePoint = CPUProfileClock::time_point;    // spcific point of time to store

// uint32_t max value means special value which indicates that a scope has no parent. (Priority)
// and it is used for check the ScopeHandle validation. ()
inline constexpr std::uint32_t InvalidCPUProfileIndex = (std::numeric_limits<std::uint32_t>::max)();

// Represents a single measured CPU execution scope.
struct CPUProfileRecord final {
    CPUProfileRecord(std::string_view Name, std::source_location Location) 
        : m_sWorkName(Name), m_CodeLocation(Location) {}
    
    // Scope identification.
    std::string_view        m_sWorkName;    // Scope Name
    std::source_location    m_CodeLocation;
    
    // Scope TimePoint
    CPUProfileTimePoint     m_StartTime{};  // Record Start Time
    CPUProfileTimePoint     m_EndTime{};    // Record End Time
    
    // Frame and thread information.
    std::uint64_t           m_iCurrentFrame = 0; // Frame ID which scope called
    std::thread::id         m_CurrentThreadID{}; // Thread ID which scope calling
    
    // Scope hierarchy.
    std::uint32_t m_iParentIndex = InvalidCPUProfileIndex; // Index of the parent Scope in the Record array(in CPUProfileFrame).
    std::uint32_t m_iDepth = 0; // Nesting depth of the Scope (Root = 0).
    
    // Scope Flag
    bool m_bStartedInFrame = false; // True only in the frame where this scope started.
    bool m_bCompleted = false; // Whether End_Scope() has finished.

    // Set during frame snapshot collection, based on the original scope start time.
};

// The Temporal Storage for CPUProfileRecord which each thread generate
// (Defined internally in CPUProfiler.cpp.)
struct CPUProfileThreadContext;

// Identifies a scope in a specific thread context.
struct CPUProfileScopeHandle final
{
    std::shared_ptr<CPUProfileThreadContext> m_Context;

    // 
    std::uint32_t m_RecordIndex = InvalidCPUProfileIndex;

    [[nodiscard]]
    bool Is_Valid() const noexcept { return m_Context != nullptr && m_RecordIndex != InvalidCPUProfileIndex; }
};

// A safe copied profiling result of one thread's recorded.
struct CPUProfileThreadSnapshot final {
    std::thread::id m_ThreadID{};

    std::vector<CPUProfileRecord> m_Records;
};

// Represents the profiling measurement results of a single frame. - for all threads belonging to a specific frame.
// Stores multiple scopes to profile a single Frame separately.
struct CPUProfileFrame final {
    std::uint64_t m_FrameID = 0;
    std::thread::id m_FrameOwnerThreadID{};
    
    CPUProfileTimePoint m_StartTime{};      // Start Time for all profiled records
    CPUProfileTimePoint m_EndTime{};        // End Time for all profiled records
    
    // All recorded scopes belonging to this frame.
    std::vector<CPUProfileThreadSnapshot> m_Threads;
    
    // Number of scope segments skipped from this frame.
    // the count of section which cannot copy on that frame caused by Snapshot size.
    std::uint64_t m_DroppedRecordSegments = 0;
};

// Evaluates CPUProfiler Current memory state
struct CPUProfilerStorageStats final {
    std::size_t m_StoredFrames = 0;
    std::size_t m_HistoryBytes = 0;
    std::size_t m_RegisteredThreadContexts = 0;

    std::uint64_t m_EvictedFrames = 0;
    // when RecordList capacity is short of space, it counts.
    std::uint64_t m_DroppedScopeStarts = 0;
    std::uint64_t m_RejectedContextRequests = 0;
};
ENGINE_END