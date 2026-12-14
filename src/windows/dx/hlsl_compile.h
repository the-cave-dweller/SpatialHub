#pragma once
/* hlsl_compile.h — HLSL to bytecode through d3dcompiler_47.dll, loaded at run time (it ships with Windows 10 and later), for
   the in-game effects (fx_common.h) and the D3D9 hook's own copy shaders (d3d9_kit.h). Windows only. */
#include "common.h"

#include <d3dcompiler.h>

#include <string>

namespace dxhook {

using D3DCompileFn = HRESULT(WINAPI *)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO *, ID3DInclude *, LPCSTR, LPCSTR, UINT, UINT, ID3DBlob **,
                                       ID3DBlob **);
inline D3DCompileFn hlslCompiler() {
  static D3DCompileFn fn = [] {
    HMODULE m = LoadLibraryW(L"d3dcompiler_47.dll");
    return m ? (D3DCompileFn)(void *)GetProcAddress(m, "D3DCompile") : nullptr;
  }();
  return fn;
}

/* `code` compiled for `target` (vs_5_0, ps_3_0...); `error` gets the compiler's words. Level 3 first; a shader that does not
   fit that way (shader model 3's instruction count, with loops unrolled) is tried again at level 1 */
inline Com<ID3DBlob> compileHlsl(const std::string &code, const char *entry, const char *target, const char *name, std::string &error) {
  const D3DCompileFn d3dCompile = hlslCompiler();
  if (!d3dCompile) {
    error = "no d3dcompiler_47.dll";
    return {};
  }
  for (const UINT level : {(UINT)D3DCOMPILE_OPTIMIZATION_LEVEL3, (UINT)D3DCOMPILE_OPTIMIZATION_LEVEL1}) {
    Com<ID3DBlob> blob, errors;
    if (SUCCEEDED(d3dCompile(code.data(), code.size(), name, nullptr, nullptr, entry, target, level, 0, blob.put(), errors.put()))) return blob;
    error = errors ? std::string((const char *)errors->GetBufferPointer(), errors->GetBufferSize()).substr(0, 300) : "failed";
  }
  return {};
}

}  // namespace dxhook
