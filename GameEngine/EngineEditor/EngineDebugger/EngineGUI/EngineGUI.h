#pragma once
#include "EngineGPUProfiler.h"
#include "Engine_Default.h"
#include "Engine_Interface.h"
#include "EngineComponent/GameObject/GameObject.h"
#include "Profiler/EngineCPUProfilerGUI.h"
#include "EngineEditor/EngineMaterialEditor/EngineMaterialEditor.h"

struct ImPlotContext;
namespace ax::NodeEditor { struct EditorContext; }

ENGINE_START
class GraphicDevice;
class RenderManager;
class EngineGPUProfiler;

class ENGINE_DLL EngineGUI final : public Interface::Uncopyable {
public:
    HRESULT Initialize(GraphicDevice& Device);
    void Shutdown();

    void Begin_Frame();
    void Draw_DebugWindow(RenderManager& Renderer, const EngineGPUProfiler& GPUProfiler);
    void Render() const;
    
public:
    LRESULT Handle_Message(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam);
    
public:
    void Draw_Gizmo(const DirectX::XMFLOAT4X4& View, const DirectX::XMFLOAT4X4& Projection, DirectX::XMFLOAT4X4& World);
    void Draw_SelectedGizmo(Scene& ActiveScene,const DirectX::XMFLOAT4X4& View,const DirectX::XMFLOAT4X4& Projection);
    
private:
    void Draw_GizmoControls();
    
public:
    MaterialDrawParams Get_MaterialDrawParams() const noexcept { return m_MaterialEditor.Evaluate(); }
    
    
    void Draw_Hierarchy(Scene& scene);
    void Draw_Detail(Scene& scene);

    void Clear_Selection() noexcept {
        m_SelectedObjectID = InvalidObjectID;
    }
    
    ObjectID Get_SelectedObjectID() const noexcept {
        return m_SelectedObjectID;
    }
    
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
    bool m_bGPUProfilerOpen = false;
    std::optional<GPUFrameTiming> m_PinnedGPUFrame;
private:
    // EngineGUI class private members
    EngineCPUProfilerGUI m_CPUProfilerPanel;
    EngineMaterialEditor m_MaterialEditor;
    
private:
    void Draw_ObjectNode(const Scene& scene, const GameObject& object);
    bool Draw_TransformEditor(Transform& target);
    ObjectID m_SelectedObjectID = InvalidObjectID;
    
private:
    std::vector<GPUFrameTiming> m_GPUCaptureA;
    std::vector<GPUFrameTiming> m_GPUCaptureB;
};
ENGINE_END