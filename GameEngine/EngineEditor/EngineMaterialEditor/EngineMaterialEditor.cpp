#include "EngineMaterialEditor.h"
#include <NodeEditor/imgui_node_editor.h>
ENGINE_USE

namespace ed = ax::NodeEditor;

namespace {
    const ed::NodeId TextureNode{1};
    const ed::PinId  TextureRGB{2};

    const ed::NodeId OutputNode{3};
    const ed::PinId  BaseColor{4};

    const ed::LinkId BaseColorLink{5};
    
    const ed::PinId TextureUV{6};

    const ed::NodeId TexCoordNode{7};
    const ed::PinId TexCoordOut{8};

    const ed::NodeId ConstantNode{9};
    const ed::PinId ConstantOut{10};

    const ed::NodeId MultiplyNode{11};
    const ed::PinId MultiplyA{12};
    const ed::PinId MultiplyB{13};
    const ed::PinId MultiplyOut{14};

    const ed::LinkId TexCoordLink{15};
    const ed::LinkId ConstantLink{16};
    const ed::LinkId MultiplyUVLink{17};
}

void EngineMaterialEditor::Draw(ed::EditorContext* Context) {
    if (!m_bOpen || !Context) return;

    ImGui::SetNextWindowSize(ImVec2(650.f, 350.f), ImGuiCond_FirstUseEver);

    if (ImGui::Begin("Material Editor", &m_bOpen)) {
        auto* PreviousContext = ed::GetCurrentEditor();
        ed::SetCurrentEditor(Context);
        ed::Begin("MaterialGraph");

        ed::BeginNode(TexCoordNode);
        ImGui::TextUnformatted("Texture Coordinate");
        ed::BeginPin(TexCoordOut, ed::PinKind::Output);
        ImGui::TextUnformatted("UV >");
        ed::EndPin();
        ed::EndNode();

        ed::BeginNode(ConstantNode);
        ImGui::TextUnformatted("Constant2");

        float Values[2] = {m_UVScale.x, m_UVScale.y};
        ImGui::SetNextItemWidth(130.f);
        if (ImGui::DragFloat2("##UVScale", Values, 0.05f)) {
            m_UVScale = {Values[0], Values[1]};
        }

        ed::BeginPin(ConstantOut, ed::PinKind::Output);
        ImGui::TextUnformatted("XY >");
        ed::EndPin();
        ed::EndNode();

        ed::BeginNode(MultiplyNode);
        ImGui::TextUnformatted("Multiply");
        ed::BeginPin(MultiplyA, ed::PinKind::Input);
        ImGui::TextUnformatted("> A");
        ed::EndPin();
        ed::BeginPin(MultiplyB, ed::PinKind::Input);
        ImGui::TextUnformatted("> B");
        ed::EndPin();
        ed::BeginPin(MultiplyOut, ed::PinKind::Output);
        ImGui::TextUnformatted("Result >");
        ed::EndPin();
        ed::EndNode();
        
        if (!m_bLayoutInitialized) {
            ed::SetNodePosition(TexCoordNode,  ImVec2(20.f,  30.f));
            ed::SetNodePosition(ConstantNode,  ImVec2(20.f, 150.f));
            ed::SetNodePosition(MultiplyNode,  ImVec2(245.f, 70.f));
            ed::SetNodePosition(TextureNode,   ImVec2(430.f, 70.f));
            ed::SetNodePosition(OutputNode,    ImVec2(640.f, 70.f));
            m_bLayoutInitialized = true;
        }
       

        ed::BeginNode(TextureNode);
        ImGui::TextUnformatted("Texture Sample");
        ed::BeginPin(TextureUV, ed::PinKind::Input);
        ImGui::TextUnformatted("> UV");
        ed::EndPin();
        ed::BeginPin(TextureRGB, ed::PinKind::Output);
        ImGui::TextUnformatted("RGB >");
        ed::EndPin();
        ed::EndNode();

        ed::BeginNode(OutputNode);
        ImGui::TextUnformatted("Material Output");
        ed::BeginPin(BaseColor, ed::PinKind::Input);
        ImGui::TextUnformatted("> Base Color");
        ed::EndPin();
        ed::EndNode();

        struct MaterialLink {
            ed::LinkId Id;
            ed::PinId Output;
            ed::PinId Input;
            bool& Connected;
        };
        
        MaterialLink Links[] = {
            { TexCoordLink,   TexCoordOut, MultiplyA, m_bTexCoordToMultiply  },
            { ConstantLink,   ConstantOut, MultiplyB, m_bConstantToMultiply  },
            { MultiplyUVLink, MultiplyOut, TextureUV, m_bMultiplyToUV        },
            { BaseColorLink,  TextureRGB,  BaseColor, m_bBaseColorConnected  },
        };
        
        // 1. 현재 연결된 링크를 그린다.
        for (const auto& Link : Links) {
            if (Link.Connected) {
                ed::Link(Link.Id, Link.Output, Link.Input);
            }
        }
        
        // 2. 핀을 드래그해서 링크를 연결한다.
        if (ed::BeginCreate()) {
            ed::PinId FirstPin;
            ed::PinId SecondPin;
        
            if (ed::QueryNewLink(&FirstPin, &SecondPin) && FirstPin && SecondPin) {
                MaterialLink* Candidate = nullptr;
        
                for (auto& Link : Links) {
                    const bool Forward = FirstPin == Link.Output && SecondPin == Link.Input;
                    const bool Reverse = FirstPin == Link.Input && SecondPin == Link.Output;
        
                    if (Forward || Reverse) {
                        Candidate = &Link;
                        break;
                    }
                }
        
                if (Candidate && !Candidate->Connected) {
                    if (ed::AcceptNewItem()) {
                        Candidate->Connected = true;
                    }
                } else {
                    ed::RejectNewItem();
                }
            }
        }
        ed::EndCreate();
        
        // 3. 선택한 링크를 삭제하면 해당 연결 상태도 해제한다.
        if (ed::BeginDelete()) {
            ed::LinkId DeletedLink;
        
            while (ed::QueryDeletedLink(&DeletedLink)) {
                for (auto& Link : Links) {
                    if (Link.Id == DeletedLink) {
                        if (ed::AcceptDeletedItem()) {
                            Link.Connected = false;
                        }
                        break;
                    }
                }
            }
        }
        ed::EndDelete();
        
        ed::End();
        ed::SetCurrentEditor(PreviousContext);
    }

    ImGui::End();
}

MaterialDrawParams EngineMaterialEditor::Evaluate() const noexcept {
    MaterialDrawParams Params{};
    Params.UseBaseColorTexture = m_bBaseColorConnected ? 1u : 0u;

    const bool HasUVScale =
        m_bTexCoordToMultiply &&
        m_bConstantToMultiply &&
        m_bMultiplyToUV;

    Params.UVScale = HasUVScale ? m_UVScale : DirectX::XMFLOAT2{1.f, 1.f};

    return Params;
}
