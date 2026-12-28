/* test_plugin_catalog.cpp — src/plugin_catalog.h in folders of its own (never the user's): manifests, discovery order,
   the neural plugin's manifest as it ships, requirements, the user's choices and the catalogue's states and removals.
   g++ -std=c++17 -O1 -Isrc tools/test_plugin_catalog.cpp -o /tmp/test_plugin_catalog && /tmp/test_plugin_catalog */
#include "plugin_catalog.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>

static int failures = 0;
#define CHECK(c)                                                    \
  do {                                                              \
    if (!(c)) std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c), failures++; \
  } while (0)

static void write(const std::string &path, const std::string &text) {
  std::filesystem::create_directories(std::filesystem::path(path).parent_path());
  std::ofstream(path) << text;
}

int main() {
  setenv("ODYSSEYVK_NEURAL_FORGE_POLL", "0", 1);
  char tmpl[] = "/tmp/plugin-catalog-XXXXXX";
  const std::string root = ::mkdtemp(tmpl);
  ::setenv("HOME", (root + "/home").c_str(), 1);
  ::setenv("XDG_DATA_HOME", (root + "/data").c_str(), 1);
  ::setenv("XDG_CONFIG_HOME", (root + "/config").c_str(), 1);
  ::setenv("XDG_STATE_HOME", (root + "/state").c_str(), 1);
  ::setenv("XDG_CONFIG_DIRS", (root + "/etc").c_str(), 1);
  ::setenv("XDG_DATA_DIRS", (root + "/share").c_str(), 1);
  ::setenv("PATH", (root + "/bin").c_str(), 1);
  ::setenv("SPATIALHUB_PLUGIN_PATH", (root + "/system").c_str(), 1);   /* stands for /usr/lib/spatialhub/plugins */

  /* the manifest */
  {
    const plugins::Manifest m = plugins::parseManifest(
        "id = backgrounds\nabi = 1\nversion = 1.0.0 # ours\nname = Fondos\ncategory = backgrounds\ndisplay = any\n"
        "requires = desktop:kde session:wayland\npanel = panel.so\nservice = bin/service\nservice_when = desktop\n"
        "command = screensaver wallpaper\nfuture_key = x\n[other]\nid = nope\n");
    CHECK(m.id == "backgrounds" && m.abi == 1 && m.version == "1.0.0" && m.name == "Fondos");
    CHECK(m.requires_.size() == 2 && m.requires_[1] == "session:wayland");
    CHECK(m.commands.size() == 2 && m.commands[0] == "screensaver");
    CHECK(m.other.at("future_key") == "x");
    CHECK(m.stage.empty());
    CHECK(!plugins::insideFolder("../x.so") && !plugins::insideFolder("/usr/lib/x.so") && plugins::insideFolder("bin/service"));
  }
  /* the neural plugin's manifest as 0.3.1 ships it: no name nor category, a viewer module without a stage, abi 1 */
  const std::string neural = "id = neural\nabi = 1\nversion = 0.3.1\nlayer = layer.so\nviewer = viewer.so\nrequires = layer\n";
  {
    const plugins::Manifest m = plugins::parseManifest(neural);
    CHECK(m.abi == SHP_ABI_VERSION && m.layer == "layer.so" && m.viewer == "viewer.so" && m.stage == "frame");
  }

  /* discovery: the system's neural, the user's backgrounds, a user copy of a system plugin hides it, a folder whose
     manifest names another id is not a plugin */
  write(root + "/system/neural/plugin.conf", neural);
  write(root + "/system/backgrounds/plugin.conf", "id = backgrounds\nabi = 1\nversion = 0.9\n");
  write(root + "/data/spatialhub/plugins/backgrounds/plugin.conf", "id = backgrounds\nabi = 1\nversion = 1.0\nrequires = desktop:kde\n");
  write(root + "/data/spatialhub/plugins/wrong/plugin.conf", "id = other\nabi = 1\n");
  write(root + "/data/spatialhub/plugins/future/plugin.conf", "id = future\nabi = 2\nname = Futuro\ncategory = tools\n");
  /* SPATIALHUB_PLUGIN_PATH is first: drop it for the order test, then put it back */
  ::unsetenv("SPATIALHUB_PLUGIN_PATH");
  {
    const auto inst = plugins::installed();
    CHECK(plugins::find(inst, "neural") == nullptr);   /* only in the stand-in system folder */
    const plugins::Installed *b = plugins::find(inst, "backgrounds");
    CHECK(b && b->user && b->manifest.version == "1.0");
    CHECK(plugins::find(inst, "wrong") == nullptr && plugins::find(inst, "other") == nullptr);
    const plugins::Installed *f = plugins::find(inst, "future");
    CHECK(f && !f->abiOk);
  }
  ::setenv("SPATIALHUB_PLUGIN_PATH", (root + "/system").c_str(), 1);
  const auto inst = plugins::installed();
  {
    const plugins::Installed *n = plugins::find(inst, "neural");
    CHECK(n && !n->user && n->abiOk && n->module(n->manifest.viewer) == root + "/system/neural/viewer.so");
    const plugins::Installed *b = plugins::find(inst, "backgrounds");
    CHECK(b && !b->user && b->manifest.version == "0.9");   /* the path in front rules */
  }

  /* requirements */
  {
    plugins::Facts f;
    plugins::Manifest m;
    m.display = "3d";
    CHECK(plugins::unmet(m, f) == "display:3d");
    f.monitor3d = true;
    CHECK(plugins::unmet(m, f).empty());
    m.requires_ = {"desktop:kde", "something-new"};
    CHECK(plugins::unmet(m, f) == "desktop:kde");
    f.desktop = "kde";
    CHECK(plugins::unmet(m, f).empty());
  }

  /* choices */
  {
    CHECK(plugins::choices().empty());
    plugins::Choice c;
    c.enabled = 1;
    CHECK(plugins::setChoice("backgrounds", c));
    c.enabled = 0, c.hidden = true;
    CHECK(plugins::setChoice("mako", c));
    const auto all = plugins::choices();
    CHECK(all.at("backgrounds").enabled == 1 && !all.at("backgrounds").hidden);
    CHECK(all.at("mako").enabled == 0 && all.at("mako").hidden);
    CHECK(plugins::choicesPath() == root + "/config/spatialhub/plugins.conf");
    CHECK(plugins::settingsPath("neural") == root + "/config/spatialhub/plugins/neural.conf");
  }

  /* the catalogue: a detect-only tool found by its layer manifest, one found by its program, ours integrated */
  write(root + "/config/vulkan/implicit_layer.d/vkBasalt.json", "{\"layer\": {\"enable_environment\": {\"ENABLE_VKBASALT\": \"1\"}}}");
  const auto present = [&](const char *id = "neural-forge") {
    for (const auto &x : plugins::catalogue(inst, plugins::Facts{}, plugins::choices()))
      if (x.entry.id == id) return true;
    return false;
  };
  // A stale choice survives removal. Installing a layer externally makes it visible again.
  const auto mako = root + "/config/vulkan/implicit_layer.d/VkLayer_MAKO_render.json";
  const auto lsfg = root + "/config/vulkan/implicit_layer.d/VkLayer_LSFG.json";
  CHECK(!present("mako") && !present("lsfg"));
  const auto addLayers = [&]() {
    write(mako, R"({"layer":{"enable_environment":{"ENABLE_MAKO":"1"}}})");
    write(lsfg, R"({"layer":{"enable_environment":{"ENABLE_LSFG":"1"}}})");
  };
  addLayers();
  CHECK(present("mako") && present("lsfg"));
  std::filesystem::remove(mako);
  CHECK(!present("mako") && present("lsfg"));
  std::filesystem::remove(lsfg);
  CHECK(!present("mako") && !present("lsfg"));
  addLayers();
  write(root + "/config/neural-forge/config.ini", "set_enabled=1");
  write(root + "/config/vulkan/implicit_layer.d/old.json", R"({"NEURAL_FORGE_ENABLE":"1","library_path":"./old.so"})");
  CHECK(!present());
  write(root + "/config/vulkan/implicit_layer.d/old.so", "stub");
  CHECK(present());
  std::filesystem::remove(root + "/config/vulkan/implicit_layer.d/old.so");
  CHECK(!present());
  const auto program = root + "/home/.local/share/neural-forge/bin/neural-forge";
  write(program, "#!/bin/sh\n");
  CHECK(!present());
  std::filesystem::permissions(program, std::filesystem::perms::owner_all);
  {
    plugins::Facts f;
    f.desktop = "kde", f.nvidia = true;
    const auto cat = plugins::catalogue(inst, f, plugins::choices());
    auto item = [&](const char *id) -> const plugins::Item & {
      for (const plugins::Item &i : cat)
        if (i.entry.id == id) return i;
      std::printf("FAIL no catalogue entry %s\n", id), std::exit(1);
    };
    CHECK(item("effects").state == plugins::State::Integrated && item("effects").shown());
    CHECK(item("vkbasalt").state == plugins::State::Detected && item("vkbasalt").entry.install == plugins::Install::DetectOnly);
    CHECK(item("neural-forge").state == plugins::State::Detected);
    CHECK(item("neural-forge").entry.homepage.empty() && item("neural-forge").entry.downloadHow.empty());
    CHECK(!item("neural-forge").recommended() && !item("mako").recommended());
    CHECK(item("weft").recommended());
    auto disabled = item("weft");
    disabled.unmet = "test";
    CHECK(!disabled.recommended());
    for (const char *id : {"lsfg", "mako"}) {
      CHECK(item(id).state == plugins::State::Detected);
      CHECK(item(id).entry.install == plugins::Install::DetectOnly);
      CHECK(item(id).entry.homepage.empty() && item(id).entry.downloadHow.empty());
      CHECK(!item(id).entry.releaseRepo.empty());
    }
    CHECK(item("mako").hidden && !item("mako").enabled);
    CHECK(item("backgrounds").state == plugins::State::InstalledSystem && item("backgrounds").enabled && item("backgrounds").shown());
    CHECK(item("neural").state == plugins::State::InstalledSystem && !item("neural").enabled);   /* off until chosen */
    CHECK(item("future").entry.origin == plugins::Origin::ThirdParty && item("future").entry.name == "Futuro");
    for (const plugins::Item &i : cat) CHECK(!i.entry.category.empty() && !i.entry.name.empty());

    /* (3.0) Weft: ours, built in, with no switch (a stored «off» does not turn it off), its full name beside the short one */
    CHECK(item("weft").state == plugins::State::Integrated && item("weft").entry.fixed && item("weft").enabled);
    CHECK(item("weft").entry.category == SHP_CATEGORY_FRAMEGEN && item("weft").entry.name.find("Weft (") == 0);
    CHECK(item("neural").entry.description.find("DLSS (Deep Learning Super Sampling)") != std::string::npos);
    /* (3.0) gamescope in Escalado: not in this PATH, so offered through the distribution's package manager */
    CHECK(item("gamescope").entry.category == SHP_CATEGORY_UPSCALING && item("gamescope").entry.systemPackage);
    CHECK(item("gamescope").entry.downloadHow.find("pkexec pacman -S") != std::string::npos &&
          item("gamescope").entry.downloadHow.find("sudo") == std::string::npos);
    CHECK(item("gamescope").entry.homepage == "https://github.com/ValveSoftware/gamescope");
    CHECK(plugins::packageInstallCommand("arch", "gamescope") == "pkexec pacman -S --needed gamescope");
    CHECK(plugins::packageInstallCommand("ubuntu-24.04", "gamescope") == "pkexec apt-get install gamescope");
    CHECK(plugins::packageInstallCommand("fedora-45", "gamescope") == "pkexec dnf install gamescope");
    CHECK(plugins::packageInstallCommand("opensuse-tumbleweed", "gamescope") == "pkexec zypper install gamescope");
    CHECK(plugins::packageInstallCommand("gentoo-2", "gamescope").empty());
    /* (3.0) the workshop: «Instalar» fetches this version's package from the release, only on a native install */
    CHECK(item("workshop").entry.downloadHow == "spatialhub plugin install-workshop" && item("workshop").entry.nativeOnly &&
          item("workshop").entry.installCommand == item("workshop").entry.downloadHow);
    {
      /* a change the viewer took from the workshop's window, in its settings history, is a sign it was used */
      const std::string state = root + "/state";
      ::setenv("XDG_STATE_HOME", state.c_str(), 1);
      write(state + "/odysseyvk/preferencias.log",
            "2026-11-01 10:00:00  relieve        50           -> 23            red x.onnx  por la ventana de ajustes\n");
      CHECK(plugins::workshopUsedBeforeNow());
    }
    {
    /* (3.0) gamescope found in PATH, with the version it prints (as gamescope does, after a coloured log prefix) */
    const std::string bin = root + "/bin";
    std::filesystem::create_directories(bin);
    write(bin + "/gamescope", "#!/bin/sh\nprintf '[gamescope] \\033[0;34mInfo\\033[0m  console: gamescope version 3.17.0 (gcc 16.2.1)\\n' >&2\n");
    std::filesystem::permissions(bin + "/gamescope", std::filesystem::perms::owner_all);
    const std::string savedPath = plugins::envOr("PATH", "/usr/bin:/bin");
    ::setenv("PATH", (bin + ":/usr/bin:/bin").c_str(), 1);
    plugins::Facts f;
    f.desktop = "kde", f.nvidia = true;
    const auto cat = plugins::catalogue(inst, f, plugins::choices());
    bool found = false;
    for (const plugins::Item &i : cat)
      if (i.entry.id == "gamescope") found = i.state == plugins::State::Detected;
    CHECK(found);
    CHECK(plugins::programVersion("gamescope") == "3.17.0");
    ::setenv("PATH", savedPath.c_str(), 1);
    std::filesystem::remove(bin + "/gamescope");
    }

    /* removals: the system package by the package manager; a detect-only tool never by us */
    const plugins::Removal rb = plugins::removal(item("backgrounds"), "arch");
    CHECK(rb.how == plugins::RemoveHow::PackageManager && rb.command == "pkexec pacman -R spatialhub-backgrounds");
    CHECK(plugins::removal(item("backgrounds"), "fedora-45").command == "pkexec dnf remove spatialhub-backgrounds");
    const plugins::Removal rv = plugins::removal(item("vkbasalt"), "arch");
    CHECK(rv.how == plugins::RemoveHow::ItsOwn && !rv.hint.empty());
    CHECK(plugins::removal(item("effects"), "arch").how == plugins::RemoveHow::Not);
    std::string err;
    CHECK(!plugins::removeUserPlugin(rb, false, &err));   /* not in the user's folder: refused */
  }
  /* a user plugin is removed whole, its settings kept unless asked */
  ::unsetenv("SPATIALHUB_PLUGIN_PATH");
  write(plugins::settingsPath("backgrounds"), "x = 1\n");
  {
    const auto mine = plugins::installed();
    const auto cat = plugins::catalogue(mine, plugins::Facts{}, {});
    for (const plugins::Item &i : cat) {
      if (i.entry.id != "backgrounds") continue;
      CHECK(i.state == plugins::State::InstalledUser);
      CHECK(!i.shown());   /* desktop:kde is not met */
      const plugins::Removal r = plugins::removal(i, "arch");
      CHECK(r.how == plugins::RemoveHow::Folder);
      std::string err;
      CHECK(plugins::removeUserPlugin(r, false, &err));
      CHECK(!std::filesystem::exists(r.folder) && std::filesystem::exists(r.settings));
    }
  }
  /* (3.0.12) the neural plugin's cards, from a fake /sys/bus/pci/devices: an RTX 40 or newer anywhere on the machine */
  const auto cards = [&](const std::string &name, std::vector<std::pair<std::string, std::string>> list) {
    const std::string dir = root + "/pci-" + name;
    int n = 0;
    for (const auto &[vendor, device] : list) {
      const std::string d = dir + "/0000:0" + std::to_string(++n) + ":00.0";
      write(d + "/vendor", vendor + "\n"), write(d + "/device", device + "\n"), write(d + "/class", "0x030000\n");
    }
    write(dir + "/0000:00:01.0/vendor", "0x1022\n"), write(dir + "/0000:00:01.0/device", "0x14da\n"), write(dir + "/0000:00:01.0/class", "0x060000\n");   // a bridge
    ::setenv("SPATIALHUB_PCI_SYSFS", dir.c_str(), 1);
  };
  const auto neuralIds = [] {
    std::vector<std::string> ids;
    for (const plugins::Essential &e : plugins::essentials(true)) ids.push_back(e.id);
    return ids;
  };
  const auto neuralUnmet = [] {
    plugins::Facts f;
    f.rtx40 = plugins::neuralCardHere(), f.nvidia = true;
    for (const plugins::Item &it : plugins::catalogue({}, f, {}))
      if (it.entry.id == "neural") return it.unmet;
    return std::string("?");
  };
  {
    cards("amd", {{"0x1002", "0x744c"}});   // Radeon RX 7900 XTX alone
    CHECK(!plugins::neuralCardHere() && neuralIds() == std::vector<std::string>({"depth"}) && neuralUnmet() == "gpu:rtx40");
    cards("intel", {{"0x8086", "0xa780"}});   // Intel only
    CHECK(!plugins::neuralCardHere() && neuralIds().size() == 1 && neuralUnmet() == "gpu:rtx40");
    cards("ampere", {{"0x10de", "0x2206"}});   // RTX 3080: NVIDIA, but no VK_NV_cuda_kernel_launch
    CHECK(!plugins::neuralCardHere() && neuralUnmet() == "gpu:rtx40");
    cards("mixed", {{"0x1002", "0x164e"}, {"0x10de", "0x2684"}, {"0x10de", "0x2c02"}});   // a Ryzen's own Radeon, an RTX 4090, an RTX 5080
    CHECK(plugins::neuralCardHere() && neuralUnmet().empty());
    CHECK(neuralIds() == std::vector<std::string>({"depth", "neural-official", "neural-re-detailer"}));
    cards("blackwell", {{"0x10de", "0x2c02"}});
    CHECK(plugins::neuralCardHere());
    const auto es = plugins::essentials(true);
    CHECK(!es[1].recommended && es[2].recommended && es[1].downloadHow.empty());   // (3.1.2) the official one first and optional, never downloaded by us; the Re-Detailer recommended
  }
  /* the essentials: nothing at first, the neural ones waiting for the plugin; then the depth network and the re-detailer found */
  {
    auto es = plugins::essentials(false);
    CHECK(es.size() == 3 && es[0].id == "depth" && es[0].neededFor3d && es[0].state == plugins::EssentialState::Missing);
    CHECK(es[2].notice && es[2].state == plugins::EssentialState::NeedsPlugin && es[2].downloadBytes > es[2].diskBytes);
    es = plugins::essentials(true);
    CHECK(es[2].state == plugins::EssentialState::Missing && es[1].state == plugins::EssentialState::NeedsOwnFile);
    write(root + "/home/.local/share/odysseyvk/models/depth_anything_v2_small_fp16.onnx", "x");
    write(root + "/data/spatialhub/plugins/neural/models/neural-re-detailer/manifest.json", "{}");
    write(root + "/data/neural-forge/model/full/manifest.json", "{}");
    es = plugins::essentials(true);
    for (const plugins::Essential &x : es) CHECK(x.state == plugins::EssentialState::Installed);
  }
  /* (3.0.2) the update setting lives with the other choices: everyone's in [updates] `mode`, a plugin's own `updates` */
  {
    const auto c = plugins::parseChoices("[updates]\nmode = ask\n\n[neural]\nenabled = 1\nupdates = off\n");
    CHECK(c.at("updates").updates == "ask" && c.at("neural").updates == "off" && c.at("neural").enabled == 1);
    const std::string t = plugins::choicesText(c);
    CHECK(t.find("[updates]\nmode = ask\n") != std::string::npos && t.find("updates = off\n") != std::string::npos);
    CHECK(plugins::parseChoices(t).at("neural").updates == "off");
  }
  std::filesystem::remove_all(root);
  std::printf(failures ? "test_plugin_catalog: %d failures\n" : "test_plugin_catalog: all passed\n", failures);
  return failures ? 1 : 0;
}
