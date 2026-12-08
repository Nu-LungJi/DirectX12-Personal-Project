#include "DynamicCamera.h"

namespace {
    DirectX::XMVECTOR Calculate_Forward(float Yaw, float Pitch) noexcept {
        const float CosPitch = std::cos(Pitch);
        return DirectX::XMVectorSet(std::sin(Yaw) * CosPitch, std::sin(Pitch), std::cos(Yaw) * CosPitch, 0.f);
    }
}

void DynamicCamera::Unlock_Cursor() noexcept {
    if (!m_bCursorLocked || !ClipCursor(nullptr))
        return;

    m_bCursorLocked = false;

    while (m_CursorHideCalls > 0) {
        ShowCursor(TRUE);
        --m_CursorHideCalls;
    }
}

HRESULT DynamicCamera::Focus_On(const DirectX::XMFLOAT3& Target, float Distance) {
    using namespace DirectX;

    const float Yaw = Get_Yaw();
    const float Pitch = Get_Pitch();

    const XMVECTOR Forward = Calculate_Forward(Yaw, Pitch);

    XMFLOAT3 Position{};
    XMStoreFloat3(&Position, XMLoadFloat3(&Target) - Forward * Distance);

    return Set_Pose(Position, Yaw, Pitch);
}

bool DynamicCamera::Lock_CursorToCenter() noexcept {
    RECT Client{};
    if (!GetClientRect(m_hWindow, &Client) || Client.right <= Client.left || Client.bottom <= Client.top)
        return false;

    POINT Center{Client.right / 2, Client.bottom / 2};
    if (!ClientToScreen(m_hWindow, &Center)) return false;

    const RECT Bounds{Center.x, Center.y, Center.x + 1, Center.y + 1};
    if (m_bCursorLocked && EqualRect(&m_CursorBounds, &Bounds)) return true;

    if (!ClipCursor(&Bounds)) return false;

    if (!m_bCursorLocked) {
        int DisplayCount;
        do {
            DisplayCount = ShowCursor(FALSE);
            ++m_CursorHideCalls;
        } while (DisplayCount >= 0);
    }
    
    m_CursorBounds = Bounds;
    m_bCursorLocked = true;
    
    return true;
}

float DynamicCamera::Update_MoveSpeed(const ENGINE::InputSnapshot& Input) noexcept {
    using ENGINE::VirtualKey;

    constexpr float SpeedStep = 1.f;
    constexpr float MinMoveSpeed = 1.f;
    constexpr float MaxMoveSpeed = 20.f;
    constexpr float BoostMultiplier = 3.f;

    const auto& Keyboard = Input.keyboard;
    const bool ShiftDown = Keyboard.IsDown(VirtualKey::KEY_SHIFT);

    const bool IncreaseSpeed = Keyboard.IsPressed(VirtualKey::KEY_NUMPAD_ADD) ||
        (ShiftDown && Keyboard.IsPressed(VirtualKey::KEY_EQUAL));

    const bool DecreaseSpeed = Keyboard.IsPressed(VirtualKey::KEY_NUMPAD_SUBTRACT) ||
        Keyboard.IsPressed(VirtualKey::KEY_MINUS);

    const float SpeedDirection = static_cast<float>(IncreaseSpeed) - static_cast<float>(DecreaseSpeed);

    m_fMoveSpeed = std::clamp(m_fMoveSpeed + SpeedDirection * SpeedStep, MinMoveSpeed, MaxMoveSpeed);
    return ShiftDown ? m_fMoveSpeed * BoostMultiplier : m_fMoveSpeed;
}


HRESULT DynamicCamera::Update(const ENGINE::InputSnapshot& Input, float DeltaTime) {
    using namespace DirectX;
    using ENGINE::VirtualKey;

    constexpr float Sensitivity = 0.002f;
    constexpr float PitchLimit = XM_PIDIV2 - 0.01f;
    
    if (!Input.focused || !m_hWindow || GetForegroundWindow() != m_hWindow || IsIconic(m_hWindow)) {
        Unlock_Cursor();
        return S_OK;
    }

    if (Input.keyboard.IsPressed(VirtualKey::KEY_TAB)) {
        if (m_bCursorLocked)
            Unlock_Cursor();
        else
            Lock_CursorToCenter();

        return S_OK;
    }

    if (!m_bCursorLocked)
        return S_OK;

    if (!Lock_CursorToCenter()) {
        Unlock_Cursor();
        return S_OK;
    }
    
    const float Speed = Update_MoveSpeed(Input);
    
    float Yaw = Get_Yaw();
    float Pitch = Get_Pitch();

    if (!Input.historyLost) {
        Yaw = XMScalarModAngle(Yaw + static_cast<float>(Input.mouseDeltaX) * Sensitivity);
        Pitch = std::clamp(Pitch - static_cast<float>(Input.mouseDeltaY) * Sensitivity,
            -PitchLimit, PitchLimit);
    }

    const XMVECTOR Forward = Calculate_Forward(Yaw, Pitch);
    const XMVECTOR Right = XMVectorSet(std::cos(Yaw), 0.f, -std::sin(Yaw), 0.f);
    const XMVECTOR Up = XMVectorSet(0.f, 1.f, 0.f, 0.f);

    const auto Axis = [&](VirtualKey Positive, VirtualKey Negative) {
        return static_cast<float>(Input.keyboard.IsDown(Positive)) - static_cast<float>(Input.keyboard.IsDown(Negative));
    };

    XMVECTOR Move = Forward * Axis(VirtualKey::KEY_W, VirtualKey::KEY_S)
                  + Right   * Axis(VirtualKey::KEY_D, VirtualKey::KEY_A)
                  + Up      * Axis(VirtualKey::KEY_E, VirtualKey::KEY_Q);

    if (XMVectorGetX(XMVector3LengthSq(Move)) > 1.f)
        Move = XMVector3Normalize(Move);

    const XMVECTOR KeyboardDisplacement = Move * (Speed * DeltaTime);

    constexpr float WheelMovePerNotch = 0.25f;
    const float WheelNotches = Input.historyLost ? 0.f : static_cast<float>(Input.wheelDeltaY) / static_cast<float>(WHEEL_DELTA);

    const XMVECTOR WheelDisplacement = Forward * (WheelNotches * WheelMovePerNotch);

    XMFLOAT3 Position;
    XMStoreFloat3(&Position, XMLoadFloat3(&Get_Position()) + KeyboardDisplacement + WheelDisplacement);

    return Set_Pose(Position, Yaw, Pitch);
}
