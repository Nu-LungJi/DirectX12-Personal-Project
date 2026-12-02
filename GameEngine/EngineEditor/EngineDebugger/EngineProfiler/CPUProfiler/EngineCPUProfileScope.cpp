#include "EngineCPUProfileScope.h"
#include "EngineCPUProfiler.h"
ENGINE_USE

EngineCPUProfileScope::EngineCPUProfileScope(std::string_view Name, codeplace Location) 
    : m_Handle(EngineCPUProfiler::GetInstance().Begin_Scope(Name, Location)) {}

EngineCPUProfileScope::~EngineCPUProfileScope() noexcept {
    if (m_Handle.Is_Valid()) EngineCPUProfiler::GetInstance().End_Scope(m_Handle);
}
