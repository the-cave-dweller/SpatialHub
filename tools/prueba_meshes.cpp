/* prueba_meshes.cpp — (2.0) the solids of the screen savers and the toasters (src/meshes.h, src/toasters.h), and SHA-256 (src/sha256.h); (2.2) the
   other solids (src/solids.h), with all their files when they are given after the toasters'.
   g++ -std=c++17 -O1 -Isrc tools/prueba_meshes.cpp -o /tmp/meshes && cd screensavers/2 && /tmp/meshes toast.mesh gears.mesh superquadrics.mesh polyhedra.mesh spikyballs.mesh knots.mesh   */
#include "sha256.h"
#include "solids.h"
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
  {   /* (2.2) «Quién esquiva: Lo que vuela»: a window in the middle stays, and nothing passes in front of it */
    const float sw = 1920, sh = 1080;
    const solids::Hole win = {480, 270, 960, 540, 0.60f};
    for (const char *id : {"toast", "gears", "knots"}) {
      auto run = [&](bool around, int &overIt, int &near) {
        solids::AnyFlight fl;
        fl.use(id);
        overIt = near = 0;
        for (int k = 0; k < 60 * 90; k++) {
          fl.step(1.0f / 60, 1);
          if (around) fl.around({win}, sw, sh, 1.0f / 60);
          auto check = [&](auto &flight, auto radius) {
            const Mat v = flight.view();
            for (const auto &f : flight.all) {
              const float ex = v[0] * f.x + v[4] * f.y + v[8] * f.z + v[12], ey = v[1] * f.x + v[5] * f.y + v[9] * f.z + v[13], d = -(v[2] * f.x + v[6] * f.y + v[10] * f.z + v[14]);
              if (d < 1) continue;
              const float t = 2.7474774f, sx = sw / 2 + ex * t / d * sh / 2, sy = sh / 2 - ey * t / d * sh / 2, r = radius(f) * t / d * sh / 2;
              if (solids::nearOf(d) <= win.near + 0.01f) continue;
              near++;
              const float nx = std::max(win.x, std::min(sx, win.x + win.w)), ny = std::max(win.y, std::min(sy, win.y + win.h));
              overIt += (nx - sx) * (nx - sx) + (ny - sy) * (ny - sy) < r * r;
            }
          };
          if (fl.folk == 7) check(fl.solid, [&](const solids::Floater &f) { return fl.solid.st.radius * f.scale; });
          else check(fl.toast, [](const toasters::Floater &f) { return f.toaster ? 4.4f : 1.6f; });
        }
      };
      int overBefore = 0, nearBefore = 0, overNow = 0, nearNow = 0;
      run(false, overBefore, nearBefore);
      run(true, overNow, nearNow);
      std::printf("        %s: in front of the window %d -> %d frames, in front of its depth elsewhere %d -> %d\n", id, overBefore, overNow, nearBefore, nearNow);
      CHECK(overBefore > 0 && overNow == 0 && nearNow > 0, (std::string(id) + ": they go around the window, and still come near beside it").c_str());
    }
  }
  for (const char *id : {"gears", "superquadrics", "polyhedra", "spikyballs", "knots"})
    CHECK(solids::styleOf(id) && screensavers::folkOf(id) == 7 && screensavers::isSolid(7) && !solids::styleOf(id)->colours.empty(), "each solid scene has its style");
  CHECK(!solids::styleOf("toast") && !solids::styleOf("bubbles"), "and the others have none");
  for (int a = 2; a < argc; a++) {
    std::ifstream in(argv[a], std::ios::binary);
    std::stringstream s;
    s << in.rdbuf();
    std::string id = argv[a];
    id = id.substr(id.rfind('/') + 1), id.resize(id.size() - 5);
    File m;
    CHECK(read(s.str(), m) && m.parts.size() >= 3 && m.pictures.size() == 1 && m.notice.find("XScreenSaver") != std::string::npos, (id + ": it reads, with its parts, its reflection and its notice").c_str());
    float far = 0;
    for (size_t k = 0; k < m.verts.size(); k += 6) far = std::max(far, std::sqrt(m.verts[k] * m.verts[k] + m.verts[k + 1] * m.verts[k + 1] + m.verts[k + 2] * m.verts[k + 2]));
    CHECK(far > 0.98f && far < 1.02f, (id + ": its parts fit in a sphere of one").c_str());
    solids::AnyFlight fl;
    fl.use(id);
    size_t most = 0, seen = 0;
    bool within = true, threats = false;
    std::vector<bool> used(m.parts.size(), false);
    for (int k = 0; k < 60 * 60; k++) {
      fl.step(1.0f / 60, 1);
      const auto d = fl.draws(m);
      most = std::max(most, d.size()), seen += !d.empty();
      for (const Draw &x : d) {
        for (float v : x.model) within = within && std::isfinite(v);
        for (size_t p = 0; p < m.parts.size(); p++) used[p] = used[p] || x.first == m.parts[p].first;
      }
      threats = threats || !fl.threats(100.0f, 0.6f, 1920, 1080).empty();
    }
    CHECK(fl.folk == 7 && fl.solid.all.size() == (size_t)solids::styleOf(id)->count && most > 5 && seen > 3000 && within && threats,
          (id + ": they fly, and the windows know where").c_str());
    CHECK(std::all_of(used.begin(), used.end(), [](bool u) { return u; }), (id + ": every part comes out").c_str());
    fl.step(0.016f, 0.2f);
    CHECK(fl.solid.all.size() == (size_t)std::max(4, (int)((float)solids::styleOf(id)->count * 0.2f)), (id + ": fewer, when fewer are asked for").c_str());
  }
  std::printf("%s\n", failures ? "THERE ARE FAILURES" : "all ok");
  return failures ? 1 : 0;
}
