#pragma once
#pragma warning(disable : 4251)

#include <d3d12.h>
#include <d3dx12.h>
#include <dxgi1_6.h>
#include <dxgicommon.h>
#include <d3d12sdklayers.h>
#include <d3dx12_check_feature_support.h>
#include <wrl.h>

#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "dxgi.lib")

#include <DirectXMath.h>
#include <DirectXColors.h>
#include <DirectXCollision.h>

#include <algorithm>
#include <cmath>
#include <mutex>
#include <memory>
#include <utility>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <Windows.h>
#include <source_location>
#include <d3dcompiler.h>
#include <iomanip>
#include <sstream>
#include <array>
#include <span>
#include <numeric>
#include <functional>

using Microsoft::WRL::ComPtr;
using namespace DirectX;

#define DIRECTINPUT_VERSION	0x0800
#include <dinput.h>

#ifdef _DEBUG
    #define _CRTDBG_MAP_ALLOC
    #include <stdlib.h>
    #include <crtdbg.h>
    
    #ifndef DBG_NEW 
        #define DBG_NEW new ( _NORMAL_BLOCK , __FILE__ , __LINE__ ) 
        #define new DBG_NEW 
    #endif
#endif

#ifdef _DEBUG
#pragma push_macro("new")
#undef new
#endif

#include <IMGUI/imgui.h>
#include <IMGUI/imgui_impl_dx12.h>
#include <IMGUI/imgui_impl_win32.h>

#include <IMGUIZMO/ImGuizmo.h>

#include <PlotEditor/implot.h>
#include <NodeEditor/imgui_node_editor.h>

#ifdef _DEBUG
#pragma pop_macro("new")
#endif
//////////////////////////////////////////////////// CRT Memory Leakage Detection

#ifdef	ENGINE_EXPORTS
#define ENGINE_DLL		__declspec(dllexport)
#else
#define ENGINE_DLL		__declspec(dllimport)
#endif
//////////////////////////////////////////////////// DLL Import

#define			ENGINE_START	namespace ENGINE {
#define			ENGINE_END		}
#define			ENGINE_USE	    using namespace ENGINE;

//////////////////////////////////////////////////// namespace Wrapper

#define DX_CHECK(Logger, Expr) EngineDebugger::Check_Result((Logger), (Expr), #Expr, std::source_location::current())

#define DX_TRY(Logger, Expr) \
    do { \
        const HRESULT TryResult = DX_CHECK(Logger, Expr); \
        if (FAILED(TryResult)) return TryResult; \
    } while (false)

#ifdef _DEBUG
#define DX_ASSERT(Logger, Expr) \
        do { \
            if (!(Expr)) EngineDebugger::Assert_Failure((Logger), #Expr, std::source_location::current()); \
        } while (false)
#else
    #define DX_ASSERT(Logger, Expr) ((void)0)
#endif
//////////////////////////////////////////////////// Custom Debugger

