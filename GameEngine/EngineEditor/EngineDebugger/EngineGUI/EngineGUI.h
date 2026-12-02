#pragma once
#include "Engine_Default.h"
#include "Engine_Interface.h"
#include "Profiler/EngineCPUProfilerGUI.h"

struct ImPlotContext;
namespace ax::NodeEditor { struct EditorContext; }

ENGINE_START
class GraphicDevice;
class RenderManager;
class ENGINE_DLL EngineGUI final : public Interface::Uncopyable {
public:
    HRESULT Initialize(GraphicDevice& Device);
    void Shutdown();

    void Begin_Frame();
    void Draw_DebugWindow(RenderManager& Renderer);
    void Render() const;
    
public:
    LRESULT Handle_Message(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam);
    
public:
    void Draw_Gizmo(const DirectX::XMFLOAT4X4& View, const DirectX::XMFLOAT4X4& Projection, DirectX::XMFLOAT4X4& World);
    
private:
    void Draw_GizmoControls();
    
private:
    HRESULT Initialize_Context();
    HRESULT Initialize_Platform(HWND Window);
    HRESULT Initialize_Renderer();
    
private:
    static void Allocate_SRV(ImGui_ImplDX12_InitInfo* Info, D3D12_CPU_DESCRIPTOR_HANDLE* OutCPU, D3D12_GPU_DESCRIPTOR_HANDLE* OutGPU);
    static void Free_SRV(ImGui_ImplDX12_InitInfo* Info, D3D12_CPU_DESCRIPTOR_HANDLE CPU, D3D12_GPU_DESCRIPTOR_HANDLE GPU);
    
private:
    GraphicDevice*  m_pGraphicDevice = nullptr;
    
    ImGuiContext*   m_pImGuiContext  = nullptr;
    ImPlotContext*  m_pImPlotContext = nullptr;
    ax::NodeEditor::EditorContext* m_pNodeEditor = nullptr;

    bool m_bPlatformInitialized = false;
    bool m_bRendererInitialized = false;
    bool m_bInitialized = false;
    
private:
    int m_iGizmoOperation = 0;
    
private:
    // EngineGUI class private members
    EngineCPUProfilerGUI m_CPUProfilerPanel;
};
ENGINE_END