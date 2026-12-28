// Run with two optional wire packets produced by the Windows executable.
// This exercises the same file access, lease and freshness gates as DepthNet.
#include "provider_input.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <thread>
#include <iostream>

namespace fs = std::filesystem;
using namespace providerdepth;

int main(int argc, char **argv) {
  if (argc != 1 && argc != 3) return 2;
  char temp[] = "/tmp/spatialhub-map-XXXXXX";
  if (!mkdtemp(temp)) return 1;
  const fs::path root(temp), folder = root/"spatialhub-vm.lab.@maps";
  fs::create_directory(folder);
  fs::permissions(folder,fs::perms::owner_all);
  const auto name = folder/"testgame.shdepth";
  const auto lease = (root/"spatialhub-vm.lab.testgame").string();
  auto lock = [](const std::string &file) {
    int fd = ::open(file.c_str(),O_RDWR|O_CREAT|O_EXCL,0600);
    if (fd < 0 || ::flock(fd, LOCK_EX|LOCK_NB)) std::abort();
    return fd;
  };
  const int app = lock(lease);
  Bytes a,b;
  if (argc == 3) {
    auto packet = [](const char *p) {
      std::ifstream in(p, std::ios::binary);
      return Bytes(std::istreambuf_iterator<char>(in), {});
    };
    a = packet(argv[1]);
    b = packet(argv[2]);
  } else {
    if (!encode(a,5,11,Bytes(pixels,3)) || !encode(b,5,12,Bytes(pixels,92))) return 1;
  }
  if (!valid(a) || !valid(b)) return 1;
  auto write = [&](const Bytes &bytes) {
    std::ofstream f(name,std::ios::binary);
    f.write(reinterpret_cast<const char *>(bytes.data()), bytes.size());
  };
  Input input;
  std::vector<float> map;
  write(a);
  assert(!input.poll(lease,map));
  assert(!Input::publishView(lease,{true,0xf2666e,1,0x120b0c,0x261617}));
  const auto follow = (root/"spatialhub-vm.lab.@screen.follow").string();
  const int activity = lock(follow);
  assert(Input::publishView(follow,{true,0x010203,42}));
  assert(fs::is_regular_file(folder/"@virtualhub.@screen"));
  assert(!input.poll(follow,map));
  ::close(activity);
  assert(!Input::publishView(follow,{true,0x010203,43}));
  const int opt = lock(lease+".provider");
  assert(Input::publishView(lease,{true,0xf2666e,1,0x120b0c,0x261617}));
  virtualhub::Windows windows;
  virtualhub::View v;
  const auto viewFile = folder/"@virtualhub.testgame";
  const auto getView = [&]() {
    std::ifstream in(viewFile,std::ios::binary);
    return virtualhub::decode(Bytes(std::istreambuf_iterator<char>(in),{}),v);
  };
  assert(getView() && v.shader && v.rgb == 0xf2666e && v.background == 0x120b0c && v.surface == 0x261617);
  assert(windows.refresh({{"testgame",v}},1).empty());
  assert(windows.refresh({{"testgame",v}},1.1).empty());
  assert(Input::publishView(lease,{false,0x66b8ff,2}));
  assert(getView() && !v.shader && v.rgb == 0x66b8ff);
  assert(windows.refresh({{"testgame",v},{"../bad",v}},1.75).size()==1);
  assert(windows.refresh({{"testgame",v}},4.8).empty());
  std::ofstream(viewFile) << "unrelated";
  assert(!Input::publishView(lease,{false,0x66b8ff,3}));
  fs::remove(viewFile);
  fs::create_symlink(name,viewFile);
  assert(!Input::publishView(lease,{false,0x66b8ff,4}));
  fs::remove(viewFile);
  assert(!input.poll(lease,map));
  write(b);
  assert(input.poll(lease,map));
  assert(map.size()==pixels && map.front()==b[header]/255.f && map.back()==b.back()/255.f);
  assert(input.poll(lease,map));
  std::this_thread::sleep_for(std::chrono::milliseconds(240));
  assert(!input.poll(lease,map));
  write(a);
  assert(!input.poll(lease,map));
  write(b);
  assert(input.poll(lease,map));
  auto copy=b;
  copy.back() ^= 1;
  write(copy);
  assert(!input.poll(lease,map));
  write(Bytes{1,2});
  assert(!input.poll(lease,map));
  fs::rename(name, folder/"linktarget");
  fs::create_symlink(folder/"linktarget",name);
  assert(!input.poll(lease,map));
  fs::remove(name);
  write(a);
  assert(!input.poll(lease,map));
  write(b);
  assert(input.poll(lease,map));
  const auto screen = (root/"spatialhub-vm.lab.@screen").string();
  int screenApp = lock(screen);
  int screenProvider = lock(screen+".provider");
  std::ofstream(folder/"@foreground") << "../testgame";
  assert(!input.poll(screen,map));
  std::ofstream(folder/"@foreground") << "testgame";
  write(a);
  assert(!input.poll(screen,map));
  write(b);
  assert(input.poll(screen,map));
  ::close(opt);
  assert(!input.poll(screen,map));
  assert(Input::publishView(screen,{false,0x66b8ff,5}));
  fs::remove(folder/"@virtualhub.@screen");
  ::close(screenProvider);
  ::close(screenApp);
  assert(!input.poll(lease,map));
  ::close(app);
  assert(slug("Game 42 -- test!") == "game-42-test");
  assert(slug(std::string(100,'a')).empty());
  fs::remove_all(root);
  std::cout << "Provider packets, normalization, leases, expiry and malformed inputs passed\n";
}
