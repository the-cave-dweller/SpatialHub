// CPU-only check of the viewer's own neural pass (src/neural_viewer_host.h): its sections of the plugin's settings, which
// are the desktop's, the videos' and the viewer's games' and never a game's in-game ones; the module named by the plugin's
// manifest; what the module's status file says; and the rule that keeps the pass out of a picture a renderer inside the
// game already edits. Everything it writes goes to a temporary folder named in the environment it sets.
//   c++ -std=c++17 -O2 tools/test_neural_viewer.cpp -o /tmp/test_neural_viewer && /tmp/test_neural_viewer
#include "../src/neural_viewer_host.h"
#include "../src/frame_trace.h"
#include "../src/weft_neural.h"

#include <cmath>
#include <cstdio>
#include <map>
#include <stdexcept>

/* Neural Forge's command line is never run here (no game is named): the header only has to link */
int runCapture(const std::string &, std::string &) { return 1; }

namespace {
void require(bool ok, const std::string &message) {
  if (!ok) throw std::runtime_error(message);
}
std::map<std::string, std::string> effectiveFields(const std::string &text) {
  std::map<std::string, std::string> fields;
  for (const auto &section : neuralown::sections(text))
    for (const auto &[key, value] : section.lines) fields[key] = value;
  return fields;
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

    const DirectPassKey cyber{7, 3840, 2160, false};
    require(budgetGameOriginals(Game, true, false), "direct frames keep their budget without a handoff");
    require(budgetGameOriginals(Game, false, true) && !budgetGameOriginals(Game, false, false),
            "a window capture gets the budget only while its game hands the pass to the viewer, independently of Weft");
    require(!budgetGameOriginals(Video, false, true) && !budgetGameOriginals(Desktop, false, true) && !budgetGameOriginals(-1, false, true),
            "a game handoff cannot budget video, desktop or an unidentified source");
    require(!DirectPassCost{cyber, 45.086}.fits(cyber, 165.0, 2.0) && !DirectPassCost{}.fits(cyber, 165.0, 28.60),
            "the Gamescope sample exceeds a refresh and a weave already over budget admits no probe");
    const DirectPassCost slow{cyber, 41.7}, fast{cyber, 3.4};
    require(DirectPassCost{}.fits(cyber, 165.0, 2.0) && !slow.fits(cyber, 165.0, 2.0), "one probe before a costly pass stands aside");
    require(fast.fits(cyber, 165.0, 2.0) && !fast.fits(cyber, 165.0, 2.1), "reserve the last weave time and ten percent of a refresh");
    require(!slow.fits(cyber, 60.0, 2.0) && slow.fits(cyber, 20.0, 2.0), "a new refresh rate reuses the measurement");
    require(slow.fits({8, 3840, 2160, false}, 165.0, 2.0) && slow.fits({7, 1920, 1080, false}, 165.0, 2.0) &&
                slow.fits({7, 3840, 2160, true}, 165.0, 2.0), "a new game's settings, size or compare gets its own cost");
    require(!DirectPassCost{}.fits(cyber, 0.0, 2.0) && !DirectPassCost{}.fits(cyber, 165.0, 0.0) &&
                !DirectPassCost{}.fits(cyber, 165.0, 5.5) && !DirectPassCost{cyber, 0.0}.fits(cyber, 165.0, 2.0),
            "originals pass through when timing is unknown, the weave spends the budget or the probe was unreadable");

    {
      const auto budget = originalBudget(101.2, 165.0, 28.49);
      require(std::fabs(budget.maxPassMs - 1000.0 / 101.2) < 0.001 && budget.maxHoldMs < 51.0,
              "explicit placement can spend one actual game period on a saturated 165 Hz display");
      require(originalBudget(10, 165, 28.49).maxPassMs < 12.13 && originalBudget(10, 30, 35).maxPassMs < 16.67,
              "a slow source cannot increase the extra work beyond two refreshes or 1/60 s");
      require(originalBudget(0, 165, 28.49).maxPassMs == 0 && originalBudget(85, 0, 28.49).maxPassMs == 0 &&
                  originalBudget(NAN, 165, 28.49).maxPassMs == 0, "missing source, display or invalid timing cannot admit a probe");
      DirectPassCost cost{};
      const auto decide = [&](double now, double age = 2.0) { return cost.forOriginal(cyber, budget, age, now, false); };
      require(decide(1.0) == PassAction::Cold && decide(1.0, 20.0) == PassAction::Stale, "only a fresh capture may start the cold probe");
      cost.measured(cyber, 25.07, 1.0);
      require(decide(1.1) == PassAction::Budget && decide(1.26) == PassAction::Warm, "the weight upload does not veto a warm sample");
      cost.measured(cyber, 8.83, 1.30);
      require(decide(1.31) == PassAction::Warm, "one warm sample alone cannot change the visible stream");
      cost.measured(cyber, 8.03, 1.34);
      require(decide(1.35) == PassAction::Edit && !cost.fits(cyber, 165.0, 28.49), "the selected half-size pass qualifies only in explicit mode");
      cost.measured(cyber, 31.0, 2.0);
      require(decide(6.99) == PassAction::Budget && decide(7.01) == PassAction::Retry,
              "a contention spike returns to raw originals with bounded rechecks");
      cost.measured(cyber, 23.8, 7.02);
      require(decide(7.9) == PassAction::Budget, "a native-size pass over budget stays raw");
      cost.measured(cyber, 0.0, 8.0);
      require(decide(88.0) == PassAction::Timing && !submits(decide(88.0)), "an unreadable timestamp cannot qualify");
      OriginalTimeline stream;
      stream.editedAt = 5.0;
      require(stream.hold(5.03, budget.maxHoldMs) && !stream.hold(5.065, budget.maxHoldMs), "only a short stall may hold the last edited original");
      stream.fallback(5.065);
      require(!stream.active() && stream.admit(PassAction::Edit, 7.0) == PassAction::Budget &&
                  stream.admit(PassAction::Edit, 10.07) == PassAction::Retry, "a timeout latches raw and requalifies with a hidden probe");
    }
    {
      frame_trace::OriginalPresents shown;
      frame_trace::Presented p;
      const auto t = frame_trace::Clock::now();
      p.capture = {1, t, true};
      shown.observe(p);
      p.at = t, p.usesGenerated = true;
      shown.observe(p);
      require(shown.edited == 0, "a failed present or an FG view cannot claim an edited original");
      p.usesGenerated = false, p.capture.neuralEdited = false;
      shown.observe(p);
      p.capture = {2, t, true};
      shown.observe(p);
      shown.observe(p);
      require(shown.raw == 1 && shown.edited == 1, "hidden probe inputs count as raw; redraws count once");
    }

    /* the sections: the desktop's, the videos', the viewer's games' and a game's own over those */
    require(sectionOf(Desktop) == "desktop" && sectionOf(Video) == "video" && sectionOf(Game) == "viewer" && sectionOf(Game, "730390") == "viewer:730390",
            "the sections' names");
    const std::string file = "[default]\nenabled = 1\npreset = overdrive\nmodel_resolution = 0.333\n\n[730390]\nenabled = 1\nstyle = cinematic\n\n"
                             "[desktop]\nenabled = 1\npreset = light\nhistory = still\nfar_mask = 0.25\n\n[viewer]\nenabled = 1\nmodel_resolution = 0.5\n\n"
                             "[viewer:730390]\nstyle = natural\nmodel = mine\n";
    /* RULE 1: nothing of a game's in-game section, nor of [default], reaches the desktop, a video or a game through the viewer */
    const Settings desktop = parse(file, "desktop"), video = parse(file, "video"), games = parse(file, "viewer"), raji = parse(file, "viewer:730390");
    require(desktop.enabled && desktop.own && desktop.preset == 0 && desktop.history == 2 && std::fabs(desktop.farMask - 0.25f) < 1e-6f && desktop.style == 0 &&
                std::fabs(desktop.modelResolution - 0.5f) < 1e-6f,
            "the desktop's own settings, and nothing of [default]");
    require(!video.enabled && !video.own && video.preset == 2, "a section never written is off, with the module's own defaults");
    require(games.enabled && std::fabs(games.modelResolution - 0.5f) < 1e-6f && games.style == 0, "every game through the viewer");
    require(raji.enabled && raji.own && raji.style == 1 && raji.model == "mine" && std::fabs(raji.modelResolution - 0.5f) < 1e-6f,
            "a game's own over [viewer]: its style and model, [viewer]'s resolution, and not the in-game section's style");
    /* what the module is handed: the section's lines, and the viewer's own word after them */
    const std::string lines = moduleLines(file, "viewer:730390", "ours:730390");
    const std::string standardArea = "foveated = 1\nfoveated_follow = depth\nfoveated_faces = 1\npass1_coverage = area\n";
    require(effectiveFields(lines) == effectiveFields(standardArea + "enabled = 1\nmodel_resolution = 0.5\nstyle = natural\nmodel = mine\nmodel_interval = 1\naside = ours:730390\n"), "the module's lines: " + lines);
    {
      std::string viewer = lines;
      weftneural::applyModelScale(viewer, weftneural::modelScale(1920, 1080));
      auto expected = effectiveFields(lines);
      expected["model_resolution"] = "1.000000";
      require(effectiveFields(viewer) == expected, "1080p uses the full model without changing look, passes or history");
      const std::string saved = file + "[730390@wide]\nmodel_resolution = 0.667\npass2_scale = 0.5\n";
      auto handoff = [&] { return handoffModuleLines(saved, "730390", "wide", raji, "", false); };
      auto original = handoff();
      auto runtime = original;
      weftneural::applyModelScale(runtime, weftneural::modelScale(5120, 1440));
      auto fields = effectiveFields(runtime);
      require(std::abs(std::stod(fields["model_resolution"]) - 0.53033) < 1e-5 &&
                  fields["pass2_scale"] == "0.5" && fields["history"] == "flow", "wide handoff and explicit second pass");
      auto manual = handoff();
      require(!weftneural::applyModelScale(manual, 0.f) && manual == original &&
                  effectiveFields(manual).at("model_resolution") == "0.667", "manual restores the monitor override");
    }
    require(effectiveFields(moduleLines("[desktop]\nenabled = 1\naside = forged\n", "desktop")) == effectiveFields(standardArea + "enabled = 1\nmodel_interval = 1\n"), "an `aside` in the file is not the viewer's word");
    {
      const std::string inherited = "[default]\nviewer_reuse_edits = 1\nmodel_interval = 4\n"
                                    "[viewer]\nenabled = 1\nviewer_reuse_edits = 1\nmodel_resolution = 0.5834\n"
                                    "[viewer:1091500]\nstyle = natural\nfoveated_follow = depth\nfoveated_near = 1\n"
                                    "[viewer@CRT]\nviewer_reuse_edits = 0\n[viewer:730390@CRT]\nviewer_reuse_edits = 1\n";
      require(neuralown::writeWhole(inherited), "install a fixture in the temporary home");
      require(read("viewer:1091500").reuseEdits && !read("viewer:1091500@CRT").reuseEdits && read("viewer:730390@CRT").reuseEdits,
              "game inheritance, monitor override and the game's override on that monitor");
      require(read("video").reuseEdits && !read("desktop").reuseEdits && !togglePreference("1091500", kReuseEditsKey),
              "other content and in-game settings are independent");
      require(togglePreference("viewer:1091500", kReuseEditsKey) && !read("viewer:1091500").reuseEdits && read("viewer").reuseEdits &&
                  read("viewer:1091500").style == 1 && read("viewer:1091500").enabled,
              "switching off the inherited preference changes only this game");
      std::string written;
      require(neuralown::readFile(neuralown::configPath(), &written) && written.find("model_resolution = 0.5834\n") != std::string::npos &&
                  written.find("foveated_near = 1\n") != std::string::npos && neuralown::parse(written, "").modelInterval == 4 &&
                  moduleLines(written, "viewer:1091500").find("model_interval = 1\n") != std::string::npos,
              "switching off restores the interval and preserves model, foveation and in-game fields");
      require(starting(Video).reuseEdits && startingOn(Video, 3840, 2160).reuseEdits &&
              !starting(Game).reuseEdits && !starting(Desktop).reuseEdits && !starting(Video, false).reuseEdits,
              "first-use reuse defaults are scoped to video");
      for (const std::string model : {"official", "neural-re-detailer"}) {
        auto settings = "[video]\nmodel = " + model + "\n";
        require(effectiveFields(moduleLines(settings, "video@CRT")).at("model_interval") == "2", "fresh video reuses edits");
        settings += "viewer_reuse_edits = 0\n";
        require(!parse(settings, "video@CRT").reuseEdits && effectiveFields(moduleLines(settings, "video@CRT")).at("model_interval") == "1",
                "an explicit opt-out wins on both models");
      }
      require(togglePreference("video@CRT", kReuseEditsKey) && !read("video@CRT").reuseEdits && !read("video@CRT").enabled && !read("video@CRT").own,
              "opting out before first use keeps the page off and its first-use defaults available");
      require(::unlink(neuralown::configPath().c_str()) == 0, "remove the fixture");
    }
    {
      const std::string base = "[default]\nfoveated_contrast = 1\nfoveated = 1\nfoveated_follow = depth\n"
                               "[viewer]\nfoveated = 1\nfoveated_follow = depth\nfoveated_faces = 0\nmodel_resolution = 0.5834\n"
                               "[viewer:1091500]\nstyle = natural\n";
      const auto wide = moduleLines("", "viewer@WIDE", "", true, nullptr, neuralfovea::Head);
      require(wide.find("foveated = 1") != std::string::npos && wide.find("foveated_follow = depth") != std::string::npos,
              "start ultrawide viewers with depth and faces");
      for (const int screen : {-1, int(neuralfovea::Depth), int(neuralfovea::Head)}) {
        auto settings = wide;
        const bool head = configureWideFocus(settings, "0.5.29.3", screen, true, true);
        const std::string expected = screen < 0 ? "off" : screen == neuralfovea::Head ? "head" : "center";
        require(head == (screen == neuralfovea::Head) && effectiveFields(settings).at("foveated_wide_focus") == expected,
                "ultrawide focus respects the actual display and its camera preference");
      }
      auto legacy = wide;
      require(!configureWideFocus(legacy, "0.5.29.2", neuralfovea::Head, true, true) && legacy == wide,
              "older plugins keep depth without requesting extra angles");
      require(!configureWideFocus(legacy, "0.5.30", neuralfovea::Head, true, false) &&
              !configureWideFocus(legacy, "0.5.30", neuralfovea::Head, false, true), "respect whole passes and other modes");
      bool wideDepth = false;
      moduleLines("[viewer@WIDE]\nfoveated_follow = depth\n", "viewer@WIDE", "", true, &wideDepth, neuralfovea::Head);
      require(wideDepth, "a saved depth choice still requests a depth map");
      moduleLines("[viewer@WIDE]\nfoveated_follow = head\n", "viewer@WIDE", "", true, &wideDepth, neuralfovea::Head);
      require(!wideDepth, "an explicit head-only profile still wins");
      const std::string contrastLine = "foveated_contrast = 1\n";
      const std::string monitor = "viewer:1091500@CRT";
      require(neuralown::writeWhole(base), "install the depth fixture");
      require(!read(monitor).contrast && moduleLines(base, monitor, "", true).find(kContrastKey) == std::string::npos,
              "contrast defaults off, even with a game-layer opt-in");
      require(!togglePreference("1091500", kContrastKey) && togglePreference("viewer", kContrastKey) && read(monitor).contrast,
              "the viewer preference is inherited for each game and monitor");
      std::string optedIn;
      require(neuralown::readFile(neuralown::configPath(), &optedIn) &&
                  moduleLines(optedIn, monitor, "", true).find(contrastLine) != std::string::npos &&
                  moduleLines(optedIn, monitor, "", false).find(kContrastKey) == std::string::npos,
              "Depth supports contrast in a legacy profile with faces off, and an old viewer module never gets the option");
      require(moduleLines(optedIn + "[viewer:1091500@CRT]\nfoveated_follow = motion\n", monitor, "", true).find(contrastLine) != std::string::npos &&
                  moduleLines(optedIn + "[viewer:1091500@CRT]\nfoveated_follow = middle\n", monitor, "", true).find(kContrastKey) == std::string::npos &&
                  moduleLines(optedIn + "[viewer:1091500@CRT]\nfoveated = 0\n", monitor, "", true).find(kContrastKey) == std::string::npos,
              "turning off Depth or foveation suppresses the option without changing the preference");
      require(togglePreference(monitor, kContrastKey) && !read(monitor).contrast && !read(monitor).own && read("viewer:1091500").contrast,
              "an off override on this monitor leaves the other monitor and inherited fields alone");
      std::string after;
      require(neuralown::readFile(neuralown::configPath(), &after) && after.find("model_resolution = 0.5834\n") != std::string::npos &&
                  parse(after + "[viewer:1091500]\nstyle = cinematic\n", monitor).style == 2 &&
                  moduleLines(after, monitor, "", true).find(kContrastKey) == std::string::npos,
              "contrast does not copy or freeze inherited fields");
      const std::string handed = "[default]\nfoveated = 1\nfoveated_follow = motion\nfoveated_contrast = 1\n"
                                 "[1091500@CRT]\nfoveated_follow = depth\nfoveated_faces = 0\n";
      const Settings viewerChoice = parse(optedIn, monitor);
      bool depthDemand = false;
      moduleLines(optedIn, monitor, "", true, &depthDemand);
      require(depthDemand, "a flat viewer supplies the same depth foveation as a stereo viewer");
      handoffModuleLines(handed, "1091500", "other", viewerChoice, "", true, &depthDemand);
      require(depthDemand, "a legacy motion look requests depth after viewer handoff");
      handoffModuleLines(handed, "1091500", "CRT", viewerChoice, "", false, &depthDemand);
      require(depthDemand, "a handed-off depth look requests a map even without contrast");
      Settings restyled = viewerChoice;
      wear(restyled, {{"style", "cinematic"}});
      require(restyled.contrast && restyled.style == 2 && parse(withSection(optedIn, monitor, restyled), monitor).contrast,
              "changing looks leaves the contrast preference inherited");
      require(handoffModuleLines(handed, "1091500", "CRT", viewerChoice, "", true).find(contrastLine) != std::string::npos &&
                  handoffModuleLines(handed, "1091500", "other", viewerChoice, "", true).find(contrastLine) != std::string::npos &&
                  handoffModuleLines(handed, "1091500", "CRT", viewerChoice, "", false).find(kContrastKey) == std::string::npos &&
                  handoffModuleLines(handed, "1091500", "CRT", parse(after, monitor), "", true).find(kContrastKey) == std::string::npos,
              "offload honors the viewer opt-in and the handed-off mode on this monitor, independently of the face detector");
      require(::unlink(neuralown::configPath().c_str()) == 0, "remove the contrast fixture");
    }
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
    require(installedModuleVersion() == "0.3.0" && !supportsContrast(installedModuleVersion()) && !supportsContrast("0.5.20"),
            "older modules do not advertise contrast");
    put(folder + "/plugin.conf", "id = neural\nabi = 1\nversion = 0.5.21\nviewer = viewer.so\n");
    require(supportsContrast(installedModuleVersion()) && supportsContrast("0.6.0"), "0.5.21 and later support contrast");
    setenv("SPATIALHUB_NEURAL_VIEWER", (folder + "/alternate.so").c_str(), 1);
    put(folder + "/alternate.so", "x");
    require(!supportsContrast(installedModuleVersion()), "a neighboring manifest must name this module to advertise contrast");
    unsetenv("SPATIALHUB_NEURAL_VIEWER");

    /* what a running viewer's module says */
    require(!statusNow().found, "no viewer runs");
    {
      auto s = parseStatus("pid = 101\ncontent = game\nenabled = 1\nnetwork = ready\nran = 20\nlast_ran = 0.02\n");
      auto c = parseClaim("pid = 101\ncontent = viewer\noutput = DP-4\napp = 123\nwants = 1\nviewer_pci = 0000:03:00.0\n");
      require(activeGamePass(s,c,"123","DP-4"), "running viewer on this game and output");
      require(!activeGamePass(s,c,"321","DP-4") && !activeGamePass(s,c,"123","DP-2"), "do not borrow another game's or output's viewer");
      s.age = 2.99;
      require(!activeGamePass(s,c,"123","DP-4"), "ignore stale passes");
      s.age = 0; s.aside = "in game";
      require(!activeGamePass(s,c,"123","DP-4"), "a viewer standing aside is not running the model");
      s.aside.clear(); c.pid++;
      require(!activeGamePass(s,c,"123","DP-4"), "ignore another viewer process");
    }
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

    /* (2.7.5) the look: a [desktop] section with the grade and the local values parses and survives a write */
    {
      require(Settings{}.modelResolution == 0.5f, "the default resolution is half the picture");
      const std::string text = "[desktop]\nenabled = 1\npreset = light\nlocal_tone = 0.90\nskin_structure = 0.30\ngrade_shadows = 0.40\n"
                               "grade_warmth = -0.25\ncolor_strength = 0.50\nexposure = 2\nauto_mask = 0\nmodel_resolution = 0.667\nhistory = still\n";
      const Settings d = parse(text, "desktop");
      require(d.enabled && d.own && d.preset == 0 && std::fabs(d.intensity - 0.45f) < 1e-4f, "the preset line sets the strength");
      require(std::fabs(d.tone - 0.90f) < 1e-4f && std::fabs(d.structure - 0.25f) < 1e-4f && std::fabs(d.skin - 0.30f) < 1e-4f, "the local values after the preset");
      require(presetOf(d) == -1, "a value moved on its own: no preset");
      require(std::fabs(d.gradeShadows - 0.40f) < 1e-4f && std::fabs(d.gradeWarmth + 0.25f) < 1e-4f && std::fabs(d.colorStrength - 0.5f) < 1e-4f, "the grade");
      require(std::fabs(d.exposure - 2.0f) < 1e-4f && !d.autoMask, "exposure and mask");
      const Settings again = parse(withSection(text, "desktop", d), "desktop");
      require(look(again) == look(d), "the look survives a write");
      require(parse(withSection(text, "desktop", d), "video").own == false, "the video's section was not touched");
      Settings ref;
      take(ref, {{"preset", "reference"}});
      require(presetOf(ref) == 2 && ref.skin < 0.0f, "reference is a preset");
      /* a profile over the defaults: what it does not say is the default, not what was worn before */
      Settings worn = d;
      wear(worn, {{"preset", "overdrive"}});
      require(worn.enabled && worn.own && worn.gradeShadows == 0.0f && worn.colorStrength == 1.0f && worn.autoMask && worn.exposure == 1.0f, "a profile resets the grade");
      require(presetOf(worn) == 3 && worn.modelResolution == 0.5f, "the profile's strength");
      /* a shipped look keeps the page's cost and source settings */
      Settings page;
      page.enabled = true, page.modelResolution = 0.667f, page.history = 2, page.farMask = 0.3f, page.model = "mine";
      wear(page, {{"preset", "remix"}, {"grade_contrast", "0.5"}, {"model_resolution", "1"}, {"history", "0"}, {"far_mask", "0"}, {"model", "other"}, {"passes", "3"}}, true);
      require(page.enabled && page.modelResolution == 0.667f && page.history == 2 && page.farMask == 0.3f && page.model == "mine", "a shipped look keeps resolution and history");
      const std::string legacy = "[desktop]\nmodel_interval = 2\nedit_cache = 1\n";
      require(!parse(legacy, "desktop").reuseEdits && effectiveFields(moduleLines(legacy, "desktop")) == effectiveFields(standardArea + "model_interval = 1\n"),
              "legacy intervals and cache aliases do not opt in");
      Settings cached = starting(Desktop, true);
      const std::string saved = withSection(legacy, "desktop", cached);
      require(saved.find("model_interval = 1\n") != std::string::npos && saved.find("viewer_reuse_edits = 1\n") != std::string::npos,
              "a panel save keeps the legacy interval at one and stores the opt-in separately");
      bool normalized = false;
      const std::string fixed = neuralown::withFixedLines(saved + "model_interval = 3\n", &normalized);
      const std::string runtime = moduleLines(fixed, "desktop");
      require(normalized && parse(fixed, "desktop").reuseEdits && runtime.find("model_interval = 2\n") != std::string::npos &&
                  runtime.find("model_interval = 1\n") == std::string::npos && runtime.find(kReuseEditsKey) == std::string::npos,
              "the sanitizer preserves the opt-in, and the module gets only the effective interval");
      const auto snapshot = look(cached);
      wear(cached, {{"model_interval", "3"}, {kReuseEditsKey, "0"}}, true);
      require(cached.reuseEdits, "a shipped look leaves the page's cache choice");
      wear(cached, {{"model_interval", "3"}});
      require(!cached.reuseEdits, "a legacy look uses the default even after an opted-in look");
      wear(cached, snapshot);
      require(cached.reuseEdits, "a user look restores explicit reuse");
      Settings off;
      off.history = 0;
      require(parse(withSection("", "desktop", off), "desktop").history == 1, "(3.2) the history is never written off");
      const Status measured = parseStatus("pid = 1\nmodel_interval = 2\ncached = 40\ncache_ms = 0.75\ncache_dropped = 0.1\n");
      require(measured.modelInterval == 2 && measured.cached == 40 && std::fabs(measured.cacheMs - 0.75) < 1e-9 && std::fabs(measured.cacheDropped - 0.1) < 1e-9,
              "the module's cache numbers");
      // (2.7.7) the passes: read, written, kept by a shipped look, and what each took
      {
        Settings two;
        two.passes = 2, two.passScale[1] = 0.5f, two.passIntensity[1] = 1.5f, two.passPreset[1] = 0;
        const Settings back = parse(withSection("", "video", two), "video");
        require(back.passes == 2 && back.passScale[1] == 0.5f && std::fabs(back.passIntensity[1] - 1.5f) < 1e-4f && back.passPreset[1] == 0 && back.passPreset[2] == -1,
                "two passes, the second's size, strength and look, written and read back");
        require(withSection("", "video", Settings{}).find("pass2_preset = first") != std::string::npos && parse("[video]\npasses = 7\n", "video").passes == 3,
                "«as the first» is written as a word the module ignores, and the count is held to 1..3");
        Settings mine = two;
        wear(mine, {{"passes", "1"}}, true);
        require(mine.passes == 2 && mine.passScale[1] == 0.5f, "a shipped look leaves the page's passes");
        // (3.1) a later pass's own style, tone and structure, after its preset; following the first, the first's own values
        Settings own3 = two;
        neuralown::Later l = neuralown::laterOwnFrom(firstOf(own3));
        l.preset = 4, l.style = 1, l.tone = -1.0f, l.structure = 1.25f;
        setLater(own3, 2, l);
        const std::string text3 = withSection("[video]\npass3_local_structure = 0.10\n", "video", own3);
        require(text3.find("pass3_preset = remix") < text3.find("pass3_local_structure = 1.25") && text3.find("pass3_style = natural") != std::string::npos &&
                    text3.find("pass3_local_tone = " + neuralown::twoDecimals(neuralown::kPresets[4].tone)) != std::string::npos && text3.find("0.10") == std::string::npos,
                "the third pass's own look, in the module's order: " + text3);
        const Settings back3 = parse(text3, "video");
        require(back3.passStyle[2] == 1 && std::fabs(back3.passStructure[2] - 1.25f) < 1e-4f && back3.passPreset[2] == 4 &&
                    !neuralown::laterOwn(laterOf(Settings{}, 1)),
                "read back; a page never set follows the first");
        Settings keep3 = back3;
        wear(keep3, {{"pass3_style", "cinematic"}}, true);
        require(keep3.passStyle[2] == 1, "a shipped look leaves the page's pass looks too");
        // another screen's section under the 3D monitor's: its second pass follows its own first, never the monitor's own pass
        Settings monitor = two;
        neuralown::Later m = neuralown::laterOwnFrom(firstOf(monitor));
        m.tone = 1.9f;
        setLater(monitor, 1, m);
        const std::string screens = withSection(withSection("", "video", monitor), "video@DP-2", Settings{});
        require(parse(screens, "video@DP-2").passTone[1] == 1.0f && !neuralown::laterOwn(laterOf(parse(screens, "video@DP-2"), 1)),
                "another screen that follows the first does not take the monitor's pass");
        const Status each = parseStatus("pid = 1\npasses = 2\npass_ms = 9.5\npass_each_ms = 4.000,5.000,0.000\n");
        require(each.passes == 2 && std::fabs(each.passEachMs[1] - 5.0) < 1e-9 && std::fabs(each.passMs - 9.5) < 1e-9, "the module's time per pass");
        require(versionAtLeast("0.3.1", 0, 3, 1) && !versionAtLeast("0.3.0", 0, 3, 1) && versionAtLeast("0.4", 0, 3, 1) && !versionAtLeast("x", 0, 3, 1), "versions");
      }

      require(presetOf(page) == 4 && std::fabs(page.gradeContrast - 0.5f) < 1e-4f, "and puts its look");
    }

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
    /* Two games: a hold from the other app must not stand this game's viewer aside. */
    put(root + "/state/neural-status-99", "pid = 99\napp = 730390\nclosing = 0\nholding = 1\n");
    require(inGame("730390", 99) == "ours:730390", "the matching game holds");
    require(inGame("1091500", 100).empty(), "a different game's hold does not carry through the short cache");
    put(root + "/state/neural-status-100", "pid = 100\napp = 1091500\nclosing = 0\nholding = 1\n");
    require(inGame("730390", 99) == "ours:730390", "the first game still holds after the second starts");
    require(inGame("1091500", 100) == "ours:1091500", "the second game has its own hold");
    require(inGame("730390", 99) == "ours:730390", "returning to the first game reads its own hold");
    require(!inGame("", 0).empty(), "without an app key the global guard still sees a game hold");
    system(("rm -rf '" + root + "'").c_str());
    /* (2.7.5) per screen and one screen at a time */
    {
      const std::string crt = "SNY-0abc-12345678";
      require(sectionOf(Video, {}, crt) == "video@" + crt && sectionOf(Game, "730390", crt) == "viewer:730390@" + crt, "screen section names");
      require(screenOf("viewer:730390@" + crt) == crt && baseOf("viewer:730390@" + crt) == "viewer:730390" && screenOf("video").empty(), "screen of a section");
      Settings odyssey = starting(Video);
      odyssey.enabled = true, odyssey.intensity = 1.4f;
      require(write("video", odyssey), "write the 3D monitor's videos");
      Settings onCrt = read(sectionOf(Video, {}, crt));
      require(!onCrt.enabled && !onCrt.own && std::fabs(onCrt.intensity - 1.4f) < 0.01f, "another screen takes the look, never the switch");
      Settings first = startingOn(Video, 1600, 1200);
      require(first.modelResolution < 1.0f && 1600.0 * first.modelResolution * 1200.0 * first.modelResolution <= 1.2e6, "the CRT's first size fits its refresh");
      first.enabled = true;
      /* (2.7.7) the file keeps both switches: which one runs is decided while the viewers run */
      require(write(sectionOf(Video, {}, crt), first), "write the CRT's");
      require(read("video").enabled && read(sectionOf(Video, {}, crt)).enabled && read(sectionOf(Video, {}, crt)).own, "the other screen's switch stays");
    }
    /* (2.7.7) one screen at a time, while the viewers run: the claims and their holder */
    {
      const auto claim = [](long pid, const std::string &output, int content, bool wants, double since) {
        Claim c;
        c.pid = pid, c.output = output, c.name = output, c.content = content, c.wants = wants, c.since = since;
        return c;
      };
      const Claim desk = claim(100, "DP-4", Desktop, true, 10.0);
      require(holderOf({}) == 0, "nobody: no holder");
      require(holderOf({desk}) == 100, "the desktop alone holds it");
      require(holderOf({claim(100, "DP-4", Desktop, false, 10.0)}) == 0, "never on by itself: a desktop switched off does not hold it");
      require(holderOf({desk, claim(200, "DP-2", Video, true, 50.0)}) == 200, "a video on the other screen takes it from the desktop");
      require(holderOf({desk, claim(200, "DP-2", Video, false, 50.0)}) == 100, "a video the user did not switch on leaves it where it is");
      require(holderOf({desk, claim(200, "DP-2", Video, true, 50.0), claim(300, "DP-4", Game, true, 60.0)}) == 200,
              "the one that had a video keeps it while a game starts elsewhere");
      require(holderOf({desk, claim(300, "DP-4", Game, true, 40.0), claim(200, "DP-2", Video, true, 50.0)}) == 300,
              "the one that had the game keeps it, whatever screen it is on");
      require(holderOf({desk, claim(200, "DP-2", Video, true, 50.0)}) == 200 && holderOf({desk}) == 100, "the video ends: back to the desktop");
      /* the files: written, read back, gone with their viewer */
      require(system(("mkdir -p '" + neuralswitch::stateDir() + "'").c_str()) == 0, "mkdir state");
      Claim mine = claim((long)::getpid(), "DP-2", Video, true, wallSeconds());
      mine.screen = "SNY-0abc-12345678", mine.app = "";
      require(writeClaim(mine), "write a claim");
      std::vector<Claim> now = claimsNow();
      require(now.size() == 1 && now[0].pid == mine.pid && now[0].output == "DP-2" && now[0].content == Video && now[0].wants &&
                  std::fabs(now[0].since - mine.since) < 0.01 && now[0].screen == mine.screen, "the claim reads back");
      require(claimOn(now, "DP-2") && !claimOn(now, "DP-4") && !claimOn(now, ""), "the claim on a screen");
      require(elsewhereFor(now[0]) == std::string(kElsewhere) + "DP-2", "the word for standing aside");
      Claim dead = claim(999999999, "DP-4", Desktop, true, 1.0);
      require(writeClaim(dead) && claimsNow().size() == 1, "a claim of a process that is gone does not count");
      dropClaim(mine.pid), dropClaim(dead.pid);
      require(claimsNow().empty(), "dropped");
      system(("rm -rf '" + root + "'").c_str());
    }
    {   // (2.7.11) the preview line's other side on a viewer's page: read, written, handed to the module, kept by a profile
      using namespace neuralviewer;
      Settings s = starting(Video);
      s.enabled = true, s.compareModel = "neural-re-detailer", s.compareSwap = true;
      const std::string text = withSection("", "video", s);
      const Settings back = parse(text, "video");
      require(back.compareModel == "neural-re-detailer" && back.compareSwap, "a model on the other side: " + text);
      require(moduleLines(text, "video").find("compare_model = neural-re-detailer\n") != std::string::npos &&
                  moduleLines(text, "video").find("compare_swap = 1\n") != std::string::npos,
              "the module gets it");
      const Settings again = parse(text, "video@DEL-1");
      require(again.compareModel == "neural-re-detailer", "another screen takes it from the 3D monitor's until it has its own");
      // (3.0.32) models only: 2.7.11's look on the other side is not handed to the module and is dropped when the page is written again
      const std::string old = text + "compare_look = Intenso\nvs.preset = overdrive\nvs.model = official\n";
      require(parse(old, "video").preset == back.preset && parse(old, "video").compareModel == "neural-re-detailer", "an old look counts for nothing: " + old);
      require(moduleLines(old, "video").find("compare_look") == std::string::npos && moduleLines(old, "video").find("vs.") == std::string::npos,
              "nor reaches the module: " + moduleLines(old, "video"));
      const std::string rewritten = withSection(old, "video", parse(old, "video"));
      require(rewritten.find("compare_look") == std::string::npos && rewritten.find("vs.") == std::string::npos && rewritten.find("compare_model = neural-re-detailer") != std::string::npos,
              "and is gone once written again: " + rewritten);
      Settings worn = back;
      wear(worn, {{"preset", "light"}});
      require(worn.compareModel == "neural-re-detailer" && worn.compareSwap, "a profile put on the page leaves its compare as it was");
      require(withSection("", "desktop", starting(Desktop)).find("compare_") == std::string::npos, "never written where never chosen");
    }
    std::printf("test_neural_viewer: ok\n");
    return 0;
  } catch (const std::exception &e) {
    std::fprintf(stderr, "test_neural_viewer: FAILED: %s\n", e.what());
    return 1;
  }
}
