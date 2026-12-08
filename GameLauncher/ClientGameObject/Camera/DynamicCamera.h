#pragma once
#include "Camera.h"
#include "GameController.h"

class DynamicCamera final : public ENGINE::Camera {
public:
    HRESULT Update(const ENGINE::InputSnapshot& Input, float DeltaTime);
    
public:
    void Set_Window(HWND Window) noexcept { m_hWindow = Window; }
    void Unlock_Cursor() noexcept;
    
    HRESULT Focus_On(const DirectX::XMFLOAT3& Target, float Distance);
    
private:
    bool Lock_CursorToCenter() noexcept;

    float Update_MoveSpeed(const ENGINE::InputSnapshot& Input) noexcept;
    
private:
    HWND m_hWindow = nullptr;
    bool m_bCursorLocked = false;
    RECT m_CursorBounds{};
    
    int m_CursorHideCalls = 0;
    
    float m_fMoveSpeed = 5.f;
};
