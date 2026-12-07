#include "ShaderManager.h"
#include <filesystem>
#include "ShaderResource.h"

#include "EngineLogger.h"
#include "EngineDebugger.h"
#include "EngineUtility.h"
#include "Engine_Debug.h"
ENGINE_USE

namespace {
    HRESULT Read_ShaderSource(const std::filesystem::path& Path, std::string& Source) {
        std::ifstream File(Path, std::ios::binary | std::ios::ate);
        if (!File) return HRESULT_FROM_WIN32(ERROR_OPEN_FAILED);

        const std::streamoff Size = File.tellg();
        if (Size <= 0) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);

        Source.resize(static_cast<std::size_t>(Size));
        if (!File.seekg(0, std::ios::beg) || !File.read(Source.data(), static_cast<std::streamsize>(Size))) {
            return HRESULT_FROM_WIN32(ERROR_READ_FAULT);
        }

        return S_OK;
    }

    std::wstring Read_DXCDiagnostics(IDxcResult& Compilation) {
        ComPtr<IDxcBlobUtf8> Errors;
        const HRESULT Result = Compilation.GetOutput(DXC_OUT_ERRORS, IID_PPV_ARGS(Errors.GetAddressOf()), nullptr);

        if (FAILED(Result)) {
            return std::format(L"DXC_OUT_ERRORS unavailable (0x{:08X})", static_cast<uint32_t>(Result));
        }

        if (!Errors || Errors->GetStringLength() == 0) return {};

        return EngineUtility::Convert_WideString(std::string_view{Errors->GetStringPointer(), Errors->GetStringLength()});
    }
}

HRESULT ShaderManager::Initialize() {
    DX_TRY(DxcCreateInstance(CLSID_DxcUtils,IID_PPV_ARGS(m_pDXCUtils.GetAddressOf())));
    DX_TRY(DxcCreateInstance(CLSID_DxcCompiler, IID_PPV_ARGS(m_pDXCCompiler.GetAddressOf())));
    
    return DX_CHECK(m_pDXCUtils->CreateDefaultIncludeHandler(m_pDXCIncludeHandler.GetAddressOf()));
}

HRESULT ShaderManager::Compile_Shader(ShaderResource& Res) const {
    const ShaderDesc& Desc = Res.m_ShaderDesc;
    
    const auto LogFailure = [&Desc](std::wstring_view Operation, HRESULT Result, std::wstring_view Detail = {},
        std::source_location Location = std::source_location::current()) {
        (void)EngineLogger::Error(LogChannels::Resource,
            std::format(L"{} failed (0x{:08X}) | {} | entry={} | profile={}\n{}",
                        Operation, static_cast<uint32_t>(Result), Desc.m_sFilePath,
                        Desc.m_sEntryPoint, Desc.m_sTargetProfile, Detail), Location);
        return Result;
    };
    
    const std::filesystem::path SourcePath(Desc.m_sFilePath);
    std::string Source;
    HRESULT Result = Read_ShaderSource(SourcePath, Source);
    
    if (FAILED(Result)) return LogFailure(L"Read shader source", Result);
    
    const DxcBuffer Buffer{Source.data(), Source.size(), DXC_CP_UTF8};
    const auto Parent = SourcePath.parent_path();
    const std::wstring IncludePath = Parent.empty() ? L"." : Parent.wstring();

    LPCWSTR Arguments[] = {
        Desc.m_sFilePath.c_str(),
        L"-E", Desc.m_sEntryPoint.c_str(),
        L"-T", Desc.m_sTargetProfile.c_str(),
        L"-I", IncludePath.c_str()
    };
    
    ComPtr<IDxcResult> Compilation;
    Result = m_pDXCCompiler->Compile(
        &Buffer, Arguments, static_cast<UINT32>(_countof(Arguments)),
        m_pDXCIncludeHandler.Get(), IID_PPV_ARGS(Compilation.GetAddressOf()));
    if (FAILED(Result))
        return LogFailure(L"DXC Compile", Result);

    HRESULT Status = E_FAIL;
    Result = Compilation->GetStatus(&Status);
    if (FAILED(Result))
        return LogFailure(L"DXC GetStatus", Result);

    const std::wstring Detail = Read_DXCDiagnostics(*Compilation.Get());
    if (FAILED(Status))
        return LogFailure(L"HLSL compilation", Status, Detail);

    if (!Detail.empty()) {
        (void)EngineLogger::Warning(LogChannels::Resource,std::format(L"{} | entry={} | profile={}\n{}",
                        Desc.m_sFilePath, Desc.m_sEntryPoint, Desc.m_sTargetProfile, Detail));
    }

    ComPtr<IDxcBlob> ByteCode;
    Result = Compilation->GetOutput(
        DXC_OUT_OBJECT, IID_PPV_ARGS(ByteCode.GetAddressOf()), nullptr);
    if (FAILED(Result))
        return LogFailure(L"DXC GetOutput(DXC_OUT_OBJECT)", Result);
    if (!ByteCode)
        return LogFailure(L"DXC GetOutput(DXC_OUT_OBJECT)", E_UNEXPECTED);

    Res.m_pByteCode = std::move(ByteCode);
    
    return S_OK;
}

void ShaderManager::Update() {
#ifdef _DEBUG
    const auto now = std::chrono::steady_clock::now();
    if (now - m_lastShaderCheck < m_CheckInterval) return; // if Lower than 3s, it is not monitored.

    m_lastShaderCheck = now;
    
    for (auto& watched : m_MonitoredShader) {
        std::error_code Error;
        const auto CurWriteTime = std::filesystem::last_write_time(watched.Shader->Get_ShaderDesc().m_sFilePath, Error);
        if (Error || CurWriteTime == watched.LastWriteTime) continue;

        watched.LastWriteTime = CurWriteTime;

        const HRESULT Result = Compile_Shader(*watched.Shader);
        OutputDebugStringA(FAILED(Result) ? "Log : Shader Reload Failed.\n" : "Log : Shader Recompiled.\n");
    }
#endif
}

#ifdef _DEBUG
void  ShaderManager::Monitor_ShaderChanges(ShaderResource* Res) {
    if (nullptr == Res) return;
    
    for (const auto& Shader : m_MonitoredShader) 
        if (Shader.Shader == Res) return ;
    
    std::error_code error;
    const auto CurrentChangeTime = std::filesystem::last_write_time(Res->Get_ShaderDesc().m_sFilePath, error);

    m_MonitoredShader.emplace_back(WatchedShader{Res, error ? std::filesystem::file_time_type::min() : CurrentChangeTime });
}
#endif