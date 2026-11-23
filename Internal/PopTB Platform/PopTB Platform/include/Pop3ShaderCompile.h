#pragma once

// Runtime HLSL compilation through d3dcompiler_NN.dll, resolved directly.
// D3DXCompileShader loads D3DCompiler_43.dll privately, and that DLL exists
// only where the DirectX June 2010 runtime is installed; d3dcompiler_47.dll
// ships with Windows 10 and 11. _43 stays first so machines that already
// compile get byte-identical shader bytecode.

#include <windows.h>
#include <string.h>
#include "Pop3Debug.h"

#ifndef LOAD_LIBRARY_SEARCH_DEFAULT_DIRS
#define LOAD_LIBRARY_SEARCH_DEFAULT_DIRS 0x00001000
#endif

namespace Pop3ShaderCompile
{
    // Same vtable layout as ID3DBlob / ID3DXBuffer.
    struct IBlob : public IUnknown
    {
        virtual LPVOID STDMETHODCALLTYPE GetBufferPointer() = 0;
        virtual SIZE_T STDMETHODCALLTYPE GetBufferSize() = 0;
    };

    typedef HRESULT (WINAPI *CompileFn)(
        LPCVOID pSrcData, SIZE_T SrcDataSize, LPCSTR pSourceName,
        const void* pDefines, void* pInclude,
        LPCSTR pEntrypoint, LPCSTR pTarget,
        UINT Flags1, UINT Flags2,
        IBlob** ppCode, IBlob** ppErrorMsgs);

    inline CompileFn resolve()
    {
        static const wchar_t* const kNames[] =
        {
            L"d3dcompiler_43.dll", L"d3dcompiler_47.dll", L"d3dcompiler_46.dll",
            L"d3dcompiler_45.dll", L"d3dcompiler_44.dll"
        };

        for (const wchar_t* name : kNames)
        {
            HMODULE h = LoadLibraryExW(name, nullptr, LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
            if (!h && GetLastError() == ERROR_INVALID_PARAMETER)
                h = LoadLibraryW(name);

            if (!h)
            {
                Pop3Debug::trace("[shader] %ls not available (error %lu)", name, GetLastError());
                continue;
            }

            CompileFn fn = reinterpret_cast<CompileFn>(GetProcAddress(h, "D3DCompile"));
            if (fn)
            {
                Pop3Debug::trace("[shader] compiling with %ls", name);
                return fn;
            }
            FreeLibrary(h);
        }

        Pop3Debug::trace("[shader] no d3dcompiler DLL could be loaded; shader compilation is unavailable");
        return nullptr;
    }

    // On success *code receives the bytecode; the caller Release()s it. err may
    // be null. Returns ERROR_MOD_NOT_FOUND when no compiler DLL exists.
    inline HRESULT compile(const char* tag, const char* src, const char* entry,
                           const char* profile, IBlob** code, IBlob** err)
    {
        static const CompileFn fn = resolve();

        *code = nullptr;
        if (err)
            *err = nullptr;
        if (!fn)
            return HRESULT_FROM_WIN32(ERROR_MOD_NOT_FOUND);

        IBlob* msgs = nullptr;
        const HRESULT hr = fn(src, strlen(src), tag, nullptr, nullptr,
                              entry, profile, 0, 0, code, &msgs);
        if (FAILED(hr))
        {
            Pop3Debug::trace("[shader] %s %s compile failed hr=0x%08X: %s", tag, profile, (unsigned)hr,
                             msgs ? (const char*)msgs->GetBufferPointer() : "(no message)");
            if (*code)
            {
                (*code)->Release();
                *code = nullptr;
            }
        }
        if (msgs)
        {
            if (err)
                *err = msgs;
            else
                msgs->Release();
        }
        return hr;
    }
}
