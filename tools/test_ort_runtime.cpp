/* test_ort_runtime.cpp — (3.6.28) ONNX Runtime opened at run time (src/ort_runtime.h): which names are tried and in what
   order, which file of a folder is the newest, and what a library answers, without the real one. tools/test_ort_runtime.sh
   builds the stand-in libraries and runs this, then checks the built program.
     test_ort_runtime                      the checks without a library
     test_ort_runtime OLD.so NOENTRY.so    and against the stand-ins: one that only knows API 29, one without the entry point
     test_ort_runtime --scene OUT.ppm      writes a picture for the real network (a ball in front of a wall)   */
#include "ort_runtime.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

static int failures = 0;
#define CHECK(c, what)                                      \
  do {                                                      \
    const bool ok_ = (c);                                   \
    if (!ok_) ++failures;                                   \
    std::printf("%s  %s\n", ok_ ? "ok   " : "FAIL ", what); \
  } while (0)

/* the two first fields of ONNX Runtime's OrtApiBase, which is all the loader's caller asks it */
struct Base {
  const void *(*GetApi)(uint32_t);
  const char *(*GetVersionString)(void);
};

static int scene(const char *path) {
  const int w = 640, h = 360;
  FILE *f = std::fopen(path, "wb");
  if (!f) return 1;
  std::fprintf(f, "P6\n%d %d\n255\n", w, h);
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      const double dx = x - w * 0.5, dy = y - h * 0.55, r = std::sqrt(dx * dx + dy * dy);
      const bool ball = r < 90.0;
      const unsigned char px[3] = {(unsigned char)(ball ? 220 - r : 60 + (x * 40) / w), (unsigned char)(ball ? 90 : 70 + (y * 60) / h),
                                   (unsigned char)(ball ? 60 : 110)};
      std::fwrite(px, 1, 3, f);
    }
  std::fclose(f);
  return 0;
}

int main(int argc, char **argv) {
  using namespace ortrt;
  if (argc == 3 && std::strcmp(argv[1], "--scene") == 0) return scene(argv[2]);

  CHECK((versionOf("libonnxruntime.so.1.32.0") == std::vector<int>{1, 32, 0}), "the numbers after .so");
  CHECK((versionOf("/usr/lib/x86_64-linux-gnu/libonnxruntime.so.1.21") == std::vector<int>{1, 21}), "with its folder, and Debian's two numbers");
  CHECK((versionOf("libonnxruntime.so.1") == std::vector<int>{1}), "the name the loader is asked for");
  CHECK(versionOf("libonnxruntime.so").empty(), "the development name carries none");
  CHECK(versionOf("libonnxruntime.so.1.x").empty() && versionOf("libonnxruntime.so.debug").empty() && versionOf("libonnxruntime.so.1.").empty(),
        "anything but numbers and dots: not a version");
  CHECK(versionOf("libonnxruntime_providers_cuda.so").empty() && versionOf("libother.so.1.2").empty(), "another library: not ours");

  CHECK(newestOf({"/l/libonnxruntime.so", "/l/libonnxruntime.so.1.9.0", "/l/libonnxruntime.so.1.32.0", "/l/libonnxruntime.so.1.21.0"}) ==
            "/l/libonnxruntime.so.1.32.0",
        "the newest by its numbers, not by its letters (1.9 is older than 1.21)");
  CHECK(newestOf({"/l/libonnxruntime.so.1", "/l/libonnxruntime.so.1.32.0"}) == "/l/libonnxruntime.so.1.32.0", "the full name over its short link");
  CHECK(newestOf({"/l/libonnxruntime.so", "/l/libonnxruntime_providers_shared.so"}).empty(), "none with numbers: none");
  CHECK(newestIn("").empty() && newestIn("/nonexistent/folder").empty(), "no folder, no file");

  {
    const std::vector<std::string> forced = candidates("/opt/ort/libonnxruntime.so.1.40.0", "/usr/lib", [](const std::string &) { return std::string("/x"); });
    CHECK(forced.size() == 1 && forced[0] == "/opt/ort/libonnxruntime.so.1.40.0", "SPATIALHUB_ORT_LIBRARY: that file and nothing else");
    const auto found = [](const std::string &dir) {
      if (dir == "/opt/ort/lib") return std::string("/opt/ort/lib/libonnxruntime.so.1.23.0");
      if (dir == "/usr/lib") return std::string("/usr/lib/libonnxruntime.so.1.32.0");
      return std::string();
    };
    const std::vector<std::string> names = candidates(nullptr, "/opt/ort/lib", found);
    CHECK(names.size() == 4 && names[0] == "libonnxruntime.so.1" && names[1] == "libonnxruntime.so", "the loader's own two names first");
    CHECK(names.size() == 4 && names[2] == "/opt/ort/lib/libonnxruntime.so.1.23.0" && names[3] == "/usr/lib/libonnxruntime.so.1.32.0",
          "then the newest of the build's folder and of the usual ones; a folder without it adds nothing");
    const std::vector<std::string> same = candidates("", "/usr/lib", found);
    CHECK(same.size() == 3 && same[2] == "/usr/lib/libonnxruntime.so.1.32.0", "the build's folder being a usual one: once");
  }

  {
    const std::string missing = unavailableText("", 32, "libonnxruntime.so.1: cannot open shared object file");
    CHECK(missing.find("could not be opened") != std::string::npos && missing.find("cannot open shared object file") != std::string::npos &&
              missing.find("everything else works") != std::string::npos && missing.find("onnxruntime-cuda") != std::string::npos,
          "no library: the loader's words, what still works and what to install");
    const std::string old = unavailableText("1.29.0", 32, "");
    CHECK(old.find("ONNX Runtime 1.29.0 is older than the 1.32") != std::string::npos && old.find("update onnxruntime") != std::string::npos,
          "an older library: both versions and what to do");
  }

  {
    const Library none = open({"/nonexistent/libonnxruntime.so.1", "/nonexistent/libonnxruntime.so"});
    CHECK(!none.handle && !none.entry && none.error.find("/nonexistent/libonnxruntime.so.1") != std::string::npos,
          "nothing opens: no entry point, and the loader's words about the first name");
    CHECK(!open({}).entry, "no name to try: nothing");
  }

  if (argc == 3) {
    const Library old = open({"/nonexistent/libonnxruntime.so.1", argv[1]});
    CHECK(old.entry && old.name == argv[1] && old.error.empty(), "the first name missing, the second one opens");
    const Base *base = old.entry ? ((const Base *(*)(void))old.entry)() : nullptr;
    CHECK(base && std::strcmp(base->GetVersionString(), "1.29.0") == 0, "it says its version");
    CHECK(base && !base->GetApi(32) && base->GetApi(29), "it has no API 32: the converter stays off; the one it does have is there");
    const Library bare = open({argv[2]});
    CHECK(!bare.entry && !bare.handle && bare.error.find("has no OrtGetApiBase") != std::string::npos, "a library without the entry point is not it");
    const Library next = open({argv[2], argv[1]});
    CHECK(next.entry && next.name == argv[1], "and the next name is tried after it");
  }

  std::printf("%s\n", failures ? "FAILED" : "all passed");
  return failures ? 1 : 0;
}
