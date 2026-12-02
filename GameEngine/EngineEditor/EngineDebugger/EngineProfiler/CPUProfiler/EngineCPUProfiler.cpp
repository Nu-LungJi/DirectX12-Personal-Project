#include "EngineCPUProfiler.h"
ENGINE_USE

ENGINE_START

// each thread generate CPUProfileThreadContext and have ProfileRecord List
struct CPUProfileThreadContext final {
    mutable std::mutex m_Mutex;
    std::thread::id m_ThreadID{};

    // Currently Running scope's Index. - it change Profiler Begin_Scope - End_Scope
    std::uint32_t m_CurrentScopeIndex = InvalidCPUProfileIndex;
    
    std::vector<CPUProfileRecord> m_RecordList;
};
ENGINE_END

bool EngineCPUProfiler::Initialize() {
    std::lock_guard FrameLock(m_mFrameMutex);
    std::lock_guard RegistryLock(m_mContextsMutex);
    
    if (m_bInitialized.load()) return false;
    
    m_ContextList.clear();
    m_FrameHistory.clear();
    
    Reset_StatisticsData();
    
    m_CurrentFrame = CPUProfileFrame{};

    m_FrameOwnerThreadID = {};
    m_FrameActive = false;
    m_NextFrameID = 0;

    m_ActiveFrameID.store(0);
    
    // Invalidates cached contexts from prior sessions.
    m_iSessionID.fetch_add(1);
    
    m_bEnabled.store(true);
    m_bInitialized.store(true);

    return true;
}

bool EngineCPUProfiler::Shutdown() {
    std::lock_guard FrameLock(m_mFrameMutex);
    std::lock_guard RegistryLock(m_mContextsMutex);
    
    if (!m_bInitialized.load()) return false;
    
    if (m_FrameActive) return false;
    
    // All active scopes must have finished.
    for (auto& Context : m_ContextList) {
        std::scoped_lock ContextLock(Context->m_Mutex);

        if (Context->m_CurrentScopeIndex != InvalidCPUProfileIndex) return false;
    }
    
    m_bEnabled.store(false);
    m_bInitialized.store(false);

    m_ContextList.clear();
    m_FrameHistory.clear();

    Reset_StatisticsData();
    
    m_CurrentFrame = CPUProfileFrame{};

    m_FrameOwnerThreadID = {};
    m_FrameActive = false;
    m_NextFrameID = 0;

    m_ActiveFrameID.store(0);
    
    return true;
}

CPUProfileScopeHandle EngineCPUProfiler::Begin_Scope(std::string_view Name, codeplace Location) {
    if (!Is_Enabled()) return {};
    
    auto Context = Get_ThreadContext();
    if (!Context) {
        m_DroppedScopeStarts.fetch_add(1, std::memory_order_relaxed);
        return {};
    }
    
    std::scoped_lock Lock(Context->m_Mutex);
    
    auto& Records = Context->m_RecordList;
    
    // Do not allow the source record buffer to grow
    // beyond the configured per-thread limit.
    if (Records.size() >= MaxRecordsPerThread || Records.size() >= static_cast<std::size_t>(InvalidCPUProfileIndex)) {
        m_DroppedScopeStarts.fetch_add(1, std::memory_order_relaxed);
        return {};
    }
    
    const std::uint32_t ParentIndex = Context->m_CurrentScopeIndex;
    
    std::uint32_t Depth = 0;
    
    if (ParentIndex != InvalidCPUProfileIndex) {
        const std::uint32_t ParentDepth = Records[ParentIndex].m_iDepth;

        if (ParentDepth == (std::numeric_limits<std::uint32_t>::max)()) {
            m_DroppedScopeStarts.fetch_add(1, std::memory_order_relaxed);
            return {};
        }

        Depth = ParentDepth + 1;
    }

    const std::uint32_t ScopeIndex = static_cast<std::uint32_t>(Records.size());
    
    CPUProfileRecord Record{Name, Location};

    Record.m_StartTime = CPUProfileClock::now();

    // FrameID will be assigned in STEP 04.
    Record.m_iCurrentFrame = m_ActiveFrameID.load(std::memory_order_acquire);
    Record.m_CurrentThreadID = Context->m_ThreadID;
    
    Record.m_iParentIndex = ParentIndex;
    Record.m_iDepth = Depth;

    Record.m_bCompleted = false;

    Records.emplace_back(std::move(Record));
    
    Context->m_CurrentScopeIndex = ScopeIndex;

    CPUProfileScopeHandle Handle{};
    Handle.m_Context = std::move(Context);
    Handle.m_RecordIndex = ScopeIndex;
    
    return Handle;
}

void EngineCPUProfiler::End_Scope(const CPUProfileScopeHandle& Handle) noexcept {
    if (!Handle.Is_Valid()) return;
    
    auto& Context = *Handle.m_Context;

    // A scope must end on its creating thread.
    assert(Context.m_ThreadID == std::this_thread::get_id());
    
    if (Context.m_ThreadID != std::this_thread::get_id()) return;

    std::lock_guard Lock(Context.m_Mutex);

    auto& Records = Context.m_RecordList;

    if (Handle.m_RecordIndex >= Records.size()) return;
    
    // Scopes must finish in reverse nesting order.
    assert(Context.m_CurrentScopeIndex == Handle.m_RecordIndex);

    if (Context.m_CurrentScopeIndex != Handle.m_RecordIndex) return;
    
    CPUProfileRecord& Record = Records[Handle.m_RecordIndex];

    Record.m_EndTime = CPUProfileClock::now();
    Record.m_bCompleted = true;

    Context.m_CurrentScopeIndex = Record.m_iParentIndex;
}

bool EngineCPUProfiler::Begin_Frame() {
    std::lock_guard Lock(m_mFrameMutex);

    if (!m_bInitialized.load())
        return false;

    if (m_FrameActive)
        return false;

    const auto ThreadID = std::this_thread::get_id();

    // The first caller becomes the frame owner.
    if (m_FrameOwnerThreadID == std::thread::id{}) {
        m_FrameOwnerThreadID = ThreadID;
    }

    if (m_FrameOwnerThreadID != ThreadID)
        return false;

    if (m_NextFrameID == (std::numeric_limits<std::uint64_t>::max)()) 
        return false;
    
    m_CurrentFrame = CPUProfileFrame{};

    m_CurrentFrame.m_FrameID = ++m_NextFrameID;
    m_CurrentFrame.m_FrameOwnerThreadID = m_FrameOwnerThreadID;
    m_CurrentFrame.m_StartTime = CPUProfileClock::now();

    m_FrameActive = true;

    m_ActiveFrameID.store(m_CurrentFrame.m_FrameID, std::memory_order_release);

    return true;
}

bool EngineCPUProfiler::End_Frame() {
    std::lock_guard Lock(m_mFrameMutex);

    if (!m_bInitialized.load()) return false;

    if (!m_FrameActive) return false;

    if (m_FrameOwnerThreadID != std::this_thread::get_id()) return false;

    CPUProfileFrame Frame = std::move(m_CurrentFrame);

    Frame.m_EndTime = CPUProfileClock::now();

    m_CurrentFrame = CPUProfileFrame{};
    m_FrameActive = false;

    m_ActiveFrameID.store(0, std::memory_order_release);

    // Collect the overlapping records of each thread.
    Collect_Frame_Records(Frame);

    // Create an immutable frame snapshot.
    auto CompletedFrame = std::make_shared<CPUProfileFrame>(std::move(Frame));

    const std::size_t FrameBytes = Estimate_Frame_Bytes(*CompletedFrame);
    
    // Publish an immutable completed frame.
    m_FrameHistory.emplace_back(std::move(CompletedFrame));

    m_HistoryBytes += FrameBytes;
    
    // Temporary bounded history.
    while (!m_FrameHistory.empty() && (m_FrameHistory.size() > MaxStoredFrames ||
            m_HistoryBytes > MaxHistoryBytes)) {
        const std::size_t OldFrameBytes = Estimate_Frame_Bytes(*m_FrameHistory.front());

        m_HistoryBytes -= OldFrameBytes;

        m_FrameHistory.pop_front();

        ++m_EvictedFrames;
    }

    return true;
}

std::shared_ptr<const CPUProfileFrame> EngineCPUProfiler::Get_Latest_Frame() const {
    std::lock_guard Lock(m_mFrameMutex);

    if (m_FrameHistory.empty())
        return {};

    return m_FrameHistory.back();
}

std::shared_ptr<const CPUProfileFrame> EngineCPUProfiler::Get_Frame(std::uint64_t FrameID) const {
    std::lock_guard Lock(m_mFrameMutex);

    for (const auto& Frame : m_FrameHistory) {
        if (Frame->m_FrameID == FrameID) return Frame;
    }

    return {};
}

std::vector<CPUProfileThreadSnapshot> EngineCPUProfiler::Capture_Snapshot() const {
    std::vector<std::shared_ptr<CPUProfileThreadContext>> Contexts;
    
    // Copy the registered context list.
    {
        std::lock_guard Lock(m_mContextsMutex);
        Contexts = m_ContextList;
    }
    
    std::vector<CPUProfileThreadSnapshot> Snapshots;
    Snapshots.reserve(Contexts.size());
    
    for (const auto& Context : Contexts) {
        CPUProfileThreadSnapshot Snapshot{};

        Snapshot.m_ThreadID = Context->m_ThreadID;

        // Safely copy this thread's records.
        {
            std::lock_guard Lock(Context->m_Mutex);

            Snapshot.m_Records = Context->m_RecordList;
        }

        Snapshots.emplace_back(std::move(Snapshot));
    }

    return Snapshots;
}

bool EngineCPUProfiler::Clear() {
    std::lock_guard FrameLock(m_mFrameMutex);
    std::lock_guard RegistryLock(m_mContextsMutex);

    if (!m_bInitialized.load()) return false;
    
    if (m_FrameActive) return false;

    // Lock every registered context.
    std::vector<std::unique_lock<std::mutex>> Locks;
    Locks.reserve(m_ContextList.size());

    for (const auto& Context : m_ContextList) {
        Locks.emplace_back(Context->m_Mutex);
    }

    // Refuse to clear while any scope is active.
    for (const auto& Context : m_ContextList) {
        if (Context->m_CurrentScopeIndex != InvalidCPUProfileIndex) return false;
    }

    for (const auto& Context : m_ContextList) {
        Context->m_RecordList.clear();
    }
    
    m_FrameHistory.clear();
    
    Reset_StatisticsData();
    
    return true;
}

std::vector<std::shared_ptr<const CPUProfileFrame>> EngineCPUProfiler::Get_Recent_Frames(std::size_t Count) const {
    std::lock_guard Lock(m_mFrameMutex);

    const std::size_t FrameCount = std::min(Count, m_FrameHistory.size());

    std::vector<std::shared_ptr<const CPUProfileFrame>> Frames;

    Frames.reserve(FrameCount);

    const std::size_t StartIndex = m_FrameHistory.size() - FrameCount;

    for (std::size_t i = StartIndex; i < m_FrameHistory.size(); ++i) {
        Frames.emplace_back(m_FrameHistory[i]);
    }

    return Frames;
}

CPUProfilerStorageStats EngineCPUProfiler::Get_StorageStats() const {
    std::scoped_lock Lock(m_mFrameMutex, m_mContextsMutex);
    
    CPUProfilerStorageStats Stats{};

    Stats.m_StoredFrames = m_FrameHistory.size();
    Stats.m_HistoryBytes = m_HistoryBytes;
    Stats.m_RegisteredThreadContexts = m_ContextList.size();
    Stats.m_EvictedFrames = m_EvictedFrames;
    Stats.m_DroppedScopeStarts = m_DroppedScopeStarts.load(std::memory_order_relaxed);
    Stats.m_RejectedContextRequests = m_RejectedContextRequests.load(std::memory_order_relaxed);

    return Stats;
}

std::shared_ptr<CPUProfileThreadContext> EngineCPUProfiler::Get_ThreadContext() {
    struct ThreadCache final {
        std::uint64_t m_SessionID = 0;

        std::shared_ptr<CPUProfileThreadContext> m_Context;
    };
    
    // Each thread has an independent cache.
    static thread_local ThreadCache Cache;
    
    const std::uint64_t SessionID = m_iSessionID.load();
    
    // Cache Completed : Reuse the context if it belongs to this session.
    if (Cache.m_Context && Cache.m_SessionID == SessionID) return Cache.m_Context;
    
    std::shared_ptr<CPUProfileThreadContext> Context = std::make_shared<CPUProfileThreadContext>();

    Context->m_ThreadID = std::this_thread::get_id();
    
    {
        std::lock_guard Lock(m_mContextsMutex);

        if (!m_bInitialized.load() || m_iSessionID.load() != SessionID) return {};

        if (m_ContextList.size() >= MaxThreadContexts) {
            m_RejectedContextRequests.fetch_add(1, std::memory_order_relaxed);
            return {};
        }
        
        m_ContextList.emplace_back(Context);
    }

    Cache.m_Context = Context;
    Cache.m_SessionID = SessionID;
    
    return Context;
}


void EngineCPUProfiler::Collect_Frame_Records(CPUProfileFrame& Frame) {
    std::vector<std::shared_ptr<CPUProfileThreadContext>> ContextList;

    // Copy the registered thread contexts.
    {
        std::lock_guard Lock(m_mContextsMutex);
        ContextList = m_ContextList;
    }

    Frame.m_Threads.reserve(ContextList.size());

    std::size_t RemainingBudget = MaxRecordsPerFrame;
    
    for (const auto& Context : ContextList)
    {
        CPUProfileThreadSnapshot Snapshot{};
        Snapshot.m_ThreadID = Context->m_ThreadID;

        {
            std::lock_guard Lock(Context->m_Mutex);

            auto& Records = Context->m_RecordList;

            // Maps original indices to snapshot indices.
            std::vector<std::uint32_t> IndexMap(Records.size(), InvalidCPUProfileIndex);
            // Scope started after the frame boundary.
            for (std::size_t i = 0; i < Records.size(); ++i)
            {
                const auto& Record = Records[i];

                // The scope started after this frame ended.
                if (Record.m_StartTime >= Frame.m_EndTime) continue;

                const auto ActualEndTime = Record.m_bCompleted ? Record.m_EndTime : Frame.m_EndTime;

                // The scope ended before this frame started.
                if (ActualEndTime <= Frame.m_StartTime)
                    continue;

                CPUProfileRecord Segment = Record;

                Segment.m_bStartedInFrame = Record.m_StartTime >= Frame.m_StartTime && 
                    Record.m_StartTime < Frame.m_EndTime;
                
                // Clip the scope to this frame's time range.
                Segment.m_StartTime = std::max(
                    Record.m_StartTime,
                    Frame.m_StartTime
                );

                Segment.m_EndTime = std::min(
                    ActualEndTime,
                    Frame.m_EndTime
                );

                if (Segment.m_EndTime <= Segment.m_StartTime)
                    continue;

                // A segment was eligible, but no space remains.
                if (RemainingBudget == 0) {
                    ++Frame.m_DroppedRecordSegments;
                    continue;
                }
                
                // The segment belongs to this frame.
                Segment.m_iCurrentFrame = Frame.m_FrameID;

                // True only if the scope ended within
                // or before this frame's end.
                Segment.m_bCompleted =
                    Record.m_bCompleted &&
                    Record.m_EndTime <= Frame.m_EndTime;

                // Remap parent index to the snapshot array.
                std::uint32_t ParentIndex = InvalidCPUProfileIndex;

                if (Record.m_iParentIndex != InvalidCPUProfileIndex && Record.m_iParentIndex < IndexMap.size())
                {
                    ParentIndex = IndexMap[Record.m_iParentIndex];
                }

                Segment.m_iParentIndex = ParentIndex;

                Segment.m_iDepth = ParentIndex == InvalidCPUProfileIndex ? 
                    0 : Snapshot.m_Records[ParentIndex].m_iDepth + 1;

                if (Snapshot.m_Records.size() >= static_cast<std::size_t>(InvalidCPUProfileIndex)) break;

                IndexMap[i] = static_cast<std::uint32_t>(Snapshot.m_Records.size());

                Snapshot.m_Records.emplace_back(std::move(Segment));
                
                --RemainingBudget;
            }

            // Basic cleanup:
            // Only clear source records if every scope has
            // finished before this frame boundary.
            if (Context->m_CurrentScopeIndex == InvalidCPUProfileIndex) {
                const bool CanClear = std::all_of(Records.begin(), Records.end(),
                    [&](const CPUProfileRecord& Record) {
                        return Record.m_bCompleted && Record.m_EndTime <= Frame.m_EndTime;
                    }
                );

                if (CanClear) Records.clear();
            }
        }

        if (!Snapshot.m_Records.empty()) Frame.m_Threads.emplace_back(std::move(Snapshot));
    }
}

std::size_t EngineCPUProfiler::Estimate_Frame_Bytes(const CPUProfileFrame& Frame) noexcept {
    std::size_t Bytes = sizeof(CPUProfileFrame);

    Bytes += Frame.m_Threads.capacity() * sizeof(CPUProfileThreadSnapshot);

    for (const auto& Thread : Frame.m_Threads) {
        Bytes += Thread.m_Records.capacity() * sizeof(CPUProfileRecord);
    }

    return Bytes;
}

void EngineCPUProfiler::Reset_StatisticsData() {
    m_HistoryBytes = 0;
    m_EvictedFrames = 0;

    m_DroppedScopeStarts.store(0, std::memory_order_relaxed);
    m_RejectedContextRequests.store(0, std::memory_order_relaxed);
}


