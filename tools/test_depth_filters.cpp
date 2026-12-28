// Differential test against the pre-optimization depth filters. From the repo root:
// sed -n '/^void caja(/,/^}  \/\/ namespace/{ /^}  \/\/ namespace/!p; }' OLD/src/depth.cpp > /tmp/old_filters.inc
// c++ -I/tmp -Isrc -O3 -std=c++17 -fopenmp -ffunction-sections -fdata-sections -Wl,--gc-sections tools/test_depth_filters.cpp -o /tmp/filters
// OMP_NUM_THREADS=4 /tmp/filters
#include "../src/depth.cpp"
#include <chrono>
#include <random>
#include <vector>
namespace before {
#include "old_filters.inc"
}
using Plane = std::vector<float>;
static void identical(const Plane &a, const Plane &b, int n, int r, const char *where) {
  if (std::memcmp(a.data(), b.data(), a.size()*sizeof(float))) {
    std::fprintf(stderr, "Mismatch %s n=%d r=%d\n", where, n, r);
    std::exit(1);
  }
}
int main(int argc, char**) {
  std::mt19937 rnd(1234);
  std::uniform_real_distribution<float> dist(0.f, 1.f);
  size_t cases = 0;
  for (int n : {1,2,7,31,63,64,65,97,127,129,257,392,518,768,1024}) {
    const size_t size = size_t(n)*n;
    Plane p(size), g(size), a(size), b(size), w(9*size);
    for (auto &x : p) x = dist(rnd);
    for (auto &x : g) x = dist(rnd);
    for (int r : {0,1,3,8,48,128}) {
      before::caja(p.data(), w.data(), a.data(), n, r);
      caja(p.data(), w.data(), b.data(), n, r);
      identical(a,b,n,r,"box"); ++cases;
      if (r <= 8 || n < 65) {
        a = b = p;
        before::dilatar(a.data(), w.data(), n, r);
        dilatar(b.data(), w.data(), n, r);
        identical(a,b,n,r,"dilate"); ++cases;
      }
      if (r == 8 || r == 48 || r == 128) for (bool self : {false, true}) {
        const float *guide = self ? p.data() : g.data();
        const float eps = self ? .002f : .04f;
        before::filtroGuiado(guide, p.data(), a.data(), n, r, eps, w.data());
        std::fill(w.begin(), w.end(), std::numeric_limits<float>::quiet_NaN());
        filtroGuiado(guide, p.data(), b.data(), n, r, eps, w.data());
        identical(a,b,n,r,"guided"); ++cases;
      }
    }
  }
  std::printf("%zu filter comparisons, bitwise identical\n", cases);
  if (argc > 1) return 0;
  const int n=518, size=n*n;
  Plane p(size),g(size),a(size),b(size),w(9*size);
  for (auto &x : p) x = dist(rnd);
  for (auto &x : g) x = dist(rnd);
  std::vector<double> times[2];
  for(int round = 0; round < 84; ++round) for(int v : {round&1, 1-(round&1)}) {
    auto filter = v ? filtroGuiado : before::filtroGuiado;
    auto expand = v ? dilatar : before::dilatar;
    auto start = std::chrono::steady_clock::now();
    filter(g.data(),p.data(),a.data(),n,8,.04f,w.data());
    expand(a.data(),w.data(),n,3);
    filter(a.data(),a.data(),b.data(),n,48,.002f,w.data());
    const double ms = std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now() - start).count();
    if (round >= 4) times[v].push_back(ms);
  }
  for (int v : {0,1}) {
    auto &t = times[v];
    std::sort(t.begin(), t.end());
    std::printf("518x518 guided(8) + dilate(3) + self(48), %s, N=%zu, median %.3f ms, p95 %.3f ms\n",
                v ? "updated" : "previous",t.size(),(t[39]+t[40])*.5,t[75]);
  }
}
