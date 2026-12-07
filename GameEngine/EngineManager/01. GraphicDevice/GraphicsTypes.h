#pragma once

#include "Engine_Default.h"
#include "Engine_Debug.h"
#include "Engine_Interface.h"

ENGINE_START

enum class GraphicsQuality : uint8_t { Low, Medium, High, Epic, Cinematic, Count };

struct GraphicsPreset {
    const char* m_Name;     // Graphics Quality
    float m_fRenderScale;   // DrawRatio - 2560x1440 + High = Draw 1920x1080
};

inline constexpr std::array GraphicsPresetLookUp {
    GraphicsPreset{ "Low", 0.50f },
    GraphicsPreset{ "Medium",      0.65f },
    GraphicsPreset{ "High",   0.75f },
    GraphicsPreset{ "Epic",     0.90f },
    GraphicsPreset{ "Cinematic",    1.00f }
};
static_assert(GraphicsPresetLookUp.size() == static_cast<std::size_t>(GraphicsQuality::Count));

struct MaterialDrawParams {
    DirectX::XMFLOAT2 UVScale{1.f, 1.f};
    uint32_t UseBaseColorTexture = 0;
};
static_assert(sizeof(MaterialDrawParams) == 3 * sizeof(uint32_t));

ENGINE_END
