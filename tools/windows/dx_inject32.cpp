/* dx_inject32.cpp — spatialhub-dx-inject32.exe, the 32-bit half of the launcher (src/windows/dx/inject.h): the x64
   spatialhub-dx-launch.exe starts a 32-bit game suspended and runs

     spatialhub-dx-inject32.exe <pid> [spatialhub-dx32.dll]

   which loads the hook into it as a 32-bit process (the 32-bit LoadLibraryW and the DLL's install function) and exits 0, or
   1 with the reason on its standard error. The launcher resumes the game either way. Windows only, built for x86. */
#include "../../src/windows/dx/common.h"
#include "../../src/windows/dx/inject.h"

#include <cstdio>
#include <cwchar>
#include <string>

int wmain(int argc, wchar_t **argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: spatialhub-dx-inject32 PID [spatialhub-dx32.dll]\n");
    return 2;
  }
  const DWORD pid = (DWORD)std::wcstoul(argv[1], nullptr, 10);
  const std::wstring dll = argc > 2 ? std::wstring(argv[2]) : dxinject::besideSelf(L"spatialhub-dx32.dll");
  HANDLE process = OpenProcess(PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION | PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ, FALSE, pid);
  if (!process) {
    std::fprintf(stderr, "could not open the game's process %lu (error %lu)\n", (unsigned long)pid, (unsigned long)GetLastError());
    return 1;
  }
  std::string reason;
  const bool ok = dxinject::injectInto(process, dll, reason);
  CloseHandle(process);
  if (!ok) {
    std::fprintf(stderr, "%s\n", reason.c_str());
    return 1;
  }
  return 0;
}
