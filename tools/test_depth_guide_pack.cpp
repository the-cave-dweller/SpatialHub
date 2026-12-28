// Compare the packed depth and colour bytes with the viewer's original loop.
// Pass --bench to measure just the unpacked inputs -> packed guide step.
#include "depth_guide_pack.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

namespace {
using Bytes = std::vector<uint8_t>;
using Pack = void (*)(const uint8_t *, const uint8_t *, uint8_t *, size_t);
void reference(const uint8_t *depth, const uint8_t *rgba, uint8_t *out, size_t count) {
  for (size_t i = 0; i < count; ++i) {
    out[4*i] = depth[i];
    out[4*i+1] = rgba[4*i];
    out[4*i+2] = rgba[4*i+1];
    out[4*i+3] = rgba[4*i+2];
  }
}
double measure(Pack pack, const Bytes &depth, const Bytes &rgba, Bytes &out) {
  using Clock = std::chrono::steady_clock;
  const auto begin = Clock::now();
  for (int i = 0; i < 16; ++i) pack(depth.data(), rgba.data(), out.data(), depth.size());
  return std::chrono::duration<double, std::micro>(Clock::now()-begin).count()/16;
}
} // namespace

int main(int argc, char **argv) {
  std::mt19937 gen(42);
  auto noise = [&](Bytes &data) { for (auto &v : data) v = uint8_t(gen()); };
  for (size_t i = 0; i < 1024; ++i) {
    const size_t count = i < 256 ? i : gen()%12000;
    const size_t offset = i%16;
    Bytes d(count+offset), c(count*4+offset), a(count*4+offset+19,123), b=a;
    noise(d); noise(c);
    if (count) {
      reference(d.data()+offset,c.data()+offset,a.data()+offset,count);
      depth_guide::pack(d.data()+offset,c.data()+offset,b.data()+offset,count);
    }
    if (a != b) return 1;
  }
  std::puts("PASS 1024 guide cases with unaligned inputs, random alpha, guard bytes and tails");
  if (argc < 2 || std::strcmp(argv[1],"--bench")) return 0;
  for (size_t side : {392,518,784}) {
    Bytes d(side*side), c(4*d.size()), a(c.size()), b(c.size());
    noise(d); noise(c);
    std::vector<double> old, fast;
    for (int i = 0; i < 51; ++i) {
      auto left = [&] { old.push_back(measure(reference, d, c, a)); };
      auto right = [&] { fast.push_back(measure(depth_guide::pack, d, c, b)); };
      if (i%2) left(),right(); else right(),left();
      if (a != b) return 2;
      d[gen()%d.size()] ^= 127;
    }
    std::sort(old.begin(),old.end());
    std::sort(fast.begin(),fast.end());
    std::printf("%zu x %zu median us (51 x 16), reference %.3f, packed %.3f, identical\n",side,side,old[25],fast[25]);
  }
}
