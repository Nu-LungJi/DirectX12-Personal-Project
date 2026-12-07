#pragma once
#include "Camera.h"
#include "GameController.h"

class DynamicCamera final : public ENGINE::Camera {
public:
    HRESULT Update(const ENGINE::InputSnapshot& Input, float DeltaTime);
    
public:
    void Set_Window(HWND Window) noexcept { m_hWindow = Window; }
    void Unlock_Cursor() noexcept;
    
private:
    bool Lock_CursorToCenter() noexcept;

private:
    HWND m_hWindow = nullptr;
    bool m_bCursorLocked = false;
    RECT m_CursorBounds{};
    
    int m_CursorHideCalls = 0;
};
