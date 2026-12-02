#include "ShaderManager.h"
#include <filesystem>
#include "ShaderResource.h"

#include "EngineLogger.h"
#include "EngineDebugger.h"
#include "EngineUtility.h"
#include "Engine_Debug.h"
ENGINE_USE

HRESULT ShaderManager::Initialize() {
    DX_TRY(DxcCreateInstance(CLSID_DxcUtils,IID_PPV_ARGS(m_pDXCUtils.GetAddressOf())));
    DX_TRY(DxcCreateInstance(CLSID_DxcCompiler, IID_PPV_ARGS(m_pDXCCompiler.GetAddressOf())));
    
    return DX_CHECK(m_pDXCUtils->CreateDefaultIncludeHandler(m_pDXCIncludeHandler.GetAddressOf()));
}

HRESULT ShaderManager::Compile_Shader(ShaderResource& Res) const {
    const ShaderDesc& Desc = Res.m_ShaderDesc;
    
    const auto LogShaderFailure = [&Desc](std::wstring_view Operation, HRESULT Result, std::wstring_view Detail = {},
        std::source_location Location = std::source_location::current()) -> HRESULT {
        (void)EngineLogger::Error(LogChannels::Resource,
            std::format(L"{} failed (0x{:08X}) | {} | entry={} | profile={}\n{}",
                Operation, static_cast<uint32_t>(Result),
                Desc.m_sFilePath, Desc.m_sEntryPoint, Desc.m_sTargetProfile, Detail), Location);

        return Result;
    };
    
    ComPtr<IDxcBlobEncoding> EncodingByteCode;
    UINT32 EncodingVersion = DXC_CP_UTF8;
    
    HRESULT Result = m_pDXCUtils->LoadFile(Desc.m_sFilePath.c_str(), &EncodingVersion, EncodingByteCode.GetAddressOf());
    if (FAILED(Result)) return LogShaderFailure(L"DXC LoadFile", Result);
    
    DxcBuffer Buffer = {EncodingByteCode->GetBufferPointer(), EncodingByteCode->GetBufferSize(), EncodingVersion };
    
    const auto parent = std::filesystem::path(Desc.m_sFilePath).parent_path();
    const std::wstring includePath = parent.empty() ? L"." : parent.wstring();
    
    ComPtr<IDxcResult> result;

    LPCWSTR arguments[]{
        Desc.m_sFilePath.c_str(),
        L"-E", Desc.m_sEntryPoint.c_str(),
        L"-T", Desc.m_sTargetProfile.c_str(),
        L"-I", includePath.c_str()
    };
    
    Result = m_pDXCCompiler->Compile(&Buffer, arguments, static_cast<UINT32>(_countof(arguments)),
        m_pDXCIncludeHandler.Get(), IID_PPV_ARGS(result.GetAddressOf()));

    if (FAILED(Result)) return LogShaderFailure(L"DXC Compile", Result);

    HRESULT Status = E_FAIL;
    Result = result->GetStatus(&Status);
    if (FAILED(Result)) return LogShaderFailure(L"DXC GetStatus", Result);

    ComPtr<IDxcBlobUtf8> Errors;
    const HRESULT TextResult = result->GetOutput(DXC_OUT_ERRORS, IID_PPV_ARGS(Errors.GetAddressOf()), nullptr);

    std::wstring Detail;
    if (SUCCEEDED(TextResult) && Errors && Errors->GetStringLength() > 0) {
        Detail = EngineUtility::Convert_WideString(std::string_view{Errors->GetStringPointer(), Errors->GetStringLength()});
    } else if (FAILED(TextResult)) {
        Detail = std::format(L"DXC_OUT_ERRORS unavailable (0x{:08X})", static_cast<uint32_t>(TextResult));
    }

    if (FAILED(Status))
        return LogShaderFailure(L"HLSL compilation", Status, Detail);

    if (!Detail.empty()) {
        (void)EngineLogger::Warning(LogChannels::Resource, std::format(L"{} | entry={} | profile={}\n{}",
                Desc.m_sFilePath, Desc.m_sEntryPoint, Desc.m_sTargetProfile, Detail));
    }

    ComPtr<IDxcBlob> ByteCode;
    Result = result->GetOutput(DXC_OUT_OBJECT, IID_PPV_ARGS(ByteCode.GetAddressOf()), nullptr);

    if (FAILED(Result))
        return LogShaderFailure(L"DXC GetOutput(DXC_OUT_OBJECT)", Result);

    if (!ByteCode)
        return LogShaderFailure(L"DXC GetOutput(DXC_OUT_OBJECT)", E_UNEXPECTED);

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