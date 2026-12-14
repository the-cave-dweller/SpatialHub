/* depth_bench.cpp — the depth network (DepthNet, src/depth.cpp) measured per execution provider, with no window and no card
   of the viewer's: how long the first open takes (the network prepared for the card: the «first compile», up to 105 s the
   first time ever with the old Windows port), milliseconds per map (the network's pass alone and the whole map with its
   cleaning) and maps per second back to back. M-C of docs/PORT-WINDOWS.md: DirectML against CUDA, FP16 against FP32, idle
   against a game running.

     spatialhub-depth-bench [--model FILE.onnx] [--providers dml,cuda,cpu] [--runs N] [--gap MS] [--gpu N] [--reopen]
                            [--own-process] [--image FRAME.ppm]
     spatialhub-depth-bench --list         the providers this ONNX Runtime brings and the cards each one sees
     spatialhub-depth-bench net-worker ... the network's own process (DepthNet::workerMain), started by --own-process

   --providers  the ones to measure, in that order (ODYSSEYVK_PROVEEDOR): by default every card provider this ONNX Runtime
                brings, then the CPU. Windows: dml, cuda, cpu. Linux: cuda, migraphx, rocm, cpu
   --runs       maps measured after the first open (30)
   --gap        milliseconds of rest before each map (0: back to back). 45 is a video's pace; 160 the viewer's 6 maps a second,
                where a card that sleeps between maps shows it (FP16 on an idle RTX 5080: 35-65 ms against 4.8 back to back)
   --reopen     opens the network a second time and says how long that took: the prepared network's cache
   --own-process  the network in a process of its own (SPATIALHUB_NET_PROCESS=1), this same program as the worker
   --image      a binary PPM (P6) as the frame; by default a drawn scene, moved a little on each map

   One line per provider starts with «[bench]», key=value, for scripts. Exit status: 0 if at least one provider ran, 1 if none
   did, 2 on a usage error. The model is the converter's own (Depth Anything V2 Small, Apache-2.0); it is not shipped, it is
   downloaded as on Linux: the line printed without it says from where and to where.

   Windows: built by cmake/platform-windows.cmake beside onnxruntime.dll and DirectML.dll. Linux, by hand (CPU only on a
   desktop in use: --providers cpu):
     g++ -std=c++17 -O2 -fopenmp -DHAVE_ORT -Isrc -I/usr/include/onnxruntime tools/depth_bench.cpp src/depth.cpp src/util.cpp \
         src/profjuego.cpp -lonnxruntime -ldl -o /tmp/depth-bench */
#include "depth.h"
#include "util.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

namespace {

void setEnv(const char *name, const char *value) {
#ifdef _WIN32
  _putenv_s(name, value);
#else
  setenv(name, value, 1);
#endif
}

struct Frame {
  int w = 1280, h = 720;
  std::vector<uint8_t> rgba;
};

/* a wall with a gradient, a table and a ball in front, the ball moved by `step` so that no two maps see the same frame */
void drawScene(Frame &f, int step) {
  f.rgba.assign((size_t)f.w * f.h * 4, 255);
  const int cx = f.w / 2 + (step % 40 - 20) * 4, cy = f.h / 2, r = f.h / 4;
  for (int y = 0; y < f.h; y++)
    for (int x = 0; x < f.w; x++) {
      uint8_t *p = &f.rgba[((size_t)y * f.w + x) * 4];
      if (y > f.h * 72 / 100) {
        const int t = (y - f.h * 72 / 100) * 255 / (f.h * 28 / 100 + 1);
        p[0] = (uint8_t)(120 + 90 * t / 255), p[1] = (uint8_t)(100 + 70 * t / 255), p[2] = (uint8_t)(70 + 40 * t / 255);
      } else {
        p[0] = (uint8_t)(60 + 120 * y / f.h), p[1] = (uint8_t)(70 + 100 * y / f.h), p[2] = (uint8_t)(90 + 80 * y / f.h);
      }
      const float d = std::sqrt((float)(x - cx) * (x - cx) + (float)(y - cy) * (y - cy));
      if (d <= (float)r) {
        const float shade = 1.0f - 0.5f * d / (float)r;
        p[0] = (uint8_t)(220 * shade), p[1] = (uint8_t)(70 * shade), p[2] = (uint8_t)(60 * shade);
      }
    }
}

bool readPpm(const char *path, Frame &f) {
  FILE *in = std::fopen(path, "rb");
  if (!in) return false;
  int w = 0, h = 0, maxv = 0;
  const bool head = std::fscanf(in, "P6 %d %d %d", &w, &h, &maxv) == 3 && w > 0 && h > 0 && w <= 16384 && h <= 16384 && maxv == 255;
  if (!head || std::fgetc(in) == EOF) {
    std::fclose(in);
    return false;
  }
  std::vector<uint8_t> rgb((size_t)w * h * 3);
  const bool ok = std::fread(rgb.data(), 1, rgb.size(), in) == rgb.size();
  std::fclose(in);
  if (!ok) return false;
  f.w = w, f.h = h;
  f.rgba.resize((size_t)w * h * 4);
  for (size_t i = 0, n = (size_t)w * h; i < n; i++)
    f.rgba[i * 4] = rgb[i * 3], f.rgba[i * 4 + 1] = rgb[i * 3 + 1], f.rgba[i * 4 + 2] = rgb[i * 3 + 2], f.rgba[i * 4 + 3] = 255;
  return true;
}

double quantile(std::vector<double> v, double q) {
  if (v.empty()) return 0.0;
  std::sort(v.begin(), v.end());
  const size_t k = (size_t)std::lround(q * (double)(v.size() - 1));
  return v[std::min(k, v.size() - 1)];
}

/* the short name ODYSSEYVK_PROVEEDOR takes for one of ONNX Runtime's providers, or empty for one the converter does not use */
std::string shortName(const std::string &provider) {
  if (provider == "CUDAExecutionProvider") return "cuda";
  if (provider == "DmlExecutionProvider") return "dml";
  if (provider == "MIGraphXExecutionProvider") return "migraphx";
  if (provider == "ROCMExecutionProvider") return "rocm";
  return std::string();
}

double secondsSince(std::chrono::steady_clock::time_point t0) {
  return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
}

}  // namespace

int main(int argc, char **argv) {
  if (argc >= 2 && std::strcmp(argv[1], "net-worker") == 0) return DepthNet::workerMain(argc - 2, argv + 2);
  std::string model, providerList, image;
  int runs = 30, gapMs = 0, gpu = 0;
  bool list = false, reopen = false;
  for (int i = 1; i < argc; i++) {
    const std::string a = argv[i];
    auto value = [&]() -> const char * {
      if (i + 1 >= argc) {
        std::fprintf(stderr, "%s needs a value\n", a.c_str());
        std::exit(2);
      }
      return argv[++i];
    };
    if (a == "--model") model = value();
    else if (a == "--providers") providerList = value();
    else if (a == "--runs") runs = std::max(1, std::atoi(value()));
    else if (a == "--gap") gapMs = std::max(0, std::atoi(value()));
    else if (a == "--gpu") gpu = std::atoi(value());
    else if (a == "--image") image = value();
    else if (a == "--list") list = true;
    else if (a == "--reopen") reopen = true;
    else if (a == "--own-process") setEnv("SPATIALHUB_NET_PROCESS", "1");
    else {
      std::fprintf(stderr, "usage: %s [--model FILE.onnx] [--providers dml,cuda,cpu] [--runs N] [--gap MS] [--gpu N] [--reopen] "
                           "[--own-process] [--image FRAME.ppm] | --list\n", argv[0]);
      return 2;
    }
  }

  std::string why;
  const std::vector<std::string> engines = DepthNet::engines(&why);
  if (engines.empty()) {
    std::printf("[bench] no ONNX Runtime: %s\n", why.c_str());
    return 1;
  }
  std::string all;
  for (const std::string &e : engines) all += (all.empty() ? "" : ", ") + e;
  std::printf("[bench] ONNX Runtime providers: %s\n", all.c_str());
  if (list) {
    for (const std::string &e : engines) {
      const std::string s = shortName(e);
      if (s.empty()) continue;
      setEnv("ODYSSEYVK_PROVEEDOR", s.c_str());
      for (const DepthNet::Candidata &c : DepthNet::candidatas(model))
        std::printf("[bench] %s card %d: %s (%s), %ld MiB free%s%s\n", s.c_str(), c.gpu, c.nombre.c_str(), c.id.c_str(), c.libreMiB,
                    c.dedicada ? "" : ", integrated", c.cabe ? "" : ", the network does not fit");
    }
    return 0;
  }

  std::vector<std::string> providers;
  if (!providerList.empty()) {
    for (size_t k = 0; k <= providerList.size();) {
      const size_t c = std::min(providerList.find(',', k), providerList.size());
      if (c > k) providers.push_back(strLower(providerList.substr(k, c - k)));
      k = c + 1;
    }
  } else {
    for (const std::string &e : engines)
      if (!shortName(e).empty()) providers.push_back(shortName(e));
    providers.push_back("cpu");
  }

  Frame frame;
  if (!image.empty() && !readPpm(image.c_str(), frame)) {
    std::fprintf(stderr, "[bench] %s is not a binary PPM (P6, 8 bits)\n", image.c_str());
    return 2;
  }

  int ran = 0;
  for (const std::string &p : providers) {
    setEnv("ODYSSEYVK_PROVEEDOR", p.c_str());
    std::printf("[bench] --- %s ---\n", p.c_str());
    std::fflush(stdout);
    DepthNet net;
    net.setFollowNoNetworkEnv(false);
    net.setPasoFijo(DepthNet::kPasoRef);
    std::string err;
    const auto t0 = std::chrono::steady_clock::now();
    if (!net.init(model, &err, gpu)) {
      std::printf("[bench] provider=%s opened=no reason=\"%s\"\n", p.c_str(), err.c_str());
      if (model.empty() && err.find(".onnx") != std::string::npos)
        std::printf("[bench] the converter's network (Depth Anything V2 Small, Apache-2.0) goes in %s: "
                    "https://huggingface.co/onnx-community/depth-anything-v2-small/resolve/main/onnx/model_fp16.onnx as "
                    "depth_anything_v2_small_fp16.onnx (or onnx/model.onnx as depth_anything_v2_small.onnx, FP32)\n",
                    carpetaRedes().c_str());
      std::fflush(stdout);
      continue;
    }
    const double openS = secondsSince(t0);
    double reopenS = -1.0;
    if (reopen) {
      net.cierra();
      const auto t1 = std::chrono::steady_clock::now();
      if (!net.init(model, &err, gpu)) {
        std::printf("[bench] provider=%s reopened=no reason=\"%s\"\n", p.c_str(), err.c_str());
        continue;
      }
      reopenS = secondsSince(t1);
    }
    std::vector<double> mapMs, netMs;
    std::vector<uint8_t> out;
    double busy = 0.0;
    bool failed = false;
    for (int i = 0; i < runs; i++) {
      if (image.empty()) drawScene(frame, i);
      if (gapMs > 0) std::this_thread::sleep_for(std::chrono::milliseconds(gapMs));
      const auto t2 = std::chrono::steady_clock::now();
      if (!net.estimate(frame.rgba.data(), frame.w, frame.h, out, &err)) {
        std::printf("[bench] provider=%s map %d failed: %s\n", p.c_str(), i, err.c_str());
        failed = true;
        break;
      }
      busy += secondsSince(t2);
      mapMs.push_back(net.lastMs()), netMs.push_back(net.lastMsRed());
    }
    if (failed || mapMs.empty()) continue;
    ran++;
    const double mapsPerS = busy > 0.0 ? (double)mapMs.size() / busy : 0.0;   /* back to back: the gaps are not counted */
    char reopenText[48] = "";
    if (reopenS >= 0.0) std::snprintf(reopenText, sizeof reopenText, " reopen_s=%.2f", reopenS);
    std::printf("[bench] provider=%s device=%s card=%d model=\"%s\" input=%dx%d map=%d open_s=%.2f%s runs=%zu gap_ms=%d "
                "net_ms_median=%.2f net_ms_p90=%.2f map_ms_median=%.2f map_ms_p90=%.2f maps_per_s=%.1f own_process=%s\n",
                p.c_str(), net.device().c_str(), net.tarjeta(), net.modelPath().c_str(), net.entradaAncho(), net.entradaAlto(),
                net.size(), openS, reopenText, mapMs.size(), gapMs, quantile(netMs, 0.5), quantile(netMs, 0.9), quantile(mapMs, 0.5), quantile(mapMs, 0.9), mapsPerS,
                net.ownProcess() ? "yes" : "no");
    std::fflush(stdout);
  }
  return ran > 0 ? 0 : 1;
}
