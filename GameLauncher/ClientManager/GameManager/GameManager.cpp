#include "GameManager.h"
#include "GameInstance.h"
#include "EngineLogger.h"

GameManager::GameManager()  : m_pGameInstance{ENGINE::GameInstance::Get_Instance()} {}
GameManager::~GameManager() = default;


HRESULT GameManager::Initialize(const ENGINE::GraphicDeviceDesc& GraphicDesc) {
    DX_TRY(m_pGameInstance.Initialize(GraphicDesc));
    
    try {
        DX_TRY(m_MainScene.Initialize(m_pGameInstance.Get_HelmetModel()));
        m_DynamicCamera.Set_Window(GraphicDesc.m_hWnd);
        return m_pGameInstance.Set_ActiveCamera(m_DynamicCamera);
    }
    catch (const std::bad_alloc&) {
        return E_OUTOFMEMORY;
    }
}

void GameManager::Update() {
    m_pGameInstance.Update();

    const auto Input = m_pGameInstance.Get_GameController().Get_Snapshot();
    const auto& Time = m_pGameInstance.Get_TimeManager();

    const HRESULT CameraResult = m_DynamicCamera.Update(Input, static_cast<float>(Time.Get_UnscaledDeltaTime()));

    if (FAILED(CameraResult)) {
        (void)ENGINE::EngineLogger::Error("DynamicCamera update failed: 0x{:08X}",
            static_cast<unsigned int>(CameraResult));
    }

    m_MainScene.Update(static_cast<float>(Time.Get_DeltaTime()));
    
    if (Input.focused && Input.keyboard.IsPressed(ENGINE::VirtualKey::KEY_F)) {
        DirectX::XMFLOAT3 Target{};

        if (m_pGameInstance.Try_GetSelectedObjectPosition(m_MainScene, Target)) {
            constexpr float FocusDistance = 5.f;
            const HRESULT Result = m_DynamicCamera.Focus_On(Target, FocusDistance);

            if (FAILED(Result)) {
                (void)ENGINE::EngineLogger::Error("DynamicCamera focus failed: 0x{:08X}",
                    static_cast<unsigned int>(Result));
            }
        }
    }
}

void GameManager::LateUpdate() {
    m_pGameInstance.LateUpdate();

    const float DT = static_cast<float>(m_pGameInstance.Get_TimeManager().Get_DeltaTime());

    m_MainScene.Late_Update(DT);
}

HRESULT GameManager::ShutDown() noexcept {
    m_DynamicCamera.Unlock_Cursor();
    m_pGameInstance.Reset_ActiveCamera();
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