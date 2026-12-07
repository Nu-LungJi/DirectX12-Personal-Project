#include "EngineGPUProfiler.h"
#include "GraphicDevice.h"
ENGINE_USE

HRESULT EngineGPUProfiler::Initialize(const GraphicDevice& Graphics) {
    if (m_pQueryHeap || m_pReadbackBuffer) return E_UNEXPECTED;
    
    auto* Device    = Graphics.Get_Device();
    auto* Queue     = Graphics.Get_CommandQueue();

    if (!Device || !Queue) return E_INVALIDARG;
    
    // query how many ticks are passing per second in this graphics queue.
    uint64_t Frequency = 0;
    DX_TRY(Queue->GetTimestampFrequency(&Frequency));
    if (Frequency == 0) return E_UNEXPECTED;
    
    // generate two slots to record Start and End Timestamp in a section.
    const UINT FrameCount = Graphics.Get_GraphicDeviceDesc().m_iBackBufferCount;
    if (FrameCount == 0) return E_INVALIDARG;
    
    const UINT QueryCount = FrameCount * TimestampsPerFrame;
    
    D3D12_QUERY_HEAP_DESC QueryDesc{};
    QueryDesc.Type  = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
    QueryDesc.Count = QueryCount;
    
    ComPtr<ID3D12QueryHeap> QueryHeap;
    DX_TRY(Device->CreateQueryHeap(&QueryDesc, IID_PPV_ARGS(QueryHeap.GetAddressOf())));
    
    // generate buffer GPU will copy two Timestamp.
    const UINT64 BufferSize = static_cast<UINT64>(QueryCount) * sizeof(UINT64);
    const CD3DX12_HEAP_PROPERTIES HeapProperties(D3D12_HEAP_TYPE_READBACK);
    const auto BufferDesc = CD3DX12_RESOURCE_DESC::Buffer(BufferSize);

    ComPtr<ID3D12Resource> ReadbackBuffer;
    DX_TRY(Device->CreateCommittedResource(&HeapProperties,D3D12_HEAP_FLAG_NONE, &BufferDesc,
        D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(ReadbackBuffer.GetAddressOf())));

    m_pQueryHeap = std::move(QueryHeap);
    m_pReadbackBuffer = std::move(ReadbackBuffer);
    m_iTimestampFrequency = Frequency;

    m_SlotList.assign(FrameCount, FrameSlot{});
    m_iActiveSlot = 0;
    m_iNextFrameID = 1;
    m_Latest = {};
    
    return S_OK;
}

HRESULT EngineGPUProfiler::Begin_Frame(UINT FrameIndex) {
    if (FrameIndex >= m_SlotList.size() || !m_pReadbackBuffer || !m_iTimestampFrequency)
        return E_UNEXPECTED;

    m_iActiveSlot = FrameIndex;
    auto& Slot = m_SlotList[FrameIndex];

    if (!Slot.m_bHasSubmittedResult) return S_OK;  // 최초 사용. 아직 이 슬롯에서 읽을 결과가 없다.

    const SIZE_T First = FirstQuery();
    const D3D12_RANGE ReadRange{ First * sizeof(UINT64), (First + TimestampsPerFrame) * sizeof(UINT64) };

    void* Data = nullptr;
    const HRESULT Result = m_pReadbackBuffer->Map(0, &ReadRange, &Data);
    if (FAILED(Result)) return Result;

    // Map 결과는 전체 버퍼의 시작 주소이므로 슬롯 오프셋을 직접 더한다.
    const auto* Ticks = static_cast<const UINT64*>(Data) + First;
    std::array<UINT64, TimestampsPerFrame> Values{};
    std::copy_n(Ticks, Values.size(), Values.begin());

    constexpr D3D12_RANGE NoWrites{0, 0};
    m_pReadbackBuffer->Unmap(0, &NoWrites);

    for (UINT i = 0; i < TimestampsPerFrame; i += 2) {
        if (Values[i + 1] < Values[i]) return E_UNEXPECTED;
    }

    const auto ElapsedMs = [&](GPUProfilePass Pass) {
        const UINT i = static_cast<UINT>(Pass) * 2;
        return static_cast<double>(Values[i + 1] - Values[i])
             * 1000.0 / static_cast<double>(m_iTimestampFrequency);
    };

    if (Slot.m_iFrameID > m_Latest.m_iFrameID) {
        const UINT64 OriginTick = Values[static_cast<UINT>(GPUProfilePass::Geometry) * 2];
        const auto StartOffsetMs = [&](GPUProfilePass Pass) {
            const UINT Index = static_cast<UINT>(Pass) * 2;
            return static_cast<double>(Values[Index] - OriginTick)
                 * 1000.0 / static_cast<double>(m_iTimestampFrequency);
        };
        
        if (Slot.m_iFrameID > m_Latest.m_iFrameID) {
            // 현재 렌더 순서는 Geometry → Light → Output
            if (Values[static_cast<UINT>(GPUProfilePass::Light) * 2] < OriginTick ||
                Values[static_cast<UINT>(GPUProfilePass::Output) * 2] < OriginTick) {
                return E_UNEXPECTED;
                }

            GPUFrameTiming Frame{};
            Frame.m_iFrameID         = Slot.m_iFrameID;
            Frame.m_iCPUFrameID      = Slot.m_iCPUFrameID;
            Frame.m_bUsedDebugView   = Slot.m_bUsedDebugView;
            Frame.m_dGeometryMs      = ElapsedMs(GPUProfilePass::Geometry);
            Frame.m_dLightMs         = ElapsedMs(GPUProfilePass::Light);
            Frame.m_dOutputMs        = ElapsedMs(GPUProfilePass::Output);
            Frame.m_dGeometryStartMs = 0.0;
            Frame.m_dLightStartMs    = StartOffsetMs(GPUProfilePass::Light);
            Frame.m_dOutputStartMs   = StartOffsetMs(GPUProfilePass::Output);

            m_FrameHistory.push_back(Frame);
            if (m_FrameHistory.size() > MaxStoredFrames)
                m_FrameHistory.pop_front();

            m_Latest = Frame;
        }
    }

    Slot.m_bHasSubmittedResult = false;
    return S_OK;
}

void EngineGPUProfiler::Begin_Pass(
    ID3D12GraphicsCommandList* List, GPUProfilePass Pass) const {
    const UINT Index = FirstQuery() + static_cast<UINT>(Pass) * 2;
    List->EndQuery(m_pQueryHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, Index);
}

void EngineGPUProfiler::End_Pass(
    ID3D12GraphicsCommandList* List, GPUProfilePass Pass) const {
    const UINT Index = FirstQuery() + static_cast<UINT>(Pass) * 2 + 1;
    List->EndQuery(m_pQueryHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, Index);
}

void EngineGPUProfiler::Resolve_Frame(
    ID3D12GraphicsCommandList* List, bool UsedDebugView) {
    const UINT First = FirstQuery();
    const UINT64 ByteOffset = static_cast<UINT64>(First) * sizeof(UINT64);

    List->ResolveQueryData(
        m_pQueryHeap.Get(),
        D3D12_QUERY_TYPE_TIMESTAMP,
        First,
        TimestampsPerFrame,
        m_pReadbackBuffer.Get(),
        ByteOffset);

    m_SlotList[m_iActiveSlot].m_bUsedDebugView = UsedDebugView;
}

void EngineGPUProfiler::On_FrameSubmitted(std::uint64_t CPUFrameID) noexcept {
    auto& Slot = m_SlotList[m_iActiveSlot];

    Slot.m_iFrameID = m_iNextFrameID++;
    Slot.m_iCPUFrameID = CPUFrameID;
    Slot.m_bHasSubmittedResult = true;
}

std::optional<GPUFrameTiming> EngineGPUProfiler::Find_ByCPUFrameID(
    std::uint64_t CPUFrameID) const {
    if (CPUFrameID == 0) return std::nullopt;

    for (auto It = m_FrameHistory.rbegin(); It != m_FrameHistory.rend(); ++It) {
        if (It->m_iCPUFrameID == CPUFrameID) return *It;
    }

    return std::nullopt;
}

bool EngineGPUProfiler::Is_ReadbackPending(std::uint64_t CPUFrameID) const noexcept {
    if (CPUFrameID == 0) return false;

    for (const auto& Slot : m_SlotList) {
        if (Slot.m_bHasSubmittedResult && Slot.m_iCPUFrameID == CPUFrameID) return true;
    }

    return false;
}

void EngineGPUProfiler::ShutDown() noexcept {
    m_pReadbackBuffer.Reset();
    m_FrameHistory.clear();
    m_pQueryHeap.Reset();
    m_iTimestampFrequency = 0;

    m_Latest = {};
}
