#include "GameManager.h"
#include "GameInstance.h"

GameManager::GameManager()  : m_pGameInstance{ENGINE::GameInstance::Get_Instance()} {}
GameManager::~GameManager() = default;


HRESULT GameManager::Initialize(const ENGINE::GraphicDeviceDesc& GraphicDesc) {
    DX_TRY(m_pGameInstance.Initialize(GraphicDesc));
    
    try {
        DX_TRY(m_MainScene.Initialize(m_pGameInstance.Get_HelmetModel()));
        return S_OK;
    }
    catch (const std::bad_alloc&) {
        return E_OUTOFMEMORY;
    }
}

void GameManager::Update() {
    m_pGameInstance.Update();

    const auto& Time = m_pGameInstance.Get_TimeManager();

    m_MainScene.Update(static_cast<float>(Time.Get_DeltaTime()));
}

void GameManager::LateUpdate() {
    m_pGameInstance.LateUpdate();   

    const float DT = static_cast<float>(m_pGameInstance.Get_TimeManager().Get_DeltaTime());

    m_MainScene.Late_Update(DT);
}

HRESULT GameManager::ShutDown() noexcept {
    (void)m_MainScene.Release();
    return m_pGameInstance.ShutDown();
}

HRESULT GameManager::Render() noexcept {
    return m_pGameInstance.Render(m_MainScene);
}

GameManager& GameManager::Create() {
    static GameManager instance;
    return instance;
}