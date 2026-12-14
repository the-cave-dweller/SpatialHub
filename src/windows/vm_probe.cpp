/* vm_probe.cpp — (Windows, M8 of docs/PORT-WINDOWS.md) what src/vm_role.h decides from: the processor's hypervisor leaves,
   the firmware's strings in the registry, Guesthouse's guest agent and the display adapters. Read once per call; nothing is
   opened that needs rights (the registry's HKLM keys read here are readable by every user). */
#include "vm_role.h"

#include <windows.h>
#include <intrin.h>

#include <cstdlib>
#include <cstring>
#include <string>

#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "user32.lib")

namespace vmrole {

namespace {

std::string narrow(const std::wstring &w) {
  if (w.empty()) return {};
  const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
  std::string s((size_t)(n > 0 ? n : 0), '\0');
  if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
  return s;
}

std::string registryText(HKEY root, const wchar_t *key, const wchar_t *value) {
  wchar_t buf[512];
  DWORD bytes = (DWORD)sizeof buf;
  if (RegGetValueW(root, key, value, RRF_RT_REG_SZ, nullptr, buf, &bytes) != ERROR_SUCCESS || bytes < sizeof(wchar_t)) return {};
  return narrow(std::wstring(buf, bytes / sizeof(wchar_t) - 1));
}

bool registryKey(HKEY root, const wchar_t *key) {
  HKEY h = nullptr;
  if (RegOpenKeyExW(root, key, 0, KEY_READ, &h) != ERROR_SUCCESS) return false;
  RegCloseKey(h);
  return true;
}

std::string vendorOf(unsigned leaf) {
  int r[4] = {0, 0, 0, 0};
  __cpuid(r, (int)leaf);
  char v[13] = {0};
  std::memcpy(v, &r[1], 4), std::memcpy(v + 4, &r[2], 4), std::memcpy(v + 8, &r[3], 4);
  for (char &c : v)
    if (c && (c < 0x20 || c > 0x7e)) c = '?';
  return v;
}

}  // namespace

Probes probeThisMachine() {
  Probes p;
  int r[4] = {0, 0, 0, 0};
  __cpuid(r, 1);
  p.hypervisorPresent = (r[2] >> 31) & 1;
  if (p.hypervisorPresent) {
    p.hypervisorVendor = vendorOf(0x40000000u);
    /* KVM with Hyper-V's enlightenments answers «Microsoft Hv» first and its own name 0x100 further on */
    int top[4] = {0, 0, 0, 0};
    __cpuid(top, 0x40000000);
    if ((unsigned)top[0] >= 0x40000100u || p.hypervisorVendor == "Microsoft Hv") p.hypervisorVendor2 = vendorOf(0x40000100u);
  }
  const wchar_t *bios = L"HARDWARE\\DESCRIPTION\\System\\BIOS";
  p.biosManufacturer = registryText(HKEY_LOCAL_MACHINE, bios, L"SystemManufacturer");
  p.biosProduct = registryText(HKEY_LOCAL_MACHINE, bios, L"SystemProductName");
  p.guesthouseAgent = registryKey(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Services\\GuesthouseAgent") ||
                      registryKey(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Guesthouse");
  DISPLAY_DEVICEW dd{};
  dd.cb = sizeof dd;
  for (DWORD i = 0; EnumDisplayDevicesW(nullptr, i, &dd, 0); i++, dd = DISPLAY_DEVICEW{}, dd.cb = sizeof dd) {
    if (!(dd.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP)) continue;
    p.displays++;
    const std::string what = narrow(dd.DeviceString);
    for (const char *k : {"Indirect", "RDPUDD", "Remote Display", "IddCx", "Basic Display"})
      if (what.find(k) != std::string::npos) {
        p.indirectDisplays++;
        break;
      }
  }
  return p;
}

Decision here(const std::string &conf) {
  wchar_t env[64];
  const DWORD n = GetEnvironmentVariableW(L"SPATIALHUB_ROLE", env, (DWORD)(sizeof env / sizeof env[0]));
  const std::string fromEnv = n > 0 && n < sizeof env / sizeof env[0] ? narrow(std::wstring(env, n)) : std::string();
  return decide(fromEnv, conf, probeThisMachine());
}

}  // namespace vmrole
