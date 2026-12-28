// Standalone classifier regression test. No compositor or application is needed.
#include "image_viewer.h"
#include <cstdio>
#include <string>
int main() {
  const char *positive[] = {
    "org.kde.gwenview.desktop", "org.gnome.Loupe", "eog", "org.xfce.ristretto", "/usr/bin/gwenview",
    "nomacs", "feh", "gThumb", "imv-wayland", "org.kde.showfoto", "NSXIV", "org.gnome.Shotwell",
    "Photos.exe", "Microsoft.Windows.Photos_8wekyb3d8bbwe!App", "PhotoViewer", "i_view32.exe",
    R"(C:\Program Files\IrfanView\i_view64.EXE)", "XnViewMP.exe", "ImageGlass.exe", "FSViewer.exe",
    "guesthouse-game-vm-Honeyview.exe", "JPEGView.exe", "qview.desktop"
  };
  const char *negative[] = {
    "", "steam", "steam_app_123", "gwenviewer", "Photoshop.exe", "setup-i_view64.exe", "photo-mode.exe",
    "vacation.jpg", "org.mozilla.firefox", "vlc.exe", "mpv", "chrome.exe", "explorer.exe", "dllhost.exe",
    "ApplicationFrameHost.exe", "rundll32", "guesthouse-games-Sonic", "Photos - Adventure", "eog2"
  };
  for (auto name : positive) if (!imageviewer::matches(name)) { std::puts(name); return 1; }
  for (auto name : negative) if (imageviewer::matches(name)) { std::puts(name); return 2; }
  if (imageviewer::matches(std::string(400,'x'))) return 3;
  std::puts("Image viewer identities passed");
}
