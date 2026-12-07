#pragma once
#include <deque>

#include "Engine_Default.h"
#include "Engine_Debug.h"
#include "Engine_Interface.h"

ENGINE_START
class GraphicDevice;

enum class GPUProfilePass : uint32_t { Geometry, Light, Output, Count };

struct GPUFrameTiming {
    uint64_t m_iFrameID = 0;
    double  m_dGeometryMs = 0.0;
    double  m_dLightMs = 0.0;
    double  m_dOutputMs = 0.0;
    bool    m_bUsedDebugView = false;
    
    double m_dGeometryStartMs = 0.0;
    double m_dLightStartMs    = 0.0;
    double m_dOutputStartMs   = 0.0;
    
    std::uint64_t m_iCPUFrameID = 0;
    
    [[nodiscard]]
    double Get_MeasuredPassTotalMs() const noexcept { return m_dGeometryMs + m_dLightMs + m_dOutputMs; }
};

class ENGINE_DLL EngineGPUProfiler final : public Interface::EngineEditor {
public:
    HRESULT Initialize(const GraphicDevice& Graphics);
    
    void    ShutDown() noexcept;
    
public:
    HRESULT Begin_Frame(UINT FrameIndex);
    
public:
    void Begin_Pass(ID3D12GraphicsCommandList* List, GPUProfilePass Pass) const;
    void End_Pass(ID3D12GraphicsCommandList* List, GPUProfilePass Pass) const;
    void Resolve_Frame(ID3D12GraphicsCommandList* List, bool UsedDebugView);
    
    void On_FrameSubmitted(std::uint64_t CPUFrameID) noexcept;

    const GPUFrameTiming& Get_LatestTiming() const noexcept { return m_Latest; }
public:
    [[nodiscard]]
    uint64_t Get_TimestampFrequency() const noexcept { return m_iTimestampFrequency; }
    
    [[nodiscard]]
    const std::deque<GPUFrameTiming>& Get_FrameHistory() const noexcept { return m_FrameHistory; }
    
    std::optional<GPUFrameTiming> Find_ByCPUFrameID(std::uint64_t CPUFrameID) const;
    bool Is_ReadbackPending(std::uint64_t CPUFrameID) const noexcept;

private:
    struct FrameSlot {
        UINT64 m_iFrameID = 0;
        bool m_bHasSubmittedResult = false;
        bool m_bUsedDebugView = false;
        std::uint64_t m_iCPUFrameID = 0;
    };
    
    static constexpr UINT TimestampsPerFrame = static_cast<UINT>(GPUProfilePass::Count) * 2;
    static constexpr std::size_t MaxStoredFrames = 120;
    
    std::deque<GPUFrameTiming> m_FrameHistory;
    
    UINT    FirstQuery() const noexcept { return m_iActiveSlot * TimestampsPerFrame; }

    UINT64  m_iTimestampFrequency = 0;
    UINT64  m_iNextFrameID = 1;
    UINT    m_iActiveSlot = 0;
    
    ComPtr<ID3D12QueryHeap> m_pQueryHeap;
    ComPtr<ID3D12Resource>  m_pReadbackBuffer;
    std::vector<FrameSlot>  m_SlotList;
    GPUFrameTiming          m_Latest{};
};
ENGINE_END