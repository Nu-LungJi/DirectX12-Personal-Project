#pragma once
#include "Engine_Default.h"
#include "Engine_Interface.h"

ENGINE_START
struct ModelResource;
class ENGINE_DLL MeshRenderer final : public Interface::EngineComponent {
public:
    explicit MeshRenderer(const ModelResource& Model) noexcept
        : m_Model(Model) {}

    const ModelResource& Get_Model() const noexcept { return m_Model; }

private:
    const ModelResource& m_Model;
};
ENGINE_END