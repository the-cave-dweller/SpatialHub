/* prueba_meshes.cpp — (2.0) the solids of the screen savers and the toasters (src/meshes.h, src/toasters.h), and SHA-256 (src/sha256.h).
   g++ -std=c++17 -O1 -Isrc tools/prueba_meshes.cpp -o /tmp/meshes && /tmp/meshes screensavers/1/toast.mesh   */
#include "sha256.h"
#include "toasters.h"

#include <cstdio>
#include <fstream>
#include <sstream>

static int failures = 0;
#define CHECK(c, what)                                      \
  do {                                                      \
    const bool ok_ = (c);                                   \
    if (!ok_) ++failures;                                   \
    std::printf("%s  %s\n", ok_ ? "ok   " : "FAIL ", what); \
  } while (0)

int main(int argc, char **argv) {
  using namespace meshes;
  CHECK(sha256Hex("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855" && sha256Hex("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad" &&
            sha256Hex(std::string(1000, 'a')) == "41edece42d63e8d9bf515a9ba6932e1c20cbc9f5a5d134645adb5db1b9737ea3",
        "SHA-256, with the vectors that are known");
  const Mat m = translate(1, 2, 3) * turn(90, 2) * scale(2, 2, 2);   /* 1,0,0 -> 2,0,0 -> 0,2,0 -> 1,4,3 */
  CHECK(std::fabs(m[0] + m[12] - 1) < 1e-5f && std::fabs(m[1] + m[13] - 4) < 1e-5f && std::fabs(m[2] + m[14] - 3) < 1e-5f, "matrices");
  File f;
  CHECK(!read("", f) && !read("SHMESH1\n", f) && !read(std::string("SHMESH1\nx\0\x01\0\0\0", 14), f) && !read("<html>", f), "what is not a file of solids");
  if (argc > 1) {
    std::ifstream in(argv[1], std::ios::binary);
    std::stringstream s;
    s << in.rdbuf();
    const std::string b = s.str();
    CHECK(read(b, f) && f.parts.size() == 10 && f.pictures.size() == 2 && f.notice.find("Jamie Zawinski") != std::string::npos, "the toasters', with the notice of who made them");
    CHECK(!read(b.substr(0, b.size() - 1), f) && !read(b + "x", f), "cut, or with something left over, it is not valid");
    std::string bad = b;
    const size_t first = bad.find('\0') + 1 + 4 + 16;
    bad[first + 3] = 0x7f;
    CHECK(!read(bad, f), "nor with a part out of it");
    read(b, f);
    toasters::Flight t;
    size_t most = 0, seen = 0, loaded = 0;
    bool within = true;
    for (int k = 0; k < 60 * 120; k++) {
      t.step(1.0f / 60, 1);
      const auto d = t.draws(f);
      most = std::max(most, d.size()), seen += !d.empty();
      for (const Draw &x : d)
        for (float v : x.model) within = within && std::isfinite(v);
      for (const auto &fl : t.all) loaded += fl.loaded != 0;
    }
    CHECK(t.all.size() == 45 && most > 100 && most < 45 * 13 && seen > 7000 && within && loaded > 0, "they fly, and some carry bread");
    t.step(0.016f, 0.2f);
    CHECK(t.all.size() == 9, "fewer, when fewer are asked for");
  }
  std::printf("%s\n", failures ? "THERE ARE FAILURES" : "all ok");
  return failures ? 1 : 0;
}
