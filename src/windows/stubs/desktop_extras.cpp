/* desktop_extras.cpp — (Windows, M8 of docs/PORT-WINDOWS.md) the desktop features that are Plasma's on Linux, answering «not here» on
   Windows: video wallpapers (wallpaper.h), the screen savers and KDE's idle times (screensavers.h), the lock screen (lockscreen.h) and
   the on-screen keyboard's link to KWin's input method (teclado.h). The hub greys them out or leaves them out, as it does on a Linux
   desktop without KDE («Fuera de KDE, sin fondos ni vista»). Each part is replaced by a real file when Windows gets it. */
#include "lockscreen.h"
#include "screensavers.h"
#include "teclado.h"
#include "wallpaper.h"

#include "pantallas.h"

namespace wallpaper {
Activity::~Activity() = default;
void Activity::set(bool) {}
bool possible() { return false; }
void refreshInstalledPackage() {}
bool canPlay() { return false; }
bool canDownload() { return false; }
DisplayKeys keysFor(const std::string &connector, const std::vector<pantallas::Pantalla> &displays) {
  DisplayKeys k;
  k.exact = pantallas::keyOf(connector, displays);
  k.alias = connector;
  return k;
}
struct DisplayWatch::Impl {
  std::string connector;
};
DisplayWatch::DisplayWatch(const std::string &connector, const std::string &) : impl(new Impl{connector}) {}
DisplayWatch::~DisplayWatch() = default;
bool DisplayWatch::update(DisplayKeys &) const { return false; }
Choice of(const std::string &) { return {}; }
Choice of(const DisplayKeys &) { return {}; }
bool choose(const std::string &, const DisplayKeys &, Choice, std::string *err) {
  if (err) *err = "video wallpapers are Plasma's";
  return false;
}
void depth(const std::string &, bool, bool) {}
std::string keptFile() { return {}; }
std::string folder() { return {}; }
std::vector<std::string> videos() { return {}; }
bool openFolder() { return false; }
std::string copied() { return {}; }
bool download(const std::string &, std::string *err) {
  if (err) *err = "video wallpapers are Plasma's";
  return false;
}
Progress downloading() { return {}; }
std::string systemPicture(const std::string &, const DisplayKeys &) { return {}; }
void forgetXScreenSaver() {}
void restoreAll() {}
void showAll(bool) {}
}  // namespace wallpaper

namespace screensavers {
std::map<std::string, Choice> savedChoices() { return {}; }
Choice of(const std::string &) { return {}; }
bool choose(const std::string &, const Choice &, std::string *err) {
  if (err) *err = "the screen savers are Plasma's";
  return false;
}
KdeIdle kdeIdle() { return {}; }
bool syncKdeIdle(int, std::string *err) {
  if (err) *err = "no KDE on Windows";
  return false;
}
bool setKdeIdle(const std::string &, int, int, std::string *err) {
  if (err) *err = "no KDE on Windows";
  return false;
}
void giveKdeIdleBack() {}
std::string keptFile() { return {}; }
bool here(const std::string &) { return false; }
bool drawing(const std::string &, std::vector<uint32_t> &, std::string *err) {
  if (err) *err = "the screen savers are Plasma's";
  return false;
}
std::string solids(const std::string &) { return {}; }
bool canFetch() { return false; }
bool fetch(const std::string &, std::string *err) {
  if (err) *err = "the screen savers are Plasma's";
  return false;
}
std::string fetching() { return {}; }
std::string failed() { return {}; }
bool remove(const std::string &) { return false; }
void lookForNew() {}
bool changed(const std::string &) { return false; }
bool stale(const std::string &) { return false; }
void keepUpToDate() {}
bool refreshNow() { return true; }
std::string base() { return {}; }
}  // namespace screensavers

namespace lockscreen {
bool available() { return false; }
bool supportsScreensaver(std::string_view) { return false; }
Settings read() { return {}; }
bool apply(const Settings &, std::string *error) {
  if (error) *error = "the lock screen is Plasma's";
  return false;
}
bool restore(std::string *) { return true; }
}  // namespace lockscreen

/* the on-screen keyboard is KWin's input method on Linux; Windows has its own touch keyboard */
KeyboardLink::~KeyboardLink() = default;
void KeyboardLink::drop() {}
void KeyboardLink::send(const std::string &) {}
void KeyboardLink::step(double) {}
void KeyboardLink::lead(bool) {}
void KeyboardLink::showIfLead() {}
void KeyboardLink::pad(const char *, char) {}
