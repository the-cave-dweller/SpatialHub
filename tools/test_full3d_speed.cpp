// Standalone: g++ -std=c++17 -Isrc tools/test_full3d_speed.cpp src/linux/full3d_kde.cpp -o /tmp/test-full3d-speed
// Run without HAVE_SDBUS. Use KDE's real tools with a temporary, private home.
#include "full3d_kde.h"
#include "linux/kde_config.h"
#include <filesystem>
#include <stdexcept>
#include <cstdlib>
#include <cstdio>
#include <unistd.h>

static std::string root;
std::string rutaConfigOdyssey(const char *key) {return root+"/config/odysseyvk/"+key;}
std::string rutaEstadoOdyssey(const char *key) {return root+"/state/odysseyvk/"+key;}
bool fileExists(const std::string &p) {return std::filesystem::exists(p);}

int main() {
  char directory[]="/tmp/spatialhub-kwin-test-XXXXXX";
  if(!mkdtemp(directory)) return 1;
  root=directory;
  const auto set=[](const char *key,const std::string &value){if(setenv(key,value.c_str(),1)) throw std::runtime_error(key);};
  set("HOME",root);
  set("XDG_CONFIG_HOME",root+"/config");
  set("XDG_CONFIG_DIRS",root+"/config-system");
  set("XDG_STATE_HOME",root+"/state");
  set("DBUS_SESSION_BUS_ADDRESS","disabled:");
  std::filesystem::create_directories(root+"/config");
  const auto check=[](bool ok){if(!ok)throw std::runtime_error("KDE animation preference mismatch");};
  const auto factor=[&](const std::string &want) {
    std::string v;
    check(kdeconfig::read("kdeglobals",{"KDE"},"AnimationDurationFactor",v) && v==want);
  };
  const auto edit=[&](const char *v){check(kdeconfig::write("kdeglobals",{"KDE"},"AnimationDurationFactor",v));};
  factor("");
  full3dkde::apply(); factor("0.5");
  full3dkde::restore(); factor("");
  edit("0.25");
  full3dkde::apply(); factor("0.5");
  full3dkde::apply(); factor("0.5");
  full3dkde::restore(); factor("0.25");
  full3dkde::apply(); edit("0.75");
  full3dkde::restore(); factor("0.25");
  full3dkde::apply(); factor("0.75");
  edit("0.5");
  full3dkde::restore(); factor("0.25");
  full3dkde::apply(); factor("0.5");
  full3dkde::restore(); factor("0.25");
  check(!fileExists(rutaEstadoOdyssey("full3d-kde")));
  std::filesystem::remove_all(root);
  std::puts("OK: default 0.5, absent key, restore 0.25, re-entry, speed changes in Full 3D and return to 0.5");
}
