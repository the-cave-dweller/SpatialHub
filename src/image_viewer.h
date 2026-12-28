#pragma once
#include <string_view>

// Match application identities, never window titles, document paths or MIME
// associations. A game, movie or browser tab can display a photo too.
namespace imageviewer {
inline bool matches(std::string_view identity) {
  const auto slash = identity.find_last_of("/\\");
  if (slash != identity.npos) identity.remove_prefix(slash + 1);
  if (identity.empty() || identity.size() > 192) return false;
  char folded[192];
  for (size_t i=0; i<identity.size(); ++i) {
    const char c = identity[i];
    folded[i] = c>='A' && c<='Z' ? char(c+'a'-'A') : c;
  }
  std::string_view id(folded, identity.size());
  auto strip = [&](std::string_view suffix) {
    if (id.size() >= suffix.size() && id.substr(id.size()-suffix.size())==suffix) id.remove_suffix(suffix.size());
  };
  strip(".desktop");
  strip(".exe");
  static constexpr std::string_view linuxApps[] = {
    "gwenview","org.kde.gwenview","org.kde.koko","koko","org.kde.showfoto","showfoto",
    "org.gnome.loupe","loupe","org.gnome.eog","eog","org.gnome.gthumb","gthumb","eom","org.mate.eom",
    "org.xfce.ristretto","ristretto","xviewer","org.x.viewer","org.xviewer.xviewer","org.x.pix",
    "org.xviewer.pix","gpicview","lximage-qt","org.lxqt.lximage-qt","viewnior","org.geeqie.geeqie","geeqie",
    "org.nomacs.image-lounge","nomacs","nomacs-qt6","com.interversehq.qview","qview","feh","imv","imv-wayland",
    "imv-x11","nsxiv","sxiv","swayimg","pqiv","photoqt","org.photoqt.photoqt","org.kde.pix",
    "org.gnome.shotwell","shotwell","org.gnome.photos","org.kde.digikam","digikam","qimgv","com.github.weclaw1.viewnior"
  };
  for (auto name : linuxApps) if (name == id) return true;
  static constexpr std::string_view winApps[] = {
    "photos","photosapp","microsoft.photos","microsoft.windows.photos","microsoft.photos.legacy","photoslegacy",
    "microsoft.windows.photos_8wekyb3d8bbwe!app","microsoft.photoslegacy_8wekyb3d8bbwe!app",
    "photoviewer","windowsphotoviewer","wlxphotogallery","i_view32","i_view64","irfanview",
    "xnview","xnviewmp","com.xnview.xnviewmp","imageglass","imageglass.store","fsviewer","jpegview",
    "honeyview","honeyview32","honeyview64","bandiview","picview","quickviewer","visum.photos",
    "pictureflect","picasaphotoviewer","qview","nomacs"
  };
  // Guesthouse exports a single app as guesthouse-<machine>-<program>.
  const bool guest = id.substr(0,11)=="guesthouse-";
  for (auto name : winApps) {
    if (name == id) return true;
    if (guest && id.size()>12+name.size() && id[id.size()-name.size()-1]=='-' &&
        id.substr(id.size()-name.size())==name) return true;
  }
  return false;
}
}  // namespace imageviewer
