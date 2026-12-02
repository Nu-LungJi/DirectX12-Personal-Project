#pragma once
#include "EngineDebugger.h"
#include "EngineLogger.h"

#include "EngineDiagnostics.h"
#include "LogTypeLookUp.h"

#define DX_CHECK(Expr) ::ENGINE::EngineDebugger::Check_Result((Expr), #Expr, std::source_location::current())

#define DX_TRY(Expr) \
    do { \
        const HRESULT dxTryResult = DX_CHECK(Expr);  \
        if (FAILED(dxTryResult)) return dxTryResult; \
    } while (false)

#if defined(_DEBUG) || defined(_PROFILE)
    #define DX_ASSERT(Expr) \
        do { \
            if (!(Expr)) \
                ::ENGINE::EngineDebugger::Assert_Failure( \
                    #Expr, std::source_location::current()); \
        } while (false)
#else
    #define DX_ASSERT(Expr) ((void)0)
#endif
//////////////////////////////////////////////////// Custom Debugger