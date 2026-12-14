#pragma once
/* common.h — what every piece of the DirectX hook uses (docs/PORT-WINDOWS.md, M5): a COM pointer, the log, swapping a
   method in a COM vtable, a guard that keeps the hook's own calls out of its counting, and the hook's settings, which the
   launcher hands over in the environment (inject.cpp).

   Written from scratch for SpatialHub: no code from ReShade, GITC-Uplift or other hooks. Windows only. */
#ifndef _WIN32
#error "src/windows/dx is the Windows DirectX hook"
#endif

#include <windows.h>
#include <unknwn.h>

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <string>

namespace dxhook {

/* ---- a COM pointer: holds one reference ---- */
template <class T>
class Com {
public:
  Com() = default;
  Com(std::nullptr_t) {}
  explicit Com(T *p, bool addRef) : p_(p) {
    if (p_ && addRef) p_->AddRef();
  }
  Com(const Com &o) : p_(o.p_) {
    if (p_) p_->AddRef();
  }
  Com(Com &&o) noexcept : p_(o.p_) { o.p_ = nullptr; }
  ~Com() { reset(); }
  Com &operator=(const Com &o) {
    if (this != &o) {
      if (o.p_) o.p_->AddRef();
      reset();
      p_ = o.p_;
    }
    return *this;
  }
  Com &operator=(Com &&o) noexcept {
    if (this != &o) {
      reset();
      p_ = o.p_;
      o.p_ = nullptr;
    }
    return *this;
  }
  void reset() {
    if (p_) p_->Release();
    p_ = nullptr;
  }
  T *get() const { return p_; }
  T *operator->() const { return p_; }
  explicit operator bool() const { return p_ != nullptr; }
  /* for the functions that hand out a new reference */
  T **put() {
    reset();
    return &p_;
  }
  void **putVoid() { return (void **)put(); }
  template <class U>
  Com<U> as() const {
    Com<U> u;
    if (p_) p_->QueryInterface(__uuidof(U), u.putVoid());
    return u;
  }

private:
  T *p_ = nullptr;
};

/* ---- the log: %LOCALAPPDATA%\spatialhub\logs\dx-hook-<pid>.log, and the debugger ---- */
void log(const char *fmt, ...);

/* ---- a COM method swapped in its vtable. Every object of the same class shares the vtable, so one swap covers the game's
   objects too. Returns the method that was there (to call on), or null if the page could not be written ---- */
void *swapMethod(void *object, int index, void *replacement);

/* the hook's own calls into the API it hooks (its copies, its effects' draws) are not the game's: they are not counted and
   not intercepted again */
struct OwnCalls {
  OwnCalls() { depth()++; }
  ~OwnCalls() { depth()--; }
  OwnCalls(const OwnCalls &) = delete;
  OwnCalls &operator=(const OwnCalls &) = delete;
  static bool active() { return depth() > 0; }
  static int &depth() {
    static thread_local int d = 0;
    return d;
  }
};

/* ---- the hook's settings (the launcher's environment; inject.cpp) ---- */
struct Settings {
  bool disabled = false;           /* SPATIALHUB_DX=0 */
  bool copies = true;              /* frames and depth to the viewer (SPATIALHUB_DX_COPY=0: only effects) */
  bool effects = false;            /* the effects routed to the game run in it (SPATIALHUB_DX_EFFECTS=game) */
  std::string appid;               /* SPATIALHUB_APPID: the game's settings (effects/<appid>.conf) */
  std::string configDir;           /* SPATIALHUB_CONFIG: %APPDATA%\spatialhub */
  std::string effectsFolder;       /* SPATIALHUB_EFFECTS_FOLDER: the ReShade folder (Shaders\, Textures\) */
  std::string anticheat;           /* what was found in the game's folder: the hook stays out */
};
const Settings &settings();
/* The hook may run in this process: not turned off, no anticheat in the game's folder, and no other copy of the hook here
   (the injected DLL and a proxy dxgi.dll or d3d9.dll left next to the game would each copy every frame). Decided once,
   with the reason in the log; every entry (dxgi_hook.cpp, d3d9_hook.cpp, the proxies) asks first */
bool claimProcess();
/* `module` (the game's executable: null) imports `dll`, directly or delay-loaded. Case does not matter */
bool imports(HMODULE module, const char *dll);
/* `module`'s import of `function` from `dll` (its import address table) pointed at `replacement`: the address it held, or
   null if the module does not import it */
void *hookImport(HMODULE module, const char *dll, const char *function, void *replacement);
/* the file name of the module an address lies in, for the log */
std::string moduleOf(const void *address);
/* UTF-8 <-> UTF-16 */
std::wstring wide(const std::string &s);
std::string narrow(const std::wstring &w);
std::string envVar(const char *name);

}  // namespace dxhook
