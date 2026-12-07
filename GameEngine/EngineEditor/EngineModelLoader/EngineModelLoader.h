#pragma once
#include "Engine_Default.h"
#include "Engine_Debug.h"
#include "Engine_Interface.h"
#include "GraphicDevice.h"

#include "MeshResource.h"

ENGINE_START

struct ModelInstance {
    size_t MeshIndex = 0;
    DirectX::XMFLOAT4X4 NodeWorld{};
};

struct ModelMaterial {
    DirectX::XMFLOAT4 BaseColorFactor{1.f, 1.f, 1.f, 1.f};
    std::optional<size_t> BaseColorImageIndex;

    float MetallicFactor = 0.f;
    float RoughnessFactor = 0.5f;
    std::optional<size_t> MetallicRoughnessImageIndex;
};

struct ModelTexture {
    Microsoft::WRL::ComPtr<ID3D12Resource> Resource;
    DescriptorAllocation SRV{};
    DescriptorAllocator* Allocator = nullptr;

    ModelTexture() = default;
    ModelTexture(const ModelTexture&) = delete;
    ModelTexture& operator=(const ModelTexture&) = delete;

    ~ModelTexture() {
        if (Allocator)
            (void)Allocator->Free(SRV);
    }
};

struct ModelResource {
    std::vector<std::unique_ptr<MeshResource>> Meshes;
    std::vector<ModelMaterial> MeshMaterials;
    std::vector<ModelInstance> Instances;
    
    std::vector<std::unique_ptr<ModelTexture>> Textures;
    std::vector<std::unique_ptr<ModelTexture>> MetallicRoughnessTextures;
};

class ENGINE_DLL EngineModelLoader final : Interface::EngineEditor {
public:
    static HRESULT Load(const std::filesystem::path& FilePath, GraphicDevice& Graphics, 
        ID3D12GraphicsCommandList* CommandList, ModelResource& OutModel);
};
ENGINE_END