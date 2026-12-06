// CPU-only check of the viewer's own neural pass (src/neural_viewer_host.h): its sections of the plugin's settings, which
// are the desktop's, the videos' and the viewer's games' and never a game's in-game ones; the module named by the plugin's
// manifest; what the module's status file says; and the rule that keeps the pass out of a picture a renderer inside the
// game already edits. Everything it writes goes to a temporary folder named in the environment it sets.
//   c++ -std=c++17 -O2 tools/test_neural_viewer.cpp -o /tmp/test_neural_viewer && /tmp/test_neural_viewer
#include "../src/neural_viewer_host.h"

#include <cstdio>
#include <stdexcept>

/* Neural Forge's command line is never run here (no game is named): the header only has to link */
int runCapture(const std::string &, std::string &) { return 1; }

namespace {
void require(bool ok, const std::string &message) {
  if (!ok) throw std::runtime_error(message);
}
void put(const std::string &path, const std::string &text) { std::ofstream(path, std::ios::binary | std::ios::trunc) << text; }
}  // namespace

int main() {
  try {
    char dir[] = "/tmp/test-neural-viewer.XXXXXX";
    require(mkdtemp(dir) != nullptr, "no temporary folder");
    const std::string root = dir;
    setenv("HOME", root.c_str(), 1), setenv("XDG_CONFIG_HOME", (root + "/config").c_str(), 1), setenv("XDG_DATA_HOME", (root + "/data").c_str(), 1);
    setenv("SPATIALHUB_NEURAL_STATE", (root + "/state").c_str(), 1);
    unsetenv("SPATIALHUB_NEURAL_VIEWER"), unsetenv("SPATIALHUB_NEURAL_PLUGIN"), unsetenv("SPATIALHUB_NEURAL_VIEWER_ASIDE");
    using namespace neuralviewer;

    /* the sections: the desktop's, the videos', the viewer's games' and a game's own over those */
    require(sectionOf(Desktop) == "desktop" && sectionOf(Video) == "video" && sectionOf(Game) == "viewer" && sectionOf(Game, "730390") == "viewer:730390",
            "the sections' names");
    const std::string file = "[default]\nenabled = 1\npreset = overdrive\nmodel_resolution = 0.333\n\n[730390]\nenabled = 1\nstyle = cinematic\n\n"
                             "[desktop]\nenabled = 1\npreset = light\nhistory = still\nfar_mask = 0.25\n\n[viewer]\nenabled = 1\nmodel_resolution = 0.5\n\n"
                             "[viewer:730390]\nstyle = natural\nmodel = mine\n";
    /* RULE 1: nothing of a game's in-game section, nor of [default], reaches the desktop, a video or a game through the viewer */
    const Settings desktop = parse(file, "desktop"), video = parse(file, "video"), games = parse(file, "viewer"), raji = parse(file, "viewer:730390");
    require(desktop.enabled && desktop.own && desktop.preset == 0 && desktop.history == 2 && std::fabs(desktop.farMask - 0.25f) < 1e-6f && desktop.style == 0 &&
                std::fabs(desktop.modelResolution - 1.0f) < 1e-6f,
            "the desktop's own settings, and nothing of [default]");
    require(!video.enabled && !video.own && video.preset == 2, "a section never written is off, with the module's own defaults");
    require(games.enabled && std::fabs(games.modelResolution - 0.5f) < 1e-6f && games.style == 0, "every game through the viewer");
    require(raji.enabled && raji.own && raji.style == 1 && raji.model == "mine" && std::fabs(raji.modelResolution - 0.5f) < 1e-6f,
            "a game's own over [viewer]: its style and model, [viewer]'s resolution, and not the in-game section's style");
    /* what the module is handed: the section's lines, and the viewer's own word after them */
    const std::string lines = moduleLines(file, "viewer:730390", "ours:730390");
    require(lines == "enabled = 1\nmodel_resolution = 0.5\nstyle = natural\nmodel = mine\naside = ours:730390\n", "the module's lines: " + lines);
    require(moduleLines("[desktop]\nenabled = 1\naside = forged\n", "desktop") == "enabled = 1\n", "an `aside` in the file is not the viewer's word");
    /* writing one section leaves the others as they were, the games' in-game ones among them */
    Settings changed = video;
    changed = starting(Video), changed.enabled = true;
    const std::string written = withSection(file, "video", changed);
    require(parse(written, "video").enabled && std::fabs(parse(written, "video").modelResolution - 0.5f) < 1e-6f, "the videos' section, written");
    require(neuralown::parse(written, "730390").style == 2 && neuralown::parse(written, "730390").preset == 3 && neuralown::parse(written, "").enabled,
            "the in-game sections are as they were");
    require(parse(written, "desktop").history == 2 && parse(written, "viewer:730390").model == "mine", "and so are the other viewer sections");
    require(starting(Desktop).history == 2 && starting(Desktop).preset == 1 && std::fabs(starting(Game).modelResolution - 0.5f) < 1e-6f, "what a page starts from");
    /* a profile is a look: it never switches the page on or off */
    Settings worn = desktop;
    worn.enabled = false;
    wear(worn, look(raji));
    require(!worn.enabled && worn.style == 1 && worn.model == "mine", "a profile worn");

    /* the module: named by the plugin's manifest */
    require(moduleOf("id = neural\nabi = 1\nlayer = layer.so\nviewer = viewer.so\n") == "viewer.so", "the manifest's module");
    require(moduleOf("id = neural\nabi = 1\nlayer = layer.so\n").empty(), "a plugin of before 0.3 has none");
    require(moduleOf("id = other\nviewer = viewer.so\n").empty() && moduleOf("id = neural\nviewer = ../viewer.so\n").empty(), "another plugin's, or a path: left out");
    require(installedModule().empty(), "nothing installed in the temporary home");
    const std::string folder = root + "/data/spatialhub/plugins/neural";
    require(system(("mkdir -p '" + folder + "' '" + root + "/state'").c_str()) == 0, "mkdir");
    put(folder + "/plugin.conf", "id = neural\nabi = 1\nversion = 0.3.0\nlayer = layer.so\nviewer = viewer.so\n");
    require(installedModule().empty(), "named, and the file is not there");
    put(folder + "/viewer.so", "x");
    require(installedModule() == folder + "/viewer.so", "the installed module");

    /* what a running viewer's module says */
    require(!statusNow().found, "no viewer runs");
    put(root + "/state/neural-viewer-status-4242",
        "pid = 4242\ndevice = NVIDIA GeForce RTX 4090\nclosing = 0\ncapable = 1\ncontent = video\nenabled = 1\nenabled_desktop = 0\nenabled_video = 1\n"
        "enabled_game = 0\naside = \nnetwork = ready\nreason = \nmodel = official\ntraining = temporal\nsource_size = 3840x2160\nnetwork_size = 1920x1080\n"
        "network_ms = 7.645\npass_ms = 7.805\nhistory = flow\nmodel_resolution = 0.500\nran = 281\nlast_ran = 0.02\n");
    const Status now = statusNow();
    require(now.found && now.pid == 4242 && now.capable && now.content == "video" && now.on[Video] && !now.on[Desktop] && now.network == "ready" &&
                now.networkSize == "1920x1080" && std::fabs(now.networkMs - 7.645) < 1e-9 && now.history == "flow" && now.ran == 281 && now.aside.empty(),
            "the module's status");
    put(root + "/state/neural-viewer-status-4242", "pid = 4242\nclosing = 1\n");
    require(!statusNow().found, "a viewer that closed");
    put(root + "/state/neural-viewer-status-4243", "pid = 4243\ncapable = 0\nnetwork = unavailable\nreason = AMD Radeon is not an NVIDIA card\n");
    require(statusNow().found && !statusNow().capable && statusNow().reason.find("not an NVIDIA") != std::string::npos, "a card that cannot, and why");

    /* RULE 2: never two neural passes on one picture */
    neuralswitch::Plugin game;
    require(asideFor(game, 0).empty(), "nobody inside a game: the viewer's pass acts");
    game.found = true, game.pid = 99, game.app = "730390", game.holding = false;
    require(asideFor(game, 0).empty(), "our plugin is in the game and holds nothing: the viewer's pass acts");
    game.holding = true;
    require(asideFor(game, 0) == "ours:730390" && asideFor(game, 2) == "ours:730390", "ours holds the game's frames: aside");
    game.holding = false;
    require(asideFor(game, 2) == "neural-forge" && asideFor(neuralswitch::Plugin(), 2) == "neural-forge", "Neural Forge acts: aside");
    /* who acts, from what each renderer says: Neural Forge on the finished frame counts too */
    nfctl::Now forge;
    forge.acting = nfctl::Acting::FinishedFrame;
    require(neuralwhere::who(neuralswitch::Plugin(), forge) == neuralwhere::Who::Forge && neuralwhere::decide(neuralswitch::Plugin(), forge) == neuralwhere::At::Off,
            "Neural Forge on the finished frame: the viewer stands aside, the labels stay");
    forge.acting = nfctl::Acting::Paused;
    require(neuralwhere::who(neuralswitch::Plugin(), forge) == neuralwhere::Who::Nobody, "Neural Forge paused: nobody");
    forge.acting = nfctl::Acting::BeforeDlss;
    game.holding = true;
    require(neuralwhere::who(game, forge) == neuralwhere::Who::Ours, "ours holding rules");
    /* the layer module's status file is what inGame() reads for ours, at once */
    put(root + "/state/neural-status-99", "pid = 99\napp = 730390\nclosing = 0\nholding = 1\n");
    require(inGame("", 0) == "ours:730390", "a game holds: " + inGame("", 0));
    system(("rm -rf '" + root + "'").c_str());
    std::printf("test_neural_viewer: ok\n");
    return 0;
  } catch (const std::exception &e) {
    std::fprintf(stderr, "test_neural_viewer: FAILED: %s\n", e.what());
    return 1;
  }
}
