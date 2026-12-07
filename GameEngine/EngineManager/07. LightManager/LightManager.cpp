#include "LightManager.h"

#include "EngineComponent/Scene/Scene.h"
#include "EngineComponent/LightComponent/LightComponent.h"
#include "LightPass.h"
ENGINE_USE

LightManager::~LightManager()   { Shutdown(); }

bool LightManager::Initialize() {
    return true;
}

void LightManager::Update()
{
}

void LightManager::Shutdown()
{
}

void LightManager::Collect(const Scene& ActiveScene, LightingConstants& Out) const {
    using namespace DirectX;

    bool HasDirectional = false;
    size_t PointCount = 0;

    for (const auto& Object : ActiveScene.Get_Objects()) {
        if (Object->Is_DestroyRequested())
            continue;

        const auto& Transform = Object->Get_Transform();

        if (const auto* Sun = Object->Get_Component<DirectionalLight>();
            Sun && Sun->Enabled && Sun->Intensity > 0.f && !HasDirectional)
        {
            const auto& Rotation = Transform.Get_Rotation();
            const auto Q = XMQuaternionNormalize(XMLoadFloat4(&Rotation));

            // 오브젝트의 로컬 +Z를 빛의 진행 방향으로 사용한다.
            const auto Forward = XMVector3Rotate(
                XMVectorSet(0.f, 0.f, 1.f, 0.f), Q);

            XMStoreFloat4(&Out.LightDirectionIntensity, Forward);
            Out.LightDirectionIntensity.w = Sun->Intensity;

            Out.LightColorAmbient.x = Sun->Color.x;
            Out.LightColorAmbient.y = Sun->Color.y;
            Out.LightColorAmbient.z = Sun->Color.z;
            HasDirectional = true;
        }

        const auto* Point = Object->Get_Component<PointLight>();
        if (!Point || !Point->Enabled || Point->Intensity <= 0.f ||
            Point->Range <= 0.f || PointCount >= std::size(Out.Points))
            continue;

        const auto& P = Transform.Get_Position();
        auto& GPU = Out.Points[PointCount++];

        GPU.PositionRange = {P.x, P.y, P.z, Point->Range};
        GPU.ColorIntensity = { Point->Color.x, Point->Color.y, Point->Color.z, Point->Intensity };
    }
}
