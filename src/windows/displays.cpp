/* displays.cpp — (Windows, M8) see displays.h. QueryDisplayConfig's active paths give each monitor's source (its GDI name, its
   mode: place, size, refresh) and target (friendly name, device path); the device path opens the monitor's device key, whose
   EDID value is the monitor's own. GetDpiForMonitor gives each one's scale. pantallas::windowsDisplays() turns them into the
   program's Pantalla list. */
#include "windows/displays.h"

#include "pantallas.h"

#include <windows.h>
#include <setupapi.h>
#include <shellscalingapi.h>
#include <initguid.h>
#include <devguid.h>

#include <algorithm>

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "setupapi.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "shcore.lib")

/* GUID_DEVINTERFACE_MONITOR, without ntddvdeo.h */
DEFINE_GUID(kMonitorInterface, 0xe6f07b5f, 0xee97, 0x4a90, 0xb0, 0x76, 0x33, 0xf5, 0x7b, 0xf4, 0xea, 0xa7);

namespace windisplays {

namespace {

std::string narrow(const wchar_t *w) {
  if (!w || !*w) return {};
  const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
  std::string s((size_t)(n > 0 ? n - 1 : 0), '\0');
  if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
  return s;
}

/* the EDID of the monitor whose interface path QueryDisplayConfig named */
std::string edidOf(const wchar_t *devicePath) {
  std::string out;
  if (!devicePath || !*devicePath) return out;
  HDEVINFO set = SetupDiGetClassDevsW(&kMonitorInterface, nullptr, nullptr, DIGCF_DEVICEINTERFACE | DIGCF_PRESENT);
  if (set == INVALID_HANDLE_VALUE) return out;
  SP_DEVICE_INTERFACE_DATA iface{};
  iface.cbSize = sizeof iface;
  if (SetupDiOpenDeviceInterfaceW(set, devicePath, 0, &iface)) {
    SP_DEVINFO_DATA dev{};
    dev.cbSize = sizeof dev;
    if (SetupDiGetDeviceInterfaceDetailW(set, &iface, nullptr, 0, nullptr, &dev) || GetLastError() == ERROR_INSUFFICIENT_BUFFER) {
      HKEY key = SetupDiOpenDevRegKey(set, &dev, DICS_FLAG_GLOBAL, 0, DIREG_DEV, KEY_READ);
      if (key != INVALID_HANDLE_VALUE) {
        BYTE buf[4096];
        DWORD size = sizeof buf, type = 0;
        if (RegQueryValueExW(key, L"EDID", nullptr, &type, buf, &size) == ERROR_SUCCESS && type == REG_BINARY && size >= 128)
          out.assign((const char *)buf, size);
        RegCloseKey(key);
      }
    }
  }
  SetupDiDestroyDeviceInfoList(set);
  return out;
}

}  // namespace

std::vector<Display> list() {
  std::vector<Display> out;
  UINT32 pathCount = 0, modeCount = 0;
  if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &pathCount, &modeCount) != ERROR_SUCCESS) return out;
  std::vector<DISPLAYCONFIG_PATH_INFO> paths(pathCount);
  std::vector<DISPLAYCONFIG_MODE_INFO> modes(modeCount);
  if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &pathCount, paths.data(), &modeCount, modes.data(), nullptr) != ERROR_SUCCESS) return out;
  paths.resize(pathCount);
  for (const DISPLAYCONFIG_PATH_INFO &p : paths) {
    DISPLAYCONFIG_SOURCE_DEVICE_NAME source{};
    source.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
    source.header.size = sizeof source;
    source.header.adapterId = p.sourceInfo.adapterId;
    source.header.id = p.sourceInfo.id;
    if (DisplayConfigGetDeviceInfo(&source.header) != ERROR_SUCCESS) continue;
    DISPLAYCONFIG_TARGET_DEVICE_NAME target{};
    target.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME;
    target.header.size = sizeof target;
    target.header.adapterId = p.targetInfo.adapterId;
    target.header.id = p.targetInfo.id;
    const bool hasTarget = DisplayConfigGetDeviceInfo(&target.header) == ERROR_SUCCESS;
    Display d;
    d.gdiName = narrow(source.viewGdiDeviceName);
    d.connector = d.gdiName.rfind("\\\\.\\", 0) == 0 ? d.gdiName.substr(4) : d.gdiName;
    if (std::any_of(out.begin(), out.end(), [&](const Display &o) { return o.connector == d.connector; })) continue;   /* a clone */
    if (hasTarget) {
      d.name = narrow(target.monitorFriendlyDeviceName);
      d.edid = edidOf(target.monitorDevicePath);
    }
    if (p.sourceInfo.modeInfoIdx < modes.size() && modes[p.sourceInfo.modeInfoIdx].infoType == DISPLAYCONFIG_MODE_INFO_TYPE_SOURCE) {
      const DISPLAYCONFIG_SOURCE_MODE &m = modes[p.sourceInfo.modeInfoIdx].sourceMode;
      d.x = m.position.x, d.y = m.position.y, d.w = (int)m.width, d.h = (int)m.height;
    }
    if (p.targetInfo.refreshRate.Denominator) d.refreshHz = (double)p.targetInfo.refreshRate.Numerator / (double)p.targetInfo.refreshRate.Denominator;
    d.primary = d.x == 0 && d.y == 0;
    POINT centre{d.x + d.w / 2, d.y + d.h / 2};
    if (HMONITOR mon = MonitorFromPoint(centre, MONITOR_DEFAULTTONULL)) {
      UINT dx = 96, dy = 96;
      if (GetDpiForMonitor(mon, MDT_EFFECTIVE_DPI, &dx, &dy) == S_OK) d.dpi = dx;
    }
    out.push_back(std::move(d));
  }
  std::stable_sort(out.begin(), out.end(), [](const Display &a, const Display &b) { return a.primary && !b.primary; });
  return out;
}

}  // namespace windisplays

namespace pantallas {

std::vector<Pantalla> windowsDisplays() {
  std::vector<Pantalla> v;
  for (const windisplays::Display &d : windisplays::list()) {
    Pantalla p = deEdid(d.connector, d.edid);
    if (p.nombre.empty()) p.nombre = d.name;
    if (p.ancho <= 0) p.ancho = d.w, p.alto = d.h;
    v.push_back(std::move(p));
  }
  return v;
}

}  // namespace pantallas
