#pragma once

#include "EngineCommonHeader/Engine_Default.h"
#include "EngineCommonHeader/Engine_Interface.h"

ENGINE_START

class GameInstance;
class Scene;
struct LightingConstants;

class ENGINE_DLL LightManager final : public Interface::Uncopyable {
    friend class GameInstance;
private:
    explicit LightManager() = default;
    ~LightManager() override;
    
public:
    [[nodiscard("Warning : Check LightManager Initialize Result.")]]
    bool Initialize();
	
    void Update();
    
    void Shutdown();
    
public:
    void Collect(const Scene& ActiveScene, LightingConstants& Out) const;

private:
};

ENGINE_END