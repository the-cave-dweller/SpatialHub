/* test_report_capture.cpp — (3.0.14) the bug report's game capture (src/report_capture.h), the part that does not read the machine:
   what is redacted, the launch environment's allow list, eu-stack's and /proc's threads grouped, the kernel's GPU lines and their
   one-line summary, Steam's launches, the processes, the file's sections and its size cap.
   g++ -std=c++17 -O1 -Isrc tools/test_report_capture.cpp src/util.cpp src/monitor.cpp -ldl -o /tmp/report-capture && /tmp/report-capture */
#include "report_capture.h"

#include <cstdio>

static int failures = 0;
#define CHECK(c, what)                                         \
  do {                                                         \
    const bool ok_ = (c);                                      \
    if (!ok_) ++failures;                                      \
    std::printf("%s  %s\n", ok_ ? "ok   " : "FAIL ", what);    \
  } while (0)

static bool has(const std::string &s, const std::string &x) { return s.find(x) != std::string::npos; }

int main() {
  using namespace reportcapture;
  Redactor r;
  r.home = "/home/ana", r.user = "ana", r.host = "torre-de-ana";

  /* ---- redaction ---- */
  const std::string dirty =
      "config /home/ana/.config/spatialhub/serve.conf on torre-de-ana\n"
      "steamid 76561198012345678 and [U:1:51234567] SteamID=12345678\n"
      "GITHUB_TOKEN=ghp_abcdefghijklmnopqrstuvwxyz0123 api_key: \"s3cr3tvalue\" password=hunter22&x=1\n"
      "Authorization: Bearer abcdefghijklmnop1234567890\n"
      "contact ana.lopez+bugs@example.org now\n"
      "[serve] window \"Some private video - YouTube — Zen Browser\" in front\n"
      "title=My bank account - Google Chrome\n";
  const std::string clean = r.apply(dirty);
  CHECK(!has(clean, "ana") && !has(clean, "torre"), "no user, home folder or host name");
  CHECK(has(clean, "~/.config/spatialhub/serve.conf"), "the home folder becomes ~");
  CHECK(!has(clean, "76561198012345678") && !has(clean, "[U:1:") && !has(clean, "12345678") && has(clean, "(steam id)"), "Steam IDs (64-bit, [U:1:…], steamid=…)");
  CHECK(!has(clean, "ghp_") && !has(clean, "s3cr3t") && !has(clean, "hunter22") && has(clean, "x=1"), "tokens, keys and passwords; the rest of the line stays");
  CHECK(!has(clean, "abcdefghijklmnop1234567890"), "a bearer token");
  CHECK(!has(clean, "example.org") && has(clean, "(email removed)"), "e-mail addresses");
  CHECK(!has(clean, "private video") && !has(clean, "bank account") && has(clean, "(title removed)") && has(clean, "Zen Browser"),
        "browser window titles (the browser's name stays)");
  CHECK(r.apply("DXVK_FILTER_DEVICE_NAME=RTX 4090 · Xid 13 · desk-top 0x1234") == "DXVK_FILTER_DEVICE_NAME=RTX 4090 · Xid 13 · desk-top 0x1234",
        "what is not private is left alone");
  CHECK(r.apply("session ends: game closed") == "session ends: game closed" && r.apply("authority check: ok") == "authority check: ok",
        "a secret word followed by a sentence (no value shape) is not mangled into nothing");

  /* ---- launch environment ---- */
  std::string env;
  for (const char *v : {"ENABLE_GAMESCOPE_WSI=1", "DXVK_FILTER_DEVICE_NAME=RTX 4090", "HOME=/home/ana", "SSH_AUTH_SOCK=/run/x", "STEAM_API_TOKEN_X=abc",
                        "WINEPREFIX=/home/ana/pfx", "VKD3D_FILTER_DEVICE_NAME=Radeon", "PATH=/usr/bin", "SPATIALHUB_TOKEN=zzz"})
    env += std::string(v) + '\0';
  int omitted = 0;
  const std::string e = filterEnvironment(env, r, &omitted);
  CHECK(has(e, "ENABLE_GAMESCOPE_WSI=1") && has(e, "DXVK_FILTER_DEVICE_NAME=RTX 4090") && has(e, "VKD3D_FILTER_DEVICE_NAME=Radeon"),
        "the variables that change how a game renders stay (WSI, the DXVK/VKD3D card filters)");
  CHECK(has(e, "WINEPREFIX=~/pfx") && !has(e, "HOME=") && !has(e, "SSH_AUTH_SOCK") && !has(e, "PATH="), "the rest is left out, and paths are redacted");
  CHECK(has(e, "SPATIALHUB_TOKEN=(removed)") && !has(e, "zzz") && !has(e, "STEAM_API_TOKEN"), "a secret-looking name loses its value even when allowed");
  CHECK(omitted == 4, "it says how many were left out");

  /* ---- eu-stack grouped ---- */
  const std::string eu =
      "PID 4242 - process\n"
      "TID 4242:\n#0  0x00007f2a1c8e2f2d ioctl - /usr/lib/libc.so.6\n#1  0x00007f2a10000010 nvidia_fence_wait - libnvidia-glcore.so\n"
      "#2  0x00007f2a20000020 vkCreateSwapchainKHR - libmako-render.so\n"
      "TID 4243:\n#0  0x00007f2a1c8e2111 __futex_abstimed_wait - /usr/lib/libc.so.6\n"
      "TID 4244:\n#0  0x00007f2a1c8e2222 __futex_abstimed_wait - /usr/lib/libc.so.6\n"
      "TID 4245:\neu-stack: dwfl_thread_getframes tid 4245: Operation not permitted\n";
  const std::string g = groupStacks(eu);
  CHECK(has(g, "2 threads: 4243, 4244") && has(g, "1 thread: 4242"), "threads with the same frames go together, the biggest group first");
  CHECK(has(g, "vkCreateSwapchainKHR - libmako-render.so") && !has(g, "0x00007f2a"), "frames keep the function and module, not the address");
  CHECK(has(g, "Operation not permitted"), "a thread that could not be read says why");

  /* ---- /proc system calls ---- */
  const auto fd = [](int f) { return f == 42 ? std::string("→ /dev/nvidiactl") : std::string("→ ?"); };
  const auto mod = [](unsigned long long a) { return a == 0x7f12 ? std::string("libnvidia-glcore.so+0x12") : std::string("?"); };
  CHECK(decodeSyscall("16 0x2a 0xc0384657 0x7ffd 0x0 0x0 0x0 0x7ffd0000 0x7f12", fd, mod) ==
            "ioctl(fd 42 → /dev/nvidiactl, 0xc0384657) from libnvidia-glcore.so+0x12",
        "a thread inside ioctl on the NVIDIA device: which file and from which library");
  CHECK(decodeSyscall("202 0x1 0x80 0x0 0x0 0x0 0x0 0x0 0x7f12", fd, mod).rfind("futex(wait)", 0) == 0, "a futex wait");
  CHECK(decodeSyscall("running", fd, mod) == "running" && decodeSyscall("-1 0x7ffd 0x7f12", fd, mod) == "in user code at libnvidia-glcore.so+0x12",
        "running, or in user code at an address");
  std::vector<ThreadInfo> th = {{1, "GameThread", "S", "futex_wait_queue", ""}, {2, "Worker", "S", "futex_wait_queue", ""},
                                {3, "Worker", "S", "futex_wait_queue", ""}, {4, "RHIThread", "D", "nv_wait", "ioctl(fd 42 → /dev/nvidiactl)"}};
  const std::string gt = groupThreads(th);
  CHECK(gt.rfind("3 × S · wchan futex_wait_queue  (GameThread, Worker ×2)", 0) == 0 && has(gt, "1 × D · ioctl(fd 42 → /dev/nvidiactl) · wchan nv_wait  (RHIThread)"),
        "threads grouped by state, system call and wchan, with their names");

  /* ---- kernel GPU lines ---- */
  const std::string k =
      "kernel: [UFW BLOCK] IN=enp11s0 SRC=192.168.1.2\n"
      "kernel: NVRM: Xid (PCI:0000:01:00): 13, pid=4242, name=Cyberpunk2077.e, Graphics Exception\n"
      "kernel: NVRM: Xid (PCI:0000:01:00): 13, pid=4242, name=Cyberpunk2077.e, Graphics SM Warp Exception\n"
      "kernel: NVRM: Xid (PCI:0000:01:00): 154, GPU recovery action changed from 0x0 (None) to 0x1 (GPU Reset Required)\n"
      "kernel: NVRM: nvAssertFailed: NV_ERR_RESET_REQUIRED\n"
      "kernel: amdgpu 0000:0c:00.0: amdgpu: ring gfx_0.0.0 timeout, signaled seq=1, emitted seq=3\n"
      "kernel: amdgpu 0000:0c:00.0: amdgpu: SMU is initialized successfully!\n"
      "kernel: usb 1-1: new device\n";
  const std::string kl = kernelGpuLines(k);
  CHECK(has(kl, "Xid (PCI:0000:01:00): 13") && has(kl, "ring gfx_0.0.0 timeout") && !has(kl, "UFW") && !has(kl, "SMU is initialized") && !has(kl, "usb"),
        "the kernel's GPU failures (NVRM Xid, amdgpu ring timeouts), not the rest");
  CHECK(kernelGpuSummary(kl) == "Xid 13 ×2 · Xid 154 · NV_ERR_RESET_REQUIRED · amdgpu ring timeout", "in one line for the issue's text");

  /* ---- Steam and processes ---- */
  const std::string console =
      "[2026-12-06 23:10:11] Game process added : AppID 1091500 \"spatialhub game …\"\n"
      "[2026-12-06 23:10:12] Loaded Config for Local Override Path for App ID 1091500, Controller 0\n"
      "[2026-12-06 23:10:20] Game process updated : AppID 1091500 \"REDprelauncher.exe\"\n"
      "[2026-12-06 23:11:00] Game process added : AppID 3287520 \"other game\"\n";
  const std::string sl = steamLines(console, "1091500");
  CHECK(has(sl, "Game process added : AppID 1091500") && has(sl, "updated") && !has(sl, "Controller") && !has(sl, "3287520"),
        "Steam's console: the launches of that game only");
  std::vector<Proc> ps = {{10, 1, "Cyberpunk2077.exe", "1091500", 9000000}, {11, 1, "Cyberpunk2077.exe", "1091500", 8000000},
                          {12, 1, "REDprelauncher.exe", "1091500", 1000}, {13, 1, "appimagelauncherd", "", 10},
                          {14, 1, "wineserver", "1091500", 10}, {15, 1, "gamescope", "", 10}};
  const std::string pr = processSummary(ps, "1091500", "Cyberpunk2077.exe");
  CHECK(has(pr, "copies of Cyberpunk2077.exe: 2") && has(pr, "Cyberpunk2077.exe ×2") && has(pr, "REDprelauncher.exe") && !has(pr, "appimagelauncherd") &&
            has(pr, "helpers: gamescope"),
        "two copies of the game and its launcher are counted (a Linux program called «launcher» is not a launcher)");

  /* ---- the file ---- */
  std::vector<Section> sec = {{"summary", "game: x\n", 4096}, {"big", std::string(40000, 'a') + "\nEND\n", 8 * 1024}, {"user", "/home/ana/x\n", 4096}};
  const std::string file = render(sec, r);
  const auto sizes = sectionSizes(file);
  CHECK(sizes.size() == 3 && sizes[0].first == "summary" && sizes[1].first == "big" && sizes[1].second < 9 * 1024 && has(file, "END") &&
            has(file, "(cut to the last 8 KB)"),
        "each section under its budget, keeping its end, and the page can list their sizes");
  CHECK(has(file, "~/x") && !has(file, "/home/ana"), "the whole file goes through the redaction");
  CHECK(summaryOf(file) == "game: x\n", "the summary, for the issue's text");
  std::vector<Section> many;
  for (int i = 0; i < 30; i++) many.push_back({"s" + std::to_string(i), std::string(15000, 'b'), 16 * 1024});
  const std::string capped = render(many, r);
  CHECK(capped.size() <= kTotalBudget + 4096 && has(capped, "left out: the file reached 256 KB"), "the whole file stays under 256 KB");

  /* (3.0.22) the layer guard's section: this game's decisions first, the others after, and the [guard] lines of its log */
  {
    const std::string store = "/tmp/report-capture-guard-" + std::to_string((long)::getpid());
    const std::string log = store + ".log";
    ::setenv("SPATIALHUB_LAYER_GUARD_FILE", store.c_str(), 1);
    fguard::remember(store, {"996580", "depth-copy", "3.0.22", "93.9 ms per frame with it, 14.9 ms without it", 1765000000});
    fguard::remember(store, {"1580790", "hud-mask", "3.0.22", "x", 1765000001});
    if (FILE *f = std::fopen(log.c_str(), "w")) {
      std::fputs("[uso] algo\n[guard] depth-copy SWITCHED OFF in this game\n", f);
      std::fclose(f);
    }
    std::string off;
    const std::string g = guardSection("996580", log, &off);
    CHECK(off == "depth-copy" && has(g, "switched off in this game:\n  996580 depth-copy off since") && has(g, "in other games:\n  1580790 hud-mask") &&
              has(g, "[guard] depth-copy SWITCHED OFF") && !has(g, "[uso]"),
          "the layer guard's section");
    std::string none;
    CHECK(has(guardSection("42", "", &none), "  (nothing)") && none.empty(), "a game the guard never touched");
    std::remove(store.c_str()), std::remove(log.c_str());
    ::unsetenv("SPATIALHUB_LAYER_GUARD_FILE");
  }

  std::printf("\n%s (%d failures)\n", failures ? "FAILED" : "all passed", failures);
  return failures ? 1 : 0;
}
