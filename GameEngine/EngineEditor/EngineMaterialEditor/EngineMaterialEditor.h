#pragma once
#include "Engine_Default.h"
#include "Engine_Debug.h"
#include "Engine_Interface.h"
#include "GraphicsTypes.h"

namespace ax::NodeEditor { struct EditorContext; }

ENGINE_START
class ENGINE_DLL EngineMaterialEditor final : public Interface::EngineEditor  {
public:
    void Set_Open(bool Open) { m_bOpen = Open; }
    void Draw(ax::NodeEditor::EditorContext* Context);
    
    MaterialDrawParams Evaluate() const noexcept;
    
private:
    bool m_bOpen = false;
    
    DirectX::XMFLOAT2 m_UVScale{1.f, 1.f};
    bool m_bLayoutInitialized = false;
    bool m_bTexCoordToMultiply = true;
    bool m_bConstantToMultiply = true;
    bool m_bMultiplyToUV = true;
    bool m_bBaseColorConnected = true;
};
ENGINE_END