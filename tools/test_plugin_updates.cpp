/* test_plugin_updates.cpp — src/plugin_updates.h against a file:// copy of GitHub's API (SPATIALHUB_PLUGIN_RELEASES), in folders
   of its own (never the user's): a newer release, the same, an older one, another plugin ABI, one that needs a newer SpatialHub,
   a bad checksum, the plugin in use (deferred, then applied once free), «Preguntar» and «No buscar», no network, the user's
   models carried over, «Volver a la anterior», the update applied right before the viewer starts (applyDue, dueOnlyFor) and a
   detect-only tool with a newer version. (3.0.8) Who holds it (the viewer or a game), what the service does with it (relaunch the
   viewer, install it now, or wait), the request `plugin update` leaves for it, and a tool's distribution package: its repositories,
   the AUR, and «Actualizar» through a stand-in pkexec and pacman.
   g++ -std=c++17 -O1 -Isrc tools/test_plugin_updates.cpp src/json_mini.cpp -o /tmp/test_plugin_updates && /tmp/test_plugin_updates */
#include "plugin_updates.h"

#include <sys/mman.h>
#include <sys/prctl.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>

static int failures = 0;
#define CHECK(c)                                                                  \
  do {                                                                            \
    if (!(c)) std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c), failures++; \
  } while (0)

static std::string root;
static void write(const std::string &path, const std::string &text) {
  std::filesystem::create_directories(std::filesystem::path(path).parent_path());
  std::ofstream(path) << text;
}
static std::string read(const std::string &path) {
  std::string t;
  plugins::readText(path, &t);
  return t;
}
static std::string pluginDir() { return root + "/data/spatialhub/plugins/neural"; }

/* the installed neural plugin as its install.sh leaves it, with the user's models and extraction */
static void installOld(const std::string &version) {
  std::error_code ec;
  std::filesystem::remove_all(pluginDir(), ec);
  write(pluginDir() + "/plugin.conf", "id = neural\nname = SpatialHub Neural\nversion = " + version + "\nabi = 1\nlayer = layer.so\nviewer = viewer.so\n");
  write(pluginDir() + "/layer.so", "old layer " + version);
  write(pluginDir() + "/viewer.so", "old viewer " + version);
  write(pluginDir() + "/nr/old.spv", "old kernel");
  write(pluginDir() + "/models/index.conf", "old index");
  write(pluginDir() + "/models/my-model/manifest.json", "{\"mine\":1}");
  write(pluginDir() + "/model/full/manifest.json", "{\"extracted\":1}");
  write(pluginDir() + "/install.sh", "#!/bin/sh\n");
}

/* a release «v<version>» of the neural plugin: its tarball, its .sha256 and releases/latest. `abi`, `minHost` go in its manifest;
   `badSum` writes a wrong checksum */
static void publish(const std::string &version, unsigned abi = 1, const std::string &minHost = "", bool badSum = false) {
  const std::string dl = root + "/dl/v" + version, name = "spatialhub-neural-" + version;
  std::error_code ec;
  std::filesystem::remove_all(dl, ec);
  const std::string pkg = dl + "/stage/" + name;
  write(pkg + "/plugin/plugin.conf", "id = neural\nname = SpatialHub Neural\nversion = " + version + "\nabi = " + std::to_string(abi) +
                                         "\nlayer = layer.so\nviewer = viewer.so\n" + (minHost.empty() ? "" : "min_spatialhub = " + minHost + "\n"));
  write(pkg + "/plugin/layer.so", "new layer " + version);
  write(pkg + "/plugin/viewer.so", "new viewer " + version);
  write(pkg + "/plugin/nr/new.spv", "new kernel");
  write(pkg + "/plugin/models/index.conf", "new index " + version);
  write(pkg + "/plugin/profiles/profiles.stamp", "stamp");
  write(pkg + "/install.sh", "#!/bin/sh\nmin_host=2.7.5\n");
  write(pkg + "/tools/find-model.sh", "#!/bin/sh\n");
  const std::string tar = dl + "/" + name + "-x86_64.tar.zst";
  CHECK(std::system(("tar --zstd -C '" + dl + "/stage' -cf '" + tar + "' '" + name + "'").c_str()) == 0);
  std::string sum;
  pluginupdates::capture("sha256sum '" + tar + "'", &sum);
  if (badSum) sum = std::string(64, '0') + sum.substr(64);
  write(tar + ".sha256", sum);
  const std::string url = "file://" + tar;
  write(root + "/api/the-cave-dweller/spatialhub-neural/releases/latest",
        "{\"tag_name\": \"v" + version + "\", \"assets\": [{\"name\": \"" + name + "-x86_64.tar.zst\", \"browser_download_url\": \"" + url +
            "\"}, {\"name\": \"" + name + "-x86_64.tar.zst.sha256\", \"browser_download_url\": \"" + url + ".sha256\"}]}");
}

/* the last look forgotten, as on a machine that never looked */
static void forget() {
  std::error_code ec;
  std::filesystem::remove(pluginupdates::statePath("neural"), ec);
  std::filesystem::remove_all(pluginupdates::cacheDir("neural"), ec);
}
static std::vector<plugins::Item> items() {
  static std::vector<plugins::Installed> inst;
  inst = plugins::installed();
  return plugins::catalogue(inst, plugins::Facts{}, plugins::choices());
}
static pluginupdates::Report look(pluginupdates::Options o, const std::string &id = "neural") {
  if (o.host.empty()) o.host = "3.0.2";
  for (const pluginupdates::Report &r : pluginupdates::run(items(), o))
    if (r.id == id) return r;
  pluginupdates::Report none;
  none.id = "(none)";
  return none;
}
static pluginupdates::Options autoLook(bool force = true) {
  pluginupdates::Options o;
  o.autoApply = true, o.force = force;
  return o;
}

int main() {
  char tmpl[] = "/tmp/plugin-updates-XXXXXX";
  root = ::mkdtemp(tmpl);
  ::setenv("HOME", (root + "/home").c_str(), 1);
  ::setenv("XDG_DATA_HOME", (root + "/data").c_str(), 1);
  ::setenv("XDG_CONFIG_HOME", (root + "/config").c_str(), 1);
  ::setenv("XDG_STATE_HOME", (root + "/state").c_str(), 1);
  ::setenv("XDG_CACHE_HOME", (root + "/cache").c_str(), 1);
  ::setenv("XDG_CONFIG_DIRS", (root + "/etc").c_str(), 1);
  ::setenv("XDG_DATA_DIRS", (root + "/share").c_str(), 1);
  ::setenv("SPATIALHUB_PLUGIN_RELEASES", ("file://" + root + "/api").c_str(), 1);
  ::setenv("PATH", (root + "/bin:/usr/bin:/bin").c_str(), 1);
  ::unsetenv("SPATIALHUB_PLUGIN_PATH");
  ::unsetenv("SPATIALHUB_OFFLINE");

  /* the shared version rules */
  CHECK(versioncmp::newer("0.5.2", "0.5.1") && !versioncmp::newer("0.5.1", "0.5.1") && versioncmp::newer("0.10.0", "0.9.9"));
  CHECK(versioncmp::fromTag("v0.5.1") == "0.5.1" && versioncmp::fromTag("render-v5.5.0", "render-v") == "5.5.0" && versioncmp::fromTag("3.17.1", "") == "3.17.1");
  CHECK(versioncmp::fromTag("dmemcg-experimental", "").empty() && versioncmp::fromTag("v1").empty() && versioncmp::fromTag("plugin-v5.5.0", "render-v").empty());
  CHECK(versioncmp::upstreamOf("1:3.17.0-1") == "3.17.0" && versioncmp::upstreamOf("5.0.0-1.fc44") == "5.0.0");
  CHECK(pluginupdates::githubRepo("https://github.com/a/b/releases") == "a/b" && pluginupdates::githubRepo("github:a/b.git") == "a/b" &&
        pluginupdates::githubRepo("https://example.com").empty());

  /* the setting: «Aplicar solas» by default; everyone's and one plugin's own, kept with the other choices */
  CHECK(pluginupdates::modeFor(plugins::choices(), "neural") == pluginupdates::Mode::Auto);
  plugins::setChoice("neural", plugins::Choice{1, false, ""});
  CHECK(pluginupdates::setMode("updates", "ask") && pluginupdates::setMode("neural", "off"));
  CHECK(pluginupdates::modeFor(plugins::choices(), "neural") == pluginupdates::Mode::Off && pluginupdates::modeFor(plugins::choices(), "x") == pluginupdates::Mode::Ask);
  CHECK(plugins::choices()["neural"].enabled == 1);   /* the plugin's switch survives */
  CHECK(pluginupdates::setMode("neural", "") && pluginupdates::modeFor(plugins::choices(), "neural") == pluginupdates::Mode::Ask);
  CHECK(pluginupdates::setMode("updates", "auto"));

  installOld("0.5.1");
  /* the same version: current, nothing fetched */
  publish("0.5.1");
  pluginupdates::Report r = look(autoLook());
  CHECK(r.looked && r.state.status == "current" && !r.appliedNow && r.state.latest == "0.5.1");
  /* an older one: current too */
  publish("0.5.0");
  r = look(autoLook());
  CHECK(r.state.status == "current" && !r.appliedNow);
  /* not asked again within a day */
  r = look(autoLook(false));
  CHECK(!r.looked);

  /* another ABI: never offered */
  publish("0.5.2", 2);
  r = look(autoLook());
  CHECK(r.state.status == "abi" && !r.appliedNow && read(pluginDir() + "/layer.so") == "old layer 0.5.1");
  /* needs a newer SpatialHub: «necesita SpatialHub 3.1» */
  publish("0.5.2", 1, "3.1");
  r = look(autoLook());
  CHECK(r.state.status == "needs-host" && r.state.needs == "3.1" && !r.appliedNow);
  /* the same release under a host that is new enough is offered */
  {
    pluginupdates::Options o = autoLook();
    o.host = "3.1", o.autoApply = false;
    CHECK(look(o).state.status == "available");
  }
  /* fetched under 3.1 and then installed by this 3.0.2: refused at the last moment */
  r = look(autoLook(false));
  CHECK(r.state.status == "needs-host" && !r.appliedNow && read(pluginDir() + "/layer.so") == "old layer 0.5.1");
  /* a bad checksum: never offered, nothing touched */
  forget();
  publish("0.5.2", 1, "", true);
  r = look(autoLook());
  CHECK(r.state.status == "bad-checksum" && !r.appliedNow && read(pluginDir() + "/layer.so") == "old layer 0.5.1");

  /* no network: nothing asked */
  publish("0.5.2");
  ::setenv("SPATIALHUB_OFFLINE", "1", 1);
  r = look(autoLook());
  CHECK(!r.looked && r.state.status == "bad-checksum");
  ::unsetenv("SPATIALHUB_OFFLINE");

  /* «No buscar»: nothing asked */
  pluginupdates::setMode("neural", "off");
  r = look(autoLook());
  CHECK(!r.looked && r.mode == pluginupdates::Mode::Off);
  /* «Preguntar»: fetched and checked, offered, not installed */
  pluginupdates::setMode("neural", "ask");
  r = look(autoLook());
  CHECK(r.looked && r.state.status == "available" && !r.appliedNow && !r.state.staged.empty() && read(pluginDir() + "/layer.so") == "old layer 0.5.1");

  /* «Aplicar solas» while something maps its layer: deferred */
  pluginupdates::setMode("neural", "");
  const int fd = ::open((pluginDir() + "/layer.so").c_str(), O_RDONLY);
  void *map = ::mmap(nullptr, 4096, PROT_READ, MAP_PRIVATE, fd, 0);
  CHECK(map != MAP_FAILED && !pluginupdates::usersOf(pluginDir()).empty());
  r = look(autoLook(false));
  CHECK(r.state.status == "deferred" && !r.state.inUse.empty() && !r.appliedNow && read(pluginDir() + "/layer.so") == "old layer 0.5.1");
  /* `plugin update` while in use: pending */
  {
    pluginupdates::Options o;
    o.apply = "neural";
    r = look(o);
    CHECK(r.state.status == "deferred" && r.state.pending && !r.appliedNow);
  }
  ::munmap(map, 4096), ::close(fd);
  /* free: the next quarter-hour look installs it, without asking GitHub again */
  r = look(autoLook(false));
  CHECK(!r.looked && r.appliedNow && r.state.status == "applied" && r.state.applied == "0.5.2" && r.state.appliedFrom == "0.5.1" && !r.state.pending);
  CHECK(read(pluginDir() + "/layer.so") == "new layer 0.5.2" && read(pluginDir() + "/viewer.so") == "new viewer 0.5.2");
  CHECK(read(pluginDir() + "/models/index.conf") == "new index 0.5.2");                     /* the package's file */
  CHECK(read(pluginDir() + "/models/my-model/manifest.json") == "{\"mine\":1}");           /* the user's model, carried */
  CHECK(read(pluginDir() + "/model/full/manifest.json") == "{\"extracted\":1}");           /* the extraction, carried */
  CHECK(!std::filesystem::exists(pluginDir() + "/nr/old.spv") && std::filesystem::exists(pluginDir() + "/nr/new.spv"));
  CHECK(std::filesystem::exists(pluginDir() + "/install.sh") && std::filesystem::exists(pluginDir() + "/tools/find-model.sh"));
  CHECK(!std::filesystem::exists(pluginDir() + "/profiles/profiles.stamp"));
  CHECK(!std::filesystem::exists(root + "/data/spatialhub/plugins/.neural.new"));
  CHECK(pluginupdates::previousVersion("neural") == "0.5.1" && read(pluginupdates::previousDir("neural") + "/layer.so") == "old layer 0.5.1");
  CHECK(!std::filesystem::exists(pluginupdates::previousDir("neural") + "/models/my-model"));   /* the user's data is not duplicated */
  CHECK(read(pluginupdates::previousDir("neural") + "/models/index.conf") == "old index");
  CHECK(plugins::find(plugins::installed(), "neural") && plugins::find(plugins::installed(), "neural")->manifest.version == "0.5.2");
  CHECK(!std::filesystem::exists(pluginupdates::cacheDir("neural")));
  /* applied once: the next look does not apply it again */
  r = look(autoLook(false));
  CHECK(!r.appliedNow && r.state.status == "applied");

  /* «Volver a la anterior»: 0.5.1 back with the user's models, 0.5.2 kept; not applied alone again */
  {
    std::string err, to;
    const auto its = items();
    for (const plugins::Item &it : its)
      if (it.entry.id == "neural") CHECK(pluginupdates::rollbackPlugin(it, &err, &to));
    CHECK(to == "0.5.1" && read(pluginDir() + "/layer.so") == "old layer 0.5.1" && read(pluginDir() + "/models/my-model/manifest.json") == "{\"mine\":1}");
    CHECK(pluginupdates::previousVersion("neural") == "0.5.2");
    const pluginupdates::State st = pluginupdates::readState("neural");
    CHECK(st.skip == "0.5.2" && st.status == "rolled-back" && pluginupdates::canUpdate(st) && !pluginupdates::offered(st));
    r = look(autoLook());
    CHECK(r.state.status == "available" && !r.appliedNow && read(pluginDir() + "/layer.so") == "old layer 0.5.1");
    /* a newer one than the skipped is applied alone */
    publish("0.5.3");
    r = look(autoLook());
    CHECK(r.appliedNow && read(pluginDir() + "/layer.so") == "new layer 0.5.3" && pluginupdates::previousVersion("neural") == "0.5.1");
    /* and «Actualizar» by hand takes a skipped one too */
  }

  /* an update made by its own install.sh since: current */
  publish("0.5.3");
  r = look(autoLook(false));
  CHECK(r.state.status == "applied" || r.state.status == "current");

  /* (3.0.2) the Full 3D viewer keeps viewer.so mapped for days: the update waits for it alone (dueOnlyFor: the service may relaunch
     it), and applyDue, right before the next viewer starts, installs it without asking GitHub */
  forget();
  installOld("0.5.1");
  publish("0.5.4");
  {
    const int vfd = ::open((pluginDir() + "/viewer.so").c_str(), O_RDONLY);
    void *vmap = ::mmap(nullptr, 4096, PROT_READ, MAP_PRIVATE, vfd, 0);
    CHECK(vmap != MAP_FAILED);
    r = look(autoLook());
    CHECK(r.looked && r.state.status == "deferred" && !r.appliedNow);
    CHECK(pluginupdates::dueOnlyFor(::getpid()) && !pluginupdates::dueOnlyFor(1));
    std::vector<pluginupdates::Report> due = pluginupdates::applyDue("3.0.2");
    CHECK(due.size() == 1 && !due[0].appliedNow && !due[0].looked && due[0].state.status == "deferred" && read(pluginDir() + "/viewer.so") == "old viewer 0.5.1");
    ::munmap(vmap, 4096), ::close(vfd);
    /* the viewer gone: installed before the next one starts, with GitHub out of reach */
    ::setenv("SPATIALHUB_PLUGIN_RELEASES", ("file://" + root + "/nowhere").c_str(), 1);
    due = pluginupdates::applyDue("3.0.2");
    CHECK(due.size() == 1 && due[0].appliedNow && !due[0].looked && due[0].state.applied == "0.5.4");
    CHECK(read(pluginDir() + "/viewer.so") == "new viewer 0.5.4" && read(pluginDir() + "/models/my-model/manifest.json") == "{\"mine\":1}");
    CHECK(pluginupdates::applyDue("3.0.2").empty() && !pluginupdates::dueOnlyFor(::getpid()));
    ::setenv("SPATIALHUB_PLUGIN_RELEASES", ("file://" + root + "/api").c_str(), 1);
  }
  /* «Preguntar»: nothing is due, nothing relaunched; «Actualizar» pressed while the viewer holds it makes it due */
  forget();
  installOld("0.5.1");
  pluginupdates::setMode("neural", "ask");
  r = look(autoLook());
  CHECK(r.state.status == "available" && pluginupdates::applyDue("3.0.2").empty());
  {
    const int vfd = ::open((pluginDir() + "/viewer.so").c_str(), O_RDONLY);
    void *vmap = ::mmap(nullptr, 4096, PROT_READ, MAP_PRIVATE, vfd, 0);
    CHECK(!pluginupdates::dueOnlyFor(::getpid()));
    pluginupdates::Options o;
    o.apply = "neural";
    r = look(o);
    CHECK(r.state.status == "deferred" && r.state.pending && pluginupdates::dueOnlyFor(::getpid()));
    ::munmap(vmap, 4096), ::close(vfd);
    const std::vector<pluginupdates::Report> due = pluginupdates::applyDue("3.0.2");
    CHECK(due.size() == 1 && due[0].appliedNow && read(pluginDir() + "/viewer.so") == "new viewer 0.5.4");
  }
  pluginupdates::setMode("neural", "");

  /* (3.0.8) who holds it: this process named as the viewer is «viewer», named as anything else «game»; and what the service does */
  forget();
  installOld("0.5.1");
  publish("0.5.5");
  {
    const int vfd = ::open((pluginDir() + "/viewer.so").c_str(), O_RDONLY);
    void *vmap = ::mmap(nullptr, 4096, PROT_READ, MAP_PRIVATE, vfd, 0);
    char own[16] = {};
    ::prctl(PR_GET_NAME, own);
    ::prctl(PR_SET_NAME, "spatialhub");
    r = look(autoLook());
    CHECK(r.state.status == "deferred" && r.state.inUseKind == "viewer");
    CHECK(pluginupdates::readState("neural").inUseKind == "viewer");
    std::vector<std::string> ids;
    CHECK(pluginupdates::dueHold(::getpid(), &ids) == pluginupdates::DueHold::OnlyViewer && ids.size() == 1 && ids[0] == "neural");
    CHECK(pluginupdates::dueHold(1) == pluginupdates::DueHold::Other);   /* another «viewer»: something else holds it */
    ::prctl(PR_SET_NAME, "GameThread");
    r = look(autoLook());
    CHECK(r.state.status == "deferred" && r.state.inUseKind == "game");
    ::prctl(PR_SET_NAME, own);
    /* the service relaunching the viewer marks it; one that cannot says what it waits for */
    pluginupdates::markDue({"neural"}, 1234, "");
    CHECK(pluginupdates::readState("neural").applyingAt == 1234);
    pluginupdates::markDue({"neural"}, 0, "game");
    CHECK(pluginupdates::readState("neural").waitsFor == "game" && pluginupdates::readState("neural").applyingAt == 0);
    /* `plugin update` asks again: the old answer goes */
    pluginupdates::Options o;
    o.apply = "neural";
    r = look(o);
    CHECK(r.state.status == "deferred" && r.state.pending && r.state.waitsFor.empty());
    ::munmap(vmap, 4096), ::close(vfd);
    /* free: installed now, without relaunching anything, and the marks go */
    CHECK(pluginupdates::dueHold(::getpid()) == pluginupdates::DueHold::Free);
    const std::vector<pluginupdates::Report> due = pluginupdates::applyDue("3.0.2");
    CHECK(due.size() == 1 && due[0].appliedNow && due[0].state.inUseKind.empty() && due[0].state.waitsFor.empty() && due[0].state.applyingAt == 0);
    CHECK(pluginupdates::dueHold(::getpid()) == pluginupdates::DueHold::Nothing);
  }
  /* the request `plugin update` leaves for the service: taken once */
  CHECK(!pluginupdates::takeViewerRelaunchRequest());
  CHECK(pluginupdates::requestViewerRelaunch("neural") && pluginupdates::takeViewerRelaunchRequest() && !pluginupdates::takeViewerRelaunchRequest());

  /* (3.0.8) a tool's distribution package: the update command, the AUR helper, and «Actualizar» through stand-ins */
  CHECK(pluginupdates::packageUpgradeCommand("arch", "gamescope") == "pkexec pacman -S --needed --noconfirm 'gamescope'");
  CHECK(pluginupdates::packageUpgradeCommand("arch", "gamescope", true) == "pkexec pacman -S --needed gamescope");
  CHECK(pluginupdates::packageUpgradeCommand("debian", "gamescope", true) == "pkexec apt-get install --only-upgrade gamescope");
  CHECK(pluginupdates::packageUpgradeCommand("fedora", "x", true) == "pkexec dnf upgrade x" && pluginupdates::packageUpgradeCommand("other", "x").empty());
  ::setenv("PATH", (root + "/bin").c_str(), 1);   /* no helper here, then yay */
  CHECK(pluginupdates::aurCommand("mako-render").empty() && pluginupdates::aurPage("mako-render") == "https://aur.archlinux.org/packages/mako-render");
  write(root + "/bin/yay", "#!/bin/sh\n");
  std::filesystem::permissions(root + "/bin/yay", std::filesystem::perms::owner_all);
  CHECK(pluginupdates::aurCommand("mako-render") == "yay -S mako-render");
  std::filesystem::remove(root + "/bin/yay");
  ::setenv("PATH", (root + "/bin:/usr/bin:/bin").c_str(), 1);

  /* a detect-only tool: gamescope in PATH with its version, its tags on «GitHub» */
  write(root + "/bin/gamescope", "#!/bin/sh\necho 'gamescope version 3.16.1 (gcc)'\n");
  std::filesystem::permissions(root + "/bin/gamescope", std::filesystem::perms::owner_all);
  write(root + "/api/ValveSoftware/gamescope/tags", "[{\"name\": \"dmemcg-experimental\"}, {\"name\": \"3.17.1\"}, {\"name\": \"3.16.30.2\"}]");
  write(root + "/api/ValveSoftware/gamescope/releases", "[]");
  r = look(autoLook(), "gamescope");
  CHECK(r.state.status == "newer" && r.state.latest == "3.17.1" && r.state.installed == "3.16.1" && !r.source.installable && !r.appliedNow);
  CHECK(!r.state.via.empty());
  /* MAKO's renderer among its releases, not its plugin's; pre-releases left out (MAKO not installed here: nothing) */
  write(root + "/api/PancakeTAS/lsfg-vk/releases", "[{\"tag_name\": \"v2.0.0\", \"prerelease\": true}, {\"tag_name\": \"v1.0.0\"}]");
  {
    pluginupdates::Source s;
    s.repo = "PancakeTAS/lsfg-vk";
    pluginupdates::Release rel;
    std::string err;
    CHECK(pluginupdates::latestRelease(s, &rel, &err) && rel.version == "1.0.0");
  }

  std::filesystem::remove_all(root);
  std::printf(failures ? "test_plugin_updates: %d failures\n" : "test_plugin_updates: all passed\n", failures);
  return failures ? 1 : 0;
}
