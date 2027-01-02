// Same link inputs as test_playback_menus.cpp. No window or running game required.
#include "vkui.h"
#include "idioma.h"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>

using namespace hudlayout;

static bool near(float a, float b) { return std::abs(a-b) < .1f; }
static bool fits(Box b, float w, float h) {
  return b.x >= -.1f && b.y >= -.1f && b.w > 0 && b.h > 0 && b.x+b.w <= w+.1f && b.y+b.h <= h+.1f;
}

static void anchors() {
  Layout l = defaults;
  l[Fps] = {125,990,-90,true};
  assert(encode(decode(encode(l))) == encode(l));
  for (const auto *text : {"", "1", "1|10,0,60", "1|0,500,50|-|-|-|-|-|-x",
                           "1|-|-|1001,0,0|-|-|-|-", "1|0,0,-181|-|-|-|-|-|-",
                           "1|999999999999999999999,0,0|-|-|-|-|-|-"})
    assert(encode(decode(text)) == encode(defaults));
  for (int a = -180; a <= 180; a += 15) {
    for (int x : {0,500,1000}) for (int y : {0,500,1000}) {
      const Box source{819,30,570,123}, area{0,0,300,450};
      const auto t = fit({x,y,a,true},source,area);
      const auto b = t.bounds(source);
      assert(fits(b,area.w,area.h) && near(b.x,(area.w-b.w)*x/1000) && near(b.y,(area.h-b.h)*y/1000));
      auto point = t.map(930,130);
      auto local = t.local(point.x,point.y);
      assert(near(local.x,930) && near(local.y,130));
    }
  }
  for (auto part : {Controls,Frames,Gpu}) l[part] = {0,0,0,true};
  const auto stripFor = [&](Part k) { return strip(l,k,380,720,6,84,96); };
  const Box a = stripFor(Controls), b = stripFor(Frames), c = stripFor(Gpu);
  assert(fits(a,380,720) && fits(b,380,720) && fits(c,380,720));
  assert(a.x+a.w <= b.x+.01f && b.x+b.w <= c.x+.01f);
}

static void editorTest(Hud &hud) {
  auto &s = hud.state();
  s = Hud::State{};
  s.panel = s.marco = true;
  auto &e = hud.layoutEditor;
  e.open = true;
  hud.setScale(1);
  for (const auto &[w,h] : {std::pair{1366,768}, {768,1366}, {740,480}, {2560,1440}}) {
    for (int k = 0; k < 3; ++k) {
      hud.begin(w,h);
      const auto &b = e.canvas;
      for (auto button : e.buttons) assert(fits(button,w/e.factor,h/e.factor));
      auto ctr = e.transforms[Controls].bounds(e.sources[Controls]);
      const float grabX = ctr.w/2, grabY = ctr.h/2;
      e.press((ctr.x+grabX)*e.factor,(ctr.y+grabY)*e.factor);
      assert(e.dragging && e.selected == Controls);
      e.move((b.x+grabX+3)*e.factor,(b.y+b.h-grabY-1)*e.factor);
      e.dragging = false;
      assert(e.draft[Controls].x == 0 && e.draft[Controls].y == 1000);
      e.action(Plus);
      assert(e.draft[Controls].degrees == 15);
      e.action(Vertical);
      hud.begin(w,h);
      ctr = e.transforms[Controls].bounds(e.sources[Controls]);
      assert(ctr.h > ctr.w && near(ctr.x,b.x) && near(ctr.y+ctr.h,b.y+b.h));
      e.action(ResetAll);
      assert(encode(e.draft) == encode(defaults));
      e.action(Aspect);
    }
  }
  e.action(Cancel);
  assert(!e.open && encode(hud.layout) == encode(defaults));
}

static void interactive(Hud &hud, int w, int h, bool video, int angle) {
  auto &s = hud.state();
  s = Hud::State{};
  s.pastilla2D = video;
  s.fpsModo = video ? 3 : 1;
  s.fpsJuego = s.fpsCapa = 60;
  s.fpsCuadro = s.engranaje = s.modoVisible = s.focoVisible = s.fgEdge = true;
  s.gpu.available = true;
  s.fg.video = s.fg.videoWeft = video;
  s.fg.exe = video ? "" : "Example.exe";
  s.fg.mako = s.fg.generador = s.fg.lsfg = s.fg.medida = true;
  s.fg.modelo = 2;
  s.fg.videoModelo = 1;
  hud.layout = defaults;
  hud.layout[Controls] = {0,1000,angle,true};
  hud.layout[Fps] = {1000,0,-angle,true};
  hud.layout[Frames] = {500,0,angle,true};
  hud.layout[Gpu] = {1000,500,angle,true};
  hud.layout[Notices] = {0,0,angle,true};
  hud.showOverlay(Hud::PillEntry::Pointer);
  hud.begin(w,h);
  const float scale = hud.scale();
  Box b;
  assert(hud.pillBounds(&b.x,&b.y,&b.w,&b.h));
  assert(fits(b,w,h) && near(b.x,0) && near(b.y+b.h,h));
  assert(hud.hit(b.x+b.w/2,b.y+b.h/2) == Hud::HitExpandPill);
  assert(hud.hit(w-1,1) == Hud::HitNone);
  if (angle == 45) {
    bool corner = false, center = false;
    hud.rotatedInput(false,1.f,1.f,[&](int x,int y,int width,int height) {
      const Box band{float(x),float(y),float(width),float(height)};
      corner |= band.inside(b.x+3,b.y+b.h-3);
      center |= band.inside(b.x+b.w/2,b.y+b.h/2);
    });
    assert(!corner && center);
  }
  assert(hud.fpsBoxBounds(&b.x,&b.y,&b.w,&b.h));
  assert(fits(b,w,h) && near(b.x+b.w,w) && near(b.y,0));
  hud.showOverlay();
  hud.begin(w,h);
  auto checkTargets = [&](int group, Hud::Hit wanted) {
    bool found = false;
    for (const auto &t : hud.padTargets()) {
      if (t.group != group || (wanted != Hud::HitNone && wanted != t.hit)) continue;
      if (group == 2 && !hud.fgOptionEnabled((t.hit-Hud::HitFgOpcion0)/8,(t.hit-Hud::HitFgOpcion0)%8)) continue;
      const float x = (t.x+t.w/2)*scale, y = (t.y+t.h/2)*scale;
      assert(x >= 0 && x < w && y >= 0 && y < h);
      assert(hud.hit(x,y) == t.hit);
      found = true;
    }
    assert(found);
  };
  checkTargets(0,Hud::HitEngranaje);
  if (!video) {
    s.menuNormal = true;
    s.focoAuto = false;
    hud.begin(w,h);
    checkTargets(1,Hud::HitDepth);
    for (const auto &t : hud.padTargets()) if (t.hit == Hud::HitDepth) {
      hud.dragTo(t.hit,(t.x+t.w/2)*scale,(t.y+t.h/2)*scale);
      assert(std::abs(s.depth - 50) <= 1);
    }
    s.menuNormal = false;
  }
  s.overlayOn = false;
  hud.begin(w,h);
  assert(hud.huecoDeLaPastilla(&b.x,&b.y,&b.w,&b.h));
  assert(near(b.x,0) && near(b.y+b.h,h) && fits(b,w,h));
  assert(hud.onFgStrip(w/2,0) && hud.onFgStrip(w-1,h/2,true));
  for (bool gpu : {true,false}) {
    s.menuFg = true;
    s.gpu.left = gpu;
    hud.begin(w,h);
    assert(hud.menuFgBounds(&b.x,&b.y,&b.w,&b.h) && fits(b,w,h));
    checkTargets(2,Hud::HitNone);
    assert(hud.fpsBoxBounds(&b.x,&b.y,&b.w,&b.h) && near(b.x+b.w,w) && near(b.y,0));
    s.menuFg = false;
    hud.begin(w,h);
  }
  s.ask = true;
  s.askActualizacion = "5.0";
  hud.begin(w,h);
  assert(hud.askBounds(&b.x,&b.y,&b.w,&b.h) && fits(b,w,h) && near(b.x,0) && near(b.y,0));
  checkTargets(3,Hud::HitAskActualizar);
  s.ask = false;
  s.passiveNotice = "Saved";
  hud.begin(w,h);
  assert(hud.askBounds(&b.x,&b.y,&b.w,&b.h) && fits(b,w,h) && near(b.x,0) && near(b.y,0));
  assert(hud.hit(b.x+b.w/2,b.y+b.h/2) == Hud::HitNone);
}

static void passiveLayers(Hud &hud) {
  auto &s = hud.state();
  s = Hud::State{};
  s.overlayOn = false;
  hud.layout = defaults;
  hud.layout[Guide] = {0,0,90,true};
  hud.layout[Diagnostics] = {0,500,90,true};
  s.padDeskHints = true;
  hud.setScale(1);
  hud.begin(1280,720);
  Box b;
  assert(hud.askBounds(&b.x,&b.y,&b.w,&b.h) && near(b.x,0) && near(b.y,0) && fits(b,1280,720));
  assert(hud.hit(b.w/2,b.h/2) == Hud::HitNone);
  s.padDeskHints = false;
  s.compactDepthCard = true;
  hud.setDepthThumbnail({255,255,0,0},2,2,"");
  hud.begin(1280,720);
  assert(hud.askBounds(&b.x,&b.y,&b.w,&b.h) && near(b.x,0) && near(b.y+b.h/2,360) && near(b.w,180));
  std::vector<float> pixels;
  hud.pintarCpu(b.x,b.y,int(b.w),int(b.h),pixels);
  assert(pixels[4*(160*180+20)] < .1f && pixels[4*(160*180+160)] > .9f);
  s.compactDepthCard = false;
  s.fgEdge = s.gpu.available = true;
  hud.layout[Controls] = {500,1000,0,true};
  hud.layout[Frames] = {0,500,0,true};
  hud.layout[Gpu] = {500,0,0,true};
  s.edgeHint = 1;
  s.edgeLightsOnly = true;
  hud.begin(1280,720);
  hud.pintarCpu(0,0,1280,720,pixels);
  auto alpha = [&](int x,int y) { return pixels[(y*1280+x)*4+3]; };
  assert(alpha(640,719) > .1f && alpha(640,0) > .1f && alpha(0,360) > .1f);
  assert(alpha(1279,360) < .01f && alpha(1200,0) < .01f);
}

int main() {
  anchors();
  Hud hud;
  std::string err;
  assert(hud.buildAtlas(&err));
  hud.animaciones(false);
  editorTest(hud);
  for (auto [w,h] : {std::pair{1366,768}, {768,1366}, {2560,1440}, {3840,2160}}) {
    hud.setScale(w == 3840 ? 1.5f : 1.f);
    for (int angle : {0,15,45,90,135,180,-90,-15})
      for (bool video : {false,true}) interactive(hud,w,h,video,angle);
  }
  passiveLayers(hud);
  std::puts("PASS layout, transforms, editor and 64 viewer configurations");
}
