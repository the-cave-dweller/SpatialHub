// c++ -std=c++17 -Isrc tools/test_panel_cache.cpp -o /tmp/test_panel_cache
#include "panel_cache.h"
#include <cassert>
#include <fstream>
#include <thread>

namespace pc=panelcache;
struct Game {
  std::shared_ptr<const std::vector<uint8_t>> cara,originalAspect;
  int caraW=280,caraH=420,originalW=210,originalH=265;
};

int main() {
  char scratch[]="/tmp/spatialhub-cache-XXXXXX";
  assert(mkdtemp(scratch));
  setenv("XDG_CACHE_HOME",scratch,1);
  unsetenv("SPATIALHUB_NO_PANEL_CACHE");
  const std::string root=scratch;
  const std::string manifest=root+"/appmanifest_33.acf";
  std::ofstream(manifest)<<"old";
  uint64_t rev=0;
  int parsed=0;
  auto scan=[&](std::string name) {
    pc::Index index;
    pc::Title title;
    assert(index.get(manifest,title,[&](pc::Title &t) {
      ++parsed;
      t={"33",name,123,4};
      return true;
    },rev));
    assert(title.id=="33" && title.name==name && title.flags==4 && title.last==123);
    index.finish();
  };
  scan("Game \"one\"");
  scan("Game \"one\"");
  assert(parsed==1);
  const auto before=rev;
  const auto date=std::filesystem::last_write_time(manifest);
  std::ofstream(manifest+".new")<<"new";
  std::filesystem::last_write_time(manifest+".new",date);
  std::filesystem::rename(manifest+".new",manifest);
  scan("Game Two");
  assert(parsed==2 && before!=rev);
  pc::Index empty;
  empty.finish();
  scan("Game Two");
  assert(parsed==3);
  std::ofstream(pc::slot("steam.index"))<<"damaged!";
  scan("Game Two");
  assert(parsed==4);

  std::string image=root+"/sample.jpg";
  std::ofstream(image)<<"source";
  Game a,b;
  a.cara=std::make_shared<std::vector<uint8_t>>(280*420*4,134);
  a.originalAspect=std::make_shared<std::vector<uint8_t>>(210*265*4,52);
  pc::Artwork cache(image);
  assert(!cache.get(b) && cache.put(a) && cache.get(b));
  assert(*a.cara==*b.cara && *a.originalAspect==*b.originalAspect);
  assert(b.originalW==210 && b.originalH==265);
  assert(!pc::Artwork(image,144,216).get(b));
  std::ofstream(cache.path,std::ios::in|std::ios::out).put('!');
  assert(!cache.get(b));
  assert(pc::save(cache.path,cache.version+" 280 420 999999 1\ninvalid"));
  assert(!cache.get(b));
  assert(cache.put(a));
  std::ofstream(image+".new")<<"change";
  std::filesystem::rename(image+".new",image);
  assert(!pc::Artwork(image).get(b));
  assert(!cache.put(a));  // An in-flight decode must not replace a newer version.
  std::filesystem::remove(image);
  assert(!pc::Artwork(image).get(b));

  std::string bytes;
  const auto file=pc::slot("offers.count");
  assert(pc::save(file,"13 0"));
  assert(pc::read(file,64,bytes,600) && bytes=="13 0");
  std::filesystem::last_write_time(file,std::filesystem::file_time_type::clock::now()-std::chrono::minutes(12));
  assert(!pc::read(file,64,bytes,600));
  auto writer=[&](char c){
    for(int i=0;i<20;++i) assert(pc::save(file,std::string(20,c)));
  };
  std::thread one(writer,'a'),two(writer,'b');
  one.join(); two.join();
  assert(pc::read(file,64,bytes));
  assert(bytes==std::string(20,'a') || bytes==std::string(20,'b'));
  pc::trim(0);
  assert(!std::filesystem::exists(cache.path) && std::filesystem::exists(file));
  std::filesystem::remove_all(root);
  std::puts("Panel cache: reuse, invalidation, geometry, corruption, pruning, expiry and atomic writers passed");
}
