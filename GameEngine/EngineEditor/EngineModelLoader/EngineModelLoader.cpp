#include "EngineModelLoader.h"

#include <fastgltf/core.hpp>
#include <fastgltf/tools.hpp>
#include <ModelLoader/ufbx.h>

#include <DirectXTK/ResourceUploadBatch.h>
#include <DirectXTK/WICTextureLoader.h>
#include <objbase.h>

#pragma comment(lib, "OneCore.lib")
ENGINE_USE

namespace {
    
    struct CPUMesh {
        std::vector<Vertex> Vertices;
        std::vector<uint32_t> Indices;
        ModelMaterial Material;
    };

    struct CPUModel {
        std::vector<CPUMesh> Meshes;
        std::vector<ModelInstance> Instances;
        
        std::vector<std::vector<std::byte>> BaseColorImages;
        std::vector<std::vector<std::byte>> MetallicRoughnessImages;
    };

    HRESULT ReadGltf(const std::filesystem::path& Path, CPUModel& Out);
    HRESULT ReadFbx(const std::filesystem::path& Path, CPUModel& Out);
    
    DirectX::XMFLOAT4X4 ToEngineMatrix(const ufbx_matrix& M) {
        return DirectX::XMFLOAT4X4(
            float(M.m00), float(M.m10), float(M.m20), 0.f,
            float(M.m01), float(M.m11), float(M.m21), 0.f,
            float(M.m02), float(M.m12), float(M.m22), 0.f,
            float(M.m03), float(M.m13), float(M.m23), 1.f);
    }
    HRESULT UploadModelTextures(
    GraphicDevice& Graphics,
    const std::vector<std::vector<std::byte>>& Images,
    DirectX::WIC_LOADER_FLAGS Flags,
    std::vector<std::unique_ptr<ModelTexture>>& OutTextures) {
    if (std::none_of(Images.begin(), Images.end(),
                     [](const auto& Bytes) { return !Bytes.empty(); }))
        return S_OK;

    // WIC는 호출 스레드에서 COM이 초기화되어 있어야 한다.
    const HRESULT ComResult = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(ComResult) && ComResult != RPC_E_CHANGED_MODE)
        return ComResult;

    struct ComScope {
        bool OwnsInitialization;
        ~ComScope() {
            if (OwnsInitialization)
                CoUninitialize();
        }
    } Com{SUCCEEDED(ComResult)};

    auto* Device = Graphics.Get_Device();
    auto& Allocator = Graphics.Get_ResourceAllocator();

    // 성공한 텍스처 묶음만 OutModel로 넘긴다.
    std::vector<std::unique_ptr<ModelTexture>> Textures(Images.size());

    try {
        DirectX::ResourceUploadBatch Upload(Device);
        Upload.Begin();

        for (size_t I = 0; I < Images.size(); ++I) {
            const auto& Bytes = Images[I];
            if (Bytes.empty())
                continue;

            auto Texture = std::make_unique<ModelTexture>();

            HRESULT Result = DirectX::CreateWICTextureFromMemoryEx(
                Device,
                Upload,
                Bytes.data(),
                Bytes.size(),
                0,
                D3D12_RESOURCE_FLAG_NONE,
                Flags,
                Texture->Resource.GetAddressOf());

            if (FAILED(Result))
                return Result;

            Result = Allocator.Allocate(Texture->SRV);
            if (FAILED(Result))
                return Result;

            Texture->Allocator = &Allocator;

            Device->CreateShaderResourceView(
                Texture->Resource.Get(), nullptr, Texture->SRV.CPU);

            Textures[I] = std::move(Texture);
        }

        Upload.End(Graphics.Get_CommandQueue()).get();
    }
    catch (const std::bad_alloc&) {
        return E_OUTOFMEMORY;
    }
    catch (const std::exception&) {
        return E_FAIL;
    }
        OutTextures = std::move(Textures);
    return S_OK;
}
}


HRESULT EngineModelLoader::Load(const std::filesystem::path& FilePath, GraphicDevice& Graphics,
    ID3D12GraphicsCommandList* CommandList, ModelResource& OutModel) {
    auto* Device = Graphics.Get_Device();
    if (!CommandList || FilePath.empty())
        return E_INVALIDARG;

    if (!OutModel.Meshes.empty() || !OutModel.Instances.empty())
        return E_UNEXPECTED;

    try {
        CPUModel Cpu;
        const auto Ext = FilePath.extension().wstring();

        HRESULT Result;
        if (_wcsicmp(Ext.c_str(), L".gltf") == 0 || _wcsicmp(Ext.c_str(), L".glb") == 0)
            Result = ReadGltf(FilePath, Cpu);
        else if (_wcsicmp(Ext.c_str(), L".fbx") == 0)
            Result = ReadFbx(FilePath, Cpu);
        else
            return HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);

        if (FAILED(Result)) return Result;

        if (Cpu.Meshes.empty() || Cpu.Instances.empty()) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);

        constexpr size_t MaxBufferBytes = std::numeric_limits<uint32_t>::max();

        for (const auto& Mesh : Cpu.Meshes) {
            if (Mesh.Vertices.empty() || Mesh.Indices.empty() ||
                Mesh.Indices.size() % 3 != 0 ||
                Mesh.Vertices.size() > MaxBufferBytes / sizeof(Vertex) ||
                Mesh.Indices.size() > MaxBufferBytes / sizeof(uint32_t))
                return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);

            for (uint32_t Index : Mesh.Indices) {
                if (Index >= Mesh.Vertices.size()) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
            }
        }

        OutModel.MeshMaterials.reserve(Cpu.Meshes.size());
        for (const auto& Mesh : Cpu.Meshes)
            OutModel.MeshMaterials.push_back(Mesh.Material);
        
        for (const auto& Instance : Cpu.Instances) {
            if (Instance.MeshIndex >= Cpu.Meshes.size()) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
        }

        std::vector<std::unique_ptr<MeshResource>> Meshes;
        Meshes.reserve(Cpu.Meshes.size());

        Result = UploadModelTextures(
    Graphics,
    Cpu.BaseColorImages,
    DirectX::WIC_LOADER_FORCE_RGBA32 | DirectX::WIC_LOADER_FORCE_SRGB,
    OutModel.Textures);
        if (FAILED(Result))
            return Result;

        Result = UploadModelTextures(
            Graphics,
            Cpu.MetallicRoughnessImages,
            DirectX::WIC_LOADER_FORCE_RGBA32 | DirectX::WIC_LOADER_IGNORE_SRGB,
            OutModel.MetallicRoughnessTextures);
        if (FAILED(Result))
            return Result;
        
        for (size_t I = 0; I < Cpu.Meshes.size(); ++I)
            Meshes.push_back(std::make_unique<MeshResource>());

        // 이미 커맨드 리스트에 기록한 리소스의 수명을 호출자가 보장한다.
        OutModel.Meshes = std::move(Meshes);

        for (size_t I = 0; I < Cpu.Meshes.size(); ++I) {
            const auto& Src = Cpu.Meshes[I];

            Result = OutModel.Meshes[I]->Initialize(
                Device, CommandList,
                Src.Vertices, static_cast<uint32_t>(Src.Vertices.size()),
                Src.Indices,  static_cast<uint32_t>(Src.Indices.size()));

            if (FAILED(Result)) return Result;
        }

        OutModel.Instances = std::move(Cpu.Instances);
        return S_OK;
    }
    catch (const std::bad_alloc&) {
        return E_OUTOFMEMORY;
    }
}

namespace
{
    constexpr HRESULT InvalidModelData = HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
    constexpr size_t  MaxModelVertices = (std::numeric_limits<uint32_t>::max)() / sizeof(Vertex);
    constexpr size_t  MaxModelIndices = (std::numeric_limits<uint32_t>::max)() / sizeof(uint32_t);

    HRESULT ReadGltfPrimitive(const fastgltf::Asset& Asset, const fastgltf::Primitive& Primitive, CPUMesh& Mesh) {
        if (Primitive.type != fastgltf::PrimitiveType::Triangles)
            return E_NOTIMPL;

        const auto PositionIt = Primitive.findAttribute("POSITION");
        if (PositionIt == Primitive.attributes.end())
            return InvalidModelData;

        const auto& Positions = Asset.accessors[PositionIt->accessorIndex];
        if (Positions.count == 0 || Positions.count > MaxModelVertices)
            return InvalidModelData;

        Mesh.Vertices.resize(Positions.count);

        fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec3>(Asset, Positions, [&](const auto& P, size_t I) {
                Mesh.Vertices[I].Position = { P[0], P[1], -P[2] };
                Mesh.Vertices[I].TexCoord = { 0.f, 0.f };
            });

        const auto NormalIt = Primitive.findAttribute("NORMAL");
        const bool HasNormals = NormalIt != Primitive.attributes.end();

        if (HasNormals) {
            const auto& Normals = Asset.accessors[NormalIt->accessorIndex];
            if (Normals.count != Positions.count) return InvalidModelData;

            fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec3>(Asset, Normals, [&](const auto& N, size_t I) {
                    Mesh.Vertices[I].Normal = { N[0], N[1], -N[2] };
                });
        }

        const auto UVIt = Primitive.findAttribute("TEXCOORD_0");
        if (UVIt != Primitive.attributes.end())
        {
            const auto& UVs = Asset.accessors[UVIt->accessorIndex];
            if (UVs.count != Positions.count)
                return InvalidModelData;

            fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec2>(Asset, UVs, [&](const auto& UV, size_t I) {
                    Mesh.Vertices[I].TexCoord = { UV[0], UV[1] };
                });
        }

        if (Primitive.indicesAccessor.has_value())
        {
            const auto& Indices = Asset.accessors[*Primitive.indicesAccessor];
            if (Indices.count == 0 || Indices.count > MaxModelIndices)
                return InvalidModelData;

            Mesh.Indices.resize(Indices.count);
            fastgltf::copyFromAccessor<uint32_t>(
                Asset, Indices, Mesh.Indices.data());
        }
        else
        {
            Mesh.Indices.resize(Positions.count);
            std::iota(Mesh.Indices.begin(), Mesh.Indices.end(), 0u);
        }

        if (Mesh.Indices.size() % 3 != 0)
            return InvalidModelData;

        for (uint32_t Index : Mesh.Indices)
        {
            if (Index >= Mesh.Vertices.size())
                return InvalidModelData;
        }

        // Z축 반사에 맞춰 삼각형의 정점 순서도 뒤집는다.
        for (size_t I = 0; I < Mesh.Indices.size(); I += 3)
            std::swap(Mesh.Indices[I + 1], Mesh.Indices[I + 2]);

        if (Primitive.materialIndex.has_value()) {
            // glTF의 기본 metallic·roughness factor는 둘 다 1이다.
            // ModelMaterial 자체의 기본값은 기존 FBX 경로에 사용한다.
            Mesh.Material.MetallicFactor = 1.f;
            Mesh.Material.RoughnessFactor = 1.f;

            if (Primitive.materialIndex.has_value()) {
                const size_t MaterialIndex = *Primitive.materialIndex;
                if (MaterialIndex >= Asset.materials.size())
                    return InvalidModelData;

                const auto& PBR = Asset.materials[MaterialIndex].pbrData;
                const auto& Color = PBR.baseColorFactor;

                Mesh.Material.BaseColorFactor = {
                    static_cast<float>(Color[0]),
                    static_cast<float>(Color[1]),
                    static_cast<float>(Color[2]),
                    static_cast<float>(Color[3])
                };
                Mesh.Material.MetallicFactor = static_cast<float>(PBR.metallicFactor);
                Mesh.Material.RoughnessFactor = static_cast<float>(PBR.roughnessFactor);

                const auto ReadImageIndex = [&](const auto& Info,
                                                std::optional<size_t>& Out) -> HRESULT {
                    if (!Info.has_value())
                        return S_OK;

                    if (Info->textureIndex >= Asset.textures.size())
                        return InvalidModelData;

                    const auto& Texture = Asset.textures[Info->textureIndex];

                    // 현재 엔진의 정점에는 TEXCOORD_0 하나가 있다.
                    if (Info->texCoordIndex != 0 || !Texture.imageIndex.has_value())
                        return S_OK;

                    const size_t Index = *Texture.imageIndex;
                    if (Index >= Asset.images.size())
                        return InvalidModelData;

                    Out = Index;
                    return S_OK;
                };

                HRESULT Result = ReadImageIndex(
                    PBR.baseColorTexture, Mesh.Material.BaseColorImageIndex);
                if (FAILED(Result))
                    return Result;

                Result = ReadImageIndex(
                    PBR.metallicRoughnessTexture, Mesh.Material.MetallicRoughnessImageIndex);
                if (FAILED(Result))
                    return Result;
            }
        }
        
        if (HasNormals) return S_OK;

        // 법선이 없으면 각 면이 자기 법선을 갖도록 정점을 분리한다.
        if (Mesh.Indices.size() > MaxModelVertices)
            return InvalidModelData;

        using namespace DirectX;

        std::vector<Vertex> FlatVertices;
        FlatVertices.reserve(Mesh.Indices.size());

        for (size_t I = 0; I < Mesh.Indices.size(); I += 3)
        {
            Vertex A = Mesh.Vertices[Mesh.Indices[I]];
            Vertex B = Mesh.Vertices[Mesh.Indices[I + 1]];
            Vertex C = Mesh.Vertices[Mesh.Indices[I + 2]];

            const auto P0 = XMLoadFloat3A(&A.Position);
            const auto P1 = XMLoadFloat3A(&B.Position);
            const auto P2 = XMLoadFloat3A(&C.Position);

            const auto Normal =
                XMVector3Normalize(XMVector3Cross(P1 - P0, P2 - P0));

            XMStoreFloat3A(&A.Normal, Normal);
            B.Normal = A.Normal;
            C.Normal = A.Normal;

            FlatVertices.push_back(A);
            FlatVertices.push_back(B);
            FlatVertices.push_back(C);
        }

        Mesh.Vertices = std::move(FlatVertices);
        std::iota(Mesh.Indices.begin(), Mesh.Indices.end(), 0u);
        
        return S_OK;
    }
}

namespace
{
    HRESULT ReadGltf(const std::filesystem::path& Path, CPUModel& Out)
    {
        auto File = fastgltf::GltfDataBuffer::FromPath(Path);
        if (File.error() != fastgltf::Error::None)
            return HRESULT_FROM_WIN32(ERROR_READ_FAULT);

        fastgltf::Parser Parser;

        auto Parsed = Parser.loadGltf(
            File.get(),
            Path.parent_path(),
            fastgltf::Options::LoadExternalBuffers);

        if (Parsed.error() != fastgltf::Error::None)
            return InvalidModelData;

        auto& Asset = Parsed.get();
        if (fastgltf::validate(Asset) != fastgltf::Error::None ||
            Asset.scenes.empty())
            return InvalidModelData;

        CPUModel Model;

        // glTF mesh 번호 → Model.Meshes에 저장한 첫 primitive 위치
        std::vector<std::optional<size_t>> FirstMesh(Asset.meshes.size());
        HRESULT Result = S_OK;

        fastgltf::iterateSceneNodes(
            Asset,
            Asset.defaultScene.value_or(0),
            fastgltf::math::fmat4x4(),
            [&](fastgltf::Node& Node, fastgltf::math::fmat4x4 Matrix)
            {
                if (FAILED(Result) || !Node.meshIndex.has_value())
                    return;

                if (Node.skinIndex.has_value())
                {
                    Result = E_NOTIMPL;
                    return;
                }

                const size_t SourceIndex = *Node.meshIndex;
                const auto& SourceMesh = Asset.meshes[SourceIndex];

                if (!FirstMesh[SourceIndex].has_value())
                {
                    FirstMesh[SourceIndex] = Model.Meshes.size();

                    for (const auto& Primitive : SourceMesh.primitives)
                    {
                        CPUMesh Mesh;
                        Result = ReadGltfPrimitive(Asset, Primitive, Mesh);

                        if (FAILED(Result))
                            return;

                        Model.Meshes.push_back(std::move(Mesh));
                    }
                }

                // glTF의 열 벡터 행렬을 DirectX 행 벡터 행렬로 옮긴다.
                // 정점에 적용한 Z축 반사를 노드 변환 양쪽에도 적용한다.
                DirectX::XMFLOAT4X4 World{};
                for (size_t Row = 0; Row < 4; ++Row)
                {
                    for (size_t Col = 0; Col < 4; ++Col)
                    {
                        const float Sign =
                            ((Row == 2) != (Col == 2)) ? -1.f : 1.f;

                        World.m[Row][Col] = Matrix[Row][Col] * Sign;
                    }
                }

                for (size_t I = 0; I < SourceMesh.primitives.size(); ++I)
                    Model.Instances.push_back({ *FirstMesh[SourceIndex] + I, World });
            });

        if (FAILED(Result))
            return Result;

        if (Model.Instances.empty())
            return InvalidModelData;

        Model.BaseColorImages.resize(Asset.images.size());
        Model.MetallicRoughnessImages.resize(Asset.images.size());

        const auto CopyImage = [&](std::optional<size_t>& ImageIndex,
                                   std::vector<std::vector<std::byte>>& Images) -> HRESULT {
            if (!ImageIndex.has_value())
                return S_OK;

            const size_t Index = *ImageIndex;
            if (Index >= Asset.images.size())
                return InvalidModelData;

            auto& Bytes = Images[Index];
            if (!Bytes.empty())
                return S_OK;

            const auto* Source =
                std::get_if<fastgltf::sources::BufferView>(&Asset.images[Index].data);

            if (!Source) {
                // 기존 동작과 동일하게 외부 URI 이미지는 factor로 폴백한다.
                ImageIndex.reset();
                return S_OK;
            }

            if (Source->bufferViewIndex >= Asset.bufferViews.size())
                return InvalidModelData;

            const auto Data = fastgltf::DefaultBufferDataAdapter{}(
                Asset, Source->bufferViewIndex);

            if (Data.empty())
                return InvalidModelData;

            Bytes.assign(Data.begin(), Data.end());
            return S_OK;
        };

        for (auto& Mesh : Model.Meshes) {
            Result = CopyImage(Mesh.Material.BaseColorImageIndex, Model.BaseColorImages);
            if (FAILED(Result))
                return Result;

            Result = CopyImage(Mesh.Material.MetallicRoughnessImageIndex,
                               Model.MetallicRoughnessImages);
            if (FAILED(Result))
                return Result;
        }
        Out = std::move(Model);
        return S_OK;
    }
}

namespace
{
    HRESULT ReadFbx(const std::filesystem::path& Path, CPUModel& Out)
    {
        ufbx_load_opts Options{};
        Options.target_axes = ufbx_axes_left_handed_y_up;
        Options.target_unit_meters = 1.0;
        Options.generate_missing_normals = true;

        const auto Utf8Path = Path.u8string();
        ufbx_error Error{};

        using ScenePtr = std::unique_ptr<ufbx_scene, decltype(&ufbx_free_scene)>;

        ScenePtr Scene(
            ufbx_load_file_len(
                reinterpret_cast<const char*>(Utf8Path.data()),
                Utf8Path.size(),
                &Options,
                &Error),
            &ufbx_free_scene);

        if (!Scene)
        {
            char Message[1024]{};
            ufbx_format_error(Message, sizeof(Message), &Error);
            OutputDebugStringA(Message);
            return InvalidModelData;
        }

        CPUModel Model;

        for (size_t M = 0; M < Scene->meshes.count; ++M)
        {
            const ufbx_mesh* Source = Scene->meshes.data[M];

            if (Source->instances.count == 0 || Source->num_triangles == 0)
                continue;

            if (Source->skin_deformers.count || Source->blend_deformers.count)
                return E_NOTIMPL;

            if (Source->num_triangles > MaxModelVertices / 3)
                return HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);

            CPUMesh Mesh;
            Mesh.Vertices.reserve(Source->num_triangles * 3);
            Mesh.Indices.reserve(Source->num_triangles * 3);

            std::vector<uint32_t> Corners(Source->max_face_triangles * 3);

            for (size_t F = 0; F < Source->faces.count; ++F)
            {
                const auto Face = Source->faces.data[F];
                if (Face.num_indices < 3)
                    continue;

                const uint32_t Triangles = ufbx_triangulate_face(
                    Corners.data(), Corners.size(), Source, Face);

                if (Triangles == 0)
                    return InvalidModelData;

                for (size_t C = 0; C < size_t(Triangles) * 3; ++C)
                {
                    const uint32_t Corner = Corners[C];

                    const auto P =
                        ufbx_get_vertex_vec3(&Source->vertex_position, Corner);
                    const auto N =
                        ufbx_get_vertex_vec3(&Source->vertex_normal, Corner);

                    Vertex V{};
                    V.Position = { float(P.x), float(P.y), float(P.z) };
                    V.Normal = { float(N.x), float(N.y), float(N.z) };

                    if (Source->vertex_uv.exists)
                    {
                        const auto UV =
                            ufbx_get_vertex_vec2(&Source->vertex_uv, Corner);
                        V.TexCoord = { float(UV.x), float(UV.y) };
                    }

                    Mesh.Indices.push_back(
                        static_cast<uint32_t>(Mesh.Vertices.size()));
                    Mesh.Vertices.push_back(V);
                }
            }

            const size_t MeshIndex = Model.Meshes.size();
            Model.Meshes.push_back(std::move(Mesh));

            for (size_t I = 0; I < Source->instances.count; ++I)
            {
                const auto* Node = Source->instances.data[I];

                Model.Instances.push_back({
                    MeshIndex,
                    ToEngineMatrix(Node->geometry_to_world)
                });
            }
        }

        if (Model.Instances.empty())
            return InvalidModelData;

        Out = std::move(Model);
        return S_OK;
    }
}