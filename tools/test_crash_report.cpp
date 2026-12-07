/* test_crash_report.cpp — (3.0.56) Smoke when a game dies (src/crash_report.h, capa/crash_timeline.h), the part that does not read
   the machine: the timeline's parsing, the classification of recorded endings (crash signal, GPU fault, lost device, frozen picture,
   abrupt end after a change, death at start, and the normal quits that must stay quiet), the suspect and its action, the steps,
   the anonymiser over sample log text, the record's file, the draft and the «New issue» address with its length limit.
   g++ -std=c++17 -O1 -Wall -Isrc tools/test_crash_report.cpp src/util.cpp src/monitor.cpp -ldl -o /tmp/test-crash-report && /tmp/test-crash-report */
#include "crash_report.h"

#include <cstdio>

static int failures = 0;
#define CHECK(c, what)                                         \
  do {                                                         \
    if (!(c)) {                                                \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, what); \
      failures++;                                              \
    }                                                          \
  } while (0)

using crashline::Event;
using namespace crashreport;

static const double T0 = 1765100000.0;
static Event ev(double dt, long pid, const char *kind, const std::string &text) { return {T0 + dt, pid, kind, text}; }

/* a run: launched at T0, the layer in pid 500, ended at T0 + end */
static Facts run(std::vector<Event> extra, double end, int code, int sig = 0) {
  Facts f;
  f.appid = "4242", f.game = "StandIn.exe", f.launchedAt = T0, f.endedAt = T0 + end;
  f.exit.code = code, f.exit.signaled = sig != 0, f.exit.signal = sig, f.exit.seconds = end;
  f.timeline = {ev(0, 100, "launch", "StandIn.exe (app 4242)"), ev(0.1, 100, "options", "layer, weft, mako-loaded"),
                ev(2, 500, "device", "NVIDIA GeForce RTX 4090"), ev(2.2, 500, "layers", "mako, neural-plugin"),
                ev(2.5, 500, "swapchain", "2560x1440 FIFO")};
  f.timeline.insert(f.timeline.end(), extra.begin(), extra.end());
  return f;
}

int main() {
  /* ---- the timeline ---- */
  {
    const std::string t = "1765100000.250 500 device NVIDIA GeForce RTX 4090\n"
                          "garbage line\n"
                          "1765100001.000 500 swapchain 2560x1440 FIFO\n"
                          "1765100002.5 100 session none -> full3d\n"
                          "notanumber 1 x y\n";
    const std::vector<Event> v = crashline::parse(t);
    CHECK(v.size() == 3, "three good lines, two bad ones skipped");
    CHECK(v.size() == 3 && v[0].pid == 500 && v[0].kind == "device" && v[0].text == "NVIDIA GeForce RTX 4090", "fields");
    CHECK(v.size() == 3 && v[2].text == "none -> full3d", "the text keeps its spaces");
    std::string many;
    for (int i = 0; i < 1000; i++) many += std::to_string(1765100000 + i) + ".000 1 swapchain n" + std::to_string(i) + "\n";
    const std::vector<Event> r = crashline::parse(many, 50);
    CHECK(r.size() == 50 && r.back().text == "n999" && r.front().text == "n950", "a ring buffer: the last ones stay");
  }

  /* ---- endings that must stay quiet ---- */
  {
    Facts f = run({ev(5, 500, "feature", "depth-copy started"), ev(300, 500, "device-closed", "")}, 301, 0);
    CHECK(classify(f).kind == Kind::None, "a clean quit");
    f = run({ev(5, 500, "feature", "depth-copy started")}, 301, 0);
    CHECK(classify(f).kind == Kind::None, "exit 0 without closing the device (many games do) and nothing changed lately: quiet");
    f = run({ev(290, 100, "session", "full3d -> none"), ev(295, 500, "device-closed", "")}, 300, 0);
    CHECK(classify(f).kind == Kind::None, "a change just before a clean quit is not a crash");
    f = run({ev(60, 500, "stall", "12 s"), ev(75, 500, "resume", "15 s"), ev(200, 500, "device-closed", "")}, 201, 0);
    CHECK(classify(f).kind == Kind::None, "a loading screen that froze and came back");
    f = run({ev(60, 500, "stall", "30 s"), ev(95, 500, "device-closed", "")}, 96, 0);
    CHECK(classify(f).kind == Kind::None, "frozen while minimised, then quit cleanly");
    f = run({}, 400, 1);
    CHECK(classify(f).kind == Kind::None, "a non-zero exit after a long run with nothing else: not enough");
  }

  /* ---- a crash signal right after our feature started ---- */
  {
    Facts f = run({ev(40, 500, "feature", "hud-mask started")}, 43, 0, SIGSEGV);
    const Verdict v = classify(f);
    CHECK(v.kind == Kind::CrashSignal && v.confidence == 3, "SIGSEGV is a crash");
    CHECK(v.cause == "it crashed with SIGSEGV", v.cause.c_str());
    CHECK(v.suspect == "hud-mask" && v.action == "smoke-off", "the HUD mask, 3 s before: suspect, and Smoke can switch it off");
    CHECK(v.suspectWhat.find("3 s before the end") != std::string::npos, v.suspectWhat.c_str());
    CHECK(std::find(v.others.begin(), v.others.end(), "neural-plugin") != v.others.end(), "the neural plugin is listed as present");
    CHECK(std::find(v.active.begin(), v.active.end(), "weft") != v.active.end(), "Weft is listed as active");
    CHECK(v.suspect != "neural-plugin", "never the neural plugin");
    const std::string st = steps(f, v);
    CHECK(st.rfind("1. Launched StandIn.exe (app 4242).", 0) == 0, st.c_str());
    CHECK(st.find("00:40 SpatialHub's HUD mask started working.") != std::string::npos, st.c_str());
    CHECK(st.find("00:43 The game died: it crashed with SIGSEGV.") != std::string::npos, st.c_str());
  }
  {
    Facts f = run({}, 90, 134);   /* a launcher shell's «exit 128+6» */
    const Verdict v = classify(f);
    CHECK(v.kind == Kind::CrashSignal && v.cause == "it crashed with SIGABRT", "128+6 from a shell is SIGABRT");
    CHECK(v.suspect.empty() && v.action.empty(), "nothing changed lately: no suspect, no action");
    f = run({ev(10, 500, "feature", "depth-copy started")}, 600, 0, SIGSEGV);
    CHECK(classify(f).suspect.empty(), "a feature that started ten minutes before is not the suspect");
    f = run({}, 300, 0);
    f.coredumps = "Sun 2026-12-07 12:43:55 CET 500 1000 1000 SIGSEGV present /usr/bin/x 1.2M\n";
    CHECK(classify(f).kind == Kind::CrashSignal, "a core dump of the game's process");
  }

  /* ---- the card ---- */
  {
    Facts f = run({ev(100, 500, "feature", "depth-copy started")}, 130, 0, SIGKILL);
    f.kernelGpu = "[12345.6] NVRM: Xid (PCI:0000:01:00): 79, pid=500, GPU has fallen off the bus.\n";
    const Verdict v = classify(f);
    CHECK(v.kind == Kind::GpuFault && v.cause.find("Xid 79") != std::string::npos, v.cause.c_str());
    f = run({ev(100, 500, "smoke", "hud-mask off: the card was lost (VK_ERROR_DEVICE_LOST) while it worked"), ev(100, 500, "device-lost", "")}, 101, 1);
    const Verdict w = classify(f);
    CHECK(w.kind == Kind::DeviceLost && w.suspect == "hud-mask" && w.action == "smoke-off", "lost device: what Smoke held responsible");
    f = run({}, 101, 1);
    f.kernelGpu = "[1.0] amdgpu 0000:03:00.0: amdgpu: ring gfx_0.0.0 timeout, signaled seq=1, emitted seq=2\n";
    CHECK(classify(f).cause.find("amdgpu ring timeout") != std::string::npos, "amdgpu");
  }

  /* ---- a frozen picture ---- */
  {
    Facts f = run({ev(120, 100, "stall", "10 s"), ev(160, 100, "frozen", "40 s")}, 160, 0, SIGKILL);
    const Verdict v = classify(f);
    CHECK(v.kind == Kind::Hang && v.confidence == 2, "frozen and killed");
    CHECK(v.cause == "the picture froze for 40 s and the game then was killed (SIGKILL)", v.cause.c_str());
    const std::string st = steps(f, v);
    CHECK(st.find("no frame for 10 s") != std::string::npos && st.find("40 s while") == std::string::npos, "the end's frozen note is said once, by the last step");
    f = run({ev(120, 100, "stall", "25 s")}, 145, 0);
    CHECK(classify(f).kind == Kind::Hang, "frozen, device never closed, ended with 0 (Steam's Stop through the launcher)");
  }

  /* ---- abrupt end after a change, and a death at start ---- */
  {
    Facts f = run({ev(200, 777, "panel", "fgw:model choice 1")}, 204, 1);
    const Verdict v = classify(f);
    CHECK(v.kind == Kind::AbruptAfterChange, "ended 4 s after a panel change");
    CHECK(v.suspect == "framegen" && v.action.empty(), "a viewer setting: suggestion only, no button");
    CHECK(v.cause.find("frame generation (Weft or MAKO) was changed in the panel") != std::string::npos, v.cause.c_str());
    f = run({ev(200, 100, "session", "3d -> full3d")}, 210, 0, SIGTERM);
    CHECK(classify(f).suspect == "session", "the 3D session changing mode");
    f = run({}, 6, 3);
    const Verdict e = classify(f);
    CHECK(e.kind == Kind::EarlyExit && e.cause == "it died 6 s after starting (exit code 3)", e.cause.c_str());
  }

  /* ---- steps: repeated swapchains together, long runs cut ---- */
  {
    std::vector<Event> x;
    for (int i = 0; i < 5; i++) x.push_back(ev(10 + i, 500, "swapchain", "1920x1080 MAILBOX"));
    Facts f = run(x, 20, 0, SIGSEGV);
    const std::string st = steps(f, classify(f));
    CHECK(st.find("recreated its swapchain 5 time(s) (last: 1920x1080 MAILBOX)") != std::string::npos, st.c_str());
    std::vector<Event> y;
    for (int i = 0; i < 40; i++) y.push_back(ev(10 + i, 777, "panel", "efx:on choice " + std::to_string(i)));
    f = run(y, 60, 0, SIGSEGV);
    const std::string s2 = steps(f, classify(f), 12);
    CHECK(s2.find("earlier events are in the attached session log") != std::string::npos, "cut, and said");
    CHECK(s2.find("choice 39") != std::string::npos && s2.find("choice 2)") == std::string::npos, "the last ones stay");
    CHECK(s2.rfind("1. Launched", 0) == 0 && s2.find("The game died") != std::string::npos, "first and last kept");
  }

  /* ---- the anonymiser, over sample log text ---- */
  {
    reportcapture::Redactor r;
    r.home = "/home/ana", r.user = "ana", r.host = "torre-de-ana";
    const std::string sample =
        "[capa] loaded from /home/ana/.local/share/spatialhub/capa.so on torre-de-ana\n"
        "[mako] profile /home/otheruser/Games/x.conf\n"
        "[usb] drive at /run/media/ana/BACKUP and /media/bob/stick\n"
        "[net] wlan0 3c:22:fb:a1:b2:c3 192.168.1.20 server 127.0.0.1 0.0.0.0\n"
        "[edid] Serial: ABC12345 · serial_number=XY-998877 · version 3.0.54 · 1920x1080\n"
        "[edid] 00ffffffffffff004c2d2c7300000000011e0104b53c22783a0000000000000000000000000000000000\n"
        "machine-id 4f1c2a9e8b7d4c3fa1e2d3c4b5a69788\n"
        "[serve] lanzando 3D por firefox | My private video title (1234abcd) · DP-4\n"
        "[serve] tarjeta puesta por org.kde.konsole | ana@torre: ~/secret (deadbeef)\n"
        "mail ana.perez@example.com token=abcdef123456 ghp_0123456789abcdefABCDEF0123\n"
        "steam 76561198000000001 NVIDIA GeForce RTX 4090 · Xid 79 · pid=500\n";
    const std::string a = anonymise(sample, r);
    CHECK(a.find("ana") == std::string::npos || a.find("(user)") != std::string::npos, "the user");
    CHECK(a.find("/home/") == std::string::npos, a.c_str());
    CHECK(a.find("otheruser") == std::string::npos && a.find("bob") == std::string::npos, "other people's homes and media");
    CHECK(a.find("torre-de-ana") == std::string::npos, "the host");
    CHECK(a.find("3c:22:fb") == std::string::npos && a.find("(mac removed)") != std::string::npos, "MAC");
    CHECK(a.find("192.168.1.20") == std::string::npos && a.find("127.0.0.1") != std::string::npos, "IP: private gone, loopback stays");
    CHECK(a.find("ABC12345") == std::string::npos && a.find("XY-998877") == std::string::npos, "serials");
    CHECK(a.find("004c2d2c73") == std::string::npos && a.find("4f1c2a9e8b7d") == std::string::npos, "EDID and machine id");
    CHECK(a.find("My private video title") == std::string::npos && a.find("(1234abcd)") != std::string::npos, "window title gone, uuid stays");
    CHECK(a.find("~/secret") == std::string::npos, "a terminal's title");
    CHECK(a.find("example.com") == std::string::npos && a.find("abcdef123456") == std::string::npos && a.find("ghp_") == std::string::npos,
          "e-mail, secret, token");
    CHECK(a.find("76561198000000001") == std::string::npos, "Steam ID");
    CHECK(a.find("version 3.0.54") != std::string::npos && a.find("1920x1080") != std::string::npos && a.find("Xid 79") != std::string::npos &&
              a.find("RTX 4090") != std::string::npos && a.find("pid=500") != std::string::npos,
          "what a report needs stays");
    if (failures) std::printf("---- anonymised ----\n%s\n", a.c_str());
  }

  /* ---- the record ---- */
  {
    Record r;
    r.id = "4242-20261207-124355", r.state = "asked", r.appid = "4242", r.game = "StandIn.exe", r.kind = "crash", r.confidence = 3;
    r.cause = "it crashed with SIGSEGV\nsecond line = with \\ backslash", r.suspect = "hud-mask", r.action = "smoke-off", r.when = 1765100000;
    const Record b = deserialise(serialise(r));
    CHECK(b.id == r.id && b.state == "asked" && b.cause == r.cause && b.confidence == 3 && b.when == r.when && b.action == "smoke-off", "round trip");
    CHECK(validId(r.id) && !validId("../x") && !validId("a/b") && !validId(""), "ids");
  }

  /* ---- the panel's settings ---- */
  {
    CHECK(settingOf("offload_weft").first == "offload" && settingOf("efx:nf:on").first == "neural-forge" && settingOf("efx:x").first == "effects", "settings");
    CHECK(panelNavigation("informe:abrir") && panelNavigation("plegar:x") && panelNavigation("integ:bug_que") && !panelNavigation("integ:mako") &&
              !panelNavigation("fgw:model"),
          "navigation is not noted");
  }

  /* ---- the draft and the address ---- */
  {
    Facts f = run({ev(40, 500, "feature", "hud-mask started")}, 43, 0, SIGSEGV);
    const Verdict v = classify(f);
    const std::string log = "===== summary =====\ncause: x\n\n===== steps =====\n" + steps(f, v) + "\n===== environment =====\n- SpatialHub 3.0.54\n\n" +
                            "===== evidence =====\n" + v.evidence + "\n===== log around the end =====\n[smoke] hud-mask held off\n[dispositivo] x\n\n" +
                            "===== timeline =====\n...\n";
    Record r;
    r.appid = "4242", r.game = "StandIn.exe", r.cause = v.cause, r.suspectWhat = v.suspectWhat;
    const Draft d = draftOf(r, log);
    CHECK(d.title == "[Smoke] StandIn.exe (app 4242): it crashed with SIGSEGV", d.title.c_str());
    CHECK(d.stepsText.rfind("1. Launched", 0) == 0 && d.stepsText.back() != '\n', "steps from the log");
    CHECK(d.details.find("### Environment\n- SpatialHub 3.0.54") != std::string::npos, "environment");
    CHECK(d.details.find("<details><summary>Log around the end (anonymised)</summary>") != std::string::npos &&
              d.details.find("[smoke] hud-mask held off") != std::string::npos,
          "the log in a details block");
    const std::string b = body(d, "4242-x-session.log");
    CHECK(b.find("### What happened") != std::string::npos && b.find("### Steps") != std::string::npos && b.find("### Expected") != std::string::npos,
          "English headings");
    CHECK(b.find("drag it into this issue") != std::string::npos, "points at the file to attach");
    bool whole = false;
    const std::string u = url("https://github.com/the-cave-dweller/SpatialHub", d, "4242-x-session.log", &whole);
    CHECK(whole && u.rfind("https://github.com/the-cave-dweller/SpatialHub/issues/new?title=%5BSmoke%5D", 0) == 0, "short: whole");
    Draft big = d;
    for (int i = 0; i < 400; i++) big.details += "a long line of the log that makes the address too long for GitHub\n";
    const std::string u2 = url("https://github.com/the-cave-dweller/SpatialHub", big, "4242-x-session.log", &whole);
    CHECK(!whole && u2.size() <= kUrlLimit && u2.find("clipboard") != std::string::npos, "long: a short body that points at the clipboard");
  }

  std::printf(failures ? "%d FAILED\n" : "all crash report tests passed\n", failures);
  return failures ? 1 : 0;
}
