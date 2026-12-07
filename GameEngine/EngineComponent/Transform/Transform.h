#pragma once
#include "Engine_Default.h"
#include "Engine_Interface.h"

ENGINE_START
class ENGINE_DLL Transform final : public Interface::EngineComponent {
public:
    [[nodiscard("")]]const DirectX::XMFLOAT3& Get_Position() const { return m_Position;  }
    [[nodiscard("")]]const DirectX::XMFLOAT4& Get_Rotation() const { return m_Rotation;  }
    [[nodiscard("")]]const DirectX::XMFLOAT3& Get_Scale()    const { return m_Scale;     }
    
public:
    void Set_Position(const DirectX::XMVECTOR& Pos) noexcept { XMStoreFloat3(&m_Position, Pos); }
    void Set_Rotation(const DirectX::XMVECTOR& Rot) noexcept { XMStoreFloat4(&m_Rotation, Rot); }
    void Set_Scale(const DirectX::XMVECTOR& Sca)    noexcept { XMStoreFloat3(&m_Scale, Sca); }
    
    void Set_Position(const DirectX::XMFLOAT3& Pos) noexcept { m_Position   = Pos; }
    void Set_Rotation(const DirectX::XMFLOAT4& Rot) noexcept { m_Rotation   = Rot; }
    void Set_Scale(const DirectX::XMFLOAT3& Sca)    noexcept { m_Scale      = Sca; }
    
    void Set_Position(const float& X, const float& Y, const float& Z) noexcept { m_Position   = { X, Y, Z }; }
    void Set_Rotation(const float& X, const float& Y, const float& Z, const float& W) noexcept { m_Rotation   = { X, Y, Z, W }; }
    void Set_Scale(const float& X, const float& Y, const float& Z)    noexcept { m_Scale      = { X, Y, Z }; }
    
public:
    void Set_RotationRadian(const DirectX::XMVECTOR& Rot) noexcept {
        XMStoreFloat4(&m_Rotation, XMQuaternionRotationRollPitchYawFromVector(Rot));
    }
    
    void Set_RotationRadian(const DirectX::XMFLOAT4& Rot) noexcept {
        XMStoreFloat4(&m_Rotation, XMQuaternionRotationRollPitchYaw(Rot.x, Rot.y, Rot.z));
    }
    
    void Set_RotationRadian(const DirectX::XMFLOAT3& Rot) noexcept {
        XMStoreFloat4(&m_Rotation, XMQuaternionRotationRollPitchYaw(Rot.x, Rot.y, Rot.z));
    }
    
    void Set_RotationRadian(const float& Roll, const float& Pitch, const float& Yaw) noexcept {
        XMStoreFloat4(&m_Rotation, XMQuaternionRotationRollPitchYaw(Pitch, Roll, Yaw));
    }
    
public:
    void Set_RotationDegree(const DirectX::XMVECTOR& Rot) noexcept {
        XMFLOAT3 RadVec; 
        XMStoreFloat3(&RadVec, Rot);
        
        XMStoreFloat4(&m_Rotation, XMQuaternionRotationRollPitchYaw(XMConvertToRadians(RadVec.x), XMConvertToRadians(RadVec.y), XMConvertToRadians(RadVec.z)));
    }
    
    void Set_RotationDegree(const DirectX::XMFLOAT3& Rot) noexcept {
        XMStoreFloat4(&m_Rotation, XMQuaternionRotationRollPitchYaw(XMConvertToRadians(Rot.x), XMConvertToRadians(Rot.y), XMConvertToRadians(Rot.z)));
    }
    
    void Set_RotationDegree(const float& Roll, const float& Pitch, const float& Yaw) noexcept {
        XMStoreFloat4(&m_Rotation, XMQuaternionRotationRollPitchYaw(XMConvertToRadians(Pitch), XMConvertToRadians(Roll), XMConvertToRadians(Yaw)));
    }
    
public:

    
public:
    const DirectX::XMMATRIX Get_WorldMatrix() const noexcept {
        return XMMatrixScalingFromVector(XMLoadFloat3(&m_Scale)) *
                XMMatrixRotationQuaternion(XMLoadFloat4(&m_Rotation)) * 
                XMMatrixTranslationFromVector(XMLoadFloat3(&m_Position));
    }
    
private:
    DirectX::XMFLOAT3 m_Position{0.f, 0.f, 0.f};
    DirectX::XMFLOAT4 m_Rotation{0.f, 0.f, 0.f, 1.f};
    DirectX::XMFLOAT3 m_Scale{1.f, 1.f, 1.f};
};
ENGINE_END