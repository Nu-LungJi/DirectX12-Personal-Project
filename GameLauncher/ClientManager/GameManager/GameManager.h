#pragma once
#include "Engine_Default.h"
#include "Engine_Interface.h"
#include "GameInstance.h"
#include "ClientScene/MainScene/MainScene.h"
#include "ClientGameObject/Camera/DynamicCamera.h"

class GameManager final : public Interface::Uncopyable {
private:
    explicit GameManager();
    ~GameManager();
    
public:
    HRESULT Initialize(const ENGINE::GraphicDeviceDesc& GraphicDesc);
    void Update();
    void LateUpdate();
    HRESULT Render() noexcept;
    
    HRESULT ShutDown() noexcept;
    
    [[nodiscard("Warning : Store Instance after Create.")]]
    static GameManager& Create();
    
private:
    ENGINE::GameInstance& m_pGameInstance;
    
    MainScene m_MainScene;
    DynamicCamera m_DynamicCamera;
};

