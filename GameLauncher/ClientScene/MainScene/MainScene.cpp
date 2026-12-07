#include "MainScene.h"

#include "EngineComponent/LightComponent/LightComponent.h"
#include "EngineComponent/MeshRenderer/MeshRenderer.h"

namespace {
    class LifetimeProbe final : public Interface::EngineComponent {
    public:
        void Update(const float&) override {
            ++m_FrameCount;

            if (m_FrameCount == 3)
                Get_Owner()->Request_Destroy();
        }

        void Late_Update(const float&) override {
            ++m_LateCount;
        }

    private:
        int m_FrameCount = 0;
        int m_LateCount = 0;
    };
}

HRESULT MainScene::Initialize(const ENGINE::ModelResource& HelmetModel) {
    auto& Left = Create_Object("Helmet Left");
    Left.Get_Transform().Set_Position(-0.35f, 0.f, 0.f);
    Left.Get_Transform().Set_Scale(0.7f, 0.7f, 0.7f);

    auto& Right = Create_Object("Helmet Right");
    Right.Get_Transform().Set_Position(0.35f, 0.f, 0.3f);
    Right.Get_Transform().Set_Scale(0.7f, 0.7f, 0.7f);

    Left.Add_Component<ENGINE::MeshRenderer>(HelmetModel);
    Right.Add_Component<ENGINE::MeshRenderer>(HelmetModel);
    
    const auto lightingID = Create_Object("Lighting").Get_ID();

    auto& SunObject = Create_Object("Sun", lightingID);
    // 기존 Sun 설정

    auto& RedObject = Create_Object("Point Red", lightingID);
    // 기존 Point Red 설정

    auto& BlueObject = Create_Object("Point Blue", lightingID);
    // 기존 Point Blue 설정
    
    SunObject.Get_Transform().Set_RotationRadian(DirectX::XMFLOAT3{DirectX::XM_PIDIV4, 0.f, 0.f});

    auto& Sun = SunObject.Add_Component<ENGINE::DirectionalLight>();
    Sun.Color = {1.f, 1.f, 1.f};
    Sun.Intensity = 2.f;

    RedObject.Get_Transform().Set_Position(-0.9f, 0.3f, -0.9f);

    auto& Red = RedObject.Add_Component<ENGINE::PointLight>();
    Red.Color = {1.f, 0.05f, 0.03f};
    Red.Intensity = 5.f;
    Red.Range = 2.f;

    BlueObject.Get_Transform().Set_Position(0.9f, 0.3f, -0.9f);

    auto& Blue = BlueObject.Add_Component<ENGINE::PointLight>();
    Blue.Color = {0.03f, 0.15f, 1.f};
    Blue.Intensity = 5.f;
    Blue.Range = 2.f;
    
    Clear_Dirty();
    
    return S_OK;
}

HRESULT MainScene::Release() {
    Clear();
    return S_OK;
}
