#pragma once
/* proxy_thunk.h — an export of a proxy DLL (proxy_dxgi.cpp, proxy_d3d9.cpp) that only jumps on to the system DLL's export of
   the same name. No signature is needed, so undocumented exports pass through untouched.

   A thunk is one indirect jump and the address it goes through, in an executable section of the proxy's own (declared by
   the proxy with `#pragma section(".shthk", read, execute)`), made writable only while DllMain fills it in (MSVC ignores a
   `write` attribute on an executable section):
     x64: FF 25 00000000 <8 bytes>   jmp qword ptr [rip+0], the address right after the instruction;
     x86: FF 25 <&target> <4 bytes>  jmp dword ptr [&target]: x86 has no rip-relative form, so the instruction carries the
                                     absolute address of its own `target`, written at load.
   Until it is filled a thunk leads to the proxy's missingExport (E_NOTIMPL). Windows only. */
#include <windows.h>

#include <cstdint>
#include <string>

namespace dxproxy {

#pragma pack(push, 1)
struct Thunk {
  unsigned char jump[2];   /* FF 25 */
  uint32_t operand;        /* x64: 0 (rip-relative); x86: &target, written by fill() */
  void *target;
};
#pragma pack(pop)

/* the system's function into a thunk (or only the x86 operand, when the system DLL lacks the export) */
inline void fill(Thunk *t, void *target) {
  DWORD old = 0;
  if (!VirtualProtect(t, sizeof(Thunk), PAGE_EXECUTE_READWRITE, &old)) return;
  if (target) t->target = target;
#if defined(_M_IX86)
  t->operand = (uint32_t)(uintptr_t)&t->target;
#endif
  VirtualProtect(t, sizeof(Thunk), old, &old);
  FlushInstructionCache(GetCurrentProcess(), t, sizeof(Thunk));
}

/* the system's copy of a DLL (System32, or SysWOW64 for a 32-bit game through the file system's redirection) */
inline HMODULE systemModule(const wchar_t *name) {
  wchar_t dir[MAX_PATH];
  const UINT n = GetSystemDirectoryW(dir, MAX_PATH);
  if (n == 0 || n >= MAX_PATH) return nullptr;
  std::wstring path(dir, n);
  path += L"\\";
  path += name;
  return LoadLibraryW(path.c_str());
}

}  // namespace dxproxy

#define SH_THUNK_INIT {{0xFF, 0x25}, 0, (void *)&missingExport}
