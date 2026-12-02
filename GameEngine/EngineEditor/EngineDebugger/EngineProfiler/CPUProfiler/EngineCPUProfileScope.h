#pragma once
#include "Engine_Default.h"
#include "EngineCPUProfileTypes.h"

ENGINE_START
// only used local object for profiling single work. so it have to validate in function scope
class ENGINE_DLL EngineCPUProfileScope final {
    using codeplace = std::source_location;
public:
    explicit EngineCPUProfileScope(std::string_view Name, codeplace Location = codeplace::current());
    ~EngineCPUProfileScope() noexcept;
    
public: // Uncopyable or Movable
    EngineCPUProfileScope(const EngineCPUProfileScope&) = delete;
    EngineCPUProfileScope& operator=(const EngineCPUProfileScope&) = delete;

    EngineCPUProfileScope(EngineCPUProfileScope&&) = delete;
    EngineCPUProfileScope& operator=(EngineCPUProfileScope&&) = delete;
    
private:
    CPUProfileScopeHandle m_Handle;
};
ENGINE_END

// Generate a unique local variable name.
#define CPU_PROFILE_CONCAT_IMPL(A, B) A##B
#define CPU_PROFILE_CONCAT(A, B) CPU_PROFILE_CONCAT_IMPL(A, B)

// Measure the lifetime of the current C++ scope.
#define CPU_PROFILE_SCOPE(Name) \
    ::ENGINE::EngineCPUProfileScope CPU_PROFILE_CONCAT(_cpuProfileScope_, __COUNTER__){ \
        Name, std::source_location::current() \
    }