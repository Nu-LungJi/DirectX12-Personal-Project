#pragma once
#include <deque>

#include "EngineCPUProfileTypes.h"
#include "Engine_Default.h"
#include "Engine_Debug.h"
#include "Engine_Interface.h"

ENGINE_START
class ENGINE_DLL EngineCPUProfiler final : public Interface::EngineEditor, public Interface::Singleton<EngineCPUProfiler> {
    using codeplace = std::source_location;
public:
    [[nodiscard]]
    bool Initialize();

    [[nodiscard]]
    bool Shutdown();
    
public:
    void Set_Enabled(bool Enabled) noexcept { if (m_bInitialized) m_bEnabled.store(Enabled); }

    [[nodiscard]]
    bool Is_Enabled() const noexcept { return m_bInitialized && m_bEnabled.load(); }
    
public:
    [[nodiscard]]
    CPUProfileScopeHandle  Begin_Scope(std::string_view Name, codeplace Location = codeplace::current());

    void End_Scope(const CPUProfileScopeHandle& Handle) noexcept;

    [[nodiscard]]
    std::uint64_t Get_ActiveFrameID() const noexcept {
        return m_ActiveFrameID.load(std::memory_order_relaxed);
    }
    
public:
    // Frame profiling.
    [[nodiscard]] bool Begin_Frame();
    [[nodiscard]] bool End_Frame();

    // Completed frame access.
    [[nodiscard]]
    std::shared_ptr<const CPUProfileFrame> Get_Latest_Frame() const;

    [[nodiscard]]
    std::shared_ptr<const CPUProfileFrame> Get_Frame(std::uint64_t FrameID) const;
    
    [[nodiscard]]
    std::vector<CPUProfileThreadSnapshot> Capture_Snapshot() const;

    [[nodiscard]]
    bool Clear();
    
    [[nodiscard]]
    std::vector<std::shared_ptr<const CPUProfileFrame>> Get_Recent_Frames(std::size_t Count) const;
    
public:
    [[nodiscard]]
    CPUProfilerStorageStats Get_StorageStats() const;
    
private:
    [[nodiscard]]
    std::shared_ptr<CPUProfileThreadContext> Get_ThreadContext();
    
    void Collect_Frame_Records(CPUProfileFrame& Frame);
    
private:
    [[nodiscard]]
    static std::size_t Estimate_Frame_Bytes(const CPUProfileFrame& Frame) noexcept;

    void Reset_StatisticsData();
    
private: // Profiler State Management.
    std::atomic<bool> m_bInitialized{ false };      // Check Initialized properly
    std::atomic<bool> m_bEnabled{ false };          // Profiler Activation
    
    // Changes for each Initialize() session. - not for reuse past ThreadContext cache.
    std::atomic<std::uint64_t> m_iSessionID{ 0 };
    
private:// ThreadContext management.
    // Protects the thread context registry.
    mutable std::mutex m_mContextsMutex;    // Safe registration, Safe Query 
    
    // storage for every thread's context
    std::vector<std::shared_ptr<CPUProfileThreadContext>> m_ContextList;
    
private: // Frame management.
    mutable std::mutex m_mFrameMutex;       // synchronize Frame State and History

    std::thread::id m_FrameOwnerThreadID{};

    bool m_FrameActive = false;             // check the frame is evaluating flag
    std::uint64_t m_NextFrameID = 0;

    // The frame currently being measured. - 
    CPUProfileFrame m_CurrentFrame;

    // Used by Begin_Scope() without locking Mutex.
    std::atomic<std::uint64_t> m_ActiveFrameID{ 0 };

    // Immutable completed frames.
    std::deque<std::shared_ptr<const CPUProfileFrame>> m_FrameHistory;

private:
    // Approximate memory retained by Frame History.
    std::size_t     m_HistoryBytes = 0;

    std::uint64_t   m_EvictedFrames = 0;

    std::atomic<std::uint64_t> m_DroppedScopeStarts{ 0 };
    std::atomic<std::uint64_t> m_RejectedContextRequests{ 0 };
    
private:
    static constexpr std::size_t MaxThreadContexts  = 64;
    static constexpr std::size_t MaxRecordsPerThread = 4096;
    static constexpr std::size_t MaxRecordsPerFrame = 8192;
    
    // Temporary safety limit. STEP 05 will refine retention.
    static constexpr std::size_t MaxStoredFrames = 240;
    static constexpr std::size_t MaxHistoryBytes = 64ull * 1024ull * 1024ull;
};
ENGINE_END