#include "desktop_home.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>
#include <random>

int main() {
  using namespace desktophome;
  std::mt19937 rng(40261);
  for (int count : {0,1,2,3,4,5,6,7,8,9,10,12,25,100,1000,10000}) {
    for (int reach=0; reach<=3; ++reach) {
      const bool ring = count > 2*reach + 1;
      for (int t=0; t<1000; ++t) {
        float at = t < 200 ? float((t%5-2)*count + (t/5)%10 - 5) + .25f*(t/50)
                           : std::uniform_real_distribution<float>(-3.f*count,3.f*count)(rng);
        if (!ring) at = std::clamp(at,0.f,float(std::max(0,count-1)));
        auto visible = [&](int k) {
          const float d = float(k) - at;
          return std::abs(ring ? d-count*std::round(d/count) : d) <= reach+.5f;
        };
        std::vector<int> expected, actual;
        for (int k=0;k<count;++k) if (visible(k)) expected.push_back(k);
        int visited = 0;
        shelfCandidates(count, reach, at, [&](int k) {
          ++visited;
          if (visible(k)) actual.push_back(k);
        });
        assert(visited <= 8 && actual == expected);
      }
    }
  }
  for (float w : {360.f, 570.f, 671.f, 672.f, 751.f, 752.f, 915.f, 1100.f, 1512.f}) {
    for (float h : {240.f, 312.f, 422.f, 640.f, 905.f}) {
      std::vector<Tile> all;
      int fullRow = 0;
      for (int i=0; i<50; ++i) {
        const auto t = tile(w,h,i);
        if (i>=firstCover) {
          assert(t.h>=1.2f*t.w);
          if (t.x==pad) ++fullRow;
          if (i==firstCover && split(w,h)) {
            if (belowFeature(w,h)) {
              assert(all[1].x == all[0].x && all[1].y >= all[0].y+all[0].h);
              assert(all[1].y+all[1].h == t.y+t.h);
            } else assert(t.y==all[0].y && t.h==all[0].h);
          }
        }
        assert(t.w > 0 && t.h > 0 && t.x >= 0 && t.x+t.w <= w+.001f);
        assert(pinned(i) == (i>=1 && i<firstCover));
        if (belowFeature(w,h) && i<2) assert(t.y+t.h < h);
        else if (pinned(i)) assert(t.y+t.h <= toolbar(w));
        else assert(t.y >= toolbar(w));
        for (auto r : all)
          assert(t.x >= r.x+r.w || t.y >= r.y+r.h || r.x >= t.x+t.w || r.y >= t.y+t.h);
        all.push_back(t);
      }
      assert(fullRow >= 2);
    }
  }
  const auto first = tile(1084,458,firstCover), second = tile(1084,458,firstCover+5);
  assert(first.x>second.x && second.x==pad && second.y>first.y && second.y<458-pad && first.w>=125);
  // The favourites' row takes the band beside the feature and the covers begin below it.
  for (float w : {740.f, 1084.f, 1600.f}) for (float h : {312.f, 458.f, 900.f}) {
    const auto band = shelfBand(w,h), hero = tile(w,h,0), cover = tile(w,h,firstCover,true), plain = tile(w,h,firstCover);
    assert(shelved(w,h,true) && !shelved(w,h,false) && band.x >= hero.x+hero.w && band.x+band.w <= w-pad+.5f);
    assert(plain.x == band.x && plain.y == band.y && plain.h == band.h);
    assert(cover.x == pad && cover.y >= band.y+band.h && cover.w == plain.w);
    const float front = band.h-36;
    const int reach = shelfReach(band.w,front);
    assert(reach >= 0 && reach <= 3);
    const auto centre = sleeve(0,front,float(reach));
    assert(std::abs(centre.x) < .01f && std::abs(centre.h-front) < .01f && centre.alpha == 1 && std::abs(centre.yaw) < .001f);
    float before = 0, size = centre.h;
    for (int d = 1; d <= reach; ++d) {
      // Mirrored, further out, smaller, and inside the band on every side.
      const auto right = sleeve(float(d),front,float(reach)), left = sleeve(float(-d),front,float(reach));
      assert(std::abs(right.x+left.x) < .01f && std::abs(right.w-left.w) < .01f && std::abs(right.yaw+left.yaw) < .001f);
      assert(right.x > before && right.h < size && right.alpha == 1 && right.light < 1 && right.yaw < 0);
      assert(right.x+right.w/2 <= band.w/2 && 6+front/2+right.y+right.h/2 <= band.h-26+.5f);
      before = right.x, size = right.h;
    }
    assert(sleeve(reach+.5f,front,float(reach)).alpha == 0 && std::abs(sleeve(reach+.25f,front,float(reach)).alpha-.5f) < .001f);
  }
  assert(!shelved(700,300,true) && !shelved(739,900,true));
  // The pointer carries the row only outside the front jacket, faster towards the band's end.
  assert(shelfPace(0,60,300) == 0 && shelfPace(60,60,300) == 0 && shelfPace(61,60,300) > 0);
  assert(shelfPace(180,60,300) > shelfPace(120,60,300) && std::abs(shelfPace(300,60,300)-4) < .001f);
  assert(shelfPace(900,60,300) == shelfPace(300,60,300));
  Library menu;
  assert(!menu.changeList(ListBase+1));
  menu.lists = true;
  assert(!menu.changeList(ListBase-1) && !menu.changeList(ListBase+int(List::Count)));
  assert(menu.changeList(ListBase+int(List::Hidden)) && menu.list == List::Hidden && !menu.modal());
  menu.search(true,false);
  assert(menu.scope==List::Hidden && !menu.needsHistory());
  menu.list = List::Stars;
  menu.search(true,false);
  assert(menu.global() && menu.needsHistory());
  menu.moveMatch(-1,5);
  assert(menu.match==4);
  menu.moveMatch(1,5);
  assert(menu.match==0);
  menu.search(false,true);
  assert(menu.global() && menu.match == -1);
  menu.lists=true;
  assert(menu.changeList(ListBase+int(List::Installed)));
  menu.search(false,true);
  assert(!menu.global() && menu.scope==List::Installed);
  menu.search(false,false);
  assert(!menu.refined);
  std::puts("Desktop library geometry and fixed controls passed");
}
