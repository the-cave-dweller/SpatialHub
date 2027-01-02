/* vkui.cpp — atlas (fonts + masks), interface layout and mouse handling. */
#include "attract.h"   /* (3.1) the covers' wait range */
#include "vkui.h"
#include "desktop_home.h"
#include "forge_presence.h"
#include "video_fps.h"
#include "wheel_pulse.h"   /* (3.0.14) */
#include "cursor3d.h"   /* (2.0) the hub cursor's outline, for its picture in Ajustes */
#include "edge_scroll.h"
#include "games_order.h"
#include "panel_layout.h"
#include "pinned_tabs.h"   /* (3.1) the tab row, chosen by each user */
#include "chip_menu.h"   /* (3.2.4) the monitor chips' drop-down, opened by a click */
#include "chip_page.h"   /* (3.1.2) a page opened from its chip docks to the row's edge */
#include "panel_window.h"   /* (3.1) the hub in a window of its own */
#include "settings_sections.h"   /* (3.0.30) Ajustes by sections: the tiles' grid */
#include "option_conflicts.h"
#include "fg_next_launch.h"   /* (3.2.18) why a generator waits for the game's next launch, or cannot run in it */   /* (3.0.6) options that break each other */
#include "depth_memory.h"
#include "edge_menu.h"
#include "fg_pacing.h"
#include "fg_menu.h"
#include "pad_focus.h"
#include "pad_cover.h"
#include "pad_panel.h"
#include "pad_symbols.h"
#include "pad_order.h"
#include "oem.h"
#include "reach.h"
#include "relief_presets.h"
#include "marca.h"
#include "video_previews.h"

#include <thread>
#include "idioma.h"
#include "rendimiento.h"
#include "shaderhub.h"
#include "logo_mascara.inc"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <unistd.h>

#ifdef HAVE_FREETYPE
#include <ft2build.h>
#include FT_FREETYPE_H
#endif
/* (v1.16) Barlow, inside the program (cmake/embed.cmake, from assets/fuentes) */
#include "kBarlowNormal.h"
#include "kBarlowSemi.h"

namespace {
const char *kFontPaths[] = {
    "/usr/share/fonts/TTF/DejaVuSans.ttf", "/usr/share/fonts/TTF/NotoSans-Regular.ttf",
    "/usr/share/fonts/TTF/LiberationSans-Regular.ttf", "/usr/share/fonts/dejavu/DejaVuSans.ttf",
    "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
};
constexpr int kFontPx = 26;   /* baked size of the atlas; the square is scaled afterwards */
/* the typeface of the Chinese and Japanese languages (v1.07): DejaVu does not bring those letters. It is a collection
   (.ttc) with one face per language; the one with JP or SC in its name is chosen. */
const char *kCjkPaths[] = {
    "/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc",
    "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
    "/usr/share/fonts/google-noto-sans-cjk-fonts/NotoSansCJK-Regular.ttc",
    "/usr/share/fonts/google-noto-cjk/NotoSansCJK-Regular.ttc",
    "/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.otf",
    "/usr/share/fonts/TTF/NotoSansCJK-Regular.ttc",
    "/usr/share/fonts/wenquanyi/wqy-microhei/wqy-microhei.ttc",
    "/usr/share/fonts/truetype/wqy/wqy-microhei.ttc",
};

unsigned nextCp(const std::string &s, size_t &i) {
  unsigned char c = (unsigned char)s[i];
  if (c < 0x80) { i++; return c; }
  if ((c & 0xE0) == 0xC0 && i + 1 < s.size()) {
    unsigned v = ((unsigned)(c & 0x1F) << 6) | (unsigned)(s[i + 1] & 0x3F);
    i += 2;
    return v;   /* if the atlas does not have it, it is drawn below as a space */
  }
  if ((c & 0xF0) == 0xE0 && i + 2 < s.size()) {
    unsigned v = ((unsigned)(c & 0x0F) << 12) | ((unsigned)(s[i + 1] & 0x3F) << 6) | (unsigned)(s[i + 2] & 0x3F);
    i += 3;
    return v;   /* before, the euro, the dash and the pretty quotes jumped to "?" here */
  }
  i++;
  return '?';
}

/* coverage of a rounded square: 1 inside, 0 outside, 1-pixel band */
uint8_t roundedCover(int px, int py, int size, float radius) {
  float c = (float)size * 0.5f;
  float inner = c - radius;
  float dx = std::fabs(px + 0.5f - c) - inner;
  float dy = std::fabs(py + 0.5f - c) - inner;
  float ox = std::max(dx, 0.0f), oy = std::max(dy, 0.0f);
  /* signed distance of the rounded rectangle: inside is negative. Subtracting the radius was missing, so the opaque area
     was shrunk by a radius on each side and the drawn box came out smaller than the real one: the options' letters were
     seen outside their frame (and the viewer's pill and cards also came out trimmed). */
  float dist = std::hypot(ox, oy) + std::min(std::max(dx, dy), 0.0f) - radius;
  float a = 0.5f - dist;
  if (a <= 0.0f) return 0;
  if (a >= 1.0f) return 255;
  return (uint8_t)(a * 255.0f);
}

/* from a signed distance (negative inside) to coverage, with a 1-pixel band */
uint8_t cubre(float dist) {
  float a = 0.5f - dist;
  if (a <= 0.0f) return 0;
  if (a >= 1.0f) return 255;
  return (uint8_t)(a * 255.0f);
}

/* (v1.16) a section label in CAPITALS, in sentence case («TARJETAS GRÁFICAS» → «Tarjetas gráficas»), like vkDaedalus's
   groups. Acronyms and what carries figures (DLSS, HUD, 3D...) stay as they are; Steam and gamescope, with their name */
std::string enFrase(const std::string &t) {
  static const char *kSiglas[] = {"DLSS", "HUD", "FPS", "GPU", "VRR", "IA", "AI", "LUT", "SBS", "MAKO", "NVIDIA", "AMD", "CPU", "RAM"};
  static const std::pair<const char *, const char *> kNombres[] = {{"STEAM", "Steam"}, {"GAMESCOPE", "Gamescope"}, {"ODYSSEYVK", "OdysseyVK"},
                                                                     {"SPATIALHUB", "SpatialHub"}, {"SHADERHUB", "ShaderHub"},
                                                                     {"HEROIC", "Heroic"}, {"LUTRIS", "Lutris"}, {"FAUGUS", "Faugus"}};   /* (1.98) */
  std::string out;
  size_t i = 0;
  bool primera = true;
  char sep = 0;
  while (i < t.size()) {
    size_t j = t.find_first_of(" -", i);   /* the hyphen separates too: «3D-ПРОСМОТРЩИК» */
    if (j == std::string::npos) j = t.size();
    const char este = j < t.size() ? t[j] : 0;
    std::string p = t.substr(i, j - i);
    bool tal = std::any_of(p.begin(), p.end(), [](unsigned char c) { return std::isdigit(c); });
    for (const char *sg : kSiglas) tal = tal || p == sg;
    std::string nombre;
    for (const auto &nm : kNombres)
      if (p == nm.first) nombre = nm.second;
    if (!nombre.empty()) {
      p = nombre;
    } else if (!tal) {
      std::string q;
      bool inicio = true;
      for (size_t k = 0; k < p.size();) {
        const unsigned char c = (unsigned char)p[k];
        const bool deja = primera && inicio;
        if (c < 0x80) {
          q += deja ? (char)c : (char)std::tolower(c);
          k++;
        } else if (c == 0xC3 && k + 1 < p.size()) {   /* latin-1: À..Þ → à..þ (except ×) */
          const unsigned char d = (unsigned char)p[k + 1];
          q += (char)c;
          q += (char)(!deja && d >= 0x80 && d <= 0x9E && d != 0x97 ? d + 0x20 : d);
          k += 2;
        } else if (c == 0xD0 && k + 1 < p.size() && !deja) {   /* Cyrillic: А..П → а..п, Р..Я → р..я, Ё → ё */
          const unsigned char d = (unsigned char)p[k + 1];
          if (d >= 0x90 && d <= 0x9F) q += (char)0xD0, q += (char)(d + 0x20);
          else if (d >= 0xA0 && d <= 0xAF) q += (char)0xD1, q += (char)(d - 0x20);
          else if (d == 0x81) q += (char)0xD1, q += (char)0x91;
          else q += (char)c, q += (char)d;
          k += 2;
        } else {
          const int largo = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : 2;
          q += p.substr(k, (size_t)largo);
          k += (size_t)largo;
        }
        inicio = false;
      }
      p = q;
    }
    if (sep) out += sep;
    out += p;
    sep = este;
    primera = false;
    i = j + 1;
  }
  return out;
}

float distSegmento(float px, float py, float ax, float ay, float bx, float by) {
  const float vx = bx - ax, vy = by - ay, wx = px - ax, wy = py - ay;
  float t = (wx * vx + wy * vy) / std::max(1e-6f, vx * vx + vy * vy);
  t = std::max(0.0f, std::min(1.0f, t));
  return std::hypot(px - (ax + t * vx), py - (ay + t * vy));
}
}  // namespace

#ifdef HAVE_FREETYPE
bool textImage(const std::vector<TextLine> &lines, float room, std::vector<uint8_t> &rgba, int *w, int *h) {
  FT_Library lib = nullptr;
  if (FT_Init_FreeType(&lib) != 0) return false;
  /* Barlow in its two weights, and for what they do not bring, the interface's own order: DejaVu and the CJK ones */
  std::vector<FT_Face> bold, normal, rest;
  auto memory = [&](const unsigned char *data, unsigned len, std::vector<FT_Face> &to) {
    FT_Face f = nullptr;
    if (FT_New_Memory_Face(lib, data, (FT_Long)len, 0, &f) == 0) to.push_back(f);
  };
  memory(kBarlowSemi, kBarlowSemi_len, bold);
  memory(kBarlowNormal, kBarlowNormal_len, normal);
  auto file = [&](const char *p) {
    FT_Face f = nullptr;
    if (access(p, R_OK) == 0 && FT_New_Face(lib, p, 0, &f) == 0) rest.push_back(f);
    return f != nullptr;
  };
  for (const char *p : kFontPaths)
    if (file(p)) break;
  for (const char *p : kCjkPaths)
    if (file(p)) break;
  auto faceOf = [&](unsigned cp, bool b) -> FT_Face {
    for (const std::vector<FT_Face> *v : {b ? &bold : &normal, &rest})
      for (FT_Face f : *v)
        if (FT_Get_Char_Index(f, cp) != 0) return f;
    return nullptr;
  };
  auto advance = [&](const std::string &s, float px, bool b) {
    float x = 0.0f;
    for (size_t i = 0; i < s.size();) {
      const unsigned cp = nextCp(s, i);
      FT_Face f = faceOf(cp, b);
      if (!f) continue;
      FT_Set_Pixel_Sizes(f, 0, (FT_UInt)std::lround(px));
      if (FT_Load_Char(f, cp, FT_LOAD_NO_BITMAP) == 0) x += (float)f->glyph->advance.x / 64.0f;
    }
    return x;
  };
  /* the lines as they go: by words, and a word wider than the room by letters; the last one, if there is more, with its dots */
  struct Row {
    std::string text;
    const TextLine *of;
    float width;
  };
  std::vector<Row> rows;
  float wide = 0.0f, tall = 0.0f;
  for (const TextLine &l : lines) {
    if (l.text.empty() || l.px < 4.0f) continue;
    std::vector<std::string> split;
    std::string line;
    for (size_t i = 0; i < l.text.size();) {
      size_t e = i;
      while (e < l.text.size() && l.text[e] != ' ') nextCp(l.text, e);
      const std::string word = l.text.substr(i, e - i), with = line.empty() ? word : line + " " + word;
      if (line.empty() || advance(with, l.px, l.bold) <= room) line = with;
      else split.push_back(line), line = word;
      while (advance(line, l.px, l.bold) > room) {
        size_t cut = 0;
        for (size_t k = 0; k < line.size();) {
          const size_t before = k;
          nextCp(line, k);
          if (before > 0 && advance(line.substr(0, k), l.px, l.bold) > room) break;
          cut = k;
        }
        if (cut == 0 || cut >= line.size()) break;
        split.push_back(line.substr(0, cut)), line = line.substr(cut);
      }
      i = e;
      while (i < l.text.size() && l.text[i] == ' ') i++;
    }
    if (!line.empty()) split.push_back(line);
    if ((int)split.size() > std::max(1, l.most)) {
      split.resize((size_t)std::max(1, l.most));
      std::string &last = split.back();
      while (!last.empty() && advance(last + "…", l.px, l.bold) > room) {
        size_t k = 0, before = 0;
        while (k < last.size()) before = k, nextCp(last, k);
        last.resize(before);
      }
      last += "…";
    }
    for (const std::string &s : split) {
      rows.push_back({s, &l, advance(s, l.px, l.bold)});
      wide = std::max(wide, rows.back().width), tall += 1.16f * l.px;
    }
    tall += l.after;
  }
  const bool any = !rows.empty();
  if (any) {
    const int pad = 4, W = (int)std::ceil(wide) + 2 * pad, H = (int)std::ceil(tall) + 2 * pad;
    std::vector<float> acc((size_t)W * H * 4u, 0.0f);
    float y = (float)pad;
    for (size_t r = 0; r < rows.size(); r++) {
      const TextLine &l = *rows[r].of;
      float x = (float)pad;
      for (size_t i = 0; i < rows[r].text.size();) {
        const unsigned cp = nextCp(rows[r].text, i);
        FT_Face f = faceOf(cp, l.bold);
        if (!f) continue;
        FT_Set_Pixel_Sizes(f, 0, (FT_UInt)std::lround(l.px));
        if (FT_Load_Char(f, cp, FT_LOAD_RENDER | FT_LOAD_NO_HINTING) != 0) continue;
        const FT_GlyphSlot g = f->glyph;
        const int gx = (int)std::lround(x) + g->bitmap_left, gy = (int)std::lround(y + 0.92f * l.px) - g->bitmap_top;
        for (int j = 0; j < (int)g->bitmap.rows; j++)
          for (int k = 0; k < (int)g->bitmap.width; k++) {
            const int tx = gx + k, ty = gy + j;
            if (tx < 0 || ty < 0 || tx >= W || ty >= H || g->bitmap.pixel_mode != FT_PIXEL_MODE_GRAY) continue;
            const float a = (float)g->bitmap.buffer[(size_t)j * (size_t)std::abs(g->bitmap.pitch) + (size_t)k] / 255.0f;
            float *q = &acc[((size_t)ty * W + (size_t)tx) * 4u];
            for (int c = 0; c < 3; c++) q[c] = l.color[c] * a + q[c] * (1.0f - a);
            q[3] = a + q[3] * (1.0f - a);
          }
        x += (float)g->advance.x / 64.0f;
      }
      y += 1.16f * l.px + (r + 1 == rows.size() || rows[r + 1].of != &l ? l.after : 0.0f);
    }
    rgba.resize(acc.size());
    for (size_t k = 0; k < acc.size(); k++) rgba[k] = (uint8_t)std::lround(255.0f * std::max(0.0f, std::min(1.0f, acc[k])));
    *w = W, *h = H;
  }
  for (const std::vector<FT_Face> *v : {&bold, &normal, &rest})
    for (FT_Face f : *v) FT_Done_Face(f);
  FT_Done_FreeType(lib);
  return any;
}
#else
bool textImage(const std::vector<TextLine> &, float, std::vector<uint8_t> &, int *, int *) { return false; }
#endif

bool Hud::buildAtlas(std::string *err) {
  // Leave room for both Barlow weights after the localized glyphs and HUD masks.
  const int lengua = idioma::actual();
  aw_ = 1024;
  ah_ = lengua == idioma::ZH ? 1792 : idioma::esCjk(lengua) ? 1536 : 1024;
  extra_.clear();
  for (Glyph &g : glyphs_) g = Glyph{};
  for (auto &tabla : glyphsB_)
    for (Glyph &g : tabla) g = Glyph{};
  hayBarlow_ = false;
  categoryHintWidth_ = -1;
  hasText_ = false;
  atlas_.assign((size_t)aw_ * (size_t)ah_, 0);
  shelfX_ = 1;
  shelfY_ = 1;
  shelfH_ = 0;

  auto place = [&](int w, int h, int *x, int *y) -> bool {
    if (shelfX_ + w + 1 > aw_) {
      shelfX_ = 1;
      shelfY_ += shelfH_ + 1;
      shelfH_ = 0;
    }
    if (shelfY_ + h + 1 > ah_) return false;
    *x = shelfX_;
    *y = shelfY_;
    shelfX_ += w + 1;
    shelfH_ = std::max(shelfH_, h);
    return true;
  };
  auto put = [&](int x, int y, int w, int h, const uint8_t *src) {
    for (int j = 0; j < h; j++)
      for (int i = 0; i < w; i++) atlas_[(size_t)(y + j) * (size_t)aw_ + (size_t)(x + i)] = src[(size_t)j * (size_t)w + (size_t)i];
  };
  /* leaves a mask in the atlas and notes its box IN atlas PIXELS (mask9 and icono convert them) */
  auto subir = [&](int w, int h, const std::vector<uint8_t> &m, Rect *dst) -> bool {
    int x, y;
    if (!place(w, h, &x, &y)) return false;
    put(x, y, w, h, m.data());
    *dst = {(float)x, (float)y, (float)w, (float)h};
    return true;
  };

  /* 1) white pixel: any plain fill comes from here */
  {
    /* 4x4 and not 2x2: the plain fill is sampled BETWEEN the two centre pixels. With the 2x2 block the sample straddled the
       atlas's black border and each fill came out graded (75 % top left, 100 % bottom right): it was seen in the sliders'
       heads and in the pill's background. */
    const std::vector<uint8_t> w4(16, 255);
    if (!subir(4, 4, w4, &white_)) { if (err) *err = "atlas sin sitio para el píxel blanco"; return false; }
  }

  /* 2) masks. The lozenge one (radius = half the side) makes the switch, the knob and any circle; the card one brings a
     radius of 24 over 96 so that the corners of the card at the edge come out clean even when stretched to 200 % (with the
     earlier 8 over 48 they blurred). */
  bool cupo = true;
  for (int which = 0; which < 2; which++) {
    const int size = 96;
    const float radius = which == 0 ? 48.0f : 24.0f;
    std::vector<uint8_t> m((size_t)size * (size_t)size);
    for (int j = 0; j < size; j++)
      for (int i = 0; i < size; i++) m[(size_t)j * (size_t)size + (size_t)i] = roundedCover(i, j, size, radius);
    maskRad_[which] = radius;
    cupo = subir(size, size, m, which == 0 ? &pill_ : &card_) && cupo;
  }
  {
    constexpr int size = 256;
    constexpr float radius = size * 0.5f - 2.0f;
    std::vector<uint8_t> disc((size_t)size * size);
    // Use a transparent margin so both edges of the feather are sampled at the four axes.
    for (int y = 0; y < size; ++y)
      for (int x = 0; x < size; ++x) {
        const float distance = std::hypot(x + 0.5f - size * 0.5f, y + 0.5f - size * 0.5f);
        disc[(size_t)y * size + x] = (uint8_t)std::lround(255.0f * std::clamp(0.5f + radius - distance, 0.0f, 1.0f));
      }
    cupo = subir(size, size, disc, &padLauncherDisc_) && cupo;
  }
  /* the launcher's outer glow: a disc drawn larger than what it lights, so that only its fading rim shows around it */
  {
    constexpr int size = 128;
    std::vector<uint8_t> glow((size_t)size * size);
    for (int y = 0; y < size; ++y)
      for (int x = 0; x < size; ++x) {
        const float d = std::hypot(x + 0.5f - size * 0.5f, y + 0.5f - size * 0.5f) / (size * 0.5f - 1.0f);
        const float k = std::clamp((1.0f - d) / (1.0f - kSoftDiscCore), 0.0f, 1.0f);
        glow[(size_t)y * size + x] = (uint8_t)std::lround(255.0f * k * k * (3.0f - 2.0f * k));
      }
    cupo = subir(size, size, glow, &softDisc_) && cupo;
  }
  /* (1.98) the controller's focus ring: the card's rounded box less the same one 4 points inside it, so that stretched with mask9
     the stroke stays as thick along the sides as at the corners */
  {
    const int size = 96;
    const float radius = 24.0f, stroke = 4.0f;
    std::vector<uint8_t> m((size_t)size * (size_t)size);
    for (int j = 0; j < size; j++)
      for (int i = 0; i < size; i++) {
        const float c = (float)size * 0.5f, inner = c - radius;
        const float dx = std::fabs((float)i + 0.5f - c) - inner, dy = std::fabs((float)j + 0.5f - c) - inner;
        const float dist = std::hypot(std::max(dx, 0.0f), std::max(dy, 0.0f)) + std::min(std::max(dx, dy), 0.0f) - radius;
        const float out = std::max(0.0f, std::min(1.0f, 0.5f - dist)), in = std::max(0.0f, std::min(1.0f, 0.5f - (dist + stroke)));
        m[(size_t)j * (size_t)size + (size_t)i] = (uint8_t)std::lround(255.0f * std::max(0.0f, out - in));
      }
    maskRad_[2] = radius;
    cupo = subir(size, size, m, &ring_) && cupo;
  }
  /* 2b) the card's drawings (v0.78). With aligned squares a clean diagonal does not come out: the close cross was made with
     eight stepped little squares. Now each sign is a mask with its smoothed edge: the cross, the checkbox's tick, the ring
     of the "?" and the `hueco` (everything left OUTSIDE a circle: each quarter serves to round a corner of an already
     painted drawing). */
  {
    const int n = 64;
    std::vector<uint8_t> cerrar((size_t)n * n), palomita((size_t)n * n), anillo((size_t)n * n), hueco((size_t)n * n),
        flecha((size_t)n * n);
    for (int j = 0; j < n; j++)
      for (int i = 0; i < n; i++) {
        const float x = (float)i + 0.5f, y = (float)j + 0.5f;
        const size_t p = (size_t)j * (size_t)n + (size_t)i;
        cerrar[p] = cubre(std::min(distSegmento(x, y, 17, 17, 47, 47), distSegmento(x, y, 17, 47, 47, 17)) - 3.4f);
        /* the upwards arrow of the update button (v0.95): the stroke and the two wings */
        flecha[p] = cubre(std::min(distSegmento(x, y, 32, 14, 32, 50),
                                   std::min(distSegmento(x, y, 32, 14, 15, 31), distSegmento(x, y, 32, 14, 49, 31))) - 3.6f);
        palomita[p] = cubre(std::min(distSegmento(x, y, 13, 34, 26, 47), distSegmento(x, y, 26, 47, 51, 19)) - 4.4f);
        const float rc = std::hypot(x - 32.0f, y - 32.0f);
        anillo[p] = cubre(std::fabs(rc - 27.0f) - 2.6f);
        hueco[p] = cubre(32.0f - rc);
      }
    // Keep the four geometric marks independent of the language font.
    constexpr int side = 32;
    std::vector<uint8_t> shape(side * side);
    for (int mark = 0; mark < 4; ++mark) {
      for (int j = 0; j < side; ++j) for (int i = 0; i < side; ++i) {
        const float x = i + .5f, y = j + .5f;
        float edge;
        if (mark == 0) edge = std::min(distSegmento(x,y,6,6,26,26), distSegmento(x,y,6,26,26,6));
        else if (mark == 1) edge = std::fabs(std::hypot(x-16.f,y-16.f)-12.5f);
        else if (mark == 2) edge = std::fabs(std::max(std::fabs(x-16.f),std::fabs(y-16.f))-10.5f);
        else edge = std::min({distSegmento(x,y,16,4,3,27), distSegmento(x,y,3,27,29,27), distSegmento(x,y,29,27,16,4)});
        shape[j * side + i] = cubre(edge - (mark == 0 ? 2.1f : 1.85f));
      }
      cupo = subir(side, side, shape, &padShapes_[mark]) && cupo;
    }
    cupo = subir(n, n, cerrar, &icoCerrar_) && cupo;
    cupo = subir(n, n, flecha, &icoFlecha_) && cupo;
    // Two curved arrows distinguish a library refresh from a software update.
    for (int j=0; j<n; ++j) for (int i=0; i<n; ++i) {
      float x = i+.5f, y = j+.5f;
      if (y > 32.f) { x = 64.f-x; y = 64.f-y; }
      const float arc = std::fabs(std::hypot(x-32.f,y-32.f)-21.f);
      const float arrow = std::min(distSegmento(x,y,39,26,53,26),distSegmento(x,y,53,26,53,12));
      flecha[j*n+i] = cubre(std::min(y<26.f ? arc : 20.f,arrow)-3.f);
    }
    cupo = subir(n, n, flecha, &icoSync_) && cupo;
    cupo = subir(n, n, palomita, &icoPalomita_) && cupo;
    cupo = subir(n, n, anillo, &icoAnillo_) && cupo;
    cupo = subir(n, n, hueco, &hueco_) && cupo;
    /* the gear (v0.84): an eight-tooth disc with its hole, to open the settings */
    std::vector<uint8_t> engranaje((size_t)n * n);
    for (int j = 0; j < n; j++)
      for (int i = 0; i < n; i++) {
        const float x = (float)i + 0.5f - 32.0f, y = (float)j + 0.5f - 32.0f;
        const float r = std::hypot(x, y), t = std::cos(8.0f * std::atan2(y, x));
        const float borde = 21.0f + 7.0f * std::max(0.0f, std::min(1.0f, (t + 0.15f) / 0.5f));
        engranaje[(size_t)j * (size_t)n + (size_t)i] = cubre(std::max(r - borde, 9.5f - r));
      }
    cupo = subir(n, n, engranaje, &icoEngranaje_) && cupo;
    /* the globe of the language button (v1.07): the outline, the equator, two parallels and a meridian */
    std::vector<uint8_t> globo((size_t)n * n);
    for (int j = 0; j < n; j++)
      for (int i = 0; i < n; i++) {
        const float x = (float)i + 0.5f - 32.0f, y = (float)j + 0.5f - 32.0f;
        const float r = std::hypot(x, y);
        float d = std::fabs(r - 26.0f) - 2.4f;
        if (r < 26.0f) {
          d = std::min(d, std::fabs(y) - 2.0f);
          d = std::min(d, std::fabs(std::fabs(y) - 13.0f) - 1.8f);
          d = std::min(d, std::fabs(x) - 2.0f);
          const float e = std::hypot(x / 12.0f, y / 26.0f);   /* the meridian edge on */
          d = std::min(d, std::fabs(e - 1.0f) * 12.0f - 2.0f);
        }
        globo[(size_t)j * (size_t)n + (size_t)i] = cubre(d);
      }
    cupo = subir(n, n, globo, &icoGlobo_) && cupo;
    /* the performance mode's bolt (experimental branch): a filled polygon, with 4x4 samples per point for the smooth edge */
    /* and the arrow that says the bolt's button drops down a menu: a thick V, filled the same way */
    auto poligono = [&](const float (*P)[2], int np, Rect *dest) {
      auto dentro = [&](float x, float y) {
        bool c = false;
        for (int a = 0, b = np - 1; a < np; b = a++)
          if (((P[a][1] > y) != (P[b][1] > y)) &&
              (x < (P[b][0] - P[a][0]) * (y - P[a][1]) / (P[b][1] - P[a][1]) + P[a][0]))
            c = !c;
        return c;
      };
      std::vector<uint8_t> m((size_t)n * n);
      for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++) {
          int k = 0;
          for (int sy = 0; sy < 4; sy++)
            for (int sx = 0; sx < 4; sx++)
              if (dentro((float)i + (sx + 0.5f) / 4.0f, (float)j + (sy + 0.5f) / 4.0f)) k++;
          m[(size_t)j * n + i] = (uint8_t)(k * 255 / 16);
        }
      return subir(n, n, m, dest);
    };
    static const float kRayo[][2] = {{38, 4}, {14, 36}, {29, 36}, {24, 60}, {50, 26}, {35, 26}, {44, 4}};
    static const float kBajar[][2] = {{8, 22}, {16, 14}, {32, 30}, {48, 14}, {56, 22}, {32, 46}};
    static const float kRise[][2] = {{8, 42}, {16, 50}, {32, 34}, {48, 50}, {56, 42}, {32, 18}};
    static const float kDerecha[][2] = {{22, 8}, {46, 32}, {22, 56}, {14, 48}, {30, 32}, {14, 16}};
    cupo = poligono(kRayo, 7, &icoRayo_) && cupo;
    cupo = poligono(kBajar, 6, &icoBajar_) && cupo;
    cupo = poligono(kRise, 6, &icoSubir_) && cupo;   /* (v1.79) what opens upwards: the options at the bottom */
    cupo = poligono(kDerecha, 6, &icoDerecha_) && cupo;
    /* (2.2) the Full 3D hint's arrow, pointing up at the 3D monitor's chip: a head and a stem */
    static const float kArrowUp[][2] = {{32, 3}, {60, 31}, {43, 31}, {43, 61}, {21, 61}, {21, 31}, {4, 31}};
    cupo = poligono(kArrowUp, 7, &icoArrowUp_) && cupo;
    /* the panel's pin: head, collar and needle */
    static const float kPin[][2] = {{22, 6}, {42, 6}, {42, 30}, {50, 30}, {50, 37}, {35, 37}, {32, 60}, {29, 37}, {14, 37}, {14, 30}, {22, 30}};
    cupo = poligono(kPin, 11, &icoPin_) && cupo;
    /* the automatic Focus's «AI» chip (experimental branch): minimalist, with round strokes */
    {
      std::vector<uint8_t> chip((size_t)n * n);
      for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++) {
          const float x = (float)i + 0.5f, y = (float)j + 0.5f;
          /* the outline: a rounded square from 12 to 52 */
          const float qx = std::fabs(x - 32.0f) - (20.0f - 9.0f), qy = std::fabs(y - 32.0f) - (20.0f - 9.0f);
          const float caja = std::hypot(std::max(qx, 0.0f), std::max(qy, 0.0f)) + std::min(std::max(qx, qy), 0.0f) - 9.0f;
          float d = std::fabs(caja) - 2.6f;
          for (float k : {22.0f, 32.0f, 42.0f}) {   /* the little legs */
            d = std::min(d, distSegmento(x, y, k, 11.0f, k, 4.5f) - 2.4f);
            d = std::min(d, distSegmento(x, y, k, 53.0f, k, 59.5f) - 2.4f);
            d = std::min(d, distSegmento(x, y, 11.0f, k, 4.5f, k) - 2.4f);
            d = std::min(d, distSegmento(x, y, 53.0f, k, 59.5f, k) - 2.4f);
          }
          /* the A and the I */
          d = std::min(d, distSegmento(x, y, 22.5f, 42.0f, 28.0f, 22.5f) - 2.4f);
          d = std::min(d, distSegmento(x, y, 28.0f, 22.5f, 33.5f, 42.0f) - 2.4f);
          d = std::min(d, distSegmento(x, y, 24.8f, 35.0f, 31.2f, 35.0f) - 2.2f);
          d = std::min(d, distSegmento(x, y, 40.5f, 22.5f, 40.5f, 42.0f) - 2.4f);
          chip[(size_t)j * n + i] = cubre(d);
        }
      cupo = subir(n, n, chip, &icoChip_) && cupo;
    }
    /* the program's logo: the cube and its three faces, from assets/ (logo_mascara.inc) */
    {
      const unsigned char *const caras[4] = {kLogoMascara, kLogoArriba, kLogoIzquierda, kLogoDerecha};
      Rect *const destinos[4] = {&icoLogo_, &icoLogoCara_[0], &icoLogoCara_[1], &icoLogoCara_[2]};
      for (int k = 0; k < 4; k++) {
        std::vector<uint8_t> logo(caras[k], caras[k] + kLogoLado * kLogoLado);
        cupo = subir(kLogoLado, kLogoLado, logo, destinos[k]) && cupo;
      }
    }
    /* Manual's spanner (experimental branch): the handle diagonally and the head open at the top right */
    {
      std::vector<uint8_t> llave((size_t)n * n);
      const float cx = 42.0f, cy = 22.0f, ux = 0.7071f, uy = -0.7071f;
      for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++) {
          const float x = (float)i + 0.5f, y = (float)j + 0.5f;
          const float mango = distSegmento(x, y, 15.0f, 49.0f, 35.0f, 29.0f) - 5.0f;
          const float qx = x - cx, qy = y - cy;
          const float disco = std::hypot(qx, qy) - 13.0f;
          const float largo = qx * ux + qy * uy, ancho = std::fabs(qx * -uy + qy * ux);
          const float ranura = std::max(-largo - 2.0f, ancho - 4.8f);   /* negative inside the mouth */
          const float cabeza = std::max(disco, -ranura);
          llave[(size_t)j * n + i] = cubre(std::min(mango, cabeza));
        }
      cupo = subir(n, n, llave, &icoLlave_) && cupo;
    }
    /* the 3D's power sign (v1.12): the ring open at the top and its line, the usual symbol */
    {
      std::vector<uint8_t> enc((size_t)n * n);
      for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++) {
          const float x = (float)i + 0.5f, y = (float)j + 0.5f;
          const float dx = x - 32.0f, dy = y - 34.0f;
          float d = std::fabs(std::hypot(dx, dy) - 19.0f) - 3.2f;
          /* the opening at the top: what falls less than ~40 degrees from the vertical is off the ring */
          const float ang = std::atan2(dx, -dy);   /* 0 at the top */
          if (std::fabs(ang) < 0.70f) d = std::max(d, 3.0f);
          d = std::min(d, distSegmento(x, y, 32.0f, 8.0f, 32.0f, 30.0f) - 3.2f);
          enc[(size_t)j * n + i] = cubre(d);
        }
      cupo = subir(n, n, enc, &icoEncender_) && cupo;
    }
    /* (v1.16) those of the vkDaedalus-style tiles, with thin round strokes like its own */
    auto dibujo = [&](auto distancia, Rect *dst) {
      std::vector<uint8_t> m((size_t)n * n);
      for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++) m[(size_t)j * n + i] = cubre(distancia((float)i + 0.5f, (float)j + 0.5f));
      cupo = subir(n, n, m, dst) && cupo;
    };
    auto cajaRedonda = [](float x, float y, float cx, float cy, float mx, float my, float r) {
      const float qx = std::fabs(x - cx) - (mx - r), qy = std::fabs(y - cy) - (my - r);
      return std::hypot(std::max(qx, 0.0f), std::max(qy, 0.0f)) + std::min(std::max(qx, qy), 0.0f) - r;
    };
    /* the 3D's cube: the hexagon and the Y inside */
    dibujo([&](float x, float y) {
      static const float v[6][2] = {{32, 7}, {54, 19.5f}, {54, 44.5f}, {32, 57}, {10, 44.5f}, {10, 19.5f}};
      float d = 1e9f;
      for (int k = 0; k < 6; k++) d = std::min(d, distSegmento(x, y, v[k][0], v[k][1], v[(k + 1) % 6][0], v[(k + 1) % 6][1]));
      d = std::min(d, distSegmento(x, y, 32, 32, 32, 57));
      d = std::min(d, distSegmento(x, y, 32, 32, 10, 19.5f));
      d = std::min(d, distSegmento(x, y, 32, 32, 54, 19.5f));
      return d - 2.4f;
    }, &icoCubo_);
    /* (3.1) the covers' wait in Juegos' footer: a stopwatch */
    dibujo([&](float x, float y) {
      float d = std::fabs(std::hypot(x - 32.0f, y - 36.0f) - 21.0f);
      d = std::min(d, distSegmento(x, y, 25.0f, 7.0f, 39.0f, 7.0f));
      d = std::min(d, distSegmento(x, y, 32.0f, 7.0f, 32.0f, 15.0f));
      d = std::min(d, distSegmento(x, y, 32.0f, 36.0f, 32.0f, 23.0f));
      d = std::min(d, distSegmento(x, y, 32.0f, 36.0f, 41.0f, 42.0f));
      return d - 2.4f;
    }, &icoTemporizador_);
    /* (3.1) «Informar de un error» in the title bar: a bug, in the same thin round strokes */
    dibujo([&](float x, float y) {
      const float ex = (x - 32.0f) / 12.0f, ey = (y - 38.0f) / 16.0f;
      float d = std::fabs(std::sqrt(ex * ex + ey * ey) - 1.0f) * 12.0f;   /* the body, close enough to its outline's distance */
      d = std::min(d, std::fabs(std::hypot(x - 32.0f, y - 17.0f) - 6.5f));   /* the head */
      d = std::min(d, distSegmento(x, y, 32.0f, 24.0f, 32.0f, 53.0f));   /* the wings' line */
      d = std::min(d, distSegmento(x, y, 28.0f, 12.0f, 23.0f, 5.0f));   /* the antennae */
      d = std::min(d, distSegmento(x, y, 36.0f, 12.0f, 41.0f, 5.0f));
      for (int k = 0; k < 3; k++) {   /* three legs each side */
        const float ly = 30.0f + 9.0f * (float)k, lx = k == 1 ? 12.5f : 11.0f;
        d = std::min(d, distSegmento(x, y, 32.0f - lx, ly, 32.0f - lx - 8.0f, ly + (float)(k - 1) * 5.0f));
        d = std::min(d, distSegmento(x, y, 32.0f + lx, ly, 32.0f + lx + 8.0f, ly + (float)(k - 1) * 5.0f));
      }
      return d - 2.4f;
    }, &icoBug_);
    /* (3.1) the controller's pointer over the window's edges: the double arrows, one per axis (panelwindow::Arrow), as cursor3d::drawResize */
    for (int a = 0; a < 4; a++)
      dibujo([&](float x, float y) {
        float ux = 1.0f, uy = 0.0f;
        if (a == 1) ux = 0.0f, uy = 1.0f;
        else if (a == 2) ux = uy = 0.70710678f;
        else if (a == 3) ux = 0.70710678f, uy = -0.70710678f;
        const float px = x - 32.0f, py = y - 32.0f, along = std::fabs(px * ux + py * uy), across = std::fabs(-px * uy + py * ux);
        const float len = 26.0f, head = 12.0f, k = 11.0f / head, kn = std::sqrt(1.0f + k * k);
        const float dShaft = std::max(along - (len - head), across - 3.4f);
        const float dHead = std::max(std::max((len - head) - along, along - len), (across - (len - along) * k) / kn);
        return std::min(dShaft, dHead);
      }, &icoResize_[a]);
    /* (3.0.30) Ajustes' sections (settings_sections.h), in the same thin round strokes: their tiles, their titles and the strip LB and RB
       walk; the twelfth, the notices' bell */
    {
      auto seg = [&](float x, float y, float ax, float ay, float bx, float by) { return distSegmento(x, y, ax, ay, bx, by); };
      auto ring = [](float x, float y, float cx, float cy, float r) { return std::fabs(std::hypot(x - cx, y - cy) - r); };
      auto poly = [&](float x, float y, const float (*P)[2], int n) {
        float d = 1e9f;
        for (int k = 0; k + 1 < n; k++) d = std::min(d, seg(x, y, P[k][0], P[k][1], P[k + 1][0], P[k + 1][1]));
        return d;
      };
      const float w = 2.4f;
      auto hexCube = [&](float x, float y, float cx, float cy, float r) {
        float d = 1e9f;
        float v[7][2];
        for (int k = 0; k < 7; k++) {
          const float a = (-90.0f + 60.0f * (float)k) * 3.14159265f / 180.0f;
          v[k][0] = cx + r * std::cos(a), v[k][1] = cy + r * std::sin(a);
        }
        d = poly(x, y, v, 7);
        d = std::min(d, seg(x, y, cx, cy, cx, cy + r));
        d = std::min(d, seg(x, y, cx, cy, v[5][0], v[5][1]));
        d = std::min(d, seg(x, y, cx, cy, v[1][0], v[1][1]));
        return d;
      };
      /* 0 Pantalla y 3D: a screen on its stand with the hub's cube inside */
      dibujo([&](float x, float y) {
        float d = std::fabs(cajaRedonda(x, y, 32, 27, 24, 17, 5));
        d = std::min(d, seg(x, y, 32, 44, 32, 52));
        d = std::min(d, seg(x, y, 21, 54, 43, 54));
        d = std::min(d, hexCube(x, y, 32, 27, 9.0f));
        return d - w;
      }, &settingsIcons_[0]);
      /* 1 Fluidez: two frames, one behind the other, with the lines of their movement */
      dibujo([&](float x, float y) {
        const float front = cajaRedonda(x, y, 32, 37, 16, 12, 4), back = cajaRedonda(x, y, 42, 27, 16, 12, 4);
        float d = std::min(std::fabs(front) - w, std::max(std::fabs(back) - w, -front - w));
        d = std::min(d, seg(x, y, 4, 31, 10, 31) - w);
        d = std::min(d, seg(x, y, 2, 39, 10, 39) - w);
        d = std::min(d, seg(x, y, 6, 47, 10, 47) - w);
        return d;
      }, &settingsIcons_[1]);
      /* 2 Efectos: a four-pointed sparkle and a small one */
      dibujo([&](float x, float y) {
        float star[9][2];
        for (int k = 0; k < 9; k++) {
          const float r = k % 2 == 0 ? 22.0f : 7.0f, a = (-90.0f + 45.0f * (float)k) * 3.14159265f / 180.0f;
          star[k][0] = 28.0f + r * std::cos(a), star[k][1] = 36.0f + r * std::sin(a);
        }
        float d = poly(x, y, star, 9);
        d = std::min(d, seg(x, y, 49, 6, 49, 18));
        d = std::min(d, seg(x, y, 43, 12, 55, 12));
        return d - w;
      }, &settingsIcons_[2]);
      /* 3 Renderizado neuronal: a chip with a little net inside */
      dibujo([&](float x, float y) {
        float d = std::fabs(cajaRedonda(x, y, 32, 32, 18, 18, 7)) - w;
        for (float k : {23.0f, 32.0f, 41.0f}) {
          d = std::min(d, seg(x, y, k, 14, k, 6) - w);
          d = std::min(d, seg(x, y, k, 50, k, 58) - w);
          d = std::min(d, seg(x, y, 14, k, 6, k) - w);
          d = std::min(d, seg(x, y, 50, k, 58, k) - w);
        }
        static const float tri[4][2] = {{25, 26}, {39, 26}, {32, 39}, {25, 26}};
        d = std::min(d, poly(x, y, tri, 4) - 1.8f);
        d = std::min(d, std::hypot(x - 25, y - 26) - 3.4f);
        d = std::min(d, std::hypot(x - 39, y - 26) - 3.4f);
        d = std::min(d, std::hypot(x - 32, y - 39) - 3.4f);
        return d;
      }, &settingsIcons_[3]);
      /* 4 Offload: two cards and the way between them */
      dibujo([&](float x, float y) {
        float d = std::fabs(cajaRedonda(x, y, 14, 33, 11, 15, 4));
        d = std::min(d, std::fabs(cajaRedonda(x, y, 50, 33, 11, 15, 4)));
        d = std::min(d, seg(x, y, 27, 27, 37, 27));
        d = std::min(d, std::min(seg(x, y, 33, 23, 37, 27), seg(x, y, 33, 31, 37, 27)));
        d = std::min(d, seg(x, y, 37, 39, 27, 39));
        d = std::min(d, std::min(seg(x, y, 31, 35, 27, 39), seg(x, y, 31, 43, 27, 39)));
        return d - w;
      }, &settingsIcons_[4]);
      /* 5 Cámara y seguimiento: a head and shoulders inside the four corners of a frame */
      dibujo([&](float x, float y) {
        float d = ring(x, y, 32, 26, 8.5f);
        d = std::min(d, y > 49.0f ? 1e9f : std::max(ring(x, y, 32, 58, 16.0f), 37.0f - y));
        static const float c[4][4] = {{6, 6, 1, 1}, {58, 6, -1, 1}, {6, 58, 1, -1}, {58, 58, -1, -1}};
        for (const auto &k : c) {
          d = std::min(d, seg(x, y, k[0], k[1], k[0] + 10.0f * k[2], k[1]));
          d = std::min(d, seg(x, y, k[0], k[1], k[0], k[1] + 10.0f * k[3]));
        }
        return d - w;
      }, &settingsIcons_[5]);
      /* 6 Juegos e integraciones: the gamepad, as Juegos' tab, with a plug's two prongs over it */
      dibujo([&](float x, float y) {
        float d = std::fabs(cajaRedonda(x, y, 32, 38, 24, 13, 11)) - w;
        d = std::min(d, seg(x, y, 20, 32, 20, 44) - 2.2f);
        d = std::min(d, seg(x, y, 14, 38, 26, 38) - 2.2f);
        d = std::min(d, std::hypot(x - 41, y - 35) - 3.2f);
        d = std::min(d, std::hypot(x - 47, y - 41) - 3.2f);
        d = std::min(d, seg(x, y, 26, 8, 26, 16) - w);
        d = std::min(d, seg(x, y, 38, 8, 38, 16) - w);
        d = std::min(d, seg(x, y, 22, 17, 42, 17) - w);
        d = std::min(d, seg(x, y, 32, 17, 32, 25) - w);
        return d;
      }, &settingsIcons_[6]);
      /* 7 Complementos: three blocks and the place of a fourth */
      dibujo([&](float x, float y) {
        float d = std::fabs(cajaRedonda(x, y, 18, 18, 10, 10, 4));
        d = std::min(d, std::fabs(cajaRedonda(x, y, 18, 46, 10, 10, 4)));
        d = std::min(d, std::fabs(cajaRedonda(x, y, 46, 46, 10, 10, 4)));
        d = std::min(d, seg(x, y, 46, 8, 46, 28));
        d = std::min(d, seg(x, y, 36, 18, 56, 18));
        return d - w;
      }, &settingsIcons_[7]);
      /* 8 Smoke: a shield with its tick */
      dibujo([&](float x, float y) {
        static const float sh[9][2] = {{32, 6}, {52, 13}, {52, 30}, {47, 44}, {32, 57}, {17, 44}, {12, 30}, {12, 13}, {32, 6}};
        static const float tick[3][2] = {{22, 31}, {29, 38}, {42, 24}};
        return std::min(poly(x, y, sh, 9), poly(x, y, tick, 3)) - w;
      }, &settingsIcons_[8]);
      /* 9 Interfaz: three sliders */
      dibujo([&](float x, float y) {
        float d = 1e9f;
        static const float k[3][2] = {{16, 40}, {32, 20}, {48, 34}};
        for (const auto &r : k) {
          const float knob = std::hypot(x - r[1], y - r[0]);
          d = std::min(d, std::max(seg(x, y, 8, r[0], 56, r[0]) - 2.2f, -(knob - 7.5f)));
          d = std::min(d, std::fabs(knob - 5.0f) - 2.2f);
        }
        return d;
      }, &settingsIcons_[9]);
      /* 10 Programa: the update's arrow in a ring */
      dibujo([&](float x, float y) {
        float d = ring(x, y, 32, 32, 24.0f);
        d = std::min(d, seg(x, y, 32, 44, 32, 21));
        d = std::min(d, std::min(seg(x, y, 23, 30, 32, 21), seg(x, y, 41, 30, 32, 21)));
        return d - w;
      }, &settingsIcons_[10]);
      /* 11 the notices' bell */
      dibujo([&](float x, float y) {
        float d = y < 28.0f ? ring(x, y, 32, 28, 12.0f) : 1e9f;
        d = std::min(d, seg(x, y, 20, 28, 20, 42));
        d = std::min(d, seg(x, y, 44, 28, 44, 42));
        d = std::min(d, seg(x, y, 13, 44, 51, 44));
        d = std::min(d, seg(x, y, 32, 9, 32, 15));
        d = std::min(d - w, std::hypot(x - 32, y - 51) - 3.6f);
        return d;
      }, &settingsIcons_[11]);
    }
    /* Juegos' gamepad: the body, the cross and two buttons */
    dibujo([&](float x, float y) {
      float d = std::fabs(cajaRedonda(x, y, 32, 34, 24, 13, 11)) - 2.4f;
      d = std::min(d, distSegmento(x, y, 20, 28, 20, 40) - 2.2f);
      d = std::min(d, distSegmento(x, y, 14, 34, 26, 34) - 2.2f);
      d = std::min(d, std::hypot(x - 41, y - 31) - 3.2f);
      d = std::min(d, std::hypot(x - 47, y - 37) - 3.2f);
      return d;
    }, &icoMando_);
    /* the Gamepad tab's: a controller seen from the front, its shoulder bumpers, the two sticks and four face dots */
    dibujo([&](float x, float y) {
      float d = std::fabs(cajaRedonda(x, y, 32, 36, 25, 15, 12)) - 2.4f;
      d = std::min(d, distSegmento(x, y, 14, 15, 24, 15) - 2.4f);
      d = std::min(d, distSegmento(x, y, 40, 15, 50, 15) - 2.4f);
      d = std::min(d, std::fabs(std::hypot(x - 21, y - 36) - 6.0f) - 2.0f);
      d = std::min(d, std::fabs(std::hypot(x - 43, y - 42) - 6.0f) - 2.0f);
      d = std::min(d, std::hypot(x - 41, y - 29) - 2.2f);
      d = std::min(d, std::hypot(x - 47, y - 35) - 2.2f);
      d = std::min(d, std::hypot(x - 35, y - 35) - 2.2f);
      return d;
    }, &icoGamepadTab_);
    /* Integraciones' plug: the two prongs, the body and the cable */
    dibujo([&](float x, float y) {
      float d = std::fabs(cajaRedonda(x, y, 32, 32, 13, 10, 5)) - 2.4f;
      d = std::min(d, distSegmento(x, y, 26, 8, 26, 22) - 2.4f);
      d = std::min(d, distSegmento(x, y, 38, 8, 38, 22) - 2.4f);
      d = std::min(d, distSegmento(x, y, 32, 42, 32, 57) - 2.4f);
      return d;
    }, &icoEnchufe_);
    /* Ajustes' sliders: three lines with their knob, like vkDaedalus's Effects */
    dibujo([&](float x, float y) {
      float d = 1e9f;
      const float fila[3] = {17, 32, 47}, bola[3] = {42, 24, 46};
      for (int k = 0; k < 3; k++) {
        d = std::min(d, distSegmento(x, y, 9, fila[k], 55, fila[k]) - 2.2f);
        d = std::min(d, std::hypot(x - bola[k], y - fila[k]) - 5.2f);
      }
      return d;
    }, &icoDeslizadores_);
    /* (v1.18) FG's: a real frame, another generated one behind (dashed) and the arrow between the two */
    dibujo([&](float x, float y) {
      float d = std::fabs(cajaRedonda(x, y, 22, 34, 12, 14, 3)) - 2.4f;
      const float atras = std::fabs(cajaRedonda(x, y, 44, 30, 12, 14, 3)) - 2.4f;
      d = std::min(d, std::fmod(x + y + 64.0f, 8.0f) < 5.0f ? atras : 1e9f);
      d = std::min(d, distSegmento(x, y, 18, 34, 30, 34) - 2.2f);
      d = std::min(d, distSegmento(x, y, 30, 34, 25, 29) - 2.2f);
      d = std::min(d, distSegmento(x, y, 30, 34, 25, 39) - 2.2f);
      return d;
    }, &icoFg_);
    /* (v1.18) the ReShade effects': two four-pointed sparkles, a large one and a small one. The shape is sqrt|x| + sqrt|y|
       = sqrt(R) (an astroid); its distance, the value's over its slope */
    dibujo([&](float x, float y) {
      auto destello = [](float px, float py, float r) {
        auto f = [&](float a, float b) { return std::sqrt(std::fabs(a)) + std::sqrt(std::fabs(b)) - std::sqrt(r); };
        const float v = f(px, py), gx = (f(px + 0.5f, py) - f(px - 0.5f, py)), gy = (f(px, py + 0.5f) - f(px, py - 0.5f));
        return v / std::max(0.02f, std::hypot(gx, gy));
      };
      return std::min(destello(x - 27.0f, y - 37.0f, 22.0f), destello(x - 48.0f, y - 15.0f, 10.0f));
    }, &icoEfectos_);
    /* (v1.96) Fondos': a frame with its hills and its sun */
    dibujo([&](float x, float y) {
      float d = std::fabs(cajaRedonda(x, y, 32, 32, 24, 19, 5)) - 2.4f;
      d = std::min(d, distSegmento(x, y, 13, 44, 26, 30) - 2.2f);
      d = std::min(d, distSegmento(x, y, 26, 30, 36, 40) - 2.2f);
      d = std::min(d, distSegmento(x, y, 36, 40, 42, 34) - 2.2f);
      d = std::min(d, distSegmento(x, y, 42, 34, 51, 44) - 2.2f);
      d = std::min(d, std::hypot(x - 43, y - 23) - 3.8f);
      return d;
    }, &icoFondos_);
    /* (v1.74) the eye that hides a game, and the crossed one that brings it back */
    auto eye = [](float x, float y) {
      const float lens = std::max(std::hypot(x - 32.0f, y - 51.0f) - 33.0f, std::hypot(x - 32.0f, y - 13.0f) - 33.0f);   /* two arcs */
      return std::min(std::fabs(lens) - 2.4f, std::hypot(x - 32.0f, y - 32.0f) - 7.0f);
    };
    dibujo([&](float x, float y) { return eye(x, y); }, &icoEye_);
    /* (v1.77) back: a thick arrow to the left */
    dibujo([&](float x, float y) {
      const float d = std::min(distSegmento(x, y, 12.0f, 32.0f, 54.0f, 32.0f), std::min(distSegmento(x, y, 12.0f, 32.0f, 30.0f, 14.0f), distSegmento(x, y, 12.0f, 32.0f, 30.0f, 50.0f)));
      return d - 4.2f;
    }, &icoBack_);
    /* (v1.76) scrolling with the mouse near the edges: the pointer between two arrows */
    dibujo([&](float x, float y) {
      float d = std::min(distSegmento(x, y, 32.0f, 6.0f, 22.0f, 16.0f), distSegmento(x, y, 32.0f, 6.0f, 42.0f, 16.0f));
      d = std::min(d, std::min(distSegmento(x, y, 32.0f, 58.0f, 22.0f, 48.0f), distSegmento(x, y, 32.0f, 58.0f, 42.0f, 48.0f)));
      return std::min(d - 2.8f, std::hypot(x - 32.0f, y - 32.0f) - 7.0f);
    }, &icoEdge_);
    /* (v1.75) the favourites' star: the distance to a five-pointed one, folded onto one of its ten halves */
    dibujo([&](float x, float y) {
      float px = std::fabs(x - 32.0f), py = 34.0f - y;
      const float kx = 0.80901699f, ky = -0.58778525f, r = 27.0f;
      float m = 2.0f * std::max(kx * px + ky * py, 0.0f);
      px -= m * kx, py -= m * ky;
      m = 2.0f * std::max(-kx * px + ky * py, 0.0f);
      px = std::fabs(px + m * kx), py -= m * ky;
      py -= r;
      const float bx = 0.45f * -ky, by = 0.45f * kx - 1.0f, h = std::max(0.0f, std::min(r, (px * bx + py * by) / (bx * bx + by * by)));
      const float d = std::hypot(px - bx * h, py - by * h);
      return py * bx - px * by < 0.0f ? -d : d;
    }, &icoStar_);
    dibujo([&](float x, float y) {
      const float bar = distSegmento(x, y, 14.0f, 50.0f, 50.0f, 14.0f);
      return std::min(std::max(eye(x, y), 5.6f - bar), bar - 2.4f);
    }, &icoEyeShut_);
    /* the tracking's head: the head and the shoulders */
    dibujo([&](float x, float y) {
      float d = std::fabs(std::hypot(x - 32, y - 22) - 10.0f) - 2.4f;
      const float hombros = std::fabs(std::hypot((x - 32) * 0.82f, y - 58) - 20.0f) - 2.4f;
      d = std::min(d, y > 56.0f ? 1e9f : hombros);
      return d;
    }, &icoCabeza_);
    /* the FPS bars (Performance's): the axis and three bars */
    dibujo([&](float x, float y) {
      float d = std::min(distSegmento(x, y, 10, 10, 10, 54), distSegmento(x, y, 10, 54, 54, 54)) - 2.2f;
      d = std::min(d, distSegmento(x, y, 22, 44, 22, 34) - 3.0f);
      d = std::min(d, distSegmento(x, y, 34, 44, 34, 22) - 3.0f);
      d = std::min(d, distSegmento(x, y, 46, 44, 46, 28) - 3.0f);
      return d;
    }, &icoBarras_);
    /* the HUD's layers (Shaders'): a rhombus and two half rhombuses below */
    dibujo([&](float x, float y) {
      float d = 1e9f;
      d = std::min(d, distSegmento(x, y, 32, 10, 54, 22));
      d = std::min(d, distSegmento(x, y, 54, 22, 32, 34));
      d = std::min(d, distSegmento(x, y, 32, 34, 10, 22));
      d = std::min(d, distSegmento(x, y, 10, 22, 32, 10));
      d = std::min(d, std::min(distSegmento(x, y, 10, 32, 32, 44), distSegmento(x, y, 32, 44, 54, 32)));
      d = std::min(d, std::min(distSegmento(x, y, 10, 42, 32, 54), distSegmento(x, y, 32, 54, 54, 42)));
      return d - 2.3f;
    }, &icoCapas_);
    /* the back arrow: to the left, with the update one's stroke and two wings */
    dibujo([&](float x, float y) {
      return std::min(distSegmento(x, y, 14, 32, 50, 32), std::min(distSegmento(x, y, 14, 32, 31, 15), distSegmento(x, y, 14, 32, 31, 49))) - 3.6f;
    }, &icoAtras_);
    /* (1.98) and the same one, to the right: towards the edge where the frame generation comes out */
    dibujo([&](float x, float y) {
      return std::min(distSegmento(x, y, 50, 32, 14, 32), std::min(distSegmento(x, y, 50, 32, 33, 15), distSegmento(x, y, 50, 32, 33, 49))) - 3.6f;
    }, &icoAdelante_);
    /* (2.0) the on-screen keyboard's keys, like a phone's: the shift (an arrow up, hollow), the backspace (a label pointing left with an x),
       Enter (down and to the left) and the cursor's two chevrons */
    dibujo([&](float x, float y) {
      float d = std::min(distSegmento(x, y, 32, 9, 9, 33), distSegmento(x, y, 32, 9, 55, 33));
      d = std::min(d, std::min(distSegmento(x, y, 9, 33, 21, 33), distSegmento(x, y, 55, 33, 43, 33)));
      d = std::min(d, std::min(distSegmento(x, y, 21, 33, 21, 55), distSegmento(x, y, 43, 33, 43, 55)));
      return std::min(d, distSegmento(x, y, 21, 55, 43, 55)) - 3.0f;
    }, &icoShift_);
    dibujo([&](float x, float y) {
      float d = std::min(distSegmento(x, y, 6, 32, 20, 14), distSegmento(x, y, 6, 32, 20, 50));
      d = std::min(d, std::min(distSegmento(x, y, 20, 14, 58, 14), distSegmento(x, y, 20, 50, 58, 50)));
      d = std::min(d, distSegmento(x, y, 58, 14, 58, 50));
      return std::min(d, std::min(distSegmento(x, y, 29, 23, 47, 41), distSegmento(x, y, 47, 23, 29, 41))) - 3.0f;
    }, &icoBorrar_);
    dibujo([&](float x, float y) {
      float d = std::min(distSegmento(x, y, 52, 10, 52, 40), distSegmento(x, y, 52, 40, 12, 40));
      return std::min(d, std::min(distSegmento(x, y, 12, 40, 26, 26), distSegmento(x, y, 12, 40, 26, 54))) - 3.4f;
    }, &icoIntro_);
    dibujo([&](float x, float y) { return std::min(distSegmento(x, y, 40, 12, 22, 32), distSegmento(x, y, 22, 32, 40, 52)) - 3.6f; },
           &icoChevronIzq_);
    dibujo([&](float x, float y) { return std::min(distSegmento(x, y, 24, 12, 42, 32), distSegmento(x, y, 42, 32, 24, 52)) - 3.6f; },
           &icoChevronDer_);
    dibujo([&](float x, float y) { return std::min(distSegmento(x, y, 12, 40, 32, 22), distSegmento(x, y, 32, 22, 52, 40)) - 3.6f; },
           &icoChevronUp_);
    dibujo([&](float x, float y) { return std::min(distSegmento(x, y, 12, 24, 32, 42), distSegmento(x, y, 32, 42, 52, 24)) - 3.6f; },
           &icoChevronDown_);
    /* (2.0) the desktop's arrow, filled, and the same one 3 points fatter for its dark edge: the cursor's choice in Ajustes */
    {
      static const float v[7][2] = {{16, 6}, {16, 50}, {26.5f, 40}, {34, 57}, {41, 54}, {33.5f, 37.5f}, {47, 37.5f}};
      auto flecha = [&](float x, float y) {
        float d = 1e9f;
        bool in = false;
        for (int i = 0, j = 6; i < 7; j = i++) {
          d = std::min(d, distSegmento(x, y, v[i][0], v[i][1], v[j][0], v[j][1]));
          if ((v[i][1] > y) != (v[j][1] > y) && x < (v[j][0] - v[i][0]) * (y - v[i][1]) / (v[j][1] - v[i][1]) + v[i][0]) in = !in;
        }
        return in ? -d : d;
      };
      dibujo([&](float x, float y) { return flecha(x, y); }, &icoPuntero_);
      dibujo([&](float x, float y) { return flecha(x, y) - 3.0f; }, &icoPunteroBorde_);
      /* and the hub's (cursor3d.h, its very outline; Rodolfo: «en el preview del del hub no se parece el cursor, es como el del sistema pero
         azul»): the jewel, its lit facet (the upper right one, to the ridge from the tip) and its dark edge; 46 points long from (9, 9) */
      auto joya = [&](float x, float y) { return cursor3d::distance((x - 9.0f) / 46.0f, (y - 9.0f) / 46.0f) * 46.0f; };
      dibujo([&](float x, float y) { return joya(x, y); }, &icoJoya_);
      dibujo([&](float x, float y) { return std::max(joya(x, y), -((x - 9.0f) - (y - 9.0f)) * 0.7071f); }, &icoJoyaLuz_);
      dibujo([&](float x, float y) { return joya(x, y) - 2.6f; }, &icoJoyaBorde_);
    }
    /* (1.98) the soft light of the edges' notices: full along the middle of its length and fading at its two ends, and from its centre line
       outwards. Not a stroke but a light, so its values are the light's; one lying down and one standing up */
    {
      auto smooth = [](float e0, float e1, float v) {
        const float k = std::min(1.0f, std::max(0.0f, (v - e0) / (e1 - e0)));
        return k * k * (3.0f - 2.0f * k);
      };
      std::vector<uint8_t> lying((size_t)n * n), standing((size_t)n * n);
      for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++) {
          const float u = std::fabs(((float)i + 0.5f) / (float)n * 2.0f - 1.0f), v = std::fabs(((float)j + 0.5f) / (float)n * 2.0f - 1.0f);
          const float along = smooth(0.97f, 0.45f, u), across = std::pow(std::max(0.0f, 1.0f - v * v), 3.0f) * smooth(1.0f, 0.9f, v);
          lying[(size_t)j * n + i] = (uint8_t)std::lround(255.0f * along * across);
          standing[(size_t)i * n + j] = lying[(size_t)j * n + i];
        }
      cupo = subir(n, n, lying, &icoGlowLying_) && cupo;
      cupo = subir(n, n, standing, &icoGlowStanding_) && cupo;
    }
  }
  /* 2c) the landscape of the two tiles: two silhouettes (the mountains behind, with peaks, and the hills in front, round).
     Each mask covers the whole drawing, so it is painted over the sky with the same box and changing its colour is
     enough. */
  {
    const int mw = 240, mh = 136;
    std::vector<uint8_t> lejos((size_t)mw * mh), cerca((size_t)mw * mh);
    static const float pico[6][2] = {{0.0f, 0.70f}, {0.20f, 0.40f}, {0.36f, 0.64f},
                                     {0.60f, 0.30f}, {0.84f, 0.66f}, {1.0f, 0.52f}};
    for (int i = 0; i < mw; i++) {
      const float fx = ((float)i + 0.5f) / (float)mw;
      float sierra = pico[5][1];
      for (int k = 0; k < 5; k++)
        if (fx >= pico[k][0] && fx <= pico[k + 1][0]) {
          const float t = (fx - pico[k][0]) / (pico[k + 1][0] - pico[k][0]);
          sierra = pico[k][1] + t * (pico[k + 1][1] - pico[k][1]);
          break;
        }
      const float a = (fx - 0.24f) / 0.20f, b = (fx - 0.86f) / 0.22f;
      const float loma = 0.88f - 0.22f * std::exp(-a * a) - 0.15f * std::exp(-b * b);
      for (int j = 0; j < mh; j++) {
        const float y = (float)j + 0.5f;
        lejos[(size_t)j * mw + (size_t)i] = cubre(sierra * (float)mh - y);
        cerca[(size_t)j * mw + (size_t)i] = cubre(loma * (float)mh - y);
      }
    }
    cupo = subir(mw, mh, lejos, &monteLejos_) && cupo;
    cupo = subir(mw, mh, cerca, &monteCerca_) && cupo;
  }
  if (!cupo) { if (err) *err = "atlas sin sitio para las máscaras"; return false; }

  /* 3) fonts */
#ifdef HAVE_FREETYPE
  FT_Library lib = nullptr;
  FT_Face face = nullptr;
  const char *path = nullptr;
  if (FT_Init_FreeType(&lib) == 0) {
    for (const char *p : kFontPaths) {
      if (access(p, R_OK) != 0) continue;
      if (FT_New_Face(lib, p, 0, &face) == 0) { path = p; break; }
    }
  }
  if (face) {
    FT_Set_Pixel_Sizes(face, 0, kFontPx);
    asc_ = (float)face->size->metrics.ascender / 64.0f;
    bool okAll = true;
    /* 0 = glyph put, 1 = the typeface does not have it, -1 = the atlas is full */
    auto cargarDe = [&](FT_Face cara, unsigned cp, Glyph &gl) -> int {
      if (FT_Get_Char_Index(cara, cp) == 0) return 1;
      if (FT_Load_Char(cara, cp, FT_LOAD_RENDER) != 0) return 1;
      FT_GlyphSlot g = cara->glyph;
      int w = (int)g->bitmap.width, h = (int)g->bitmap.rows;
      /* the space brings no drawing but it does its advance: without noting it, each space measured half an em (13 px of
         26) and sentences came out with the words too far apart */
      gl.adv = (int)(g->advance.x / 64);
      if (!w || !h) return 1;
      int x, y;
      if (!place(w, h, &x, &y)) return -1;
      put(x, y, w, h, g->bitmap.buffer);
      gl.w = w, gl.h = h;
      gl.bx = (int)g->bitmap_left;
      gl.by = (int)g->bitmap_top;
      gl.adv = (int)(g->advance.x / 64);
      gl.u0 = (float)x / (float)aw_;
      gl.v0 = (float)y / (float)ah_;
      gl.u1 = (float)(x + w) / (float)aw_;
      gl.v1 = (float)(y + h) / (float)ah_;
      gl.ok = true;
      return 0;
    };
    auto cargar = [&](unsigned cp, Glyph &gl) -> int { return cargarDe(face, cp, gl); };
    auto ordenaExtra = [&]() {
      std::sort(extra_.begin(), extra_.end(),
                [](const std::pair<unsigned, Glyph> &a, const std::pair<unsigned, Glyph> &b) { return a.first < b.first; });
    };
    for (unsigned cp = 32; cp < 256; cp++) {
      if (cargar(cp, glyphs_[cp]) < 0) { okAll = false; break; }   /* atlas full */
    }
    /* outside the latin-1 range: the signs that come out most in video titles */
    for (unsigned cp : {0x2014u, 0x2013u, 0x2026u, 0x2018u, 0x2019u, 0x201Cu, 0x201Du, 0x20ACu, 0x00A9u, 0x2122u, 0x21BAu, 0x25CBu, 0x25A1u, 0x25B3u}) {
      Glyph gl;
      if (cargar(cp, gl) != 0) continue;
      extra_.emplace_back(cp, gl);
    }
    /* those of the set language (v1.07): the French ligature, the Chinese and Japanese letters and the names of the
       selector's seven languages. What DejaVu does not have comes from the CJK typeface. */
    {
      FT_Face cjk = nullptr;
      bool cjkBuscada = false;
      const char *cjkRuta = nullptr;
      const char *quiero = lengua == idioma::ZH ? " SC" : " JP";
      auto abreCjk = [&]() {
        cjkBuscada = true;
        for (const char *p : kCjkPaths) {
          if (access(p, R_OK) != 0) continue;
          FT_Face f0 = nullptr;
          if (FT_New_Face(lib, p, 0, &f0) != 0) continue;
          long caras = f0->num_faces, elegida = 0;
          for (long k = 0; k < caras; k++) {
            FT_Face fk = nullptr;
            if (FT_New_Face(lib, p, k, &fk) != 0) continue;
            const std::string fam = fk->family_name ? fk->family_name : "";
            FT_Done_Face(fk);
            if (fam.size() >= 3 && fam.compare(fam.size() - 3, 3, quiero) == 0) { elegida = k; break; }
          }
          FT_Done_Face(f0);
          if (FT_New_Face(lib, p, elegida, &cjk) == 0) { cjkRuta = p; break; }
          cjk = nullptr;
        }
        if (cjk) FT_Set_Pixel_Sizes(cjk, 0, kFontPx);
      };
      int faltan = 0, puestos = 0;
      ordenaExtra();
      for (unsigned cp : idioma::signosDe(lengua)) {
        if (glifo(cp)) continue;
        Glyph gl;
        int r = cargarDe(face, cp, gl);
        if (r == 1) {
          if (!cjkBuscada) abreCjk();
          r = cjk ? cargarDe(cjk, cp, gl) : 1;
        }
        if (r < 0) { okAll = false; break; }
        if (r != 0) { faltan++; continue; }
        extra_.emplace_back(cp, gl);
        puestos++;
      }
      ordenaExtra();
      if (cjk) {
        std::printf("[interfaz] idioma %s · %d signos más, los que faltaban de %s\n", idioma::codigo(lengua), puestos,
                    cjkRuta);
        FT_Done_Face(cjk);
      }
      if (faltan > 0 && idioma::esCjk(lengua))
        std::fprintf(stderr, "[aviso] faltan %d letras de %s: instala el tipo Noto Sans CJK (noto-fonts-cjk)\n", faltan,
                     idioma::nombre(lengua));
    }
    /* (v1.16) Barlow in its two weights, from the program itself: only latin-1 (what it does not bring comes from the
       earlier one) */
    {
      const unsigned char *datos[2] = {kBarlowNormal, kBarlowSemi};
      const unsigned largos[2] = {kBarlowNormal_len, kBarlowSemi_len};
      int puestas = 0;
      for (int k = 0; k < 2 && okAll; k++) {
        FT_Face fb = nullptr;
        if (FT_New_Memory_Face(lib, datos[k], (FT_Long)largos[k], 0, &fb) != 0) continue;
        FT_Set_Pixel_Sizes(fb, 0, kFontPx);
        ascB_[k] = (float)fb->size->metrics.ascender / 64.0f;
        for (unsigned cp = 32; cp < 256; cp++)
          if (cargarDe(fb, cp, glyphsB_[k][cp]) < 0) { okAll = false; break; }
        FT_Done_Face(fb);
        puestas++;
      }
      hayBarlow_ = puestas == 2 && okAll;
    }
    hasText_ = true;
    std::printf("[interfaz] fuente %s a %d px en atlas %dx%d (lleno hasta %d)%s\n", path, kFontPx, aw_, ah_,
                shelfY_ + shelfH_, hayBarlow_ ? " · y Barlow" : "");
    FT_Done_Face(face);
    if (lib) FT_Done_FreeType(lib);
    if (!okAll) std::fprintf(stderr, "[aviso] el atlas de fuentes se llenó: algunas letras no se dibujan\n");
  } else {
    if (lib) FT_Done_FreeType(lib);
  }
#endif
  // Add the desktop glyph after the font shelves. A new shelf before the
  // landscape masks would push the second Barlow weight out of a 1024px atlas.
  {
    auto house = [](float x, float y) {
      x = 32 + std::abs(x - 32);
      float d = distSegmento(x, y, 32, 10, 56, 31);
      d = std::min(d, distSegmento(x, y, 50, 26, 50, 53));
      d = std::min(d, distSegmento(x, y, 50, 53, 39, 53));
      d = std::min(d, distSegmento(x, y, 39, 53, 39, 35));
      return std::min(d, distSegmento(x, y, 39, 35, 32, 35)) - 2.3f;
    };
    std::vector<uint8_t> mask(64 * 64);
    for (int y = 0; y < 64; ++y)
      for (int x = 0; x < 64; ++x)
        mask[y * 64 + x] = cubre(house(x + .5f, y + .5f));
    if (!subir(64, 64, mask, &icoHome_)) icoHome_ = icoLogo_;
  }
  if (!hasText_)
    std::fprintf(stderr, "[aviso] sin fuentes (FreeType o los tipos del sistema no están): la interfaz "
                         "se dibuja sin etiquetas\n");
  (void)err;
  return true;
}

/* ------------------------------------------------------------ drawing
   ------------------------------------------------------------ */

void Hud::quad(Rect r, Rect uv, float cr, float cg, float cb, float ca) {
  /* with the clipping on (the panel's list, which scrolls) the square is cut against its box and the atlas coordinates are
     cut in the same proportion */
  if (hayRecorte_) {
    const float x0 = std::max(r.x, recorte_.x), y0 = std::max(r.y, recorte_.y);
    const float x1 = std::min(r.x + r.w, recorte_.x + recorte_.w), y1 = std::min(r.y + r.h, recorte_.y + recorte_.h);
    if (x1 <= x0 || y1 <= y0 || r.w <= 0.0f || r.h <= 0.0f) return;
    const float fx0 = (x0 - r.x) / r.w, fx1 = (x1 - r.x) / r.w, fy0 = (y0 - r.y) / r.h, fy1 = (y1 - r.y) / r.h;
    uv = {uv.x + uv.w * fx0, uv.y + uv.h * fy0, uv.w * (fx1 - fx0), uv.h * (fy1 - fy0)};
    r = {x0, y0, x1 - x0, y1 - y0};
  }
  /* (v1.16) the interface that rises and becomes opaque on opening (dibujaPanel sets and removes it) */
  r.y += desplazY_;
  ca *= alfaGlobal_;
  if (ca <= 0.001f) return;   /* invisible: the appearance's first frame (everything at 0) does not walk the whole screen */
  /* two triangles as a strip: 6 vertices */
  const float X[6] = {r.x, r.x + r.w, r.x, r.x + r.w, r.x, r.x + r.w};
  const float Y[6] = {r.y, r.y, r.y + r.h, r.y + r.h, r.y + r.h, r.y};
  const float U[6] = {uv.x, uv.x + uv.w, uv.x, uv.x + uv.w, uv.x, uv.x + uv.w};
  const float V[6] = {uv.y, uv.y, uv.y + uv.h, uv.y + uv.h, uv.y + uv.h, uv.y};
  for (int i = 0; i < 6; i++) v_.push_back({X[i] * sc_, Y[i] * sc_, U[i], V[i], cr, cg, cb, ca});
}

void Hud::solid(float x, float y, float w, float h, float cr, float cg, float cb, float ca) {
  Rect r{x, y, w, h};
  Rect uv{white_.x, white_.y, white_.w, white_.h};
  /* only the white block's centre, so as not to interpolate with the border or the neighbour */
  uv.x = (white_.x + 1.5f) / (float)aw_;
  uv.y = (white_.y + 1.5f) / (float)ah_;
  uv.w = 1.0f / (float)aw_;
  uv.h = 1.0f / (float)ah_;
  quad(r, uv, cr, cg, cb, ca);
}

/* 9 portions: the corners keep the radius and the centre is stretched. */
void Hud::mask9(Rect r, int which, float radius, float cr, float cg, float cb, float ca) {
  const Rect &m = which == 0 ? pill_ : which == 1 ? card_ : ring_;
  float msz = m.w;
  float rad = std::min(radius, std::min(r.w, r.h) * 0.5f);
  /* the corner is cropped from the mask with the mask's OWN radius (a whole quarter circle in the lozenge) and stretched up
     to `rad` on screen; if it were cropped with `rad / msz` a wedge of the arc would be taken and the shape would come out
     pointed */
  float fr = std::min(maskRad_[which] / msz, 0.5f);   /* radius in mask units */
  float u0 = m.x / (float)aw_, v0 = m.y / (float)ah_;
  float du = msz / (float)aw_, dv = msz / (float)ah_;
  float l = u0, m0 = u0 + fr * du, r1 = u0 + (1.0f - fr) * du;
  float t = v0, n0 = v0 + fr * dv, b1 = v0 + (1.0f - fr) * dv;
  float cx = std::min(rad, r.w), cy = std::min(rad, r.h);
  struct Part { float x, y, w, h, u, v, uw, vh; };
  const float Xs[3] = {r.x, r.x + cx, r.x + r.w - cx};
  const float Xw[3] = {cx, r.w - 2.0f * cx, cx};
  const float Us[3] = {l, m0, r1};
  const float Uw[3] = {fr * du, (1.0f - 2.0f * fr) * du, fr * du};
  const float Ys[3] = {r.y, r.y + cy, r.y + r.h - cy};
  const float Yh[3] = {cy, r.h - 2.0f * cy, cy};
  const float Vs[3] = {t, n0, b1};
  const float Vh[3] = {fr * dv, (1.0f - 2.0f * fr) * dv, fr * dv};
  for (int j = 0; j < 3; j++)
    for (int i = 0; i < 3; i++) {
      if (Xw[i] <= 0.0f || Yh[j] <= 0.0f) continue;
      quad({Xs[i], Ys[j], Xw[i], Yh[j]}, {Us[i], Vs[j], Uw[i], Vh[j]}, cr, cg, cb, ca);
    }
}

/* A whole mask (or a piece: fx0..fx1, fy0..fy1 in fractions of the mask) stretched over the box. Half a cell inwards so as
   not to mix with the neighbouring mask of the atlas. */
/* the program's mark in a tile: the dark rounded square with a faint edge and the cube's three faces, violet, blue and cyan */
void Hud::logoMarca(const Rect &baldosa) {
  const float s = baldosa.w / 22.0f;
  mask9(baldosa, 1, 5.0f * s, 0.62f, 0.55f, 0.95f, 0.55f);
  const Rect dentro{baldosa.x + 0.75f * s, baldosa.y + 0.75f * s, baldosa.w - 1.5f * s, baldosa.h - 1.5f * s};
  mask9(dentro, 1, 4.4f * s, 14.0f / 255.0f, 14.0f / 255.0f, 38.0f / 255.0f, 1.0f);
  static const float color[3][3] = {{0.608f, 0.482f, 1.0f}, {0.310f, 0.420f, 1.0f}, {0.169f, 0.827f, 1.0f}};
  for (int k = 0; k < 3; k++) icono(baldosa, icoLogoCara_[k], color[k][0], color[k][1], color[k][2], 1.0f);
}

void Hud::icono(Rect r, const Rect &m, float cr, float cg, float cb, float ca, float fx0, float fy0, float fx1,
                float fy1) {
  const float x0 = m.x + 0.5f + fx0 * (m.w - 1.0f), x1 = m.x + 0.5f + fx1 * (m.w - 1.0f);
  const float y0 = m.y + 0.5f + fy0 * (m.h - 1.0f), y1 = m.y + 0.5f + fy1 * (m.h - 1.0f);
  quad(r, {x0 / (float)aw_, y0 / (float)ah_, (x1 - x0) / (float)aw_, (y1 - y0) / (float)ah_}, cr, cg, cb, ca);
}

/* Sky, sun, mountains and hills. In the split video each half carries the whole image squashed to half, as it really
   arrives. The corners are rounded covering them with the colour of what is behind (that is why it is passed). */
void Hud::paisaje(Rect r, float apretado, float luz, float radio, const float *fondo, const float *tinte) {
  /* (v1.16) with `tinte`, in the mode's colour (the two video kind buttons of the pill: Neural's blue or the performance's
     amber; Rodolfo: «can the desktop buttons also have the yellow and blue colors?»); without it, purple */
  float cielo[3] = {0.42f, 0.33f, 0.88f}, sol[3] = {0.82f, 0.76f, 1.0f}, lejos[3] = {0.31f, 0.23f, 0.70f}, cerca[3] = {0.21f, 0.15f, 0.50f};
  if (tinte)
    for (int k = 0; k < 3; k++)
      cielo[k] = tinte[k] * 0.72f, sol[k] = tinte[k] * 0.4f + 0.6f, lejos[k] = tinte[k] * 0.50f, cerca[k] = tinte[k] * 0.32f;
  solid(r.x, r.y, r.w, r.h, cielo[0] * luz, cielo[1] * luz, cielo[2] * luz, 1.0f);
  const float d = std::min(r.h * 0.25f, r.w * 0.32f);
  icono({r.x + r.w * 0.80f - d * apretado * 0.5f, r.y + r.h * 0.13f, d * apretado, d}, pill_, sol[0] * luz,
        sol[1] * luz, sol[2] * luz, 1.0f);
  icono(r, monteLejos_, lejos[0] * luz, lejos[1] * luz, lejos[2] * luz, 1.0f);
  icono(r, monteCerca_, cerca[0] * luz, cerca[1] * luz, cerca[2] * luz, 1.0f);
  if (radio <= 0.0f) return;
  const Rect esq[4] = {{r.x, r.y, radio, radio},
                       {r.x + r.w - radio, r.y, radio, radio},
                       {r.x, r.y + r.h - radio, radio, radio},
                       {r.x + r.w - radio, r.y + r.h - radio, radio, radio}};
  for (int k = 0; k < 4; k++) {
    const float fx = (k & 1) ? 0.5f : 0.0f, fy = (k & 2) ? 0.5f : 0.0f;
    icono(esq[k], hueco_, fondo[0], fondo[1], fondo[2], 1.0f, fx, fy, fx + 0.5f, fy + 0.5f);
  }
}

float Hud::muestra(float u, float v) const {
  if (atlas_.empty() || aw_ <= 0 || ah_ <= 0) return 1.0f;
  float fx = u * (float)aw_ - 0.5f, fy = v * (float)ah_ - 0.5f;
  int x0 = (int)std::floor(fx), y0 = (int)std::floor(fy);
  float tx = fx - (float)x0, ty = fy - (float)y0;
  auto tex = [&](int x, int y) -> float {
    x = std::max(0, std::min(aw_ - 1, x));
    y = std::max(0, std::min(ah_ - 1, y));
    return (float)atlas_[(size_t)y * (size_t)aw_ + (size_t)x] / 255.0f;
  };
  const float a00 = tex(x0, y0), a10 = tex(x0 + 1, y0);
  const float a01 = tex(x0, y0 + 1), a11 = tex(x0 + 1, y0 + 1);
  return (a00 * (1.0f - tx) + a10 * tx) * (1.0f - ty) + (a01 * (1.0f - tx) + a11 * tx) * ty;
}

/* The same Vulkan does with the vertices, but on the CPU: used by the card at the edge (which lives in a Wayland layer and
   has no GPU) and `ctl hud --png`, which leaves the interface in a file to look at it without the panel. `acum` comes out
   in floating point RGBA with the colour ALREADY multiplied by its opacity. One colour per square and no mirrors: the
   interface uses nothing else. */
void Hud::pintarCpu(float ox, float oy, int ancho, int alto, std::vector<float> &acum) const {
  /* (v1.16) in several threads, by strips of rows: each thread zeroes its strip and paints everything in it, in the same
     order, so each point comes out the same. MEASURED on 4K full screen: 20 ms per frame in one thread */
  const size_t previousSize = acum.size();
  acum.resize((size_t)ancho * (size_t)alto * 4u);
  // The compositor supplies the desktop on the transparent side of the passive layer.
  const bool paintDepth = st_.desktopDepthView && !depthThumbnail_.empty() &&
                         depthThumbW_ > 0 && depthThumbH_ > 0 && W_ > 0 && H_ > 0;
  const float split = st_.depthDivider.position * W_ - ox;
  const int firstDepth = paintDepth ? std::clamp((int)std::ceil(split - 0.5f), 0, ancho) : ancho;
  // The compositor blends the desktop under the map by as much as this layer leaves transparent.
  const float mapOpacity = 1.0f - std::clamp(st_.depthImageBlend, 0.0f, 1.0f);
  std::array<float, 256> mapLevel{};
  if (paintDepth)
    for (size_t level = 0; level < mapLevel.size(); ++level) mapLevel[level] = (float)level / 255.0f * mapOpacity;
  std::vector<size_t> depthColumns((size_t)(ancho - firstDepth));
  for (int x = firstDepth; x < ancho; ++x)
    depthColumns[(size_t)(x - firstDepth)] =
        (size_t)std::clamp((int)((x + 0.5f + ox) * depthThumbW_ / W_), 0, depthThumbW_ - 1) * 4u;
  /* (v1.14) each cover is painted in its turn: after what was drawn before it and under what came after. Before, they all
     went at the end, on top of everything, and covered the help that comes out on hovering (MEASURED by Rodolfo: Red Dead
     Redemption 2's cover over the help of the Copiar button of Juegos' footer) */
  auto pintaCuadros = [&](size_t desde, size_t hasta, int banda0, int banda1) {
  for (size_t i = desde; i + 5 < hasta; i += 6) {
    const bool poseStroke = i >= poseStrokeBegin_ && i < poseStrokeEnd_;
    float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
    float u0 = 1e30f, v0 = 1e30f, u1 = -1e30f, v1 = -1e30f;
    for (int k = 0; k < 6; k++) {
      const HudVertex &q = v_[i + (size_t)k];
      x0 = std::min(x0, q.x);
      y0 = std::min(y0, q.y);
      x1 = std::max(x1, q.x);
      y1 = std::max(y1, q.y);
      u0 = std::min(u0, q.u);
      v0 = std::min(v0, q.v);
      u1 = std::max(u1, q.u);
      v1 = std::max(v1, q.v);
    }
    const float r = v_[i].r, g = v_[i].g, b = v_[i].b, al = v_[i].a;
    const float ax0 = std::max(0.0f, x0 - ox), ay0 = std::max(0.0f, y0 - oy);
    const float ax1 = std::min((float)ancho, x1 - ox), ay1 = std::min((float)alto, y1 - oy);
    if (ax1 <= ax0 || ay1 <= ay0) continue;
    if (x1 <= x0 || y1 <= y0) continue;
    const float du = u1 - u0, dv = v1 - v0;
    const float w = x1 - x0, h = y1 - y0;
    /* The GPU's rule: the pixel whose CENTRE falls inside the square is painted. Before, those the square only grazed were
       painted too, and in those the atlas coordinate left the mask by half a pixel and brought the neighbour in: a line to
       the right of the switch and a faint frame around each letter. */
    const int px0 = std::max(0, (int)std::ceil(ax0 - 0.5f)), py0 = std::max(0, (int)std::ceil(ay0 - 0.5f));
    const int px1 = std::min(ancho, (int)std::ceil(ax1 - 0.5f)), py1 = std::min(alto, (int)std::ceil(ay1 - 0.5f));
    if (std::max(py0, banda0) >= std::min(py1, banda1)) continue;   /* outside this strip */
    const auto &q0 = v_[i], &q1 = v_[i+1], &q2 = v_[i+2];
    if (poseStroke || q1.y != q0.y || q2.x != q0.x || q1.x < q0.x || q2.y < q0.y) {
      // Diagnostic strokes are rotated quads with a feather in their short dimension.
      const auto &origin = v_[i], &along = v_[i + 1], &across = v_[i + 2];
      const float ux = along.x - origin.x, uy = along.y - origin.y;
      const float vx = across.x - origin.x, vy = across.y - origin.y;
      const float u2 = ux * ux + uy * uy, v2 = vx * vx + vy * vy;
      if (u2 < 1e-4f || v2 < 1e-4f) continue;
      for (int py = std::max(py0, banda0); py < std::min(py1, banda1); ++py) {
        const float y = py + 0.5f + oy - origin.y;
        for (int px = px0; px < px1; ++px) {
          const float x = px + 0.5f + ox - origin.x;
          const float u = (x * ux + y * uy) / u2, t = (x * vx + y * vy) / v2;
          if (u < 0.0f || u >= 1.0f || t < 0.0f || t >= 1.0f) continue;
          const float a = poseStroke ? al + t * (across.a - al)
                                     : al * muestra(q0.u + u*(q1.u-q0.u), q0.v + t*(q2.v-q0.v));
          float *pixel = acum.data() + ((size_t)py * ancho + px) * 4u;
          pixel[0] = r * a + pixel[0] * (1.0f - a);
          pixel[1] = g * a + pixel[1] * (1.0f - a);
          pixel[2] = b * a + pixel[2] * (1.0f - a);
          pixel[3] = a + pixel[3] * (1.0f - a);
        }
      }
      continue;
    }
    /* plain square (the white pixel, or a mask's centre: its four corners fully opaque): a single sample for the whole
       square. The settings panel's background is two million pixels and sampling them one by one cost half of the
       painting. */
    const float c00 = muestra(u0, v0), c10 = muestra(u1, v0), c01 = muestra(u0, v1), c11 = muestra(u1, v1);
    const bool liso = (du * (float)aw_ <= 1.01f && dv * (float)ah_ <= 1.01f) ||
                      (c00 >= 0.999f && c10 >= 0.999f && c01 >= 0.999f && c11 >= 0.999f);
    if (liso) {
      const float a = al * c00;
      if (a <= 0.002f) continue;
      const std::array<float, 4> color{r * a, g * a, b * a, a};
      const float remaining = 1.0f - a;
      for (int py = std::max(py0, banda0); py < std::min(py1, banda1); ++py) {
        float *row = acum.data() + ((size_t)py * ancho + px0) * 4u;
        if (remaining == 0.0f) {
          // An opaque rectangle does not need to load or blend the old pixels.
          for (int px = px0; px < px1; ++px, row += 4)
            std::copy(color.begin(), color.end(), row);
        } else {
          for (int px = px0; px < px1; ++px, row += 4)
            for (size_t channel = 0; channel < color.size(); ++channel)
              row[channel] = color[channel] + row[channel] * remaining;
        }
      }
      continue;
    }
    for (int py = std::max(py0, banda0); py < std::min(py1, banda1); py++) {
      const float fy = ((float)py + 0.5f - (y0 - oy)) / h;
      const float v = v0 + fy * dv;
      float *fila = acum.data() + ((size_t)py * (size_t)ancho + (size_t)px0) * 4u;
      for (int px = px0; px < px1; px++) {
        const float fx = ((float)px + 0.5f - (x0 - ox)) / w;
        const float a = al * muestra(u0 + fx * du, v);
        if (a > 0.002f) {
          const float unoMenos = 1.0f - a;
          fila[0] = r * a + fila[0] * unoMenos;
          fila[1] = g * a + fila[1] * unoMenos;
          fila[2] = b * a + fila[2] * unoMenos;
          fila[3] = a + fila[3] * unoMenos;
        }
        fila += 4;
      }
    }
  }
  };
  /* (v1.18) a card tilted towards the mouse (ImagenCpu::incX...): for each point of the screen, the ray that leaves the
     onlooker (in front of the card's centre) and goes through it hits the card's plane at one of its points; from there,
     the cover's colour, the frame and the reflection. The same computations as Hud::proyecta, the other way round */
  auto pintaCarta = [&](const ImagenCpu &im, int banda0, int banda1) {
    const float cw = im.caja.w * sc_, ch = im.caja.h * sc_, esc = std::max(0.05f, im.escala);
    const float ccx = (im.caja.x + im.caja.w * 0.5f) * sc_, ccy = (im.caja.y + im.caja.h * 0.5f) * sc_;
    const float f = std::max(0.0f, im.filo) * sc_, rad = im.radio * sc_;
    /* the box of the screen it takes: its four corners (with the frame), projected */
    float bx0 = 1e30f, by0 = 1e30f, bx1 = -1e30f, by1 = -1e30f;
    for (int k = 0; k < 4; k++) {
      float sx = 0.0f, sy = 0.0f;
      proyecta(im, k % 2 ? im.caja.x + im.caja.w + im.filo : im.caja.x - im.filo, k / 2 ? im.caja.y + im.caja.h + im.filo : im.caja.y - im.filo,
               &sx, &sy);
      bx0 = std::min(bx0, sx * sc_), by0 = std::min(by0, sy * sc_), bx1 = std::max(bx1, sx * sc_), by1 = std::max(by1, sy * sc_);
    }
    const float rx0 = std::max(bx0 - 1.0f, im.recorte.x * sc_), ry0 = std::max(by0 - 1.0f, im.recorte.y * sc_);
    const float rx1 = std::min(bx1 + 1.0f, (im.recorte.x + im.recorte.w) * sc_), ry1 = std::min(by1 + 1.0f, (im.recorte.y + im.recorte.h) * sc_);
    const int px0 = std::max(0, (int)std::ceil(rx0 - ox - 0.5f)), py0 = std::max(0, (int)std::ceil(ry0 - oy - 0.5f));
    const int px1 = std::min(ancho, (int)std::ceil(rx1 - ox - 0.5f)), py1 = std::min(alto, (int)std::ceil(ry1 - oy - 0.5f));
    const float cY = std::cos(im.incY), sY = std::sin(im.incY), cX = std::cos(im.incX), sX = std::sin(im.incX);
    /* the axes of the already turned card (u to its right, v downwards) and its normal */
    const float ux = cY, uy = sY * sX, uz = -sY * cX, vy = cX, vz = sX, nx = sY, ny = -cY * sX, nz = cY * cX;
    const float D = 2.4f * std::max(cw, ch);
    const bool conImagen = im.px && im.w > 0 && im.h > 0;
    // A backdrop keeps its crop and its shade while a sweep crosses it,
    // exactly as the flat painter below frames it.
    const bool cover = im.coverShade > 0 && conImagen;
    const float uScale = cover ? std::min(1.f, cw*im.h/(ch*im.w)) : 1.f;
    const float vScale = cover ? std::min(1.f, ch*im.w/(cw*im.h)) : 1.f;
    for (int py = std::max(py0, banda0); py < std::min(py1, banda1); py++) {
      const float Y = (float)py + 0.5f + oy - ccy;
      float *d = acum.data() + ((size_t)py * (size_t)ancho + (size_t)px0) * 4u;
      for (int px = px0; px < px1; px++, d += 4) {
        const float X = (float)px + 0.5f + ox - ccx;
        const float den = nz * D - nx * X - ny * Y;
        if (den <= 1e-3f) continue;
        const float t = nz * D / den;
        const float hx = t * X, hy = t * Y, hz = D - t * D;
        /* the card's point, measured from its top left corner, in pixels */
        const float x = (hx * ux + hy * uy + hz * uz) / esc + cw * 0.5f, y = (hy * vy + hz * vz) / esc + ch * 0.5f;
        if (x < -f - 1.0f || y < -f - 1.0f || x > cw + f + 1.0f || y > ch + f + 1.0f) continue;
        /* how much the card covers this point: whole inside; it only has to be measured next to the edge (and the root,
           only at the corners) */
        const float dx = std::max(0.0f, std::max(rad - x, x - (cw - rad))), dy = std::max(0.0f, std::max(rad - y, y - (ch - rad)));
        const float lejos = dx > 0.0f && dy > 0.0f ? std::sqrt(dx * dx + dy * dy) : std::max(dx, dy);
        const float cubre = std::max(0.0f, std::min(1.0f, (rad - lejos) * esc + 0.5f));
        if (cubre < 1.0f && f > 0.0f && im.filoAlfa > 0.0f) {   /* the frame, underneath: it is only seen outside the card */
          const float xo = x + f, yo = y + f, ro = rad + f;
          const float ex = std::max(0.0f, std::max(ro - xo, xo - (cw + 2.0f * f - ro))), ey = std::max(0.0f, std::max(ro - yo, yo - (ch + 2.0f * f - ro)));
          const float le = ex > 0.0f && ey > 0.0f ? std::sqrt(ex * ex + ey * ey) : std::max(ex, ey);
          const float af = std::max(0.0f, std::min(1.0f, (ro - le) * esc + 0.5f)) * im.filoAlfa * im.alfa;
          if (af > 0.0f) {
            for (int c = 0; c < 3; c++) d[c] = im.filoColor[c] * af + d[c] * (1.0f - af);
            d[3] = af + d[3] * (1.0f - af);
          }
        }
        const float a = cubre * im.alfa;
        if (a <= 0.0f) continue;
        float col[3] = {im.color[0], im.color[1], im.color[2]};
        if (conImagen) {
          const float fx = std::max(0.0f, std::min((float)im.w - 1.001f, (x / cw * uScale + .5f * (1 - uScale)) * (float)im.w - 0.5f));
          const float fy = std::max(0.0f, std::min((float)im.h - 1.001f, (y / ch * vScale + .35f * (1 - vScale)) * (float)im.h - 0.5f));
          const int ix = (int)fx, iy = (int)fy;
          const float tx = fx - (float)ix, ty = fy - (float)iy;
          const uint8_t *p00 = im.px + ((size_t)iy * im.w + ix) * 4u, *p10 = p00 + 4, *p01 = p00 + (size_t)im.w * 4u, *p11 = p01 + 4;
          for (int c = 0; c < 3; c++)
            col[c] = ((p00[c] * (1 - tx) + p10[c] * tx) * (1 - ty) + (p01[c] * (1 - tx) + p11[c] * tx) * ty) / 255.0f;
          if (cover) {
            const float fade = std::clamp((ch - y) / (im.coverShade * sc_), 0.f, 1.f);
            const float visibility = .04f + .96f * fade * fade * (3.f - 2.f * fade);
            for (int c = 0; c < 3; ++c) col[c] = col[c] * visibility + (.017f + .018f * c) * (1 - visibility);
          }
        }
        if (im.gris) {
          const float l = (0.299f * col[0] + 0.587f * col[1] + 0.114f * col[2]) * 0.5f;
          col[0] = col[1] = col[2] = l;
        }
        if (im.brillo > 0.0f) {
          /* the reflection: a light wide blob (half a card) where the mouse is, which fades outwards */
          const float qx = x / cw - im.brilloX, qy = (y / ch - im.brilloY) * (ch / std::max(1.0f, cw));
          const float g = std::max(0.0f, 1.0f - (qx * qx + qy * qy) / 0.42f);
          const float luz = im.brillo * g * g;
          for (int c = 0; c < 3; c++) col[c] = std::min(1.0f, col[c] + luz * (1.0f - col[c] * 0.5f));
        }
        if (im.sheen.strength > 0) {
          // Use the projected artwork's own coordinates, before coverage
          // and opacity. Bright details retain contrast across the band.
          const float light = im.sheen.light(x / cw, y / ch);
          for (float &channel : col) channel += (1 - channel) * light;
        }
        for (int c = 0; c < 3; c++) d[c] = col[c] * a + d[c] * (1.0f - a);
        d[3] = a + d[3] * (1.0f - a);
      }
    }
  };
  /* a cover, with its corners rounded on its own */
  auto pintaImagen = [&](const ImagenCpu &im, int banda0, int banda1) {
    if (im.lisa || im.incX != 0.0f || im.incY != 0.0f || im.escala != 1.0f || im.filoAlfa > 0.0f || im.brillo > 0.0f || im.sheen.strength > 0) {
      pintaCarta(im, banda0, banda1);   /* (v1.18) tilted, enlarged, with a frame or plain */
      return;
    }
    if (!im.px || im.w <= 0 || im.h <= 0) return;
    if (st_.compactDepthCard && layout[hudlayout::Diagnostics].custom && im.px == depthThumbnail_.data()) {
      const Rect b = diagnosticMap_.bounds(im.caja);
      const int x0 = std::max(0,int(std::floor(b.x*sc_-ox))), x1 = std::min(ancho,int(std::ceil((b.x+b.w)*sc_-ox)));
      const int y0 = std::max(banda0,int(std::floor(b.y*sc_-oy))), y1 = std::min(banda1,int(std::ceil((b.y+b.h)*sc_-oy)));
      for (int py = y0; py < y1; ++py) for (int px = x0; px < x1; ++px) {
        const auto q = diagnosticMap_.local((px+.5f+ox)/sc_,(py+.5f+oy)/sc_);
        if (!im.caja.inside(q.x,q.y)) continue;
        const float x = q.x - im.caja.x, y = q.y - im.caja.y;
        const float dx = std::max(0.f,im.radio-std::min(x,im.caja.w-x));
        const float dy = std::max(0.f,im.radio-std::min(y,im.caja.h-y));
        if (dx*dx+dy*dy > im.radio*im.radio) continue;
        const int u = std::clamp(int(x*im.w/im.caja.w),0,im.w-1), v = std::clamp(int(y*im.h/im.caja.h),0,im.h-1);
        const auto *sample = im.px + (v*im.w+u)*4;
        float *dst = acum.data() + (py*ancho+px)*4;
        for (int k=0;k<4;++k) dst[k] = sample[k]/255.f;
      }
      return;
    }
    const float cx0 = im.caja.x * sc_, cy0 = im.caja.y * sc_, cw = im.caja.w * sc_, ch = im.caja.h * sc_;
    const float rx0 = std::max(cx0, im.recorte.x * sc_), ry0 = std::max(cy0, im.recorte.y * sc_);
    const float rx1 = std::min(cx0 + cw, (im.recorte.x + im.recorte.w) * sc_);
    const float ry1 = std::min(cy0 + ch, (im.recorte.y + im.recorte.h) * sc_);
    const int px0 = std::max(0, (int)std::ceil(rx0 - ox - 0.5f)), py0 = std::max(0, (int)std::ceil(ry0 - oy - 0.5f));
    const int px1 = std::min(ancho, (int)std::ceil(rx1 - ox - 0.5f)), py1 = std::min(alto, (int)std::ceil(ry1 - oy - 0.5f));
    const float rad = im.radio * sc_;
    // Crop portrait covers around their focal area without changing aspect.
    const float uScale = im.coverShade > 0 ? std::min(1.f, cw*im.h/(ch*im.w)) : 1.f;
    const float vScale = im.coverShade > 0 ? std::min(1.f, ch*im.w/(cw*im.h)) : 1.f;
    for (int py = std::max(py0, banda0); py < std::min(py1, banda1); py++) {
      const float y = (float)py + 0.5f + oy - cy0;
      const float fade = im.coverShade > 0 ? std::clamp((ch-y)/(im.coverShade*sc_),0.f,1.f) : 1.f;
      const float visibility = .04f+.96f*fade*fade*(3.f-2.f*fade);
      const float fy = std::max(0.0f, std::min((float)im.h - 1.001f, (y/ch*vScale + .35f*(1-vScale)) * (float)im.h - 0.5f));
      const int iy = (int)fy;
      const float ty = fy - (float)iy;
      for (int px = px0; px < px1; px++) {
        const float x = (float)px + 0.5f + ox - cx0;
        /* coverage of the rounded rectangle */
        const float dx = std::max(0.0f, std::max(rad - x, x - (cw - rad))), dy = std::max(0.0f, std::max(rad - y, y - (ch - rad)));
        const float aCaja = std::max(0.0f, std::min(1.0f, rad + 0.5f - std::hypot(dx, dy))) * im.alfa;
        if (aCaja <= 0.0f) continue;
        const float fx = std::max(0.0f, std::min((float)im.w - 1.001f, (x/cw*uScale + .5f*(1-uScale)) * (float)im.w - 0.5f));
        const int ix = (int)fx;
        const float tx = fx - (float)ix;
        const uint8_t *p00 = im.px + ((size_t)iy * im.w + ix) * 4u, *p10 = p00 + 4, *p01 = p00 + (size_t)im.w * 4u, *p11 = p01 + 4;
        float *d = acum.data() + ((size_t)py * (size_t)ancho + (size_t)px) * 4u;
        float col[3];
        /* (1.98) each pixel's own alpha too (the stores' icons; the covers are opaque): the colour weighed by it, so that the
           transparent pixels around an icon do not darken its edge */
        const float w00 = (1 - tx) * (1 - ty) * p00[3], w10 = tx * (1 - ty) * p10[3], w01 = (1 - tx) * ty * p01[3], w11 = tx * ty * p11[3];
        const float wSum = w00 + w10 + w01 + w11;
        if (wSum <= 0.0f) continue;
        for (int c = 0; c < 3; c++) col[c] = (p00[c] * w00 + p10[c] * w10 + p01[c] * w01 + p11[c] * w11) / (wSum * 255.0f);
        if (im.coverShade > 0)
          for (int c = 0; c < 3; ++c) col[c] = col[c]*visibility + (.017f+.018f*c)*(1-visibility);
        const float a = aCaja * (wSum / 255.0f);
        if (im.gris) {   /* (v1.16) its luminance, darkened */
          const float l = (0.299f * col[0] + 0.587f * col[1] + 0.114f * col[2]) * 0.5f;
          col[0] = col[1] = col[2] = l;
        }
        for (int c = 0; c < 3; c++) d[c] = col[c] * a + d[c] * (1.0f - a);
        d[3] = a + d[3] * (1.0f - a);
      }
    }
  };
  auto franja = [&](int banda0, int banda1) {
    // resize() already initialized any newly allocated portion of the raster.
    const size_t first = (size_t)banda0 * ancho * 4u;
    const size_t last = std::min(previousSize, (size_t)banda1 * ancho * 4u);
    if (first < last) std::fill(acum.begin() + (ptrdiff_t)first, acum.begin() + (ptrdiff_t)last, 0.0f);
    if (paintDepth) {
      for (int y = banda0; y < banda1; ++y) {
        const int row = std::clamp((int)((y + 0.5f + oy) * depthThumbH_ / H_), 0, depthThumbH_ - 1);
        const uint8_t *source = depthThumbnail_.data() + (size_t)row * depthThumbW_ * 4u;
        float *dst = acum.data() + ((size_t)y * ancho + firstDepth) * 4u;
        for (const size_t x : depthColumns) {
          const uint8_t *pixel = source + x;
          dst[0] = mapLevel[pixel[0]];
          dst[1] = mapLevel[pixel[1]];
          dst[2] = mapLevel[pixel[2]];
          dst[3] = mapOpacity;
          dst += 4;
        }
      }
    }
    size_t hecho = 0;
    for (const ImagenCpu &im : imagenes_) {
      const size_t hasta = std::min(im.orden, v_.size());
      if (hasta > hecho) pintaCuadros(hecho, hasta, banda0, banda1), hecho = hasta;
      pintaImagen(im, banda0, banda1);
    }
    pintaCuadros(hecho, v_.size(), banda0, banda1);
  };
  static const bool unHilo = std::getenv("ODYSSEYVK_PINTA_HILOS") && std::getenv("ODYSSEYVK_PINTA_HILOS")[0] == '1';   /* tests */
  /* (v1.18) and a medium piece (the area that changed: a tilting card on 4K is ~300,000 points), in the threads it is due:
     one for every 60,000 points */
  const size_t puntos = (size_t)ancho * (size_t)alto;
  const unsigned hilos = unHilo ? 1u : puntos >= 120000u ? std::max(1u, std::min({8u, std::thread::hardware_concurrency(), (unsigned)(puntos / 60000u)})) : 1u;
  if (hilos <= 1 || alto < 64) {
    franja(0, alto);
    return;
  }
  std::vector<std::thread> trabajo;
  const int alto1 = (alto + (int)hilos - 1) / (int)hilos;
  for (unsigned k = 1; k < hilos; k++) {
    const int b0 = std::min(alto, (int)k * alto1), b1 = std::min(alto, ((int)k + 1) * alto1);
    if (b0 < b1) trabajo.emplace_back(franja, b0, b1);
  }
  franja(0, std::min(alto, alto1));
  for (std::thread &t : trabajo) t.join();
}

const Hud::Glyph *Hud::glifo(unsigned cp) const {
  /* (v1.16) with Barlow on, its own if it has it */
  if (fuente_ > 0 && hayBarlow_ && cp < 256) {
    const Glyph &b = glyphsB_[fuente_ - 1][cp];
    if (b.ok || b.adv > 0) return &b;
  }
  if (cp < 256) return &glyphs_[cp];
  /* `extra_` goes sorted (the atlas sorts it at the end): with ~300 Chinese letters looking one by one is no longer any
     use */
  auto it = std::lower_bound(extra_.begin(), extra_.end(), cp,
                             [](const std::pair<unsigned, Glyph> &e, unsigned c) { return e.first < c; });
  if (it != extra_.end() && it->first == cp) return &it->second;
  return nullptr;   /* outside the table: it is drawn as a space */
}

const char *Hud::State::productName() const {
  return sin3D || pastilla2D ? "ShaderHub" : "SpatialHub";
}

float Hud::glyphAdvance(unsigned cp) const {
  const Glyph *glyph = glifo(cp);
  return glyph && (glyph->ok || glyph->adv > 0) ? (float)glyph->adv : (float)kFontPx * 0.5f;
}

float Hud::textWidth(const std::string &s, float size) const {
  float units = 0.0f;
  size_t i = 0;
  while (i < s.size()) units += glyphAdvance(nextCp(s, i));
  return units * (size / (float)kFontPx);
}

float Hud::text(const std::string &s, float x, float y, float size, float cr, float cg, float cb, float ca,
                bool center) {
  float sc = size / (float)kFontPx;
  float pen = center ? x - textWidth(s, size) * 0.5f : x;
  float top0 = y;
  const float asc = fuente_ > 0 && hayBarlow_ ? ascB_[fuente_ - 1] : asc_;   /* (v1.16) the base line of whoever writes */
  size_t i = 0;
  while (i < s.size()) {
    unsigned cp = nextCp(s, i);
    const Glyph *gp = glifo(cp);
    if (!gp || !gp->ok) { pen += (gp && gp->adv > 0 ? (float)gp->adv : (float)kFontPx * 0.5f) * sc; continue; }
    const Glyph &g = *gp;
    /* the glyph hangs from the base line: its top edge is at asc_-bearingY */
    Rect r{pen + (float)g.bx * sc, top0 + (asc - (float)g.by) * sc, (float)g.w * sc, (float)g.h * sc};
    /* the hyphen and the underscore measure 2 px in the atlas: in small letters the box was less than a point and touched
       no pixel centre («the cave dweller» came out without hyphens) */
    if (r.h < 1.3f) {
      r.y -= (1.3f - r.h) * 0.5f;
      r.h = 1.3f;
    }
    /* (v1.16) the same in width: Barlow's «l» measures 2 px in the atlas and at 11.5 points it was lost («No insta ada») */
    if (r.w < 1.3f) {
      r.x -= (1.3f - r.w) * 0.5f;
      r.w = 1.3f;
    }
    quad(r, {g.u0, g.v0, g.u1 - g.u0, g.v1 - g.v0}, cr, cg, cb, ca);
    pen += (float)g.adv * sc;
  }
  return pen;
}

float Hud::textoCabe(const std::string &s, float x, float y, float size, float maxAncho, float cr, float cg, float cb,
                     float ca, bool center) {
  const float w = textWidth(s, size);
  if (maxAncho <= 0.0f || w <= maxAncho) return text(s, x, y, size, cr, cg, cb, ca, center);
  const float chico = size * 0.80f;
  if (w * 0.80f <= maxAncho) {
    const float t = size * maxAncho / w;
    /* lowered to the same base line: the smaller letter goes down what it shrinks */
    return text(s, x, y + (size - t) * 0.55f, t, cr, cg, cb, ca, center);
  }
  // Scale the accumulated advance just as textWidth does, even at exact clipping boundaries.
  const float available = maxAncho - textWidth("…", chico);
  const float scale = chico / (float)kFontPx;
  float units = 0.0f;
  size_t i = 0, end = 0;
  while (i < s.size()) {
    units += glyphAdvance(nextCp(s, i));
    if (units * scale > available) break;
    end = i;
  }
  return text(s.substr(0, end) + "…", x, y + (size - chico) * 0.55f, chico, cr, cg, cb, ca, center);
}

void Hud::toggle3D() { st_.weaveOn = !st_.weaveOn; }
void Hud::toggleOverlay() {
  if (st_.overlayOn) st_.overlayOn = false;
  else showOverlay();
}
void Hud::nudgeDepth(int d) {   /* (v1.48) in the OEM mode, its bar: 5 points at a time too, up to 20 */
  st_.depth = std::max(0, std::min(st_.depthSource == depthmem::kOem ? oem::kDepthBarMax : 100, st_.depth + d));
}
void Hud::nudgePopout(int d) { st_.popout = std::max(-50, std::min(50, st_.popout + d)); }

void Hud::drawCrtRefresh(const float ink[4]) {
  if (!(st_.crtAutoHz >= 30.0 && st_.crtAutoHz <= 1000.0)) return;
  const int centihertz = (int)std::lround(st_.crtAutoHz * 100.0);
  char rate[16];
  if (centihertz % 100 == 0) std::snprintf(rate, sizeof rate, "%d", centihertz / 100);
  else std::snprintf(rate, sizeof rate, "%d%c%02d", centihertz / 100, idioma::decimal(), centihertz % 100);
  const std::string label = idioma::trf("CRT · {} Hz", {rate});
  const float size = 12.0f, height = 26.0f, width = textWidth(label, size) + 20.0f;
  const float left = pillPanel_.x - width - 8.0f;
  const Rect badge = left >= 8.0f ? Rect{left, (pillPanel_.h - height) * 0.5f, width, height}
                                 : Rect{pillPanel_.x + 8.0f, pillPanel_.h + 6.0f, width, height};
  if (left >= 8.0f) crtBadgeLeft_ = left;
  mask9(badge, 0, 13.0f, Hud::canal(pal_.barra, 0), Hud::canal(pal_.barra, 1), Hud::canal(pal_.barra, 2), 0.94f);
  text(label, badge.x + badge.w * 0.5f, badge.y + (badge.h - size) * 0.5f, size, ink[0], ink[1], ink[2], 0.97f, true);
}

// Shared shell for the one-row 2D and 3D controls.
void Hud::drawCompactPlate(const float accent[3]) {
  const Rect &r = pillPanel_;
  const float radius = r.h * 0.5f;
  mask9(r, 0, radius, accent[0], accent[1], accent[2], 0.54f);
  mask9({r.x + 1, r.y + 1, r.w - 2, r.h - 2}, 0, radius - 1,
        canal(pal_.barra, 0), canal(pal_.barra, 1), canal(pal_.barra, 2), 0.97f);
}

// The outline follows the silhouette all the way to the screen edge. Keep the
// opaque interior independent of the border so underlying readouts stay hidden.
void Hud::drawPlaybackCard(Rect box, const float accent[3], float radius) {
  mask9(box, 0, radius, accent[0], accent[1], accent[2], 0.51f);
  mask9({box.x + 1, box.y + 1, box.w - 2, box.h - 2}, 0, radius - 1,
        canal(pal_.tarjeta, 0), canal(pal_.tarjeta, 1), canal(pal_.tarjeta, 2), 1.0f);
}

void Hud::drawPlaybackIcon(Rect box, const Rect &icon, const float accent[3]) {
  mask9(box, 0, box.h * 0.5f, accent[0], accent[1], accent[2], 0.18f);
  const float inset = box.h >= 28 ? 6.0f : 4.0f;
  icono({box.x + inset, box.y + inset, box.w - 2 * inset, box.h - 2 * inset}, icon,
        mezcla(accent[0], 1, 0.30f), mezcla(accent[1], 1, 0.30f), mezcla(accent[2], 1, 0.30f), 1);
}

void Hud::drawPlaybackChoice(Rect box, const float tint[3], float selected, float hover, float strength) {
  const float radius = std::min(15.0f, box.h * 0.5f);
  if (selected > 0.003f) {
    mask9(box, 0, radius, tint[0], tint[1], tint[2], (0.65f + 0.22f * hover) * selected * strength);
    const float mix = (0.27f + 0.08f * hover) * strength;
    mask9({box.x + 1, box.y + 1, box.w - 2, box.h - 2}, 0, radius - 1,
          0.08f + tint[0] * mix, 0.09f + tint[1] * mix, 0.11f + tint[2] * mix, selected);
  }
  if (hover > 0.003f) mask9(box, 0, radius, 1, 1, 1, 0.08f * hover * (1 - selected));
}

void Hud::drawPlaybackSlider(Rect &track, float x, float y, float width, const std::string &label, const std::string &value,
                             float fraction, const float accent[3], const float ink[3]) {
  const float valueWidth = textWidth(value, 12.5f);
  textoCabe(label, x, y + 6, 12.5f, width - valueWidth - 16, ink[0], ink[1], ink[2], 0.89f);
  text(value, x + width - valueWidth, y + 6, 12.5f,
       mezcla(accent[0], 1, 0.40f), mezcla(accent[1], 1, 0.40f), mezcla(accent[2], 1, 0.40f), 1);
  // The original track endpoints also define drag sensitivity and D-pad focus.
  track = {x + 8, y + 32, width - 16, 4};
  const float fill = std::clamp(fraction, 0.f, 1.f) * track.w;
  const float cx = track.x + fill, cy = track.y + 2;
  mask9(track, 0, 2, 1, 1, 1, 0.18f);
  if (fill > 0) mask9({track.x, track.y, fill, 4}, 0, 2, accent[0], accent[1], accent[2], 1);
  mask9({cx - 8, cy - 8, 16, 16}, 0, 8, accent[0], accent[1], accent[2], 1);
  mask9({cx - 5, cy - 5, 10, 10}, 0, 5, 0.96f, 0.98f, 1, 1);
}

void Hud::dibujaPastilla2D(int vw, const float accent[3], const float ink[4], const float dim[4]) {
  const Rect fuera{-10.0f, -10.0f, 0.0f, 0.0f};
  fuente_ = hayBarlow_ ? 1 : 0;
  // Active switches are tinted in their own accent.
  (void)dim;
  const float aire = 6.0f, ph = 44.0f, alto = 34.0f, tam = 13.0f, gap = 5.0f, rad = 17.0f;
  const std::string tEfx = idioma::tr("Efectos");
  /* whole points: the corners of the 9-slice and its middle would leave a hairline between them */
  const float wEfx = std::round(12.0f + 18.0f + 8.0f + textWidth(tEfx, tam) + 14.0f);
  const std::string tRend = idioma::tr("Rendimiento");
  const float wRend = std::round(12.0f + 18.0f + 8.0f + textWidth(tRend, tam) + 14.0f);
  const bool effectsEditor = st_.engranaje && st_.effectsButton;
  const char *closeLabel = idioma::tr("Cerrar"), *settingsLabel = idioma::tr("Ajustes"), *editorLabel = idioma::tr("Editar efectos");
  const float closeWidth = alto, settingsWidth = alto, editorWidth = alto;
  const float fpsWidth = st_.effectsButton ? alto + gap : 0.0f;
  const float pw = aire + closeWidth + 9.0f + gap + fpsWidth + wEfx + gap + wRend +
                   (st_.engranaje ? gap + settingsWidth : 0.0f) + (effectsEditor ? gap + editorWidth : 0.0f) + aire;
  const float x0 = (float)vw - pw, y0 = 0.0f, y = y0 + (ph - alto) * 0.5f;
  panelW_ = pw, panelH_ = ph;
  pillPanel_ = {x0, y0, pw, ph};
  drawCompactPlate(accent);
  drawCrtRefresh(ink);
  auto light = [](const float *c, float k, float *o) {   /* the colour, towards white: it reads over the dark ground */
    for (int i = 0; i < 3; i++) o[i] = c[i] + (1.0f - c[i]) * k;
  };
  /* a button: its calm ground, which takes the tint of `color` as it is turned on (`cual`: its animation) and lightens with the mouse */
  auto boton = [&](const Rect &r, int cual, bool on, bool h, const float *color, float radius) {
    const float en = anima(clv(71, (uint64_t)cual), on ? 1.0f : 0.0f, 0.070f), rh = realce(clv(72, (uint64_t)cual), h);
    if (en > 0.01f) mask9(r, 0, radius, color[0], color[1], color[2], 0.62f * en);   /* the outline */
    const Rect in{r.x + 1.3f, r.y + 1.3f, r.w - 2.6f, r.h - 2.6f};
    const float base = 0.155f + 0.045f * rh;
    mask9(in, 0, radius - 1.3f, mezcla(base, 0.10f + color[0] * 0.30f, en), mezcla(base + 0.01f, 0.10f + color[1] * 0.30f, en),
          mezcla(base + 0.025f, 0.11f + color[2] * 0.30f, en), 0.96f);
    return en;
  };
  p2dCerrar_ = {x0 + aire, y, closeWidth, alto};
  mask9(p2dCerrar_, 0, rad, accent[0], accent[1], accent[2], 0.14f);
  const float closeInk[3] = {1.0f, 0.65f, 0.67f};
  drawPillTool(p2dCerrar_, icoCerrar_, closeLabel, closeInk);
  mask9({p2dCerrar_.x + closeWidth + 4.0f, y + 9.0f, 1.0f, alto - 18.0f}, 0, 0.5f, 1.0f, 1.0f, 1.0f, 0.12f);
  const float effectsX = p2dCerrar_.x + closeWidth + 9.0f + gap;
  if (st_.effectsButton) drawFpsToggle({effectsX, y, alto, alto}, accent);
  p2dEfectos_ = {effectsX + fpsWidth, y, wEfx, alto};
  {
    const bool h = p2dEfectos_.inside(mx_, my_), on = st_.efectosPuestos;
    const float en = boton(p2dEfectos_, 1, on, h, accent, rad);
    float c[3];
    light(accent, 0.38f, c);
    const float r = mezcla(ink[0], c[0], en), gg = mezcla(ink[1], c[1], en), bl = mezcla(ink[2], c[2], en);
    icono({p2dEfectos_.x + 12.0f, p2dEfectos_.y + 8.0f, 18.0f, 18.0f}, icoEfectos_, r, gg, bl, on || h ? 1.0f : 0.78f);
    text(tEfx, p2dEfectos_.x + 38.0f, p2dEfectos_.y + (alto - tam) * 0.5f - 1.0f, tam, r, gg, bl, on || h ? 1.0f : 0.82f);
  }
  // The performance switch uses the same amber as the 3D viewer.
  p2dRend_ = {p2dEfectos_.x + wEfx + gap, y, wRend, alto};
  {
    const bool h = p2dRend_.inside(mx_, my_), on = st_.p2dRendimiento;
    const float ambar[3] = {0xDE / 255.0f, 0xAA / 255.0f, 0x7C / 255.0f};   /* the accent of the performance's palette (vkui.h) */
    const float en = boton(p2dRend_, 2, on, h, ambar, rad);
    float c[3];
    light(ambar, 0.30f, c);
    const float r = mezcla(ink[0], c[0], en), gg = mezcla(ink[1], c[1], en), bl = mezcla(ink[2], c[2], en);
    icono({p2dRend_.x + 12.0f, p2dRend_.y + 8.0f, 18.0f, 18.0f}, icoRayo_, mezcla(ambar[0], c[0], en), mezcla(ambar[1], c[1], en), mezcla(ambar[2], c[2], en),
          on || h ? 1.0f : 0.80f);
    text(tRend, p2dRend_.x + 38.0f, p2dRend_.y + (alto - tam) * 0.5f - 1.0f, tam, r, gg, bl, on || h ? 1.0f : 0.82f);
  }
  /* (1.98) the frame generation is not here: it comes out of the right edge, as everywhere else (Rodolfo: «que el framegen de ese modo
     tampoco este en la pill sino en el borde») */
  p2dFgMenos_ = p2dFgMas_ = p2dFg_ = fuera;
  /* the gear */
  if (st_.engranaje) {
    float x = p2dRend_.x + wRend + gap;
    if (effectsEditor) {
      btnEffectsEditor_ = {x, y, editorWidth, alto};
      drawPillTool(btnEffectsEditor_, icoEfectos_, editorLabel, ink);
      x += editorWidth + gap;
    }
    btnEngranaje_ = {x, y, settingsWidth, alto};
    drawPillTool(btnEngranaje_, icoEngranaje_, settingsLabel, ink);
  }
  const char *hint = p2dCerrar_.inside(mx_, my_) ? closeLabel : btnEngranaje_.inside(mx_, my_) ? settingsLabel
                   : btnEffectsEditor_.inside(mx_, my_) ? editorLabel : btnFpsToggle_.inside(mx_, my_) ? "FPS"
                   : p2dRend_.inside(mx_, my_) ? idioma::tr(shaderhub::kDepthConverter ? "menos carga: sin profundidad" : "sin profundidad") : nullptr;
  if (hint && !st_.menuFg)
    cajaAyuda({hint}, (float)vw - textWidth(hint, 12.5f) - 32.0f, ph + (info_.empty() ? 8.0f : 38.0f), 12.5f);
}

void Hud::drawFpsToggle(Rect box, const float accent[3]) {
  btnFpsToggle_ = box;
  const float normal[3] = {0.88f, 0.90f, 0.94f};
  drawPillTool(box, icoBarras_, "FPS", st_.fpsToggleOn ? accent : normal, st_.fpsToggleOn);
}

void Hud::drawPillTool(Rect box, const Rect &icon, const char *label, const float color[3], bool active) {
  const bool hover = box.inside(mx_, my_);
  if (st_.pastilla2D || !st_.legado) {
    if (hover || active) mask9(box, 0, 17.0f, color[0], color[1], color[2], hover ? 0.22f : 0.14f);
    icono({box.x + 7.0f, box.y + 7.0f, 20.0f, 20.0f}, icon, color[0], color[1], color[2], active || hover ? 1.0f : 0.88f);
    return;
  }
  if (hover || active)
    mask9(box, 0, 6.0f, color[0], color[1], color[2], hover ? 0.19f : 0.13f);
  const float center = box.x + box.w * 0.5f;
  icono({center - 9.0f, box.y + 5.0f, 18.0f, 18.0f}, icon, color[0], color[1], color[2], active || hover ? 1.0f : 0.8f);
  textoCabe(label, center, box.y + 27.0f, 10.5f, box.w - 6.0f, color[0], color[1], color[2], 0.95f, true);
}

/* (2.7.3) the name of the depth source, which also says where neural rendering acts when it does (State::neuralAt): for DLSS's depth
   «Antes de DLSS · NR» or «Después de DLSS · NR», and for the game's own «Nativa · NR antes de DLSS». Unchanged when it is not at work */
static std::string neuralSourceLabel(bool native, int at) {
  if (at <= 0) return native ? std::string(idioma::tr("Nativa")) : std::string("DLSS");
  if (native) return idioma::tr(at == 1 ? "Nativa · NR antes de DLSS" : at == 2 ? "Nativa · NR después de DLSS" : "Nativa · NR antes y después de DLSS");
  return idioma::tr(at == 1 ? "Antes de DLSS · NR" : at == 2 ? "Después de DLSS · NR" : "Antes y después de DLSS · NR");
}

static std::string pillSourceLabel(int source, int neuralAt) {
  if (source == 1 || source == 3) return neuralSourceLabel(source == 3, neuralAt);
  return idioma::tr(source == 5 ? "Rendimiento" : "Neural");
}

void Hud::drawPillPreview(int vw, const float accent[3], const float ink[4]) {
  fuente_ = hayBarlow_ ? 1 : 0;
  const bool oem = st_.depthSource == depthmem::kOem;
  const bool performance = st_.pastilla2D ? st_.p2dRendimiento : st_.rendimiento;
  const bool off = !st_.pastilla2D && !st_.weaveOn;
  const int source = oem ? st_.oemBase : st_.depthSource;
  std::string label = performance ? idioma::tr("Rendimiento") : st_.pastilla2D ? idioma::tr("Efectos")
                    : pillSourceLabel(source, st_.neuralAt);
  if (oem && !st_.pastilla2D) label += " · OEM";
  if (off) label = std::string("3D · ") + idioma::tr("Apagado");
  const Rect &icon = off ? icoEncender_ : performance ? icoRayo_ : st_.pastilla2D ? icoEfectos_
                    : oem ? icoCubo_ : source == 1 ? icoChip_ : icoCapas_;
  panelW_ = std::max(212.0f, std::ceil(textWidth(label, 14.0f)) + 118.0f);
  panelH_ = 40.0f;
  const float x = vw - panelW_;
  pillPanel_ = {x, 0, panelW_, panelH_};
  drawCompactPlate(accent);
  drawCrtRefresh(ink);
  const float hover = realce(clv(238), pillPanel_.inside(mx_, my_));
  mask9({x + 5, 5, 30, 30}, 0, 15, accent[0], accent[1], accent[2], off ? 0.55f : 1.0f);
  icono({x + 11, 11, 18, 18}, icon, 0.05f, 0.08f, 0.11f, 1.0f);
  text(label, x + 44, 11.5f, 14.0f, ink[0], ink[1], ink[2], 1.0f);
  solid(vw - 64.0f, 11, 1, 18, 1, 1, 1, 0.18f);
  icono({vw - 55.0f, 11, 18, 18}, icoEngranaje_, ink[0], ink[1], ink[2], 0.9f);
  icono({vw - 26.0f - hover * 3.0f, 12, 16, 16}, icoAtras_, accent[0], accent[1], accent[2], 1.0f);
}

/* (v1.39) under the FPS box. (v1.45) while the depth is DLSS's, «DLSS», in NVIDIA's green and bold (Rodolfo: «que la solapita de
   fps muestre cuando corre el DLSS, en texto verde NVIDIA en negritas»). (v1.69) the word alone and centred: the arrow that opened
   the frame generation menu was next to it (Rodolfo: «quita la flechita, en el de juegos, deja la palabra DLSS solo centrala») */
void Hud::drawFpsHint() {
  const Rect &c = cuadroFps_;
  if (c.w <= 0.0f || !st_.dlssLive || st_.fpsModo == 3) return;
  const int font = fuente_;
  fuente_ = hayBarlow_ ? 2 : 0;
  const std::string label = neuralSourceLabel(false, st_.neuralAt);
  const float size = 9.0f, tw = textWidth(label, size), w = tw + 14.0f;
  const float x = std::min(c.x + (c.w - w) * 0.5f, c.x + c.w - w), y = c.y + c.h + 2;
  drawPlaybackCard({x, y, w, 16}, marca::kDlssAccent.data(), 8);
  text(label, x + 7, y + 2, size, 0.65f, 0.86f, 0.30f, 1);
  cuadroFps_.h += 18;
  if (x < c.x) {
    cuadroFps_.w += c.x - x;
    cuadroFps_.x = x;
  }
  fuente_ = font;
}

/* (v1.45) the keys that take the mouse to the pill, in the middle of the screen for a few seconds on opening, and then it fades
   away (Rodolfo: «ese ponlo en medio de la pantalla unos segundos al abrir y que se desaparezca suave») */
void Hud::drawCenterHint(int vw, int vh) {
  const float a = std::min(1.0f, std::max(0.0f, st_.centerHint));
  if (a <= 0.0f || st_.mouseKey.empty()) return;
  const int font = fuente_;
  fuente_ = hayBarlow_ ? 2 : 0;
  const std::string hint = idioma::trf("{}: reclamar el foco del cursor", {st_.mouseKey});
  /* a little under the settings' category tabs (18), so that it reads (Rodolfo) */
  const float size = 17.0f, w = textWidth(hint, size) + 40.0f, h = 42.0f;
  const float x = 0.5f * ((float)vw - w), y = 0.5f * ((float)vh - h);
  mask9({x, y, w, h}, 0, 10.0f, Hud::canal(pal_.barra, 0), Hud::canal(pal_.barra, 1), Hud::canal(pal_.barra, 2), 0.88f * a);
  text(hint, x + 20.0f, y + 0.5f * (h - size) - 1.0f, size, 0.95f, 0.96f, 0.98f, a);
  fuente_ = font;
}

// Use the viewer's opening clock for both the original text fade and the two light pulses.
// Return to idle after the last fade, even if the game has stopped producing frames.
bool Hud::setOpeningHints(double age, bool game, bool repeatVideo) {
  const bool quiet = repeatVideo && !game;
  const double hold = quiet ? 2.8 : 3.85, end = quiet ? 3.5 : 5.35;
  const float t = age <= 0 || age >= end ? 0.0f : age < 0.35 ? (float)(age / 0.35)
                  : age < hold ? 1.0f : (float)((end - age) / (end - hold));
  const float edges = t * t * (3.0f - 2.0f * t);
  const float center = game ? edges : 0.0f;
  const float pulse = animar_ && age > 0 && age < 2.8 ? 0.5f - 0.5f * std::cos((float)age * (6.2831853f / 1.4f)) : 0.0f;
  const bool changed = center != st_.centerHint || edges != st_.edgeHint || pulse != edgePulse_ || quiet != st_.edgeLightsOnly;
  st_.centerHint = center;
  st_.edgeHint = edges;
  st_.edgeLightsOnly = quiet;
  edgePulse_ = pulse;
  return changed;
}

// Both the editor and the opening animation use the actual reveal strip.
// Sample the inward half of the halo, with soft ends and a bright four-pixel core.
void Hud::edgeGlow(Rect strip, hudlayout::Edge side, const float accent[3], float opacity, float pulse, float scale) {
  const bool horizontal = side == hudlayout::Top || side == hudlayout::Bottom;
  const bool forward = side == hudlayout::Top || side == hudlayout::Left;
  const float length = horizontal ? strip.w : strip.h;
  const float cap = std::min(42.f * scale, length * .25f);
  const float offsets[] = {0, cap, length - cap, length};
  const float uv[] = {0, .3f, .7f, 1};
  const float start = forward ? .5f : 0;
  for (const float deep : {68.f + 20.f * pulse, 22.f + 6.f * pulse, 4.f}) {
    const float alpha = (deep > 50 ? .26f : .35f) * (1 + .55f * pulse) * opacity;
    const float depth = deep * scale;
    for (int i = 0; i < 3; ++i) {
      const float pos = offsets[i], size = offsets[i+1] - pos;
      if (horizontal)
        icono({strip.x + pos, forward ? strip.y : strip.y + strip.h - depth, size, depth},
              icoGlowLying_, accent[0], accent[1], accent[2], alpha, uv[i], start, uv[i+1], start+.5f);
      else
        icono({forward ? strip.x : strip.x + strip.w - depth, strip.y + pos, depth, size},
              icoGlowStanding_, accent[0], accent[1], accent[2], alpha, start, uv[i], start+.5f, uv[i+1]);
    }
  }
}

// Opening hints share the input regions and never capture the pointer.
void Hud::drawEdgeHint(int vw, int vh, const float accent[3]) {
  const float a = std::clamp(st_.edgeHint, 0.0f, 1.0f);
  if (a <= 0.0f || st_.panel || st_.menuFg) return;
  const int font = fuente_;
  fuente_ = hayBarlow_ ? 2 : 0;
  const float s2 = 14.0f, bh = 40.0f, ink = 0.96f;
  auto bubble = [&](const std::string &label, const Rect &ico, float bx, float by, float bw, const Rect &arrow, float ax, float ay) {
    mask9({bx, by, bw, bh}, 0, bh * 0.5f, Hud::canal(pal_.barra, 0), Hud::canal(pal_.barra, 1), Hud::canal(pal_.barra, 2), 0.90f * a);
    float x = bx + 16.0f;
    if (ico.w > 0.0f) icono({x, by + 11.0f, 18.0f, 18.0f}, ico, ink, ink, ink, 0.9f * a), x += 28.0f;
    text(label, x, by + 0.5f * (bh - s2) - 1.0f, s2, ink, ink, ink, a);
    icono({ax, ay, 20.0f, 20.0f}, arrow, ink, ink, ink, a);
  };
  float xStrip, yStrip, wStrip, hStrip;
  auto light = [&](hudlayout::Part k) {
    edgeGlow({xStrip/sc_,yStrip/sc_,wStrip/sc_,hStrip/sc_},layout[k].edge(k),accent,a,edgePulse_,1);
  };
  const bool rightEdge = fgStripBounds(&xStrip, &yStrip, &wStrip, &hStrip, false);
  if (rightEdge) light(hudlayout::Frames);
  const bool leftEdge = fgStripBounds(&xStrip, &yStrip, &wStrip, &hStrip, true);
  if (leftEdge) light(hudlayout::Gpu);
  const bool seen = st_.overlayOn && pillPanel_.w > 0.0f;
  const float down = seen ? pillPanel_.y + pillPanel_.h : (layout[hudlayout::Fps].custom ? 0.f : std::max(0.f, fpsBoxPainted_.h));
  const float right = (float)vw;
  const auto &bar = layout[hudlayout::Controls];
  if (seen && !bar.custom) {
    edgeGlow({pillPanel_.x,down,pillPanel_.w,0},hudlayout::Top,accent,a,edgePulse_,1);
  } else if (huecoDeLaPastilla(&xStrip,&yStrip,&wStrip,&hStrip)) {
    const auto edge = bar.edge(hudlayout::Controls);
    Rect strip{xStrip/sc_,yStrip/sc_,wStrip/sc_,hStrip/sc_};
    if (!bar.custom) strip.y = down;
    // When the bar covers its own edge, start the light just inside the bar
    // so its labels stay legible. As soon as it hides, light the strip itself.
    if (seen && bar.degrees % 90 == 0) {
      const auto box = controlMap_.bounds(pillPanel_);
      if (edge == hudlayout::Top && box.y < 1 && box.h < 96) strip.y = box.y+box.h;
      if (edge == hudlayout::Bottom && box.y+box.h > vh-1 && box.h < 96) strip.y = box.y-strip.h;
      if (edge == hudlayout::Left && box.x < 1 && box.w < 96) strip.x = box.x+box.w;
      if (edge == hudlayout::Right && box.x+box.w > vw-1 && box.w < 96) strip.x = box.x-strip.w;
    }
    edgeGlow(strip,edge,accent,a,edgePulse_,1);
  }
  // Leave the cursor shortcut unobstructed on narrow screens.
  const float sideY = 0.5f * ((float)vh - bh) + (st_.centerHint > 0 && vw < 1200 ? bh + 14.0f : 0.0f);
  if (!st_.edgeLightsOnly && rightEdge && !layout[hudlayout::Frames].custom) {
    const std::string fg = idioma::tr("Generación de cuadros");
    const float bw = 16.0f + 18.0f + 10.0f + textWidth(fg, s2) + 14.0f + 20.0f + 14.0f;
    const float by = sideY, bx = (float)vw - bw - 34.0f;
    bubble(fg, icoFg_, bx, by, bw, icoAdelante_, bx + bw - 14.0f - 20.0f, by + 10.0f);
  }
  if (!st_.edgeLightsOnly && leftEdge && !layout[hudlayout::Gpu].custom) {
    const std::string title = std::string("2 GPU · ") + idioma::tr("Distribuidor de carga entre tarjetas");
    const float w = std::min(0.46f * vw - 24.0f, textWidth(title, s2) + 63.0f);
    const float x = 20.0f, y = sideY;
    mask9({x, y, w, bh}, 0, 20.0f, Hud::canal(pal_.barra, 0), Hud::canal(pal_.barra, 1), Hud::canal(pal_.barra, 2), 0.9f * a);
    icono({x + 13.0f, y + 10.0f, 20.0f, 20.0f}, icoAtras_, ink, ink, ink, a);
    textoCabe(title, x + 42.0f, y + 12.0f, s2, w - 55.0f, ink, ink, ink, a);
  }
  if (!layout[hudlayout::Controls].custom && !st_.edgeLightsOnly && !st_.menuNormal && !st_.menuRendimiento && !(seen && pillPanel_.inside(mx_, my_))) {
    const std::string hub = idioma::tr(st_.overlayOn ? "El hub: si se esconde, vuelve aquí arriba" : "El hub sale aquí arriba");
    const float bw = 16.0f + textWidth(hub, s2) + 12.0f + 20.0f + 14.0f;
    const float bx = right - bw - 12.0f, by = down + 34.0f;
    bubble(hub, Rect{}, bx, by, bw, icoFlecha_, bx + bw - 14.0f - 20.0f, by + 10.0f);
  }
  fuente_ = font;
}

static constexpr auto kOemPurple = marca::kOemAccent;

/* (v1.48) the OEM mode's notice: a title, what it can do and the two buttons. Where the mouse is still the game's, the shortcut
   that takes it */
void Hud::drawOemAsk(int vw, int vh) {
  if (!st_.oemAsk) return;
  const int font = fuente_;
  fuente_ = hayBarlow_ ? 1 : 0;
  const float pad = 26.0f, w = std::min(580.0f, (float)vw - 48.0f), size = 15.0f, pitch = 22.0f;
  std::vector<std::string> lines = renglones(
      idioma::tr("El modo SAMSUNG trabaja desde dentro del juego y puede disparar su antitrampas: expulsarte de la partida o bloquear la cuenta."), size, w - 2.0f * pad);
  for (const std::string &l : renglones(idioma::tr("Úsalo solo en juegos sin antitrampas o sin conexión."), size, w - 2.0f * pad)) lines.push_back(l);
  const std::string hint = !st_.overlayOn && !st_.mouseKey.empty() ? idioma::trf("{}: reclamar el foco del cursor", {st_.mouseKey}) : std::string();
  const float h = 74.0f + pitch * (float)lines.size() + 60.0f + (hint.empty() ? 0.0f : 26.0f);
  const float x = 0.5f * ((float)vw - w), y = 0.5f * ((float)vh - h);
  oemBox_ = {x, y, w, h};
  mask9(oemBox_, 0, 10.0f, Hud::canal(pal_.barra, 0), Hud::canal(pal_.barra, 1), Hud::canal(pal_.barra, 2), 0.97f);
  mask9({x, y, 5.0f, h}, 0, 2.0f, kOemPurple[0], kOemPurple[1], kOemPurple[2], 1.0f);
  fuente_ = hayBarlow_ ? 2 : 0;
  text(idioma::tr("Modo SAMSUNG (OEM)"), x + pad, y + 24.0f, 20.0f, kOemPurple[0], kOemPurple[1], kOemPurple[2], 1.0f);
  fuente_ = hayBarlow_ ? 1 : 0;
  float ly = y + 62.0f;
  for (const std::string &l : lines) {
    text(l, x + pad, ly, size, 0.95f, 0.96f, 0.98f, 1.0f);
    ly += pitch;
  }
  if (!hint.empty()) {
    text(hint, x + pad, ly + 2.0f, 13.0f, 0.68f, 0.70f, 0.74f, 1.0f);
    ly += 26.0f;
  }
  const char *yes = idioma::tr("Sí, activarlo"), *no = idioma::tr("No, volver");
  const float by = y + h - 52.0f, wy = textWidth(yes, 14.0f) + 36.0f, wn = textWidth(no, 14.0f) + 36.0f;
  oemYes_ = {x + pad, by, wy, 32.0f};
  oemNo_ = {x + pad + wy + 12.0f, by, wn, 32.0f};
  const bool hy = oemYes_.inside(mx_, my_), hn = oemNo_.inside(mx_, my_);
  mask9(oemYes_, 0, 4.0f, kOemPurple[0], kOemPurple[1], kOemPurple[2], hy ? 1.0f : 0.88f);
  text(yes, oemYes_.x + 0.5f * wy, by + 7.5f, 14.0f, 1.0f, 1.0f, 1.0f, 1.0f, true);
  mask9(oemNo_, 0, 4.0f, 1.0f, 1.0f, 1.0f, hn ? 0.20f : 0.11f);
  text(no, oemNo_.x + 0.5f * wn, by + 7.5f, 14.0f, 0.95f, 0.96f, 0.98f, hn ? 1.0f : 0.88f, true);
  fuente_ = font;
}

/* (2.2) the one-time hint inviting to try Full 3D mode (State::full3dHint, full3d_hint.h): an arrow in the accent pointing up at the
   first 3D monitor's chip and, under it, a small card that says what it is and where it is turned on. It does not dim the panel nor
   take the clicks: only the card's own (HitFull3dHint, which closes it). It is not painted while the MAKO FG offer is up, while the
   switch is out under the chip (pointing at it is what the hint asks for) or where the switch would not come out */
void Hud::drawFull3dHint(int vw) {
  full3dHintBox_ = {-10.0f, -10.0f, 0.0f, 0.0f};
  const Rect &chip = full3dHintChip_;
  if (!st_.panel || !st_.marco || !st_.full3dHint || !st_.full3dCan || st_.makoOffer.on || st_.picker.on || full3dDrop_.w > 0.0f || chip.w <= 0.0f) return;
  /* (3.1.2) never over a page that hides its target (Fondos, Efectos, the debug column: the title bar and its chip are not drawn then), and
     never pointing at a chip off the canvas; it waits, unmarked, for the hub to be in sight */
  if (enColumna() || isPage(st_.pestana) || chip.x < 0.0f || chip.y < 0.0f || chip.x + chip.w > (float)vw || chip.y + chip.h > (float)H_ / sc_) return;
  const int font = fuente_;
  const float s = full3dHintS_;
  const float ink[3] = {canal(0xE9ECEFu, 0), canal(0xE9ECEFu, 1), canal(0xE9ECEFu, 2)};
  const float dim[3] = {canal(0xA3ACB6u, 0), canal(0xA3ACB6u, 1), canal(0xA3ACB6u, 2)};
  const float accent[3] = {canal(pal_.acento, 0), canal(pal_.acento, 1), canal(pal_.acento, 2)};
  const float pad = 16.0f * s, w = std::min(360.0f * s, (float)vw - 24.0f * s), size = 13.0f * s, pitch = 19.0f * s, titleSize = 16.0f * s;
  /* the arrow, from just under the chip's middle */
  const Rect arrow{std::floor(chip.x + 0.5f * chip.w - 13.0f * s), chip.y + chip.h + 5.0f * s, 26.0f * s, 26.0f * s};
  /* the card under it, starting where the chip starts (inside the screen) */
  const float x = std::floor(std::max(12.0f * s, std::min(chip.x, (float)vw - w - 12.0f * s))), y = arrow.y + arrow.h + 3.0f * s;
  fuente_ = hayBarlow_ ? 1 : 0;
  const std::vector<std::string> lines =
      renglones(idioma::tr("Todo el escritorio en 3D en este monitor, con cada ventana a su profundidad. Abre la flecha de su pestaña y enciéndelo."), size,
                w - 2.0f * pad);
  const float h = pad + titleSize + 10.0f * s + pitch * (float)lines.size() + pad - 4.0f * s;
  full3dHintBox_ = {x, y, w, h};
  const bool hov = full3dHintBox_.inside(mx_, my_);
  icono(arrow, icoArrowUp_, accent[0], accent[1], accent[2], 1.0f);
  mask9({x - s, y - s, w + 2.0f * s, h + 2.0f * s}, 1, 9.0f * s, accent[0], accent[1], accent[2], 0.9f);
  mask9(full3dHintBox_, 1, 8.0f * s, canal(pal_.tarjeta, 0), canal(pal_.tarjeta, 1), canal(pal_.tarjeta, 2), 0.98f);
  if (hov) mask9(full3dHintBox_, 1, 8.0f * s, 1.0f, 1.0f, 1.0f, 0.04f);
  /* its cross: a click anywhere on the card closes it */
  icono({x + w - 12.0f * s - 12.0f * s, y + 12.0f * s, 12.0f * s, 12.0f * s}, icoCerrar_, dim[0], dim[1], dim[2], hov ? 1.0f : 0.7f);
  fuente_ = hayBarlow_ ? 2 : 0;
  textoCabe(idioma::tr("Prueba el modo Full 3D"), x + pad, y + pad - 2.0f * s, titleSize, w - 2.0f * pad - 16.0f * s, ink[0], ink[1], ink[2], 1.0f);
  fuente_ = hayBarlow_ ? 1 : 0;
  float ly = y + pad + titleSize + 8.0f * s;
  for (const std::string &l : lines) {
    text(l, x + pad, ly, size, dim[0], dim[1], dim[2], 1.0f);
    ly += pitch;
  }
  fuente_ = font;
}

/* (1.98) the one-time offer of MAKO FG (State::MakoOffer, mako_offer.h): a card in the middle of the panel, which is dimmed
   behind it. What it says follows the phase: the offer (with MAKO's layer on the machine or without it), the download with
   its bar, the end, or why it failed; and, while it can be skipped, where the option stays */
void Hud::drawMakoOffer(int vw, int vh) {
  const Rect out{-10.0f, -10.0f, 0.0f, 0.0f};
  makoBox_ = makoMain_ = makoSkip_ = out;
  const State::MakoOffer &o = st_.makoOffer;
  if (!st_.panel || !o.on) return;
  using Offer = State::MakoOffer;
  const int font = fuente_;
  const int regular = hayBarlow_ ? 1 : 0;
  const float ink[3] = {canal(0xE9ECEFu, 0), canal(0xE9ECEFu, 1), canal(0xE9ECEFu, 2)};
  const float dim[3] = {canal(0xA3ACB6u, 0), canal(0xA3ACB6u, 1), canal(0xA3ACB6u, 2)};
  const float accent[3] = {canal(pal_.acento, 0), canal(pal_.acento, 1), canal(pal_.acento, 2)};
  const float pad = 28.0f, w = std::min(600.0f, (float)vw - 48.0f), size = 14.5f, pitch = 21.0f, small = 13.0f;
  const std::string megas = std::to_string(o.megas);
  /* the body (an empty line: the gap between two paragraphs), the line below it (dim) and the two buttons' words (empty: that
     button is not there). Measured with the letter they are painted with */
  fuente_ = regular;
  std::vector<std::string> body;
  std::string note, main, skip;
  auto add = [&](const std::string &s) {
    if (!body.empty()) body.push_back(std::string());
    for (const std::string &l : renglones(s, size, w - 2.0f * pad)) body.push_back(l);
  };
  const float gap = 8.0f;
  const std::string stays = idioma::trf("Si lo saltas, lo tienes en {} → {} → MAKO FG.", {idioma::tr("Ajustes"), idioma::tr("En los juegos")});
  switch (o.phase) {
    case Offer::Offered:
      add(o.layer ? idioma::tr("Ya tienes MAKO, con el que los juegos generan cuadros y se reescalan. Le falta MAKO FG, su modelo de generación de cuadros (también para los vídeos).")
                  : idioma::tr("La generación de cuadros y el reescalado de los juegos van con MAKO (su capa de Vulkan, mako-render), que se instala con su paquete. Desde aquí se instala MAKO FG, su modelo: genera cuadros en los vídeos ya, y en los juegos cuando tengas MAKO."));
      add(idioma::trf("Son {} MB de Hugging Face, comprobados y sin pedir tu clave. Uso no comercial (CC BY-NC 4.0).", {megas}));
      note = stays;
      main = idioma::trf("Instalar MAKO FG · {} MB", {megas}), skip = idioma::tr("Saltar");
      break;
    case Offer::Downloading:
      add(idioma::trf("Bajando MAKO FG… {} de {} MB", {std::to_string(o.done / 1000000), megas}));
      note = idioma::tr("Puedes cerrar esto: la descarga sigue y se ve en Ajustes.");
      skip = idioma::tr("Cerrar");
      break;
    case Offer::Installed:
      add(o.layer ? idioma::tr("MAKO FG está instalado. La generación de cuadros se enciende en cada juego, en el borde derecho de la pantalla o en la pestaña FG.")
                  : idioma::tr("MAKO FG está instalado: ya genera cuadros en los vídeos (en el borde derecho de la pantalla, sobre un vídeo). En los juegos, cuando tengas MAKO."));
      main = idioma::tr("Entendido");
      break;
    case Offer::Failed:
      add(idioma::trf("No se pudo instalar MAKO FG: {}", {o.error}));
      note = stays;
      main = idioma::tr("Reintentar"), skip = idioma::tr("Saltar");
      break;
  }
  const std::vector<std::string> noteLines = note.empty() ? std::vector<std::string>() : renglones(note, small, w - 2.0f * pad);
  const bool bar = o.phase == Offer::Downloading;
  float bodyH = 0.0f;
  for (const std::string &l : body) bodyH += l.empty() ? gap : pitch;
  const float h = 72.0f + bodyH + (bar ? 22.0f : 0.0f) + (noteLines.empty() ? 0.0f : 8.0f + 19.0f * (float)noteLines.size()) + 70.0f;
  const float x = std::floor(0.5f * ((float)vw - w)), y = std::floor(0.5f * ((float)vh - h));
  /* the panel behind, dimmed: until it is answered nothing else is clicked */
  solid(0.0f, 0.0f, (float)vw, (float)vh, 0.0f, 0.0f, 0.0f, 0.55f);
  makoBox_ = {x, y, w, h};
  mask9(makoBox_, 1, 8.0f, canal(pal_.filo, 0), canal(pal_.filo, 1), canal(pal_.filo, 2), 1.0f);
  mask9({x + 1.0f, y + 1.0f, w - 2.0f, h - 2.0f}, 1, 7.0f, canal(pal_.tarjeta, 0), canal(pal_.tarjeta, 1), canal(pal_.tarjeta, 2), 0.98f);
  mask9({x, y, 5.0f, h}, 0, 2.0f, accent[0], accent[1], accent[2], 1.0f);
  fuente_ = hayBarlow_ ? 2 : 0;
  textoCabe(idioma::tr("Generación de cuadros y reescalado"), x + pad, y + 24.0f, 20.0f, w - 2.0f * pad, ink[0], ink[1], ink[2], 1.0f);
  fuente_ = regular;
  float ly = y + 64.0f;
  for (const std::string &l : body) {
    if (!l.empty()) text(l, x + pad, ly, size, ink[0], ink[1], ink[2], 0.95f);
    ly += l.empty() ? gap : pitch;
  }
  if (bar) {   /* how much has come down */
    const float bw = w - 2.0f * pad, f = o.total > 0 ? std::max(0.0f, std::min(1.0f, (float)o.done / (float)o.total)) : 0.0f;
    mask9({x + pad, ly + 6.0f, bw, 6.0f}, 0, 3.0f, canal(pal_.control, 0), canal(pal_.control, 1), canal(pal_.control, 2), 1.0f);
    if (f > 0.0f) mask9({x + pad, ly + 6.0f, std::max(6.0f, bw * f), 6.0f}, 0, 3.0f, accent[0], accent[1], accent[2], 1.0f);
    ly += 22.0f;
  }
  if (!noteLines.empty()) {
    ly += 8.0f;
    for (const std::string &l : noteLines) {
      text(l, x + pad, ly, small, dim[0], dim[1], dim[2], 0.95f);
      ly += 19.0f;
    }
  }
  /* the buttons, at the bottom left: the main one in the strong colour, the other in the controls' grey */
  const float by = y + h - 56.0f;
  float bx = x + pad;
  if (!main.empty()) {
    makoMain_ = {bx, by, std::max(120.0f, textWidth(main, 14.0f) + 40.0f), 34.0f};
    const bool hov = makoMain_.inside(mx_, my_);
    mask9(makoMain_, 0, 4.0f, canal(hov ? pal_.fuerteHov : pal_.fuerte, 0), canal(hov ? pal_.fuerteHov : pal_.fuerte, 1), canal(hov ? pal_.fuerteHov : pal_.fuerte, 2), 1.0f);
    text(main, makoMain_.x + 0.5f * makoMain_.w, by + 8.0f, 14.0f, 1.0f, 1.0f, 1.0f, 1.0f, true);
    bx += makoMain_.w + 12.0f;
  }
  if (!skip.empty()) {
    makoSkip_ = {bx, by, std::max(92.0f, textWidth(skip, 14.0f) + 40.0f), 34.0f};
    const bool hov = makoSkip_.inside(mx_, my_);
    mask9(makoSkip_, 0, 4.0f, canal(hov ? pal_.controlHov : pal_.control, 0), canal(hov ? pal_.controlHov : pal_.control, 1), canal(hov ? pal_.controlHov : pal_.control, 2), 1.0f);
    text(skip, makoSkip_.x + 0.5f * makoSkip_.w, by + 8.0f, 14.0f, ink[0], ink[1], ink[2], hov ? 1.0f : 0.88f, true);
  }
  fuente_ = font;
}

/* (2.8.2) the plugin picker of the first start (State::PluginPicker; preferencias.cpp fills it): a card in the middle of the panel, dimmed
   behind it, with the title and one line, the rows (headings, items with their mark and their pill, notes) in a part that scrolls with
   the wheel and follows the controller's focus, a dim line and the two buttons. Only painting: what the rows say and do is the panel's */
void Hud::drawPluginPicker(int vw, int vh) {
  const Rect out{-10.0f, -10.0f, 0.0f, 0.0f};
  pickerBox_ = pickerMain_ = pickerSkip_ = pickerList_ = out;
  const State::PluginPicker &p = st_.picker;
  pickerRows_.assign(p.rows.size(), out);
  if (!st_.panel || !p.on) return;
  using Row = State::PluginPicker::Row;
  const int font = fuente_;
  const int regular = hayBarlow_ ? 1 : 0, bold = hayBarlow_ ? 2 : 0;
  const float ink[3] = {canal(0xE9ECEFu, 0), canal(0xE9ECEFu, 1), canal(0xE9ECEFu, 2)};
  const float dim[3] = {canal(0xA3ACB6u, 0), canal(0xA3ACB6u, 1), canal(0xA3ACB6u, 2)};
  const float green[3] = {canal(0x86D39Bu, 0), canal(0x86D39Bu, 1), canal(0x86D39Bu, 2)};
  const float amber[3] = {canal(0xDEAA7Cu, 0), canal(0xDEAA7Cu, 1), canal(0xDEAA7Cu, 2)};
  const float accent[3] = {canal(pal_.acento, 0), canal(pal_.acento, 1), canal(pal_.acento, 2)};
  const float pad = 28.0f, w = std::min(760.0f, (float)vw - 48.0f), inner = w - 2.0f * pad;
  const float nameSize = 14.5f, lineSize = 12.5f, noteSize = 13.0f, notePitch = 18.0f;
  const float markW = 30.0f;   /* the column of the marks: every item's name starts after it */
  fuente_ = regular;
  /* ---- measuring: each row's height and what it is split into */
  struct Laid {
    float y = 0.0f, h = 0.0f;
    std::vector<std::string> lines;                      /* a note's */
    std::vector<std::vector<std::string>> notice;        /* an item's paragraphs under it */
  };
  std::vector<Laid> laid(p.rows.size());
  float contentH = 0.0f;
  for (size_t i = 0; i < p.rows.size(); i++) {
    const Row &r = p.rows[i];
    Laid &l = laid[i];
    l.y = contentH;
    if (r.kind == Row::Heading) {
      l.h = i == 0 ? 30.0f : 42.0f;
    } else if (r.kind == Row::Note) {
      l.lines = renglones(r.line, noteSize, inner - markW);
      l.h = 6.0f + notePitch * (float)l.lines.size() + 4.0f;
    } else {
      l.h = r.line.empty() ? 36.0f : 50.0f;
      for (const std::string &n : r.notice) {
        l.notice.push_back(renglones(n, lineSize, inner - markW - 24.0f));
        l.h += 8.0f + 17.0f * (float)l.notice.back().size();
      }
      if (!r.notice.empty()) l.h += 22.0f;
    }
    contentH += l.h;
  }
  /* ---- the card's size: as tall as it needs, up to the screen's */
  fuente_ = regular;
  const std::vector<std::string> intro = p.intro.empty() ? std::vector<std::string>() : renglones(p.intro, 13.5f, inner);
  const std::vector<std::string> foot = p.foot.empty() ? std::vector<std::string>() : renglones(p.foot, 12.5f, inner);
  const float top = 62.0f + 19.0f * (float)intro.size() + 10.0f;
  const float bottom = 14.0f + 18.0f * (float)foot.size() + 64.0f;
  const float h = std::min((float)vh - 48.0f, top + contentH + bottom);
  const float x = std::floor(0.5f * ((float)vw - w)), y = std::floor(0.5f * ((float)vh - h));
  pickerList_ = {x + 1.0f, y + top, w - 2.0f, std::max(40.0f, h - top - bottom)};
  pickerMaxScroll_ = std::max(0.0f, contentH - pickerList_.h);
  /* the controller's focus moved to a row: it comes into view */
  const int focus = st_.pad && !st_.padPointer && st_.padHit == (int)HitPickerRow ? st_.padSub : -1;
  if (focus >= 0 && (size_t)focus < laid.size() && focus != pickerFocusSeen_) {
    const float a = laid[(size_t)focus].y, b = a + laid[(size_t)focus].h;
    if (a - pickerScroll_ < 0.0f) pickerScroll_ = a - (focus > 0 && p.rows[(size_t)focus - 1].kind == Row::Heading ? laid[(size_t)focus - 1].h : 0.0f);
    else if (b - pickerScroll_ > pickerList_.h) pickerScroll_ = b - pickerList_.h;
  }
  pickerFocusSeen_ = focus;
  pickerScroll_ = std::max(0.0f, std::min(pickerMaxScroll_, pickerScroll_));
  /* ---- the card */
  solid(0.0f, 0.0f, (float)vw, (float)vh, 0.0f, 0.0f, 0.0f, 0.55f);
  pickerBox_ = {x, y, w, h};
  mask9(pickerBox_, 1, 8.0f, canal(pal_.filo, 0), canal(pal_.filo, 1), canal(pal_.filo, 2), 1.0f);
  mask9({x + 1.0f, y + 1.0f, w - 2.0f, h - 2.0f}, 1, 7.0f, canal(pal_.tarjeta, 0), canal(pal_.tarjeta, 1), canal(pal_.tarjeta, 2), 0.98f);
  mask9({x, y, 5.0f, h}, 0, 2.0f, accent[0], accent[1], accent[2], 1.0f);
  fuente_ = bold;
  textoCabe(p.title, x + pad, y + 24.0f, 20.0f, inner, ink[0], ink[1], ink[2], 1.0f);
  fuente_ = regular;
  float ly = y + 58.0f;
  for (const std::string &l : intro) {
    text(l, x + pad, ly, 13.5f, dim[0], dim[1], dim[2], 1.0f);
    ly += 19.0f;
  }
  /* ---- the rows, clipped to their part */
  const Rect clipBefore = recorte_;
  const bool clippedBefore = hayRecorte_;
  recorte_ = pickerList_, hayRecorte_ = true;
  const float listTop = pickerList_.y - pickerScroll_;
  for (size_t i = 0; i < p.rows.size(); i++) {
    const Row &r = p.rows[i];
    const Laid &l = laid[i];
    const float ry = listTop + l.y;
    if (ry + l.h < pickerList_.y || ry > pickerList_.y + pickerList_.h) continue;
    const float rx = x + pad;
    if (r.kind == Row::Heading) {
      fuente_ = bold;
      textoCabe(r.name, rx, ry + l.h - 22.0f, 12.5f, inner, accent[0], accent[1], accent[2], 1.0f);
      solid(rx, ry + l.h - 4.0f, inner, 1.0f, 1.0f, 1.0f, 1.0f, 0.08f);
      continue;
    }
    if (r.kind == Row::Note) {
      fuente_ = regular;
      float ny = ry + 6.0f;
      for (const std::string &s : l.lines) {
        text(s, rx + markW, ny, noteSize, dim[0], dim[1], dim[2], 0.95f);
        ny += notePitch;
      }
      continue;
    }
    /* an item: the whole row is its box */
    const float rowH = r.line.empty() ? 36.0f : 50.0f;
    const Rect box{x + pad - 8.0f, ry + 2.0f, inner + 16.0f, l.h - 4.0f};
    const bool visible = box.y >= pickerList_.y - 1.0f && box.y + box.h <= pickerList_.y + pickerList_.h + 1.0f;
    const bool hov = r.active && box.inside(mx_, my_) && pickerList_.inside(mx_, my_);
    if (r.active && visible) pickerRows_[i] = box;
    if (hov) mask9(box, 0, 6.0f, 1.0f, 1.0f, 1.0f, 0.05f);
    /* its mark: a box to tick, or the link's arrow */
    const float cy = ry + 0.5f * rowH;
    if (r.mark == Row::Check) {
      const Rect c{rx, std::floor(cy - 9.0f), 18.0f, 18.0f};
      if (r.on) {
        mask9(c, 0, 3.0f, accent[0], accent[1], accent[2], r.active ? 1.0f : 0.5f);
        icono({c.x + 2.0f, c.y + 2.0f, 14.0f, 14.0f}, icoPalomita_, 0.07f, 0.06f, 0.10f, 1.0f);
      } else {
        mask9(c, 0, 3.0f, canal(pal_.filoCasilla, 0), canal(pal_.filoCasilla, 1), canal(pal_.filoCasilla, 2), r.active ? 1.0f : 0.4f);
        mask9({c.x + 1.5f, c.y + 1.5f, c.w - 3.0f, c.h - 3.0f}, 0, 2.0f, canal(pal_.pozo, 0), canal(pal_.pozo, 1), canal(pal_.pozo, 2), 1.0f);
      }
    } else if (r.mark == Row::Link) {
      icono({rx + 1.0f, std::floor(cy - 8.0f), 16.0f, 16.0f}, icoAdelante_, accent[0], accent[1], accent[2], 0.9f);
    }
    /* the pill on the right, then what fits of the name and its line */
    float right = x + pad + inner;
    if (!r.badge.empty()) {
      fuente_ = regular;
      const float bw = textWidth(r.badge, 12.0f) + 22.0f;
      const Rect b{right - bw, std::floor(cy - 11.0f), bw, 22.0f};
      const float *c = r.warn ? amber : r.ok ? green : dim;
      mask9(b, 0, 11.0f, c[0], c[1], c[2], 0.16f);
      text(r.badge, b.x + 0.5f * b.w, b.y + 4.0f, 12.0f, c[0], c[1], c[2], 1.0f, true);
      right = b.x - 12.0f;
    }
    if (!r.action.empty()) {
      fuente_ = regular;
      const float aw = textWidth(r.action, 13.0f);
      const float *c = r.on || r.mark == Row::Link ? accent : dim;
      text(r.action, right - aw, cy - 8.0f, 13.0f, c[0], c[1], c[2], r.active ? 1.0f : 0.6f);
      right -= aw + 14.0f;
    }
    const float nx = rx + markW, nw = std::max(60.0f, right - nx);
    fuente_ = bold;
    textoCabe(r.name, nx, r.line.empty() ? cy - 9.0f : ry + 7.0f, nameSize, nw, ink[0], ink[1], ink[2], r.active || r.mark == Row::NoMark ? 1.0f : 0.7f);
    if (!r.line.empty()) {
      fuente_ = regular;
      textoCabe(r.line, nx, ry + 27.0f, lineSize, nw, dim[0], dim[1], dim[2], 0.95f);
    }
    /* a download: its bar along the bottom of the row (running without a known size: a piece that goes back and forth) */
    if (r.percent >= 0) {
      const float bx = nx, bw = x + pad + inner - nx, by = ry + rowH - 3.0f;
      mask9({bx, by, bw, 4.0f}, 0, 2.0f, canal(pal_.control, 0), canal(pal_.control, 1), canal(pal_.control, 2), 1.0f);
      if (r.percent <= 100) {
        if (r.percent > 0) mask9({bx, by, std::max(4.0f, bw * (float)r.percent / 100.0f), 4.0f}, 0, 2.0f, accent[0], accent[1], accent[2], 1.0f);
      } else {
        const double t = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        const float f = (float)(0.5 + 0.5 * std::sin(t * 2.4)), pw = bw * 0.25f;
        mask9({bx + (bw - pw) * f, by, pw, 4.0f}, 0, 2.0f, accent[0], accent[1], accent[2], 1.0f);
      }
    }
    /* a third party's terms, in a box under it */
    if (!l.notice.empty()) {
      float ny = ry + rowH + 6.0f;
      const float boxH = l.h - rowH - 12.0f;
      mask9({nx - 10.0f, ny, x + pad + inner - nx + 10.0f, boxH}, 0, 5.0f, amber[0], amber[1], amber[2], 0.10f);
      fuente_ = regular;
      ny += 8.0f;
      for (const auto &para : l.notice) {
        for (const std::string &s : para) {
          text(s, nx + 2.0f, ny, lineSize, ink[0], ink[1], ink[2], 0.92f);
          ny += 17.0f;
        }
        ny += 8.0f;
      }
    }
  }
  recorte_ = clipBefore, hayRecorte_ = clippedBefore;
  /* the list goes on below or above: a thin shadow at that edge */
  if (pickerScroll_ > 0.5f) solid(pickerList_.x, pickerList_.y, pickerList_.w, 1.0f, 1.0f, 1.0f, 1.0f, 0.10f);
  if (pickerScroll_ < pickerMaxScroll_ - 0.5f) solid(pickerList_.x, pickerList_.y + pickerList_.h - 1.0f, pickerList_.w, 1.0f, 1.0f, 1.0f, 1.0f, 0.10f);
  /* ---- the line above the buttons and the buttons, at the bottom left */
  fuente_ = regular;
  ly = y + h - bottom + 14.0f;
  for (const std::string &l : foot) {
    text(l, x + pad, ly, 12.5f, dim[0], dim[1], dim[2], 0.95f);
    ly += 18.0f;
  }
  const float by = y + h - 52.0f;
  float bx = x + pad;
  if (!p.main.empty()) {
    pickerMain_ = {bx, by, std::max(120.0f, textWidth(p.main, 14.0f) + 40.0f), 34.0f};
    const bool hov = pickerMain_.inside(mx_, my_);
    mask9(pickerMain_, 0, 4.0f, canal(hov ? pal_.fuerteHov : pal_.fuerte, 0), canal(hov ? pal_.fuerteHov : pal_.fuerte, 1), canal(hov ? pal_.fuerteHov : pal_.fuerte, 2), 1.0f);
    text(p.main, pickerMain_.x + 0.5f * pickerMain_.w, by + 8.0f, 14.0f, 1.0f, 1.0f, 1.0f, 1.0f, true);
    bx += pickerMain_.w + 12.0f;
  }
  if (!p.skip.empty()) {
    pickerSkip_ = {bx, by, std::max(92.0f, textWidth(p.skip, 14.0f) + 40.0f), 34.0f};
    const bool hov = pickerSkip_.inside(mx_, my_);
    mask9(pickerSkip_, 0, 4.0f, canal(hov ? pal_.controlHov : pal_.control, 0), canal(hov ? pal_.controlHov : pal_.control, 1), canal(hov ? pal_.controlHov : pal_.control, 2), 1.0f);
    text(p.skip, pickerSkip_.x + 0.5f * pickerSkip_.w, by + 8.0f, 14.0f, ink[0], ink[1], ink[2], hov ? 1.0f : 0.88f, true);
  }
  fuente_ = font;
}

void Hud::dibujaCuadroFps(float xDer, float ph, bool compacta, bool docked, const float accent[3], const float ink[4],
                          const float dim[4], float y0) {
  cuadroFps_ = {};
  /* (v1.17) rows: the FPS ones (if there is a game) and then what was chosen to be watched in the box's tile; each one with
     its label and its values in columns (the number in white, the unit small and grey, as always) */
  struct Seg { std::string num, uni; };
  struct Fila { std::string rot; std::vector<Seg> segs; };
  std::vector<Fila> filas;
  const bool dlss = st_.fpsModo == 1;
  // A missed depth frame must not move the rest of the counter.
  const bool depthSlot = dlss || (st_.fpsModo == 2 && !st_.pastilla2D);
  char nj[16], nc[16];
  std::snprintf(nj, sizeof nj, "%d", (int)std::lround(st_.fpsJuego));
  std::snprintf(nc, sizeof nc, "%d", (int)std::lround(st_.fpsCapa));
  const std::string depthValue = dlss ? std::string(nc) : "—";
  /* (v1.18) with MAKO's counter, its three rows instead of Juego and Capa, which are the same real ones (Rodolfo: «pon
     reales generados y en pantalla») */
  /* (v1.18) with the counter, what was measured; without DLSS and with the frame time chosen, what reaches the screen split
     with the multiplier of the game's MAKO profile (without generation, all real) */
  /* (v1.27) Rodolfo: «cualquier modo debe mostrarlos si se activa framegen, solo debe mostrarse el del juego si se
     desactiva». The count no longer asks for the frame time or the 3D to be chosen: with MAKO generating in the game it
     comes out in all the modes (with DLSS, the real ones are the layer's and the generated ones the rest of those that
     arrive; without it, what arrives split with the multiplier), and without generation, the game's alone */
  /* (v1.38) and with the game paused (at 0 frames) too: the rows came and went once per second. MEASURED in Rodolfo's log of
     30 Nov, 02:09: 0 to 1 frames arriving and the box going from 132 to 154 points high and back */
  const bool cuentaMedida = st_.fg.medida || st_.fg.reales > 0.5f;
  const bool genera = st_.fg.enJuego && st_.fg.puesta && st_.fg.multiplicador > 1;
  /* without the game's count (opened with a layer earlier than 1.27) and in adaptive mode, what arrives cannot be split
     with the multiplier: those that arrive come out, nothing more */
  const bool cuentaEstimada = !cuentaMedida && genera && (dlss || (st_.fpsModo == 2 && !st_.fg.adaptativa));
  const bool deVideo = st_.fpsModo == 3;
  const bool cuenta = deVideo || cuentaMedida || cuentaEstimada;
  float cReales = st_.fg.reales, cGenerados = st_.fg.generados;
  if (deVideo) {   /* the video's frames and, with the generation on, the generated ones shown */
    cReales = st_.fpsJuego, cGenerados = st_.fpsCapa;
  } else if (cuentaEstimada) {
    if (dlss) cReales = st_.fpsJuego, cGenerados = std::max(0.0f, st_.fg.enPantalla - st_.fpsJuego);
    else cReales = st_.fpsJuego / (float)st_.fg.multiplicador, cGenerados = st_.fpsJuego - cReales;
  }
  /* (v1.18) the styles (State::fpsEstilo). The pill, the square and the compact ones are only for the FPS: a main figure
     (what reaches the screen) and, next to it, where it comes from (real + generated, or the layer's with DLSS) */
  /* (v1.40) over a video (fpsModo 3) too: until here it was always the basic one, whatever style was chosen (Rodolfo, with
     both in front: «los preview de los estilos no hacen match, arregla los modos»). Without what is watched, as before */
  const int estilo = st_.fpsEstilo;
  const bool generando = cuenta && cGenerados > 0.5f;
  /* (2.6.17) what is on screen: with MAKO, its real and generated ones together; with Weft, the pictures the viewer showed, as
     filling to the refresh shows only some of the real ones (a game at 30 on a CRT at 75: 30 real, 60 generated, 75 on screen) */
  const bool hasScreenTotal = st_.fg.screenTotal >= 0.0f;
  const float onScreen = hasScreenTotal ? st_.fg.screenTotal : st_.fg.screenConfirmed ? st_.fg.enPantalla : st_.fg.weftLive && !deVideo && st_.fg.enPantalla > 0.5f ? st_.fg.enPantalla : cReales + cGenerados;
  const long generatedLabel = deVideo || st_.fg.screenConfirmed
      ? videofps::roundedGenerated(onScreen, cReales) : std::lround(cGenerados);
  if (docked || (estilo >= 1 && estilo <= 3)) {
    if (st_.fpsModo == 0 && !cuenta) return;
    char nP[16], nR[16], nG[16];
    std::snprintf(nP, sizeof nP, "%d", (int)std::lround(hasScreenTotal ? onScreen : deVideo && generando ? st_.fg.enPantalla : cuenta ? onScreen : st_.fpsJuego));
    std::snprintf(nR, sizeof nR, "%d", (int)std::lround(cReales));
    std::snprintf(nG, sizeof nG, "%ld", generatedLabel);
    const float fr = Hud::canal(pal_.barra, 0), fg = Hud::canal(pal_.barra, 1), fb = Hud::canal(pal_.barra, 2);
    // One passive readout shared by the pill and the frame-generation header.
    // Keep a stable width across two and three digits. Never reserve pointer input.
    if (docked) {
      const float labelWidth = textWidth("FPS", 10.5f);
      const float numWidth = std::max(textWidth("888", 16.f), textWidth(nP, 16.f));
      const float w = std::ceil(13 + numWidth + 5 + labelWidth + 13);
      if (xDer - w < 4) return;
      cuadroFps_ = {xDer - w, y0, w, ph};
      drawPlaybackCard(cuadroFps_, accent, ph * 0.5f);
      const float end = xDer - 13 - labelWidth;
      text(nP, end - 5 - textWidth(nP, 16), y0 + (ph - 19) * 0.5f, 16, ink[0], ink[1], ink[2], 1);
      text("FPS", end, y0 + (ph - 12) * 0.5f, 10.5f,
           mezcla(accent[0], 1, 0.34f), mezcla(accent[1], 1, 0.34f), mezcla(accent[2], 1, 0.34f), 1);
      return;
    }
    /* (v1.40) lighter than the mode's accent; the blue was forced to 1, and the amber and the red came out pink */
    const float light[3] = {std::min(1.0f, accent[0] + 0.22f), std::min(1.0f, accent[1] + 0.25f), std::min(1.0f, accent[2] + 0.22f)};
    const char *headlineLabel = hasScreenTotal ? idioma::tr("Total en pantalla") : "fps";
    if (estilo == 3) {   /* compact: one line against the top */
      const std::string det = generando ? std::string(nR) + " + " + nG : (depthSlot ? depthValue + " " + idioma::tr("mapas/s") : std::string());
      const float tam = 14.0f, chico = 10.5f, alto = 30.0f;
      const float numberWidth = std::max(textWidth("888", tam), textWidth(nP, tam));
      const float detailWidth = det.empty() ? 0.0f : 10.0f + std::max(textWidth(det, chico),
          textWidth(generando ? std::string("888 + 888") : std::string("888 ") + idioma::tr("mapas/s"), chico));
      const float w = 10.0f + numberWidth + 4.0f + textWidth(headlineLabel, chico) + detailWidth + 10.0f;
      const float bx = xDer - w;
      if (bx < 8.0f) return;
      cuadroFps_ = {bx, y0, w, alto};
      drawPlaybackCard(cuadroFps_, accent, 15);
      float x = bx + 10.0f;
      text(nP, x + numberWidth - textWidth(nP, tam), y0 + 6.0f, tam, ink[0], ink[1], ink[2], ink[3]);
      x += numberWidth + 4.0f;
      text(headlineLabel, x, y0 + 8.5f, chico, dim[0], dim[1], dim[2], dim[3]);
      x += textWidth(headlineLabel, chico) + 10.0f;
      if (!det.empty()) text(det, x, y0 + 8.5f, chico, light[0], light[1], light[2], 0.95f);
      drawFpsHint();
      return;
    }
    if (estilo == 2) {   /* square: the large figure, «fps» below and, if frames are generated, where they come from */
      const std::string det = generando ? std::string(nR) + " + " + nG : std::string();
      const float lado = 80.0f, bx = xDer - lado, cx = bx + lado * 0.5f;
      if (bx < 8.0f) return;
      cuadroFps_ = {bx, y0, lado, lado};
      drawPlaybackCard(cuadroFps_, accent);
      mask9({cx - 13, y0 + 4, 26, 3}, 0, 1.5f, accent[0], accent[1], accent[2], 0.95f);
      text(nP, cx, y0 + (det.empty() ? 16.0f : 9.0f), 28.0f, ink[0], ink[1], ink[2], ink[3], true);
      const float labelSize = 11.0f * std::min(1.0f, (lado - 8.0f) / std::max(1.0f, textWidth(headlineLabel, 11.0f)));
      text(headlineLabel, cx, y0 + (det.empty() ? 50.0f : 42.0f), labelSize, dim[0], dim[1], dim[2], dim[3], true);
      if (!det.empty()) text(det, cx, y0 + 59.0f, 10.5f, light[0], light[1], light[2], 0.95f, true);
      drawFpsHint();
      return;
    }
    /* like the pill: a bar of its height, the main figure in a tile of the accent's blue (like the mode's) and the others
       in dark tiles (like the drop-down's) */
    struct Tesela { std::string num, rot; bool acento; };
    std::vector<Tesela> ts;
    ts.push_back({nP, headlineLabel, true});
    /* (3.0.12) and the generated frames' share of what is shown (lsfg-vk-experimental's policy matrix reports it: the more of them,
       the more any artifact is on screen) */
    const int shareNow = (int)std::lround(100.0f * cGenerados / std::max(1.0f, cReales + cGenerados));
    if (generando)
      ts.push_back({nR, idioma::tr("Reales"), false}), ts.push_back({nG, idioma::trf("Generados · {} %", {std::to_string(shareNow)}), false});
    else if (depthSlot) ts.push_back({depthValue, idioma::tr("mapas/s"), false});
    const float tamN2 = 15.0f, tamR2 = 11.0f, tAlto = 32.0f, margen = 6.0f, entre = 5.0f;
    ph = 44;
    std::vector<float> anchos;
    float w = margen;
    for (const Tesela &t : ts) {
      float labelWidth = textWidth(t.rot, tamR2);
      if (generando && anchos.size() == 2)
        labelWidth = std::max(labelWidth, textWidth(idioma::trf("Generados · {} %", {"100"}), tamR2));
      anchos.push_back(12.0f + std::max(textWidth("888", tamN2), textWidth(t.num, tamN2)) + 6.0f + labelWidth + 12.0f);
      w += anchos.back() + entre;
    }
    w += margen - entre;
    const float bx = xDer - w, ty = y0 + (ph - tAlto) * 0.5f;
    if (bx < 8.0f) return;
    cuadroFps_ = {bx, y0, w, ph};
    drawPlaybackCard(cuadroFps_, accent, 22);
    float x = bx + margen;
    for (size_t k = 0; k < ts.size(); k++) {
      const Tesela &t = ts[k];
      if (t.acento) mask9({x, ty, anchos[k], tAlto}, 0, 16.0f, std::min(1.0f, accent[0] + 0.10f), std::min(1.0f, accent[1] + 0.12f), std::min(1.0f, accent[2] + 0.10f), 0.95f);
      else mask9({x, ty, anchos[k], tAlto}, 0, 16.0f, std::min(1.0f, fr + 0.07f), std::min(1.0f, fg + 0.08f), std::min(1.0f, fb + 0.11f), 1.0f);
      const float tr_ = t.acento ? 0.04f : ink[0], tg_ = t.acento ? 0.07f : ink[1], tb_ = t.acento ? 0.12f : ink[2];
      const float end = x + 12.0f + std::max(textWidth("888", tamN2), textWidth(t.num, tamN2));
      text(t.num, end - textWidth(t.num, tamN2), ty + 8.0f, tamN2, tr_, tg_, tb_, 1.0f);
      text(t.rot, end + 6.0f, ty + 11.0f, tamR2, t.acento ? 0.04f : dim[0], t.acento ? 0.07f : dim[1],
           t.acento ? 0.12f : dim[2], t.acento ? 0.85f : dim[3]);
      x += anchos[k] + entre;
    }
    drawFpsHint();
    return;
  }
  const bool basico = estilo == 4;
  /* (v1.18) the basic one: with generated frames, the three figures; without them, only the game's */
  if (deVideo) {
    const bool splitVideo = st_.fg.videoInput >= 0.0f || st_.fpsCapa > 0.5f;
    if (splitVideo) {
      if (!basico && st_.fg.videoInput >= 0.0f)
        filas.push_back({idioma::tr(st_.fg.videoWeft ? "Entrada a Weft" : "Entrada a MAKO"),
                         {{std::to_string(std::lround(st_.fg.videoInput)), "fps"}}});
      if (st_.fg.videoWeft && st_.fg.weftProduced >= 0.0f)
        filas.push_back({idioma::tr("Producción de Weft"), {{std::to_string(std::lround(st_.fg.weftProduced)), "fps"}}});
      filas.push_back({idioma::tr(hasScreenTotal ? "Originales en pantalla" : "Originales enviados"), {{nj, "fps"}}});
      filas.push_back({idioma::tr(hasScreenTotal ? "Interpolados en pantalla" : "Interpolados enviados"), {{std::to_string(generatedLabel), "fps"}}});
      if (!hasScreenTotal) filas.push_back({idioma::tr("Total enviado"), {{std::to_string(std::lround(onScreen)), "fps"}}});
    } else if (!hasScreenTotal) {
      filas.push_back({idioma::tr("Captura del visor"), {{nj, "fps"}}});
    }
  } else if (basico && cuenta && !generando && !st_.fg.screenConfirmed) {
    char nb[16];
    std::snprintf(nb, sizeof nb, "%d", (int)std::lround(cReales));
    filas.push_back({idioma::tr("Juego"), {{nb, "fps"}}});
  } else if (st_.fpsModo != 0 && !cuenta) {
    filas.push_back({idioma::tr("Juego"), {{nj, "fps"}}});
    /* (v1.18) with MAKO's frame generation in the game: what reaches the screen. MEASURED with the Vulkan loader: MAKO goes
       below SpatialHub's layer, so «Juego» (the frames the layer sees) are the real ones and the generated ones are only
       seen here, in those that reach the viewer through the capture */
    if (!hasScreenTotal && dlss && st_.fg.enJuego && st_.fg.puesta && st_.fg.enPantalla > 0.5f && st_.fg.reales <= 0.5f) {
      char np[16];
      std::snprintf(np, sizeof np, "%d", (int)std::lround(st_.fg.enPantalla));
      filas.push_back({idioma::tr("En pantalla"), {{np, "fps"}}});
    }
  }
  const bool nativeGeneration = st_.fg.gameGeneratedFps > 0.5f;
  if (!deVideo && nativeGeneration)
    filas.push_back({idioma::tr("Generados en el juego"), {{std::to_string(std::lround(st_.fg.gameGeneratedFps)), "fps"}}});
  if (!deVideo && st_.fg.gameOutputFps >= 0.0f &&
      (nativeGeneration || (st_.fg.gameSimulationFps >= 0.0f && st_.fg.gameOutputFps > st_.fg.gameSimulationFps + 2.0f)))
    filas.push_back({idioma::tr("Salida del juego"), {{std::to_string(std::lround(st_.fg.gameOutputFps)), "fps"}}});
  /* (v1.18) with MAKO's counter (the layer above MAKO and the counter below, like vkDaedalus's): the game's frames and
     those MAKO generates, each second */
  size_t productionRow = filas.size();
  if (!deVideo && cuenta && (st_.fg.screenConfirmed || !(basico && !generando))) {
    if (st_.fg.screenConfirmed && st_.fpsModo != 0) filas.push_back({idioma::tr("Juego"), {{nj, "fps"}}});
    productionRow = filas.size();
    char nr[16], ng[16];
    std::snprintf(nr, sizeof nr, "%d", (int)std::lround(cReales));
    std::snprintf(ng, sizeof ng, "%ld", generatedLabel);
    filas.push_back({st_.fg.screenConfirmed ? idioma::tr("En pantalla sin interpolar") : idioma::tr("Reales"), {{nr, "fps"}}});
    filas.push_back({st_.fg.screenConfirmed ? idioma::tr("En pantalla interpolados") : idioma::tr("Generados"), {{ng, "fps"}}});
    /* and the sum, what comes out of MAKO (Rodolfo: «no me da la cuenta»): with x3, each real one is three on screen, one
       real and two generated */
    char nt[16];
    std::snprintf(nt, sizeof nt, "%d", (int)std::lround(onScreen));
    if (!hasScreenTotal) filas.push_back({st_.fg.screenConfirmed ? idioma::tr("Total en pantalla") : idioma::tr("En pantalla"), {{nt, "fps"}}});
    if (st_.fg.screenConfirmed && st_.fg.viewerLatencyMs >= 0.0f) {
      char latency[24];
      std::snprintf(latency, sizeof latency, "%.1f", st_.fg.viewerLatencyMs);
      filas.push_back({idioma::tr("Latencia del visor"), {{latency, "ms"}}});
    }
  }
  if (hasScreenTotal) {
    const auto fps = std::to_string(std::lround(onScreen));
    filas.push_back({idioma::tr("Total en pantalla"), {{fps, "fps"}}});
  }
  if (!basico && !deVideo)
    for (const State::FilaMonitor &m : st_.monitor) {
      Fila f{m.rotulo, {}};
      for (const auto &v : m.valores) f.segs.push_back({v.first, v.second});
      filas.push_back(f);
    }
  if (filas.empty()) return;
  /* (v1.18) «Nativa»: the game's own depth (its buffer, or the one it gives DLSS). Before, it said «DLSS» */
  const std::string titulo = dlss ? neuralSourceLabel(true, st_.neuralAt)
                             : (st_.fpsModo == 0 && cuenta ? std::string("MAKO")
                                                           : st_.fpsModo == 2 && st_.pastilla2D
                                                                 ? std::string("ShaderHub")   /* (v1.27) there is no model there */
                                                                 : std::string(idioma::tr(st_.fpsModo == 2 ? "Modelo de serie" : "Monitor")));
  const float tamR = 12.0f, tamN = 14.0f, tamF = 10.5f, borde = 14.0f, hueco = 10.0f;
  float wRot = 0.0f;
  size_t nCol = 0;
  for (const Fila &f : filas) wRot = std::max(wRot, textWidth(f.rot, tamR)), nCol = std::max(nCol, f.segs.size());
  std::vector<float> wNum(nCol, textWidth("000", tamN)), wUni(nCol, 0.0f);
  for (const Fila &f : filas)
    for (size_t j = 0; j < f.segs.size(); j++)
      wNum[j] = std::max(wNum[j], textWidth(f.segs[j].num, tamN)), wUni[j] = std::max(wUni[j], textWidth(f.segs[j].uni, tamF));
  float wCols = 0.0f;
  for (size_t j = 0; j < nCol; j++) wCols += wNum[j] + 4.0f + wUni[j] + (j + 1 < nCol ? hueco : 0.0f);
  const std::string maps = depthValue + " " + idioma::tr("mapas/s");
  const float heading = depthSlot
      ? std::max(textWidth(neuralSourceLabel(true, st_.neuralAt), 10.0f), textWidth(idioma::tr("Modelo de serie"), 10.0f)) +
            14.0f + std::max(textWidth(std::string("888 ") + idioma::tr("mapas/s"), 10.0f), textWidth(maps, 10.0f))
      : textWidth(titulo, 10.0f);
  const float bw = std::max(borde + wRot + 14.0f + wCols + borde, basico ? 0.0f : borde + heading + borde);
  /* (v1.18) the basic one, without a title: the rows start at the top and the height is its own, not the pill's */
  const float paso = compacta ? 18.0f : 22.0f, y1 = basico ? 8.0f : (compacta ? 27.0f : 31.0f);
  if (basico) ph = 0.0f;
  // GPU production can exceed the number of distinct presentations.
  // Only add this game row if it fits the existing table's columns.
  if (!deVideo && st_.fg.weftProduced >= 0.0f && nCol > 0) {
    const std::string label = idioma::tr("Producción de Weft");
    const auto rate = std::to_string(std::lround(st_.fg.weftProduced));
    const float bottom = y0 + y1 + paso * float(filas.size() + 1) + 7.0f;
    if (bottom <= float(H_) / sc_ && textWidth(label, tamR) <= bw - 2.0f * borde - 14.0f - wCols &&
        textWidth(rate, tamN) <= wNum[0] && textWidth("fps", tamF) <= wUni[0])
      filas.insert(filas.begin() + productionRow, Fila{label, {{rate, "fps"}}});
  }
  const float alto = std::max(ph, y1 + paso * (float)filas.size() + 7.0f);
  const float bx = xDer - bw;
  if (bx < 8.0f) return;
  cuadroFps_ = {bx, y0, bw, alto};
  drawPlaybackCard(cuadroFps_, accent, basico ? 15 : 18);
  if (!basico) {
    const float titleY = y0 + (compacta ? 7.0f : 10.0f);
    text(titulo, bx + borde, titleY, 10.0f, mezcla(accent[0], 1, 0.24f), mezcla(accent[1], 1, 0.24f), mezcla(accent[2], 1, 0.24f), 1);
    if (depthSlot) text(maps, xDer - borde - textWidth(maps, 10.0f), titleY, 10.0f, dim[0], dim[1], dim[2], dim[3]);
    solid(bx + borde, y0 + y1 - 5, bw - 2 * borde, 1, accent[0], accent[1], accent[2], 0.23f);
  }
  for (size_t i = 0; i < filas.size(); i++) {
    /* a single row (the FPS without DLSS), half way up as before */
    const float y = filas.size() == 1 ? y0 + y1 + (alto - y1 - 23) * 0.5f : y0 + y1 + paso * (float)i;
    text(filas[i].rot, bx + borde, y + 1.5f, tamR, dim[0], dim[1], dim[2], dim[3]);
    float x = bx + bw - borde - wCols;
    for (size_t j = 0; j < nCol; j++) {
      if (j < filas[i].segs.size()) {
        const Seg &sg = filas[i].segs[j];
        text(sg.num, x + wNum[j] - textWidth(sg.num, tamN), y, tamN, ink[0], ink[1], ink[2], ink[3]);
        text(sg.uni, x + wNum[j] + 4.0f, y + 3.0f, tamF, dim[0], dim[1], dim[2], dim[3]);
      }
      x += wNum[j] + 4.0f + wUni[j] + hueco;
    }
  }
  drawFpsHint();
}

Hud::Paleta Hud::paleta() const {
  const auto mode = st_.virtualTheme() ? marca::Palette::VirtualHub : st_.controllerAccent ? marca::palette(*st_.controllerAccent)
      : marca::palette(st_.sin3D || st_.pastilla2D, st_.sinRedPanel || st_.rendimiento,
                       (st_.panel || st_.ask) ? st_.oemPanel : st_.depthSource == depthmem::kOem,
                       !st_.panel && !st_.ask && st_.dlssLive);
  switch (mode) {
    case marca::Palette::VirtualHub:
      return {0x9AA7B4u, 0x56616Du, 0x65727Fu, 0x2A3038u, 0x0B0D10u, 0x12161Au, 0x101318u, 0x1B2027u, 0x171B21u,
              0x21272Fu, 0x292F38u, 0x39414Au, 0x444E59u, 0x606C79u, 0x0C0F13u};
    case marca::Palette::ShaderHub:
      return {0xF2666Eu, 0xC8323Cu, 0xD8424Cu, 0x3C1D20u, 0x0F0809u, 0x170F10u, 0x120B0Cu, 0x261617u, 0x1D1112u,
              0x2B191Bu, 0x372023u, 0x4C2D31u, 0x533338u, 0x74474Du, 0x100A0Bu};
    case marca::Palette::Oem:
      return {0xB57CF8u, 0x7C3AD6u, 0x8C4AE6u, 0x2E1F47u, 0x0B080Fu, 0x120E18u, 0x0E0B13u, 0x211A2Cu, 0x18131Fu,
              0x251C32u, 0x30243Fu, 0x3F304Fu, 0x4A3A5Cu, 0x675080u, 0x0C0911u};
    case marca::Palette::Performance:
      return {0xDEAA7Cu, 0xB87A3Au, 0xC88A4Au, 0x3A2E22u, 0x0E0B08u, 0x15110Du, 0x110E0Bu, 0x231C15u, 0x1B1611u,
              0x282018u, 0x32281Eu, 0x463A2Eu, 0x4C4034u, 0x6A5A48u, 0x0F0C09u};
    case marca::Palette::Dlss:
      return {0x92C94Fu, 0x588629u, 0x689639u, 0x24371Au, 0x090F07u, 0x11180Du, 0x0D120Au, 0x1A2814u, 0x141E10u,
              0x20301Bu, 0x283B22u, 0x384C31u, 0x425A39u, 0x587750u, 0x0A1008u};
    case marca::Palette::SpatialHub:
      return {0x66B8FFu, 0x2F6FDEu, 0x3F7FEEu, 0x1C2A42u, 0x090B0Fu, 0x0F1218u, 0x0C0F14u, 0x18202Bu, 0x141920u,
              0x1B2430u, 0x22303Fu, 0x2E3A4Au, 0x38465Au, 0x506276u, 0x0A0D12u};
  }
  return {};
}

/* the accent of the viewer's pill and FPS box: the network's blue, the performance mode's amber, DLSS's green, the OEM mode's
   purple or ShaderHub's red */
void Hud::pillAccent(float out[3]) const {
  const auto accent = st_.virtualTheme() ? marca::kVirtualHubAccent : st_.controllerAccent.value_or(marca::accent(st_.pastilla2D || st_.sin3D,
      st_.rendimiento || ((st_.panel || st_.ask) && st_.sinRedPanel),
      (st_.panel || st_.ask) ? st_.oemPanel : st_.depthSource == depthmem::kOem, st_.dlssLive));
  std::copy(accent.begin(), accent.end(), out);
}

void Hud::cursorAccent(float out[3]) const {
  pillAccent(out);
}

/* (v1.38) the FPS box as it is seen, next to its tile's menu. (v1.40) Really the same: drawn where the viewer draws it (the
   corner of the screen), with its accent and its row pitch, and then taken next to the menu
   at the size it has on the screen. With a session open, with the viewer's own figures (`previewLive`); otherwise, sample
   ones with frames being generated, so that every figure shows */
void Hud::drawFpsPreview(const Rect &menu) {
  const auto fg = st_.fg;
  const auto rows = st_.monitor;
  const Rect box = cuadroFps_, clip = recorte_;
  const float fj = st_.fpsJuego, fc = st_.fpsCapa, slide = desplazY_;
  const int mode = st_.fpsModo, style = st_.fpsEstilo, font = fuente_;
  const bool pill2D = st_.pastilla2D, clipped = hayRecorte_;
  const State::FpsLive &live = st_.previewLive;
  st_.fg = State::Fg();
  if (live.on) {
    st_.fg = live.fg;
    st_.fpsJuego = live.game, st_.fpsCapa = live.layer, st_.fpsModo = live.mode, st_.pastilla2D = live.pill2D;
  } else {
    st_.fg.reales = st_.fg.generados = 60.0f;
    st_.fg.enPantalla = 120.0f;
    if (live.mode == 3) {
      st_.fg.videoInput = 60.0f;
      st_.fg.videoWeft = true;
      st_.fg.screenTotal = 120.0f;
      st_.fg.screenConfirmed = true;
    }
    st_.fpsJuego = 60.0f, st_.fpsCapa = live.mode == 3 ? 60.0f : 0.0f, st_.fpsModo = live.mode, st_.pastilla2D = st_.sin3D;
  }
  st_.fpsEstilo = st_.previewStyle, st_.monitor = st_.previewRows;
  desplazY_ = 0.0f;
  fuente_ = hayBarlow_ ? 1 : 0;
  cuadroFps_ = {-10.0f, -10.0f, 0.0f, 0.0f};
  const float vw = (float)W_ / sc_, vh = (float)H_ / sc_;
  recorte_ = {0.0f, 0.0f, vw, vh}, hayRecorte_ = true;   /* what goes off the edge of the screen is not seen there either */
  float accent[3];
  pillAccent(accent);
  const float ink[4] = {0.93f, 0.94f, 0.96f, 1.0f}, dim[4] = {0.68f, 0.70f, 0.74f, 0.90f};
  const size_t first = v_.size();
  dibujaCuadroFps(vw, 56.0f, true, false, accent, ink, dim);
  hayRecorte_ = clipped, recorte_ = clip;
  if (v_.size() > first) {
    float x0 = 1e30f, x1 = -1e30f, y1 = 0.0f;
    for (size_t i = first; i < v_.size(); i++)
      x0 = std::min(x0, v_[i].x), x1 = std::max(x1, v_[i].x), y1 = std::max(y1, v_[i].y);
    /* the viewer measures itself in physical pixels (x2 on 4K) and the panel in the desktop's logical ones */
    const float viewerScale = live.scale > 0.25f ? live.scale : std::max(1.0f, std::min(2.0f, (float)H_ / 1080.0f));
    const float k = viewerScale / sc_, w = (x1 - x0) * k / sc_, h = y1 * k / sc_, gap = 16.0f, head = 26.0f;
    float left = menu.x - gap - w;   /* to the left of the menu; without room there, to the right */
    if (left < 8.0f) left = std::max(8.0f, std::min(menu.x + menu.w + gap, vw - 8.0f - w));
    const float y = std::max(8.0f, std::min(menu.y, vh - 8.0f - h - head));
    for (size_t i = first; i < v_.size(); i++)
      v_[i].x = left * sc_ + (v_[i].x - x0) * k, v_[i].y = (y + head + slide) * sc_ + v_[i].y * k;
    desplazY_ = slide;
    const std::string label = idioma::tr("Vista previa");
    const float lw = textWidth(label, 12.0f) + 16.0f, lx = left + w - lw;
    mask9({lx, y, lw, 22.0f}, 0, 6.0f, Hud::canal(pal_.barra, 0), Hud::canal(pal_.barra, 1), Hud::canal(pal_.barra, 2), 0.94f);
    text(label, lx + 8.0f, y + 4.5f, 12.0f, dim[0], dim[1], dim[2], dim[3]);
  }
  desplazY_ = slide, fuente_ = font;
  cuadroFps_ = box;
  st_.fg = fg, st_.monitor = rows, st_.pastilla2D = pill2D;
  st_.fpsJuego = fj, st_.fpsCapa = fc, st_.fpsModo = mode, st_.fpsEstilo = style;
}

/* (v1.18) ShaderBeam's debug view: the box with the figures and the verdict, and on each side of the line, which part is
   which. The interface is painted after the beam: this does not flicker */
/* (v1.25) Rodolfo: «la vista de depuracion en shaderbeam se ve mal». Remade: the box in two columns (the figures on the
   left, the verdict on the right with its headline large and in its colour), with larger letters, and everything inside
   what the panel leaves visible (`zona`) and following the line, which is now dragged */
void Hud::dibujaDepuraHaz(int vw, int vh, const float ink[4], const float dim[4]) {
  const State::HazDepura &d = st_.hazDepura;
  const float fr = Hud::canal(pal_.barra, 0), fg = Hud::canal(pal_.barra, 1), fb = Hud::canal(pal_.barra, 2);
  const bool hayZona = d.zona[2] > 0.01f && d.zona[3] > 0.01f;
  const float zx = hayZona ? d.zona[0] * (float)vw : 0.0f, zy = hayZona ? d.zona[1] * (float)vh : 0.0f;
  const float zw = hayZona ? d.zona[2] * (float)vw : (float)vw, zh = hayZona ? d.zona[3] * (float)vh : (float)vh;
  const float tamT = 11.0f, tamR = 13.0f, tamN = 14.0f, tamV = 13.5f, tamG = 17.0f, borde = 16.0f, paso = 22.0f, pasoV = 19.0f;
  const std::string titulo = idioma::tr("SHADERBEAM · DEPURACIÓN");
  float wRot = 0.0f, wVal = 0.0f;
  for (const auto &f : d.filas) wRot = std::max(wRot, textWidth(f.first, tamR)), wVal = std::max(wVal, textWidth(f.second, tamN));
  const float anchoIzq = std::max(wRot + 22.0f + wVal, textWidth(titulo, tamT));
  /* the verdict, split in lines that fit its column */
  const float anchoDer = std::max(260.0f, std::min(360.0f, zw - 32.0f - anchoIzq - 3.0f * borde));
  std::vector<std::string> ver;
  {
    std::string renglon, palabra;
    auto cierra = [&] {
      if (palabra.empty()) return;
      const std::string prueba = renglon.empty() ? palabra : renglon + " " + palabra;
      if (!renglon.empty() && textWidth(prueba, tamV) > anchoDer) ver.push_back(renglon), renglon = palabra;
      else renglon = prueba;
      palabra.clear();
    };
    for (char c : d.veredicto) {
      if (c == ' ') cierra();
      else palabra.push_back(c);
    }
    cierra();
    if (!renglon.empty()) ver.push_back(renglon);
  }
  const float cv[3][3] = {{0.45f, 0.86f, 0.52f}, {0.98f, 0.76f, 0.30f}, {1.0f, 0.42f, 0.38f}};
  const float *c = cv[std::clamp(d.nivel, 0, 2)];
  const float altoIzq = 30.0f + paso * (float)d.filas.size(), altoDer = 40.0f + pasoV * (float)ver.size();
  const float bw = borde + anchoIzq + borde + borde + anchoDer + borde, alto = 12.0f + std::max(altoIzq, altoDer) + 12.0f;
  const float bx = zx + 16.0f, by = zy + zh - alto - 16.0f;
  mask9({bx, by, bw, alto}, 1, 10.0f, fr, fg, fb, 0.95f);
  /* on the left, the figures */
  text(titulo, bx + borde, by + 14.0f, tamT, 1.0f, 0.62f, 0.20f, 1.0f);
  float y = by + 12.0f + 30.0f;
  for (const auto &f : d.filas) {
    text(f.first, bx + borde, y + 1.0f, tamR, dim[0], dim[1], dim[2], dim[3]);
    text(f.second, bx + borde + anchoIzq - textWidth(f.second, tamN), y, tamN, ink[0], ink[1], ink[2], ink[3]);
    y += paso;
  }
  /* on the right, the verdict: its headline in a lozenge of its colour and below what happens and what to do */
  const float dx = bx + borde + anchoIzq + borde;
  mask9({dx, by + 12.0f, 1.0f, alto - 24.0f}, 1, 0.0f, dim[0], dim[1], dim[2], 0.25f);
  const float tx = dx + borde;
  if (!d.titular.empty()) {
    const float wt = textWidth(d.titular, tamG) + 26.0f;
    mask9({tx, by + 12.0f, wt, 30.0f}, 1, 15.0f, c[0], c[1], c[2], 0.20f);
    text(d.titular, tx + 13.0f, by + 12.0f + (30.0f - tamG) * 0.5f, tamG, c[0], c[1], c[2], 1.0f);
  }
  y = by + 12.0f + 40.0f;
  for (const std::string &r : ver) {
    text(r, tx, y, tamV, ink[0], ink[1], ink[2], 0.92f);
    y += pasoV;
  }
  /* the signs on each side of the line, below the bars' band: if they do not fit on their side, they do not come out */
  if (!d.split) return;   /* (v1.70) */
  const std::string sin = idioma::tr("sin ShaderBeam"), con = idioma::tr("con ShaderBeam");
  const float tamL = 14.0f, hl = 28.0f, ly = d.banda[1] * (float)vh + 8.0f, cx = d.raya * (float)vw;
  const float ws = textWidth(sin, tamL) + 24.0f, wc = textWidth(con, tamL) + 24.0f;
  if (cx - 10.0f - ws > zx + 4.0f) {
    mask9({cx - 10.0f - ws, ly, ws, hl}, 1, 14.0f, fr, fg, fb, 0.94f);
    text(sin, cx - 10.0f - ws + 12.0f, ly + (hl - tamL) * 0.5f, tamL, dim[0], dim[1], dim[2], 1.0f);
  }
  if (cx + 10.0f + wc < zx + zw - 4.0f) {
    mask9({cx + 10.0f, ly, wc, hl}, 1, 14.0f, fr, fg, fb, 0.94f);
    text(con, cx + 22.0f, ly + (hl - tamL) * 0.5f, tamL, 1.0f, 0.62f, 0.20f, 1.0f);
  }
}

/* (v1.18) the frame generation menu: like vkDaedalus's, this game's MAKO profile (see mako.h), or the videos' generation. With
   something that does not allow it (no MAKO, no game), in grey and the footer says why. (v1.69) It comes out of the right edge of
   the screen, at the height it was touched, as a vertical panel against it (edge_menu.h): each row is its label and its buttons
   below. Before, it hung from the FPS box, by its arrow.
   (2.6.17) Over a game it asks first WHERE the frames are generated: in the viewer (Weft: live, however the game was launched) or
   in the game (MAKO FG or LSFG through MAKO's layer: only what the launch allows, launch_decision.h). Below it, the chosen one's
   section alone. What cannot be turned on in the game as it runs is not offered as if it could: its controls go in grey, are kept
   for the next launch and say so in their card. Every option has its card; the pointer's glow is tinted with each one's colour */
void Hud::dibujaMenuFg(int vw, int vh, const float accent[3], const float ink[4], const float dim[4]) {
  for (auto &fila : fgOpc_)
    for (Rect &r : fila) r = {-10.0f, -10.0f, 0.0f, 0.0f};
  for (auto &fila : fgCan_)
    for (bool &can : fila) can = false;
  menuFg_ = fgHelp_ = {-10.0f, -10.0f, 0.0f, 0.0f};
  fgShown_ = fgMenuShown() ? anima(clv(95), st_.menuFg ? 1.0f : 0.0f, st_.menuFg ? 0.060f : 0.045f, 1.0f, 0.0f) : 0.0f;
  if (!fgMenuShown()) {
    fgWasOpen_ = false;
    return;
  }
  const int font = fuente_;
  fuente_ = hayBarlow_ ? 1 : 0;
  /* Both edges share the cursor grab, hit testing, gamepad focus and close timer.
     Only the game can expose the distributor. Keep the normal FG menu on the right. */
  if (st_.gpu.left) {
    const auto &gpu = st_.gpu;
    const float w = std::min(410.0f, (float)vw - 12.0f), pad = 16.0f, inner = w - 2 * pad;
    const int rows = 2 + int(gpu.neural) + int(gpu.beam);
    const float row = std::clamp(std::floor(((float)vh - 122.0f) / rows), 43.0f, 67.0f);
    const float h = 106.0f + row * rows, top = std::max(0.0f, ((float)vh - h) * 0.5f);
    const float x = layout[hudlayout::Gpu].custom ? 0.f : -w * (1.0f - fgShown_) * (1.0f - fgShown_);
    if (st_.menuFg || layout[hudlayout::Gpu].custom) menuFg_ = {x, top, w, h};
    const float alpha = alfaGlobal_;
    alfaGlobal_ *= fgShown_ * launcherAway_;
    drawPlaybackCard({x, top, w, h}, accent);
    drawPlaybackIcon({x + pad, top + 10, 28, 28}, icoChip_, accent);
    textoCabe(idioma::tr("Distribuidor de carga entre tarjetas"), x + pad + 37, top + 14, 15.5f, inner - 99,
              ink[0], ink[1], ink[2], 1);
    mask9({x + w - pad - 52, top + 12, 52, 23}, 0, 11.5f, accent[0], accent[1], accent[2], 0.14f);
    text("2 GPU", x + w - pad - 26, top + 16, 12.0f, mezcla(accent[0], 1, 0.36f), mezcla(accent[1], 1, 0.36f),
         mezcla(accent[2], 1, 0.36f), 1.0f, true);
    float y = top + 48.0f;
    std::string help;
    const auto buttons = [&](int id, const std::string &title, const std::string &note, int selected,
                             const std::vector<std::string> &names, bool allowOther, const std::string &tip) {
      const float noteW = std::min(textWidth(note, 11.0f), inner * 0.58f);
      textoCabe(title, x + pad, y, 13.0f, inner - noteW - 8, ink[0], ink[1], ink[2], 1.0f);
      if (!note.empty()) textoCabe(note, x + w - pad - noteW, y + 1, 11.0f, noteW, dim[0], dim[1], dim[2], dim[3]);
      const float bw = (inner + 4.0f) / names.size() - 4.0f;
      mask9({x + pad, y + 17, inner, row - 24}, 0, 18, 1, 1, 1, 0.055f);
      for (int k = 0; k < (int)names.size(); ++k) {
        const bool can = !gpu.shield && (k != (int)names.size() - 1 || allowOther) && (id != 15 || !gpu.app.empty()) &&
                         !(id == 13 && k == 1 && (!gpu.split || gpu.viewerMoved)) &&
                         !(id == 13 && k != 0 && !gpu.gamePlugin) && !(id == 14 && k == 1 && gpu.beamPinned) && !(id == 12 && k == 1 && gpu.viewerMoved);
        const Rect box{x + pad + k * (bw + 4), y + 17.0f, bw, row - 24.0f};
        const bool hover = box.inside(mx_, my_) || (st_.pad && !st_.padPointer && st_.padHit == int(HitFgOpcion0) + id * 8 + k);
        if (hover) help = tip;
        if (st_.menuFg) fgOpc_[id][k] = box, fgCan_[id][k] = can;
        const bool picked = selected == k;
        const uint64_t key = (uint64_t)(id * 8 + k);
        const float focus = realce(clv(192, key), hover && can);
        const float selectedAmount = anima(clv(193, key), picked ? 1.0f : 0.0f, 0.050f);
        const float inset = box.h >= 30 ? 3.0f : 1.0f;
        drawPlaybackChoice({std::round(box.x + inset), box.y + inset, std::round(box.w - 2 * inset), box.h - 2 * inset},
                           accent, selectedAmount, focus, can ? 1.0f : 0.42f);
        const auto label = [&](const std::string &s, float size, float dy) {
          const float width = std::min(bw - 12.0f, textWidth(s, size));
          textoCabe(s, box.x + (bw - width) * 0.5f, box.y + box.h * 0.5f + dy, size, width + 0.5f,
                    ink[0], ink[1], ink[2], !can ? (picked ? 0.76f : 0.42f) : picked || hover ? 1.0f : 0.82f);
        };
        const std::string card = id == 13 && k ? (k == 1 ? gpu.viewerName : gpu.gameName) : std::string();
        if (card.empty()) label(names[k], 12.0f, -7.0f);
        else if (box.h < 30.0f) label(names[k] + " · " + card, 11.0f, -6.0f);
        else {
          label(names[k], 10.5f, -14.0f);
          label(card, 12.0f, -1.0f);
        }
      }
      y += row;
    };
    const std::string autoName = idioma::tr("Automático");
    const std::vector<std::string> cards{autoName, gpu.output, gpu.other};
    buttons(12, "Weft", gpu.activeWeft, gpu.weft, cards, gpu.wholeAllowed,
            idioma::tr("Weft cambia en vivo sin mover Neural. En automático evita enviar cuadros de vuelta al juego."));
    if (gpu.neural) buttons(13, idioma::tr("Renderizado neuronal"),
                            !gpu.activeNeural.empty() ? gpu.activeNeural : gpu.gameConfirmed ? idioma::tr("Este juego") : idioma::tr("GPU del juego según el perfil"),
                            !gpu.gamePlugin && !gpu.activeNeural.empty() ? 1 : gpu.model,
                            {autoName, idioma::tr("En el visor"), idioma::tr("En el juego")}, !gpu.app.empty() && !gpu.viewerOnly,
                            idioma::tr("Neural usa el visor o la tarjeta del juego si su complemento está activo."));
    if (gpu.beam) buttons(14, "ShaderBeam", idioma::tr("Al volver a abrir el visor"), gpu.shader, cards, true,
                          idioma::tr("ShaderBeam se mueve con todo el visor. Usar la otra tarjeta añade copias por cada refresco."));
    buttons(15, "ReShade", idioma::tr("Se aplica al volver a abrir el juego"), gpu.effects,
            {gpu.viewerName.empty() ? std::string(idioma::tr("En el visor")) : std::string(idioma::tr("En el visor")) + " · " + gpu.viewerName,
             gpu.gameName.empty() ? std::string(idioma::tr("Inyectar en el juego")) : std::string(idioma::tr("En el juego")) + " · " + gpu.gameName}, !gpu.direct,
            idioma::tr("Solo los efectos compatibles pueden pasar al juego. Los que usan la profundidad del visor se quedan aquí."));
    if (gpu.shield) help = idioma::tr("Escudo activo. Solo se usa el visor. Si el juego ya estaba abierto, reinícialo.");
    if (help.empty() && gpu.weftFallback) help = idioma::tr("Weft sigue en la GPU del visor. La otra tarjeta no está lista o los cuadros no llegan a tiempo.");
    if (help.empty() && !gpu.notice.empty()) help = gpu.notice;
    if (help.empty()) help = idioma::tr("Weft cambia en vivo sin mover Neural. En automático evita enviar cuadros de vuelta al juego.");
    solid(x + pad, y + 1, inner, 1, 1, 1, 1, 0.09f);
    y += 7;
    for (const auto &line : renglones(help, 11.5f, inner)) {
      if (y + 13.0f > top + h - 4.0f) break;
      text(line, x + pad, y, 11.5f, dim[0], dim[1], dim[2], dim[3]);
      y += 14.0f;
    }
    alfaGlobal_ = alpha;
    fuente_ = font;
    fgWasOpen_ = false;
    return;
  }
  /* (3.0.12) with «Juegos (por defecto)» chosen as the scope, the rows show and edit the games' default (fg_defaults.h) */
  State::Fg g = st_.fg;
  const bool shield = !g.video && (g.outsideOnly || st_.gpu.shield);
  if (shield) {
    g.scope = 0;
    g.pendingWhy = 0;
    if (g.modelo != 2) g.puesta = false;
    g.modelo = 2;
    g.mako = false;
  }
  const bool defaultsScope = !g.video && !g.exe.empty() && g.scope == 1;
  if (defaultsScope) {
    g.modelo = g.defModel <= 1 ? 2 : g.defModel == 3 ? 0 : 1, g.puesta = g.defOn, g.multiplicador = g.defMult, g.mailbox = g.defPresent == 1, g.jit = g.defPresent == 2;
    g.neural = g.defaultNeural;
    g.objetivo = g.defTarget, g.adaptiveFps = g.defaultAdaptiveFps, g.blocked = 0, g.weftLive = false, g.weftJit = false;
  }
  /* (v1.18) over a video: the videos' generation, which is the viewer's and not MAKO's */
  const bool deVideo = g.video;
  /* (2.6.17) Weft (weft.h) generates in the viewer, with or without MAKO: a game's menu no longer needs MAKO to come out */
  const fgmenu::Choices choices{g.mako, g.generador, g.lsfg};
  const bool showModels = choices.selector(deVideo);
  if (!showModels && !deVideo && g.modelo != 2) g.puesta = false;
  if (!showModels && deVideo && g.videoModelo == 0) g.videoPuesta = false;
  const bool weft = !showModels || (deVideo ? g.videoModelo != 0 : g.modelo == 2);
  /* (3.0.12) the models by their full names (Rodolfo: «dales también el nombre completo entre paréntesis»): the short one on the
     button, the full one on its second line and in its help */
  const std::string weftName = "Weft", weftFull = idioma::tr("generación de cuadros de SpatialHub");
  const std::string makoFull = idioma::tr("generación de cuadros de MAKO Renderer"), lsfgFull = "Lossless Scaling Frame Generation";
  /* on a CRT Weft fills to the refresh, always: the multiplier does not apply and Mailbox is not for it */
  /* Only a beam spread over multiple refreshes overrides Weft pacing. */
  const bool crtFills = g.fillRefresh && !g.beamOn;
  /* Adaptive keeps its own goal. Neither its power nor its presentation needs a manual multiplier. */
  const int weftTarget = !weft ? 0 : crtFills ? 1 : std::max(0, std::min(3, deVideo ? g.videoObjetivo : g.objetivo));
  const bool weftFills = weft && !g.beamOn && (crtFills || weftTarget == 1 || weftTarget == 2);
  const bool vale = deVideo || !g.weftKey().empty();
  /* MAKO's or Lossless Scaling's generation cannot be turned on in this game as it runs (it was launched without MAKO, or
     through gamescope's WSI layer): what is chosen in its section is kept for the next launch */
  const bool deferred = !deVideo && vale && !weft && g.mako && g.blocked != 0;
  struct Fila {
    int id;                    /* its row in fgOpc_ (aplicarFg's): 0 generation, 1 model, 2 multiplier...; kFgWhere, where; -1, a section's name */
    std::string rot;
    std::vector<std::string> opc;
    int elegida;
    std::vector<std::string> help = {};    /* (2.6.17) what each option is, in a card next to the menu while the pointer (the mouse's or the gamepad's) is on it */
    std::vector<int> code = {};            /* the option each button sends (aplicarFg's `k`); empty: its place */
    std::vector<std::string> notes = {};   /* a second, smaller line in each button: then they go one per line, and taller */
    std::string tag = {};                  /* a few words at the right of the label: when, or why not */
    int tone = 0;                          /* whose colour: 0 the viewer's (the accent), 1 the game's (warm), 2 none (the tag in grey) */
    bool power = false;                    /* (2.7.5) the first button is generation's power: red off, its colour on */
    bool on = false;                       /* and generation is on: `elegida` (the multiplier kept) is lit only then */
  };
  /* (2.6.17) the ways of presenting, said: Weft's are the viewer's own swapchain (fg_pacing.h); MAKO's, the game's */
  const std::vector<std::string> weftPresentHelp = {
      idioma::tr("Un cuadro por refresco, en orden: lo más fluido y sin cortes; puede añadir algo de latencia. Es lo que se usa siempre en un CRT, y con ShaderBeam cuando reparte cada cuadro del CRT en varios refrescos."),
      weftFills ? idioma::tr("Rellenando hasta el refresco no se usa: Mailbox puede dejar un refresco sin cuadro nuevo, y en un CRT eso se nota mucho. Para bajar la latencia sin perder un cuadro por refresco está «Justo a tiempo».")
                : idioma::tr("El visor no espera al refresco y enseña siempre el cuadro más reciente: menos latencia, pero puede saltarse un cuadro generado si dos llegan juntos. Si la pantalla no lo ofrece, se usa FIFO."),
      idioma::tr("FIFO, pero el visor espera hasta el último momento seguro antes de cada refresco para tomar el cuadro más reciente y la posición de la cabeza: un cuadro por refresco con menos latencia. Si el margen se queda corto se repite un refresco, y entonces lo amplía solo.")};
  /* (2.6.17) and the rest of what there is to choose, said too */
  const std::string lsfgHelp = idioma::tr("LSFG (Lossless Scaling Frame Generation), dentro del juego con la capa de MAKO: hace falta tener Lossless Scaling en Steam. Solo en Linux.");
  const std::string makoHelp = idioma::tr("MAKO FG (generación de cuadros de MAKO Renderer), dentro del juego con su capa; en los vídeos, con su programa aparte. Solo en Linux.");
  const std::string weftHelp = idioma::tr("Weft (generación de cuadros de SpatialHub), la recomendada: el generador propio del visor. Trabaja con lo capturado, sin meter nada en el juego, y es el que podrá ir en Windows.");
  const std::string autoHelp = idioma::tr("Automático elige el generador por ti: hoy es Weft (generación de cuadros de SpatialHub). Es lo predeterminado.");
  const std::string multHelp = idioma::tr("x2 genera un cuadro entre cada dos de verdad; x3, dos; x4, tres. Más multiplicador, más cuadros inventados entre los de verdad.");
  const std::vector<std::string> paceHelp = {
      idioma::tr("Tantos cuadros por cada cuadro de verdad (x2 a x4), repartidos en su intervalo."),
      idioma::tr("Un cuadro para cada refresco de la pantalla, hecho para ese instante, venga el juego al ritmo que venga. Va algo más de un cuadro del juego por detrás."),
      idioma::tr("Lo mismo para uno de cada dos refrescos: la mitad del ritmo de la pantalla."),
      idioma::tr("Ajusta el límite de FPS con − y +. Al máximo, el objetivo sigue el refresco de la pantalla. Solo se aplica en Adaptativo.")};
  const std::vector<std::string> makoPresentHelp = {
      idioma::tr("MAKO presenta en orden, un cuadro por refresco, pida lo que pida el juego: lo más fluido. Vale al volver a abrir el juego."),
      idioma::tr("MAKO presenta el cuadro más reciente sin esperar al refresco: menos latencia, y puede saltarse cuadros. Vale al volver a abrir el juego.")};
  /* (2.6.17) why the game's generation waits for the next launch, as the game was found (launchdecision::Blocked) */
  /* (3.2.18) with the reason the viewer found for this run of the game (fg_next_launch.h): gamescope's HDR, Neural Forge, the WSI
     layer alone, or no MAKO in it */
  const bool forgeAvailable = forgepresence::available();
  const std::string pendingWhy = g.pendingWhy ? std::string(idioma::tr(fgnext::reason(fgnext::whyOf(g.pendingWhy)))) : std::string();
  const std::string relaunchHelp =
      !pendingWhy.empty() ? pendingWhy + " " + idioma::tr("Lo que elijas aquí se guarda para ese inicio.")
      : g.blocked == 2 && !forgeAvailable ? idioma::tr("Este juego se abrió por la capa WSI de Gamescope, incompatible con MAKO. Lo que elijas aquí se aplicará al volver a abrir el juego.")
      : g.blocked == 2 ? idioma::tr("Este juego se abrió por la capa de gamescope (así van Weft, Neural Forge y el HDR de gamescope), y MAKO nunca va con ella. Lo que elijas aquí se guarda y vale al volver a abrir el juego.")
                     : idioma::tr("Este juego se abrió sin MAKO, y MAKO solo entra al abrir el juego. Lo que elijas aquí se guarda y vale al volver a abrir el juego.");
  /* (3.2.18) and where it can never run (a 32-bit game, MAKO's 64-bit layer): its button in grey, with why */
  const std::string neverWhy = g.never ? std::string(idioma::tr(fgnext::reason(fgnext::Why::Game32))) : std::string();
  const std::string noMultHelp =
      crtFills ? idioma::tr("No aplica en esta pantalla (un CRT): Weft rellena siempre hasta su refresco, y cada refresco tiene su cuadro venga el juego al ritmo que venga.")
                    : idioma::tr("No aplica con el ritmo «Refresco»: Weft hace un cuadro para cada refresco (o para uno de cada dos), no tantos por cada cuadro de verdad.");
  const std::string crtPaceHelp = idioma::tr("En un CRT el ritmo es siempre su refresco: un refresco sin cuadro nuevo se ve como un tirón.");
  const std::string scopeHelp = idioma::tr("Este juego: lo elegido aquí vale solo para él («propio»). Juegos (por defecto): lo que siguen los juegos sin elección propia, en vivo.");
  const std::string weftOnHelp = idioma::tr("Weft genera en el visor desde ya: no hace falta volver a abrir el juego ni nada dentro de él.");
  const std::string whenRelaunch = idioma::tr("al volver a abrir el juego"), notApplied = idioma::tr("no aplica");
  /* (v1.18) without a card row: MAKO does not generate on one other than the game's («Cross-GPU Frame Generation is
     unsupported», its documents). The flow and performance mode rows went (the viewer tried those two by itself, fgauto.h) and
     came back in 1.48 */
  std::vector<Fila> filas;
  /* (1.98) nothing that depends on MAKO without it (Rodolfo: «que no haya multiplicador sin mako, no tiene sentido, que nada que dependa de mako
     este sin mako, solo con el»): the videos' generation is MAKO FG's, and a game's, MAKO's with something to generate with */
  const bool makoGenerates = deVideo ? g.generador : g.mako && (g.generador || g.lsfg);
  const bool generates = weft || makoGenerates;
  /* Weft's own rows, the same over a game and over a video: how it presents, what its output keeps to and the multiplier, always
     there (a row that comes and goes would move what is under the pointer); what does not apply says so */
  // A presentation fallback changes the queue, not the manual multiplier.
  const bool beamFifo = weft && g.beamHoldsFifo && !weftFills;
  const std::string presentTag = beamFifo && (deVideo ? g.videoMailbox && !g.videoJit : g.mailbox && !g.jit) ? idioma::tr("FIFO por ShaderBeam")
                                 : g.weftJitDown                                                     ? idioma::tr("parado: va como FIFO")
                                                                                                     : std::string();
  const std::string weftMultHelp = idioma::tr("Tantos cuadros por cada cuadro de verdad (x2 a x6), repartidos en su intervalo.");
  /* (2.7.5) one row: generation's power button where x0 was, and x2 to x6 (Rodolfo: «en vez de on/off para la generación, muestra x2
     x3 x4 x5 y x6 pero agrega el botón de encendido donde estaría el x0»; «ahorra la primer fila y pone los números en la misma»).
     The power button turns generation off and on keeping the multiplier; an xN turns it on at that one. Every row sends aplicarFg's
     codes, the video's too: 0 the power button, m - 1 for xm */
  const std::string powerHelp = idioma::tr("Enciende o apaga la generación sin perder el multiplicador elegido. Elegir un multiplicador también la enciende.");
  std::vector<std::string> multNames{""}, multHelps{powerHelp}, noMultHelps{powerHelp};
  std::vector<int> multCodes{0};
  for (int m = 2; m <= fgpacing::kWeftMost; m++)
    multNames.push_back("x" + std::to_string(m)), multHelps.push_back(weftMultHelp), noMultHelps.push_back(noMultHelp), multCodes.push_back(m - 1);
  std::vector<std::string> weftPaceHelp = paceHelp;
  weftPaceHelp[0] = weftMultHelp;
  auto weftRows = [&](int paceRow, int present, int mult, bool on, const std::string &onHelp) {
    std::vector<std::string> helps = weftFills ? noMultHelps : multHelps;
    if (on && !onHelp.empty()) helps[0] += " " + onHelp;
    Fila row{2, idioma::tr("Generación"), multNames, weftFills ? -1 : std::clamp(mult - 1, 1, fgpacing::kWeftMost - 1), helps, multCodes, {},
             weftFills ? notApplied : std::string(), 2};
    if (weftTarget == 3 || crtFills) {
      row.opc = {""}; row.code = {0}; row.elegida = -1;
      row.help = {idioma::tr("Enciende o apaga la generación automática.")};
      if (crtFills) row.tag = idioma::tr("prioridad a los originales");
      else if (!g.beamOn && weftlimit::maximum(g.hzPantalla)) {
        const int limit = weftlimit::display(deVideo ? g.videoAdaptiveFps : g.adaptiveFps, g.hzPantalla);
        row.tag = idioma::tr("Límite de FPS");
        row.opc = {"", "-", std::to_string(limit) + " FPS", "+"};
        row.code = {0, weftlimit::minus, -1, weftlimit::plus};
        row.help.resize(4, paceHelp[3]);
      }
    }
    row.power = true, row.on = on;
    filas.push_back(row);   /* first: on or off, then how it presents and keeps time */
    filas.push_back({6, idioma::tr("Presentación"), {"FIFO", "Mailbox", idioma::tr("Justo a tiempo")}, beamFifo && present == 1 ? 0 : present, weftPresentHelp, {}, {}, presentTag, 2});
    filas.push_back({paceRow, idioma::tr("Ritmo de salida"), {idioma::tr("Multiplicador"), idioma::tr("Refresco"), std::string(idioma::tr("Refresco")) + " / 2", idioma::tr("Adaptativo")}, weftTarget,
                     crtFills ? std::vector<std::string>{crtPaceHelp, crtPaceHelp, crtPaceHelp, crtPaceHelp} : weftPaceHelp, {}, {},
                     crtFills ? idioma::tr("fijo en un CRT") : g.beamOn ? idioma::tr("no aplica con ShaderBeam") : "", 2});   /* (3.0.6) as fgpacing::route */
    if (!deVideo) {
      const std::string help = idioma::tr("Con Weft activo, el visor ajusta solo la resolución interna de Neural Render. Al apagar esta opción se usa la resolución elegida en Efectos.");
      const std::string targetsHelp = idioma::tr("Cada opción indica una cantidad de píxeles equivalente en 16:9. Debajo ves el tamaño aproximado que procesaría el modelo con tu imagen. La salida del juego conserva su resolución.");
      Fila neural{0, "", {idioma::tr("Optimizar Neural Render con Weft"), idioma::tr(g.neuralExpanded ? "Ocultar" : "Avanzado")}, -1,
                  {help, g.neural.automatic ? targetsHelp : help}, {weftneural::toggle, weftneural::expand}};
      neural.power = true, neural.on = g.neural.automatic;
      filas.push_back(neural);
      if (g.neural.automatic && g.neuralExpanded) {
        Fila targets{0, idioma::tr("Resolución interna de Neural Render con Weft"), {}, -1};
        for (int code = weftneural::first; code <= weftneural::last; ++code) {
          const int target = weftneural::targets[code - weftneural::first];
          targets.code.push_back(code);
          targets.opc.push_back(std::to_string(target) + "p");
          targets.help.push_back(targetsHelp);
          if (g.neural.target == target) targets.elegida = code - weftneural::first;
          const float scale = weftneural::modelScale(g.neuralWidth, g.neuralHeight, target);
          targets.notes.push_back(scale > 0.f ? std::to_string(std::lround(g.neuralWidth * scale)) + " × " +
                                                 std::to_string(std::lround(g.neuralHeight * scale)) : "");
        }
        filas.push_back(targets);
      }
    }
  };
  /* MAKO's (in the game, and MAKO FG's host for videos): up to x4; x5 and x6 are there in grey, with why */
  const std::string makoTop = idioma::tr("MAKO llega a x4: x5 y x6 son de Weft");
  auto makoMult = [&](bool on, int mult, int tone) {
    std::vector<std::string> helps(multNames.size(), multHelp);
    helps[0] = powerHelp;
    for (size_t k = 4; k < helps.size(); k++) helps[k] = makoTop;
    Fila row{2, idioma::tr("Generación"), multNames, std::max(1, std::min(3, mult - 1)), helps, multCodes, {}, "", tone};
    row.power = true, row.on = on;
    filas.push_back(row);
  };
  if (deVideo) {
    /* (2.6.17) who generates: MAKO FG (its host) or Weft; and, with Weft, how the viewer presents */
    /* (3.0.12) Automático (Weft) first and the default, then Weft, then MAKO FG's host; the codes stay aplicarFg's (0 MAKO, 1 Weft, 2 auto) */
    filas.push_back({-1, idioma::tr("VÍDEOS (POR DEFECTO)"), {}, -1, {}, {}, {}, idioma::tr("todos los vídeos"), 0});
    if (showModels) {
      filas.push_back({1, idioma::tr("Modelo"), {std::string(idioma::tr("Automático")) + " (Weft)", weftName, "MAKO FG"}, g.videoModelo == 2 ? 0 : g.videoModelo == 1 ? 1 : 2,
                       {autoHelp, weftHelp, makoHelp}, {2, 1, 0}, {idioma::tr("recomendado"), weftFull, makoFull}});
    }
    if (weft) weftRows(5, g.videoJit ? 2 : g.videoMailbox && !weftFills ? 1 : 0, g.videoMult, g.videoPuesta, {});
    else if (generates) makoMult(g.videoPuesta, g.videoMult, 0);
    /* (v1.18) and its upscaling (reescala.h; Rodolfo: «si se puede que tambien se puedan reescalar los videos desde
       aqui») */
    filas.push_back({3, idioma::tr("Reescalado"), {idioma::tr("Apagado"), idioma::tr("Encendido")}, g.reescala ? 1 : 0});
    /* (v1.23) and to which resolution (Rodolfo, with this menu in front: «mete la opcion de reescalado a otras resoluciones
       aqui tambien en los videos»): the Reescalado tab's. In grey without the upscaling: (v1.69) always there, because a row that
       comes out would move what is under the mouse */
    filas.push_back({4, idioma::tr("Resolución final"), {idioma::tr("Pantalla"), "1080p", "1440p", "4K", "6K", "8K"}, g.reescalaFinal});
  } else if (vale && defaultsScope) {
    /* (3.0.12) the games' default (fg_defaults.h): its model, and the chosen one's rows, as the game's below */
    filas.push_back({kFgScope, idioma::tr("Ajustes de"), {idioma::tr("Este juego"), idioma::tr("Juegos (por defecto)")}, 1, {scopeHelp, scopeHelp}, {}, {}, "", 2});
    if (showModels) {
      filas.push_back({kFgDefaultModel, idioma::tr("Modelo por defecto"), {std::string(idioma::tr("Automático")) + " (Weft)", weftName, "MAKO FG", "LSFG"}, g.defModel,
                       {autoHelp, weftHelp, makoHelp, lsfgHelp}, {}, {idioma::tr("recomendado"), weftFull, makoFull, lsfgFull}, idioma::tr("en vivo"), 2});
    }
    if (weft) weftRows(3, g.jit ? 2 : g.mailbox && !weftFills ? 1 : 0, g.multiplicador, g.puesta, {});
    else makoMult(g.puesta, g.multiplicador, 1);
  } else if (vale) {
    /* (3.0.12) whose settings these are: this game's, or the games' default */
    if (!shield) {
      filas.push_back({kFgScope, idioma::tr("Ajustes de"), {idioma::tr("Este juego"), idioma::tr("Juegos (por defecto)")}, 0, {scopeHelp, scopeHelp}, {}, {},
                       g.propio ? idioma::tr("propio") : idioma::tr("sigue al por defecto"), 2});
      if (!shield && g.propio) filas.push_back({kFgBackToDefault, "", {idioma::tr("Volver al por defecto")}, -1, {idioma::tr("Este juego deja lo suyo y sigue a «Juegos (por defecto)».")}, {}, {}, "", 2});
      /* (2.6.17) where: the viewer, live; or the game, as the launch allows */
      if (showModels) {
        filas.push_back({kFgWhere, idioma::tr("Dónde se generan los cuadros"), {std::string(idioma::tr("En el visor")) + " · Weft", std::string(idioma::tr("En el juego")) + " · MAKO FG / LSFG"}, weft ? 0 : !shield && g.mako ? 1 : -1,
                         {weftHelp + " " + idioma::tr("Se enciende y se apaga en vivo, se haya abierto el juego como se haya abierto."),
                          g.never ? neverWhy :
                          std::string(idioma::tr("MAKO FG o Lossless Scaling generan dentro del juego, con la capa de MAKO. MAKO solo entra al abrir el juego y nunca va con la capa de gamescope: dentro de gamescope, el juego presenta entonces por Xwayland.")) +
                              (g.mako && g.blocked != 0 ? " " + relaunchHelp : std::string())},
                         {},
                         {idioma::tr("recomendado · en vivo, sin tocar el juego"),
                          shield ? idioma::tr("Escudo activo. Solo se usa el visor. Si el juego ya estaba abierto, reinícialo.") : !g.mako ? idioma::tr("hace falta MAKO, que no está instalado") : g.never ? idioma::tr("no se puede: juego de 32 bits, MAKO de 64")
                          : g.blocked != 0 ? idioma::tr("se aplica al volver a abrir el juego") : idioma::tr("en vivo: MAKO ya está en este juego")}});
      }
    }
    if (weft) {
      filas.push_back({-1, std::string(idioma::tr("EN EL VISOR")) + " · WEFT", {}, -1, {}, {}, {}, idioma::tr("en vivo"), 0});
      weftRows(3, g.jit ? 2 : g.mailbox && !weftFills ? 1 : 0, g.multiplicador, g.puesta, weftOnHelp);
    } else if (g.mako && !shield) {
      /* the section's name says when its rows hold; live, only the two MAKO takes at launch say it */
      const std::string when = deferred ? std::string() : whenRelaunch;
      /* (3.2.18) what waits says so by name: «pendiente», until the game is opened again */
      filas.push_back({-1, std::string(idioma::tr("EN EL JUEGO")) + " · MAKO", {}, -1, {}, {}, {},
                       deferred ? (g.pendingWhy ? std::string(idioma::tr("pendiente · siguiente inicio")) : whenRelaunch) : std::string(idioma::tr("en vivo")), 1});
      filas.push_back({1, idioma::tr("Modelo"), {"LSFG", "MAKO FG"}, g.modelo == 0 ? 0 : 1, {lsfgHelp, makoHelp}, {}, {}, when, 1});
      if (generates) {
        makoMult(g.puesta, g.multiplicador, 1);   /* (v1.53) x0 = off, with MAKO in the game; (2.7.5) the power button now */
        /* (v1.48) the flow and the performance mode by hand again: the test that chose them took too long (Rodolfo: «el test de
           framegen tarda mucho, trae de vuelta las opciones manuales») */
        static const int kFlow[4] = {50, 75, 85, 100};   /* aplicarFg's */
        int flow = 0;
        for (int k = 1; k < 4; k++)
          if (std::abs(g.flujo - kFlow[k]) < std::abs(g.flujo - kFlow[flow])) flow = k;
        filas.push_back({3, idioma::tr("Flujo"), {"50 %", "75 %", "85 %", "100 %"}, flow, {}, {}, {}, "", 1});
        filas.push_back({4, idioma::tr("Modo rendimiento"), {idioma::tr("No"), idioma::tr("Sí")}, g.rendimiento ? 1 : 0, {}, {}, {}, "", 1});
        // Row 6 controls presentation. Row 5 belongs to video pacing.
        filas.push_back({6, idioma::tr("Presentación"), {"FIFO", "Mailbox"}, g.mailbox ? 1 : 0, makoPresentHelp, {}, {}, when, 1});
      }
      /* (3.2.18) «Cerrar y aplicar» (close_and_apply.h) where the game is Steam's: the game and Steam close, what waits is applied
         and both open again. Two presses: the first one says what it does */
      if (deferred && g.pendingWhy && !g.appid.empty())
        filas.push_back({kFgCloseApply, idioma::tr("Para tenerlo ya"), {g.closeArmed ? idioma::tr("Pulsa otra vez para cerrar el juego") : idioma::tr("Cerrar y aplicar")}, -1,
                         {idioma::tr("Cierra el juego y Steam como lo hace «Detener» de Steam, aplica lo pendiente y los vuelve a abrir. Guarda la partida antes.")}, {}, {}, "", 1});
    }
    /* (v1.27) MAKO's pacing, always adaptive (Rodolfo, with x4 in Stray and in Raji: «estoy teniendo tirones de raton /
       cursor en el juego, afecta a la camara», «recuerdo que framegen solia servir»). MEASURED with vkcube inside gamescope
       and the counter: fixed x4, 19 real + 56 generated at 75 Hz and 41 + 124 at 165 Hz (the game, held back to refresh /
       4); adaptive, 50 + 25 and 60 + 105 with a game of 50 and of 60. Without a row to choose (Rodolfo: «haz lo que
       consideres para hacerlo mas simple»): what is turned on or chosen here is left adaptive, and a fixed profile from
       elsewhere is said in the footer */
  }
  const auto codeOf = [](const Fila &f, size_t k) { return k < f.code.size() ? f.code[k] : (int)k; };
  auto disponible = [&](const Fila &f, size_t k) {
    const int id = f.id, code = codeOf(f, k);
    if (id == 0 && code >= weftneural::toggle)
      return !deVideo && weft && (code == weftneural::toggle || g.neural.automatic);
    if (shield && id == kFgScope) return false;
    if (id == kFgWhere) return showModels && (code == 0 || (!shield && !g.never));   // Viewer-only protection
    if (id == kFgScope || id == kFgBackToDefault || id == kFgCloseApply) return true;   /* (3.0.12) */
    if (id == kFgDefaultModel) return code <= 1 || (g.mako && (code == 2 ? g.generador : g.lsfg));
    if (id == 2 && code == 0) return true;                                /* (2.7.5) the power button, always */
    if (weft && id == 2 && weftTarget == 3 && !g.beamOn)
      return weftlimit::enabled(deVideo ? g.videoAdaptiveFps : g.adaptiveFps, g.hzPantalla, code);
    if (weft && id == 2) return !weftFills && weftTarget != 3;                               /* «no aplica» */
    if (!weft && id == 2) return code <= 3;                               /* (2.7.5) MAKO: up to x4 */
    if (weft && id == (deVideo ? 5 : 3)) return !crtFills || code == 1;   /* a CRT: its refresh, always (not with ShaderBeam, 3.0.6) */
    if (id == 6 && code == 1 && weftFills) return false;   /* (2.6.17) a CRT, and filling to the refresh: FIFO, plain or just in time */
    /* (2.7.x) ShaderBeam over several refreshes per CRT frame: FIFO. (3.0.6) The pair is option_conflicts.h's */
    if (id == 6 && code == 1 && !optconflict::check(optconflict::State().set(optconflict::kBeamMultiRefresh, beamFifo), optconflict::kWeftMailbox).allowed) return false;
    if (deVideo) return id == 1 ? code != 0 || g.generador : id != 4 || g.reescala;
    return id != 1 || (g.mako && (code == 0 ? g.lsfg : g.generador));
  };
  /* the line below the rows: with a game, what was adjusted by itself; with a video, what its upscaling does */
  const std::string renglon = deVideo ? (g.reescala ? g.reescalaDicho : std::string()) : weft ? std::string() : g.automatico;
  const bool renglonAuto = vale && !renglon.empty();
  const float mw = std::min(352.0f, (float)vw - 12), pad = 16, inner = mw - 2 * pad, tam = 12, gap = 3;
  // Leave room for the pill and size the rows before deciding how much footer text fits.
  const float edge = 8, line = 16;
  const float reserved = st_.overlayOn ? pillPanel_.y + pillPanel_.h : 0.0f;
  const float available = vh - reserved - 2 * edge;
  const bool dense = available < 850, tight = available < 690;
  const float buttonH = tight ? 24 : dense ? 26 : 30, tallH = tight ? 36 : dense ? 40 : 44;
  const float labelH = tight ? 15 : dense ? 16 : 19, sectionH = dense ? 26 : 30;
  float after = dense ? 6 : 11;
  /* up to four buttons in a row; more (the videos' final resolution), in rows of three; the ones with two lines, one per row */
  auto neuralTargets = [](const Fila &f) { return f.id == 0 && !f.code.empty() && f.code[0] == weftneural::first; };
  auto perRow = [&](const Fila &f) { return neuralTargets(f) ? f.opc.size() : !f.notes.empty() ? (size_t)1 : f.power ? f.opc.size() : f.opc.size() > 4 ? (size_t)3 : std::max<size_t>(1, f.opc.size()); };
  auto rowsOf = [&](const Fila &f) { return (f.opc.size() + perRow(f) - 1) / perRow(f); };
  auto heightOf = [&](const Fila &f) { return neuralTargets(f) && !f.notes.front().empty() ? 58.f : f.notes.empty() ? buttonH : tallH; };
  auto tall = [&](const Fila &f) { return f.id < 0 ? sectionH : (f.rot.empty() ? 0.f : labelH) + (heightOf(f) + gap) * (float)rowsOf(f) - gap + 6.0f + after; };
  /* (2.6.17) Weft at work, in three figures: what comes, what it makes and what each one costs */
  const bool tiles = weft && vale && !defaultsScope;   /* (3.0.12) the default has no figures of its own */
  const float tileH = 46.0f;
  const float tilesTall = labelH + tileH + (g.weftJit ? line + 2 : 0) + (g.weftLive && g.weftShare >= 0.0f ? line + 2 : 0);
  /* (v1.18) without MAKO FG, its button below the options (Rodolfo: «offer an install button»): it downloads and installs
     it without root (see mako.h); while downloading, the same button is the progress bar */
  const bool installProgress = !shield && !deVideo && !weft && g.mako && g.instalando;
  std::string pie = shield && g.virtualProfile.empty() ? idioma::tr("Escudo activo. Solo se usa el visor. Si el juego ya estaba abierto, reinícialo.") : g.aviso;
  if (pie.empty() && defaultsScope) pie = scopeHelp;   /* (3.0.12) */
  if (pie.empty() && !deVideo && vale && !weft && g.mako && forgeAvailable && g.launchNeuralForge && g.enGamescope)
    pie = idioma::tr("Con Neural Forge, generar en el juego obliga a presentar por Xwayland, donde su captura se midió a 2–3 cuadros por segundo en un juego. Weft genera en el visor y deja al juego en la capa de gamescope.");
  /* (3.2.18) what waits for the next launch stays said while it waits, after whatever the last touch said: the reason, what was
     turned off for it and comes back by itself, and that Weft goes on meanwhile */
  if (deferred && g.pendingWhy && !defaultsScope) {
    pie = (g.aviso.empty() ? std::string() : g.aviso + (g.aviso.back() == '.' ? " " : ". ")) + (g.closeArmed ? std::string() : pendingWhy);
    if (g.heldHdr && !g.closeArmed) pie += std::string(" ") + idioma::tr("El HDR queda apagado en este juego mientras MAKO genere en él, y vuelve solo después.");
    if (g.weftKeeps && !g.closeArmed) pie += std::string(" ") + idioma::tr("Mientras, Weft sigue generando en el visor hasta que cierres el juego.");
    if (forgeAvailable && g.launchNeuralForge && g.enGamescope && !g.closeArmed)
      pie += std::string(" ") + idioma::tr("Con Neural Forge, generar en el juego obliga a presentar por Xwayland, donde su captura se midió a 2–3 cuadros por segundo en un juego. Weft genera en el visor y deja al juego en la capa de gamescope.");
  }
  if (pie.empty() && deferred) pie = relaunchHelp;
  if (pie.empty() && weft && !g.fillRefresh && !g.beamOn && weftTarget == 3) pie = paceHelp[3];   /* (3.0.12) */
  if (pie.empty() && weft && !g.fillRefresh && !g.beamOn && weftTarget != 0 && weftTarget != 3)
    pie = idioma::tr("Ritmo «Refresco»: Weft hace un cuadro para cada refresco de la pantalla (o para uno de cada dos), en su instante exacto, sea cual sea el ritmo del juego o del vídeo. La sincronización adaptativa sigue apagada, como en todo el 3D.");
  if (pie.empty() && weftFills)
    pie = std::string(idioma::tr("En esta pantalla (un CRT) Weft rellena hasta su refresco: cada refresco tiene su cuadro, el de verdad si le toca y si no uno generado para ese instante. No hay multiplicador que elegir.")) + " " +
          idioma::tr("Va algo más de un cuadro del juego por detrás: es lo que cuesta que ningún refresco se quede sin el suyo. «Justo a tiempo» recorta la espera de cada refresco.");
  if (pie.empty() && beamFifo && (deVideo ? g.videoMailbox && !g.videoJit : g.mailbox && !g.jit))
    pie = idioma::tr("Mailbox no se usa ahora: ShaderBeam reparte cada cuadro del CRT en varios refrescos, y un cuadro reemplazado le quitaría un trozo de su barrido. Se presenta en FIFO. Con el CRT automático (al refresco de la pantalla) Mailbox sí se usa.");
  /* (3.0.6) Mailbox in grey without being chosen: the reason, in one line (option_conflicts.h) */
  if (pie.empty() && beamFifo && !(deVideo ? g.videoMailbox && !g.videoJit : g.mailbox && !g.jit))
    pie = idioma::tr(optconflict::check(optconflict::State().set(optconflict::kBeamMultiRefresh), optconflict::kWeftMailbox).reason);
  if (pie.empty() && g.weftJitDown)
    pie = idioma::tr("«Justo a tiempo» se ha parado y ahora va como FIFO: sus cuadros no llegaban a su refresco. Vuelve solo cuando las vueltas caben de nuevo.");
  if (pie.empty() && weft)
    pie = !showModels ? weftHelp : idioma::tr("Weft genera los cuadros en el visor, a partir de lo capturado: no necesita MAKO ni nada dentro del juego. Es una prueba: puede fallar en los bordes que se tapan y en los movimientos muy rápidos.");
  if (pie.empty() && deVideo)
    pie = idioma::tr("Los cuadros los genera el visor entre cuadro y cuadro del vídeo (con Movie Mode, ninguno). El reescalado es por shader (FSR 1): sus ajustes, en la pestaña Reescalado del panel.");
  if (pie.empty()) {
    if (!g.mako) pie = idioma::tr("MAKO no está instalado: sin él, los cuadros los puede generar Weft, en el visor.");
    else if (g.instalando)
      pie = idioma::tr("Bajando MAKO FG V1.24 de Hugging Face: cada archivo se comprueba (SHA-256) antes de ponerlo. No pide root.");
    else if (g.weftKey().empty()) pie = idioma::tr("Sin un juego debajo: la generación de cuadros va en el juego, no en el vídeo.");
    else if (g.modelo == 1 && !g.generador) pie = idioma::tr("hace falta MAKO FG, que no está instalado");
    else if (g.modelo == 0 && !g.lsfg) pie = idioma::tr("Lossless Scaling no está en Steam: elige MAKO FG.");
    else if (!g.puesta && g.modoPresenta >= 0 && g.modoPresenta != 2 && g.modoPresenta != 3 && g.hzPantalla > 1.0f)
      pie = idioma::trf("El juego no presenta sincronizado con la pantalla (sin FIFO): a {} Hz puede verse a saltos. En Integraciones, «Límite de FPS» → «Pantalla» lo sincroniza con el máximo de cada pantalla.", {std::to_string((int)std::lround(g.hzPantalla))});   /* (v1.27) */
    else if (!g.enJuego) pie = idioma::tr("MAKO no está cargado en este juego: hay que volver a abrirlo. Lo que elijas se guarda para cuando lo esté.");
    else if (g.modelo == 1 && !g.generadorJuego)
      pie = idioma::tr("MAKO FG está instalado, pero este juego se abrió sin él: vale al volver a abrirlo (Integraciones se lo da con Steam cerrado).");
    else if (g.puesta && !g.adaptativa && g.enGamescope && g.hzPantalla > 1.0f)
      pie = idioma::trf("Ritmo fijo x{}: MAKO deja al juego en {} cuadros de verdad ({} Hz entre {}) y a ese ritmo van la cámara y el ratón. Elige el multiplicador aquí y pasa a adaptativo: el juego da los suyos y MAKO genera solo los que faltan.",
                        {std::to_string(g.multiplicador), std::to_string((int)std::lround(g.hzPantalla / (float)g.multiplicador)),
                         std::to_string((int)std::lround(g.hzPantalla)), std::to_string(g.multiplicador)});
    else if (g.puesta && g.adaptativa)
      pie = idioma::trf("Adaptativo: el juego da los cuadros que puede y MAKO genera los que faltan hasta el refresco de la pantalla, como mucho x{}.",
                        {std::to_string(g.multiplicador)});
    else pie = idioma::tr("Elige el multiplicador, el flujo (más flujo, más calidad y más coste) y el modo rendimiento: quedan en el perfil de MAKO de este juego.");
  }
  const std::string title = idioma::tr(deVideo ? "VÍDEO · GENERACIÓN DE CUADROS Y REESCALADO" : "Generación de cuadros");
  const std::string source = g.weftKey();
  const float header = source.empty() ? 50.0f : tight ? 52.0f : 58.0f;
  const std::vector<std::string> autoLines = renglonAuto ? renglones(renglon, tam, inner) : std::vector<std::string>();
  std::vector<std::string> lineasPie = renglones(pie, 11.5f, inner);
  const auto bodyHeight = [&] {
    float h = header;
    for (const Fila &f : filas) h += tall(f);
    if (tiles) h += tilesTall + after;
    if (installProgress) h += buttonH + after;
    if (renglonAuto) h += labelH + line * (float)autoLines.size() + after;
    return h;
  };
  const float footerPad = 12;
  const float desired = line * (float)lineasPie.size() + footerPad;
  while (after > 3 && bodyHeight() + desired > available) --after;
  const float body = bodyHeight();
  const size_t lines = (size_t)std::max(0.f, std::floor((available - body - footerPad) / line));
  if (!lines) lineasPie.clear();
  else if (lineasPie.size() > lines) lineasPie = helpLines(pie, 11.5f, inner, (int)lines);
  const float alto = body + line * (float)lineasPie.size() + footerPad;
  /* (1.98) where: always in the middle of the screen's height, over a game, a video or in ShaderHub alike (Rodolfo: «que en todas el framegen
     este elegante y a la misma altura»); below the pill if it would go under it */
  if (st_.menuFg && !fgWasOpen_) fgTop_ = 0.5f * ((float)vh - alto);
  if (st_.menuFg && st_.overlayOn && pillPanel_.w > 0.0f) fgTop_ = std::max(fgTop_, pillPanel_.y + pillPanel_.h + edge);
  const float x0 = (float)vw - mw, y0 = std::max(edge, std::min(fgTop_, (float)vh - edge - alto));
  if (st_.menuFg || layout[hudlayout::Frames].custom) menuFg_ = {x0, y0, mw, alto};
  /* (2.6.17) its ground grows and shrinks eased when a section replaces another (the buttons are already in their place) */
  const float shownTall = fgWasOpen_ ? anima(clv(190), alto, 0.060f, 240.0f, alto) : anima(clv(190), alto, 0.001f, 240.0f, alto);
  fgWasOpen_ = st_.menuFg;
  const size_t first = v_.size();
  const float alpha = alfaGlobal_, whole = alpha * fgShown_ * launcherAway_;
  alfaGlobal_ = whole;
  drawPlaybackCard({x0, y0, mw, shownTall}, accent);
  float lit[3];
  // Small labels need a lighter foreground on the red and violet selection fills.
  for (int i = 0; i < 3; i++) lit[i] = mezcla(accent[i], 1, 0.52f);
  /* (2.6.17) each thing's colour: the viewer's is the accent; the game's, warm (what waits for another launch is not the viewer's to give) */
  const float warm[3] = {1.0f, 0.66f, 0.28f}, warmLit[3] = {1.0f, 0.80f, 0.52f};
  const auto tintOf = [&](const Fila &f, size_t k, bool light) -> const float * {
    const bool game = f.id == kFgWhere ? k == 1 : f.tone == 1;
    return game ? (light ? warmLit : warm) : (light ? lit : accent);
  };
  /* the pointer on something: the mouse's, the gamepad's left stick's, or the gamepad's ring */
  const auto over = [&](const Rect &r, int id, int code) {
    return st_.menuFg && (r.inside(mx_, my_) || (st_.pad && !st_.padPointer && id >= 0 && st_.padHit == (int)HitFgOpcion0 + id * 8 + code));
  };
  drawPlaybackIcon({x0 + pad, y0 + (source.empty() ? 10.0f : 13.0f), 30, 30}, icoFg_, accent);
  const float titleX = x0 + pad + 40;
  float titleSpace = inner - 40;
  if (!layout[hudlayout::Fps].custom && st_.menuFg && !st_.overlayOn && cuadroFps() && !st_.ask && !st_.oemAsk) {
    dibujaCuadroFps(x0 + mw - pad, 30, true, true, accent, ink, dim, y0 + (header - 30) * 0.5f);
    fpsBoxPainted_ = cuadroFps_;
    if (cuadroFps_.w > 0) titleSpace -= cuadroFps_.w + 8;
  }
  if (deVideo && source.empty() && textWidth(title, 12.5f) > titleSpace) {
    const auto lines = helpLines(title, 12.5f, titleSpace, 2);
    for (size_t i = 0; i < lines.size(); ++i)
      textoCabe(lines[i], titleX, y0 + 9 + 15 * i, 12.5f, titleSpace, ink[0], ink[1], ink[2], 1);
  } else {
    textoCabe(title, titleX, y0 + (source.empty() ? 15 : 10), deVideo ? 12.5f : 15.5f,
              titleSpace, ink[0], ink[1], ink[2], 1);
  }
  if (!source.empty()) textoCabe(source, titleX, y0 + 30, 11.f, titleSpace, dim[0], dim[1], dim[2], dim[3]);
  float y = y0 + header;
  std::string hoverHelp;   /* (2.6.17) the option under the pointer has something to say */
  Rect hoverAt{};
  for (const Fila &f : filas) {
    /* a row that has just come (its section was chosen) fades in */
    const float came = anima(clv(191, (uint64_t)(f.id + 1), (uint64_t)(weft ? 1 : 0)), 1.0f, 0.075f, 1.0f, st_.menuFg && fgShown_ > 0.9f ? 0.0f : 1.0f);
    alfaGlobal_ = whole * came;
    const float *rowTint = tintOf(f, f.id == kFgWhere ? 0 : 9, false), *rowLit = tintOf(f, f.id == kFgWhere ? 0 : 9, true);
    if (f.id < 0) {   /* a section's name, under a hairline: whose rows follow, and when they hold */
      mask9({x0 + pad, y + 2.0f, inner, 1.0f}, 0, 0.5f, 1.0f, 1.0f, 1.0f, 0.10f);
      mask9({x0 + pad, y + 13.0f, 3.0f, 11.0f}, 0, 1.5f, rowTint[0], rowTint[1], rowTint[2], 0.95f);
      const float headingY = std::round(y) + 11.0f;
      const float tagW = f.tag.empty() ? 0.0f : textWidth(f.tag, 11.0f) + 8.0f;
      textoCabe(f.rot, x0 + pad + 9.0f, headingY, 12.0f, inner - 9.0f - tagW, ink[0], ink[1], ink[2], 0.92f);
      if (!f.tag.empty()) text(f.tag, x0 + pad + inner - tagW + 8.0f, headingY, 11.0f, rowLit[0], rowLit[1], rowLit[2], 0.95f);
      y += sectionH;
      continue;
    }
    const bool rowDeferred = deferred && f.tone == 1;
    if (!f.rot.empty()) {
      const float tagW = f.tag.empty() ? 0.0f : std::min(inner * 0.62f, textWidth(f.tag, 10.5f)) + 8.0f;
      textoCabe(f.rot, x0 + pad, y, tam, inner - tagW, ink[0], ink[1], ink[2], 0.90f);
      if (!f.tag.empty()) {
        const float *c = f.tone == 2 ? dim : rowLit;
        textoCabe(f.tag, x0 + pad + inner - tagW + 8.0f, y + 1.0f, 10.5f, tagW - 8.0f, c[0], c[1], c[2], f.tone == 2 ? dim[3] : 0.90f);
      }
      y += labelH;
    }
    const size_t n = std::min<size_t>(f.opc.size(), 8), cols = perRow(f), rows = rowsOf(f);
    const float bh = heightOf(f), cell = std::floor((inner - 6.0f - gap * (float)(cols - 1)) / (float)cols);
    const bool neuralSwitch = f.id == 0 && f.power;
    /* the group's ground, with a little air around the choices */
    mask9({x0 + pad, y, inner, (bh + gap) * (float)rows - gap + 6.0f}, 0, 18, 1, 1, 1, 0.055f);
    for (size_t k = 0; k < n; k++) {
      const float firstWidth = inner - 6.0f - gap - 76.f;
      const float bw = neuralSwitch ? (k == 0 ? firstWidth : 76.f) : cell;
      const float dx = (float)(k % cols) * ((neuralSwitch ? firstWidth : cell) + gap);
      const Rect r{std::round(x0 + pad + 3.0f + dx), y + 3.0f + (float)(k / cols) * (bh + gap), bw, bh};
      const int code = codeOf(f, k);
      if (code < 0) {
        // A readout, not a fourth button in the controller focus ring.
        mask9(r, 0, 15.0f, rowTint[0], rowTint[1], rowTint[2], 0.14f);
        textoCabe(f.opc[k], r.x + bw * 0.5f, r.y + (r.h - 15) * 0.5f, 12.0f, bw - 6.0f, rowLit[0], rowLit[1], rowLit[2], 1.0f, true);
        continue;
      }
      const bool puede = vale && disponible(f, k), said = k < f.help.size() && !f.help[k].empty();
      /* one that cannot be chosen keeps its place for the pointer if it has something to say: why not is what there is to say */
      if (st_.menuFg && f.id < kFgRows && code >= 0 && code < 8 && (puede || said || rowDeferred)) fgOpc_[f.id][code] = r, fgCan_[f.id][code] = puede;
      const bool hovered = over(r, f.id, code);
      /* its card; and where the game's section waits for another launch, every one of its options says so too */
      if (hovered && vale && (said || rowDeferred)) hoverHelp = (said ? f.help[k] : std::string()) + (said && rowDeferred ? " " : "") + (rowDeferred ? relaunchHelp : std::string()), hoverAt = r;
      const float *tint = tintOf(f, k, false), *tintLit = tintOf(f, k, true);
      const uint64_t key = (uint64_t)(f.id * 8 + code);
      /* (2.7.5) the power button: always outlined, red while off and the row's colour while on; the multiplier kept, lit only while on */
      const bool powerButton = f.power && k == 0;
      float powerTint[3], powerLit[3];
      if (powerButton) {
        const float on = anima(clv(199, key), f.on ? 1.0f : 0.0f, 0.050f);
        const float red[3] = {0.90f, 0.26f, 0.28f}, redLit[3] = {1.0f, 0.52f, 0.52f};
        for (int i = 0; i < 3; i++) powerTint[i] = mezcla(red[i], tint[i], on), powerLit[i] = mezcla(redLit[i], tintLit[i], on);
        tint = powerTint, tintLit = powerLit;
      }
      const float chosen = powerButton ? 1.0f : (int)k == f.elegida && (!f.power || f.on) ? 1.0f : 0.0f;
      const float hov = realce(clv(192, key), hovered && puede), sel = anima(clv(193, key), chosen, 0.050f);
      /* the pointer's light, in the option's own colour: soft, a little beyond its edges */
      if (hov > 0.003f) icono({r.x - 12.0f, r.y - 9.0f, r.w + 24.0f, r.h + 18.0f}, softDisc_, tint[0], tint[1], tint[2], 0.20f * hov);
      /* chosen: its colour as an outline and a tint. One kept for the next launch, or one that cannot be: the same in grey */
      const float strength = !puede ? 0.30f : rowDeferred ? 0.36f : 1.0f;
      drawPlaybackChoice(r, tint, sel, hov, strength);
      if (f.power && !f.on && (int)k == f.elegida && puede) mask9(r, 0, 15, 1, 1, 1, 0.06f);
      const float a = !puede ? 0.35f : rowDeferred ? mezcla(0.42f, 0.70f, std::max(sel, hov)) : mezcla(0.72f, 1.0f, std::max(sel, hov));
      const float c[3] = {mezcla(ink[0], tintLit[0], sel), mezcla(ink[1], tintLit[1], sel), mezcla(ink[2], tintLit[2], sel)};
      if (powerButton) {
        const bool named = !f.opc[k].empty();
        icono({r.x + (named ? 9.0f : std::floor((bw - 16.0f) * 0.5f)), r.y + std::floor((bh - 16.0f) * 0.5f), 16.0f, 16.0f}, icoEncender_, tintLit[0], tintLit[1], tintLit[2], a);
        if (named) textoCabe(f.opc[k], r.x + 32.0f, r.y + (r.h - 15) * 0.5f, 12.0f, bw - 38.0f, c[0], c[1], c[2], a);
      } else if (neuralTargets(f)) {
        const float cx = r.x + bw * 0.5f;
        const char *caption = idioma::tr(k == 1 ? "Recomendado" : k == 0 ? "Rendimiento" : "Calidad");
        textoCabe(f.opc[k], cx, r.y + 5.f, 12.5f, bw - 6.f, c[0], c[1], c[2], a, true);
        textoCabe(caption, cx, r.y + 22.f, 10.5f, bw - 6.f, tintLit[0], tintLit[1], tintLit[2], 0.95f, true);
        if (!f.notes[k].empty()) textoCabe(f.notes[k], cx, r.y + 37.f, 11.5f, bw - 4.f, c[0], c[1], c[2], a, true);
      } else if (f.notes.empty()) {
        /* off, the multiplier kept stands out a little from the others */
        const float kept = f.power && !f.on && (int)k == f.elegida && puede ? 0.14f : 0.0f;
        textoCabe(f.opc[k], r.x + bw * 0.5f, r.y + (r.h - 15) * 0.5f, 12.0f, bw - 10.0f, c[0], c[1], c[2], std::min(1.0f, a + kept), true);
      } else {   /* its name and, below, when it holds */
        textoCabe(f.opc[k], r.x + 12.0f, r.y + (r.h - 31) * 0.5f, 12.5f, bw - 24.0f, c[0], c[1], c[2], a);
        if (k < f.notes.size())
          textoCabe(f.notes[k], r.x + 12.0f, r.y + (r.h + 3) * 0.5f, 10.5f, bw - 24.0f, tintLit[0], tintLit[1], tintLit[2], !puede ? 0.40f : 0.92f);
      }
    }
    y += (bh + gap) * (float)rows - gap + 6.0f + after;
  }
  alfaGlobal_ = whole;
  if (tiles) {   /* (2.6.17) «Ahora»: the frames that come, the ones Weft makes and what each costs; just in time, its margin */
    const float came = anima(clv(194), 1.0f, 0.075f, 1.0f, st_.menuFg && fgShown_ > 0.9f ? 0.0f : 1.0f);
    alfaGlobal_ = whole * came;
    textoCabe(idioma::tr("Ahora"), x0 + pad, y, tam, inner, dim[0], dim[1], dim[2], dim[3]);
    y += labelH;
    const float live = anima(clv(195), g.weftLive ? 1.0f : 0.0f, 0.090f);
    const float tw = std::floor((inner - 2.0f * gap) / 3.0f);
    // Show a single measured video window. Animating the two rates
    // independently mixed an old input count with new presentations.
    const bool videoStats = deVideo && st_.fpsModo == 3 && g.videoWeft;
    const float totalVideo = st_.fpsJuego + st_.fpsCapa;
    const float realTile = videoStats ? float(std::lround(st_.fpsJuego)) : g.weftReal;
    const float madeTile = videoStats ? float(videofps::roundedGenerated(totalVideo, st_.fpsJuego)) : g.weftMade;
    const float shown[3] = {deVideo ? realTile : anima(clv(196, 0), realTile, 0.160f, 60.0f),
                            deVideo ? madeTile : anima(clv(196, 1), madeTile, 0.160f, 60.0f),
                            anima(clv(196, 2), g.weftCost, 0.160f, 4.0f)};
    const char *under[3] = {videoStats ? idioma::tr("originales / s") : deVideo ? idioma::tr("entrada / s") : idioma::tr("de verdad / s"),
                            videoStats ? idioma::tr("interpolados / s") : idioma::tr("generados / s"), idioma::tr("ms por cuadro")};
    for (int i = 0; i < 3; i++) {
      const Rect r{std::round(x0 + pad + (float)i * (tw + gap)), y, tw, tileH};
      mask9(r, 0, 14.0f, 1.0f, 1.0f, 1.0f, 0.045f);
      if (i == 1 && live > 0.003f) mask9(r, 0, 14.0f, accent[0], accent[1], accent[2], 0.16f * live);
      char figure[16];
      /* whole figures as they are; a source of 37.5 frames (a CRT's 75 Hz, halved) and the milliseconds, with their decimal */
      const float goal = i == 0 ? realTile : i == 1 ? madeTile : g.weftCost;
      std::snprintf(figure, sizeof figure, i == 2 || std::fabs(goal - std::round(goal)) > 0.05f ? "%.1f" : "%.0f", (double)shown[i]);
      const bool there = g.weftLive && (i != 2 || g.weftCost > 0.0f);
      const float *c = i == 1 ? lit : ink;
      text(there ? figure : "—", r.x + tw * 0.5f, r.y + 6.0f, 17.0f, c[0], c[1], c[2], there ? 1.0f : 0.40f, true);
      textoCabe(under[i], r.x + tw * 0.5f, r.y + 28.0f, 10.0f, tw - 8.0f, dim[0], dim[1], dim[2], dim[3], true);
    }
    y += tileH;
    if (g.weftJit) {
      char margin[16];
      std::snprintf(margin, sizeof margin, "%.1f", (double)g.weftMargin);
      y += 4.0f;
      textoCabe(std::string(idioma::tr("Justo a tiempo")) + ": " + idioma::trf("margen {} ms, {} refrescos repetidos", {margin, std::to_string(g.weftMisses)}), x0 + pad, y, 11.0f, inner, lit[0], lit[1], lit[2],
                g.weftLive ? 0.95f : 0.45f);
      y += line - 2.0f;
    }
    if (g.weftLive && g.weftShare >= 0.0f) {   /* (3.0.12) how much of what is shown is generated, and the adaptive target's multiplier */
      y += 4.0f;
      const float fraction = videoStats ? (realTile + madeTile > 0 ? madeTile / (realTile + madeTile) : 0.f) : g.weftShare;
      std::string said = idioma::trf("{} % de lo mostrado es generado", {std::to_string((int)std::lround(fraction * 100.0f))});
      if (g.weftAdaptiveMult < 0)
        said += " · " + std::string(idioma::tr("Adaptativo"));
      else if (g.weftAdaptiveMult > 0)
        said += " · " + (g.weftAdaptiveMult <= 1 ? std::string(idioma::tr("adaptativo: solo de verdad")) : idioma::trf("adaptativo: x{}", {std::to_string(g.weftAdaptiveMult)}));
      textoCabe(said, x0 + pad, y, 11.0f, inner, lit[0], lit[1], lit[2], 0.95f);
      y += line - 2.0f;
    }
    y += after;
    alfaGlobal_ = whole;
  }
  if (!hoverHelp.empty()) {   /* its card, to the left of the menu and level with the option */
    const float cardW = 252.0f, cardPad = 12.0f;
    const std::vector<std::string> said = helpLines(hoverHelp, 11.5f, cardW - 2.0f * cardPad, 5);   /* (2.7.7) a small card, beside the menu */
    const float cardH = 2.0f * cardPad + line * (float)said.size() - 4.0f;
    const Rect card{x0 - cardW - 8.0f, std::max(edge, std::min(hoverAt.y + 0.5f * (hoverAt.h - cardH), (float)vh - edge - cardH)), cardW, cardH};
    const float in = anima(clv(197, clvTexto(hoverHelp)), 1.0f, 0.050f, 1.0f, 0.0f);   /* it comes eased, from the menu's side */
    fgHelp_ = card;
    tooltip_ = {v_.size(),0,card};
    alfaGlobal_ = whole * in;
    drawPlaybackCard({card.x + (1.0f - in) * 6.0f, card.y, card.w, card.h}, accent, 15);
    float at = card.y + cardPad;
    for (const std::string &l : said) {
      text(l, card.x + cardPad + (1.0f - in) * 6.0f, at, 11.5f, ink[0], ink[1], ink[2], 0.92f);
      at += line;
    }
    tooltip_.last = v_.size();
    alfaGlobal_ = whole;
  }
  if (installProgress) {
    const Rect r{x0 + pad, y, inner, buttonH};
    const float a = std::max(0.0f, std::min(1.0f, g.avance));
    mask9(r, 0, 15.0f, 1.0f, 1.0f, 1.0f, 0.06f);
    if (a > 0.0f) mask9({r.x, r.y, std::max(20.0f, r.w * a), r.h}, 0, 15.0f, accent[0], accent[1], accent[2], 0.45f);
    const std::string rotulo = idioma::trf("Bajando MAKO FG… {} de {} MB", {std::to_string((long)std::lround(a * (float)g.megas)), std::to_string(g.megas)});
    textoCabe(rotulo, r.x + r.w * 0.5f, r.y + 7.0f, 12.0f, r.w - 10.0f, ink[0], ink[1], ink[2], 1.0f, true);
    y += buttonH + after;
  }
  if (renglonAuto) {   /* (v1.18) what was adjusted by itself, or how the test is going */
    textoCabe(idioma::tr(deVideo ? "Resolución" : "Automático"), x0 + pad, y, tam, inner, dim[0], dim[1], dim[2], dim[3]);
    y += labelH - 2.0f;
    for (const std::string &l : autoLines) {
      text(l, x0 + pad, y, tam, lit[0], lit[1], lit[2], 1.0f);
      y += line;
    }
    y += after + 2.0f;
  }
  for (const std::string &l : lineasPie) {
    text(l, x0 + pad, y, 11.5f, dim[0], dim[1], dim[2], dim[3]);
    y += line;
  }
  alfaGlobal_ = alpha;
  fuente_ = font;
  /* it slides in from the edge (and out to it) */
  const float shift = layout[hudlayout::Frames].custom ? 0.f : (1.0f - fgShown_) * (1.0f - fgShown_) * 60.0f * sc_;
  for (size_t i = first; i < v_.size(); i++) v_[i].x += shift;
}

bool Hud::menuFgBounds(float *x, float *y, float *w, float *h) const {
  if (!st_.menuFg || menuFg_.w <= 0.0f) return false;
  const auto r = drawerMap_.bounds(menuFg_);
  *x = r.x * sc_, *y = r.y * sc_, *w = r.w * sc_, *h = r.h * sc_;
  return true;
}

bool Hud::fgStripBounds(float *x, float *y, float *w, float *h, bool left) const {
  if (left && !st_.gpu.available) return false;
  if (!st_.fgEdge || W_ <= 0 || sc_ <= 0.0f) return false;
  const Rect r = hudlayout::strip(layout,left ? hudlayout::Gpu : hudlayout::Frames,W_/sc_,H_/sc_,
                                  edgemenu::kStrip,edgemenu::kTop,edgemenu::kBottom,true,st_.gpu.available);
  if (r.h <= 0 || r.w <= 0) return false;
  *x = r.x*sc_, *y = r.y*sc_, *w = r.w*sc_, *h = r.h*sc_;
  return true;
}

bool Hud::onFgStrip(float mx, float my, bool left) const {
  float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
  return fgStripBounds(&x, &y, &w, &h, left) && mx >= x && mx <= x + w + 1.0f && my >= y && my <= y + h;
}

bool Hud::onControls(float mx, float my) const {
  const auto p = controlMap_.local(mx/sc_,my/sc_);
  return st_.overlayOn && controlBounds().inside(p.x,p.y);
}

bool Hud::onFgMenu(float mx, float my) const {
  float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
  return menuFgBounds(&x, &y, &w, &h) && mx >= x && mx <= x + w + 1.0f && my >= y && my <= y + h;
}

/* ---------------------------------------------------------------------------------------------
   (v1.18) The animations: see vkui.h
   --------------------------------------------------------------------------------------------- */
float Hud::anima(uint64_t clave, float objetivo, float tau, float rango, float desde) {
  auto it = anims_.find(clave);
  if (it == anims_.end()) {
    const float v0 = animar_ && !waitForMotion_ && desde > -1e29f ? desde : objetivo;
    anims_.emplace(clave, Anim{v0, cuadroAnim_});
    if (v0 != objetivo) animando_ = true;
    return v0;
  }
  Anim &a = it->second;
  a.visto = cuadroAnim_;
  if (!animar_) return a.v = objetivo;
  const float falta = objetivo - a.v;
  if (falta == 0.0f) return a.v;
  tau = std::max(0.001f, tau);
  /* what it is due: its part of what is left, or the minimum step (the whole range in four tau) if that one is smaller */
  const float paso = std::max(std::fabs(falta) * (1.0f - std::exp(-dtAnim_ / tau)), rango * dtAnim_ / (4.0f * tau));
  if (paso >= std::fabs(falta) || std::fabs(falta) < 0.002f * rango) return a.v = objetivo;
  a.v += falta > 0.0f ? paso : -paso;
  animando_ = true;
  return a.v;
}

float Hud::clearOfLauncher(uint64_t id, const Rect &box) {
  const auto &area = st_.launcherCover;
  const float vw = (float)W_ / sc_, vh = (float)H_ / sc_;
  const float covered = area.on ? padlauncher::cover(area.x * vw, area.y * vh, area.radius * vh, box.x, box.y, box.w, box.h) : 0.0f;
  return anima(clv(178, id), 1.0f - covered, 0.070f);
}

bool Hud::ratonVivo(float mx, float my) const {
  if (!st_.panel) return false;
  int item = -1, sub = 0;
  float fr = 0.0f;
  const Hit h = hitDetalle(mx, my, &item, &sub, &fr);
  if (h == HitPanelLetters) return true;   /* (v1.77) the letters' wave goes with the mouse */
  if (!animar_ || h != HitPanelItem || item < 0 || (size_t)item >= st_.items.size()) return false;
  const ItemPanel &it = st_.items[(size_t)item];
  return it.tipo == ItemPanel::Juego && !it.gris;
}

void Hud::proyecta(const ImagenCpu &im, float x, float y, float *sx, float *sy) {
  const float cx = im.caja.x + im.caja.w * 0.5f, cy = im.caja.y + im.caja.h * 0.5f;
  const float lx = (x - cx) * im.escala, ly = (y - cy) * im.escala;
  /* first about the vertical axis and then about the horizontal one; z, towards the onlooker */
  const float cY = std::cos(im.incY), sY = std::sin(im.incY), cX = std::cos(im.incX), sX = std::sin(im.incX);
  const float x1 = lx * cY, z1 = -lx * sY;
  const float y2 = ly * cX - z1 * sX, z2 = ly * sX + z1 * cX;
  const float d = 2.4f * std::max(im.caja.w, im.caja.h), k = d / std::max(1.0f, d - z2);
  if (sx) *sx = cx + x1 * k;
  if (sy) *sy = cy + y2 * k;
}

bool Hud::zonaCambiada(float *x, float *y, float *w, float *h) {
  /* the fingerprint of a piece of memory, eight bytes at a time */
  auto huella = [](const void *p, size_t n, uint64_t h0) {
    const unsigned char *b = static_cast<const unsigned char *>(p);
    uint64_t hh = h0;
    size_t i = 0;
    for (; i + 8 <= n; i += 8) {
      uint64_t q;
      std::memcpy(&q, b + i, 8);
      hh = (hh ^ q) * 0x9E3779B97F4A7C15ull;
      hh = (hh << 27) | (hh >> 37);
    }
    for (; i < n; i++) hh = (hh ^ b[i]) * 1099511628211ull;
    return hh ^ (hh >> 29);
  };
  std::vector<Huella> ahora;
  ahora.reserve(v_.size() / 6 + imagenes_.size());
  for (size_t i = 0; i + 5 < v_.size(); i += 6) {
    Huella q{huella(&v_[i], sizeof(HudVertex) * 6u, 0x51ED270B0F1A2B3Cull), 1e30f, 1e30f, -1e30f, -1e30f};
    for (int k = 0; k < 6; k++) {
      q.x0 = std::min(q.x0, v_[i + (size_t)k].x), q.y0 = std::min(q.y0, v_[i + (size_t)k].y);
      q.x1 = std::max(q.x1, v_[i + (size_t)k].x), q.y1 = std::max(q.y1, v_[i + (size_t)k].y);
    }
    ahora.push_back(q);
  }
  for (const ImagenCpu &im : imagenes_) {
    /* what defines it (without its turn, which changes with any earlier square) and the box of its projection, with slack */
    float d[] = {im.caja.x, im.caja.y, im.caja.w, im.caja.h, im.recorte.x, im.recorte.y, im.recorte.w, im.recorte.h,
                   (float)im.w, (float)im.h, im.radio, im.alfa, im.gris ? 1.0f : 0.0f, im.incX, im.incY, im.escala,
                   im.filo, im.filoAlfa, im.brilloX, im.brilloY, im.brillo, im.color[0] + 2.0f * im.color[1] + 4.0f * im.color[2],
                   im.filoColor[0] + 2.0f * im.filoColor[1] + 4.0f * im.filoColor[2], im.lisa ? 1.0f : 0.0f,
                   im.sheen.position, im.sheen.strength, im.coverShade};
    uint64_t hh = huella(d, sizeof d, 0x2545F4914F6CDD1Dull);
    hh = huella(&im.px, sizeof im.px, hh);
    if (im.previewStamp) hh = huella(&im.previewStamp, sizeof im.previewStamp, hh);
    Huella q{hh, 1e30f, 1e30f, -1e30f, -1e30f};
    const float m = im.filo + 2.0f;
    const float ex[4] = {im.caja.x - m, im.caja.x + im.caja.w + m, im.caja.x - m, im.caja.x + im.caja.w + m};
    const float ey[4] = {im.caja.y - m, im.caja.y - m, im.caja.y + im.caja.h + m, im.caja.y + im.caja.h + m};
    for (int k = 0; k < 4; k++) {
      float sx = ex[k], sy = ey[k];
      proyecta(im, ex[k], ey[k], &sx, &sy);
      q.x0 = std::min(q.x0, sx), q.y0 = std::min(q.y0, sy), q.x1 = std::max(q.x1, sx), q.y1 = std::max(q.y1, sy);
    }
    q.x0 = std::max(q.x0, im.recorte.x), q.y0 = std::max(q.y0, im.recorte.y);
    q.x1 = std::min(q.x1, im.recorte.x + im.recorte.w), q.y1 = std::min(q.y1, im.recorte.y + im.recorte.h);
    if (st_.compactDepthCard && layout[hudlayout::Diagnostics].custom && im.px == depthThumbnail_.data()) {
      const auto box = diagnosticMap_.bounds(im.caja);
      q.x0 = box.x; q.y0 = box.y; q.x1 = box.x+box.w; q.y1 = box.y+box.h;
    }
    q.x0 = q.x0 * sc_ - 1.0f, q.y0 = q.y0 * sc_ - 1.0f, q.x1 = q.x1 * sc_ + 1.0f, q.y1 = q.y1 * sc_ + 1.0f;
    if (q.x1 > q.x0 && q.y1 > q.y0) ahora.push_back(q);
  }
  float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
  if (!hayPintado_ || pintadoW_ != W_ || pintadoH_ != H_) {
    x0 = 0.0f, y0 = 0.0f, x1 = (float)W_, y1 = (float)H_;
  } else {
    // A local change usually leaves both ends untouched, even if the vertex count changed.
    size_t first = 0, oldEnd = pintado_.size(), newEnd = ahora.size();
    while (first < oldEnd && first < newEnd && pintado_[first].h == ahora[first].h) ++first;
    while (first < oldEnd && first < newEnd && pintado_[oldEnd - 1].h == ahora[newEnd - 1].h)
      --oldEnd, --newEnd;
    if (first < oldEnd || first < newEnd) {
      auto include = [&](const Huella &q) {
        x0 = std::min(x0, q.x0), y0 = std::min(y0, q.y0), x1 = std::max(x1, q.x1), y1 = std::max(y1, q.y1);
      };
      // Match repeated quads by count. Unmatched copies in either frame need repainting.
      std::unordered_map<uint64_t, size_t> remaining;
      remaining.reserve((oldEnd - first) * 2u);
      for (size_t i = first; i < oldEnd; ++i) ++remaining[pintado_[i].h];
      for (size_t i = first; i < newEnd; ++i) {
        auto it = remaining.find(ahora[i].h);
        if (it != remaining.end() && it->second > 0) --it->second;
        else include(ahora[i]);
      }
      for (size_t i = oldEnd; i > first; --i) {
        const Huella &q = pintado_[i - 1];
        size_t &count = remaining[q.h];
        if (count > 0) --count, include(q);
      }
    }
  }
  pintado_.swap(ahora);
  hayPintado_ = true;
  pintadoW_ = W_, pintadoH_ = H_;
  x0 = std::max(0.0f, std::floor(x0)), y0 = std::max(0.0f, std::floor(y0));
  x1 = std::min((float)W_, std::ceil(x1)), y1 = std::min((float)H_, std::ceil(y1));
  if (x1 <= x0 || y1 <= y0) return false;
  if (x) *x = x0;
  if (y) *y = y0;
  if (w) *w = x1 - x0;
  if (h) *h = y1 - y0;
  return true;
}

void Hud::drawPadWindowFrame(const padframe::Layout &frame) {
  const float scale = st_.padWindowScale / sc_;
  const auto scaled = [scale](padframe::Rect r) -> Rect {
    return {r.x * scale, r.y * scale, r.w * scale, r.h * scale};
  };
  if (frame.shade.w > 0) {
    const Rect shade = scaled(frame.shade);
    solid(shade.x, shade.y, shade.w, shade.h, 0.09f, 0.09f, 0.09f, 0.27f);
    return;
  }

  pal_ = paleta();
  float accent[3];
  pillAccent(accent);
  const auto tint = [&](int channel, float amount) {
    return mezcla(canal(pal_.barra, channel), accent[channel], amount);
  };
  const Rect window = scaled(frame.window);
  const bool preview = frame.preview();
  // The captured outline must belong to the window in both eyes. Keep one
  // logical pixel clear for fractional scaling and the rear fill's filter.
  // A placement preview is a separate layer without a window at that location.
  const float inset = preview ? -padframe::kOutlinePadding * scale :
                              std::min(scale, 0.25f * std::min(window.w, window.h));
  mask9({window.x + inset, window.y + inset, window.w - 2.0f * inset, window.h - 2.0f * inset},
        2, (preview ? 15.0f : 8.0f) * scale, accent[0], accent[1], accent[2], preview ? 0.98f : 0.74f);

  fuente_ = hayBarlow_ ? 2 : 0;
  if (preview) {
    const Rect bar = scaled(frame.previewHeader);
    if (bar.w <= 0 || bar.h <= 0) return;
    const float radius = 16.0f * scale;
    solid(bar.x, bar.y, bar.w, bar.h, canal(pal_.pozo, 0), canal(pal_.pozo, 1), canal(pal_.pozo, 2), 1.0f);
    mask9(bar, 1, radius, tint(0, 0.25f), tint(1, 0.25f), tint(2, 0.25f), 1.0f);
    mask9(bar, 2, radius, accent[0], accent[1], accent[2], 0.85f);
    const float lightWidth = std::min(bar.w, 540.0f * scale);
    icono({bar.x, bar.y, lightWidth, bar.h}, icoGlowLying_, accent[0], accent[1], accent[2], 0.14f,
          0.0f, 0.5f, 1.0f, 1.0f);
    const float pad = 16.0f * scale;
    const float centerY = bar.y + bar.h * 0.5f;
    const auto sticks = frame.adjustment == padframe::Adjustment::MoveAndResize
                        ? idioma::tr("Stick izq. Mover · Stick der. Tamaño") : idioma::tr("Stick izq. Mover");
    const auto buttons = pad::prompt(idioma::tr("A Aplicar · B Cancelar"), st_.padFamily, st_.padGuideBindings, st_.padConfirmEast);
    const float size = std::min(18.0f * scale, bar.h * 0.32f);
    textoCabe(sticks, bar.x + pad, centerY - size * 1.05f, size, bar.w - 2 * pad, 0.92f, 0.95f, 1.0f, 1.0f);
    textoCabe(buttons, bar.x + pad, centerY + size * 0.06f, size, bar.w - 2 * pad, 0.98f, 0.98f, 1.0f, 1.0f);
    return;
  }

  const Rect target = scaled(frame.grip());
  if (target.w > 0) {
    const float badge = std::min(28.0f * scale, target.h);
    const float unit = badge / 28.0f;
    const Rect grip{target.x + (target.w - badge) * 0.5f, target.y + (target.h - badge) * 0.5f, badge, badge};
    const bool focused = frame.focus == padframe::Control::Grip;
    const float gripTint = focused ? 0.46f : 0.20f;
    mask9(grip, 0, badge * 0.5f, tint(0, gripTint), tint(1, gripTint), tint(2, gripTint), 1.0f);
    if (focused) mask9(grip, 2, badge * 0.5f, accent[0], accent[1], accent[2], 1.0f);
    for (int row = 0; row < 2; ++row)
      for (int column = 0; column < 3; ++column)
        mask9({grip.x + (7.0f + column * 5.5f) * unit, grip.y + (9.75f + row * 5.5f) * unit,
               3.0f * unit, 3.0f * unit}, 0, 1.5f * unit, 0.87f, 0.93f, 1.0f, 0.85f);
  }

  if (frame.placementHint.w > 0) {
    const Rect hint = scaled(frame.placementHint);
    const float radius = hint.h * 0.5f, pad = 11.0f * scale;
    mask9(hint, 0, radius, tint(0, 0.11f), tint(1, 0.11f), tint(2, 0.11f), 1.0f);
    mask9(hint, 2, radius, accent[0], accent[1], accent[2], 0.64f);
    const float iconSize = 21.0f * scale, size = 16.0f * scale;
    icono({hint.x + pad, hint.y + (hint.h - iconSize) * 0.5f, iconSize, iconSize},
          icoMando_, accent[0], accent[1], accent[2], 1.0f);
    const float x = hint.x + 2.0f * pad + iconSize;
    const float available = hint.x + hint.w - x - pad;
    const std::string button = idioma::tr("Botón central"), action = idioma::tr("Ajustar ventana");
    const std::string hintText = button + " · " + action;
    if (textWidth(hintText, size) <= available)
      text(hintText, x, hint.y + (hint.h - size) * 0.48f, size, 0.96f, 0.97f, 1.0f, 1.0f);
    else {
      textoCabe(button, x, hint.y + 3.0f * scale, 14.0f * scale, available, 0.82f, 0.88f, 0.96f, 1.0f);
      textoCabe(action, x, hint.y + 19.0f * scale, 14.0f * scale, available, 0.96f, 0.97f, 1.0f, 1.0f);
    }
  }
  const Rect close = scaled(frame.close);
  if (close.w <= 0) return;
  const bool focus = frame.focus == padframe::Control::Close;
  const bool hover = focus || (frame.focus == padframe::Control::None && close.inside(mx_, my_));
  const float radius = close.h * 0.5f;
  const float edge = scale;
  mask9({close.x, close.y + edge, close.w, close.h}, 0, radius, 0.025f, 0.030f, 0.045f, 0.93f);
  mask9(close, 0, radius, tint(0, hover ? 0.38f : 0.17f), tint(1, hover ? 0.38f : 0.17f),
        tint(2, hover ? 0.38f : 0.17f), 1.0f);
  mask9(close, 2, radius, accent[0], accent[1], accent[2], focus ? 1.0f : hover ? 0.81f : 0.37f);
  if (close.h >= 28.0f * scale)
    icono({close.x + radius * 0.55f, close.y + 2.0f * edge, close.w - radius * 1.1f, close.h * 0.52f},
          icoGlowLying_, 0.91f, 0.95f, 1.0f, hover ? 0.21f : 0.13f, 0.0f, 0.5f, 1.0f, 1.0f);
  const float iconSize = std::min({23.0f * scale, close.h * 0.59f, close.w * 0.73f});
  icono({close.x + (close.w - iconSize) * 0.5f, close.y + (close.h - iconSize) * 0.5f, iconSize, iconSize},
        icoCerrar_, 0.98f, 0.98f, 0.98f, 1.0f);
}

namespace {
double videoPreviewTime(double testTime) {
  return testTime >= 0.0 ? testTime : std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

size_t videoPreviewFrame(const media::PreviewClip &clip, bool animated, double elapsed) {
  if (!animated || clip.frames.size() < 2) return 0;
  return static_cast<size_t>(std::max(0.0, elapsed) * 1000.0 / media::PreviewClip::frameMillis) % clip.frames.size();
}
}  // namespace

void Hud::clearVideoPreviews() {
  if (videoLibraryActive_ && videoPreviewCache_) videoPreviewCache_->clear();
  if (sidePreviewCache_) sidePreviewCache_->clear();
  sideFile_.clear(), sidePrev_.clear(), sideTitle_.clear();
  videoLibraryActive_ = false;
  nextVideoPreviewPoll_ = 0.0;
  videoPreviews_.clear();
  previousVideoPreviews_.clear();
  videoDropdownRow_ = -1;
}

int Hud::videoPreviewWaitMillis() const {
  if (videoPreviews_.empty() || !st_.panel || st_.pestana != 6) return 100;
  const double remaining = (nextVideoPreviewPoll_ - videoPreviewTime(relojPrueba_)) * 1000.0;
  return static_cast<int>(std::ceil(std::clamp(remaining, 1.0, 100.0)));
}

bool Hud::videoPreviewsChanged() {
  if (!videoLibraryActive_) return false;
  if (!st_.panel || st_.pestana != 6) {
    clearVideoPreviews();
    return false;
  }
  const double now = videoPreviewTime(relojPrueba_);
  if (videoPreviews_.empty() || now < nextVideoPreviewPoll_) return false;
  const bool animated = std::any_of(videoPreviews_.begin(), videoPreviews_.end(), [](const VideoPreviewRequest &p) { return p.animated; });
  nextVideoPreviewPoll_ = now + (animated ? media::PreviewClip::frameMillis / 1000.0 : 0.1);
  for (const auto &preview : videoPreviews_) {
    const auto &cache = preview.large ? sidePreviewCache_ : videoPreviewCache_;
    if (!cache) continue;
    const auto clip = cache->lookup(preview.path, preview.animated);
    if (preview.clip.owner_before(clip) || clip.owner_before(preview.clip)) return true;
    if (clip && videoPreviewFrame(*clip, preview.animated, now - preview.start) != preview.frame) return true;
    if (!clip && preview.animated && cache->unavailable(preview.path) != preview.unavailable) return true;
  }
  return false;
}

void Hud::drawVideoPreview(Rect box, const std::string &path, bool animated, int source) {
  if (rehacerPanel_) return;
  const bool large = source != 0;
  Rect clipBox{0.0f, 0.0f, W_ / sc_, H_ / sc_};
  if (hayRecorte_) {
    const float left = std::max(0.0f, recorte_.x), top = std::max(0.0f, recorte_.y + desplazY_);
    clipBox = {left, top, std::min(clipBox.w, recorte_.x + recorte_.w) - left,
               std::min(clipBox.h, recorte_.y + recorte_.h + desplazY_) - top};
  }
  const float paintedY = box.y + desplazY_;
  if (path.empty() || alfaGlobal_ <= 0.001f || box.w <= 0.0f || box.h <= 0.0f || clipBox.w <= 0.0f || clipBox.h <= 0.0f ||
      box.x >= clipBox.x + clipBox.w || box.x + box.w <= clipBox.x || paintedY >= clipBox.y + clipBox.h ||
      paintedY + box.h <= clipBox.y) return;

  if (!videoPreviewCache_) videoPreviewCache_ = std::make_shared<media::PreviewCache>();
  /* (2.6.17) the preview beside the column: 960 x 540, and only the one in sight and the one it comes from are kept */
  if (large && !sidePreviewCache_) sidePreviewCache_ = std::make_shared<media::PreviewCache>(960, 540, 3);
  const auto &cache = large ? sidePreviewCache_ : videoPreviewCache_;
  videoLibraryActive_ = true;
  const auto clip = source == 2 ? cache->peek(path) : cache->lookup(path, animated);
  const auto old = std::find_if(previousVideoPreviews_.begin(), previousVideoPreviews_.end(),
                                [&](const VideoPreviewRequest &p) { return p.animated == animated && p.large == large && p.path == path; });
  const bool sameClip = old != previousVideoPreviews_.end() && !old->clip.owner_before(clip) && !clip.owner_before(old->clip);
  const double start = sameClip ? old->start : tAnim_;
  const size_t frame = clip ? videoPreviewFrame(*clip, animated, tAnim_ - start) : 0;
  const uint64_t stamp = sameClip && old->frame == frame ? old->stamp : ++videoPreviewStamp_;
  const bool unavailable = !clip && animated && cache->unavailable(path);
  if (source != 2) videoPreviews_.push_back({path, clip, animated, unavailable, start, frame, stamp, large});

  const float radius = animated ? 8.0f : 5.0f;
  if (!large) mask9(box, 1, radius, canal(pal_.pozo, 0), canal(pal_.pozo, 1), canal(pal_.pozo, 2), 1.0f);
  if (!clip || clip->width < 2 || clip->height < 2 || clip->frames.empty() ||
      clip->frames[frame].size() != static_cast<size_t>(clip->width) * static_cast<size_t>(clip->height) * 4u) {
    if (unavailable && !large)
      textoCabe(idioma::tr("Vista previa no disponible"), box.x + box.w * 0.5f, box.y + (box.h - 14.0f) * 0.5f,
                13.0f, box.w - 12.0f, 0.83f, 0.85f, 0.89f, 0.80f, true);
    return;
  }
  if (animated && !large && clip->audio != media::AudioTrack::Unknown) {
    const char *label = clip->audio == media::AudioTrack::Present ? idioma::tr("Con pista de audio") : idioma::tr("Sin pista de audio");
    textoCabe(label, box.x + box.w * 0.5f, box.y + box.h - 19.0f, 13.0f, box.w - 12.0f, 0.90f, 0.90f, 0.90f, 1.0f, true);
    box.h -= 22.0f;
  }
  const float scale = std::min((box.w - 2.0f) / clip->width, (box.h - 2.0f) / clip->height);
  if (scale <= 0.0f) return;
  const float w = scale * clip->width, h = scale * clip->height;
  const Rect image{box.x + (box.w - w) * 0.5f, paintedY + (box.h - h) * 0.5f, w, h};
  ImagenCpu rgba{image, clipBox, clip->frames[frame].data(), clip->width, clip->height, std::min(radius, std::min(w, h) * 0.5f),
                 v_.size(), alfaGlobal_};
  rgba.previewStamp = stamp;
  videoPreviewPixels_.push_back(clip);
  imagenes_.push_back(rgba);
}

/* (2.6.17) The video's preview beside Fondos' column. `file` empty: none is wanted now, and the one there was fades away. A new one
   comes in over the one it replaces in a fifth of a second; its thumbnail first, which the list already had, and the larger clip, in
   motion, once the focus has rested on it for a moment (going down a list does not start a decoder per row) */
void Hud::drawSidePreview(int vw, int vh, const std::string &file, const std::string &title) {
  (void)vw, (void)vh;
  const bool wanted = !file.empty();
  const float appear = anima(clv(190), wanted ? 1.0f : 0.0f, 0.070f, 1.0f, 0.0f);
  if (!wanted && (appear <= 0.004f || sideFile_.empty())) {
    sideFile_.clear(), sidePrev_.clear();
    return;
  }
  if (wanted && file != sideFile_) sidePrev_ = sideFile_, sideFile_ = file, sideSwap_ = tAnim_;
  if (wanted) sideTitle_ = title;
  const double since = tAnim_ >= sideSwap_ ? tAnim_ - sideSwap_ : 1.0;   /* a clock set back (the tests' own): as if long ago */
  const float mix = sidePrev_.empty() || !animar_ ? 1.0f : std::clamp((float)(since / 0.20), 0.0f, 1.0f);
  if (mix >= 1.0f) sidePrev_.clear();
  const bool rested = !animar_ || since >= 0.15;
  if (mix < 1.0f || !rested) animando_ = true;

  const float pad = 12.0f, foot = 54.0f;
  float wide = sideBox_.w;
  if (pad + (wide - 2.0f * pad) * 9.0f / 16.0f + foot > sideBox_.h) wide = (sideBox_.h - pad - foot) * 16.0f / 9.0f + 2.0f * pad;
  const float w = anima(clv(191), wide, 0.070f, 400.0f), iw = w - 2.0f * pad, ih = iw * 9.0f / 16.0f;
  const Rect card{sideBox_.x, sideBox_.y, w, pad + ih + foot}, image{card.x + pad, card.y + pad, iw, ih};

  const float alphaBefore = alfaGlobal_, shiftBefore = desplazY_;
  const Rect clipBefore = recorte_;
  const bool clippedBefore = hayRecorte_;
  const int fontBefore = fuente_;
  hayRecorte_ = false;
  /* it goes with the panel as it appears, and steps aside whole when the column does (the desktop is what is looked at then) */
  const float base = std::clamp(st_.aparicion, 0.0f, 1.0f) * std::clamp((columnAlpha_ - 0.22f) / 0.78f, 0.0f, 1.0f) * appear;
  alfaGlobal_ = base;
  desplazY_ += (1.0f - appear) * 8.0f;
  mask9(card, 1, 8.0f, canal(pal_.filo, 0), canal(pal_.filo, 1), canal(pal_.filo, 2), 1.0f);
  mask9({card.x + 1.0f, card.y + 1.0f, card.w - 2.0f, card.h - 2.0f}, 1, 7.0f, canal(pal_.tarjeta, 0), canal(pal_.tarjeta, 1), canal(pal_.tarjeta, 2), 0.95f);
  mask9(image, 1, 8.0f, canal(pal_.pozo, 0), canal(pal_.pozo, 1), canal(pal_.pozo, 2), 1.0f);
  if (!sidePrev_.empty()) {   /* the one being left, as it was, under the new one */
    drawVideoPreview(image, sidePrev_, false, 0);
    drawVideoPreview(image, sidePrev_, false, 2);
  }
  alfaGlobal_ = base * mix;
  drawVideoPreview(image, sideFile_, false, 0);
  media::AudioTrack audio = media::AudioTrack::Unknown;
  if (rested) {
    const auto clip = sidePreviewCache_ ? sidePreviewCache_->peek(sideFile_) : nullptr;
    const float sharp = anima(clv(192, clvTexto(sideFile_)), clip && !clip->frames.empty() ? 1.0f : 0.0f, 0.060f);
    if (clip) audio = clip->audio;
    /* never quite transparent: drawing it is what asks for the clip, and what is not seen is not drawn */
    alfaGlobal_ = std::max(base * mix * sharp, 0.0015f);
    drawVideoPreview(image, sideFile_, true, 1);
  }
  alfaGlobal_ = base;
  const float left = card.x + pad + 2.0f, top = image.y + image.h + 8.0f;
  float right = card.x + card.w - pad;
  if (audio != media::AudioTrack::Unknown) {
    const std::string tag = idioma::tr(audio == media::AudioTrack::Present ? "Con pista de audio" : "Sin pista de audio");
    const float wt = textWidth(tag, 11.5f) + 20.0f;
    const Rect chip{right - wt, top + 10.0f, wt, 22.0f};
    mask9(chip, 0, 11.0f, 0.30f, 0.31f, 0.36f, 0.95f);
    text(tag, chip.x + chip.w * 0.5f, chip.y + 4.5f, 11.5f, 0.92f, 0.93f, 0.95f, 0.85f, true);
    right = chip.x - 12.0f;
  }
  fuente_ = hayBarlow_ ? 2 : 0;
  textoCabe(sideTitle_, left, top, 17.0f, right - left, 0.95f, 0.96f, 0.98f, 1.0f);
  fuente_ = hayBarlow_ ? 1 : 0;
  textoCabe(idioma::tr("Vista previa sin sonido"), left, top + 24.0f, 12.0f, right - left, 0.64f, 0.67f, 0.71f, 0.90f);
  alfaGlobal_ = alphaBefore, desplazY_ = shiftBefore, recorte_ = clipBefore, hayRecorte_ = clippedBefore, fuente_ = fontBefore;
}

#include "hud_layout_editor.inc"

void Hud::mapVertices(size_t first, const hudlayout::Transform &t) {
  for (size_t i = first; i < v_.size(); ++i) {
    auto &v = v_[i];
    const float x = v.x, y = v.y;
    v.x = t.c*x - t.s*y + t.dx*sc_;
    v.y = t.s*x + t.c*y + t.dy*sc_;
  }
}

Hud::Rect Hud::vertexBounds(size_t first) const {
  if (first >= v_.size()) return {};
  float x = v_[first].x, y = v_[first].y, right = x, bottom = y;
  for (size_t i = first+1; i < v_.size(); ++i) {
    x = std::min(x,v_[i].x);
    y = std::min(y,v_[i].y);
    right = std::max(right,v_[i].x);
    bottom = std::max(bottom,v_[i].y);
  }
  return {x/sc_,y/sc_,(right-x)/sc_,(bottom-y)/sc_};
}

hudlayout::Transform Hud::place(hudlayout::Part part, size_t first, Rect box) {
  if (!layout[part].custom) return {};
  if (box.w <= 0) box = vertexBounds(first);
  const auto map = hudlayout::fit(layout[part],box,{0,0,W_/sc_,H_/sc_});
  mapVertices(first,map);
  if ((part == hudlayout::Controls || part == hudlayout::Frames) && tooltip_.first >= first &&
      tooltip_.last > tooltip_.first && tooltip_.last <= v_.size()) {
    const auto tip = map.bounds(tooltip_.box), body = map.bounds(box);
    float x = tip.x, y = tip.y;
    if (x < 0 || x+tip.w > W_/sc_) x = body.x < W_/sc_/2 ? body.x+body.w+8 : body.x-tip.w-8;
    if (y < 0 || y+tip.h > H_/sc_) y = body.y < H_/sc_/2 ? body.y+body.h+8 : body.y-tip.h-8;
    x = std::clamp(x,0.f,std::max(0.f,W_/sc_-tip.w));
    y = std::clamp(y,0.f,std::max(0.f,H_/sc_-tip.h));
    for (size_t i=tooltip_.first;i<tooltip_.last;++i) {
      v_[i].x += (x-tip.x)*sc_;
      v_[i].y += (y-tip.y)*sc_;
    }
  }
  return map;
}

void Hud::begin(int w, int h, float altoLogico) {
  const Rect previousFps = fpsBoxPainted_;
  fpsBoxPainted_ = {};
  crtBadgeLeft_ = -1;
  alfaGlobal_ = 1.0f;
  poseStrokeBegin_ = poseStrokeEnd_ = 0;
  poseCaptureBox_ = {};
  tooltip_ = {};
  v_.clear();
  imagenes_.clear();
  videoPreviewPixels_.clear();
  previousVideoPreviews_.swap(videoPreviews_);
  videoPreviews_.clear();
  if (videoLibraryActive_ && (!st_.panel || st_.pestana != 6 ||
      std::none_of(st_.items.begin(), st_.items.end(), [](const ItemPanel &it) {
        return it.tipo == ItemPanel::VideoPreview || !it.previewFiles.empty();
      }))) clearVideoPreviews();
  coverBoxes_.clear();
  shelfBoxes_.clear();
  shelfArrows_.clear();
  shelfArea_ = {};
  {
    /* (v1.18) the animations' clock: what went by since the previous `begin` (at most one frame at 30 per second: after a
       while still, the interface does not jump) and out with what the previous `begin` no longer used */
    const double ahora = relojPrueba_ >= 0.0 ? relojPrueba_
                                             : std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    dtAnim_ = tAnim_ < 0.0 ? 0.0f : (float)std::max(0.0, std::min(1.0 / 30.0, ahora - tAnim_));
    tAnim_ = ahora;
    for (auto it = anims_.begin(); it != anims_.end();) it = it->second.visto != cuadroAnim_ ? anims_.erase(it) : ++it;
    cuadroAnim_++;
    animando_ = false;
    launcherAway_ = anima(clv(180), st_.launcherCover.on ? 0.0f : 1.0f, 0.075f);
  }
  const int previousW = W_, previousH = H_;
  const float previousScale = sc_;
  W_ = w;
  H_ = h;
  /* The interface is drawn on a virtual canvas and then scaled to the panel's real pixel. With automatic size: the hub's
     card uses the desktop's logical height (here 1440, that is x1.5) and the viewer uses the physical height (2160, that is
     x2), because in 3D mode the panel stays at scale 1 and if the viewer followed the logical size the pill would come out
     at half height. With --ui-scale or Ctrl+Shift+7 / 8 the size is fixed by hand and rules over the rest. */
  const float relacion = altoLogico > 0.0f ? (float)h / altoLogico : 0.0f;
  sc_ = scUser_ > 0.25f ? std::max(0.5f, std::min(3.0f, scUser_))
        : relacion > 0.25f ? std::max(1.0f, std::min(2.0f, relacion))
                           : std::max(1.0f, std::min(2.0f, (float)h / 1080.0f));
  if (st_.panel && previousW && previousH && (w != previousW || h != previousH || previousScale != sc_))
    resetPanelMotion();
  const int vw = (int)std::lround((float)w / sc_), vh = (int)std::lround((float)h / sc_);
  btnOem_ = oemBox_ = oemYes_ = oemNo_ = {-10.0f, -10.0f, 0.0f, 0.0f};   /* (v1.48) */
  menuFg_ = {-10.0f, -10.0f, 0.0f, 0.0f};   /* (v1.69) */
  if (st_.padWindowFrame.canvas.w > 0) {
    drawPadWindowFrame(st_.padWindowFrame);
    return;
  }
  if (st_.desktopDepthView) {
    drawDepthDivider();
    if (st_.foveaZones.visible) drawFoveaZones(vw, vh);
    return;
  }
  if (st_.padLauncher.visible) {
    pal_ = paleta();
    drawPadLauncher(vw, vh);
    return;
  }
  if (st_.depthDiagnostic) drawDepthDivider();
  if (st_.foveaZones.visible) drawFoveaZones(vw, vh);   /* (2.7.9) under the panels, over the picture */
  if (st_.headPosePreview.visible && !st_.compactDepthCard) {
    const size_t first = v_.size();
    drawHeadPosePreview(vw,vh);
    diagnosticMap_ = place(hudlayout::Diagnostics,first,{});
    if (poseCaptureBox_.w > 0) poseCaptureBox_ = diagnosticMap_.bounds(poseCaptureBox_);
  }
  if (!st_.overlayOn && !st_.ask && !st_.panel && !cuadroFps() && !st_.oemAsk && st_.hazDepura.filas.empty() && !fgMenuShown() && st_.edgeHint <= 0.0f &&
      !st_.padDeskHints && st_.padGameGuide == pad::GameGuideView::Hidden && !st_.padKeyboard && !st_.compactDepthCard &&
      !st_.compactDepthMissing && st_.passiveNotice.empty()) return;
  pal_ = paleta();   /* (v1.16) the mode's, for everything in this frame */
  if (st_.panel && layoutEditor.open) {
    if (st_.marco || panelCaja_.w <= 0) panelCaja_ = {0,0,float(vw),float(vh)};
    const float factor = std::min({1.f,panelCaja_.w/850.f,panelCaja_.h/540.f});
    const float oldScale = sc_;
    sc_ *= factor;
    mx_ /= factor;
    my_ /= factor;
    drawLayoutEditor({panelCaja_.x/factor,panelCaja_.y/factor,panelCaja_.w/factor,panelCaja_.h/factor});
    layoutEditor.factor = factor;
    sc_ = oldScale;
    mx_ *= factor;
    my_ *= factor;
    drawPadPointer();
    return;
  }
  const float pointerX = mx_, pointerY = my_;
  auto hover = [&](const hudlayout::Transform &map) {
    const auto local = map.local(pointerX,pointerY);
    mx_ = local.x;
    my_ = local.y;
  };
  if (!st_.passiveNotice.empty()) {
    const size_t first = v_.size();
    fuente_ = hayBarlow_ ? 2 : 0;
    const bool centered = st_.passiveNoticeCentered;
    constexpr float margin = 20.0f, pad = 16.0f;
    const float height = centered ? 54.0f : 44.0f, size = centered ? 20.0f : 17.0f;
    const float width = std::min(textWidth(st_.passiveNotice, size) + 2.0f * pad, vw - 2.0f * margin);
    askPanel_ = {vw - margin - width, vh - margin - height, width, height};
    if (centered) {
      // In the middle of the screen, coming in and going out softly.
      askPanel_.x = std::round((vw - width) * 0.5f), askPanel_.y = std::round((vh - height) * 0.5f);
      alfaGlobal_ *= anima(clv(179), st_.passiveNoticeLeaving ? 0.0f : 1.0f, 0.085f, 1.0f, 0.0f);
    }
    if (width > 2.0f * pad && vh >= height + margin) {
      mask9(askPanel_, 0, 9.0f, canal(pal_.barra, 0), canal(pal_.barra, 1), canal(pal_.barra, 2), 0.96f);
      textoCabe(st_.passiveNotice, askPanel_.x + pad, askPanel_.y + (height - size) * 0.5f, size,
                width - 2.0f * pad, 1.0f, 1.0f, 1.0f, 0.98f);
    } else {
      askPanel_ = {};
    }
    if (layout[hudlayout::Notices].custom)
      askPanel_ = place(hudlayout::Notices,first,askPanel_).bounds(askPanel_);
    return;
  }
  if (st_.padKeyboard) {   /* (2.0) the controller's on-screen keyboard: nothing else */
    drawPadKeyboard();
    return;
  }
  if (st_.compactDepthCard) {
    const size_t first = v_.size();
    drawDepthThumbnail(vw, vh);
    if (st_.headPosePreview.visible) drawHeadPosePreview(vw, vh);
    diagnosticMap_ = place(hudlayout::Diagnostics,first,askPanel_);
    askPanel_ = diagnosticMap_.bounds(askPanel_);
    if (poseCaptureBox_.w > 0) poseCaptureBox_ = diagnosticMap_.bounds(poseCaptureBox_);
    return;
  }
  if (st_.padDeskHints) {   /* (2.0) the controller's buttons on the desktop: nothing else */
    const size_t first = v_.size();
    drawDeskHints(vw, vh);
    if (layout[hudlayout::Guide].custom)
      askPanel_ = place(hudlayout::Guide,first,askPanel_).bounds(askPanel_);
    return;
  }
  if (st_.padGameGuide != pad::GameGuideView::Hidden && !st_.overlayOn && !cuadroFps() && !st_.ask && !st_.oemAsk) {
    const size_t first = v_.size();
    drawGameHints(vw, vh);
    if (layout[hudlayout::Guide].custom)
      askPanel_ = place(hudlayout::Guide,first,askPanel_).bounds(askPanel_);
    return;
  }

  /* v0.79: the accent is the purple of the card's landscape (before, green) and the pill's background is the card's almost
     black grey: the two pieces look like one family. */
  /* experimental branch: the pill goes in light blue (the «AI» chip's) and the performance one in amber (the bolt's
     colour). The card at the edge stays purple: it is set again before painting it. */
  /* (v1.16) the pill with vkDaedalus's soft palette, like the rest (Rodolfo: «adapta el estilo cuadrado al del
     resto de la aplicacion»): its purple with the network and its amber in the performance mode */
  /* the Neural capsule's blue for the network (Rodolfo: «el boton de encendido no tiene el azul de neural»: the power sign
     and the capsule go in the same one) and vkDaedalus's amber in the performance mode */
  float accent[3];
  pillAccent(accent);
  float ink[4] = {0.93f, 0.94f, 0.96f, 1.0f};
  float dim[4] = {0.68f, 0.70f, 0.74f, 0.90f};
  if (!st_.hazDepura.filas.empty() && !st_.panel) {   /* (v1.18) the part of ShaderBeam's debug view, with or without a pill */
    fuente_ = hayBarlow_ ? 1 : 0;
    const size_t first = v_.size();
    dibujaDepuraHaz(vw, vh, ink, dim);
    place(hudlayout::Diagnostics,first,{});
  }

  // Clear the previous row before switching between the preview and the active controls.
  sw3D_ = swKnob_ = pillModo_ = depTrack_ = popTrack_ = depKnob_ = popKnob_ = {-10.0f, -10.0f, 0.0f, 0.0f};
  chkRecordar_ = {-10.0f, -10.0f, 0.0f, 0.0f};
  btnEngranaje_ = {-10.0f, -10.0f, 0.0f, 0.0f};
  btnEffectsEditor_ = btnEngranaje_;
  btnFpsToggle_ = btnEngranaje_;
  btnPeli_ = {-10.0f, -10.0f, 0.0f, 0.0f};
  btnNormal_ = btnDividido_ = btnSuave_ = {-10.0f, -10.0f, 0.0f, 0.0f};
  for (Rect &b : btnPre_) b = {-10.0f, -10.0f, 0.0f, 0.0f};
  btnRayo_ = menuRend_ = btnFoco_ = btnAM_[0] = btnAM_[1] = {-10.0f, -10.0f, 0.0f, 0.0f};
  for (int k = 0; k < 4; k++) rendTrack_[k] = rendFila_[k] = {-10.0f, -10.0f, 0.0f, 0.0f};
  for (Rect &r : parallaxOptions_) r = {};
  btnRed_ = {-10.0f, -10.0f, 0.0f, 0.0f};   /* there is no network button any more */
  cuadroFps_ = {-10.0f, -10.0f, 0.0f, 0.0f};   /* (v1.18) */
  p2dCerrar_ = p2dEfectos_ = p2dRend_ = p2dFg_ = p2dFgMenos_ = p2dFgMas_ = {-10.0f, -10.0f, 0.0f, 0.0f};   /* (v1.18) */
  // Give the drawer its own readout instead of painting rows underneath it.
  const bool fpsVisible = !st_.panel && !st_.ask && !st_.oemAsk && cuadroFps();
  const bool detachedFps = layout[hudlayout::Fps].custom;
  if (fpsVisible && (detachedFps || (!st_.overlayOn && (!st_.menuFg || st_.gpu.left)))) {
    const size_t first = v_.size();
    fuente_ = hayBarlow_ ? 1 : 0;
    const float alpha = alfaGlobal_;
    alfaGlobal_ *= clearOfLauncher(11, previousFps);
    dibujaCuadroFps((float)vw, st_.legado ? 76.0f : 56.0f, !st_.legado, false, accent, ink, dim);
    fpsBoxPainted_ = detachedFps ? place(hudlayout::Fps,first,cuadroFps_).bounds(cuadroFps_) : cuadroFps_;
    alfaGlobal_ = alpha;
  }
  const size_t hintStart = v_.size();
  drawCenterHint(vw, vh);
  if (v_.size() > hintStart) place(hudlayout::Guide,hintStart,{});
  const size_t controlStart = v_.size();
  if (st_.overlayOn) hover(controlMap_);
  /* (v1.18) the pill, on being shown again, becomes opaque little by little (what is no longer painted is forgotten: each
     time it comes out, it starts from zero) */
  if (st_.overlayOn) {
    alfaGlobal_ = anima(clv(70), 1.0f, 0.065f, 1.0f, 0.0f) * launcherAway_;
    // Fade in the new row without sliding any input targets underneath the pointer.
    if (!previewingPill() && !st_.legado) alfaGlobal_ *= anima(clv(239), 1.0f, 0.045f, 1.0f, 0.75f);
  }
  if (previewingPill()) {
    drawPillPreview(vw, accent, ink);
  } else if (st_.overlayOn && st_.pastilla2D) {
    dibujaPastilla2D(vw, accent, ink, dim);   /* (v1.18) on a screen without 3D: effects and frame generation */
  } else if (st_.overlayOn) {
    const bool leg = st_.legado;
    fuente_ = hayBarlow_ ? 1 : 0;   /* (v1.16) the letters of the rest of the application */
    const float aire = leg ? 16.0f : 6.0f, anchoDes = 140.0f;
    const float menuGap = leg ? 26.0f : 6.0f;
    const char *rotRec = idioma::tr("No volver a preguntar");
    const float anchoRec = 18.0f + 8.0f + textWidth(rotRec, 12.5f);
    // The legacy layout keeps its sliders. The compact layout opens them from the preset menu.
    const bool hubNormal = !leg && !st_.rendimiento;
    const bool conAuto = st_.focoVisible;
    const bool autoPuesto = st_.focoAuto && conAuto;
    const std::string nombreFoco = idioma::tr(st_.depthSource == depthmem::kOem ? "Relieve" : autoPuesto ? "Auto" : "Manual");   /* (v1.48) the OEM mode's two bars */
    const bool hayModo = st_.modoVisible && !leg && !st_.rendimiento && !hubNormal;
    /* the performance mode: a button with the bolt, the set preset and its menu's arrow */
    const char *nombrePre[3] = {idioma::tr("Suave"), idioma::tr("Medio"), idioma::tr("Intenso")};
    const std::string nombreRend = st_.preajuste >= 0 && st_.preajuste < 3 ? nombrePre[st_.preajuste] : idioma::tr("A mano");
    const float menuWidth = textWidth(st_.rendimiento ? nombreRend : nombreFoco, 13.0f);
    const float anchoBloque = st_.rendimiento || hubNormal ? (leg ? menuWidth + 48.0f : std::max(74.0f, menuWidth + 34.0f))
                              : (st_.recordarVisible ? std::max(anchoRec, hayModo ? 128.0f : 0.0f) : (hayModo ? 128.0f : 0.0f));
    // Reserve the wider label so switching sources does not move the power button.
    const bool hubConv = (hubNormal || st_.rendimiento) && !leg;
    const float anchoEnc = 32.0f;
    const char *nNeural = idioma::tr("Neural"), *nRendModo = idioma::tr("Rendimiento");
    /* (v1.45) over a game with the layer, the capsule says where the depth comes from */
    const bool oemMode = st_.depthSource == depthmem::kOem;   /* (v1.48) on: the capsule says what it goes back to */
    const int shownSource = oemMode ? st_.oemBase : st_.depthSource;
    /* (2.7.3) and, where neural rendering is at work in the game, where it acts */
    const std::string nFuente = pillSourceLabel(shownSource, st_.neuralAt);
    const float wModo = std::max({28.0f, textWidth(nNeural, 13.0f), textWidth(nRendModo, 13.0f),
                                  st_.depthSource > 0 ? std::max({textWidth(idioma::tr("Nativa"), 13.0f), textWidth("DLSS", 13.0f), textWidth(nFuente, 13.0f)}) : 0.0f});
    const float anchoModo = hubConv ? std::ceil(wModo) + 40.0f : 0.0f;
    const bool conOem = hubConv && st_.oemPill && !st_.fg.outsideOnly;
    const float anchoOem = conOem ? textWidth("OEM", 13.0f) + 30.0f : 0.0f;
    const float anchoSw = anchoEnc + (hubConv ? 5.0f + anchoModo : 0.0f) + (conOem ? 4.0f + anchoOem : 0.0f);
    /* in the performance mode and in the normal hub there are no sliders in the pill: the button goes next to the switch */
    float pw = (st_.rendimiento || hubNormal) ? aire + anchoSw + aire
                                              : aire + anchoSw + 26.0f + anchoDes + 24.0f + anchoDes + aire;
    if (anchoBloque > 0.0f) pw += menuGap + anchoBloque;
    const bool effectsEditor = st_.engranaje && st_.effectsButton;
    const char *settingsLabel = idioma::tr("Ajustes"), *effectsLabel = idioma::tr("Efectos");
    const float settingsWidth = leg ? std::max(36.0f, textWidth(settingsLabel, 10.5f) + 12.0f) : 34.0f;
    const float effectsWidth = leg ? std::max(36.0f, textWidth(effectsLabel, 10.5f) + 12.0f) : 34.0f;
    const float fpsWidth = leg ? 36.0f : 34.0f, toolGap = leg ? 6.0f : 4.0f;
    const float toolsWidth = (st_.engranaje ? settingsWidth + toolGap : 0.0f) +
                             (effectsEditor ? effectsWidth + toolGap : 0.0f) + (st_.effectsButton ? fpsWidth + toolGap : 0.0f);
    pw += toolsWidth;
    /* (v1.16) the two video kind buttons, next to the gear (Rodolfo: «pon los dos botones junto a la
       herramienta»), in the pill with the network and in the performance one; before, they went in the Relieve menu */
    const bool modosEnPastilla = (hubNormal || st_.rendimiento) && !leg && st_.modoVisible;
    const char *conversionLabel = modosEnPastilla ? idioma::tr("Conversión") : "";
    const float modeWidth = 40.0f;
    const float modeGroupWidth = modosEnPastilla ? 2.0f * modeWidth + 6.0f + 18.0f : 0.0f;
    pw += modeGroupWidth;
    /* (v1.18) «Movie Mode», to the left of those buttons (or of the gear): only with a video at film pace */
    const std::string nPeliTexto = st_.peliHz > 0 ? "Movie Mode · " + std::to_string(st_.peliHz) + " Hz" : std::string("Movie Mode");
    const char *nPeli = nPeliTexto.c_str();
    const float anchoPeli = st_.peliVisible ? 14.0f + textWidth(nPeli, 13.0f) + 14.0f : 0.0f;
    if (anchoPeli > 0.0f) pw += 12.0f + anchoPeli;
    /* the keys, in one line. If the pill comes out narrow, the letter shrinks instead of sticking out. */
    /* in the performance mode the Depth and Pop-out keys do nothing: they do not come out */
    const std::string teclas =
        (st_.rendimiento || (hubNormal && autoPuesto))
            ? (!st_.teclasRendimiento.empty() ? st_.teclasRendimiento
                                              : std::string(idioma::tr("Ctrl+Shift+  1 el 3D · F1 oculta · Esc sale")))
        : !st_.teclas.empty() ? st_.teclas : std::string(idioma::tr("Ctrl+Shift+  1 el 3D · F1 oculta · Esc sale"));
    // Only the legacy row reserves room for printed shortcuts.
    if (leg && st_.rendimiento)
      pw = std::max(pw, 2.0f * aire + textWidth(teclas, 9.5f) + toolsWidth);

    pw = std::min(pw, (float)vw - 48.0f);
    const bool compacta = !leg;
    const float ph = compacta ? 44.0f : 76.0f;
    const float dy = compacta ? -11.0f : 0.0f;   /* what is inside, centred in the new height */
    panelW_ = pw;
    panelH_ = ph;
    const float x0 = (float)vw - pw, y0 = 0.0f;
    pillPanel_ = {x0, y0, pw, ph};
    if (compacta) drawCompactPlate(accent);
    else mask9({x0, y0 - 8.0f, pw + 8.0f, ph + 8.0f}, 1, 8.0f, Hud::canal(pal_.barra, 0), Hud::canal(pal_.barra, 1), Hud::canal(pal_.barra, 2), 0.94f);
    drawCrtRefresh(ink);

    // Hit3D is independent of the depth source and the menu.
    sw3D_ = {x0 + aire, y0 + 17.0f + dy, anchoEnc, 32.0f};
    swKnob_ = {-10.0f, -10.0f, 0.0f, 0.0f};
    {
      const bool hov3 = sw3D_.inside(mx_, my_);
      const Rect ico{sw3D_.x + 6.0f, sw3D_.y + 6.0f, 20.0f, 20.0f};
      /* (v1.18) from grey to the accent on turning on, and a little lighter with the mouse, little by little */
      const float en = anima(clv(60), st_.weaveOn ? 1.0f : 0.0f, 0.070f), r3 = realce(clv(61), hov3);
      const float t = 1.0f + 0.12f * r3, g = 0.24f + 0.08f * r3;
      mask9(sw3D_, 0, compacta ? 16.0f : 4.0f, mezcla(g, std::min(1.0f, accent[0] * t), en), mezcla(g + 0.02f, std::min(1.0f, accent[1] * t), en),
            mezcla(g + 0.05f, std::min(1.0f, accent[2] * t), en), 0.95f);
      const float powerInk = compacta ? 0.08f : 1.0f;
      icono(ico, icoEncender_, mezcla(0.80f, powerInk, en), mezcla(0.82f, powerInk, en), mezcla(0.86f, powerInk, en), mezcla(0.85f + 0.15f * r3, 1.0f, en));
    }
    pillModo_ = {-10.0f, -10.0f, 0.0f, 0.0f};
    if (hubConv) {
      pillModo_ = {sw3D_.x + sw3D_.w + 5.0f, y0 + 17.0f + dy, anchoModo, 32.0f};
      const bool rend = st_.rendimiento || (oemMode && st_.oemBase == 5), hovM = pillModo_.inside(mx_, my_);
      /* (v1.16) the soft palette's purple or amber. (v1.48) With the OEM mode on it is off: grey */
      const float c[3] = {oemMode ? 0.46f : accent[0], oemMode ? 0.48f : accent[1], oemMode ? 0.52f : accent[2]};
      const float hover = realce(clv(62), hovM);
      mask9(pillModo_, 0, 16.0f, c[0], c[1], c[2], 0.21f + 0.12f * hover);
      const float r = mezcla(c[0], 1.0f, 0.35f), g = mezcla(c[1], 1.0f, 0.35f), b = mezcla(c[2], 1.0f, 0.35f);
      const Rect &icon = rend ? icoRayo_ : shownSource == 1 ? icoChip_ : icoCapas_;
      icono({pillModo_.x + 9.0f, pillModo_.y + 7.0f, 18.0f, 18.0f}, icon, r, g, b, 1.0f);
      text(rend ? std::string(nRendModo) : nFuente, pillModo_.x + 31.0f, pillModo_.y + 8.0f, 13.0f, r, g, b, 1.0f);
    }
    /* (v1.48) the OEM mode's pill, to the right of it: purple when on, and dark with purple letters when off */
    if (conOem) {
      btnOem_ = {pillModo_.x + pillModo_.w + 4.0f, pillModo_.y, anchoOem, 32.0f};
      const bool hovO = btnOem_.inside(mx_, my_);
      const float on = anima(clv(90), oemMode || st_.oemAsk ? 1.0f : 0.0f, 0.070f), ro = realce(clv(91), hovO);
      mask9(btnOem_, 0, 16.0f, kOemPurple[0], kOemPurple[1], kOemPurple[2], mezcla(0.24f + 0.16f * ro, 0.95f, on));
      text("OEM", btnOem_.x + 0.5f * anchoOem, btnOem_.y + 8.0f, 13.0f, mezcla(0.82f, 0.06f, on), mezcla(0.68f, 0.03f, on), mezcla(1.0f, 0.10f, on), 1.0f, true);
    }

    auto slider = [&](Rect *track, Rect *knob, const char *label, float frac, const std::string &value) {
      const float tx = track->x, ty = track->y;
      text(label, tx, ty - 23.0f, 12.0f, dim[0], dim[1], dim[2], dim[3]);
      text(value, tx + track->w - textWidth(value, 12.0f), ty - 23.0f, 12.0f, ink[0], ink[1], ink[2], ink[3]);
      solid(tx, ty, track->w, 4.0f, 0.30f, 0.32f, 0.35f, 0.9f);
      const float kx = tx + frac * track->w;
      solid(tx, ty, kx - tx, 4.0f, accent[0], accent[1], accent[2], 0.95f);
      const float kr = 8.0f;   /* a square head, like the rest of the pill */
      solid(kx - kr, ty + 2.0f - kr, 2.0f * kr, 2.0f * kr, 0.95f, 0.96f, 0.98f, 1.0f);
      *knob = {kx - kr, ty + 2.0f - kr, 2.0f * kr, 2.0f * kr};
    };
    /* In legacy mode the left one is the plane that stays still on the screen (what the settings window calls `apoyo`);
       with the converter it is how much depth the network gives. */
    if (!st_.rendimiento && !hubNormal) {
      depTrack_ = {sw3D_.x + anchoSw + 26.0f, y0 + 41.0f, anchoDes, 4.0f};
      popTrack_ = {depTrack_.x + anchoDes + 24.0f, y0 + 41.0f, anchoDes, 4.0f};
      slider(&depTrack_, &depKnob_, leg ? idioma::tr("Plano de apoyo") : idioma::tr("Profundidad"), (float)st_.depth / 100.0f,
             std::to_string(st_.depth));
      slider(&popTrack_, &popKnob_, idioma::tr("Salida"), (float)(st_.popout + 50) / 100.0f, std::to_string(st_.popout));
    } else {
      depTrack_ = popTrack_ = depKnob_ = popKnob_ = {-10.0f, -10.0f, 0.0f, 0.0f};
    }

    const float bloqueX = (st_.rendimiento || hubNormal) ? sw3D_.x + anchoSw + menuGap : popTrack_.x + anchoDes + 26.0f;
    const bool cabeBloque = anchoBloque > 0.0f && bloqueX + anchoBloque + toolsWidth + aire <= x0 + pw + 0.5f;
    // Keep the tools anchored to the right as optional controls appear.
    float toolsLeft = x0 + pw - aire;
    const auto toolBox = [&](float width) {
      toolsLeft -= width;
      const float height = compacta ? 34.0f : 44.0f;
      const Rect box{toolsLeft, y0 + (ph - height) * 0.5f, width, height};
      toolsLeft -= toolGap;
      return box;
    };
    if (st_.engranaje) {
      btnEngranaje_ = toolBox(settingsWidth);
      drawPillTool(btnEngranaje_, icoEngranaje_, settingsLabel, ink);
      if (effectsEditor) {
        btnEffectsEditor_ = toolBox(effectsWidth);
        drawPillTool(btnEffectsEditor_, icoEfectos_, effectsLabel, ink);
      }
    }
    if (st_.effectsButton) drawFpsToggle(toolBox(fpsWidth), accent);

    // Switch the 3D input without leaving playback. The selected landscape has a short underline.
    auto dibujaModos = [&](Rect b0, Rect b1, const float *bajo) {
      btnNormal_ = b0;
      btnDividido_ = b1;
      const Rect boxes[] = {b0, b1};
      for (int i = 0; i < 2; i++) {
        const Rect &b = boxes[i];
        const bool active = i == 0 ? st_.modo3d == 1 : st_.modo3d >= 2;
        const float light = active ? 1.0f : (b.inside(mx_, my_) ? 0.85f : 0.66f);
        if (i == 0) {
          paisaje(b, 1.0f, light, 4.0f, bajo, accent);
        } else {
          // The two frames always identify SBS. A dotted seam indicates smoothing.
          const float half = (b.w - 4.0f) * 0.5f;
          paisaje({b.x, b.y, half, b.h}, 0.5f, light, 3.0f, bajo, accent);
          paisaje({b.x + half + 4.0f, b.y, half, b.h}, 0.5f, light, 3.0f, bajo, accent);
          if (st_.modo3d == 3 || (st_.modo3d != 2 && st_.suavizado))
            for (int k = 0; k < 4; k++)
              solid(b.x + half + 1, b.y + 4 + k * 4, 2, 2, light, light, light, 0.85f);
        }
        if (active) mask9({b.x + b.w * 0.25f, b.y + b.h + 2, b.w * 0.5f, 2}, 0, 1, accent[0], accent[1], accent[2], 0.95f);
      }
    };
    /* ---- «Movie Mode» (v1.18): set, filled with the accent; removed, a capsule like the others ---- */
    if (anchoPeli > 0.0f) {
      const float derP = toolsLeft - 6.0f - modeGroupWidth;
      btnPeli_ = {derP - anchoPeli, y0 + (ph - 30.0f) * 0.5f, anchoPeli, 30.0f};
      const bool hovP = btnPeli_.inside(mx_, my_);
      const float rp = realce(clv(67), hovP), en = anima(clv(68), st_.peli ? 1.0f : 0.0f, 0.070f);
      mask9(btnPeli_, 0, compacta ? 15.0f : 4.0f, mezcla(canalMezcla(pal_.control, pal_.controlHov, 0, rp), accent[0], en),
            mezcla(canalMezcla(pal_.control, pal_.controlHov, 1, rp), accent[1], en),
            mezcla(canalMezcla(pal_.control, pal_.controlHov, 2, rp), accent[2], en), 1.0f);
      text(nPeli, btnPeli_.x + 14.0f, btnPeli_.y + 6.5f, 13.0f, mezcla(ink[0], 0.08f, en), mezcla(ink[1], 0.09f, en), mezcla(ink[2], 0.11f, en),
           st_.peli || hovP ? 1.0f : 0.90f);
    }
    if (modosEnPastilla) {
      const float derM = toolsLeft - 6.0f;
      const float barra[3] = {canal(pal_.barra, 0), canal(pal_.barra, 1), canal(pal_.barra, 2)};
      const Rect normal{derM - 2.0f * modeWidth - 6.0f, y0 + 5.0f, modeWidth, 34.0f};
      const Rect split{derM - modeWidth, normal.y, modeWidth, normal.h};
      solid(normal.x - 6.0f, normal.y + 7.0f, 1.0f, 20.0f, 1.0f, 1.0f, 1.0f, 0.18f);
      dibujaModos({normal.x + 3, normal.y + 6, normal.w - 6, 22}, {split.x + 3, split.y + 6, split.w - 6, 22}, barra);
      // Both mouse and pad keep the full target around each landscape.
      btnNormal_ = normal;
      btnDividido_ = split;
    }
    if (cabeBloque && hayModo) {
      const float bw = (anchoBloque - 8.0f) * 0.5f, bh = 30.0f;
      const float by = st_.recordarVisible ? y0 + 9.0f : y0 + 18.0f;
      const float barra[3] = {Hud::canal(pal_.barra, 0), Hud::canal(pal_.barra, 1), Hud::canal(pal_.barra, 2)};
      dibujaModos({bloqueX, by, bw, bh}, {bloqueX + bw + 8.0f, by, bw, bh}, barra);
    }

    /* ---- the performance mode: the bolt's button (experimental branch) ---- It says the set preset («A mano» if the
       values are none of theirs) and drops the mode's menu below the pill. Open, it goes filled with amber. */
    if (cabeBloque && st_.rendimiento) {
      const float by = y0 + 18.0f + dy, bh = 30.0f;
      btnRayo_ = {bloqueX, by, anchoBloque, bh};
      const bool abierto = st_.menuRendimiento, hov = btnRayo_.inside(mx_, my_);
      const float rr = realce(clv(65), hov);   /* (v1.18) */
      if (abierto) mask9(btnRayo_, 0, compacta ? 15.0f : 4.0f, accent[0], accent[1], accent[2], 0.95f);
      else mask9(btnRayo_, 0, compacta ? 15.0f : 4.0f, canalMezcla(pal_.control, pal_.controlHov, 0, rr), canalMezcla(pal_.control, pal_.controlHov, 1, rr), canalMezcla(pal_.control, pal_.controlHov, 2, rr), 1.0f);
      const float t[3] = {abierto ? 0.10f : ink[0], abierto ? 0.08f : ink[1], abierto ? 0.04f : ink[2]};
      text(nombreRend, bloqueX + (compacta ? 10.0f : 14.0f), by + 6.5f, 13.0f, t[0], t[1], t[2], abierto || hov ? 1.0f : 0.90f);
      icono({btnRayo_.x + btnRayo_.w - (compacta ? 19.0f : 24.0f), by + 9.0f, 12.0f, 12.0f}, icoBajar_, t[0], t[1], t[2], abierto || hov ? 1.0f : 0.80f);
    }
    /* ---- the normal hub: the «AI» chip's button (experimental branch) ---- The chip alone, in its light blue stroke
       (without a background of its own), «Auto» or «Manual» and the menu's arrow. Open, the button is tinted blue instead
       of being filled. */
    if (cabeBloque && hubNormal) {
      const float by = y0 + 18.0f + dy, bh = 30.0f;
      btnFoco_ = {bloqueX, by, anchoBloque, bh};
      const bool abierto = st_.menuNormal, hov = btnFoco_.inside(mx_, my_);
      const float rfo = realce(clv(66), hov);   /* (v1.18) */
      if (abierto) mask9(btnFoco_, 0, compacta ? 15.0f : 4.0f, accent[0], accent[1], accent[2], 0.28f + 0.08f * rfo);
      else mask9(btnFoco_, 0, compacta ? 15.0f : 4.0f, canalMezcla(pal_.control, pal_.controlHov, 0, rfo), canalMezcla(pal_.control, pal_.controlHov, 1, rfo), canalMezcla(pal_.control, pal_.controlHov, 2, rfo), 1.0f);
      /* (v1.16) without the chip or the spanner: the icon only goes in the capsule on the left */
      text(nombreFoco, bloqueX + (compacta ? 10.0f : 14.0f), by + 6.5f, 13.0f, ink[0], ink[1], ink[2], abierto || hov ? 1.0f : 0.90f);
      icono({btnFoco_.x + btnFoco_.w - (compacta ? 19.0f : 24.0f), by + 9.0f, 12.0f, 12.0f}, icoBajar_, ink[0], ink[1], ink[2], abierto || hov ? 1.0f : 0.80f);
    }

    /* ---- «do not ask again», inside the video ---- It is the same checkbox as the card at the edge. Ticked, this
       application goes straight to 3D the next time (with the kind set above); it is unticked right here and the service
       asks again. It only comes out when the video came through the service, which is the one that keeps the choice. */
    auto drawCheck = [&](Rect caja, bool checked, bool hov) {
      if (checked) {
        mask9(caja, 0, 5, accent[0], accent[1], accent[2], 1);
        icono({caja.x + 2, caja.y + 2, caja.w - 4, caja.h - 4}, icoPalomita_, 0.07f, 0.08f, 0.10f, 1);
      } else {
        mask9(caja, 0, 5, ink[0], ink[1], ink[2], hov ? 0.95f : 0.52f);
        mask9({caja.x + 2, caja.y + 2, caja.w - 4, caja.h - 4}, 0, 3, 0.09f, 0.11f, 0.14f, 1);
      }
    };
    auto dibujaRecordar = [&](Rect caja) {
      chkRecordar_ = {caja.x - 6.0f, caja.y - 5.0f, anchoRec + 12.0f, caja.h + 10.0f};
      const bool hov = chkRecordar_.inside(mx_, my_);
      drawCheck(caja, st_.recordar, hov);
      text(rotRec, caja.x + 26.0f, caja.y + (caja.h - 16.0f) * 0.5f, 12.5f, ink[0], ink[1], ink[2], hov ? 1.0f : 0.88f);
    };
    if (cabeBloque && st_.recordarVisible && !st_.rendimiento && !hubNormal)
      dibujaRecordar(hayModo ? Rect{bloqueX, y0 + 49.0f, 16.0f, 16.0f} : Rect{bloqueX, y0 + 24.0f, 18.0f, 18.0f});

    float cabe = pw - 2.0f * aire - toolsWidth;
    /* with the «do not ask again» checkbox below the buttons, the line does not go past it (v1.09: with changed shortcuts
       the line is long and went under its letters) */
    if (cabeBloque && st_.recordarVisible && !st_.rendimiento && !hubNormal) cabe = std::min(cabe, bloqueX - 14.0f - (x0 + aire));
    const float tamTeclas = std::min(10.5f, 10.5f * cabe / std::max(1.0f, textWidth(teclas, 10.5f)));
    if (!compacta) text(teclas, x0 + aire, y0 + 58.0f, tamTeclas, dim[0], dim[1], dim[2], 0.72f);
    /* (v1.16) in the 56 pill the keys come out on hovering it (without an open menu) */
    /* (v1.16) with the moment's notice hanging below the pill («vídeo normal» on clicking its button), the help goes below
       it and not on top (Rodolfo, with a photo of the two overlapping: «correct this overlap») */
    const float bajoAviso = !info_.empty() && st_.overlayOn ? 30.0f : 0.0f;
    /* (3.0.56) not over the panel's title bar options, nor with their menu open: their own name and help go there */
    const bool onChips = st_.panel && st_.marco && chipsLeft_ >= 0.0f &&
                         (st_.teselaMenu >= 0 || (mx_ >= chipsLeft_ - 8.0f && my_ <= panelCerrar_.y + panelCerrar_.h + 8.0f));
    if (compacta && pillPanel_.inside(mx_, my_) && !st_.menuNormal && !st_.menuRendimiento && !onChips &&
        !(pillModo_.w > 0.0f && pillModo_.inside(mx_, my_)) && !btnOem_.inside(mx_, my_)) {
      std::vector<std::string> lineas;
      if (sw3D_.inside(mx_, my_)) lineas.push_back(std::string(idioma::tr(st_.weaveOn ? "Apagar" : "Encender")) + " 3D");
      else if (btnNormal_.inside(mx_, my_)) lineas.push_back(conversionLabel);
      else if (btnDividido_.inside(mx_, my_)) lineas.push_back("SBS");
      else if (btnEngranaje_.inside(mx_, my_)) lineas.push_back(settingsLabel);
      else if (btnEffectsEditor_.inside(mx_, my_)) lineas.push_back(effectsLabel);
      else if (btnFpsToggle_.inside(mx_, my_)) lineas.push_back("FPS");
      lineas.push_back(teclas);
      const float wT = textWidth(teclas, 12.5f) + 24.0f;
      cajaAyuda(lineas, std::max(8.0f, x0 + pw - 8.0f - wT), y0 + ph + 8.0f + bajoAviso, 12.5f);
    }
    /* (v1.12) the help of the pill's Neural | Rendimiento switch, like the panel's */
    if (pillModo_.w > 0.0f && pillModo_.inside(mx_, my_) && !st_.menuNormal && !st_.menuRendimiento) {
      std::vector<std::string> lineas;
      if (st_.rendimiento || (st_.depthSource != 1 && !oemMode)) lineas = renglones(
          idioma::tr(st_.rendimiento ? "La profundidad sale de la propia imagen en el procesador (~9 ms por mapa), sin tocar la tarjeta: más basta, pero más estable. La pastilla lleva un rayo con su menú (los preajustes y los ajustes finos), y la frecuencia variable queda como en el escritorio."
                                     : "La red Depth Anything: la forma de verdad de cada objeto. Ocupa la tarjeta: ~1,1 GB y 14-18 ms por mapa."),
          12.5f, 420.0f);
      if (st_.depthSource == 3 && !st_.rendimiento) lineas.clear();   /* (v1.45) the network's help only for the network */
      if (oemMode) lineas = {idioma::tr("El modo OEM está puesto: un clic aquí vuelve a este modo.")};   /* (v1.48) */
      if (st_.depthSource > 0 && !oemMode) lineas.push_back(idioma::tr("Clic derecho: cambia el modo de profundidad"));   /* (v1.45) Rodolfo */
      cajaAyuda(lineas, std::min(pillModo_.x, (float)vw - 24.0f - 440.0f), pillPanel_.y + pillPanel_.h + 8.0f + bajoAviso, 12.5f);
    }
    if (conOem && btnOem_.inside(mx_, my_) && !st_.menuNormal && !st_.menuRendimiento && !st_.oemAsk)   /* (v1.48) */
      cajaAyuda(renglones(idioma::tr("Modo SAMSUNG: como su programa con los juegos. La geometría tal cual, casi todo detrás de la pantalla, y plano en los menús. La primera vez avisa: puede disparar un antitrampas."), 12.5f, 420.0f),
                std::min(btnOem_.x, (float)vw - 24.0f - 440.0f), pillPanel_.y + pillPanel_.h + 8.0f + bajoAviso, 12.5f);

    /* Both menus share the same axis selector. Turning it off leaves the intensity and stabilization settings intact. */
    const float axesHeight = st_.parallaxAxes >= 0 ? 64.0f : 0.0f;
    const auto detailHeader = [&](const Rect &icon, const char *title) {
      drawPlaybackCard(menuRend_, accent, 18);
      drawPlaybackIcon({menuRend_.x + 16, menuRend_.y + 8, 22, 22}, icon, accent);
      textoCabe(title, menuRend_.x + 46, menuRend_.y + 11, 12.5f, menuRend_.w - 62, ink[0], ink[1], ink[2], 1);
    };
    const auto detailOption = [&](Rect button, bool active, bool hovered) {
      if (active) mask9(button, 0, 15, accent[0], accent[1], accent[2], 0.95f);
      else mask9(button, 0, 15, 1, 1, 1, hovered ? 0.16f : 0.07f);
    };
    auto drawAxes = [&](float x, float y, float w) {
      float titleWidth = w;
      if (st_.parallaxAxes > 0) {
        const char *label = idioma::tr("Estabilizar");
        const float width = std::min(0.46f * w, textWidth(label, 12.0f) + 28.0f);
        Rect &check = parallaxOptions_[3];
        check = {x + w - width, y, width, 24.0f};
        const bool hovered = check.inside(mx_, my_);
        drawCheck({check.x + 3.0f, y + 4.0f, 16.0f, 16.0f}, st_.parallaxSteady, hovered);
        textoCabe(label, check.x + 25.0f, y + 4.0f, 12.0f, width - 25.0f, ink[0], ink[1], ink[2], hovered ? 1.0f : 0.9f);
        titleWidth -= width + 8.0f;
      }
      textoCabe(idioma::tr("Paralaje de la cabeza"), x, y + 4.0f, 12.0f, titleWidth, dim[0], dim[1], dim[2], dim[3]);
      const char *choices[3] = {idioma::tr("Apagado"), idioma::tr("Horizontal"), idioma::tr("Ambos ejes")};
      const float bw = (w - 12.0f) / 3.0f;
      for (int k = 0; k < 3; ++k) {
        Rect &button = parallaxOptions_[k];
        button = {x + (float)k * (bw + 6.0f), y + 28.0f, bw, 30.0f};
        const bool active = st_.parallaxAxes == k, hovered = button.inside(mx_, my_);
        detailOption(button, active, hovered);
        textoCabe(choices[k], button.x + bw * 0.5f, button.y + 7.0f, 12.5f, bw - 12.0f, active ? 0.10f : ink[0],
                  active ? 0.08f : ink[1], active ? 0.04f : ink[2], active || hovered ? 1.0f : 0.85f, true);
      }
    };
    /* ---- the bolt's menu (experimental branch) ---- It hangs below the pill, against its right edge: the three presets
       and the performance mode's four fine sliders, which take effect as they are moved. On hovering a preset or a row, the
       box with what it changes comes out on its left. */
    if (st_.rendimiento && st_.menuRendimiento && btnRayo_.w > 0.0f) {
      const float mw = std::min(400.0f, (float)vw - 48.0f), pad = 16.0f, filaAlto = 50.0f;
      const char *nota = idioma::tr("Volver a la red: el interruptor Neural | Rendimiento del panel");
      const float mh = 78.0f + (st_.parallaxAxes == 0 ? 3.0f : 4.0f) * filaAlto + axesHeight + 26.0f;
      const float mx0 = x0 + pw - mw, my0 = y0 + ph + 6.0f;   /* (v1.16) below again, against its right edge */
      menuRend_ = {mx0, my0, mw, mh};
      detailHeader(icoRayo_, idioma::tr("MODO RENDIMIENTO"));
      std::string ayuda;
      float ayudaY = 0.0f;
      /* the three presets, in one row */
      const std::string ayudaPre[3] = {
          idioma::tr("Mezcla 25 % · relieve x0,75 · topes x2 · paralaje x1,5. Hasta ~32 px entre los ojos y casi nada aplastado: para sesiones largas."),
          idioma::tr("Mezcla 35 % · relieve x1 · topes x2,75 · paralaje x2. Hasta ~43 px entre los ojos y casi nada aplastado: el de fábrica."),
          idioma::tr("Mezcla 50 % · relieve x1,5 · topes x2,75 · paralaje x3. Hasta ~52 px entre los ojos; un 20 % del cuadro toca el tope. Más 3D, cansa antes.")};
      const float bw = (mw - 2.0f * pad - 12.0f) / 3.0f;
      for (int k = 0; k < 3; k++) {
        btnPre_[k] = {mx0 + pad + (float)k * (bw + 6.0f), my0 + 36.0f, bw, 30.0f};
        const bool puesto = st_.preajuste == k, hov = btnPre_[k].inside(mx_, my_);
        detailOption(btnPre_[k], puesto, hov);
        textoCabe(nombrePre[k], btnPre_[k].x + bw * 0.5f, btnPre_[k].y + 7.0f, 12.5f, bw - 12.0f, puesto ? 0.10f : ink[0],
                  puesto ? 0.08f : ink[1], puesto ? 0.04f : ink[2], puesto || hov ? 1.0f : 0.85f, true);
        if (hov) ayuda = ayudaPre[k], ayudaY = btnPre_[k].y;
      }
      /* the four sliders: mix, strength, reach and parallax (ranges in rendimiento.h) */
      const char *rotulo[4] = {idioma::tr("Mezcla: suelo ↔ imagen"), idioma::tr("Fuerza del relieve"),
                               idioma::tr("Alcance del relieve"), idioma::tr(st_.parallaxAxes >= 0 ? "Intensidad" : "Paralaje de la cabeza")};
      const std::string ayudaFila[4] = {
          idioma::tr("Hacia 0 %: un plano inclinado, estable, igual en cada cuadro. Hacia 100 %: lo cercano se separa más del fondo, pero también sale hacia delante lo nítido aunque esté lejos (los subtítulos)."),
          idioma::tr("Más fuerza = más 3D. Pero si la fuerza pasa del alcance, el relieve se aplasta contra el tope y se ve como recortes planos: súbelo junto con el alcance."),
          idioma::tr("Los topes por ojo (+12,67 / -9,98 px de fábrica), multiplicados. Más alcance deja más 3D sin aplastar; demasiado cansa la vista (unos 98 px entre los ojos ya molestaban)."),
          idioma::tr("Con `paralaje = 0,5` en serve.conf, x2 es la geometría real. Más exagera el efecto de ventana al mover la cabeza; menos lo calma.")};
      auto conComa = [](float v, int dec) {
        char b[32];
        std::snprintf(b, sizeof b, "%.*f", dec, (double)v);
        for (char *q = b; *q; q++)
          if (*q == '.') *q = idioma::decimal();
        return std::string(b);
      };
      for (int k = 0; k < 4; k++) {
        float fy = my0 + 78.0f + (float)k * filaAlto;
        if (k == 3 && st_.parallaxAxes >= 0) {
          drawAxes(mx0 + pad, fy, mw - 2.0f * pad);
          if (st_.parallaxAxes == 0) break;
          fy += axesHeight;
        }
        rendFila_[k] = {mx0, fy, mw, filaAlto};
        const rendimiento::Rango &r = rendimiento::kRangos[k];
        const float v = st_.rendValor[k];
        const float frac = std::max(0.0f, std::min(1.0f, (v - r.lo) / (r.hi - r.lo)));
        const std::string valor = k == 0 ? std::to_string((int)std::lround(v * 100.0f)) + " %"
                                         : "x" + conComa(v, k == 3 ? 1 : 2);
        const bool hov = rendFila_[k].inside(mx_, my_);
        if (hov) mask9({mx0 + 6, fy, mw - 12, filaAlto}, 0, 12, 1, 1, 1, 0.04f);
        drawPlaybackSlider(rendTrack_[k], mx0 + pad, fy, mw - 2 * pad, rotulo[k], valor, frac, accent, ink);
        if (hov && ayuda.empty()) ayuda = ayudaFila[k], ayudaY = fy;
      }
      textoCabe(nota, mx0 + pad, my0 + mh - 22.0f, 11.0f, mw - 2.0f * pad, dim[0], dim[1], dim[2], 0.70f);
      /* the help box, to the left of the menu (or below, if it does not fit on the left) */
      if (!ayuda.empty()) {
        const float tam = 12.5f;
        const std::vector<std::string> lineas = renglones(ayuda, tam, 360.0f);
        float aw = 0.0f;
        for (const std::string &l : lineas) aw = std::max(aw, textWidth(l, tam));
        aw += 24.0f;
        const float ah = 14.0f + 19.0f * (float)lineas.size();
        float ax = mx0 - 10.0f - aw, ay = std::min(ayudaY, (float)vh - 12.0f - ah);
        if (ax < 12.0f) ax = std::max(12.0f, mx0 + mw - aw), ay = my0 + mh + 8.0f;
        cajaAyuda(lineas, ax, ay, tam);
      }
    }

    /* ---- the normal hub's menu (experimental branch) ---- It hangs below the pill like the bolt's: Auto | Manual; in
       Manual, Depth and Pop-out; in Auto, what was computed (the saliency's plane and the Pop-out that gives the largest
       relief without squashing the image). Below, the kind of video and the «do not ask again» checkbox. */
    reachTrack_ = parallaxTrack_ = strengthTrack_ = {-10.0f, -10.0f, 0.0f, 0.0f};
    for (Rect &b : btnRelief_) b = {-10.0f, -10.0f, 0.0f, 0.0f};
    if (hubNormal && st_.menuNormal && btnFoco_.w > 0.0f) {
      const float mw = std::min(400.0f, (float)vw - 48.0f), pad = 16.0f, filaAlto = 50.0f, tam = 12.0f;
      const float mx0 = x0 + pw - mw;   /* (v1.16) below the pill again, on its right */
      const bool manual = !autoPuesto;
      std::vector<std::string> nota;
      if (!manual)
        nota = renglones(st_.reachMargin >= 0
                             ? idioma::tr("La saliencia elige el plano de la pantalla en cada escena; el alcance se ajusta a la distancia de tus ojos, más el margen de abajo, y la salida se calcula para el mayor relieve sin aplastar la imagen contra él.")
                             : idioma::tr("La saliencia elige el plano de la pantalla en cada escena; el alcance se ajusta a la distancia de tus ojos (0,3° de paralaje) y la salida se calcula para el mayor relieve sin aplastar la imagen contra él."),
                         tam, mw - 2.0f * pad);
      /* without a converter the Auto | Manual row does not come out: the sliders start at the top */
      const float filaAM = conAuto ? 42.0f : 0.0f;
      /* (v1.68) the three presets, in their own row: in Auto and in the OEM mode (in Manual the strength is Salida's) */
      const relief::Preset *presets = relief::presetsOf(st_.reliefWhose);
      const bool withPresets = presets && (oemMode || !manual);
      const float presetRow = withPresets ? 42.0f : 0.0f;
      float alto = 36.0f + filaAM + presetRow + (manual ? 2.0f * filaAlto : 18.0f * (float)nota.size() + 30.0f);
      if (st_.reliefStrength >= 0 && withPresets) alto += filaAlto;
      if (st_.reachMargin >= 0) alto += filaAlto;
      alto += axesHeight;
      if (st_.headParallax >= 0 && st_.parallaxAxes != 0) alto += filaAlto;
      if (st_.modoVisible && !modosEnPastilla) alto += 46.0f;
      if (st_.recordarVisible) alto += 32.0f;
      alto += 8.0f;
      const float my0 = y0 + ph + 6.0f;
      menuRend_ = {mx0, my0, mw, alto};
      detailHeader(icoDeslizadores_, idioma::tr("RELIEVE"));
      std::string ayuda;
      float ayudaY = 0.0f;
      const char *opc[2] = {idioma::tr("Auto"), idioma::tr("Manual")};
      const float bw = (mw - 2.0f * pad - 6.0f) * 0.5f;
      for (int k = 0; k < 2 && conAuto; k++) {
        btnAM_[k] = {mx0 + pad + (float)k * (bw + 6.0f), my0 + 36.0f, bw, 30.0f};
        const bool puesto = (k == 0) == st_.focoAuto, hov = btnAM_[k].inside(mx_, my_);
        detailOption(btnAM_[k], puesto, hov);
        textoCabe(opc[k], btnAM_[k].x + bw * 0.5f, btnAM_[k].y + 7.0f, 12.5f, bw - 12.0f, puesto ? 0.06f : ink[0],
                  puesto ? 0.10f : ink[1], puesto ? 0.16f : ink[2], puesto || hov ? 1.0f : 0.85f, true);
        if (hov) {
          ayuda = idioma::tr(k == 0 ? "Auto: en cada escena la saliencia busca lo que más llama la atención (una cara, un objeto) y lo deja en el plano de la pantalla, nítido. El alcance se ajusta a la distancia de tus ojos para no pasar de 0,3° de paralaje y la salida se calcula para el mayor relieve que cabe sin aplastar la imagen. Sigue al contenido y salta en los cortes de escena."
                                    : "Manual: tú eliges el plano que queda en la pantalla (Profundidad) y cuánto sale y se hunde la imagen (Salida). Al pasar de Auto a Manual se quedan los valores que se estaban calculando.");
          ayudaY = btnAM_[k].y;
        }
      }
      if (withPresets) {
        const float by = my0 + 36.0f + filaAM, w3 = (mw - 2.0f * pad - 12.0f) / 3.0f;
        for (int k = 0; k < 3; k++) {
          btnRelief_[k] = {mx0 + pad + (float)k * (w3 + 6.0f), by, w3, 30.0f};
          const bool puesto = st_.reliefPreset == k, hov = btnRelief_[k].inside(mx_, my_);
          detailOption(btnRelief_[k], puesto, hov);
          textoCabe(nombrePre[k], btnRelief_[k].x + w3 * 0.5f, btnRelief_[k].y + 7.0f, 12.5f, w3 - 12.0f, puesto ? 0.06f : ink[0],
                    puesto ? 0.10f : ink[1], puesto ? 0.16f : ink[2], puesto || hov ? 1.0f : 0.85f, true);
          if (hov) {
            /* the figures the press will really leave: the parallax only if it changes it */
            const relief::Preset &p = presets[k];
            ayuda = idioma::trf("Margen de alcance +{} %", {std::to_string(p.margin)});
            if (!oemMode) ayuda += " · " + idioma::trf("fuerza {} %", {std::to_string(p.strength)});
            if (st_.reliefTakesParallax) ayuda += " · " + idioma::trf("paralaje {} %", {std::to_string(p.parallax)});
            ayuda += ". ";
            ayuda += oemMode  ? idioma::tr("La regla de Samsung no cambia.")
                     : k == 0 ? idioma::tr("Menos separación entre los ojos: para sesiones largas.")
                     : k == 1 ? idioma::tr("El de fábrica, el relieve de siempre.")
                     : st_.reliefWhose == relief::kVideo
                         ? idioma::tr("Más relieve: algo más de alcance, y el plano de la pantalla se mueve para aprovechar los dos topes.")
                         : idioma::tr("Más relieve casi sin más alcance: el plano de la pantalla se mueve para aprovechar los dos topes.");
            ayudaY = btnRelief_[k].y;
          }
        }
      }
      float y = my0 + 36.0f + filaAM + presetRow;
      auto fila = [&](Rect *pista, const char *rotulo, float frac, const std::string &valor) {
        drawPlaybackSlider(*pista, mx0 + pad, y, mw - 2 * pad, rotulo, valor, frac, accent, ink);
        y += filaAlto;
      };
      if (manual) {
        /* the two usual sliders, now in the menu */
        fila(&depTrack_, idioma::tr("Profundidad"), (float)st_.depth / (oemMode ? (float)oem::kDepthBarMax : 100.0f), std::to_string(st_.depth));
        fila(&popTrack_, idioma::tr("Salida"), (float)(st_.popout + 50) / 100.0f, std::to_string(st_.popout));
      } else {
        for (size_t k = 0; k < nota.size(); k++)
          text(nota[k], mx0 + pad, y + 18.0f * (float)k, tam, dim[0], dim[1], dim[2], 0.90f);
        y += 18.0f * (float)nota.size() + 6.0f;
        char alc[16];
        std::snprintf(alc, sizeof alc, "%d%c%02d", st_.focoAlcance / 100, idioma::decimal(), st_.focoAlcance % 100);
        text(idioma::trf("Plano {} · Relieve {} px · Alcance x{}", {std::to_string(st_.focoPlano), std::to_string(st_.focoRelieve), alc}),
             mx0 + pad, y, 12.5f, ink[0], ink[1], ink[2], 0.95f);
        y += 24.0f;
      }
      const bool inGame = !oemMode && st_.headParallaxMost > 100;   /* (v1.58) a game's, not a video's */
      if (st_.reliefStrength >= 0 && withPresets) {   /* (v1.68) */
        fila(&strengthTrack_, idioma::tr("Fuerza del relieve"), (float)(st_.reliefStrength - relief::kStrengthLeast) / (float)(relief::kStrengthMost - relief::kStrengthLeast),
             std::to_string(st_.reliefStrength) + " %");
        if (Rect{mx0 + pad, strengthTrack_.y - 28.0f, mw - 2.0f * pad, 44.0f}.inside(mx_, my_)) {
          ayuda = idioma::tr("100 % es lo que da Auto. Menos aplana la escena entera; más mueve el plano de la pantalla para aprovechar los dos topes, sin dejar al sujeto detrás de ella.");
          ayudaY = strengthTrack_.y - 28.0f;
        }
      }
      if (st_.reachMargin >= 0) {   /* (v1.50) over a video: Rodolfo, «un margen ligero de alcance» */
        fila(&reachTrack_, idioma::tr(oemMode || inGame ? "Margen de alcance" : "Margen de alcance en vídeos"), (float)st_.reachMargin / (float)reach::kMost, "+" + std::to_string(st_.reachMargin) + " %");
        if (Rect{mx0 + pad, reachTrack_.y - 28.0f, mw - 2.0f * pad, 44.0f}.inside(mx_, my_)) {
          ayuda = idioma::tr(inGame ? "Cuánto más se separan los ojos en los juegos (Nativa, DLSS y Neural), sobre los topes de Samsung (x1). Más margen da más relieve y más paralaje. En 0 % queda como antes."
                             : oemMode ? "Cuánto más se separan los ojos en el modo OEM, sobre los topes de Samsung (x1). Las proporciones entre las cosas no cambian. En 0 % queda como en Windows."
                                     : "Cuánto más se separan los ojos en los vídeos, sobre los topes de Samsung (x1). Más margen da más relieve y más paralaje; también agranda lo que la red no acierta junto a los cantos. En 0 % queda como antes.");
          ayudaY = reachTrack_.y - 28.0f;
        }
      }
      if (st_.parallaxAxes >= 0) {
        drawAxes(mx0 + pad, y, mw - 2.0f * pad);
        y += axesHeight;
      }
      if (st_.headParallax >= 0 && st_.parallaxAxes != 0) {
        fila(&parallaxTrack_, idioma::tr(st_.parallaxAxes >= 0 ? "Intensidad" : "Paralaje de la cabeza"),
             (float)st_.headParallax / (float)st_.headParallaxMost, std::to_string(st_.headParallax) + " %");
        if (Rect{mx0 + pad, parallaxTrack_.y - 28.0f, mw - 2.0f * pad, 44.0f}.inside(mx_, my_)) {
          ayuda = idioma::tr(inGame ? "Cuánto se desliza lo cercano sobre lo lejano al mover la cabeza, en los juegos (Nativa, DLSS y Neural). 100 % es la geometría real; más lo exagera y 0 % lo quita."
                             : oemMode ? "Cuánto se desliza lo cercano sobre lo lejano al mover la cabeza, en el modo OEM. 100 % es la geometría real; más lo exagera y 0 % lo quita."
                                     : "Cuánto se desliza lo cercano sobre lo lejano al mover la cabeza, en los vídeos. 100 % es la geometría real; 0 % lo quita.");
          ayudaY = parallaxTrack_.y - 28.0f;
        }
      }
      if (st_.modoVisible && !modosEnPastilla) {
        text(idioma::tr("Tipo de vídeo"), mx0 + pad, y + 13.0f, 12.0f, dim[0], dim[1], dim[2], dim[3]);
        const float bw2 = 64.0f, bh2 = 30.0f;
        const float tarjetaM[3] = {Hud::canal(pal_.tarjeta, 0), Hud::canal(pal_.tarjeta, 1), Hud::canal(pal_.tarjeta, 2)};
        dibujaModos({mx0 + mw - pad - 2.0f * bw2 - 8.0f, y + 6.0f, bw2, bh2}, {mx0 + mw - pad - bw2, y + 6.0f, bw2, bh2}, tarjetaM);
        y += 46.0f;
      }
      if (st_.recordarVisible) dibujaRecordar({mx0 + pad, y + 8.0f, 16.0f, 16.0f});
      /* Auto's or Manual's help, to the left of the menu (or below, if it does not fit) */
      if (!ayuda.empty()) {
        const float t2 = 12.5f;
        const std::vector<std::string> lineas = renglones(ayuda, t2, 360.0f);
        float aw = 0.0f;
        for (const std::string &l : lineas) aw = std::max(aw, textWidth(l, t2));
        aw += 24.0f;
        const float ah = 14.0f + 19.0f * (float)lineas.size();
        float ax = mx0 - 10.0f - aw, ay = std::min(ayudaY, (float)vh - 12.0f - ah);
        if (ax < 12.0f) ax = std::max(12.0f, mx0 + mw - aw), ay = my0 + alto + 8.0f;
        cajaAyuda(lineas, ax, ay, t2);
      }
    }
  }
  alfaGlobal_ = 1.0f;
  if (fpsVisible && !detachedFps && st_.overlayOn && !st_.legado && pillPanel_.w > 0) {
    const int font = fuente_;
    fuente_ = hayBarlow_ ? 1 : 0;
    const float right = (crtBadgeLeft_ >= 0 ? crtBadgeLeft_ : pillPanel_.x) - 6;
    alfaGlobal_ = launcherAway_ * clearOfLauncher(11, previousFps);
    dibujaCuadroFps(right, 32, true, true, accent, ink, dim, (pillPanel_.h - 32) * 0.5f);
    fpsBoxPainted_ = cuadroFps_;
    alfaGlobal_ = 1;
    fuente_ = font;
  }
  if (st_.overlayOn) {
    Rect bounds = controlBounds();
    if (layout[hudlayout::Controls].custom) {
      const float left = std::min(bounds.x,crtBadgeLeft_ < 0 ? bounds.x : crtBadgeLeft_);
      bounds.w += bounds.x-left;
      bounds.x = left;
      if (!detachedFps && fpsBoxPainted_.w > 0) {
        bounds.w += bounds.x-fpsBoxPainted_.x;
        bounds.x = fpsBoxPainted_.x;
        bounds.h = std::max(bounds.h,fpsBoxPainted_.y+fpsBoxPainted_.h);
      }
    }
    controlMap_ = place(hudlayout::Controls,controlStart,bounds);
    if (!detachedFps && fpsBoxPainted_.w > 0) fpsBoxPainted_ = controlMap_.bounds(fpsBoxPainted_);
    mx_ = pointerX;
    my_ = pointerY;
  }
  drawEdgeHint(vw, vh, accent);
  if (!st_.panel) {
    const size_t first = v_.size();
    hover(drawerMap_);
    dibujaMenuFg(vw, vh, accent, ink, dim);
    const auto part = st_.gpu.left ? hudlayout::Gpu : hudlayout::Frames;
    drawerMap_ = place(part,first,menuFg_);
    if (st_.menuFg && !st_.overlayOn && !st_.gpu.left && !detachedFps && fpsBoxPainted_.w > 0)
      fpsBoxPainted_ = drawerMap_.bounds(fpsBoxPainted_);
    mx_ = pointerX;
    my_ = pointerY;
  }
  const size_t oemStart = v_.size();
  if (st_.oemAsk) hover(oemMap_);
  drawOemAsk(vw, vh);
  if (st_.oemAsk) {
    oemMap_ = place(hudlayout::Notices,oemStart,oemBox_);
    oemBox_ = oemMap_.bounds(oemBox_);
    mx_ = pointerX;
    my_ = pointerY;
  }
  const size_t askStart = v_.size();
  if (st_.ask) hover(askMap_);   /* (v1.48) on top of the pill and its menus */

  accent[0] = 0.46f, accent[1] = 0.37f, accent[2] = 0.92f;   /* the card, in its purple */
  /* (v1.16) the cards, vkDaedalus-style like the panel (Rodolfo: «Yes, the cards too»): its soft palette, Barlow, corners
     of 8 (the card) and of 4 (buttons), the main button in its strong purple. With the earlier panel
     (ODYSSEYVK_PANEL_VIEJO=1) they stay as they were */
  const bool estiloD = st_.marco;
  auto hexD = [](uint32_t c, int k) { return (float)((c >> (16 - 8 * k)) & 0xFFu) / 255.0f; };
  if (estiloD)
    for (int k = 0; k < 3; k++) accent[k] = hexD(pal_.acento, k), ink[k] = hexD(0xE9ECEFu, k), dim[k] = hexD(0xA3ACB6u, k);
  auto Rd = [estiloD](float rr) { return estiloD ? std::min(rr, 4.0f) : rr; };
  auto fondoTarjeta = [&](float ax, float ay, float aw, float ah) {
    if (estiloD) {
      mask9({ax, ay, aw, ah}, 1, 8.0f, hexD(pal_.filo, 0), hexD(pal_.filo, 1), hexD(pal_.filo, 2), 1.0f);
      mask9({ax + 1.0f, ay + 1.0f, aw - 2.0f, ah - 2.0f}, 1, 7.0f, hexD(pal_.tarjeta, 0), hexD(pal_.tarjeta, 1), hexD(pal_.tarjeta, 2), 0.97f);
    } else {
      mask9({ax, ay, aw, ah}, 1, 18.0f, 0.34f, 0.35f, 0.38f, 0.90f);
      mask9({ax + 1.0f, ay + 1.0f, aw - 2.0f, ah - 2.0f}, 1, 17.0f, 0.0f, 0.0f, 0.0f, 0.85f);
    }
  };
  /* a button: the main one in the strong purple (6E4E8C) with white letters, the other in the controls' grey */
  auto botonD = [&](const Rect &b, bool principal, bool hov) {
    if (principal) mask9(b, 0, 4.0f, Hud::canal(hov ? pal_.fuerteHov : pal_.fuerte, 0), Hud::canal(hov ? pal_.fuerteHov : pal_.fuerte, 1), Hud::canal(hov ? pal_.fuerteHov : pal_.fuerte, 2), 1.0f);
    else mask9(b, 0, 4.0f, hexD(hov ? pal_.controlHov : pal_.control, 0), hexD(hov ? pal_.controlHov : pal_.control, 1), hexD(hov ? pal_.controlHov : pal_.control, 2), 1.0f);
  };
  fuente_ = estiloD && hayBarlow_ ? 1 : 0;
  const int fuenteTitulo = estiloD && hayBarlow_ ? 2 : 0;
  /* the small letter: Barlow at 11.5 is below vkDaedalus's smallest one (12) and reads weak */
  const float chica = estiloD ? 12.5f : 11.5f;
  /* ---- the card at the edge (bottom right) ---- v0.78: it looks like the official application's, the one Rodolfo sent in
     a photo: a dark card with round corners, the question at the top, two large tiles with their drawing (normal video and
     split video), the checkbox to keep it at the bottom and the "?" and the cross at the top right. The «flat 2D» is no
     longer a tile: closing the card leaves the video as it is, which is the same. */
  askTop_ = {-10.0f, -10.0f, 0.0f, 0.0f};    /* up and down: only through the command line (--tb) */
  askFlat_ = {-10.0f, -10.0f, 0.0f, 0.0f};
  askActualizar_ = askLuego_ = askNoAvisar_ = {-10.0f, -10.0f, 0.0f, 0.0f};
  if (st_.ask && !st_.askActualizacion.empty()) {
    /* the update's card (v0.95): the same card at the edge, with other contents */
    askConv_ = askSbs_ = askDont_ = askAyuda_ = {-10.0f, -10.0f, 0.0f, 0.0f};
    const float aw = std::min(500.0f, (float)vw - 48.0f), ah = 186.0f;
    /* (v1.16) with the pill at the bottom right, the card goes on top of it */
    const float ax = (float)vw - 24.0f - aw,
                ay = (float)vh - 24.0f - ah;   /* (v1.16) the pill went back up */
    askPanel_ = {ax, ay, aw, ah};
    fondoTarjeta(ax, ay, aw, ah);
    const float borde = 26.0f;
    askClose_ = {ax + aw - 18.0f - 30.0f, ay + 16.0f, 30.0f, 30.0f};
    const bool hc = askClose_.inside(mx_, my_);
    if (hc) mask9(askClose_, 0, Rd(15.0f), 1.0f, 1.0f, 1.0f, 0.14f);
    icono({askClose_.x + 5.0f, askClose_.y + 5.0f, 20.0f, 20.0f}, icoCerrar_, ink[0], ink[1], ink[2], hc ? 1.0f : 0.80f);
    /* the yellow circle with the arrow, like the panel's button, and the title next to it */
    mask9({ax + borde, ay + 20.0f, 28.0f, 28.0f}, 0, 14.0f, 0.98f, 0.76f, 0.18f, 1.0f);
    icono({ax + borde + 6.0f, ay + 26.0f, 16.0f, 16.0f}, icoFlecha_, 0.16f, 0.12f, 0.04f, 1.0f);
    fuente_ = fuenteTitulo;
    textoCabe(idioma::trf("Hay una versión nueva de {}", {st_.productName()}), ax + borde + 38.0f, ay + 24.0f, 17.0f, aw - borde - 38.0f - 60.0f, ink[0],
              ink[1], ink[2], 1.0f);
    fuente_ = estiloD && hayBarlow_ ? 1 : 0;
    textoCabe(idioma::trf("{} {} en GitHub · tienes la {}", {st_.productName(), st_.askActualizacion, st_.version.substr(st_.version.rfind(' ') + 1)}),
              ax + borde, ay + 60.0f, 13.0f, aw - 2.0f * borde, ink[0], ink[1], ink[2], 0.92f);
    textoCabe(idioma::tr("Se instala sola (pide tu clave) y el vídeo o juego que haya en 3D se reabre."),
              ax + borde, ay + 80.0f, chica, aw - 2.0f * borde, dim[0], dim[1], dim[2], 0.85f);
    /* Actualizar and Luego, two pills; and at the bottom, small, «No avisar de actualizaciones» */
    const float by = ay + 108.0f;
    /* the width follows the word: «Mettre à jour» or «Aktualisieren» do not fit where «Actualizar» does */
    const float wA = std::max(150.0f, textWidth(idioma::tr("Actualizar"), 14.0f) + 44.0f);
    const float wL = std::max(92.0f, textWidth(idioma::tr("Luego"), 14.0f) + 40.0f);
    askActualizar_ = {ax + borde, by, wA, 34.0f};
    askLuego_ = {ax + borde + wA + 12.0f, by, wL, 34.0f};
    const bool hA = askActualizar_.inside(mx_, my_), hL = askLuego_.inside(mx_, my_);
    if (estiloD) botonD(askActualizar_, true, hA);
    else mask9(askActualizar_, 0, 17.0f, accent[0], accent[1], accent[2], hA ? 1.0f : 0.92f);
    text(idioma::tr("Actualizar"), askActualizar_.x + askActualizar_.w * 0.5f, by + 8.0f, 14.0f, 1.0f, 1.0f, 1.0f, 1.0f, true);
    if (estiloD) botonD(askLuego_, false, hL);
    else mask9(askLuego_, 0, 17.0f, 1.0f, 1.0f, 1.0f, hL ? 0.18f : 0.10f);
    text(idioma::tr("Luego"), askLuego_.x + askLuego_.w * 0.5f, by + 8.0f, 14.0f, ink[0], ink[1], ink[2], hL ? 1.0f : 0.85f, true);
    const char *noAvisar = idioma::tr("No avisar de actualizaciones");
    askNoAvisar_ = {ax + borde - 4.0f, ay + ah - 36.0f, textWidth(noAvisar, chica) + 8.0f, 22.0f};
    const bool hN = askNoAvisar_.inside(mx_, my_);
    if (hN) mask9(askNoAvisar_, 0, Rd(11.0f), 1.0f, 1.0f, 1.0f, 0.10f);
    text(noAvisar, ax + borde, ay + ah - 31.0f, chica, dim[0], dim[1], dim[2], hN ? 1.0f : 0.70f);
  } else if (st_.ask && !st_.askAviso.empty()) {
    /* a notice (v1.00): a title with the information ring, lines and «Entendido» */
    askConv_ = askSbs_ = askDont_ = askAyuda_ = askActualizar_ = askNoAvisar_ = {-10.0f, -10.0f, 0.0f, 0.0f};
    const float aw = std::min(520.0f, (float)vw - 48.0f);
    const float ah = 118.0f + 20.0f * (float)st_.askAvisoLineas.size();
    /* (v1.16) with the pill at the bottom right, the card goes on top of it */
    const float ax = (float)vw - 24.0f - aw,
                ay = (float)vh - 24.0f - ah;   /* (v1.16) the pill went back up */
    askPanel_ = {ax, ay, aw, ah};
    fondoTarjeta(ax, ay, aw, ah);
    const float borde = 26.0f;
    askClose_ = {ax + aw - 18.0f - 30.0f, ay + 16.0f, 30.0f, 30.0f};
    const bool hc = askClose_.inside(mx_, my_);
    if (hc) mask9(askClose_, 0, Rd(15.0f), 1.0f, 1.0f, 1.0f, 0.14f);
    icono({askClose_.x + 5.0f, askClose_.y + 5.0f, 20.0f, 20.0f}, icoCerrar_, ink[0], ink[1], ink[2], hc ? 1.0f : 0.80f);
    const float ai[3] = {estiloD ? accent[0] : accent[0] + 0.22f, estiloD ? accent[1] : accent[1] + 0.25f, estiloD ? accent[2] : 1.0f};
    icono({ax + borde, ay + 22.0f, 24.0f, 24.0f}, icoAnillo_, ai[0], ai[1], ai[2], 0.95f);
    text("i", ax + borde + 12.0f, ay + 26.0f, 14.0f, ai[0], ai[1], ai[2], 0.95f, true);
    fuente_ = fuenteTitulo;
    const bool shaderHub = st_.sin3D || st_.pastilla2D;
    textoCabe(marca::pon(st_.askAviso, shaderHub), ax + borde + 34.0f, ay + 24.0f, 16.0f, aw - borde - 34.0f - 60.0f, ink[0], ink[1], ink[2], 1.0f);
    fuente_ = estiloD && hayBarlow_ ? 1 : 0;
    float ly = ay + 58.0f;
    for (const std::string &l : st_.askAvisoLineas) {
      textoCabe(marca::pon(l, shaderHub), ax + borde, ly, 12.5f, aw - 2.0f * borde, ink[0], ink[1], ink[2], 0.90f);
      ly += 20.0f;
    }
    /* with a countdown (v1.12), the button says how long it has left: «Entendido (3)» */
    const std::string entendido = (st_.askAvisoReabrir && !st_.askAvisoSi.empty() ? st_.askAvisoSi : std::string(idioma::tr(st_.askAvisoReabrir ? "Cerrar y reabrir" : "Entendido"))) +
                                  (st_.askAvisoCuenta > 0 && !st_.askAvisoDejar ? " (" + std::to_string(st_.askAvisoCuenta) + ")" : std::string());
    Rect &main = st_.askAvisoReabrir ? askActualizar_ : askLuego_;
    main = {ax + borde, ay + ah - 48.0f, std::max(120.0f, textWidth(entendido, 14.0f) + 40.0f), 32.0f};
    const bool hL = main.inside(mx_, my_);
    if (estiloD) botonD(main, true, hL);
    else mask9(main, 0, 16.0f, accent[0], accent[1], accent[2], hL ? 1.0f : 0.92f);
    text(entendido, main.x + main.w * 0.5f, main.y + 7.5f, 14.0f, 1.0f, 1.0f, 1.0f, 1.0f, true);
    if (st_.askAvisoReabrir) {   /* (v1.55) and the other way out: the game stays where it is */
      const std::string stay = (!st_.askAvisoNo.empty() ? st_.askAvisoNo : std::string(idioma::tr(st_.askAvisoDejar ? "Dejarlo así" : "Dejarlo aquí"))) +
                               (st_.askAvisoDejar && st_.askAvisoCuenta > 0 ? " (" + std::to_string(st_.askAvisoCuenta) + ")" : std::string());
      askLuego_ = {main.x + main.w + 12.0f, main.y, std::max(92.0f, textWidth(stay, 14.0f) + 40.0f), 32.0f};
      const bool hS = askLuego_.inside(mx_, my_);
      if (estiloD) botonD(askLuego_, false, hS);
      else mask9(askLuego_, 0, 16.0f, 1.0f, 1.0f, 1.0f, hS ? 0.18f : 0.10f);
      text(stay, askLuego_.x + askLuego_.w * 0.5f, askLuego_.y + 7.5f, 14.0f, ink[0], ink[1], ink[2], hS ? 1.0f : 0.85f, true);
    }
  } else if (st_.ask) {
    /* (v1.16) a video application's first time question, like the pill (Rodolfo, about Noa3's PR #2: «it must be a popup
      first so that the overlay appears only after selecting ... and remembering, please make a consistent option to the
      pill»): at the top right and against the edges, of the colour of the bar and with the bottom left corner round; the
      title and the window, the 3D button (the pill's power one) and the 2D one and the cross; below, «Recordar» (set by
      default) and where it is changed. Before, at the bottom right, the two tiles of normal and split video: the viewer
      already looks at that by itself */
    const float aw = std::min(500.0f, (float)vw - 24.0f), ah = 104.0f;
    const float ax = (float)vw - aw, ay = 0.0f;
    askPanel_ = {ax, ay, aw, ah};
    askSbs_ = askAyuda_ = {-10.0f, -10.0f, 0.0f, 0.0f};
    mask9({ax, ay - 8.0f, aw + 8.0f, ah + 8.0f}, 1, 8.0f, Hud::canal(pal_.barra, 0), Hud::canal(pal_.barra, 1),
          Hud::canal(pal_.barra, 2), 0.96f);
    auto encaja = [&](const std::string &s, float tam, float maxAncho) {
      if (textWidth(s, tam) <= maxAncho) return s;
      std::string out;
      float ancho = 0.0f;
      const float reserva = textWidth("..", tam);
      size_t k = 0;
      while (k < s.size()) {
        const size_t antes = k;
        nextCp(s, k);
        const float w = textWidth(s.substr(antes, k - antes), tam);
        if (ancho + w > maxAncho - reserva) break;
        ancho += w;
        out += s.substr(antes, k - antes);
      }
      return out + "..";
    };
    const float aire = 16.0f;
    /* from right to left: the cross, the 2D and the 3D, in the top row (of the pill's height) */
    askClose_ = {ax + aw - 8.0f - 32.0f, ay + 12.0f, 32.0f, 32.0f};
    {
      const bool hc = askClose_.inside(mx_, my_);
      if (hc) mask9(askClose_, 0, 4.0f, hexD(pal_.control, 0), hexD(pal_.control, 1), hexD(pal_.control, 2), 1.0f);
      icono({askClose_.x + 8.0f, askClose_.y + 8.0f, 16.0f, 16.0f}, icoCerrar_, ink[0], ink[1], ink[2], hc ? 1.0f : 0.75f);
    }
    askFlat_ = {askClose_.x - 10.0f - 64.0f, ay + 12.0f, 64.0f, 32.0f};
    askConv_ = {askFlat_.x - 8.0f - 84.0f, ay + 12.0f, 84.0f, 32.0f};
    {
      const bool h3 = askConv_.inside(mx_, my_), h2 = askFlat_.inside(mx_, my_);
      const float t = h3 ? 1.12f : 1.0f;   /* the 3D, like the pill's power button when on */
      mask9(askConv_, 0, 4.0f, std::min(1.0f, accent[0] * t), std::min(1.0f, accent[1] * t), std::min(1.0f, accent[2] * t), 0.95f);
      icono({askConv_.x + 10.0f, askConv_.y + 6.0f, 20.0f, 20.0f}, icoEncender_, 1.0f, 1.0f, 1.0f, 1.0f);
      fuente_ = fuenteTitulo;
      text("3D", askConv_.x + 38.0f, askConv_.y + 7.0f, 15.0f, 1.0f, 1.0f, 1.0f, 1.0f);
      /* the 2D, in the grey of the controls of the mode's palette (with its blue or amber tint) */
      mask9(askFlat_, 0, 4.0f, hexD(h2 ? pal_.controlHov : pal_.control, 0), hexD(h2 ? pal_.controlHov : pal_.control, 1),
            hexD(h2 ? pal_.controlHov : pal_.control, 2), 1.0f);
      text("2D", askFlat_.x + askFlat_.w * 0.5f, askFlat_.y + 7.0f, 15.0f, ink[0], ink[1], ink[2], h2 ? 1.0f : 0.85f, true);
    }
    /* the title and, below, the window being asked about (the service sets it) */
    const float anchoTexto = askConv_.x - 12.0f - (ax + aire);
    text(encaja(askTitulo_.empty() ? std::string(idioma::tr("¿Ver en 3D?")) : askTitulo_, 15.0f, anchoTexto), ax + aire, ay + 10.0f,
         15.0f, ink[0], ink[1], ink[2], 1.0f);
    fuente_ = estiloD && hayBarlow_ ? 1 : 0;
    if (!askCuerpo_.empty())
      text(encaja(askCuerpo_, chica, anchoTexto), ax + aire, ay + 31.0f, chica, dim[0], dim[1], dim[2], 0.90f);
    /* the bottom row: «Recordar» (the box or its letters are clicked) and where what was remembered is changed */
    mask9({ax + aire, ay + 56.0f, aw - 2.0f * aire, 1.0f}, 0, 0.0f, hexD(pal_.filo, 0), hexD(pal_.filo, 1), hexD(pal_.filo, 2), 0.8f);
    const std::string rotulo = idioma::tr("Recordar para esta aplicación");
    const Rect caja{ax + aire, ay + 70.0f, 18.0f, 18.0f};
    askDont_ = {caja.x - 4.0f, caja.y - 6.0f, 18.0f + 10.0f + textWidth(rotulo, 13.0f) + 8.0f, 30.0f};
    const bool hd = askDont_.inside(mx_, my_);
    if (st_.remember) {
      mask9(caja, 1, 4.0f, accent[0], accent[1], accent[2], 1.0f);
      icono({caja.x + 2.0f, caja.y + 2.0f, 14.0f, 14.0f}, icoPalomita_, 0.07f, 0.06f, 0.10f, 1.0f);
    } else {
      mask9(caja, 1, 4.0f, hexD(hd ? pal_.filoCasillaHov : pal_.filoCasilla, 0), hexD(hd ? pal_.filoCasillaHov : pal_.filoCasilla, 1),
            hexD(hd ? pal_.filoCasillaHov : pal_.filoCasilla, 2), 1.0f);
      mask9({caja.x + 1.5f, caja.y + 1.5f, caja.w - 3.0f, caja.h - 3.0f}, 1, 3.0f, hexD(pal_.pozo, 0), hexD(pal_.pozo, 1),
            hexD(pal_.pozo, 2), 1.0f);
    }
    text(rotulo, caja.x + 28.0f, caja.y + 0.5f, 13.0f, ink[0], ink[1], ink[2], hd ? 1.0f : 0.90f);
    const float xNota = askDont_.x + askDont_.w + 12.0f;
    const std::string nota = idioma::tr("se cambia en 3D → Aplicaciones que no preguntan");
    const float wNota = std::min(textWidth(nota, chica - 1.0f), ax + aw - aire - xNota);
    if (wNota > 40.0f)
      text(encaja(nota, chica - 1.0f, wNota), ax + aw - aire - wNota, caja.y + 1.5f, chica - 1.0f, dim[0], dim[1], dim[2], 0.75f);
  }
  if (st_.ask) {
    askMap_ = place(hudlayout::Notices,askStart,askPanel_);
    askPanel_ = askMap_.bounds(askPanel_);
    mx_ = pointerX;
    my_ = pointerY;
  }
  fuente_ = 0;   /* (v1.16) the usual letter for what follows (the notice below the pill) */

  if (st_.panel) {
    /* (v1.18) a preview's column is painted to the size of its rows, which are measured after painting its box: if this
       time they did not measure what was assumed, the panel is redone with the right size */
    const size_t nv = v_.size(), ni = imagenes_.size();
    rehacerPanel_ = false;
    dibujaPanel(vw, vh);
    if (rehacerPanel_) {
      v_.resize(nv), imagenes_.resize(ni);
      videoPreviewPixels_.clear();
      videoPreviews_.clear();
      rehacerPanel_ = false;
      dibujaPanel(vw, vh);
    }
  }
  drawMakoOffer(vw, vh);   /* (1.98) on top of the whole panel */
  drawPluginPicker(vw, vh);   /* (2.8.2) and the plugin picker of the first start */
  if (st_.headCal.on) drawHeadCalibration(vw, vh);   /* (3.0.44) over everything of the panel */

  /* ---- the moment's notice, hanging below the pill ---- Before, it was a line at the bottom left, and it was placed with
     the window's REAL height instead of the virtual one: on the 2160 panel (scale 2) it fell off the screen and was never
     seen. Now it goes right below the pill, which is where one is looking when touching something, and it only comes out
     when there is something to say (a failure of the lens or the camera, or the answer to the checkbox); it goes away by
     itself. */
  if (!info_.empty() && st_.overlayOn) {
    const size_t first = v_.size();
    const float tam = 12.0f, tw = textWidth(info_, tam);
    const float arriba = menuRend_.w > 0.0f ? menuRend_.y + menuRend_.h + 6.0f : pillPanel_.y + pillPanel_.h + 6.0f;
    /* (v1.69) beside the frame generation menu if they would meet */
    const float der = !st_.gpu.left && menuFg_.w > 0.0f && menuFg_.y < arriba + 24.0f ? menuFg_.x - 8.0f : pillPanel_.x + pillPanel_.w;
    solid(der - tw - 20.0f, arriba, tw + 20.0f, 24.0f, 0.0f, 0.0f, 0.0f, 0.82f);
    text(info_, der - tw - 10.0f, arriba + 5.0f, tam, ink[0], ink[1], ink[2], 0.92f);
    if (layout[hudlayout::Notices].custom) place(hudlayout::Notices,first,{});
    else if (layout[hudlayout::Controls].custom) {
      const Rect box = vertexBounds(first);
      auto t = controlMap_;
      const auto b = t.bounds(box);
      t.dx -= std::min(b.x,0.f) + std::max(0.f,b.x+b.w-W_/sc_);
      t.dy -= std::min(b.y,0.f) + std::max(0.f,b.y+b.h-H_/sc_);
      mapVertices(first,t);
    }
  }
  /* (1.98) the controller's ring and its buttons, over everything */
  fuente_ = hayBarlow_ ? 1 : 0;
  if (st_.compactDepthMissing) {
    const size_t first = v_.size();
    const float k = std::clamp((float)H_ / 1080.0f, 0.65f, 2.0f) / sc_;
    text(idioma::tr("No hay mapa de profundidad"), (float)vw - 184.0f * k, (float)vh - 122.0f * k,
         13.0f * k, 0.93f, 0.94f, 0.96f, 1.0f, true);
    place(hudlayout::Diagnostics,first,{});
  }
  if (st_.panelKeyboard && !padpanel::modal(st_) && !st_.headCal.on) {
    padGuideBox_ = {};
    padRing_ = {};
    solid(panelCaja_.x, panelCaja_.y, panelCaja_.w, panelCaja_.h, 0.0f, 0.0f, 0.0f, 0.42f);
    drawPadKeyboard();
    return;
  }
  drawPadFocus(accent);
  const size_t guideStart = v_.size();
  if (st_.pad || (st_.panel && st_.padPointer)) drawPadHints(vw, vh, accent);
  else padGuideBox_ = {0.0f, 0.0f, 0.0f, 0.0f};
  if (st_.padGameGuide != pad::GameGuideView::Hidden) drawGameHints(vw, vh);
  if (!st_.panel && v_.size() > guideStart) place(hudlayout::Guide,guideStart,{});
  drawPadPointer();
  fuente_ = 0;
}

std::vector<std::string> Hud::renglones(const std::string &s, float tam, float maxW) const {
  std::vector<std::string> lineas;
  std::string linea, palabra;
  auto cierra = [&](const std::string &w) {
    const std::string prueba = linea.empty() ? w : linea + " " + w;
    if (textWidth(prueba, tam) <= maxW || linea.empty()) {
      /* a «word» without spaces wider than the box (Chinese, Japanese): it is split by letters */
      if (linea.empty() && textWidth(w, tam) > maxW) {
        std::string trozo;
        size_t i = 0;
        while (i < w.size()) {
          const size_t a = i;
          nextCp(w, i);
          const std::string c = w.substr(a, i - a);
          if (textWidth(trozo + c, tam) > maxW && !trozo.empty()) {
            lineas.push_back(trozo);
            trozo.clear();
          }
          trozo += c;
        }
        linea = trozo;
      } else {
        linea = prueba;
      }
    } else {
      lineas.push_back(linea);
      linea.clear();
      if (textWidth(w, tam) > maxW) {
        std::string trozo;
        size_t i = 0;
        while (i < w.size()) {
          const size_t a = i;
          nextCp(w, i);
          const std::string c = w.substr(a, i - a);
          if (textWidth(trozo + c, tam) > maxW && !trozo.empty()) {
            lineas.push_back(trozo);
            trozo.clear();
          }
          trozo += c;
        }
        linea = trozo;
      } else {
        linea = w;
      }
    }
  };
  for (char ch : s) {
    if (ch == ' ') {
      if (!palabra.empty()) cierra(palabra);
      palabra.clear();
    } else {
      palabra += ch;
    }
  }
  if (!palabra.empty()) cierra(palabra);
  if (!linea.empty()) lineas.push_back(linea);
  return lineas;
}

std::vector<std::string> Hud::helpLines(const std::string &s, float tam, float maxW, size_t most) const {
  std::vector<std::string> out;
  size_t from = 0;
  bool cut = false;
  while (from <= s.size()) {
    const size_t nl = s.find('\n', from);
    const std::string para = s.substr(from, nl == std::string::npos ? std::string::npos : nl - from);
    for (const std::string &l : renglones(para, tam, maxW)) {
      if (out.size() >= most) {
        cut = true;
        break;
      }
      out.push_back(l);
    }
    if (cut || nl == std::string::npos) break;
    from = nl + 1;
  }
  if (cut && !out.empty()) {
    /* room for the ellipsis on the last line */
    std::string &last = out.back();
    while (!last.empty() && textWidth(last + "…", tam) > maxW) {
      size_t i = last.size();
      while (i > 0 && (last[i - 1] & 0xC0) == 0x80) i--;
      last.erase(i > 0 ? i - 1 : 0);
    }
    while (!last.empty() && (last.back() == ' ' || last.back() == ',' || last.back() == ':')) last.pop_back();
    last += "…";
  }
  return out;
}

void Hud::cajaAyuda(const std::vector<std::string> &lineas, float x, float y, float tam) {
  const float ink[4] = {0.93f, 0.94f, 0.96f, 1.0f};
  float w = 0.0f;
  for (const std::string &l : lineas) w = std::max(w, textWidth(l, tam));
  w += 24.0f;
  const float h = 14.0f + 19.0f * (float)lineas.size();
  tooltip_ = {v_.size(),0,{x,y,w,h}};
  mask9({x - 1.0f, y - 1.0f, w + 2.0f, h + 2.0f}, 0, 10.0f, 0.42f, 0.43f, 0.50f, 0.85f);
  mask9({x, y, w, h}, 0, 9.0f, 0.0f, 0.0f, 0.0f, 0.90f);
  for (size_t k = 0; k < lineas.size(); k++)
  text(lineas[k], x + 12.0f, y + 8.0f + 19.0f * (float)k, tam, ink[0], ink[1], ink[2], 0.95f);
  tooltip_.last = v_.size();
}

/* (3.0.14) the controller wheel's pulse (wheel_pulse.h): at the launcher's centre a small disc with the central button, three soft rings
   of dots going out of it in the wheel's accent with a glow under them, and one line below. Nothing is clicked here: its layer is passive */
void Hud::drawWheelPulse(float cx, float cy) {
  const float t = st_.padLauncher.pulseT, a = wheelpulse::fade(t);
  const wheelpulse::Box box = wheelpulse::pulseBox({cx - 176.0f, cy - 176.0f, 352.0f});
  askPanel_ = {box.x, box.y, box.d, box.d + 24.0f};
  if (a <= 0.003f) return;
  float accent[3];
  pillAccent(accent);
  const float s = 1.0f, core = 30.0f * s, outer = 112.0f * s;
  const float breathe = 0.5f + 0.5f * std::sin(t * 6.2831853f);
  /* the glow under the rings, breathing with them */
  const float glow = core + 26.0f * s + 10.0f * s * breathe;
  icono({cx - glow, cy - glow, 2.0f * glow, 2.0f * glow}, softDisc_, accent[0], accent[1], accent[2], (0.30f + 0.15f * breathe) * a);
  for (int k = 0; k < 3; k++) {
    const wheelpulse::Ring r = wheelpulse::ring(k, t);
    if (r.alpha <= 0.003f) continue;
    const float radius = core + (outer - core) * r.reach, dot = (2.4f - 0.9f * r.reach) * s;
    const int n = 72;
    for (int i = 0; i < n; i++) {
      const float ang = 6.2831853f * (float)i / (float)n;
      mask9({cx + std::cos(ang) * radius - dot, cy + std::sin(ang) * radius - dot, 2.0f * dot, 2.0f * dot}, 0, dot, accent[0], accent[1], accent[2],
            r.alpha * a);
    }
    /* and a faint light just inside it */
    const float l = radius + 6.0f * s;
    icono({cx - l, cy - l, 2.0f * l, 2.0f * l}, softDisc_, accent[0], accent[1], accent[2], 0.10f * r.alpha * a);
  }
  /* the central button: the launcher's dark disc with an accent rim, a ring and its dot */
  mask9({cx - core - 2.0f * s, cy - core - 2.0f * s, 2.0f * core + 4.0f * s, 2.0f * core + 4.0f * s}, 0, core + 2.0f * s, accent[0], accent[1], accent[2], 0.85f * a);
  mask9({cx - core, cy - core, 2.0f * core, 2.0f * core}, 0, core, canal(pal_.tarjeta, 0), canal(pal_.tarjeta, 1), canal(pal_.tarjeta, 2), 0.96f * a);
  icono({cx - 15.0f * s, cy - 15.0f * s, 30.0f * s, 30.0f * s}, icoAnillo_, 0.95f, 0.96f, 0.99f, 0.92f * a);
  const float dotR = (4.5f + 1.0f * breathe) * s;
  mask9({cx - dotR, cy - dotR, 2.0f * dotR, 2.0f * dotR}, 0, dotR, accent[0], accent[1], accent[2], a);
  /* the line below, in a small dark pill */
  const int font = fuente_;
  fuente_ = hayBarlow_ ? 1 : 0;
  const std::string line = idioma::tr("Pulsa el botón central para el menú del mando");
  const float size = 13.5f * s, w = textWidth(line, size) + 28.0f * s, h = 28.0f * s;
  const Rect pill{std::floor(cx - w * 0.5f), cy + core + 26.0f * s, w, h};
  mask9(pill, 1, h * 0.5f, canal(pal_.tarjeta, 0), canal(pal_.tarjeta, 1), canal(pal_.tarjeta, 2), 0.88f * a);
  text(line, cx, pill.y + (h - size) * 0.5f - s, size, 0.93f, 0.95f, 0.98f, a, true);
  fuente_ = font;
  askPanel_.x = std::min(askPanel_.x, pill.x - 4.0f), askPanel_.w = std::max(askPanel_.x + askPanel_.w, pill.x + pill.w + 4.0f) - askPanel_.x;
  askPanel_.h = std::max(askPanel_.h, pill.y + pill.h + 4.0f - askPanel_.y);
}

#include "pad_dashboard_hud.inc"

void Hud::drawPadLauncher(int vw, int vh) {
  using padlauncher::Action;
  if (st_.padLauncher.recenterDot) {
    askPanel_ = {};  // Let input pass through even at the target.
    const float x = vw * 0.5f, y = vh * 0.5f;
    icono({x - 7, y - 7, 14, 14}, padLauncherDisc_, 0.10f, 0.10f, 0.10f, 0.9f);
    icono({x - 4, y - 4, 8, 8}, padLauncherDisc_, st_.padLauncher.recenterDone ? 0.3f : 1.0f, 1.0f, st_.padLauncher.recenterDone ? 0.5f : 1.0f, 1.0f);
    return;
  }
  // One surface throughout the handoff. Fade the outgoing view for a few
  // frames and let the new one perform its own entrance without double text.
  bool dashboardVisible = st_.dashboard.active && !st_.padLauncher.pulse;
  if ((st_.padLauncher.game || (!st_.padLauncher.media && !st_.dashboard.console)) && !st_.padLauncher.pulse) {
    const float phase = anima(clv(416), dashboardVisible ? 1.f : 0.f, .052f);
    if ((dashboardVisible && phase < .5f) || (!dashboardVisible && phase > .5f)) {
      dashboardVisible = !dashboardVisible;
      alfaGlobal_ *= .23f + .77f * std::fabs(2.f * phase - 1.f);
    }
  }
  if (dashboardVisible) {
    drawDashboard(vw, vh);
    if (st_.panelKeyboard && st_.dashboard.findStart >= 0) {
      solid(askPanel_.x,askPanel_.y,askPanel_.w,askPanel_.h,0,0,0,.38f);
      drawPadKeyboard();
    }
    return;
  }
  constexpr float margin = 22.0f;
  const float diameter = std::min(352.0f, (float)std::min(vw, vh) - 2.0f * margin);
  if (diameter < 100.0f) {
    askPanel_ = {};
    return;
  }
  // It sits where it was left: a fraction of the room between the margins, eased so the left stick carries it smoothly.
  const float travelW = std::max(0.0f, (float)vw - 2.0f * margin - diameter), travelH = std::max(0.0f, (float)vh - 2.0f * margin - diameter);
  padLauncherTravel_[0] = travelW, padLauncherTravel_[1] = travelH;
  const padlauncher::Position goal = padlauncher::clampPosition({st_.padLauncher.posX, st_.padLauncher.posY});
  const float placeX = anima(clv(177, 0), goal.x, 0.030f, 1.0f, goal.x), placeY = anima(clv(177, 1), goal.y, 0.030f, 1.0f, goal.y);
  askPanel_ = {margin + placeX * travelW, margin + placeY * travelH, diameter, diameter};
  padLauncherArea_[0] = (askPanel_.x + diameter * 0.5f) / (float)vw, padLauncherArea_[1] = (askPanel_.y + diameter * 0.5f) / (float)vh;
  padLauncherArea_[2] = diameter * 0.5f / (float)vh;
  if (st_.padLauncher.pulse) {   /* (3.0.14) the pulse where it opens, when a game starts (wheel_pulse.h) */
    drawWheelPulse(askPanel_.x + diameter * 0.5f, askPanel_.y + diameter * 0.5f);
    return;
  }
  const bool closing = st_.padLauncher.closing;
  const float enter = anima(clv(170), closing ? 0.0f : 1.0f, closing ? 0.034f : 0.061f, 1.0f, 0.0f);
  const float size = diameter * (0.90f + 0.10f * enter), s = size / 352.0f;
  const float x = askPanel_.x + diameter * 0.5f, y = askPanel_.y + diameter * 0.5f + (1.0f - enter) * 8.0f;
  // Going out it fades to nothing; coming in it starts faintly visible, as before.
  alfaGlobal_ *= closing ? enter : 0.18f + 0.82f * enter;
  const Rect disc{x - size * 0.5f, y - size * 0.5f, size, size};
  float accent[3];
  pillAccent(accent);
  // The close button's soft red, the same as the settings' dangerous buttons.
  const float red[3] = {0.82f, 0.33f, 0.36f}, redLight[3] = {1.0f, 0.56f, 0.56f};
  fuente_ = hayBarlow_ ? 2 : 0;
  const float inset = 1.5f * s;
  // A light of that radius around a circle: only the fading rim of the soft disc is left outside it.
  const auto halo = [this](float cx, float cy, float radius, float reach, const float color[3], float alpha) {
    if (alpha <= 0.003f) return;
    const float outer = radius + reach;
    icono({cx - outer, cy - outer, 2.0f * outer, 2.0f * outer}, softDisc_, color[0], color[1], color[2], alpha);
  };
  // The stick, eased so the dot glides and the glows fade instead of jumping with each reading.
  float stickX = st_.padLauncher.stickX, stickY = st_.padLauncher.stickY;
  if (const float length = std::hypot(stickX, stickY); length > 1.0f) stickX /= length, stickY /= length;
  const float dotX = anima(clv(173, 0), stickX, 0.032f, 2.0f, 0.0f), dotY = anima(clv(173, 1), stickY, 0.032f, 2.0f, 0.0f);
  const float dotShown = anima(clv(173, 2), std::hypot(stickX, stickY) > 0.10f ? 1.0f : 0.0f, 0.075f, 1.0f, 0.0f);
  // The menu's own edge glows a little, more while it comes in; scaled by `enter` so the light under the still faint disc
  // does not show through it.
  halo(x, y, size * 0.5f, 21.0f * s, accent, (0.75f + 0.25f * (1.0f - enter)) * enter);
  // Faint arrows around it say it can be moved: up on appearing and while it is carried, dimmer towards an edge it has reached.
  if (const float hint = anima(clv(177, 2), st_.padLauncher.moveHint && !closing ? 1.0f : 0.0f, 0.130f, 1.0f, 0.0f); hint > 0.003f) {
    const float reach = size * 0.5f + 12.0f * s, half = 10.0f * s, alpha = 0.58f * hint;
    const auto arrow = [&](float dx, float dy, const Rect &mask, bool room) {
      icono({x + dx * reach - half, y + dy * reach - half, 2.0f * half, 2.0f * half}, mask, 0.93f, 0.95f, 1.0f, room ? alpha : alpha * 0.30f);
    };
    arrow(-1.0f, 0.0f, icoChevronIzq_, goal.x > 0.001f && travelW > 1.0f);
    arrow(1.0f, 0.0f, icoChevronDer_, goal.x < 0.999f && travelW > 1.0f);
    arrow(0.0f, -1.0f, icoChevronUp_, goal.y > 0.001f && travelH > 1.0f);
    arrow(0.0f, 1.0f, icoChevronDown_, goal.y < 0.999f && travelH > 1.0f);
  }
  icono(disc, padLauncherDisc_, canal(pal_.tarjeta, 0), canal(pal_.tarjeta, 1), canal(pal_.tarjeta, 2), 0.98f);
  std::string title;
  for (const auto &base : padlauncher::entries) {
    const auto entry = st_.padLauncher.positionOf(base);
    if (!st_.padLauncher.shows(entry.action)) continue;
    Rect icon = icoLogo_;
    const char *name = idioma::tr("Hub");
    switch (entry.action) {
      case Action::Pill: icon = icoDeslizadores_; name = idioma::tr("Pastilla"); break;
      case Action::Effects: icon = icoEfectos_; name = idioma::tr("Efectos"); break;
      case Action::FrameGen: icon = icoFg_; name = idioma::tr("Generación de cuadros"); break;
      case Action::Fps: icon = icoBarras_; name = idioma::tr(st_.padLauncher.fpsOn ? "Ocultar FPS" : "Mostrar FPS"); break;
      case Action::Desktop: icon = icoCerrar_; name = idioma::tr("Volver al escritorio"); break;
      case Action::Debug: icon = icoBarras_; name = idioma::tr("Depuración"); break;
      case Action::Steam: icon = icoCapas_; name = idioma::tr("Superposición de Steam"); break;
      case Action::VmGuide: icon = icoCapas_; name = idioma::tr("Botón Xbox en Windows"); break;
      case Action::VideoFormat: name = idioma::tr("Conversión 3D / SBS"); break;
      case Action::WindowPlacement: icon = icoCapas_; name = idioma::tr("Ajustar ventana"); break;
      case Action::Overview: icon = settingsIcons_[7]; name = idioma::tr("Vista general de las ventanas"); break;
      case Action::Screenshot: icon = settingsIcons_[5]; name = idioma::tr("Captura de esta pantalla"); break;
      case Action::RecenterFace: icon = icoEye_; name = idioma::tr("Recentrar cara"); break;
      case Action::PlayPause: icon = icoDerecha_; name = idioma::tr("Reproducir o pausar"); break;
      case Action::Exclude3D:
        icon = st_.padLauncher.excluded ? icoEye_ : icoEyeShut_;
        name = idioma::tr(st_.padLauncher.excluded ? "Restaurar 3D habitual" : "Mantener en 2D");
        break;
      default: break;
    }
    const bool close = entry.action == Action::Desktop;
    const float *tint = close ? red : accent, *edge = close ? redLight : accent;
    const bool chosen = entry.action == st_.padLauncher.selected;
    const float selected = anima(clv(171, (uint64_t)entry.action), chosen ? 1.0f : 0.0f, 0.050f);
    // The glow follows the eased stick, so a button lights up as the dot nears it and before it is chosen.
    const float nearness = padlauncher::proximity(entry, dotX, dotY);
    const float glow = anima(clv(172, (uint64_t)entry.action), std::max(chosen ? 1.0f : 0.0f, 0.72f * nearness), 0.060f);
    const float grow = 1.0f + 0.07f * selected + 0.03f * glow, radius = 30.0f * s * grow;
    const float cx = x + entry.x * 121.0f * s, cy = y + entry.y * 121.0f * s;
    const Rect button{cx - radius, cy - radius, 2.0f * radius, 2.0f * radius};
    const Rect face{button.x + inset, button.y + inset, button.w - 2.0f * inset, button.h - 2.0f * inset};
    halo(cx, cy, radius, 15.0f * s, tint, (close ? 0.16f : 0.0f) + (close ? 0.80f : 0.92f) * glow);
    if (selected > 0.0f) icono(button, padLauncherDisc_, edge[0], edge[1], edge[2], selected);
    icono(face, padLauncherDisc_, canal(pal_.control, 0), canal(pal_.control, 1), canal(pal_.control, 2), 1.0f);
    if (close) icono(face, padLauncherDisc_, red[0], red[1], red[2], 0.78f + 0.22f * glow);
    else if (selected > 0.0f) icono(face, padLauncherDisc_, accent[0], accent[1], accent[2], selected * 0.28f);
    if (chosen) title = name;
    const float g = s * grow;
    if (entry.action == Action::Steam || entry.action == Action::VmGuide) {
      icono({cx - 10.0f * g, cy - 17.0f * g, 20.0f * g, 20.0f * g}, icon, 0.94f, 0.95f, 0.98f, 0.90f);
      text(entry.action == Action::Steam ? "Steam" : "Xbox", cx, cy + 5.0f * g, 10.0f * g, 0.94f, 0.95f, 0.98f, 1.0f, true);
    } else if (entry.action == Action::VideoFormat) {
      const float ground[] = {canal(pal_.control, 0), canal(pal_.control, 1), canal(pal_.control, 2)};
      paisaje({cx - 16.5f * g, cy - 9.0f * g, 15.0f * g, 18.0f * g}, 0.5f, 0.9f, 3.0f * g, ground, accent);
      paisaje({cx + 1.5f * g, cy - 9.0f * g, 15.0f * g, 18.0f * g}, 0.5f, 0.9f, 3.0f * g, ground, accent);
    } else if (entry.action == Action::Fps && st_.padLauncher.fpsOn) {
      icono({cx - 14.0f * g, cy - 14.0f * g, 28.0f * g, 28.0f * g}, icon, accent[0], accent[1], accent[2], 1.0f);
    } else if (close) {
      icono({cx - 14.0f * g, cy - 14.0f * g, 28.0f * g, 28.0f * g}, icon, 1.0f, 0.97f, 0.97f, 0.92f + 0.08f * selected);
    } else {
      icono({cx - 14.0f * g, cy - 14.0f * g, 28.0f * g, 28.0f * g}, icon, 0.94f, 0.95f, 0.98f, 0.80f + 0.20f * selected);
    }
  }
  if (title.empty()) title = idioma::tr("Mueve el stick derecho");
  textoCabe(title, x, y - 20.0f * s, 17.0f * s, 174.0f * s, 0.94f, 0.95f, 0.98f, 1.0f, true);
  const bool appChosen = st_.padLauncher.selected == Action::Exclude3D;
  if (appChosen) textoCabe(st_.desktop3DApp, x, y + 5.0f * s, 12.0f * s, 174.0f * s, 0.83f, 0.88f, 0.95f, 1.0f, true);
  const auto accept = padGuideButton(st_.padConfirmEast ? pad::B : pad::A);
  const auto cancel = padGuideButton(st_.padConfirmEast ? pad::A : pad::B);
  const float hintY = y + (appChosen ? 33.f : 15.f) * s;
  auto wheelKey = [&](const std::string &key, const char *label, float left) {
    const int shape = pad::shape(key);
    if (shape >= 0) drawPadShape(shape, left+8*s, hintY, 14*s);
    else textoCabe(key, left+8*s, hintY-7*s, 12*s, 17*s, .95f,.96f,1.f,1.f,true);
    textoCabe(label, left+21*s, hintY-6*s, 11.5f*s, 60*s, .78f,.83f,.89f,1.f);
  };
  wheelKey(accept, idioma::tr("Elegir"), x-85*s);
  wheelKey(cancel, idioma::tr("Atrás"), x+3*s);
  // Where the stick is: a small dot that travels from the centre to the ring of buttons and fades out at rest.
  if (dotShown > 0.003f) {
    const float px = x + dotX * 84.0f * s, py = y + dotY * 84.0f * s, r = (4.5f + 1.5f * dotShown) * s;
    const float white[3] = {0.96f, 0.97f, 1.0f};
    halo(px, py, r + 1.0f, 7.0f * s, accent, 0.85f * dotShown);
    icono({px - r, py - r, 2.0f * r, 2.0f * r}, padLauncherDisc_, white[0], white[1], white[2], 0.95f * dotShown);
  }
}

void Hud::drawGamepadTest(Rect area, const std::string &deviceLabel) {
  const float width = std::min(area.w, 640.0f);
  area.x += (area.w - width) * 0.5f;
  area.w = width;
  const pad::Snapshot &input = st_.gamepadSnapshot;
  const float s = std::clamp((area.w - 16.0f) / 448.0f, 0.2f, 1.0f);
  const float x = area.x + (area.w - 448.0f * s) * 0.5f, y = area.y + 37.0f;
  auto box = [=](float left, float top, float width, float height) {
    return Rect{x + left * s, y + top * s, width * s, height * s};
  };
  auto fill = [&](Rect r, float radius, uint32_t color) {
    mask9(r, 0, radius * s, canal(color, 0), canal(color, 1), canal(color, 2), 1.0f);
  };
  const int font = fuente_;
  fuente_ = hayBarlow_ ? 2 : 0;
  fill({area.x + 2.0f, area.y + 2.0f, area.w - 4.0f, area.h - 4.0f}, 10.0f, pal_.barra);
  textoCabe(deviceLabel, area.x + area.w * 0.5f,
            area.y + 10.0f, 17.0f, area.w - 24.0f, 0.94f, 0.95f, 0.98f, 1.0f, true);
  fill(box(18, 22, 412, 116), 30.0f, pal_.elevado);
  const bool light = canal(pal_.acento, 0) * 0.30f + canal(pal_.acento, 1) * 0.59f + canal(pal_.acento, 2) * 0.11f > 0.55f;
  auto button = [&](pad::Button b, const char *label, float bx, float by, float w = 27.0f, float h = 23.0f) {
    const Rect r = box(bx, by, w, h);
    const float pressure = std::clamp(input.pressure[b], 0.0f, 1.0f);
    const bool analog = b == pad::LT || b == pad::RT;
    fill(r, 7.0f, !analog && pressure > 0.0f ? pal_.acento : pal_.control);
    if (analog && pressure > 0.0f) fill({r.x, r.y + r.h - 4.0f * s, r.w * pressure, 4.0f * s}, 2.0f, pal_.acento);
    const float ink = !analog && pressure > 0.0f && light ? 0.10f : 0.95f;
    const bool named = st_.padFamily != pad::Family::Xbox && b >= pad::View && b <= pad::Guide;
    const auto symbol = b <= pad::RT || named ? pad::symbol(st_.padFamily, b) : label;
    const int shape = pad::shape(symbol);
    if (shape >= 0) {
      drawPadShape(shape, r.x + r.w*.5f, r.y + r.h*.5f, r.h*.78f);
      return;
    }
    const float size = (named ? 10.f : 13.f) * s;
    textoCabe(symbol, r.x + r.w * .5f, r.y + (r.h - size) * .5f, size, r.w - 2*s, ink, ink, ink, 1.f, true);
  };
  button(pad::LT, "LT", 43, 0, 66, 24), button(pad::RT, "RT", 339, 0, 66, 24);
  button(pad::LB, "LB", 43, 28, 66), button(pad::RB, "RB", 339, 28, 66);
  button(pad::View, "", 153, 37, 48), button(pad::Guide, "", 211, 35), button(pad::Menu, "≡", 247, 37, 48);
  auto keyIcon = [&](pad::Button b, Rect icon, float bx, float by) {
    const float ink = light && input.pressure[b] > 0.0f ? 0.10f : 0.95f;
    icono(box(bx, by, 13, 13), icon, ink, ink, ink, 1.0f);
  };
  if (st_.padFamily == pad::Family::Xbox)
    keyIcon(pad::View, icoCapas_, 171, 42), keyIcon(pad::Guide, icoAnillo_, 218, 40);
  button(pad::Effects, "+", 211, 65);
  button(pad::Up, "", 63, 59), button(pad::Down, "", 63, 108);
  button(pad::Left, "", 34, 83), button(pad::Right, "", 92, 83);
  keyIcon(pad::Up, icoSubir_, 70, 64), keyIcon(pad::Down, icoBajar_, 70, 113);
  keyIcon(pad::Left, icoBack_, 41, 88), keyIcon(pad::Right, icoAdelante_, 99, 88);
  button(pad::Y, "Y", 359, 59), button(pad::A, "A", 359, 108);
  button(pad::X, "X", 330, 83), button(pad::B, "B", 388, 83);
  auto stick = [&](float sx, pad::Button press, float dx, float dy) {
    fill(box(sx - 26.0f, 78, 52, 52), 26.0f, pal_.control);
    fill(box(sx - 0.5f, 82, 1, 44), 0, pal_.filo);
    fill(box(sx - 22.0f, 103.5f, 44, 1), 0, pal_.filo);
    const float length = std::max(1.0f, std::hypot(dx, dy));
    const Rect dot = box(sx - 8.0f + dx * 16.0f / length, 96.0f + dy * 16.0f / length, 16, 16);
    fill(dot, 8.0f, input.pressure[press] > 0.0f ? pal_.acento : 0xA3ACB6);
    text(press == pad::L3 ? "L3" : "R3", x + sx * s, y + 61.0f * s, 12.0f * s, 0.78f, 0.81f, 0.85f, 1.0f, true);
  };
  stick(158, pad::L3, input.lx, input.ly);
  stick(290, pad::R3, input.rx, input.ry);
  fuente_ = font;
}

/* --------------------------------------------------------------------------------------------- The settings panel (v0.84):
   a translucent card with round corners at the centre of the screen, on top of whatever there is (the desktop, or the video
   in 3D). At the top, the name, the tabs and the cross; in the middle, the list of rows, which scrolls with the wheel; at
   the bottom, the sentence about the last thing changed. The colours are those of the card at the edge and of the pill.
   --------------------------------------------------------------------------------------------- */
/* (3.0.44) the newcomer review (H10): every choice says in one line what the chosen option does. Its `nota` if it has one, otherwise
   the chosen option's own help, up to its first full stop */
static std::string choiceLine(const Hud::ItemPanel &it) {
  if (it.tipo != Hud::ItemPanel::Opciones || it.tabs) return {};
  std::string line = it.nota;
  if (line.empty() && it.elegido >= 0 && (size_t)it.elegido < it.ayudas.size()) line = it.ayudas[(size_t)it.elegido];
  if (const size_t stop = line.find(". "); stop != std::string::npos && stop > 20) line = line.substr(0, stop + 1);
  return line;
}

void Hud::dibujaPanel(int vw, int vh) {
  passEditorBox_ = {};
  if (previousPassEditor_ != st_.neuralPassEditor) {
    previousPassEditor_ = st_.neuralPassEditor;
    passEditorScroll_ = passEditorHeight_ = 0.0f;
    passLastDivider_ = -1.0f;
  }
  sideRoom_ = false, columnAlpha_ = 1.0f;   /* (2.6.17) only Fondos' column has a preview beside it */
  vistaRect_ = {0.0f, 0.0f, 0.0f, 0.0f}, corteVista_ = 0.0f;
  rayaZona_ = {0.0f, 0.0f, 0.0f, 0.0f};   /* (v1.18) the effects' preview sets it */
  lienzoW_ = (float)vw, lienzoH_ = (float)vh;
  // Keep the desktop's 1280 x 720 reference grid and use the dashboard's mode colours.
  const bool marco = st_.marco;
  // Keep the viewer, side previews and controller sheets on their own paint paths.
  const bool desktopStyle = marco && st_.onDesktop && !st_.controllerLayout && !st_.desdePastilla &&
                            !st_.vistaEnVivo && !st_.effectsFromViewer && !st_.depuracion && !enColumna();
  const bool desktopControls = desktopStyle && !st_.dashboardChild && !st_.pad && !st_.neuralPassEditor;
  const bool settingsHome = st_.pestana == 3 && st_.settingsSection.empty() && !st_.reportPage;
  const bool categoryPage = st_.pestana == 3 && !st_.categoryIndex.empty() && !st_.reportPage && !st_.items.empty() &&
                            st_.items.front().tipo == ItemPanel::Seccion && !st_.items.front().letter.empty();
  if (!floatingColumns()) floatingSide_ = -1;
  panelBack_ = panelConsole_ = {-10.0f, -10.0f, 0.0f, 0.0f};
  panelPages_.assign(st_.pageButtons.size(), Rect{-10.0f, -10.0f, 0.0f, 0.0f});   /* (2.2) */
  auto hex = [](uint32_t c, int k) { return (float)((c >> (16 - 8 * k)) & 0xFFu) / 255.0f; };
  float accent[3] = {st_.acentoPanel[0], st_.acentoPanel[1], st_.acentoPanel[2]};
  if (st_.sin3D) accent[0] = marca::rojo()[0], accent[1] = marca::rojo()[1], accent[2] = marca::rojo()[2];   /* (v1.18) ShaderHub, in red */
  float ink[4] = {0.93f, 0.94f, 0.96f, 1.0f};
  float dim[4] = {0.68f, 0.70f, 0.74f, 0.90f};
  float panelLight[3];
  for (int k = 0; k < 3; ++k) {
    const float white = hex(0xF7FAFFu, k);
    if (marco) {
      accent[k] = hex(pal_.acento, k);
      ink[k] = mezcla(accent[k], white, 0.84f);
      dim[k] = mezcla(hex(pal_.elevado, k), ink[k], 0.75f);
    }
    panelLight[k] = mezcla(accent[k], white, 0.26f);
  }
  const auto panelGlow = [&](Rect r, float opacity) {
    icono(r, icoGlowLying_, accent[0], accent[1], accent[2], opacity);
  };
  // Fields and active choices share a thin edge in the selected monitor's palette.
  // Draw inside the hit rectangle so the outer rim remains clickable.
  const auto desktopField = [&](Rect box, float radius, float focus, bool selected = false) {
    if (box.w <= 3 || box.h <= 3) return;
    const float edge = selected ? 0.48f + 0.38f * focus : 0.07f + 0.65f * focus;
    const auto rim = [&](int c) { return mezcla(hex(pal_.filo, c), panelLight[c], edge); };
    const auto fill = [&](int c) {
      const float base = canalMezcla(pal_.control, pal_.controlHov, c, focus);
      return selected ? mezcla(base, accent[c], 0.22f + 0.08f * focus) : base;
    };
    mask9(box, 1, radius, rim(0), rim(1), rim(2), 1);
    mask9({box.x + 1, box.y + 1, box.w - 2, box.h - 2}, 1, radius - 1, fill(0), fill(1), fill(2), 1);
  };
  // Every desktop settings button: one height, corner, type size and edge.
  // Primary acts, plain opens or explains, danger removes, off waits.
  enum class Push { Plain, Primary, Danger, Off };
  constexpr float kPushHeight = 32.0f, kPushRadius = 10.0f, kPushText = 13.5f, kPushPad = 15.0f;
  const auto pushButton = [&](Rect box, const std::string &label, Push kind, float focus, float size = 13.5f) {
    desktopField(box, kPushRadius, kind == Push::Off ? 0.0f : focus, kind == Push::Primary);
    if (kind == Push::Danger) {
      const float red[3] = {0.93f, 0.40f, 0.36f};
      mask9(box, 1, kPushRadius, red[0], red[1], red[2], 0.26f + 0.34f * focus);
    }
    const float seen = kind == Push::Off ? 0.45f : kind == Push::Plain ? 0.86f + 0.14f * focus : 1.0f;
    text(label, box.x + box.w * 0.5f, box.y + (box.h - size) * 0.5f - 1.75f, size, ink[0], ink[1], ink[2], seen, true);
  };
  const bool acentoClaro = 0.299f * accent[0] + 0.587f * accent[1] + 0.114f * accent[2] > 0.62f;
  const float tinta[3] = {acentoClaro ? 0.08f : ink[0], acentoClaro ? 0.09f : ink[1], acentoClaro ? 0.11f : ink[2]};
  fuente_ = marco && hayBarlow_ ? 1 : 0;
  /* (v1.16) the corners: vkDaedalus's are 4 points; the earlier panel's, pill-shaped */
  auto R = [marco](float r) { return marco ? std::min(r, 4.0f) : r; };
  float px = 0.0f, py = 0.0f, pw = (float)vw, ph = (float)vh;
  if (!marco) {
    /* the size: the factory one (820 x 600) or the one given by dragging the corner, without going off */
    pw = st_.panelAncho > 0.0f ? std::max(560.0f, std::min(st_.panelAncho, (float)vw - 48.0f)) : std::min(820.0f, (float)vw - 48.0f);
    ph = st_.panelAlto > 0.0f ? std::max(400.0f, std::min(st_.panelAlto, (float)vh - 48.0f)) : std::min(600.0f, (float)vh - 48.0f);
    px = std::floor(((float)vw - pw) * 0.5f), py = std::floor(((float)vh - ph) * 0.5f);
  }
  panelCaja_ = {px, py, pw, ph};
  /* (v1.61, Noa3's PR #5) the bar on the right: without a list to scroll there is none */
  panelScrollCaja_ = panelScrollPulgar_ = {-10.0f, -10.0f, 0.0f, 0.0f};
  panelScrollTope_ = 0.0f;
  bool hfij = false, ha = false;
  const bool hi = false;
  bool gripHelp = false;   /* (v1.79) the mouse is on an edge of the interface */
  std::string chipHelp;    /* (3.0.56) an option of the title bar under the mouse: its name and what it is worth */
  std::string rotuloActualizar;
  Rect anclaActualizar{-10.0f, -10.0f, 0.0f, 0.0f};   /* (v1.16) where its label hangs from: the arrow, or the Version tile */
  const int lengua = idioma::actual();
  Rect pieCaja{px, py + ph - 44.0f, pw, 44.0f};   /* the footer: at the bottom of the panel, or of the card */
  if (marco) {
    const Rect fuera{-10.0f, -10.0f, 0.0f, 0.0f};
    panelFijar_ = panelLogo_ = panelIdioma_ = panelModo_ = panelEsquina_ = fuera;
    /* the frame: the whole screen, or on the desktop a window of 1012 (the contents of 980 and its margins) with the bar,
       the tiles and the card inside, closer together (without vkDaedalus's row of notices) */
    const bool ventana = st_.windowLayout();
    // Keep the desktop width preference untouched while making controls
    // easier to read from a couch. Preserve space for the bottom guide.
    const bool controller = st_.controllerLayout;
    const float maxScale = controller ? 1.25f : 1.0f;
    const float s = ventana ? 1.0f : std::max(0.5f, std::min(maxScale, std::min((float)vw / 1280.0f, (float)vh / 720.0f)));
    const float a = std::max(0.0f, std::min(1.0f, st_.aparicion));
    /* (v1.16) the middle part, of 1160 (before, 980): the two halves of the depth network fit with their letters (Rodolfo:
      «make the main hub a bit bigger if needed»). On the minimum canvas of 1280 there are 60 of margin left on each side.
      (v1.79) full screen, as wide as its edges were left (panel_layout.h) */
    /* (v1.89) on a wide screen, Juegos in one half and the rest in the other (panel_layout.h) */
    st_.ultrawide = !ventana && panellayout::ultrawide((float)vw, (float)vh);
    const bool halves = st_.halves && st_.ultrawide && !enColumna();
    gamesHalf_.on = halves;
    /* (3.1) the window as big as it was left (the overlay gives its size in these points, from what the monitor remembers), or a part of
       the screen; the interface takes its whole width (Rodolfo: «que sea una ventana libre») */
    const float winW = std::clamp(st_.panelAncho > 0.0f ? st_.panelAncho : std::round((float)vw * panelwindow::kFirstW), std::min(400.0f, (float)vw), (float)vw);
    const float winH = std::clamp(st_.panelAlto > 0.0f ? st_.panelAlto : std::round((float)vh * panelwindow::kFirstH), std::min(280.0f, (float)vh), (float)vh);
    const float total = halves ? panellayout::halvesWidth(st_.contentW, (float)vw / s) : ventana ? winW - 32.0f : panellayout::width(st_.contentW, (float)vw / s);
    const float anchoC = halves ? panellayout::half(total) : total;
    contentW_ = anchoC, contentS_ = s, canvasW_ = (float)vw / s, totalW_ = total;
    Rect F{0.0f, 0.0f, (float)vw, (float)vh};
    float arribaT = 88.0f;
    if (ventana) {
      F = {std::floor(((float)vw - winW) * 0.5f), std::floor(((float)vh - winH) * 0.5f), winW, winH};
      arribaT = 72.0f;
      px = F.x, py = F.y, pw = F.w, ph = F.h;
      panelCaja_ = F;
    }
    std::vector<int> vistas;
    /* (v1.18) in the order of `ordenPestanas` if there is one: Efectos (the 5th) next to Juegos without changing the
       others' numbers */
    std::vector<int> orden = st_.ordenPestanas;
    if (orden.empty())
      for (size_t i = 0; i < st_.pestanas.size(); i++) orden.push_back((int)i);
    for (int i : orden)
      if (i >= 0 && (size_t)i < st_.pestanas.size() && (i == 0 || !st_.pestanas[(size_t)i].empty()) && !(halves && i == 1) && !(st_.sin3D && i == 0) &&
          !isPage(i))
        vistas.push_back(i);   /* (v1.94) the 3D one, only on a 3D monitor (Rodolfo: «la pestaña 3d debe estar oculta si el monitor no es 3d»); before, in grey */
    std::vector<int> rowPages;
    for (int i : pinnedtabs::kQuickPages)
      if ((size_t)i < st_.pestanas.size() && !st_.pestanas[(size_t)i].empty() && std::find(vistas.begin(), vistas.end(), i) == vistas.end()) rowPages.push_back(i);
    // The existing rail keeps its position. Tabs with individual placements use their chosen edges.
    if (st_.dashboardChild) {
      vistas.clear();
      rowPages.clear();
    }
    const bool splitBands = st_.splitTabBands;
    const pinnedtabs::Side tabSide = halves ? pinnedtabs::Side::Top : (pinnedtabs::Side)std::clamp(st_.tabsSide, 0, 3);
    const int primaryBand = (int)tabSide;
    const bool tabsColumn = !st_.dashboardChild && pinnedtabs::upright(tabSide);
    const auto bandOf = [&](int tab) {
      if (splitBands) {
        if (std::find(st_.leftTabs.begin(), st_.leftTabs.end(), tab) != st_.leftTabs.end()) return 2;
        if (std::find(st_.topTabs.begin(), st_.topTabs.end(), tab) != st_.topTabs.end()) return 0;
        if (std::find(st_.bottomTabs.begin(), st_.bottomTabs.end(), tab) != st_.bottomTabs.end()) return 1;
      }
      return primaryBand;
    };
    const auto bandUsed = [&](int band) {
      if (st_.dashboardChild) return false;
      return (band == primaryBand && (!splitBands || !rowPages.empty())) ||
             std::any_of(vistas.begin(), vistas.end(), [&](int tab) { return bandOf(tab) == band; });
    };
    const bool tabsAbove = bandUsed(0), tabsBelow = bandUsed(1);
    tabRow_ = upperTabRow_ = lowerTabRow_ = leftTabColumn_ = fuera;
    tabBandTargets_[0] = tabBandTargets_[1] = tabBandTargets_[2] = fuera;
    dropNow_ = tabFall_ = dropBefore_ = dropBand_ = -1;
    ghost_ = DragGhost{};
    /* (3.1) the tabs grow and shrink with the interface: its width and its height (Rodolfo: «las pestañas son muy compactas, debe depender
       de la escala de la ventana»); a big full card on the 4K monitor carries them bigger, a small window smaller, down to icons alone */
    const float ts = std::clamp(std::min(anchoC / 1100.0f, F.h / s / 720.0f), 0.82f, 1.35f);
    tabScale_ = ts;
    const float arribaC = arribaT + (tabsAbove ? panellayout::kTabs * ts + panellayout::kGap : 0.0f);
    // The veil is fixed during the entrance. Side previews leave the desktop uncovered.
    const bool enColumna = this->enColumna();   /* (2.0) and Fondos' */
    if (!ventana && !enColumna)
      solid(0, 0, vw, vh, hex(pal_.ventana, 0), hex(pal_.ventana, 1), hex(pal_.ventana, 2), 0.72f * a);
    if (desktopStyle && !ventana) {
      // Bound the two pools of light even on an ultrawide desktop.
      const float w = std::min(440.0f * s, vw * .6f), h = std::min(340.0f * s, vh * .8f);
      panelGlow({F.x - .38f * w, F.y + 56 * s - .28f * h, w, h}, .17f * a);
      panelGlow({F.x + F.w - .57f * w, F.y + F.h - .62f * h, w, h}, .13f * a);
    }
    /* the rest comes out of the pill (Rodolfo: «la herramienta desplace el resto de la interfaz hacia la pantalla»; and
       with the pill at the top again, «quiero que presionar la herramientita saque el menu»): it comes down from the top
       and becomes opaque */
    alfaGlobal_ = a;
    desplazY_ = stationaryPanel_ ? 0.f : -(1.0f - a) * (1.0f - a) * 90.0f * s;
    auto relleno = [&](Rect r, float radio, uint32_t c, float al) {
      if (radio <= 0.0f) solid(r.x, r.y, r.w, r.h, hex(c, 0), hex(c, 1), hex(c, 2), al);
      else mask9(r, 1, radio, hex(c, 0), hex(c, 1), hex(c, 2), al);
    };
    /* (v1.16) the debug view (Rodolfo: «once clicked move both lists to the left side of the overlay, half on top and the
       other on the bottom and disappear the settings while the debug button is active»): without a veil, bar, tiles or
       card; a column on the left with its rows (the view's checkbox and how the network performs at the top, the usual
       networks in the top half and the video ones in the bottom one) and the footer. The rest lets the video be seen, and
       the input region (panelCaja_) stays in the column: outside it the mouse goes to what is below */
    if (enColumna && !ventana) {
      const float m = 16.0f * s, cw = std::min(500.0f * s, (float)vw * 0.42f);
      const float editorW = st_.neuralPassEditor ? std::min(410.0f * s, (float)vw * 0.40f) : 0.0f;
      const float extraW = st_.neuralPassEditor ? editorW + 8.0f * s : 0.0f;
      /* (2.2) Efectos and Fondos live in this column (Rodolfo: «a back buttonn for the general hub same as effects, actually restructure both to
         be like that, no more preview button, all in a left panel»): at its top, the way back to the tab whose button opened it («‹ Juegos»,
         «‹ 3D», «‹ Ajustes»; «‹ Hub» if not known), as the card's way back, and the page's name */
      const bool pagina = paginaEnColumna();
      const float cabeza = pagina ? 54.0f * s : 8.0f * s;
      /* (v1.18) Rodolfo: «Verifica si es conveniente reestructurar la vista previa del panel de imagen o del de depth, se
         te ocurre algo mas conveniente?», «Todo lo que consideres». The column covered 27 % of the width at full height,
         whatever rows it had (MEASURED: with the test's lists, the rows took little more than half). Now it measures what
         its rows do (and scrolls if they do not fit), and changes height little by little when something is unfolded */
      /* (3.1.2) opened from its chip, the page docks to the tab row's edge (chip_page.h): a sheet along the bottom or the top, as wide as
         the hub up to 1180 points against its right end, under or over the chips; a column on the left or the right. The debug view and
         the HDR test keep the left column */
      auto dock = pagina ? (pinnedtabs::Side)pageDock() : pinnedtabs::Side::Left;
      if (floatingSide_ >= 0) dock = (pinnedtabs::Side)floatingSide_;
      if (st_.neuralPassEditor && chippage::across(dock)) dock = pinnedtabs::Side::Left;
      const bool sheet = chippage::across(dock), dockRight = dock == pinnedtabs::Side::Right;
      const chippage::Box screen{0.0f, 0.0f, (float)vw, (float)vh};
      /* a sheet on top or a column on the right starts under the pill in the top right corner */
      const float pillDown = st_.overlayOn && pillPanel_.w > 0.0f ? pillPanel_.y + pillPanel_.h + 8.0f * s - m : 0.0f;
      const chippage::Box room = (dock == pinnedtabs::Side::Top || dock == pinnedtabs::Side::Right) && pillDown > 0.0f
                                     ? chippage::Box{0.0f, pillDown, (float)vw, (float)vh - pillDown} : screen;
      const float hubW = std::min(total * s, (float)vw - 2.0f * m), hubX = std::floor(((float)vw - hubW) * 0.5f), sheetMostW = 1180.0f * s;
      const chippage::Sheet rest = chippage::place(dock, room, m, cw, hubX, hubW, -1.0f, s, sheetMostW);
      const float altoLleno = rest.most;
      /* with an open drop-down, whole: its list hangs inside the column (or takes it, if it goes by groups) and needs the
         room */
      const float altoJusto = altoColumna_ < 0.0f || st_.desplegado >= 0 ? altoLleno : std::min(altoLleno, cabeza + altoColumna_ + 10.0f + 44.0f);
      /* (the first time what they measure is not known yet: whole, and `begin` redoes it at once to its size) */
      /* (2.7.5) the preview line over the whole screen: when it comes near the column, the column slides out to the left (as the panels make
         room for the controller's launcher) and comes back once the line has gone a little further away; never with something half done */
      /* (3.1.2) a column on the right steps aside to the right; a sheet does not (the line crosses it wherever it is) */
      float colShift = 0.0f;
      if (!sheet) {
        const int clase = vistaClase();
        const bool lineAnywhere = clase >= 0 && clase != 3;
        const float lineX = std::max(0.02f, std::min(0.98f, st_.vistaRaya[std::max(0, std::min(3, clase))])) * (float)vw;
        const float inner = dockRight ? (float)vw - m - cw - extraW : m + cw + extraW, past = dockRight ? inner - lineX : lineX - inner;
        const float away = dockRight ? (float)vw - inner + 12.0f * s : inner + 12.0f * s;
        bool busy = st_.desplegado >= 0 || st_.arrastrando >= 0 || st_.moviendoFila >= 0 || st_.teselaMenu >= 0 || st_.menuIdioma;
        const bool movedDivider = passLastDivider_ >= 0.0f && std::fabs(lineX - passLastDivider_) > 0.01f;
        const bool mayDodge = !st_.neuralPassEditor || st_.arrastrandoRaya || movedDivider;
        if (!lineAnywhere || (st_.neuralPassEditor && passLastDivider_ < 0.0f)) columnDodging_ = false;
        else if (!columnDodging_ && !busy && mayDodge && past < 36.0f * s) columnDodging_ = true;
        else if (columnDodging_ && past > 96.0f * s) columnDodging_ = false;
        if (st_.neuralPassEditor) passLastDivider_ = lineAnywhere ? lineX : -1.0f;
        colShift = anima(clv(196), columnDodging_ ? (dockRight ? away : -away) : 0.0f, 0.060f, away);
      }
      const float colH = altoColumna_ < 0.0f ? altoLleno : std::max(120.0f, std::min(altoLleno, anima(clv(80), altoJusto, 0.075f, 400.0f)));
      const bool chipOpened = pagina && st_.chipPage == st_.pestana;
      const chippage::Box home = chippage::place(dock, room, m, cw, hubX, hubW, colH, s, sheetMostW, chipOpened).box;
      /* (3.1.2) from its chip it slides in from that edge (~0.3 s); opened any other way it is simply there, as before */
      float slideX = 0.0f, slideY = 0.0f;
      if (chipOpened)
        chippage::slide(dock, home, screen, anima(clv(214, (uint64_t)dock, (uint64_t)st_.pestana), 1.0f, 0.080f, 1.0f, 0.0f), &slideX, &slideY);
      const Rect col{home.x + colShift + slideX - (dockRight ? extraW : 0.0f), home.y + slideY, home.w, home.h};
      if (st_.neuralPassEditor) {
        const float maxH = std::min(rest.most, (float)vh * 0.78f);
        const float h = passEditorHeight_ > 0 ? std::min(maxH, passEditorHeight_) : maxH;
        passEditorBox_ = {col.x + col.w + 8.0f * s, std::clamp(col.y, room.y + m, std::max(room.y + m, room.y + room.h - m - h)), editorW, h};
      }
      panelCaja_ = col;
      /* and with the mouse out of it, it steps aside: it stays as a shadow of itself and the whole picture is seen; when
         the mouse comes back, opaque again (quickly on coming back, slowly on leaving). It does not step aside until the
         mouse has been in once (on ticking the view the mouse is in the middle of the screen), nor with something half
         done: an open drop-down, a grabbed slider, an effect being dragged, a field being typed in or a shortcut waiting
         for its key */
      {
        const bool dentroCol = col.inside(mx_, my_) || (extraW > 0 && passEditorBox_.inside(mx_, my_));
        if (!columnaAntes_) ratonEntroColumna_ = false;
        if (dentroCol) ratonEntroColumna_ = true;
        bool ocupada = st_.desplegado >= 0 || st_.arrastrando >= 0 || st_.moviendoFila >= 0 || st_.teselaMenu >= 0 || st_.menuIdioma;
        for (const ItemPanel &it : st_.items)
          if ((it.tipo == ItemPanel::Texto && it.cursor >= 0) || (it.tipo == ItemPanel::Atajo && it.valor)) ocupada = true;
        const bool presente = dentroCol || ocupada || !ratonEntroColumna_;
        columnAlpha_ = anima(clv(81), presente ? 1.0f : 0.22f, presente ? 0.050f : 0.260f);
        alfaGlobal_ *= columnAlpha_;
      }
      /* (2.6.17) Fondos: the room at the column's right for the video's preview, up to the controller's guide when it is out. Under some
         420 points (a screen stood on end) there is none, and the list keeps its own preview row */
      if (pagina && st_.pestana == 6) {
        const float gap = 16.0f * s;
        float right = (float)vw - gap;
        if (padGuideBox_.w > 0.0f) right = std::min(right, padGuideBox_.x - gap);
        if (sheet) {   /* (3.1.2) above a sheet at the bottom, below one at the top, from its left end (its tallest, so it does not jump) */
          const float y0 = dock == pinnedtabs::Side::Bottom ? m : rest.box.y + rest.most + gap, y1 = dock == pinnedtabs::Side::Bottom ? (float)vh - m - rest.most - gap : (float)vh - m;
          sideBox_ = {home.x, y0, std::min(right - home.x, 904.0f), y1 - y0};
        } else if (dockRight) {   /* (3.1.2) at the left of a column on the right */
          const float edge = home.x - gap, x = std::max(m, edge - 904.0f);
          sideBox_ = {x, m, std::min(edge, right) - x, (float)vh - 2.0f * m};   /* the pill is above the column, not here */
        } else {
          const float x = col.x + col.w + gap;
          sideBox_ = {x, m, std::min(right - x, 904.0f), (float)vh - 2.0f * m};
        }
        sideRoom_ = sideBox_.w >= 420.0f && sideBox_.h >= 320.0f;
      }
      panelCerrar_ = panelVolver_ = panelActualizar_ = panelError_ = panelPuerto_ = fuera;
      st_.chipMenu = -1;   /* (3.2.4) no chips here, no drop-down */
      full3dHintChip_ = fuera;   /* (3.1.2) the title bar is not drawn here: the hint has nothing to point at */
      panelPantallas_.clear();
      panelFull3d_ = {-1e6f, -1e6f, 0.0f, 0.0f};
      panelPestanas_.assign(st_.pestanas.size(), fuera);
      panelPinPestana_.assign(st_.pestanas.size(), fuera), pinPestanaHov_ = -1;
      panelUnpin_.assign(st_.pestanas.size(), fuera), unpinHov_ = -1;   /* (3.1) */
      panelTeselas_.assign(st_.teselas.size(), fuera);
      panelTeselaFlecha_.assign(st_.teselas.size(), fuera);
      panelMenuAncla_ = panelGrip_[0] = panelGrip_[1] = fuera;
      relleno(col, 8.0f * s, pal_.filo, 1.0f);
      relleno({col.x + 1.0f, col.y + 1.0f, col.w - 2.0f, col.h - 2.0f}, 7.0f * s, pal_.tarjeta, 0.95f);
      if (st_.neuralPassEditor) {
        const Rect &r = passEditorBox_;
        relleno(r, 8.0f * s, pal_.filo, 1.0f);
        relleno({r.x + 1.0f, r.y + 1.0f, r.w - 2.0f, r.h - 2.0f}, 7.0f * s, pal_.tarjeta, 0.95f);
      }
      /* (3.1.2) the head (way back and name) on the dock's edge: along the bottom of a sheet at the bottom, the footer just above it */
      const chippage::Bands bands = chippage::bands(dock, chipOpened, {col.x, col.y, col.w, col.h}, cabeza, 44.0f, 6.0f * s, 10.0f * s);
      panelCuerpo_ = {bands.body.x, bands.body.y, bands.body.w, bands.body.h};
      pieCaja = {bands.foot.x, bands.foot.y, bands.foot.w, bands.foot.h};
      if (pagina) {
        const std::string adonde = backLabel();
        const float tamB = 15.0f * s, wT = textWidth(adonde, tamB);
        fuente_ = hayBarlow_ ? 1 : 0;
        const chippage::Box bb = chippage::backButton(dock, bands.head, 44.0f * s + wT + 16.0f * s, 34.0f * s, 14.0f * s, 12.0f * s);
        panelBack_ = {bb.x, bb.y, bb.w, bb.h};
        if (chippage::headBelow(dock, chipOpened)) solid(bands.head.x + 20.0f, bands.head.y + 1.0f, bands.head.w - 40.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.08f);
        const float rb = realce(clv(73), panelBack_.inside(mx_, my_) && !st_.menuIdioma);
        mask9(panelBack_, 0, R(17.0f * s), accent[0], accent[1], accent[2], 0.86f + 0.14f * rb);
        const bool fwd = chippage::backArrowForward(dock);   /* (3.2.4) toward the tab column on the right */
        drawBackContent(fwd, s, adonde, tinta);
        const std::string titulo = st_.pestana == 5 && st_.subPage == 1 ? std::string(idioma::tr("Renderizado neuronal")) :
                                   (size_t)st_.pestana < st_.pestanas.size() ? st_.pestanas[(size_t)st_.pestana] : std::string();
        fuente_ = hayBarlow_ ? 2 : 0;
        const float titleX = chippage::backAtRight(dock) ? bands.head.x + 18.0f * s : panelBack_.x + panelBack_.w + 16.0f * s;
        const float titleEnd = chippage::backAtRight(dock) ? panelBack_.x - 8.0f * s : bands.head.x + bands.head.w - 12.0f * s;
        textoCabe(titulo, titleX, bands.head.y + 17.0f * s, 20.0f * s, std::max(0.0f, titleEnd - titleX), 1.0f, 1.0f, 1.0f, 1.0f);
        fuente_ = hayBarlow_ ? 1 : 0;
      }
      /* (v1.18) the effects' preview: the viewer paints the game on the whole screen with its effects, whole (Rodolfo: «on
         the preview tab dont split it in half, just show it full now»: without a line, cut 0). With the general switch off
         it comes out without them, and at the bottom, in the middle of what is seen, it says so (at the top are the pill
         and the FPS box) */
      /* (v1.23) with a line in all three (the effects', the depth's and the upscaling's), and the line is dragged (Rodolfo:
         «si dejas linea divisoria dejame arrastrarla para acomodarla a mi gusto», «hazlo con todas las vistas previas»): on
         its left what arrives and on its right what the view does. A handle half way up says it can be grabbed, and below,
         on each side, what it is */
      if (st_.vistaEfectos && st_.vistaEnVivo) {
        const int clase = vistaClase();
        /* (2.7.5) over the whole screen (the column dodges it, above); ShaderBeam's, in what the column leaves visible */
        const float x0 = clase == 3 && dock == pinnedtabs::Side::Left ? col.x + col.w : 0.0f, frac = std::max(0.02f, std::min(0.98f, st_.vistaRaya[std::max(0, std::min(3, clase))]));
        const float cx = std::floor(x0 + frac * ((float)vw - x0));
        vistaRect_ = {0.0f, 0.0f, (float)vw, (float)vh};
        corteVista_ = cx;
        rayaIzq_ = x0, rayaDer_ = (float)vw;
        rayaZona_ = {cx - 14.0f * s, 0.0f, 28.0f * s, (float)vh};
        /* (2.7.0) with the line dividing the neural rendering inside the game too (State::vistaNeural), both sides say so */
        const bool neural = clase == 0 && st_.vistaNeural;
        const bool desktop = clase == 0 && st_.desktopPreview;
        std::string ti = idioma::tr(clase == 2 || desktop ? "como llega" : clase == 1 ? "imagen" : neural ? "sin modelo ni efectos" : "sin efectos");
        /* (2.7.5) the desktop's right side carries its ReShade chain too, and its neural pass when that is on */
        std::string td = idioma::tr(clase == 2 ? "reescalado" : clase == 1 ? "profundidad"
                                          : desktop && !neural ? (st_.efectosPuestos ? "con efectos" : "Efectos apagados")
                                          : neural ? (st_.efectosPuestos ? "con modelo y efectos" : "con modelo, efectos apagados")
                                          : !st_.efectosPuestos ? "Efectos apagados" : "con efectos");
        /* (2.7.11) two models: each side by its model's name and nothing else (3.0.32, neural_compare.h): both carry the same effects,
           which the viewer then paints on the whole picture (panel_ajustes.cpp, the preview's mode 3) */
        if (clase == 0 && !st_.vistaIzq.empty()) ti = st_.vistaIzq, td = st_.vistaDer;
        const float tam = 13.0f * s, alto = 28.0f * s, wi = textWidth(ti, tam) + 24.0f * s, wd = textWidth(td, tam) + 24.0f * s;
        /* (3.1.2) with a sheet at the bottom, the signs above it; the line's handle half way up what the sheet leaves in sight */
        const float y = dock == pinnedtabs::Side::Bottom ? home.y - 10.0f * s - alto : (float)vh - m - alto, alfaCol = alfaGlobal_;
        const float handleY = dock == pinnedtabs::Side::Bottom ? 0.5f * home.y : dock == pinnedtabs::Side::Top ? 0.5f * (home.y + home.h + (float)vh) : (float)vh * 0.5f;
        alfaGlobal_ = a;   /* it is outside the column: it does not step aside with it */
        const bool cogida = st_.arrastrandoRaya || rayaZona_.inside(mx_, my_);
        mask9({cx - 5.0f * s, handleY - 34.0f * s, 10.0f * s, 68.0f * s}, 0, 5.0f * s, cogida ? accent[0] : 0.96f, cogida ? accent[1] : 0.96f,
              cogida ? accent[2] : 0.98f, 0.95f);
        /* (v1.25) in ShaderBeam's the signs are put by the viewer, next to its bars */
        if (clase != 3 && cx - 10.0f * s - wi > x0 + 4.0f * s) {
          relleno({cx - 10.0f * s - wi, y, wi, alto}, 14.0f * s, pal_.tarjeta, 0.88f);
          text(ti, cx - 10.0f * s - wi * 0.5f, y + (alto - tam) * 0.5f, tam, dim[0], dim[1], dim[2], 1.0f, true);
        }
        if (clase != 3 && cx + 10.0f * s + wd < (float)vw - 4.0f * s) {
          relleno({cx + 10.0f * s, y, wd, alto}, 14.0f * s, pal_.tarjeta, 0.88f);
          text(td, cx + 10.0f * s + wd * 0.5f, y + (alto - tam) * 0.5f, tam, ink[0], ink[1], ink[2], 1.0f, true);
        }
        /* (2.7.5) what it costs, centred on the line above its signs (kept on the screen when the line is near an edge) */
        if (clase != 3 && !st_.vistaMedida.empty()) {
          const float wm = textWidth(st_.vistaMedida, tam) + 24.0f * s;
          const float xm = std::max(4.0f * s, std::min((float)vw - 4.0f * s - wm, cx - wm * 0.5f)), ym = y - alto - 8.0f * s;
          relleno({xm, ym, wm, alto}, 14.0f * s, pal_.tarjeta, 0.88f);
          text(st_.vistaMedida, xm + wm * 0.5f, ym + (alto - tam) * 0.5f, tam, ink[0], ink[1], ink[2], 1.0f, true);
        }
        alfaGlobal_ = alfaCol;
      }
    } else {
    const bool showConsole = !st_.dashboardChild && !st_.controllerLayout && st_.onDesktop && !st_.pad && !st_.padPointer && !st_.dashboard.console;
    // The title bar shares the dashboard's dark surface and thin, inset divider.
    if (ventana) {
      relleno(F, 19.0f, pal_.filo, 1.0f);
      relleno({F.x + 1.0f, F.y + 1.0f, F.w - 2.0f, F.h - 2.0f}, 18.0f, pal_.ventana, 0.99f);
    } else {
      relleno({0.0f, 0.0f, (float)vw, 56.0f * s}, 0.0f, pal_.ventana, 0.97f);
    }
    relleno({F.x + 16.0f * s, F.y + 55.0f * s, F.w - 32.0f * s, s}, 0, pal_.filo, 0.85f);
    panelGlow({F.x + 5.0f * s, F.y + 2.0f * s, 172.0f * s, 52.0f * s}, 0.10f);
    {
      const Rect baldosa{F.x + 16.0f * s, F.y + 14.0f * s, 28.0f * s, 28.0f * s};
      logoMarca(baldosa);
      fuente_ = hayBarlow_ ? 2 : 0;
      const std::string productName = st_.productName();
      text(productName, baldosa.x + baldosa.w + 12.0f * s, F.y + (56.0f - 21.0f) * 0.5f * s, 21.0f * s, 1.0f, 1.0f, 1.0f, 1.0f);
      const float finTitulo = baldosa.x + baldosa.w + 12.0f * s + textWidth(productName, 21.0f * s);
      fuente_ = hayBarlow_ ? 1 : 0;
      /* (v1.18) the connected screens, to the right of the name: their kind («3D» in the accent, «2D») and their label; the
         chosen one, filled. Clicking another changes what the panel offers (without 3D: the 3D's tab and its tiles, in
         grey) */
      panelPantallas_.assign(st_.pantallas.size(), fuera);
      chipTip_ = ChipTip{};
      panelFull3d_ = fuera;
      float px = finTitulo + 28.0f * s;
      const float alto = 30.0f * s, tam = 12.5f * s, tamC = 10.5f * s;
      const float gap = 8.0f * s;
      const float count = (float)std::max<size_t>(1, st_.pantallas.size());
      float tope = std::max(px + 60.0f * s, F.x + F.w - (ventana ? 150.0f : 230.0f) * s);
      if (showConsole) {
        // Shorten a model name before hiding the gamepad. Keep room for
        // every connector, even when the window cannot fit all shortcuts.
        float tools = 58.0f + (st_.windowCan ? 80.0f : 0.0f) + (st_.puerto3d ? 76.0f : 38.0f);
        for (const auto &item : st_.teselas) tools += item.menu ? 62.0f : 38.0f;
        const float connectors = px + count * 102.0f * s + (count - 1.0f) * gap;
        tope = std::min(tope, std::max(connectors, F.x + F.w - (tools + 80.0f) * s));
      }
      const float maxWidth = (tope - px - gap * (count - 1.0f)) / count;
      if (st_.dashboardChild) {
        const float width = textWidth(st_.panelOutput, 16.0f * s);
        if (F.w > width + 260.0f * s)
          text(st_.panelOutput, F.x + F.w - width - 65.0f * s, F.y + 19.0f * s, 16.0f * s, ink[0], ink[1], ink[2], .88f);
        icono({F.x + F.w - 50.0f * s, F.y + 14.0f * s, 30.0f * s, 28.0f * s}, icoGamepadTab_, accent[0], accent[1], accent[2], 1.0f);
      }
      for (size_t k = 0; !st_.dashboardChild && k < st_.pantallas.size(); k++) {
        if (maxWidth <= 16.0f * s) break;
        const Hud::State::PantallaVista &pv = st_.pantallas[k];
        const std::string clase = pv.clase == 1 ? "3D" : "2D";
        const bool showClass = maxWidth >= 66.0f * s;
        const float wc = textWidth(clase, tamC) + 12.0f * s;
        const float labelStart = showClass ? 16.0f * s + wc : 6.0f * s;
        /* (3.2.4) a monitor with a lens has a drop-down: its chevron takes the chip's right end. (3.2.14) One without 3D too, for
           ShaderHub's switch: every monitor has one now */
        const bool hasMenu = true;
        const float chevW = hasMenu ? chipmenu::chevronWidth(s) : 0.0f;
        const float padding = labelStart + 8.0f * s + chevW;
        const std::string label = textWidth(pv.rotulo, tam) + padding <= maxWidth ? pv.rotulo : pv.rotulo.substr(0, pv.rotulo.find(" · "));
        const float ancho = std::min(maxWidth, textWidth(label, tam) + padding);
        const Rect r{px, F.y + (56.0f * s - alto) * 0.5f, ancho, alto};
        panelPantallas_[k] = r;
        const bool elegida = (int)k == st_.pantalla, hp = r.inside(mx_, my_);
        const float hover = realce(clv(40, k), hp);
        if (elegida) mask9(r, 1, 10.0f * s, accent[0], accent[1], accent[2], 0.42f);
        relleno({r.x + s, r.y + s, r.w - 2*s, r.h - 2*s}, 9.0f * s, elegida ? pal_.control : pal_.elevado,
                elegida ? 1.0f : 0.48f + 0.45f * hover);
        const Rect c{r.x + 8.0f * s, r.y + (alto - 18.0f * s) * 0.5f, wc, 18.0f * s};
        if (showClass) {
          if (pv.clase == 1) mask9(c, 1, 4.0f * s, accent[0], accent[1], accent[2], elegida ? 1.0f : 0.70f);
          else relleno(c, 4.0f * s, pal_.filo, 1.0f);
          text(clase, c.x + c.w * 0.5f, c.y + (c.h - tamC) * 0.5f - s * 0.5f, tamC, pv.clase == 1 ? 0.07f : dim[0], pv.clase == 1 ? 0.07f : dim[1],
               pv.clase == 1 ? 0.07f : dim[2], 1.0f, true);
        }
        textoCabe(label, r.x + labelStart, r.y + (alto - tam) * 0.5f - s, tam, r.w - padding, ink[0], ink[1], ink[2], elegida ? 1.0f : 0.72f);
        if (hasMenu) {
          const chipmenu::Box cv = chipmenu::chevronOf({r.x, r.y, r.w, r.h}, s);
          const bool open = st_.chipMenu == (int)k, overCv = cv.inside(mx_, my_);
          const float lit = realce(clv(46, k), overCv || open);
          if (lit > 0.004f) relleno({cv.x + 2.0f * s, cv.y + 3.0f * s, cv.w - 4.0f * s, cv.h - 6.0f * s}, 4.0f * s, pal_.filo, 0.55f * lit);
          const float side = 12.0f * s;
          icono({cv.x + (cv.w - side) * 0.5f, cv.y + (cv.h - side) * 0.5f, side, side}, open ? icoChevronUp_ : icoChevronDown_, ink[0], ink[1], ink[2],
                0.55f + 0.45f * std::max(lit, elegida ? 0.6f : 0.0f));
        }
        /* (3.2.4) the chip's own rectangle, and only it, shows the monitor's full name after a short wait */
        if (hp && st_.chipMenu < 0) {
          const double nowS = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
          if (chipHoverK_ != (int)k) chipHoverK_ = (int)k, chipHoverSince_ = nowS;
          if (chipmenu::tooltipDue(chipHoverSince_, nowS, false) || forceChipTip_) chipTip_ = {(int)k, r, s};
          else animando_ = true;   /* repaint until the wait is over, even with the pointer still */
        }
        px += ancho + gap;
      }
      titleEnd_ = px;
      if (st_.chipMenu >= 0 && (st_.chipMenu != st_.pantalla || (size_t)st_.chipMenu >= st_.pantallas.size())) st_.chipMenu = -1;   /* its monitor is gone or no longer the chosen one */
      if (chipHoverK_ >= 0 && !(chipHoverK_ < (int)panelPantallas_.size() && panelPantallas_[(size_t)chipHoverK_].inside(mx_, my_))) chipHoverK_ = -1, chipHoverSince_ = -1.0;
      /* (2.0) Full 3D mode's switch: not in the middle of the bar («full 3d pill stays in the middle and looks bad there») nor in the 3D tab,
         but under the 3D monitor's own chip, while the mouse (or the controller's focus) is on either: «que la pestaña de full3d salga al pasar
         el mouse por la del display 3d, asi no metes el menu estorbando en otros». It is drawn at the end, over the card */
      /* (3.1) and under it the 2D mode's switch, on a monitor with a lens (Rodolfo: «que el modo 2D en monitor 3D se ponga en un botón hover
         como ya está el Full 3D»); on one already in 2D, it alone, as the way back */
      panelFull3d_ = fuera, full3dDrop_ = fuera, full3dHintChip_ = fuera, panel2d_ = fuera, panelShaderHub_ = fuera;
      for (size_t k = 0; k < st_.pantallas.size() && k < panelPantallas_.size(); k++) {
        const Rect &chip = panelPantallas_[k];
        if ((int)k != st_.pantalla || chip.w <= 0.0f) continue;
        const bool lens = st_.pantallas[k].lens;
        /* (3.2.14) ShaderHub's switch where the service would ask about it: a monitor without 3D that is not a lens monitor set
           to 2D mode (that one is ShaderHub already) */
        const bool shaderHub = st_.pantallas[k].clase != 1 && !(lens && st_.forced2D);
        const bool full3d = lens && st_.full3dCan && st_.pantallas[k].clase == 1 && !st_.forced2D;
        if (full3d) full3dHintChip_ = chip, full3dHintS_ = s;   /* (2.2) where the hint's arrow points */
        const float label = std::max({textWidth("Full 3D", tam), textWidth(idioma::tr("Modo 2D"), tam), textWidth("ShaderHub", tam)});
        const float w = std::max(chip.w, 12.0f * s + 16.0f * s + 8.0f * s + label + 14.0f * s + 32.0f * s + 10.0f * s);
        const float row = alto + 8.0f * s;
        /* (3.2.4) out only while it was opened (a click on the chip or its chevron; chipmenu.h): pointing at the chip opens nothing, and a
           closed one has no rectangle, so it never gets in the tab row's way. Inside the window, whatever the width */
        if (st_.chipMenu == (int)k || forceFull3dDrop_) {
          const int rows = (full3d ? 1 : 0) + (lens ? 1 : 0) + (shaderHub ? 1 : 0);
          const chipmenu::Box d = chipmenu::dropFor({chip.x, chip.y, chip.w, chip.h}, w, row, rows, s, {F.x, F.y, F.w, F.h});
          const Rect drop{d.x, d.y, d.w, d.h};
          full3dDrop_ = drop, full3dS_ = s;
          float y = drop.y;
          if (full3d) panelFull3d_ = {drop.x, y, drop.w, row + 4.0f * s}, y += row;
          if (lens) panel2d_ = {drop.x, y, drop.w, row + 4.0f * s}, y += row;
          if (shaderHub) panelShaderHub_ = {drop.x, y, drop.w, row + 4.0f * s};
        }
        break;
      }
    }
    panelCerrar_ = st_.dashboardChild ? fuera : Rect{F.x + F.w - 48.0f * s, F.y + 12.0f * s, 32.0f * s, 32.0f * s};
    /* (v1.17) without the arrow to go back to the pill (Rodolfo: «quita la flecha»): closing already gives the video back,
       and the arrow also sent `capa = mostrar` right when KWin gives the focus back to the browser */
    panelVolver_ = fuera;
    if (!st_.dashboardChild) {
      const bool hc = panelCerrar_.inside(mx_, my_);
      const float rc = realce(clv(41), hc);   /* (v1.18) */
      if (rc > 0.004f) relleno(panelCerrar_, 10.0f * s, pal_.controlHov, rc);
      icono({panelCerrar_.x + 8.0f * s, panelCerrar_.y + 8.0f * s, 16.0f * s, 16.0f * s}, icoCerrar_, ink[0], ink[1], ink[2], 0.80f + 0.20f * rc);
    }
    /* (v1.16) without the update arrow next to the cross (Rodolfo: «quita el boton de update de arriba, mismo
      comportamiento pero recuerda que ya lo movimos, ahora esta en la interfaz, pon la funcion a su boton»): the Version
      tile does it, with its label on hovering and the arrow in amber if there is a new version */
    panelActualizar_ = fuera;
    /* (v1.18) «Informar de un error» was a pill at the frame's bottom left, (3.0.14) tucked into a tab on its bottom edge when the interface
       reached it. (3.1) That tab got in the way of the tab column on the left (Ajustes, the last one, sat on it): it is an icon in the title
       bar now, with «Portar el 3D de este monitor» beside it when that applies (below, with the bar's other buttons) */
    panelError_ = panelPuerto_ = fuera;
    rotuloActualizar = !st_.actualizacion.empty()
                           ? idioma::trf("Hay una actualización pendiente: {} {}. Pica para instalarla.", {st_.productName(), st_.actualizacion})
                           : st_.alDia ? idioma::trf("{} está al día. Pica para volver a comprobarlo.", {st_.productName()})
                                       : idioma::tr("Aún no se ha buscado ninguna actualización. Pica para buscarla.");

    /* the tabs, those that do not come out (like Juegos over a game) taking no room. (v1.79) Low, with their icon on the left, and the whole row
       as wide as the interface; what they show follows that width (Rodolfo: «que abarquen toda el área de la interfaz», «pestañas pequeñas con
       un icono a la izquierda») */
    const float leftAll = F.x + std::floor((F.w - total * s) * 0.5f), otherHalf = (anchoC + panellayout::kHalfGap) * s;
    /* (3.1) with the tabs under the card, the card first and the row right below it */
    /* (3.1) the full card's cap counts the tab row's height when the row is not above it: with the column at a side the card used to stop a
       row short of the screen's bottom, an empty band (Rodolfo: «aprovecha el borde inferior cuando no hay pestañas, lo dejas hueco») */
    const float guideHeight = padpanel::footerHeight(st_, vw, vh, fondoVelado());
    const float cardH = std::max(160.0f, std::min((ventana ? 4000.0f : 900.0f + (tabsColumn ? panellayout::kTabs * ts + panellayout::kGap : 0.0f)) * s, F.h - guideHeight - arribaC * s - 16.0f * s - (tabsBelow ? (panellayout::kTabs * ts + panellayout::kGap) * s : 0.0f)));
    const float izqC = halves && !st_.gamesRight ? leftAll + otherHalf : leftAll;
    const float topY = F.y + arribaT * s, bottomY = F.y + arribaC * s + cardH + panellayout::kGap * s;
    const float arriba = tabSide == pinnedtabs::Side::Bottom ? bottomY : topY;
    contentX_ = izqC;
    const float still = st_.resizingWidth ? 0.001f : 0.075f;   /* with an edge in the hand everything goes with it */
    const int nT = (int)vistas.size();
    /* (v1.86) they are dragged to another place, like the options at the bottom; with one in the hand all are as wide */
    tabsSeen_ = vistas;
    /* (3.1) a pinned category of Ajustes' list is a shortcut into it: lit while its section is the one opened, Ajustes otherwise. (3.1.2) The
       one opened, not the one in sight: scrolling the list no longer moves the light from shortcut to shortcut (Rodolfo: it only moves
       when a tab is picked) */
    int litTab = st_.pestana;
    if (st_.pestana == 3 && !st_.settingsSection.empty() && !st_.reportPage)
      for (int v : vistas)
        if (v >= pinnedtabs::kSectionTab && pinnedtabs::keyOf(v) == "ajustes:" + st_.settingsSection) litTab = v;
    // Gamepad opened from Ajustes' tiles belongs to Ajustes.
    if (st_.pestana == panellayout::kGamepadTab && std::find(vistas.begin(), vistas.end(), litTab) == vistas.end()) litTab = 3;
    /* (3.1.2) the sliding line never goes to Ajustes (Rodolfo: «quita la rayita de las pestañas cuando se vaya a Ajustes, es un salto
       innecesario; que se quede mientras en la última que estuvo de las fijadas»): it stays on the last other tab picked; Ajustes shows it
       is open by its own tint and accent icon. Nor does it follow a page opened from a chip (not a tab) */
    if (litTab != 3 && std::find(vistas.begin(), vistas.end(), litTab) != vistas.end()) lineTab_ = litTab;
    if (std::find(vistas.begin(), vistas.end(), lineTab_) == vistas.end()) lineTab_ = -1;
    int chosenT = -1, heldT = -1;
    for (int k = 0; k < nT; k++) {
      if (vistas[(size_t)k] == litTab) chosenT = k;
      if (vistas[(size_t)k] == st_.movingTab) heldT = k;
    }
    if (heldT < 0) st_.movingTab = -1;
    const float tabsH = panellayout::kTabs * s * ts;   /* (3.1) a tab's height, in a row or in a column */
    /* (3.1) compact tabs, as wide as what they say, in one group in the middle of the row (Rodolfo: «y mejor céntralas»), Ajustes (by
       default the last one) a little narrower; with no room for every name, only the chosen one and the one under the mouse keep it. Or a
       column on the left or the right of the card (the factory one: the left), Ajustes at its foot; a column too wide for the window keeps
       icons alone, each name on hovering. The whole row is placed, filled and emptied by dragging (pinned_tabs.h): no buttons on it */
    int underT = -1;
    if (heldT < 0)
      for (int k = 0; k < nT; k++)
        if ((size_t)vistas[(size_t)k] < panelPestanas_.size() && panelPestanas_[(size_t)vistas[(size_t)k]].inside(mx_, my_)) underT = k;
    auto nombreT = [&](int i) { return i == 0 ? std::string(idioma::tr("3D")) : (size_t)i < st_.pestanas.size() ? st_.pestanas[(size_t)i] : std::string(); };
    const float tabGap = (tabsColumn ? 4.0f : 6.0f) * s * ts, iconOnly = 52.0f * s * ts;   /* (3.1) a little more air between tabs in a row */
    // Effects, wallpapers and neural rendering share one row whenever available.
    const float preferredChip = std::round(tabsH * (tabsColumn ? 0.78f : 0.62f)), chipGap = 6.0f * s * ts, chipsLead = 28.0f * s * ts;
    std::vector<float> fullW((size_t)nT);
    fuente_ = hayBarlow_ ? 2 : 0;
    float widestT = iconOnly;
    for (int k = 0; k < nT; k++) {
      const int i = vistas[(size_t)k];
      // Reserve the same room before and after hover so the title never shifts or clips.
      const float margins = desktopControls ? 84.0f : (i == 3 ? 58.0f : 74.0f);
      fullW[(size_t)k] = (margins * s + textWidth(nombreT(i), 16.5f * s)) * ts;
      if (bandOf(i) >= 2) widestT = std::max(widestT, fullW[(size_t)k]);
    }
    fuente_ = hayBarlow_ ? 1 : 0;
    /* the column: as wide as its widest name, or icons alone when that would take too much of the card */
    const bool leftColumn = bandUsed(2), rightColumn = bandUsed(3);
    const int columns = int(leftColumn) + int(rightColumn);
    const float gapWidth = 12.0f * s;
    const float columnBudget = std::min(250.0f * s * ts, anchoC * s * (columns == 2 ? 0.17f : 0.24f));
    const bool colNames = pinnedtabs::columnLabels(F.w >= F.h, leftColumn, rightColumn, widestT, columnBudget);
    const float colW = colNames ? widestT : iconOnly;
    const auto shortcuts = pinnedtabs::quickRow(colW, preferredChip, tabGap, s, (int)rowPages.size());
    const float chipSide = tabsColumn ? shortcuts.side : preferredChip;
    const float chipsW = rowPages.empty() ? 0.0f : (float)rowPages.size() * chipSide + (float)(rowPages.size() - 1) * chipGap + chipsLead;
    // Split layouts can have a second column. Only the column carrying the shortcuts needs their width.
    const float leftW = primaryBand == 2 ? shortcuts.width : colW, rightW = primaryBand == 3 ? shortcuts.width : colW;
    const float cardX = izqC + (leftColumn ? leftW + gapWidth : 0.0f);
    const float cardW = anchoC * s - (cardX - izqC) - (rightColumn ? rightW + gapWidth : 0.0f);
    const float cardY = F.y + arribaC * s, cardHh = cardH;
    contentW_ = cardW / s;
    const Rect topBand{cardX, topY, cardW, tabsH};
    const Rect bottomBand{cardX, tabsBelow ? bottomY : F.y + F.h - tabsH - 16.0f * s, cardW, tabsH};
    const Rect bandBoxes[4] = {topBand, bottomBand, {izqC, cardY, leftW, cardHh}, {izqC + anchoC * s - rightW, cardY, rightW, cardHh}};
    const Rect &rowBox = bandBoxes[primaryBand];
    tabRow_ = bandUsed(primaryBand) ? rowBox : fuera;
    upperTabRow_ = tabsAbove && primaryBand != 0 ? topBand : fuera;
    lowerTabRow_ = tabsBelow && primaryBand != 1 ? bottomBand : fuera;
    leftTabColumn_ = leftColumn && primaryBand != 2 ? bandBoxes[2] : fuera;
    tabBandTargets_[0] = topBand, tabBandTargets_[1] = bottomBand;
    tabBandTargets_[2] = bandBoxes[2];
    if (!leftColumn) tabBandTargets_[2].w = iconOnly;
    tabSide_ = primaryBand;
    pinnedtabs::DragPlace place{mx_, my_, rowBox.x, rowBox.y, rowBox.w, rowBox.h, F.x, F.y, F.x + F.w, F.y + F.h, tabSide};
    const auto individualTarget = [&] {
      if (mx_ < izqC || mx_ > izqC + anchoC * s || my_ < F.y || my_ > F.y + F.h) return -1;
      if (tabBandTargets_[2].inside(mx_, my_)) return 2;
      if (mx_ < cardX || mx_ > cardX + cardW) return -1;
      const auto near = [&](const Rect &r) { return my_ >= r.y - 10.0f * s && my_ <= r.y + r.h + 10.0f * s; };
      if (near(topBand) || my_ <= F.y + 60.0f * s) return 0;
      if (near(bottomBand) || my_ >= F.y + F.h - 60.0f * s) return 1;
      return -1;
    };
    pinnedtabs::Drop dropNow = pinnedtabs::Drop::None;
    const ItemPanel *tileHeld = st_.movingCard >= 0 && (size_t)st_.movingCard < st_.items.size() && st_.items[(size_t)st_.movingCard].tipo == ItemPanel::Mosaico
                                    ? &st_.items[(size_t)st_.movingCard] : nullptr;
    int targetBand = -1;
    if (heldT >= 0) {
      targetBand = tabsColumn && rowBox.inside(mx_, my_) ? -1 : individualTarget();
      if (splitBands && tabsColumn && pinnedtabs::onRow(place) && targetBand < 0) {
        targetBand = primaryBand;
        dropNow = pinnedtabs::Drop::TabToSide;
      } else if (targetBand >= 0 && (splitBands || targetBand != primaryBand)) {
        dropNow = targetBand == 2 ? pinnedtabs::Drop::TabToSide : targetBand == 1 ? pinnedtabs::Drop::TabToBottom : pinnedtabs::Drop::TabToTop;
      } else {
        targetBand = -1;
        dropNow = pinnedtabs::drop(pinnedtabs::Drag::Tab, place, pinnedtabs::keyOf(vistas[(size_t)heldT]), {});
        if (dropNow == pinnedtabs::Drop::ToTop || dropNow == pinnedtabs::Drop::ToBottom) {
          targetBand = dropNow == pinnedtabs::Drop::ToBottom ? 1 : 0;
          dropNow = targetBand == 1 ? pinnedtabs::Drop::TabToBottom : pinnedtabs::Drop::TabToTop;
        } else if (dropNow == pinnedtabs::Drop::ToLeft) {
          targetBand = 2;
          dropNow = pinnedtabs::Drop::TabToSide;
        } else if (dropNow == pinnedtabs::Drop::ToRight) dropNow = pinnedtabs::Drop::None;
      }
    } else if (st_.movingRow) {
      dropNow = pinnedtabs::drop(pinnedtabs::Drag::Row, place, "", {});
    } else if (tileHeld) {
      targetBand = splitBands ? individualTarget() : -1;
      if ((targetBand >= 0 || pinnedtabs::onRow(place)) && tileHeld->pin != 2 && !tileHeld->pinKey.empty())
        dropNow = tileHeld->pin == 3 ? pinnedtabs::Drop::Full : pinnedtabs::Drop::Pin;
    }
    const bool tabBandDrop = dropNow == pinnedtabs::Drop::TabToTop || dropNow == pinnedtabs::Drop::TabToBottom ||
                             dropNow == pinnedtabs::Drop::TabToSide;
    const bool heldOut = heldT >= 0 && dropNow != pinnedtabs::Drop::Reorder;
    const bool pinDrop = dropNow == pinnedtabs::Drop::Pin || dropNow == pinnedtabs::Drop::Full;
    // Use the previous hit boxes for the insertion point, counting only tabs in the destination band.
    const bool alongColumn = targetBand < 0 ? tabsColumn : pinnedtabs::upright((pinnedtabs::Side)targetBand);
    const float along = alongColumn ? my_ : mx_;
    std::vector<float> middles;
    std::vector<int> others;
    for (int k = 0; k < nT; k++) {
      const int id = vistas[(size_t)k];
      if (k == heldT || bandOf(id) != (targetBand < 0 ? primaryBand : targetBand)) continue;
      if ((size_t)id < panelPestanas_.size() && panelPestanas_[(size_t)id].w > 0.0f) {
        const Rect &r = panelPestanas_[(size_t)id];
        middles.push_back(alongColumn ? r.y + 0.5f * r.h : r.x + 0.5f * r.w);
        others.push_back(id);
      }
    }
    const int slot = pinnedtabs::slotAt(along, middles);
    const int fallsT = heldT >= 0 && !heldOut ? slot : -1;
    tabFall_ = fallsT;
    dropNow_ = (int)dropNow;
    dropBefore_ = (tabBandDrop || pinDrop) && slot < (int)others.size() ? others[(size_t)slot] : -1;
    dropBand_ = tabBandDrop || pinDrop ? targetBand : -1;

    std::vector<int> orders[4];
    for (int k = 0; k < nT; k++)
      if (k != heldT) orders[bandOf(vistas[(size_t)k])].push_back(k);
    auto &orderT = orders[primaryBand];
    if (fallsT >= 0) orderT.insert(orderT.begin() + std::clamp(fallsT, 0, (int)orderT.size()), heldT);
    const bool previewBand = targetBand < 0 || bandUsed(targetBand);
    if ((dropNow == pinnedtabs::Drop::Pin || (splitBands && tabBandDrop)) && previewBand) {
      auto &order = orders[targetBand < 0 ? primaryBand : targetBand];
      order.insert(order.begin() + std::clamp(slot, 0, (int)order.size()), -2);
    }
    std::vector<Rect> places((size_t)nT, fuera);
    std::vector<bool> named((size_t)nT, false);
    Rect phantomAt = fuera;
    float groupLeft[4] = {}, groupRight[4] = {};
    float sideTabH = tabsH;
    for (int band = 2; band < 4; ++band) {
      const auto &order = orders[band];
      if (order.empty()) continue;
      const bool footSettings = order.back() >= 0 && vistas[(size_t)order.back()] == 3;
      const float chipRoom = band != primaryBand || rowPages.empty() ? 0.0f : chipSide + 2.0f * tabGap + (footSettings ? 4.0f * s : 0.0f);
      const float available = cardHh - 12.0f * s - chipRoom - (float)(order.size() - 1) * tabGap;
      const float height = std::clamp(available / (float)order.size(), 1.0f, tabsH);
      if (band == primaryBand) sideTabH = height;
      float y = cardY + 6.0f * s;
      for (size_t j = 0; j < order.size(); j++) {
        const int k = order[j];
        const Rect r{bandBoxes[band].x, (footSettings && j + 1 == order.size()) ? cardY + cardHh - height - 6.0f * s : y, bandBoxes[band].w, height};
        if (k == -2) phantomAt = r;
        else places[(size_t)k] = r, named[(size_t)k] = colNames;
        y += height + tabGap;
      }
    }
    for (int band = 0; band < 2; ++band) {
      const auto &order = orders[band];
      if (order.empty()) continue;
      const float reserved = band == primaryBand ? chipsW : 0.0f;
      const float room = std::max(0.0f, bandBoxes[band].w - reserved);
      const float count = (float)order.size();
      const float gap = std::min(tabGap, room / (2.0f * count));
      const float width = room - gap * (count - 1.0f);
      const float compact = std::min(iconOnly, width / count);
      std::vector<float> widths;
      float fullSum = 0.0f, groupW = 0.0f;
      for (int k : order) fullSum += k < 0 ? iconOnly : fullW[(size_t)k];
      const bool allNames = fullSum <= width;
      for (int k : order) {
        const bool hasName = k >= 0 && (allNames || k == chosenT || k == underT || k == heldT);
        if (k >= 0) named[(size_t)k] = hasName;
        const float natural = hasName ? fullW[(size_t)k] : compact;
        const float assigned = allNames ? std::max(natural, std::min(210.0f * s * ts, width / count)) : natural;
        widths.push_back(assigned);
        groupW += assigned;
      }
      // Shrink extra label room before squeezing icons, so hit boxes stay inside a narrow window.
      if (groupW > width && groupW > compact * count) {
        const float factor = (width - compact * count) / (groupW - compact * count);
        for (float &tw : widths) tw = compact + (tw - compact) * factor;
        groupW = width;
      }
      groupW += gap * (count - 1.0f);
      float x = bandBoxes[band].x + std::max(0.0f, std::min((bandBoxes[band].w - groupW) * 0.5f, room - groupW));
      groupLeft[band] = x, groupRight[band] = x + groupW;
      for (size_t j = 0; j < order.size(); ++j) {
        const Rect r{x, bandBoxes[band].y, widths[j], tabsH};
        if (order[j] < 0) phantomAt = r;
        else places[(size_t)order[j]] = r;
        x += widths[j] + gap;
      }
    }
    for (Rect &box : titlePages_) box = fuera;
    for (size_t j = 0; j < rowPages.size(); j++) {
      const int slot = rowPages[j] == 5 ? 0 : rowPages[j] == 6 ? 1 : 2;
      if (tabsColumn) {   /* at the column's foot, above Ajustes when it sits there */
        const bool footSettings = !orderT.empty() && orderT.back() >= 0 && vistas[(size_t)orderT.back()] == 3;
        const float bottom = cardY + cardHh - 6.0f * s - (footSettings ? sideTabH + tabGap + 4.0f * s : 0.0f);
        /* (3.1) side by side in one row, centred in the column (Rodolfo: one row for both, not one each) */
        const float rowW = (float)rowPages.size() * chipSide + (float)(rowPages.size() - 1) * tabGap;
        titlePages_[slot] = {rowBox.x + std::max(0.0f, std::floor((rowBox.w - rowW) * 0.5f)) + (float)j * (chipSide + tabGap),
                             bottom - chipSide - tabGap, chipSide, chipSide};
      } else {
        const float first = rowBox.x + rowBox.w - chipsW + chipsLead;   /* anchored at the row's right end */
        titlePages_[slot] = {first + (float)j * (chipSide + chipGap), arriba + std::floor((tabsH - chipSide) * 0.5f), chipSide, chipSide};
      }
    }
    if (heldT >= 0 && heldOut) {   /* out of the row: it follows the pointer */
      named[(size_t)heldT] = true;
      places[(size_t)heldT] = {mx_ - movingGrab_, my_ - movingGrabY_, fullW[(size_t)heldT], tabsH};
    }
    /* Draw both grounds without adding navigation or a duplicate page title to the lower band. */
    for (int band = 0; band < 4; ++band) {
      if (orders[band].empty()) continue;
      const bool rowHeld = st_.movingRow;
      const bool vertical = band >= 2;
      const float y = bandBoxes[band].y;
      const Rect ground = vertical ? Rect{bandBoxes[band].x - 4.0f * s, cardY, bandBoxes[band].w + 8.0f * s, cardHh}
                                     : Rect{groupLeft[band] - 4.0f * s, y - 4.0f * s, groupRight[band] - groupLeft[band] + 8.0f * s, tabsH + 8.0f * s};
      if (desktopStyle && !vertical && !rowHeld) {
        relleno({ground.x, y + tabsH - s, ground.w, s}, 0, pal_.filo, .68f);
      } else {
        relleno(ground, 16.0f * s, pal_.filo, rowHeld ? 0.92f : 0.62f);
        relleno({ground.x + s, ground.y + s, ground.w - 2*s, ground.h - 2*s}, 15.0f * s, pal_.ventana, 0.97f);
      }
      if (rowHeld)
        for (const Rect &e : {Rect{ground.x, ground.y, ground.w, 1.5f}, Rect{ground.x, ground.y + ground.h - 1.5f, ground.w, 1.5f}, Rect{ground.x, ground.y, 1.5f, ground.h},
                              Rect{ground.x + ground.w - 1.5f, ground.y, 1.5f, ground.h}})
          relleno(e, 0.0f, pal_.acento, 0.8f);
      if (!vertical && band == primaryBand) {
        std::string here = nombreT(st_.pestana);
        if (st_.pestana == 3 && st_.settingsSection.empty()) here = idioma::tr("Categorías");
        else if (st_.pestana == 3)
          for (const Letter &l : letters_)
            if (l.text == st_.settingsHere) here += " · " + l.name;
        fuente_ = hayBarlow_ ? 2 : 0;
        const float room = groupLeft[band] - bandBoxes[band].x - 30.0f * s;
        if (room >= 130.0f * s) textoCabe(here, bandBoxes[band].x + 6.0f * s, y + (tabsH - 20.0f * s) * 0.5f, 20.0f * s, room, ink[0], ink[1], ink[2], 0.55f);
        fuente_ = hayBarlow_ ? 1 : 0;
      }
    }
    panelPestanas_.assign(st_.pestanas.size(), fuera);
    panelPinPestana_.assign(st_.pestanas.size(), fuera), pinPestanaHov_ = -1;
    panelUnpin_.assign(st_.pestanas.size(), fuera), unpinHov_ = -1;
    const Rect *iconoPest[panellayout::kTabsThereAre] = {&icoCubo_, &icoMando_, &icoEnchufe_, &icoDeslizadores_, &icoFg_, &icoEfectos_, &icoFondos_, &icoGamepadTab_};
    auto nombrePest = [&](int i) { return i == 0 ? std::string(idioma::tr("3D")) : (size_t)i < st_.pestanas.size() ? st_.pestanas[(size_t)i] : std::string(); };
    Rect rayaPuesta{-10.0f, -10.0f, 0.0f, 0.0f};
    auto tab = [&](int k) {
      const int i = vistas[(size_t)k];
      const bool moving = k == heldT;
      const int band = bandOf(i);
      const bool vertical = band >= 2;
      const Rect &rail = bandBoxes[band];
      const unsigned layout = unsigned(band) + (ventana ? 4u : 0u);
      const Rect t = places[(size_t)k];   /* where it is clicked */
      panelPestanas_[(size_t)i] = moving && heldOut ? fuera : t;
      const bool gris = ((size_t)i < st_.pestanaGris.size() && st_.pestanaGris[(size_t)i]) || (st_.sin3D && i == 0);
      const bool puesta = i == litTab, over = k == underT || moving, hov = over && !gris;
      const float tenueT = gris ? 0.38f : 1.0f;
      /* (v1.18) the tile lightens with the mouse and goes to the set one's background little by little; the icon takes the
         accent when chosen. The set one's line does not jump: it slides from the previous to the new one */
      const float rh = realce(clv(44, (uint64_t)i), hov && !puesta), rp = anima(clv(45, (uint64_t)i), puesta ? 1.0f : 0.0f, desktopStyle ? .044f : .070f);
      /* (v1.79) with icons alone, the chosen one and the one under the mouse open, and the others make room. In the hand along its row it
         follows the pointer along it; out of the row, everywhere */
      Rect d = t;
      if (moving && !heldOut) {
        if (vertical) d.y = std::clamp(my_ - movingGrabY_, rowBox.y, rowBox.y + rowBox.h - t.h);
        else d.x = std::clamp(mx_ - movingGrab_, izqC, izqC + anchoC * s - t.w);
      }
      const bool snap = moving;
      d.x = rail.x + anima(clv(220, (uint64_t)i, layout), d.x - rail.x, snap ? 0.001f : still, 240.0f * s);
      d.y = rail.y + anima(clv(221, (uint64_t)i, layout), d.y - rail.y, snap ? 0.001f : still, 240.0f * s);
      d.w = anima(clv(222, (uint64_t)i, layout), t.w, still, 160.0f * s);
      d.h = anima(clv(223, (uint64_t)i, layout), t.h, still, 160.0f * s);
      const float open = anima(clv(102, (uint64_t)i), named[(size_t)k] ? 1.0f : 0.0f, 0.060f);
      if ((!named[(size_t)k] || (splitBands && d.w < fullW[(size_t)k])) && over && heldT < 0) chipHelp = nombrePest(i);
      const std::string nota = gris ? std::string(idioma::tr(st_.sin3D && i == 0 ? "Monitor 2D" : (i == 4 || i == 5) ? "Con un juego o un vídeo" : "En el escritorio"))
                                    : ((size_t)i < st_.pestanasNota.size() ? st_.pestanasNota[(size_t)i] : std::string());
      /* (v1.80) what it has, only with the mouse on it (Rodolfo: «ya es más práctico meterlo en la mayoría, si no es que en todas») */
      const bool news = !gris && (size_t)i < st_.pestanasAviso.size() && st_.pestanasAviso[(size_t)i];   /* (v1.90) */
      const float says = anima(clv(103, (uint64_t)i), !nota.empty() && (over || news) && open > 0.5f ? 1.0f : 0.0f, 0.060f);
      const float lift = moving && heldOut ? 0.80f : 1.0f;
      if (gris) {
        relleno(d, 12.0f * s, pal_.gris, 0.84f * lift);
      } else {
        const float lit = std::max(rh, rp);
        if (desktopStyle && !vertical && !moving) {
          // Use the dashboard underline. Keep the full tab for pointer input.
          if (rh > .004f) {
            relleno(d, 12*s, pal_.elevado, .67f*rh);
            panelGlow(d,.16f*rh);
            const float trail = d.w*.38f*rh;
            mask9({d.x+(d.w-trail)*.5f,d.y+d.h-2*s,trail,2*s},0,s,
                  panelLight[0],panelLight[1],panelLight[2],.66f*rh);
          }
        } else if (desktopStyle && !moving && lit > .004f) {
          mask9(d, 1, 12 * s, panelLight[0], panelLight[1], panelLight[2], .35f * rh + .72f * rp);
          const float inset = 1.5f * s;
          relleno({d.x + inset, d.y + inset, d.w - 2 * inset, d.h - 2 * inset}, 10.5f * s, pal_.elevado, .46f + .50f * lit);
        } else {
          relleno(d, 12.0f * s, pal_.elevado, moving ? lift : 0.46f + 0.50f * lit);
        }
        if (lit > 0.004f && (!desktopStyle || vertical || moving)) {
          mask9(d, 1, 12.0f * s, accent[0], accent[1], accent[2], (0.07f * rh + 0.11f * rp) * lift);
          panelGlow(d, 0.10f * lit);
        }
      }
      if (moving) {   /* its edge, in the accent */
        for (const Rect &e : {Rect{d.x, d.y, d.w, 1.5f}, Rect{d.x, d.y + d.h - 1.5f, d.w, 1.5f}, Rect{d.x, d.y, 1.5f, d.h}, Rect{d.x + d.w - 1.5f, d.y, 1.5f, d.h}})
          relleno(e, 0.0f, pal_.acento, 1.0f);
      }
      /* with the mouse on it, the dots it is taken by */
      const float rd = anima(clv(109, (uint64_t)i), over && open > 0.5f ? 1.0f : 0.0f, 0.060f);
      if (rd > 0.01f)
        for (int fy = 0; fy < 3; fy++)
          for (int fx = 0; fx < 2; fx++)
            mask9({d.x + (4.0f + 4.0f * (float)fx) * s * ts, d.y + d.h * 0.5f + (-6.0f + 5.5f * (float)fy) * s * ts, 2.2f * s, 2.2f * s}, 0, 1.1f * s, ink[0], ink[1], ink[2],
                  (moving ? 0.90f : 0.40f) * rd);
      if (i == lineTab_ && !(moving && heldOut))
        rayaPuesta = vertical ? Rect{band == 2 ? d.x : d.x + d.w - 3.0f * s, d.y + 0.19f * d.h, 3.0f * s, 0.62f * d.h}
                                : Rect{d.x + 0.18f * d.w, d.y + d.h - 3.0f * s, 0.64f * d.w, 3.0f * s};
      /* (3.1) an Ajustes section pinned as a tab: its icon */
      /* (3.1) «Pantalla y 3D» pinned is the 3D tab: the cube, as the old one, and its full name on hovering */
      const bool threeDTab = i == pinnedtabs::kSectionTab + settingssections::Display && !st_.sin3D;
      const Rect *tabIcon = i == panellayout::kDesktopHome ? &icoHome_ : threeDTab ? &icoCubo_ : i < panellayout::kTabsThereAre ? iconoPest[i] : i >= pinnedtabs::kSectionTab && i < pinnedtabs::kSectionTab + settingssections::kCount ? &settingsIcons_[i - pinnedtabs::kSectionTab] : nullptr;
      if (threeDTab && over && heldT < 0) chipHelp = idioma::tr("Pantalla y 3D");
      const float is = std::min(24.0f * s * ts, std::min(d.h, d.w) * 0.82f);
      /* (3.1) a tab wider than what it says (few tabs filling the row): its icon and its name in its middle */
      const float inset = !vertical && named[(size_t)k] ? std::max(0.0f, 0.5f * (d.w - fullW[(size_t)k])) : 0.0f;
      if (tabIcon) {
        const float ix = d.x + mezcla((d.w - is) * 0.5f, 16.0f * s * ts + inset, open);
        const float lit = std::max(rh, rp);
        icono({ix, d.y + (d.h - is) * 0.5f, is, is}, *tabIcon, mezcla(dim[0], panelLight[0], lit),
              mezcla(dim[1], panelLight[1], lit), mezcla(dim[2], panelLight[2], lit), (0.91f + 0.09f * lit) * tenueT);
        if (news) mask9({ix + is - 5.0f * s, d.y + (d.h - is) * 0.5f - 3.0f * s, 8.0f * s, 8.0f * s}, 0, 4.0f * s, 0.98f, 0.76f, 0.18f, 1.0f);
      }
      // Keep the pin in the tab corner, independent of centred labels and their width.
      const float unit = s * ts;
      const bool compactPin = !named[(size_t)k] || t.w < 86.0f * unit;
      const float pinSize = std::min((compactPin ? 17.0f : 26.0f) * unit, t.h);
      const Rect pin{t.x + t.w - pinSize, t.y, pinSize, pinSize};
      const bool withPin = desktopControls && !gris && heldT < 0 && t.w >= 36.0f * unit &&
                           (i == st_.pestanaInicio || over);
      if (open > 0.01f) {
        const float x = d.x + inset + 52.0f * unit;
        const float room = std::max(0.0f, d.x + d.w - x - (desktopControls ? (compactPin ? 18.0f : 30.0f) * unit : 10.0f * s));
        fuente_ = hayBarlow_ ? 2 : 0;
        const float fs = 16.5f * s * ts;
        textoCabe(nombrePest(i), x, d.y + (d.h - fs) * 0.5f - mezcla(1.0f, 9.0f * ts, says) * s, fs, room,
                  ink[0], ink[1], ink[2], (0.83f + 0.17f * std::max(rh, rp)) * tenueT * open);
        fuente_ = hayBarlow_ ? 1 : 0;
        /* in grey, the note says why: it is only opened on the desktop; the 3D's on a screen that does not have it, that it is a 2D monitor
           (v1.18); and (v1.21) Efectos (5) and FG (4) on the desktop: they are about what is being watched */
        if (says > 0.01f)
          textoCabe(nota, x, d.y + d.h * 0.5f + (5.0f * ts - 4.0f * (1.0f - says)) * s, 12.5f * s * std::min(ts, 1.15f), desktopControls ? room : d.w - 62.0f * s * ts, gris ? dim[0] : accent[0], gris ? dim[1] : accent[1],
                    gris ? dim[2] : accent[2], (gris ? 0.7f : 1.0f) * says * open);
      }
      if (withPin) {
        const bool esInicio = i == st_.pestanaInicio, hp = pin.inside(mx_, my_);
        panelPinPestana_[(size_t)i] = pin;
        if (hp) pinPestanaHov_ = i;
        const float *color = esInicio ? panelLight : ink;
        // Only direct hover gets a badge. Keep the larger pointer area at the edge.
        const float centerX = pin.x + pin.w - (compactPin ? 8.f : 10.5f) * unit;
        const float centerY = pin.y + (compactPin ? 8.f : 10.5f) * unit;
        const float radius = (compactPin ? 6.5f : 9.f) * unit;
        if (hp)
          mask9({centerX-radius,centerY-radius,2*radius,2*radius}, 0, radius, color[0], color[1], color[2], .18f);
        const float glyph = (compactPin ? 9.f : 11.f) * unit;
        const float opacity = hp ? 1.f : over ? (esInicio ? .70f : .46f) : .34f;
        icono({centerX-glyph*.5f,centerY-glyph*.5f,glyph,glyph}, icoPin_, color[0], color[1], color[2], opacity);
      }
    };
    for (int k = 0; k < nT; k++)
      if (k != heldT) tab(k);
    if (rayaPuesta.w > 0.0f) {
      const int band = bandOf(lineTab_);
      const unsigned layout = unsigned(band) + (ventana ? 4u : 0u);
      const Rect &rail = bandBoxes[band];
      // Only animate along this rail. Across the panel the accent belongs to a different coordinate space.
      if (band >= 2) {
        rayaPuesta.y = rail.y + anima(clv(224, layout), rayaPuesta.y - rail.y, still, 240.0f * s);
        rayaPuesta.h = anima(clv(225, layout), rayaPuesta.h, still, 240.0f * s);
      } else {
        rayaPuesta.x = rail.x + anima(clv(224, layout), rayaPuesta.x - rail.x, still, 240.0f * s);
        rayaPuesta.w = anima(clv(225, layout), rayaPuesta.w, still, 240.0f * s);
      }
      panelGlow({rayaPuesta.x - 10*s, rayaPuesta.y - 10*s, rayaPuesta.w + 20*s, rayaPuesta.h + 20*s}, 0.22f);
      mask9(rayaPuesta, 0, 1.5f * s, panelLight[0], panelLight[1], panelLight[2], 1.0f);
    }
    /* (3.1) what a drag would do, said where it would happen: the room a tile takes in the row, the edge the row would go to, or that a tab
       leaves the row */
    if (phantomAt.w > 0.0f) {
      mask9(phantomAt, 1, 6.0f * s, accent[0], accent[1], accent[2], 0.16f);
      if (alongColumn) relleno({phantomAt.x + 6.0f * s, phantomAt.y + phantomAt.h * 0.5f - 1.5f * s, phantomAt.w - 12.0f * s, 3.0f * s}, 0.0f, pal_.acento, 1.0f);
      else relleno({phantomAt.x + phantomAt.w * 0.5f - 1.5f * s, phantomAt.y + 6.0f * s, 3.0f * s, phantomAt.h - 12.0f * s}, 0.0f, pal_.acento, 1.0f);
    }
    /* what is in the hand and what letting it go would do are drawn last, over the card (Hud::drawDragGhost): out of the row they travel
       over the content */
    ghost_ = DragGhost{};
    ghost_.s = s;
    if (tabBandDrop) {
      ghost_.edge = bandBoxes[targetBand];
      if (targetBand >= 2) ghost_.says = idioma::tr("Suelta para fijarla aquí");
      else
        ghost_.says = targetBand == 1 ? idioma::tr("Suelta para colocar esta pestaña abajo") : idioma::tr("Suelta para colocar esta pestaña arriba");
    } else if (dropNow == pinnedtabs::Drop::ToTop || dropNow == pinnedtabs::Drop::ToBottom || dropNow == pinnedtabs::Drop::ToLeft || dropNow == pinnedtabs::Drop::ToRight) {
      const float thick = std::max(iconOnly, 60.0f * s);
      ghost_.edge = dropNow == pinnedtabs::Drop::ToTop      ? Rect{izqC, F.y + arribaT * s, anchoC * s, thick}
                    : dropNow == pinnedtabs::Drop::ToBottom ? Rect{izqC, F.y + F.h - 16.0f * s - thick, anchoC * s, thick}
                    : dropNow == pinnedtabs::Drop::ToLeft   ? Rect{izqC, F.y + arribaT * s, thick, F.h - arribaT * s - 16.0f * s}
                                                            : Rect{izqC + anchoC * s - thick, F.y + arribaT * s, thick, F.h - arribaT * s - 16.0f * s};
      ghost_.says = idioma::tr("Suelta para llevar las pestañas a este borde");
    } else if (dropNow == pinnedtabs::Drop::Unpin) {
      ghost_.says = idioma::tr("Suelta para quitarla de las pestañas: vuelve a Ajustes");
    } else if (dropNow == pinnedtabs::Drop::KeepSettings) {
      ghost_.says = idioma::tr("Ajustes siempre está en las pestañas"), ghost_.warn = true;
    } else if (dropNow == pinnedtabs::Drop::Full) {
      ghost_.says = idioma::tr("No caben más pestañas: quita una antes"), ghost_.warn = true;
    } else if (dropNow == pinnedtabs::Drop::Pin) {
      ghost_.says = idioma::tr("Suelta para fijarla aquí");
    }
    /* a category's tile in the hand, or a tab out of its row: a chip with its icon and its name under the pointer */
    if (tileHeld) {
      const int ic = tileHeld->icon;
      ghost_.icon = ic >= 0 && ic < settingssections::kCount ? &settingsIcons_[ic] : ic >= 100 && ic - 100 < panellayout::kTabsThereAre ? iconoPest[ic - 100] : nullptr;
      ghost_.name = tileHeld->rotulo, ghost_.chip = true;
    } else if (heldT >= 0 && heldOut) {
      const int i = vistas[(size_t)heldT];
      ghost_.icon = i < panellayout::kTabsThereAre ? iconoPest[i] : i >= pinnedtabs::kSectionTab && i < pinnedtabs::kSectionTab + settingssections::kCount ? &settingsIcons_[i - pinnedtabs::kSectionTab] : nullptr;
      ghost_.name = nombrePest(i), ghost_.chip = true;
    }
    ghost_.frame = F;
    if (heldT >= 0 && !heldOut) tab(heldT);   /* the one in the hand along its row, on top of the others */

    /* the set tab's card: its name at the top, the rows and the footer; (v1.79) and below it, the options */
    /* (v1.18) on a low or narrow screen (Rodolfo: «considera que pantallas de otros modelos o diseños pueden variar en
       tamaño») the card reached the bottom and covered «Informar de un error», which falls on its left: if it does not fit
       beside it, the card leaves it its line. MEASURED by painting at 1366x768 and 1280x720 */
    /* (3.0.14) no longer: with the interface over it, the button tucks into the bottom edge instead (above) */
    const float sitioError = 0.0f;
    const int nO = st_.dashboardChild ? 0 : (int)st_.teselas.size();
    /* (3.0.56) the options left the row under the card for the title bar: the card takes their height */
    const float optionsH = 0.0f;
    const Rect tarjeta{cardX, cardY, cardW, cardH - sitioError - optionsH};
    const auto drawCard = [&](Rect r) {
      relleno(r, 18.0f * s, pal_.filo, 0.8f);
      relleno({r.x + s, r.y + s, r.w - 2*s, r.h - 2*s}, 17.0f * s, pal_.ventana, 0.98f);
      if (desktopStyle) {
        panelGlow({r.x + s, r.y + s, std::min(550*s, r.w - 2*s), std::min(205*s, r.h - 2*s)}, .115f);
        const float inset = 20 * s;
        if (st_.pestana != panellayout::kDesktopHome && r.w > 2 * inset && r.h > 60 * s)
          relleno({r.x + inset, r.y + 52 * s, r.w - 2 * inset, s}, 0, pal_.filo, .80f);
      } else {
        panelGlow({r.x + s, r.y + s, std::min(500*s, r.w - 2*s), std::min(168*s, r.h - 2*s)}, 0.052f);
      }
    };
    drawCard(tarjeta);

    /* (v1.79) the options, in a row under the card and as wide as it: what was at the sides of the tabs. They are dragged to the order each one
       likes (Rodolfo: «que se puedan arrastrar estaría muy bien»); on a 2D monitor there are four, without the 3D's */
    const std::vector<Rect> chipsBefore = panelTeselas_;   /* (3.0.56) last frame's, to know what the mouse is on */
    panelTeselas_.assign(st_.teselas.size(), fuera);
    panelTeselaFlecha_.assign(st_.teselas.size(), fuera);
    panelMenuAncla_ = fuera;
    /* (3.0.56) the options, in the title bar beside the cross: only their icon, which says whether each is on (in the accent, or amber),
       and with the mouse on one, or the controller's ring, or its menu open, it opens smoothly to show its name and the arrow of its menu,
       pushing the others to the left. Rodolfo: «ponerlos compactables en la barra de título cerca del de cierre; que se vea el icono y el
       texto aparezca con el mouse». Dragged sideways among the others, one goes to another place, as in the old row */
    if (st_.movingTile >= nO) st_.movingTile = -1;
    /* (3.1) right by the cross, the panel in a window or over the whole screen (on the desktop only; over a game or a video it is always
       the whole screen): two halves with their drawing, each one's name opening while the mouse is on the pill. Rodolfo: «regresa el modo
       ventana, que se pueda seleccionar arriba», «sea un pill tal vez», «a un lado del de cierre» */
    float chipsRight = panelCerrar_.x - 10.0f * s;
    panelWinMode_[0] = panelWinMode_[1] = fuera;
    /* (3.1) the title bar's room: the name and one monitor's chip on the left are kept; the buttons on the right hide while they do not fit,
       the least needed first (Rodolfo: «los iconos de arriba no son prioritarios; que al reducir mucho el tamaño de la ventana se oculten, sólo
       el de modo ventana importa»): the pill and the cross always stay */
    const bool narrowBar = ventana && F.w < 900.0f * s;
    const float barLeft = std::max(F.x + 200.0f * s, titleEnd_ + 4.0f * s);
    if (!st_.dashboardChild && st_.windowCan && !st_.pad && !st_.padPointer) {   /* (3.1) not while the controller drives: then it is always the full card */
      const float h = 32.0f * s, y = panelCerrar_.y, half = 34.0f * s;
      fuente_ = hayBarlow_ ? 1 : 0;
      const std::string names[2] = {idioma::tr("Ventana"), idioma::tr("Pantalla completa")};
      const Rect before{winModeBox_.x, winModeBox_.y, winModeBox_.w, winModeBox_.h};
      const bool over = before.w > 0.0f && before.inside(mx_, my_);
      const bool padOn = st_.pad && !st_.padPointer && st_.padHit == (int)HitPanelWindowMode;
      /* (3.1) in a narrow window nothing in the title bar moves: the pill too stays compact, its names as a tooltip (Rodolfo: «que a partir de
         cierto tamaño esos campos no se animen, que sólo sea el pill») */
      const bool still = narrowBar;
      const float open = anima(clv(113), (over || padOn) && !still ? 1.0f : 0.0f, 0.060f);
      if (still && over)
        for (int k = 0; k < 2; k++)
          if (panelWinMode_[k].w > 0.0f && panelWinMode_[k].inside(mx_, my_)) chipHelp = names[k];
      float w[2];
      for (int k = 0; k < 2; k++) w[k] = half + open * (textWidth(names[k], 13.0f * s) + 10.0f * s);
      const Rect box{chipsRight - w[0] - w[1] - 4.0f * s, y, w[0] + w[1] + 4.0f * s, h};
      winModeBox_ = box;
      mask9(box, 1, 0.5f * h, hex(pal_.elevado, 0), hex(pal_.elevado, 1), hex(pal_.elevado, 2), 0.95f);
      const int on = st_.windowLayout() ? 0 : 1;
      float x = box.x + 2.0f * s;
      for (int k = 0; k < 2; k++) {
        const Rect r{x, y + 2.0f * s, w[k], h - 4.0f * s};
        panelWinMode_[k] = r;
        const float lit = anima(clv(114, (uint64_t)k), k == on ? 1.0f : 0.0f, 0.070f), hk = realce(clv(115, (uint64_t)k), r.inside(mx_, my_));
        if (lit > 0.004f) mask9(r, 1, 0.5f * r.h, accent[0], accent[1], accent[2], 0.30f * lit);
        if (hk > 0.004f) mask9(r, 1, 0.5f * r.h, 1.0f, 1.0f, 1.0f, 0.06f * hk);
        /* the drawing: a small window with its bar, or a screen filled to its edges */
        const float cr = mezcla(dim[0], accent[0], lit), cg = mezcla(dim[1], accent[1], lit), cb = mezcla(dim[2], accent[2], lit);
        const float ix = r.x + (half - 18.0f * s) * 0.5f, iy = r.y + (r.h - 14.0f * s) * 0.5f;
        if (k == 0) {
          const Rect o{ix + 2.0f * s, iy + 1.0f * s, 14.0f * s, 12.0f * s};
          for (const Rect &e : {Rect{o.x, o.y, o.w, 1.5f * s}, Rect{o.x, o.y + o.h - 1.5f * s, o.w, 1.5f * s}, Rect{o.x, o.y, 1.5f * s, o.h}, Rect{o.x + o.w - 1.5f * s, o.y, 1.5f * s, o.h}})
            solid(e.x, e.y, e.w, e.h, cr, cg, cb, 1.0f);
          solid(o.x, o.y, o.w, 3.5f * s, cr, cg, cb, 1.0f);
        } else {
          mask9({ix, iy, 18.0f * s, 14.0f * s}, 1, 2.5f * s, cr, cg, cb, 0.90f);
        }
        if (open > 0.01f) textoCabe(names[k], r.x + half - 4.0f * s, r.y + (r.h - 13.0f * s) * 0.5f - 1.0f * s, 13.0f * s, r.w - half, ink[0], ink[1], ink[2], open);
        x += w[k];
      }
      chipsRight = box.x - 8.0f * s;
    } else {
      winModeBox_ = fuera;
    }
    /* (3.1) «Informar de un error», a static icon with its name as a tooltip (it was a tab at the frame's bottom left, in the way of the tab
       column); before the quick buttons, which hide first in a narrow window: only the pill and the cross outlast it. «Portar el 3D de este
       monitor» beside it, with a 3D monitor not supported yet (armed, in the strong colour, asking for the second click) */
    for (int j = 0; j < 2; j++) {
      if (j == 1 && !st_.puerto3d) continue;
      if (chipsRight - 34.0f * s < barLeft) continue;   /* no room */
      const Rect b{chipsRight - 34.0f * s, panelCerrar_.y, 34.0f * s, 32.0f * s};
      const bool padOn = st_.pad && !st_.padPointer && st_.padHit == (int)(j == 0 ? HitPanelError : HitPanelPuerto3D);
      const bool armed = j == 1 && st_.puerto3dArmado;
      const float rh = realce(clv(135, (uint64_t)j), padOn);
      if (rh > 0.004f) mask9(b, 1, 8.0f * s, hex(pal_.control, 0), hex(pal_.control, 1), hex(pal_.control, 2), 0.97f * rh);
      if (armed) mask9({b.x + 4.0f * s, b.y + 4.0f * s, b.w - 8.0f * s, b.h - 8.0f * s}, 0, 7.0f * s, hex(pal_.fuerte, 0), hex(pal_.fuerte, 1), hex(pal_.fuerte, 2), 0.55f);
      const float ir = j == 0 ? hex(0xDEAA7Cu, 0) : accent[0], ig = j == 0 ? hex(0xDEAA7Cu, 1) : accent[1], ib = j == 0 ? hex(0xDEAA7Cu, 2) : accent[2];
      icono({b.x + 8.0f * s, b.y + 7.0f * s, 18.0f * s, 18.0f * s}, j == 0 ? icoBug_ : icoCubo_, ir, ig, ib, 0.70f + 0.30f * std::max(rh, armed ? 1.0f : 0.0f));
      if (b.inside(mx_, my_) || padOn)
        chipHelp = j == 0 ? idioma::tr("Informar de un error") : idioma::tr(armed ? "¿Seguro? Pica otra vez" : "Portar el 3D de este monitor");
      (j == 0 ? panelError_ : panelPuerto_) = b;
      chipsRight = b.x - 4.0f * s;
    }
    /* (3.1) Fondos and Efectos out of the tab row: a chip each at the row's end (placed with the row, above), an outline and the page's
       icon, its name on hovering, so it does not read as one more tab */
    {   /* (3.1) in a row, a thin divider between the tabs and the chips */
      float left = 1e9f;
      for (const Rect &b : titlePages_)
        if (b.w > 0.0f) left = std::min(left, b.x);
      if (left < 1e8f && tabRow_.h < tabRow_.w)
        solid(left - 14.0f * s, tabRow_.y + 0.25f * tabRow_.h, 1.0f, 0.5f * tabRow_.h, 1.0f, 1.0f, 1.0f, 0.14f);
    }
    for (size_t j = 0; j < std::size(titlePages_); j++) {
      const int i = pinnedtabs::kQuickPages[j];
      const Rect b = titlePages_[j];
      if (b.w <= 0.0f) continue;
      const bool grey = (size_t)i < st_.pestanaGris.size() && st_.pestanaGris[(size_t)i];
      const bool padOn = st_.pad && !st_.padPointer && st_.padHit == (int)HitPanelPestana && st_.padSub == i;
      const bool hov = (b.inside(mx_, my_) || padOn) && !grey;
      const int activePage = st_.pestana == 5 && st_.subPage == 1 ? pinnedtabs::kNeuralPage : st_.pestana;
      const float rh = realce(clv(134, (uint64_t)i), padOn), on = activePage == i ? 1.0f : 0.0f;   /* static with the mouse: its tooltip only */
      (void)hov;
      const float hk = realce(clv(136, (uint64_t)i), b.inside(mx_, my_) && !grey);
      mask9(b, 1, 0.5f * b.h, hex(pal_.filo, 0), hex(pal_.filo, 1), hex(pal_.filo, 2), 0.9f);
      mask9({b.x + 1.5f * s, b.y + 1.5f * s, b.w - 3.0f * s, b.h - 3.0f * s}, 1, 0.5f * b.h - 1.5f * s, canalMezcla(pal_.barra, pal_.control, 0, std::max(rh, hk)),
            canalMezcla(pal_.barra, pal_.control, 1, std::max(rh, hk)), canalMezcla(pal_.barra, pal_.control, 2, std::max(rh, hk)), 0.97f);
      if (on > 0.004f) mask9({b.x + 4.0f * s, b.y + 4.0f * s, b.w - 8.0f * s, b.h - 8.0f * s}, 0, 0.5f * b.h - 4.0f * s, accent[0], accent[1], accent[2], 0.22f * on);
      const float is = std::round(b.h * 0.56f);
      icono({b.x + (b.w - is) * 0.5f, b.y + (b.h - is) * 0.5f, is, is}, i == pinnedtabs::kNeuralPage ? settingsIcons_[settingssections::Neural] : i == 6 ? icoFondos_ : icoEfectos_, mezcla(hex(0xC9D0D7u, 0), accent[0], on),
            mezcla(hex(0xC9D0D7u, 1), accent[1], on), mezcla(hex(0xC9D0D7u, 2), accent[2], on), grey ? 0.35f : 0.62f + 0.38f * std::max(rh, on));
      if (b.inside(mx_, my_) || padOn) chipHelp = st_.pestanas[(size_t)i];
    }
    {
      const float chipH = 32.0f * s, chipY = panelCerrar_.y, iconBox = 34.0f * s, gap = 4.0f * s;
      const bool byPad = st_.padOrder.option >= 0 && st_.padOrder.count == nO;
      const int held = byPad ? st_.padOrder.option : st_.movingTile;
      const int falls = byPad ? st_.padOrder.slot : held >= 0 ? tileSlot() : -1;
      /* each one's width (its name opening), then the order (the one in the hand where it would fall), then where each goes from the cross */
      std::vector<float> widths((size_t)nO, iconBox), opens((size_t)nO, 0.0f);
      std::vector<bool> hovs((size_t)nO, false), pads((size_t)nO, false);
      for (int k = 0; k < nO; k++) {
        const Hud::State::Tesela &te = st_.teselas[(size_t)k];
        const bool nueva = te.id == "buscar_actualizacion" && !st_.actualizacion.empty();
        pads[(size_t)k] = st_.pad && !st_.padPointer && st_.padHit == (int)HitPanelTesela && (st_.padSub == k || st_.padSub == 1000 + k);
        fuente_ = hayBarlow_ ? 1 : 0;
        const float wName = textWidth(te.titulo, 13.0f * s) + 12.0f * s, wFlecha = te.menu ? 24.0f * s : 0.0f;
        /* last frame's box says whether the mouse is on it: it opens while the mouse stays on what it shows */
        const Rect before = chipsBefore.size() > (size_t)k ? chipsBefore[(size_t)k] : fuera;
        hovs[(size_t)k] = held < 0 && !te.id.empty() && !te.apagada && before.w > 0.0f && before.inside(mx_, my_);
        /* (3.1) fixed icon buttons with the mouse: nothing moves on hovering, the name is a plain tooltip, the state their colour, and a
           menu opens on a click (Rodolfo: «que los botones de arriba no estén animados, sólo el de modo ventana»). With the controller's ring
           on one, which has no tooltip, it opens with its name as before */
        (void)nueva;
        opens[(size_t)k] = anima(clv(109, clvTexto(te.id)), pads[(size_t)k] && (held != k || byPad) ? 1.0f : 0.0f, 0.060f);
        widths[(size_t)k] = iconBox + wFlecha + opens[(size_t)k] * wName;
      }
      std::vector<int> order;
      for (int k = 0; k < nO; k++)
        if (k != held) order.push_back(k);
      if (held >= 0) order.insert(order.begin() + std::clamp(falls, 0, (int)order.size()), held);
      /* (3.1) as many as fit, those nearest the cross kept */
      float required = 0.0f;
      for (int k : order) required += widths[(size_t)k] + gap;
      while (!order.empty() && held < 0 && required > chipsRight - barLeft + gap) {
        required -= widths[(size_t)order.front()] + gap;
        order.erase(order.begin());
      }
      std::vector<Rect> places((size_t)nO, fuera);
      float right = chipsRight;
      for (size_t j = order.size(); j-- > 0;) {
        const int k = order[j];
        const float x = anima(clv(104, clvTexto(st_.teselas[(size_t)k].id)), right - widths[(size_t)k], held == k ? 0.001f : still, 240.0f * s);
        places[(size_t)k] = {x, chipY, widths[(size_t)k], chipH};
        right -= widths[(size_t)k] + gap;
      }
      chipsLeft_ = right + gap;
      std::vector<int> drawOrder;
      for (int k = nO; k-- > 0;)
        if (k != held && places[(size_t)k].w > 0.0f) drawOrder.push_back(k);   /* (3.1) not those with no room */
      if (held >= 0) drawOrder.push_back(held);   /* the one in the hand, on top, under the mouse */
      for (const int k : drawOrder) {
        const Hud::State::Tesela &te = st_.teselas[(size_t)k];
        const bool esVersion = te.id == "buscar_actualizacion", nueva = esVersion && !st_.actualizacion.empty();
        const bool padOn = pads[(size_t)k], hov = hovs[(size_t)k] || held == k;
        const float wFlecha = te.menu ? 24.0f * s : 0.0f, open = opens[(size_t)k];
        Rect t = places[(size_t)k];
        if (held == k && !byPad) t.x = std::clamp(mx_ - movingGrab_, chipsLeft_, chipsRight - t.w);
        if (held == k) mask9(t, 1, 8.0f * s, accent[0], accent[1], accent[2], 0.35f);
        panelTeselas_[(size_t)k] = places[(size_t)k];
        const float rt = realce(clv(48, clvTexto(te.id)), padOn);   /* (3.1) the mouse: no highlight that fades in, the tooltip says it */
        const float lit = anima(clv(108, clvTexto(te.id)), te.puesta ? 1.0f : 0.0f, 0.060f);   /* (v1.80) on: in the accent */
        const bool ambarT = nueva || (te.id == "shaderhub_rendimiento" && te.puesta);
        if (open > 0.004f || rt > 0.004f || nueva)
          mask9(t, 1, 8.0f * s, canalMezcla(pal_.barra, pal_.control, 0, std::max(open, rt)), canalMezcla(pal_.barra, pal_.control, 1, std::max(open, rt)),
                canalMezcla(pal_.barra, pal_.control, 2, std::max(open, rt)), 0.97f);
        if (lit > 0.004f && !ambarT)   /* on: a soft glow of the accent under its icon */
          mask9({t.x + 4.0f * s, t.y + 4.0f * s, iconBox - 8.0f * s, chipH - 8.0f * s}, 0, 7.0f * s, accent[0], accent[1], accent[2], 0.16f * lit);
        if (esVersion) {
          ha = hov && !st_.menuIdioma;
          anclaActualizar = t;
        }
        const float ir = ambarT ? hex(0xDEAA7Cu, 0) : mezcla(hex(0xC9D0D7u, 0), accent[0], lit), ig = ambarT ? hex(0xDEAA7Cu, 1) : mezcla(hex(0xC9D0D7u, 1), accent[1], lit),
                    ib = ambarT ? hex(0xDEAA7Cu, 2) : mezcla(hex(0xC9D0D7u, 2), accent[2], lit);
        icono({t.x + (iconBox - 18.0f * s) * 0.5f, t.y + 7.0f * s, 18.0f * s, 18.0f * s}, iconoTesela(te.icono), ir, ig, ib,
              ambarT || te.puesta ? 1.0f : 0.62f + 0.38f * std::max(open, rt));
        if (open > 0.01f) {
          const float tx = t.x + iconBox - 4.0f * s, room = t.x + t.w - wFlecha - 6.0f * s - tx;
          if (room > 4.0f * s) textoCabe(te.titulo, tx, t.y + 8.5f * s, 13.0f * s, room, ink[0], ink[1], ink[2], open);
        }
        /* (v1.17) with a menu (the FPS box's): its arrow at the end once open; (3.0.56) it drops down from the title bar */
        if (te.menu) {
          const Rect fl{t.x + t.w - wFlecha, t.y, wFlecha, t.h};
          panelTeselaFlecha_[(size_t)k] = fl;
          const bool hf = fl.inside(mx_, my_) || st_.teselaMenu == k;
          if (hf) relleno({fl.x + 2.0f * s, fl.y + 6.0f * s, fl.w - 6.0f * s, fl.h - 12.0f * s}, 4.0f * s, pal_.controlHov, 1.0f);
          icono({fl.x + (fl.w - 14.0f * s) * 0.5f - 1.0f * s, fl.y + (fl.h - 14.0f * s) * 0.5f, 14.0f * s, 14.0f * s}, icoBajar_,
                ink[0], ink[1], ink[2], hf ? 1.0f : 0.70f);
        }
        if (st_.teselaMenu == k) panelMenuAncla_ = t;
        /* its name and what it is worth, also from the icon alone */
        if ((hov || padOn) && !te.titulo.empty()) chipHelp = te.valor.empty() ? te.titulo : te.titulo + " · " + te.valor;
        if (te.id == "menu_idioma") panelIdioma_ = t;   /* the languages' list hangs from it */
        if (te.apagada) relleno(t, 8.0f * s, pal_.barra, 0.62f);   /* (v1.18) faint: the 3D's things on a screen without 3D */
      }
    }

    // Use the gap between displays and quick actions. Keep the target stationary
    // as the window switch expands and never displace a monitor or shortcut.
    if (showConsole) {
      const float left = barLeft + 16.0f * s;
      float right = std::min(chipsLeft_, chipsRight);
      for (const Rect &button : panelTeselas_)
        if (button.w > 0.0f) right = std::min(right, button.x);
      const float room = right - left - 8.0f * s;
      if (room >= 42.0f * s) {
        const std::string label = idioma::tr("Consola");
        fuente_ = hayBarlow_ ? 2 : 0;
        const float size = 15.0f * s, width = textWidth(label, size) + 56.0f * s;
        const bool named = width <= room;
        const Rect b{left, panelCerrar_.y, named ? width : 42.0f * s, 32.0f * s};
        panelConsole_ = b;
        const bool hover = b.inside(mx_, my_);
        const float lit = realce(clv(226), hover);
        relleno({left - 14.0f * s, b.y + 6.0f * s, s, 20.0f * s}, 0, pal_.filo, 1.0f);
        mask9(b, 1, 11.0f * s, panelLight[0], panelLight[1], panelLight[2], 0.55f + 0.45f * lit);
        relleno({b.x + s, b.y + s, b.w - 2*s, b.h - 2*s}, 10.0f * s, pal_.suave, 1.0f);
        panelGlow(b, 0.14f + 0.30f * lit);
        icono({b.x + (named ? 11.0f : 9.0f) * s, b.y + 4.0f * s, 24.0f * s, 24.0f * s}, icoMando_,
              panelLight[0], panelLight[1], panelLight[2], 1.0f);
        if (named) text(label, b.x + 42.0f * s, b.y + 7.0f * s, size, ink[0], ink[1], ink[2], 1.0f);
        else if (hover) chipHelp = label;
        fuente_ = hayBarlow_ ? 1 : 0;
      }
    }
    /* (v1.79) the edges the interface is widened and narrowed by, just outside the card: a short line that lights up as the mouse comes near */
    panelGrip_[0] = panelGrip_[1] = fuera;
    if (!st_.dashboardChild && !ventana && (halves ? panellayout::widestHalves(canvasW_) > 2.0f * panellayout::kHalfLeast + panellayout::kHalfGap + 1.0f : panellayout::widest(canvasW_) > panellayout::kNarrowest + 1.0f))
      for (int g = 0; g < 2; g++) {
        const float edge = g == 0 ? leftAll : leftAll + total * s;
        panelGrip_[g] = {g == 0 ? edge - 8.0f * s : edge - 2.0f * s, tarjeta.y, 10.0f * s, tarjeta.h};
        const bool mine = st_.resizingWidth && st_.resizingSide == g, hg = (mine || (!st_.resizingWidth && panelGrip_[g].inside(mx_, my_)));
        const bool close = hg || (my_ >= tarjeta.y && my_ <= tarjeta.y + tarjeta.h && std::fabs(mx_ - edge) < 26.0f * s);
        const float rn = realce(clv(105, (uint64_t)g), close), rg = realce(clv(106, (uint64_t)g), hg);
        const float tall = (44.0f + 40.0f * rn + 60.0f * rg) * s, w = 3.0f * s;
        // A second vertical mark by the alphabet looks like a scrollbar.
        // Keep the full resize target and reveal its grip only during a drag in Games.
        if (st_.pestana != 1 || mine)
          mask9({g == 0 ? edge - 6.0f * s : edge + 3.0f * s, tarjeta.y + (tarjeta.h - tall) * 0.5f, w, tall}, 0, 1.5f * s, mezcla(ink[0], accent[0], rg), mezcla(ink[1], accent[1], rg),
                mezcla(ink[2], accent[2], rg), 0.20f + 0.25f * rn + 0.50f * rg);
        if (hg && !mine) gripHelp = true;
      }
    fuente_ = hayBarlow_ ? 2 : 0;
    /* (v1.77) opened from a cover of Juegos (its gear or its effects): the way back, before the title and in the accent. Rodolfo: «que haya un boton
       de back algo obvio cuando una perdona lo presione y quiera volver a sus juegos» */
    float titleX = tarjeta.x + 18.0f * s;
    /* (1.98) the stores' icons next to Juegos' title: each one shows its games alone, and the same one again all of them, mixed (Rodolfo:
       «con el icono de cada una junto al texto de juegos dentro de la pestaña», «la vista general no debe tener tiendas separadas») */
    panelStores_.clear();
    panelStoreSync_ = {};
    // Keep store slots stable. The final slot clears the filter and is drawn first.
    auto drawStores = [&](float x, float y, float right) {
      if (right <= x) return;
      if (!st_.storeSyncLabel.empty() && right-x >= 62*s) {
        const int originalFont = fuente_;
        fuente_ = hayBarlow_ ? 2 : 0;
        const float room = right-x, h = 30*s;
        const float width = textWidth(st_.storeSyncLabel,14*s)+45*s;
        const bool full = width+float(st_.stores.size()+1)*33*s+10*s < room;
        const float w = full ? width : h;
        const Rect button{right-w,y,w,h};
        panelStoreSync_ = button;
        const bool hover = button.inside(mx_,my_) && !st_.menuIdioma;
        const float alpha = st_.storeSyncBusy ? .53f : 1.f;
        mask9(button,1,10*s,panelLight[0],panelLight[1],panelLight[2],hover ? .9f : .46f);
        mask9(button,0,10*s,panelLight[0],panelLight[1],panelLight[2],hover ? .19f : .08f);
        icono({button.x+(full ? 10.f : 7.f)*s,y+7*s,16*s,16*s},icoSync_,panelLight[0],panelLight[1],panelLight[2],alpha);
        if (full) text(st_.storeSyncLabel,button.x+32*s,y+6.5f*s,14*s,ink[0],ink[1],ink[2],alpha);
        right = button.x-10*s;
        fuente_ = hayBarlow_ ? 1 : 0;
        const auto &note = st_.storeSyncNote;
        const float nw = textWidth(note,13*s);
        if (!note.empty() && right-x > nw+float(st_.stores.size()+1)*121*s+12*s) {
          text(note,right-nw,y+8*s,13*s,dim[0],dim[1],dim[2],.97f);
          right -= nw+12*s;
        }
        if (hover) chipHelp = st_.storeSyncLabel + " · " + idioma::tr("Automática cada 6 h") + (note.empty() ? "" : " · "+note);
        fuente_ = originalFont;
      }
      if (st_.stores.empty() || right <= x) return;
      State::Store all;
      all.name = idioma::tr("Todas");
      const float span = right - x, count = float(st_.stores.size()+1);
      const float gap = std::min(7.0f * s, span / (count * 8.0f));
      const float box = std::min(32.0f * s, (span - (count - 1) * gap) / count);
      const float size = 14.0f * s;
      const int savedFont = fuente_;
      fuente_ = hayBarlow_ ? 2 : 0;
      float required = box + textWidth(all.name, size);
      for (const auto &store : st_.stores)
        required += gap + box + textWidth(store.name, size) + 20.0f * s;
      const bool labels = required <= span;
      int hovered = -1;
      panelStores_.resize(st_.stores.size()+1);
      for (int index = -1; index < int(st_.stores.size()); ++index) {
        const size_t k = index < 0 ? st_.stores.size() : size_t(index);
        const auto &store = index < 0 ? all : st_.stores[k];
        const bool icon = store.icon && store.iconW > 0 && store.iconH > 0;
        const float w = labels ? box + textWidth(store.name, size) + (icon ? 20.f : -6.f) * s : box;
        const Rect button{x, y + (30.0f * s - box) * .5f, w, box};
        panelStores_[k] = button;
        const bool selected = st_.storeView == index;
        const bool hover = button.inside(mx_, my_) && !st_.menuIdioma;
        if (hover) hovered = int(k);
        const float focus = realce(clv(150, k), hover);
        const float active = anima(clv(151, k), selected ? 1.0f : 0.0f, .060f);
        const float lit = std::max(focus, active);
        const float radius = std::min(11.0f * s, box * .4f);
        mask9(button, 1, radius, panelLight[0], panelLight[1], panelLight[2], .22f + .68f * lit);
        const float edge = std::min(s, box * .1f);
        relleno({button.x + edge, button.y + edge, w - 2*edge, box - 2*edge}, radius - edge, pal_.suave, 1.0f);
        if (selected) mask9(button, 0, radius, panelLight[0], panelLight[1], panelLight[2], .19f);
        panelGlow(button, .06f + .3f * lit);
        if (icon) {
          const float pad = box * .16f;
          ImagenCpu im{Rect{x + pad + (labels ? 3.0f * s : 0.0f), button.y + pad, box - 2*pad, box - 2*pad},
                       Rect{0,0,1e6f,1e6f}, store.icon->data(), store.iconW, store.iconH, 0.0f, v_.size(), alfaGlobal_, false};
          imagenes_.push_back(im);
        }
        if (labels || (!icon && !store.name.empty())) {
          const auto name = labels ? store.name : index < 0 ? std::string("*") : store.name.substr(0, 1);
          const float tx = x + (w + (labels && icon ? box - 5.f * s : 0.f)) * .5f;
          const float font = std::min(size, box * .6f);
          text(name, tx, button.y + (box - font) * .5f - s, font, ink[0], ink[1], ink[2], .85f + .15f * lit, true);
        }
        if (active > .004f)
          mask9({x + w * .28f, button.y + box - 2.f * s, w * .44f, 2.f * s}, 0, s, panelLight[0], panelLight[1], panelLight[2], active);
        x += w + gap;
      }
      if (hovered == int(st_.stores.size()) && !labels) chipHelp = all.name;
      const int named = hovered >= 0 ? hovered : st_.storeView;
      if (named >= 0 && named < int(st_.stores.size())) {
        const auto &store = st_.stores[size_t(named)];
        const auto label = store.name + " · " + idioma::tr("Instalados") + " " + std::to_string(store.games);
        fuente_ = hayBarlow_ ? 1 : 0;
        if (x + textWidth(label, 13*s) + 4*s <= right)
          text(label, x + 4*s, y + 8*s, 13*s, dim[0], dim[1], dim[2], .95f);
        else if (hovered >= 0) chipHelp = label;
      }
      fuente_ = savedFont;
    };
    /* (3.1.2) a page its chip opened (Fondos, Efectos) carries its head on the tab row's edge, the way back at the chips' end (chip_page.h):
       with the row at the bottom, the head along the card's bottom, under the footer. Every other page and tab: on top, as before */
    const pinnedtabs::Side pageSide = isPage(st_.pestana) ? (pinnedtabs::Side)pageDock() : pinnedtabs::Side::Left;
    const bool pageFromChip = isPage(st_.pestana) && st_.chipPage == st_.pestana;
    const bool homeContent = st_.pestana == panellayout::kDesktopHome && !st_.depuracion && !st_.hdrTest;
    const chippage::Bands cardBands = chippage::bands(pageSide, pageFromChip, {tarjeta.x, tarjeta.y, tarjeta.w, tarjeta.h}, (homeContent ? 6.0f : 52.0f) * s, 44.0f, 6.0f * s, 10.0f * s);
    const float headY = cardBands.head.y;
    bool backAtRightHere = false;
    if (const std::string back = backLabel(); !back.empty()) {   /* (2.2) and a page's (Efectos, Fondos) in the panel in a window */
      const float tamB = 15.0f * s, wT = textWidth(back, tamB);
      /* (3.2.4) the way back on the tab column's side (chip_page.h cardBackSide); a page its chip opened keeps its dock's */
      const pinnedtabs::Side backSide = pageFromChip ? pageSide : chippage::cardBackSide(st_.tabsSide, halves);
      const bool fwd = chippage::backArrowForward(backSide);
      const chippage::Box bb = chippage::backButton(backSide, cardBands.head, 44.0f * s + wT + 16.0f * s, 34.0f * s, 14.0f * s, 10.0f * s);
      panelBack_ = {bb.x, bb.y, bb.w, bb.h};
      if (chippage::headBelow(pageSide, pageFromChip)) solid(cardBands.head.x + 20.0f, headY + 1.0f, cardBands.head.w - 40.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.08f);
      const float rb = realce(clv(73), panelBack_.inside(mx_, my_) && !st_.menuIdioma);
      if (desktopControls) desktopField(panelBack_, 10 * s, rb);
      else mask9(panelBack_, 0, R(17.0f * s), accent[0], accent[1], accent[2], 0.86f + 0.14f * rb);
      drawBackContent(fwd, s, back, desktopControls ? ink : tinta);
      backAtRightHere = chippage::backAtRight(backSide);
      if (!backAtRightHere) titleX = panelBack_.x + panelBack_.w + 16.0f * s;
    }
    /* (2.2) the buttons that open Efectos and Fondos, at the right of the title of the tab they belong to: the page's icon, its name and an
       arrow; in grey where it has nothing to do (Efectos on the desktop, as its tab was) */
    auto drawPages = [&](int tab, float right, float y) {
      for (size_t k = 0; k < st_.pageButtons.size() && k < panelPages_.size(); k++) {
        const State::PageButton &b = st_.pageButtons[k];
        const std::string name = b.tab == tab && (size_t)b.page < st_.pestanas.size() ? st_.pestanas[(size_t)b.page] : std::string();
        if (name.empty()) continue;
        const bool grey = (size_t)b.page < st_.pestanaGris.size() && st_.pestanaGris[(size_t)b.page];
        fuente_ = hayBarlow_ ? 1 : 0;
        const float tam = 15.0f * s, w = 42.0f * s + textWidth(name, tam) + 30.0f * s;
        const Rect r{right - w, y, w, 34.0f * s};
        panelPages_[k] = r;
        right = r.x - 8.0f * s;
        const float rh = realce(clv(120, (uint64_t)k), r.inside(mx_, my_) && !st_.menuIdioma && !grey);
        const uint32_t fill = rh > 0.5f ? pal_.controlHov : pal_.control;
        mask9(r, 0, R(17.0f * s), hex(fill, 0), hex(fill, 1), hex(fill, 2), grey ? 0.55f : 1.0f);
        const float *ic = grey ? dim : accent;
        icono({r.x + 14.0f * s, r.y + 8.0f * s, 18.0f * s, 18.0f * s}, b.page == 6 ? icoFondos_ : icoEfectos_, ic[0], ic[1], ic[2], grey ? 0.6f : 1.0f);
        const float *tx = grey ? dim : ink;
        text(name, r.x + 40.0f * s, r.y + 8.0f * s, tam, tx[0], tx[1], tx[2], grey ? 0.7f : 1.0f);
        text(idioma::tr("›"), r.x + r.w - 20.0f * s, r.y + 7.0f * s, 16.0f * s, tx[0], tx[1], tx[2], grey ? 0.5f : 0.8f);
      }
    };
    /* (3.0.30) a section of Ajustes: its icon and its name for a title. (3.0.56) Ajustes is one list: the title is the section in sight, which
       the index outside the list's edge marks too (the strip of letters) */
    // A category is a page: its icon, name, state and notices are the title.
    const bool sectionTitle = categoryPage;
    const bool settingsPage = st_.pestana == 3 && !sectionTitle && settingsIndex();
    const int hereK = settingsPage ? std::max(0, std::min((int)letters_.size() - 1, settingsindex::here(settingsAt_))) : -1;
    if (settingsPage || sectionTitle) {
      const int icon = sectionTitle ? st_.items.front().icon : letters_[(size_t)hereK].icon;
      if (icon >= 0 && icon < 16) {
        icono({titleX, tarjeta.y + 13.0f * s, 24.0f * s, 24.0f * s}, settingsIcons_[icon], accent[0], accent[1], accent[2], 1.0f);
        titleX += 34.0f * s;
      }
    }
    fuente_ = hayBarlow_ ? 2 : 0;
    /* (3.1) Ajustes' tiles are its «Categorías», as its way back says */
    const int editor = st_.dashboardChild && st_.pestana == 3 && !st_.reportPage ? settingssections::byKey(st_.settingsSection) : -1;
    const std::string cardTitle = sectionTitle ? st_.items.front().rotulo : editor >= 0 ? idioma::tr(editor == settingssections::Display && st_.sin3D ? "Pantalla" : settingssections::info(editor).name)
        : settingsPage ? letters_[(size_t)hereK].name
        : settingsHome ? std::string(idioma::tr("Categorías")) : nombrePest(st_.pestana);
    /* (3.1) with the tab column beside the card, the tab already says the page's name: the card does not repeat it (Ajustes' «Categorías»
       and a section's name stay, they say more than the tab) */
    const bool titleRepeatsTab = tabsColumn && !settingsPage && !sectionTitle && cardTitle == nombrePest(st_.pestana);
    if (!homeContent && !titleRepeatsTab) text(cardTitle, titleX, headY + 15.0f * s, 20.0f * s, 1.0f, 1.0f, 1.0f, 1.0f);
    if (st_.pestana == 2 && !st_.steamCheckLabel.empty()) {
      const float x = titleX + (titleRepeatsTab ? 0.0f : textWidth(cardTitle, 20.0f * s) + 14.0f * s);
      const float right = (backAtRightHere ? panelBack_.x : tarjeta.x + tarjeta.w) - 14.0f * s;
      fuente_ = hayBarlow_ ? 1 : 0;
      if (right - x > 60.0f * s)
        textoCabe(st_.steamCheckLabel, x, headY + 18.0f * s, 14.0f * s,
                  right - x, dim[0], dim[1], dim[2], 1.0f);
    }
    if (sectionTitle) {
      const ItemPanel &head = st_.items.front();
      const float cy = tarjeta.y + 25.0f * s;
      float right = backAtRightHere && panelBack_.w > 0.0f ? panelBack_.x - 14.0f * s : tarjeta.x + tarjeta.w - 14.0f * s;
      const float nameEnd = titleX + textWidth(cardTitle, 20.0f * s) + 14.0f * s;
      float x = nameEnd;
      const float warn[3] = {0.96f, 0.71f, 0.30f}, danger[3] = {0.93f, 0.40f, 0.36f};
      const bool notice = !head.pastilla.empty();
      const float *tone = notice ? head.peligro ? danger : warn : dim;
      if (notice && x + 22.0f * s < right) {
        const float w = std::max(22.0f * s, textWidth(head.pastilla, 12.5f * s) + 12.0f * s);
        mask9({x, cy - 11.0f * s, w, 22.0f * s}, 0, 11.0f * s, tone[0], tone[1], tone[2], 1.0f);
        text(head.pastilla, x + w * 0.5f, cy - 7.0f * s, 12.5f * s, 0.07f, 0.08f, 0.10f, 1.0f, true);
        x += w + 10.0f * s;
      }
      fuente_ = hayBarlow_ ? 1 : 0;
      if (!head.nota.empty() && right - x > 60.0f * s)
        textoCabe(head.nota, x, cy - 7.0f * s, 14.0f * s, right - x, tone[0], tone[1], tone[2], 1.0f);
    }
    if (st_.pestana == 1 && !halves && (!st_.stores.empty() || !st_.storeSyncLabel.empty()))
      drawStores(titleRepeatsTab ? titleX : titleX + textWidth(nombrePest(1), 20.0f * s) + 18.0f * s, tarjeta.y + 11.0f * s,
                 (backAtRightHere && panelBack_.w > 0 ? panelBack_.x : tarjeta.x + tarjeta.w) - 18.0f * s);
    if (settingsPage) {
      /* (3.0.40) with the controller, each bumper says where it goes: «LB · Fluidez (FG)», «Offload · RB» */
      const int count = (int)letters_.size();
      float x = backAtRightHere && panelBack_.w > 0.0f ? panelBack_.x - 10.0f * s : tarjeta.x + tarjeta.w - 14.0f * s;   /* (3.2.4) left of the way back */
      const float y = tarjeta.y + 10.0f * s;
      auto bumper = [&](const std::string &word, int dir) {
        const std::string &to = count > 1 ? letters_[(size_t)((hereK + dir + count) % count)].name : std::string();
        fuente_ = hayBarlow_ ? 1 : 0;
        const std::string label = to.empty() ? std::string(word) : dir > 0 ? to + " · " + word : std::string(word) + " · " + to;
        const float w = textWidth(label, 12.0f * s) + 16.0f * s;
        x -= w;
        mask9({x, y + 6.0f * s, w, 22.0f * s}, 0, R(6.0f * s), 1.0f, 1.0f, 1.0f, 0.08f);
        text(label, x + w * 0.5f, y + 10.0f * s, 12.0f * s, dim[0], dim[1], dim[2], 0.95f, true);
        x -= 8.0f * s;
      };
      if (!st_.dashboardChild && (st_.pad || st_.padTabShown)) bumper(padGuideButton(pad::RB), 1), bumper(padGuideButton(pad::LB), -1);
      fuente_ = hayBarlow_ ? 1 : 0;
    }
    /* (3.1) no Efectos / Fondos button beside a page's title any more (3D, Juegos, Ajustes): they were the tabs again. They are tabs, or
       chips at the end of the tab row (Rodolfo: «tal vez podrías poner los botones de Fondos y Efectos ahí a la derecha») */
    (void)drawPages;
    panelDebugView_ = fuera;   /* (3.1) «Vista de depuración» is the first row of «Pantalla y 3D», where the 3D page's went */
    fuente_ = hayBarlow_ ? 1 : 0;
    panelCuerpo_ = {cardBands.body.x, cardBands.body.y, cardBands.body.w, cardBands.body.h};
    /* (3.1) the strip of letters (Juegos) and Ajustes' index go INSIDE the card, in a narrow gutter at the list's edge, and the list
       narrows for it (Rodolfo: «la sección del scrollbar debe tener un sombreado, o ir en la misma ventana»): before, they hung past the
       card's edge, over whatever was behind it and, in the window, outside it. On the right; on the left with the tab column on the right */
    /* (3.1) In Juegos and in Ajustes' list the gutter goes on, as the strip always did, to the side the pointer comes near (stripSide;
       Rodolfo: «que la barra de scroll siga moviéndose a ambos lados en los juegos», «y en ajustes también»), still inside the card, and the
       list (the covers, the rows) moves over so it never covers them. It does not travel across the list (Rodolfo): it fades out, a little
       narrower, on the side it leaves (~150 ms) and fades in on the other; what moves along it (the letter in sight, the wave) is as before */
    gutter_ = {-10.0f, -10.0f, 0.0f, 0.0f};
    gutterFade_ = 1.0f;
    const bool fullPage = categoryPage || (desktopControls && st_.pestana == 2);   // nothing hangs at the side of its rows
    if (!halves) {
      const float gw = 44.0f;
      const bool hops = st_.pestana == 1 || settingsPage;
      if (!hops) gutterLeft_ = tabSide == pinnedtabs::Side::Right;
      else if (!animar_) gutterLeft_ = stripLeft_;
      const bool leaving = hops && gutterLeft_ != stripLeft_;
      gutterFade_ = hops ? anima(clv(213), leaving ? 0.0f : 1.0f, 0.040f) : 1.0f;
      if (leaving && gutterFade_ <= 0.02f) gutterLeft_ = stripLeft_;   /* gone from the old side: it comes in on the new one */
      const float toRight = gutterLeft_ ? 0.0f : 1.0f, narrow = 0.88f + 0.12f * gutterFade_;
      gutter_ = {panelCuerpo_.x + toRight * (panelCuerpo_.w - gw) + (gutterLeft_ ? 0.0f : (1.0f - narrow) * gw), panelCuerpo_.y, gw * narrow, panelCuerpo_.h};
      // The alphabet can follow the mouse without sliding the game grid and its hit boxes under it.
      const bool games = st_.pestana == 1;
      // The categories have no index. Keep the footer button's anchor without reserving a blank strip.
      // Symmetric gutters keep the grid fixed as the index changes sides.
      if (st_.unifiedGames || (!settingsHome && !homeContent && !fullPage)) {
        panelCuerpo_.w -= (games ? 2.0f : 1.0f) * (gw + 6.0f);
        panelCuerpo_.x += (games ? 1.0f : 1.0f - toRight) * (gw + 6.0f);
      }
    }
    pieCaja = {cardBands.foot.x, cardBands.foot.y, cardBands.foot.w, cardBands.foot.h};
    if (halves) {   /* (v1.89) Juegos, as tall as the tabs, the card and the options together */
      const float gTop = std::min(arriba, tarjeta.y), gBottom = std::max(tarjeta.y + tarjeta.h + optionsH, arriba + panellayout::kTabs * s);   /* (3.1) tabs above or below */
      const Rect g{st_.gamesRight ? leftAll + otherHalf : leftAll, gTop, anchoC * s, gBottom - gTop};
      gamesHalf_.card = g;
      drawCard(g);
      icono({g.x + 18.0f * s, g.y + 14.0f * s, 24.0f * s, 24.0f * s}, icoMando_, accent[0], accent[1], accent[2], 1.0f);
      fuente_ = hayBarlow_ ? 2 : 0;
      text(nombrePest(1), g.x + 54.0f * s, g.y + 15.0f * s, 20.0f * s, 1.0f, 1.0f, 1.0f, 1.0f);
      if (!st_.stores.empty()) drawStores(g.x + 54.0f * s + textWidth(nombrePest(1), 20.0f * s) + 18.0f * s, g.y + 11.0f * s, g.x + g.w - 18.0f * s);   /* (1.98) */
      fuente_ = hayBarlow_ ? 1 : 0;
      gamesHalf_.body = {g.x + 6.0f * s, g.y + 52.0f * s, g.w - 12.0f * s, g.h - 52.0f * s - 44.0f};
      gamesHalf_.foot = {g.x, g.y + g.h - 44.0f, g.w, 44.0f};
    }
    }   /* (v1.16) end of what does not come out with the debug view */
  } else {
    mask9(panelCaja_, 1, 22.0f, 0.42f, 0.43f, 0.50f, 0.80f);                                   /* the edge */
    mask9({px + 1.0f, py + 1.0f, pw - 2.0f, ph - 2.0f}, 1, 21.0f, 0.0f, 0.0f, 0.0f, 0.82f);   /* slightly transparent black (26 Nov; before, grey) */

    /* header: the pin, the name, pill-shaped tabs and the cross */
    panelFijar_ = {px + 18.0f, py + 22.0f, 28.0f, 28.0f};
    hfij = panelFijar_.inside(mx_, my_) && !st_.menuIdioma;
    if (st_.fijado) mask9(panelFijar_, 0, 14.0f, accent[0], accent[1], accent[2], 0.95f);
    else if (hfij) mask9(panelFijar_, 0, 14.0f, 1.0f, 1.0f, 1.0f, 0.12f);
    icono({panelFijar_.x + 5.0f, panelFijar_.y + 5.0f, 18.0f, 18.0f}, icoPin_, ink[0], ink[1], ink[2],
          st_.fijado ? 1.0f : (hfij ? 0.95f : 0.55f));
    /* the logo and the name are the first tab (experimental branch; Rodolfo: «la primer pestaña que parta del mismo logo
       del programa»): the white tile with the icon's blue dots and the current product name; set, in a pill of the accent like the other
       tabs */
    {
      const std::string productName = st_.productName();
      const float wLogo = 8.0f + 22.0f + 9.0f + textWidth(productName, 17.0f) + 14.0f;
      panelLogo_ = {px + 50.0f, py + 20.0f, wLogo, 32.0f};
      const bool puesta = st_.pestana == 0, hov = panelLogo_.inside(mx_, my_) && !st_.menuIdioma;
      if (puesta) mask9(panelLogo_, 0, 16.0f, accent[0], accent[1], accent[2], 0.95f);
      else if (hov) mask9(panelLogo_, 0, 16.0f, 1.0f, 1.0f, 1.0f, 0.10f);
      const Rect baldosa{panelLogo_.x + 8.0f, panelLogo_.y + 5.0f, 22.0f, 22.0f};
      logoMarca(baldosa);
      text(productName, baldosa.x + baldosa.w + 9.0f, panelLogo_.y + 6.0f, 17.0f, puesta ? tinta[0] : ink[0], puesta ? tinta[1] : ink[1],
           puesta ? tinta[2] : ink[2], puesta || hov ? 1.0f : 0.90f);
    }
    /* (v1.12) the Neural | Rendimiento switch is no longer in the header: it lives in the video's pill, where it is changed
       live («tambien quita ya esta, la vieja pastilla», Rodolfo) */
    panelModo_ = {-10.0f, -10.0f, 0.0f, 0.0f};
    /* the tabs, in a second row and centred (experimental branch) */
    panelPestanas_.clear();
    float tamPest = 14.0f;
    float tx = px;
    {
      float total = 0.0f;
      for (size_t i = 0; i < st_.pestanas.size(); i++)
        if (!st_.pestanas[i].empty() && !isPage((int)i)) total += textWidth(st_.pestanas[i], tamPest) + 32.0f + 8.0f;
      total = std::max(0.0f, total - 8.0f);
      tx = px + std::max(20.0f, (pw - total) * 0.5f);
    }
    for (size_t i = 0; i < st_.pestanas.size(); i++) {
      /* a tab without a name is not shown (Juegos over a video or a game in 3D); its box stays out of view so that the
         others keep their number */
      if (st_.pestanas[i].empty() || isPage((int)i)) {   /* (2.2) nor Efectos and Fondos, which are pages */
        panelPestanas_.push_back({-10.0f, -10.0f, 0.0f, 0.0f});
        continue;
      }
      const float w = textWidth(st_.pestanas[i], tamPest) + 32.0f;
      const Rect t{tx, py + 62.0f, w, 32.0f};
      panelPestanas_.push_back(t);
      const bool grisP = (i < st_.pestanaGris.size() && st_.pestanaGris[i]) || (st_.sin3D && i == 0);   /* (v1.16) in grey: faint and without highlighting */
      const bool puesta = (int)i == st_.pestana, hov = t.inside(mx_, my_) && !grisP;
      if (puesta) mask9(t, 0, 16.0f, accent[0], accent[1], accent[2], 0.95f);
      else if (hov) mask9(t, 0, 16.0f, 1.0f, 1.0f, 1.0f, 0.10f);
      text(st_.pestanas[i], t.x + t.w * 0.5f, t.y + 7.0f + (14.0f - tamPest) * 0.5f, tamPest, puesta ? tinta[0] : ink[0],
           puesta ? tinta[1] : ink[1], puesta ? tinta[2] : ink[2], grisP ? 0.30f : (puesta || hov ? 1.0f : 0.72f),
           true);
      tx += w + 8.0f;
    }
    panelCerrar_ = {px + pw - 20.0f - 32.0f, py + 20.0f, 32.0f, 32.0f};
    const bool hc = panelCerrar_.inside(mx_, my_);
    if (hc) mask9(panelCerrar_, 0, 16.0f, 1.0f, 1.0f, 1.0f, 0.14f);
    icono({panelCerrar_.x + 6.0f, panelCerrar_.y + 6.0f, 20.0f, 20.0f}, icoCerrar_, ink[0], ink[1], ink[2],
          hc ? 1.0f : 0.78f);
    /* next to the cross, the update button (v0.95): a yellow circle with the arrow if there is a new version on GitHub; the
       green arrow if it is up to date; grey if it has not been looked at. On hovering it, a label says so (it is painted at
       the end, on top of the rows). */
    panelActualizar_ = {panelCerrar_.x - 40.0f, py + 20.0f, 32.0f, 32.0f};
    ha = panelActualizar_.inside(mx_, my_);
    if (!st_.actualizacion.empty()) {
      mask9(panelActualizar_, 0, 16.0f, 0.98f, 0.76f, 0.18f, ha ? 1.0f : 0.92f);
      icono({panelActualizar_.x + 7.0f, panelActualizar_.y + 7.0f, 18.0f, 18.0f}, icoFlecha_, 0.16f, 0.12f, 0.04f, 1.0f);
      rotuloActualizar = idioma::trf("Hay una actualización pendiente: {} {}. Pica para instalarla.", {st_.productName(), st_.actualizacion});
    } else {
      if (ha) mask9(panelActualizar_, 0, 16.0f, 1.0f, 1.0f, 1.0f, 0.14f);
      if (st_.alDia) {
        icono({panelActualizar_.x + 7.0f, panelActualizar_.y + 7.0f, 18.0f, 18.0f}, icoFlecha_, 0.36f, 0.86f, 0.46f, ha ? 1.0f : 0.9f);
        rotuloActualizar = idioma::trf("{} está al día. Pica para volver a comprobarlo.", {st_.productName()});
      } else {
        icono({panelActualizar_.x + 7.0f, panelActualizar_.y + 7.0f, 18.0f, 18.0f}, icoFlecha_, ink[0], ink[1], ink[2], ha ? 0.8f : 0.4f);
        rotuloActualizar = idioma::tr("Aún no se ha buscado ninguna actualización. Pica para buscarla.");
      }
    }
    /* the language button (v1.07) is no longer in the header (experimental branch; Rodolfo: «quita el pill
       del idioma, basta con tenerlo en otros»): the language is chosen in Programa → Otros */
    panelIdioma_ = {-10.0f, -10.0f, 0.0f, 0.0f};
    solid(px + 20.0f, py + 106.0f, pw - 40.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.08f);   /* below the two rows */

    /* the body: the rows, clipped against their box and scrolled by what the wheel says */
    panelCuerpo_ = {px + 12.0f, py + 114.0f, pw - 24.0f, ph - 114.0f - 44.0f};
  }
  if (!gamesHalf_.on) gamesHalf_.card = gamesHalf_.body = gamesHalf_.foot = {-10.0f, -10.0f, 0.0f, 0.0f};
  /* the help of what is under the mouse (it is painted at the end, on top of everything) */
  std::string ayudaRaton;
  float helpX0 = 0.0f, helpX1 = 0.0f;   /* (v1.75) the column the help goes beside of, if there is one */
  Rect despCaja{-10.0f, -10.0f, 0.0f, 0.0f};   /* (v1.16) the open drop-down's box, to hang its list from it */
  for (int pane = 0; pane < (gamesHalf_.on ? 2 : 1); pane++) {   /* (v1.89) the list in sight and, on a wide screen, that of Juegos */
  if (pane == 1) swapHalves();
  const float izq0 = panelCuerpo_.x + 16.0f, der0 = panelCuerpo_.x + panelCuerpo_.w - 22.0f;
  /* (v1.15) the box of a Linea: what it measures in width (to split it the same way when measuring it and when painting
     it) */
  auto anchoLinea = [&](const ItemPanel &it) {
    const float wb = it.nota.empty() ? 0.0f : textWidth(it.nota, 12.5f) + 28.0f + 12.0f;
    return std::max(80.0f, (der0 - wb) - izq0);   /* the Linea ones always go at full width */
  };
  /* (2.6.17) a list of videos shows the chosen one's thumbnail in its box */
  auto chosenVideo = [](const ItemPanel &it) -> const std::string & {
    static const std::string none;
    return it.elegido >= 0 && (size_t)it.elegido < it.previewFiles.size() ? it.previewFiles[(size_t)it.elegido] : none;
  };
  // Preserve row IDs, shortcuts and the section index. Only the passive
  // label immediately repeating its own heading can give up its height.
  const auto rowHeight = [&](size_t index) {
    const auto &it = st_.items[index];
    if (categoryPage && index == 0) return 10.f;   // its text is the card's title; only the gap under it stays
    if (desktopControls && it.tipo == ItemPanel::Seccion && it.icon < 0 && !it.plegable &&
        !it.nested && it.nota.empty() && index > 0) {
      const auto &previous = st_.items[index - 1];
      if (previous.tipo == ItemPanel::Seccion && previous.icon >= 0 && !previous.letter.empty()) {
        const auto label = it.talCual ? it.rotulo : enFrase(it.rotulo);
        if (previous.rotulo == label ||
            (previous.icon == settingssections::Smoothness && previous.rotulo == label + " (FG)")) return 0.0f;
      }
    }
    switch (it.tipo) {
      case ItemPanel::Linea: {
        const std::string &t = it.valorTexto.empty() ? it.rotulo : it.valorTexto;
        const size_t n = std::max<size_t>(1, renglones(t, 13.0f, anchoLinea(it) - 20.0f).size());
        return 22.0f + 19.0f * (float)n;
      }
      case ItemPanel::Texto: return 48.0f;
      case ItemPanel::Seccion: return it.icon >= 0 && !it.letter.empty() ? 64.0f : 38.0f;   /* (3.0.56) a section's heading in Ajustes */
      case ItemPanel::Opciones: return it.tabs ? (!it.badges.empty() ? 46.0f : 54.0f) : choiceLine(it).empty() ? 54.0f : 70.0f;   /* (3.0.44) its line */
      case ItemPanel::Desplegable: return chosenVideo(it).empty() ? 46.0f : 62.0f;   /* (2.6.17) with the chosen video's thumbnail */
      case ItemPanel::Fila: return 42.0f;
      case ItemPanel::Juego: return 56.0f;
      case ItemPanel::Nota: return 32.0f;
      case ItemPanel::GamepadTest: return 184.0f;
      case ItemPanel::Tarjeta: return desktopControls ? 100.0f : 88.0f;   /* (3.0.34) name and state, one line of text, the buttons */
      case ItemPanel::VideoPreview: return sideRoom_ ? 0.0f : it.rotulo.empty() ? 154.0f : 178.0f;   /* (2.6.17) beside the column, if it fits there */
      case ItemPanel::Escena: return 196.0f;   /* (2.0) */
      case ItemPanel::Avisos: return 46.0f + settingsgrid::kGap;   /* (3.0.30) */
      case ItemPanel::Portada: return 188.0f;
      case ItemPanel::Info: return it.nota.empty() ? 36.0f : 54.0f;
      case ItemPanel::Atajo: return it.nota.empty() ? 44.0f : 60.0f;   /* (v1.80) */
      default: return it.nota.empty() ? 46.0f : 60.0f;
    }
  };
  /* where each row goes (y counted from the start of the list). The games do not go in rows but in a grid of five covers
     (v0.88): consecutive ones are placed from left to right. */
  const int kCols = pane == 1 ? panellayout::coversHalf(contentW_) : marco ? panellayout::covers(contentW_) : 5;   /* (v1.79) as many as fit in the width it has been given */
  const float hueco = 14.0f, anchoCarta = (panelCuerpo_.w - 32.0f - 10.0f - hueco * (float)(kCols - 1)) / (float)kCols;
  const float altoCarta = anchoCarta * 1.5f + 40.0f;
  std::vector<Rect> sitio(st_.items.size());
  size_t hintRow = st_.items.size();
  gridRuns_.clear();
  /* (v1.79) with room for it, the sections go in two columns: one that ends before the next one starts, whole on one side. Not those with halves
     or covers of their own, nor one with a Steam line, nor the effects, which are dragged up and down. Once shared out they stay on their side
     until the tab changes: folding one must not move the others across */
  const bool inTwo = marco && !st_.windowLayout() && !enColumna() && contentW_ >= panellayout::kTwoColumns &&
                     (st_.pestana == 0 || (st_.pestana >= 2 && st_.pestana <= 4));
  if (!inTwo || splitTab_ != st_.pestana) split_.clear();
  splitTab_ = st_.pestana;
  auto sectionEnd = [&](size_t i) {   /* past the last row of the section that starts at `i`; `i` itself if it cannot go on one side */
    if (st_.items[i].tipo != ItemPanel::Seccion || st_.items[i].lado != 0 || st_.items[i].icon >= 0) return i;   /* (3.0.56) a heading: across */
    size_t j = i + 1;
    for (; j < st_.items.size() && (st_.items[j].tipo != ItemPanel::Seccion || st_.items[j].nested) && st_.items[j].lado == 0; j++)
      if (st_.items[j].tipo == ItemPanel::Juego || st_.items[j].tipo == ItemPanel::Linea || st_.items[j].tipo == ItemPanel::Tarjeta) return i;
    return j;
  };
  /* (3.1) Ajustes' list: room above its first section and under its last, so that every one can come to the middle */
  const float listPad = st_.categoryIndex.empty() && !st_.dashboardChild && st_.pestana == 3 && !st_.settingsSection.empty() ? std::floor(0.32f * panelCuerpo_.h) : 0.0f;
  {
    float editorY = 8.0f;
    float yy = listPad, filaY = 0.0f;
    int col = 0, run = 0;
    for (size_t i = 0; i < st_.items.size(); i++) {
      const ItemPanel &it = st_.items[i];
      if (it.passEditorRow) {
        sitio[i] = {passEditorBox_.x + 6.0f, editorY, passEditorBox_.w - 12.0f, rowHeight(i)};
        editorY += sitio[i].h;
        continue;
      }
      if (inTwo && sectionEnd(i) > i) {
        std::vector<size_t> starts;
        std::vector<float> heights;
        size_t j = i;
        while (j < st_.items.size() && sectionEnd(j) > j) {
          const size_t e = sectionEnd(j);
          float h = 0.0f;
          for (size_t k = j; k < e; k++) h += rowHeight(k);
          starts.push_back(j), heights.push_back(h);
          j = e;
        }
        if (starts.size() > 1) {
          int left = -1;
          if (const auto kept = split_.find(run); kept != split_.end())
            for (size_t k = 0; k < starts.size(); k++)
              if (st_.items[starts[k]].rotulo == kept->second) left = (int)k;
          if (left < 0) {
            left = panellayout::onTheLeft(heights);
            if ((size_t)left < starts.size()) split_[run] = st_.items[starts[(size_t)left]].rotulo;
          }
          run++;
          col = 0;
          const float x0 = panelCuerpo_.x + 4.0f, w0 = panelCuerpo_.w - 14.0f, wm = (w0 - 24.0f) * 0.5f;
          float y[2] = {yy, yy};
          for (size_t k = 0; k < starts.size(); k++) {
            const int c = (int)k < left ? 0 : 1;
            for (size_t m = starts[k]; m < (k + 1 < starts.size() ? starts[k + 1] : j); m++)
              sitio[m] = {x0 + (c ? wm + 24.0f : 0.0f), y[c], wm, rowHeight(m)}, y[c] += sitio[m].h;
          }
          yy = std::max(y[0], y[1]);
          i = j - 1;
          continue;
        }
      }
      /* (3.0.30) Ajustes' home: the notices' strip across, then the tiles in their grid, as tall as the room under them allows */
      if (it.tipo == ItemPanel::Avisos) {
        col = 0;
        sitio[i] = {panelCuerpo_.x + 16.0f, yy + 6.0f, panelCuerpo_.w - 38.0f, 46.0f};
        yy += rowHeight(i) + 6.0f;
        continue;
      }
      if (settingsHome && it.tipo == ItemPanel::Nota && i + 1 < st_.items.size() && st_.items[i + 1].tipo == ItemPanel::Mosaico) {
        col = 0;
        hintRow = i;
        const float width = der0 - izq0;
        if (categoryHintWidth_ != width || categoryHint_ != it.rotulo) {
          const auto saved = fuente_;
          fuente_ = hayBarlow_ ? 1 : 0;
          categoryHint_ = it.rotulo;
          categoryHintWidth_ = width;
          categoryLines_ = renglones(categoryHint_, 12.5f, width);
          fuente_ = saved;
        }
        const float h = std::max(32.0f, 16.0f * (float)categoryLines_.size());
        sitio[i] = {izq0 - 12.0f, yy, width + 24.0f, h};
        yy += h;
        continue;
      }
      if (it.tipo == ItemPanel::Mosaico) {
        col = 0;
        size_t j = i;
        while (j < st_.items.size() && st_.items[j].tipo == ItemPanel::Mosaico) j++;
        const float x0 = panelCuerpo_.x + 16.0f, w0 = panelCuerpo_.w - 38.0f, top = yy + 6.0f;
        size_t end = j;
        if (settingsHome && j + 1 < st_.items.size() && st_.items[j].tipo == ItemPanel::Seccion && st_.items[j].talCual &&
            st_.items[j + 1].tipo == ItemPanel::Mosaico) {
          end = j + 1;
          while (end < st_.items.size() && st_.items[end].tipo == ItemPanel::Mosaico) end++;
        }
        const int count = (int)(j - i), links = end > j ? (int)(end - j - 1) : 0;
        float labelWidth = 0;
        if (links) {
          const auto saved = fuente_;
          fuente_ = hayBarlow_ ? 2 : 0;
          labelWidth = std::ceil(textWidth(st_.items[j].rotulo, 15.0f)) + 24.0f;
          fuente_ = saved;
        }
        const int side = st_.halves && st_.ultrawide && !enColumna() ? -1 : st_.tabsSide;
        const auto plan = settingsgrid::home(w0, panelCuerpo_.h - top - 12.0f, count, links, st_.cardScale, side, labelWidth);
        auto place = [&](size_t k, panellayout::Cell cell) { sitio[k] = {x0 + cell.x, top + cell.y, cell.w, cell.h}; };
        for (int k = 0; k < count; k++) place(i + (size_t)k, plan.category(k));
        if (links) {
          place(j, plan.heading);
          for (int k = 0; k < links; k++) place(j + 1 + (size_t)k, plan.page(k));
        }
        if (plan.joined) gridRuns_.push_back({(int)i, count + links, plan.main.columns, count});
        else {
          gridRuns_.push_back({(int)i, count, plan.main.columns});
          if (links) gridRuns_.push_back({(int)j + 1, links, plan.pages.columns});
        }
        yy = top + plan.height + 12.0f;
        i = end - 1;
        continue;
      }
      if (it.tipo == ItemPanel::Tarjeta && !it.valor) {
        /* (3.0.34) the cards of a run go in a grid (panel_layout.h), as many per row as the width and the monitor's scale allow; one that is open
           takes the whole width (the default case below) */
        col = 0;
        size_t j = i;
        std::vector<float> heights;
        for (; j < st_.items.size() && st_.items[j].tipo == ItemPanel::Tarjeta && !st_.items[j].valor; j++) heights.push_back(rowHeight(j));
        float total = 0.0f;
        const float x0 = panelCuerpo_.x + 4.0f, w0 = panelCuerpo_.w - 14.0f;
        const std::vector<panellayout::Cell> cells = panellayout::cardGrid(x0, yy, w0, panellayout::cardColumns(w0, st_.cardScale), heights, &total);
        for (size_t k = i; k < j; k++) sitio[k] = {cells[k - i].x, cells[k - i].y, cells[k - i].w, cells[k - i].h};
        gridRuns_.push_back({(int)i, (int)(j - i), panellayout::cardColumns(w0, st_.cardScale)});
        yy += total + panellayout::kCardGap;
        i = j - 1;
      } else if (st_.unifiedGames) {
        const auto t = desktophome::tile(panelCuerpo_.w, panelCuerpo_.h, (int)i, !st_.library.shelf.empty());
        sitio[i] = {panelCuerpo_.x + t.x, t.y, it.tipo == ItemPanel::Nota ? panelCuerpo_.w-t.x-12 : t.w, t.h};
        yy = std::max(yy, t.y + t.h + 12);
      } else if (it.tipo == ItemPanel::Juego) {
        if (i == 0 || st_.items[i - 1].tipo != ItemPanel::Juego) gridRuns_.push_back({(int)i, 0, kCols});
        ++gridRuns_.back().count;
        if (col == 0) {
          filaY = yy + 6.0f;
          yy += altoCarta + hueco;
        }
        sitio[i] = {izq0 + (float)col * (anchoCarta + hueco), filaY, anchoCarta, altoCarta};
        col = (col + 1) % kCols;
      } else if (it.lado != 0 && !st_.neuralPassEditor) {
        /* (v1.16) consecutive half ones: the 1 on the left and the 2 on the right, each with its height; with the debug
           view, in the whole column, the 1 at the top and the 2 from the half (or below the 1, if that one goes past the
           half) */
        col = 0;
        const float x0 = panelCuerpo_.x + 4.0f, w0 = panelCuerpo_.w - 14.0f, entre = 24.0f;
        const bool preview = desktopControls && st_.items[i].lado != 0 && st_.pestana == 3;
        const bool stacked = st_.depuracion || (preview && w0 < 685.f);
        const float wm = stacked ? w0 : (w0 - entre) * (preview ? .355f : .5f);
        const float controlsW = stacked ? w0 : w0 - wm - entre;
        size_t j = i;
        while (j < st_.items.size() && st_.items[j].lado != 0) j++;
        float yIzq = yy;
        for (size_t k = i; k < j; k++)
          if (st_.items[k].lado == 1) sitio[k] = {x0, yIzq, wm, rowHeight(k)}, yIzq += sitio[k].h;
        /* (v1.18) in the column, the second list goes below the first one with a little air (before, it started half way
           up, and a gap was left in the middle that covered the image without showing anything) */
        float yDer = stacked ? std::max(yIzq, yy) + (yIzq > yy ? 8.0f : 0.0f) : yy;
        for (size_t k = i; k < j; k++)
          if (st_.items[k].lado != 1)
            sitio[k] = {stacked ? x0 : x0 + wm + entre, yDer, controlsW, rowHeight(k)}, yDer += sitio[k].h;
        yy = std::max(yIzq, yDer);
        i = j - 1;
      } else {
        col = 0;
        sitio[i] = {panelCuerpo_.x + 4.0f, yy, panelCuerpo_.w - 14.0f, rowHeight(i)};
        yy += sitio[i].h;
      }
    }
    contenidoAlto_ = yy + listPad;
    if (st_.neuralPassEditor) {
      if (std::fabs(passEditorHeight_ - (editorY + 8.0f)) > 0.5f) rehacerPanel_ = true;
      passEditorHeight_ = editorY + 8.0f;
      passEditorScroll_ = std::clamp(passEditorScroll_, 0.0f, std::max(0.0f, passEditorHeight_ - passEditorBox_.h));
    }
  }
  /* (v1.18) a preview's column, to size: if its rows do not measure what was assumed when painting its box, what they
     measure is noted and `begin` redoes the panel */
  {
    const bool enCol = marco && !st_.windowLayout() && enColumna();
    if (enCol && std::fabs(contenidoAlto_ - altoColumna_) > 0.5f) altoColumna_ = contenidoAlto_, rehacerPanel_ = true;
    if (!enCol) altoColumna_ = -1.0f;
    columnaAntes_ = enCol;
  }
  const float tope = std::max(0.0f, contenidoAlto_ - panelCuerpo_.h);
  st_.corrida = std::max(0.0f, std::min(tope, st_.corrida));
  if (st_.padReturnCover >= 0) {
    const size_t row = (size_t)st_.padReturnCover;
    st_.padReturnCover = -1;
    if (st_.pad && st_.pestana == 1 && !st_.halves && !padpanel::modal(st_) && !padpanel::menu(st_) &&
        row < st_.items.size() && st_.items[row].tipo == ItemPanel::Juego && !st_.items[row].gris &&
        !st_.items[row].notInstalled && !st_.items[row].hidden && sitio[row].h > 0.0f) {
      st_.corrida = std::clamp(sitio[row].y + (sitio[row].h - panelCuerpo_.h) * 0.5f, 0.0f, tope);
      anims_[clv(5, (uint64_t)st_.pestana)].v = st_.corrida;
      st_.padHit = (int)HitPanelItem, st_.padItem = (int)row, st_.padSub = 0;
      padAnchored_ = false;
    }
  }
  letters_.clear();
  if (!pane && !st_.categoryIndex.empty()) letters_ = st_.categoryIndex;
  else if (st_.pestana == 1 || (st_.pestana == 3 && !st_.settingsSection.empty() && !st_.reportPage)) {   /* (3.0.56) and Ajustes' headings, its index: each with its icon, name and notices */
    // The favourites' row is the top of the desktop library: its star leads the alphabet.
    if (shelfShown()) letters_.push_back({"*", 0.f, -1, idioma::tr("Favoritos"), 0});
    for (size_t k = 0; k < st_.items.size(); k++)
      if (const ItemPanel &it = st_.items[k]; !it.letter.empty())
        letters_.push_back({it.letter, sitio[k].y - (st_.unifiedGames ? desktophome::toolbar(panelCuerpo_.w) : 0.f), it.icon, it.rotulo, it.pastilla.empty() ? 0 : it.peligro ? 2 : 1});
  }
  /* (3.0.56) a section asked for (a tile of before, a notice, `SPATIALHUB_HUD_SETTINGS`): at the top at once, without scrolling there */
  if (st_.pestana == 3 && !st_.settingsJump.empty()) {
    for (const Letter &l : letters_)
      if (l.text == st_.settingsJump) {
        std::vector<float> starts(letters_.size());
        for (size_t k = 0; k < letters_.size(); k++) starts[k] = letters_[k].y;
        st_.corrida = !st_.categoryIndex.empty() ? 0.f : std::min(tope, settingsindex::scrollFor(starts, (float)(&l - letters_.data()), tope, panelCuerpo_.h, contenidoAlto_));
        anims_[clv(5, (uint64_t)st_.pestana)].v = st_.corrida;
        if (st_.pad) padIntoSection(l.text);
      }
    st_.settingsJump.clear();
  }
  zonas_.assign(st_.items.size(), ZonaItem{});
  /* (v1.18) the rows' animations. Each row has its name for its own things (its highlight, its knob): the tab, its type,
     its label and, if it repeats, which of them it is; so a row that changes place (an effect being dragged) takes its own
     with it, and on changing tabs everything is born in its place, without moving */
  std::vector<uint64_t> filaClv(st_.items.size());
  {
    std::unordered_map<uint64_t, int> veces;
    for (size_t i = 0; i < st_.items.size(); i++) {
      const uint64_t b = clv(2, clvTexto(st_.items[i].rotulo), (uint64_t)st_.items[i].tipo + 64u * (uint64_t)(st_.pestana + 1));
      filaClv[i] = clv(3, b, (uint64_t)veces[b]++);
    }
  }
  /* the list scrolls smoothly: the wheel says where to (`corrida`) and what is seen follows it */
  /* (v1.73) Juegos, by its edges: by the time since the last painting, and while it runs there is something animating, so whoever paints
     does it once per frame of the compositor */
  float running_ = st_.library.modal() ? 0.f : edgeSpeed();
  {
    const double t = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    if (running_ == 0.0f) edgeIn_ = -1.0;
    else if (edgeIn_ < 0.0) edgeIn_ = t;
    if (running_ != 0.0f && t - edgeIn_ < edge::wait(st_.pestana == 1)) running_ = 0.0f, animando_ = true;   /* (v1.76) not yet */
    if (running_ != 0.0f && animar_) {
      if (edgeAt_ > 0.0) st_.corrida = std::max(0.0f, std::min(tope, st_.corrida + running_ * (float)std::min(0.05, t - edgeAt_)));
      edgeAt_ = t, animando_ = true;
    } else {
      edgeAt_ = -1.0;
    }
  }
  const float corr = anima(clv(5, (uint64_t)st_.pestana), st_.corrida, 0.055f, 320.0f);
  const bool running = listRuns_ = (running_ != 0.0f || std::fabs(corr - st_.corrida) > 3.0f);
  /* (3.0.56) Ajustes' list: the section in focus (settingsindex::focus) for the index's accent icon and the title, and how much each row is
     seen: the others' rows almost vanish, crossing over as the list goes from one section to the next */
  rowFocus_.assign(st_.items.size(), 1.0f);
  rowSection_.assign(st_.items.size(), -1);
  if (!pane) settingsAt_ = -1.0f;
  if (!pane && !st_.categoryIndex.empty()) {
    for (size_t i=0; i<letters_.size(); ++i)
      if (letters_[i].text == st_.settingsSection) settingsAt_ = float(i), st_.settingsHere = letters_[i].text;
  } else if (settingsIndex()) {
    std::vector<float> starts(letters_.size());
    for (size_t k = 0; k < letters_.size(); k++) starts[k] = letters_[k].y;
    settingsAt_ = settingsindex::focus(starts, corr, tope, panelCuerpo_.h, contenidoAlto_);
    /* (3.1) once the list has stopped for a moment, the section in focus comes to the middle, if it fits (a taller one is read as it
       is): a gentle snap that never fights the wheel, which moves `corrida` and starts the wait again */
    const double nowS = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    if (std::fabs(st_.corrida - snapFrom_) > 0.5f) snapFrom_ = st_.corrida, snapSince_ = nowS;
    const int focusK = std::max(0, std::min((int)starts.size() - 1, settingsindex::here(settingsAt_)));
    if (!running && st_.movingTab < 0 && nowS - snapSince_ > 0.45 && settingsindex::fits(starts, focusK, panelCuerpo_.h, contenidoAlto_)) {
      const float to = std::min(tope, settingsindex::scrollFor(starts, (float)focusK, tope, panelCuerpo_.h, contenidoAlto_));
      if (std::fabs(to - st_.corrida) > 1.0f) st_.corrida = snapFrom_ = to, snapSince_ = nowS, animando_ = true;
    }
    int sec = 0, heads = -1;
    for (size_t i = 0; i < st_.items.size(); i++) {
      if (!st_.items[i].letter.empty() && st_.items[i].icon >= 0) sec = ++heads;
      rowSection_[i] = sec, rowFocus_[i] = settingsindex::weight(settingsAt_, sec);
    }
  }
  /* and on changing tabs the contents come in: they rise ten points and become opaque. The clipping comes down with them,
     so that what is seen is still the body's box */
  /* (not when the panel opens: it already appears whole, and the contents coming in would force repainting it every
     frame) */
  /* (2.6.17) and on changing one of Fondos' own tabs */
  const uint64_t tabNow = (uint64_t)st_.pestana + (st_.pestana == 6 || st_.pestana == 5 ? 16u * (uint64_t)std::max(0, st_.subPage) : 0u) +   /* (2.7.0) and Efectos' two */
                          (st_.pestana == 3 && !st_.settingsSection.empty() ? 4096u + (st_.categoryIndex.empty() ? 0u : uint64_t(settingsAt_+1)) : 0u);
  const float entra = anima(clv(4, tabNow), 1.0f, desktopStyle ? .047f : .075f, 1.0f, st_.aparicion < 1.0f || st_.apareceSola ? 1.0f : 0.0f);
  const float alfaAntes = alfaGlobal_, desplazAntes = desplazY_, subeEntra = (1.0f - entra) * (1.0f - entra) * 10.0f;
  alfaGlobal_ *= entra;
  desplazY_ += subeEntra;
  /* and what hangs from a header that unfolds (a foldable section: up to the next section; an effect: the rows of its
     block) appears little by little on opening it */
  std::vector<float> revela(st_.items.size(), 1.0f);
  {
    float deSeccion = 1.0f, deBloque = 1.0f;
    float deFuera = 1.0f;   /* (2.7.7) the section around a nested one: its rows are only those marked nested, the first other row is the outer's */
    bool dentro = false;
    int bloque = -2;
    for (size_t i = 0; i < st_.items.size(); i++) {
      const ItemPanel &it = st_.items[i];
      if (it.startsGroup) {
        deSeccion = deFuera = deBloque = 1.0f;
        dentro = false;
        bloque = -2;
      }
      if (dentro && !it.nested) deSeccion = deFuera, dentro = false;
      if (it.tipo == ItemPanel::Seccion && it.nested) {
        if (!dentro) deFuera = deSeccion;
        dentro = true;
        deSeccion = deFuera * (it.plegable ? anima(clv(8, filaClv[i]), it.valor ? 1.0f : 0.0f, 0.080f) : 1.0f);
        revela[i] = deFuera;
        bloque = -2;
      } else if (it.tipo == ItemPanel::Seccion) {
        deSeccion = it.plegable ? anima(clv(8, filaClv[i]), it.valor ? 1.0f : 0.0f, 0.080f) : 1.0f;
        bloque = -2;
      } else if (it.tipo == ItemPanel::Interruptor && it.plegable) {
        deBloque = anima(clv(8, filaClv[i]), it.desplegada ? 1.0f : 0.0f, 0.080f);
        bloque = it.bloque;
        revela[i] = deSeccion;
      } else {
        revela[i] = deSeccion * (bloque >= 0 && it.bloque == bloque ? deBloque : 1.0f);
      }
    }
  }
  const float alfaFilas = alfaGlobal_;
  recorte_ = {panelCuerpo_.x, panelCuerpo_.y - subeEntra, panelCuerpo_.w, panelCuerpo_.h};
  hayRecorte_ = true;
  // Keep a section's controls on one surface. Stop at column, fold and
  // editor boundaries so two independently scrolling areas never join.
  if (desktopControls && (st_.pestana == 2 || st_.pestana == 3) && !settingsHome && !st_.reportPage) {
    const auto simpleRow = [&](size_t k) {
      const auto &row = st_.items[k];
      if (row.passEditorRow || row.nested || row.arrastrable || row.lado || sitio[k].h < 24) return false;
      switch (row.tipo) {
        case ItemPanel::Boton: case ItemPanel::Interruptor: case ItemPanel::Desplegable:
        case ItemPanel::Opciones: case ItemPanel::Atajo: case ItemPanel::Texto:
        case ItemPanel::Deslizador: case ItemPanel::Info: case ItemPanel::Nota: return true;
        default: return false;
      }
    };
    for (size_t i = 0; i < sitio.size();) {
      const size_t first = i++;
      const auto &start = sitio[first];
      if (!simpleRow(first)) continue;
      while (i < sitio.size() && simpleRow(i) && !st_.items[i].startsGroup &&
             sitio[i].x == start.x && sitio[i].w == start.w && rowSection_[i] == rowSection_[first] &&
             sitio[i].y == sitio[i - 1].y + sitio[i - 1].h && revela[first] == revela[i]) ++i;
      const auto &last = sitio[i - 1];
      const float top = panelCuerpo_.y - corr + start.y;
      const float height = last.y + last.h - start.y;
      if (top + height <= recorte_.y || top >= recorte_.y + recorte_.h ||
          (first + 1 == i && st_.items[first].tipo == ItemPanel::Nota)) continue;
      const float seen = rowSection_[first] >= 0 ? settingsindex::seen(settingsAt_, rowSection_[first]) : 1.0f;
      const Rect group{start.x, top, start.w, height};
      const float focus = realce(clv(476,filaClv[first]),group.inside(mx_,my_) && !st_.menuIdioma);
      const float alpha = seen * revela[first];
      mask9(group,1,15,hex(pal_.elevado,0),hex(pal_.elevado,1),hex(pal_.elevado,2),.83f*alpha);
      if (focus > .004f) {
        mask9(group,1,15,panelLight[0],panelLight[1],panelLight[2],.065f*focus*alpha);
        const float bar = std::min(height-12,42.f)*focus;
        mask9({group.x+1,group.y+(height-bar)*.5f,3,bar},0,1.5f,
              panelLight[0],panelLight[1],panelLight[2],.85f*focus*alpha);
      }
      for (size_t k = first + 1; k < i; ++k) {
        const float line = top + sitio[k].y - start.y;
        if (st_.items[k - 1].tipo != ItemPanel::Nota && st_.items[k].tipo != ItemPanel::Nota)
          solid(start.x + 14, line, start.w - 28, 1, ink[0], ink[1], ink[2], .065f * seen * revela[first]);
      }
    }
  }
  // The left shelf scrolls independently of the main list.
  clearSearch_ = {};
  const bool searchHover = st_.unifiedGames && st_.library.editing && searchBox_.inside(mx_,my_);
  const bool dentro = !searchHover && !st_.library.modal() && (panelCuerpo_.inside(mx_, my_) || (st_.neuralPassEditor && passEditorBox_.inside(mx_, my_))) && !st_.pad;   /* (1.98) with the controller's ring, only the ring highlights */
  for (size_t i = 0; i < st_.items.size(); i++) {
    const ItemPanel &it = st_.items[i];
    Rect body = it.passEditorRow ? passEditorBox_ : panelCuerpo_;
    const float origin = body.y;
    const bool fixedRow = st_.unifiedGames && desktophome::pinned(int(i));
    const bool dock = st_.unifiedGames && desktophome::belowFeature(body.w,body.h);
    if (st_.unifiedGames && !fixedRow && !(dock && i == 0)) {
      const float header = desktophome::toolbar(body.w);
      body.y += header;
      body.h -= header;
    }
    recorte_ = {body.x, body.y - subeEntra, body.w, body.h};
    const float h = sitio[i].h, y = origin + sitio[i].y -
        (dock && i == 1 ? std::min(sitio[i].y,corr) : fixedRow ? 0 : it.passEditorRow ? passEditorScroll_ : corr);
    /* (v1.16) this row's margins, those of its place: the half ones go in their half (the covers, the usual ones) */
    const float izq = it.tipo == ItemPanel::Juego ? izq0 : sitio[i].x + 12.0f + (it.nested && it.tipo != ItemPanel::Seccion ? 24.0f : 0.0f);
    const float der = it.tipo == ItemPanel::Juego ? der0 : sitio[i].x + sitio[i].w - 12.0f;
    ZonaItem &z = zonas_[i];
    z.caja = {sitio[i].x, y, sitio[i].w, h};
    z.yCentro = y + h * 0.5f;
    if (h <= 0.0f || y + h < body.y || y > body.y + body.h || (categoryPage && i == 0)) {   /* out of view, or left out; a page's heading is in its title */
      z.caja = {-10.0f, -10.0f, 0.0f, 0.0f};
      continue;
    }
    const bool faded = rowFocus_[i] < 0.5f;   /* (3.0.56) a section out of focus: no hover, a click brings it into focus */
    const bool hov = dentro && (!st_.unifiedGames || body.inside(mx_,my_)) && !faded && z.caja.inside(mx_, my_), hovFila = hov;
    const bool picable = (it.tipo == ItemPanel::Interruptor && !(it.apagado && !it.valor && !it.descargable)) || it.tipo == ItemPanel::Juego ||
                         it.tipo == ItemPanel::Atajo || (it.tipo == ItemPanel::Seccion && it.plegable);
    /* (v1.18) the highlight of the row under the mouse turns on and off little by little */
    const uint64_t kf = filaClv[i];
    alfaGlobal_ = alfaFilas * revela[i] * (rowSection_[i] >= 0 ? settingsindex::seen(settingsAt_, rowSection_[i]) : 1.0f);
    const bool sliderOff = it.tipo == ItemPanel::Deslizador && it.apagado;   /* (3.0.6) a slider in grey: dimmed, no highlight */
    if (sliderOff) alfaGlobal_ *= 0.45f;
    if (it.tipo != ItemPanel::Juego && !sliderOff && (picable || it.tipo == ItemPanel::Fila || it.tipo == ItemPanel::Opciones || it.tipo == ItemPanel::Deslizador) &&
        !(it.tipo == ItemPanel::Interruptor && it.apagado && !it.valor && !it.descargable)) {
      const float rf = realce(clv(10, kf), hov);
      if (rf > 0.004f) mask9({z.caja.x, y + 2.0f, z.caja.w, h - 4.0f}, 1, 10.0f, 1.0f, 1.0f, 1.0f, (picable ? 0.07f : 0.035f) * rf);
    }
    const float yr = it.nota.empty() ? y + (h - 20.0f) * 0.5f : y + 10.0f;
    /* (v1.15) what is a game's own in its integrations: a dot of the accent before the label */
    if (it.propio && !st_.unifiedGames) {
      const float py0 = it.tipo == ItemPanel::Opciones ? y + 24.0f : (it.tipo == ItemPanel::Texto ? y + h * 0.5f - 3.0f : yr + 7.0f);
      mask9({izq - 11.0f, py0, 6.0f, 6.0f}, 0, 3.0f, accent[0] + 0.22f, accent[1] + 0.25f, 1.0f, 1.0f);
    }
    switch (it.tipo) {
      case ItemPanel::VideoPreview: {
        if (!it.rotulo.empty())
          textoCabe(it.rotulo, izq, y + 7.0f, 14.0f, der - izq, ink[0], ink[1], ink[2], 0.9f);
        const float width = std::min(280.0f, der - izq);
        drawVideoPreview({izq + (der - izq - width) * 0.5f, y + h - 148.0f, width, 140.0f}, it.previewFile, true);
        break;
      }
      case ItemPanel::GamepadTest:
        drawGamepadTest(z.caja, it.rotulo);
        break;
      case ItemPanel::Mosaico: {   /* (3.0.30) a section's tile: its icon in a soft halo of the accent, its name and its state */
        /* (3.2.4) horizontal tiles: the icon at the left, the name and its state to its right; in «Páginas propias»' slim column (under
           56 points tall) the icon and the name alone. (3.2.10) Rodolfo: «más llamativo, con animaciones básicas al pasar el cursor»:
           with the mouse on it the tile rises a little, its edge lights in the accent, the
           icon grows in a brighter halo and the arrow steps forward. All eased with realce, so it comes and goes softly */
        const float rh = realce(clv(10, kf), hov), dimmed = it.apagado ? 0.5f : 1.0f;
        const bool dashboardTile = desktopControls && settingsHome && z.caja.h >= 118 && z.caja.w >= 176 && !it.ownPage;
        const float lift = (dashboardTile ? 4.f : 2.f) * rh;
        const Rect b{z.caja.x, z.caja.y - lift, z.caja.w, z.caja.h};
        const bool slim = b.h < 56.0f;
        alfaGlobal_ *= dimmed;
        // Match the dashboard's recessed tiles. The highlight follows the
        // existing hover animation without changing the clickable geometry.
        const float radius = slim ? 12.0f : 16.0f;
        const float edge = 1.0f + rh;
        if (rh > 0.004f)
          mask9({b.x - 3, b.y - 3, b.w + 6, b.h + 6}, 1, radius + 3, accent[0], accent[1], accent[2], 0.16f * rh);
        mask9(b, 1, radius, mezcla(hex(pal_.filo, 0), panelLight[0], rh), mezcla(hex(pal_.filo, 1), panelLight[1], rh),
              mezcla(hex(pal_.filo, 2), panelLight[2], rh), 1.0f);
        const Rect in{b.x + edge, b.y + edge, b.w - 2*edge, b.h - 2*edge};
        mask9(in, 1, radius - edge, canalMezcla(pal_.elevado, pal_.controlHov, 0, rh), canalMezcla(pal_.elevado, pal_.controlHov, 1, rh),
              canalMezcla(pal_.elevado, pal_.controlHov, 2, rh), 1.0f);
        const float base = dashboardTile ? std::clamp(b.h*.25f,28.f,40.f) : slim ? 22.0f : std::clamp(b.h * 0.34f, 32.0f, 52.0f);
        const float isz = base * (1.0f + 0.12f * rh), rise = (slim ? 1.0f : 3.0f) * rh;
        const float pad = slim ? 13.0f : std::clamp(b.h * 0.18f, 18.0f, 28.0f);
        const float cxI = b.x + pad + base * 0.5f + 2.0f, cyI = b.y + (dashboardTile ? 15+base*.5f : b.h*.5f) - rise;
        const float ix = cxI - isz * 0.5f, iy = cyI - isz * 0.5f;
        const float glowWidth = std::min(b.w - 4, 2.0f * (cxI - b.x - 2));
        if (desktopStyle && !slim && !dashboardTile) {
          const float side = base * 1.48f;
          mask9({cxI - side / 2, cyI - side / 2, side, side}, 1, side * .28f, accent[0], accent[1], accent[2], .10f + .10f * rh);
        }
        if (dashboardTile) panelGlow({cxI - base * 1.25f, cyI - base * 1.25f, base * 2.5f, base * 2.5f}, 0.16f + 0.18f * rh);
        else panelGlow({cxI - glowWidth / 2, b.y + 2, glowWidth, b.h - 4}, 0.12f + 0.14f * rh);
        const Rect *tabIcon[] = {&icoCubo_, &icoMando_, &icoEnchufe_, &icoDeslizadores_, &icoFg_, &icoEfectos_, &icoFondos_, &icoGamepadTab_};
        const Rect *glyph = it.icon >= 0 && it.icon < 16 ? &settingsIcons_[it.icon]
                            : it.icon >= 100 && it.icon < 100 + int(std::size(tabIcon)) ? tabIcon[it.icon - 100] : nullptr;
        if (glyph)
          icono({ix, iy, isz, isz}, *glyph, mezcla(panelLight[0], ink[0], rh), mezcla(panelLight[1], ink[1], rh),
                mezcla(panelLight[2], ink[2], rh), 1.0f);
        /* (3.1) one that can go in the tab row is taken by dragging it there: with the mouse on it, the dots it is taken by, as a tab's;
           in the hand, it stays faint in its place */
        z.subs.clear();
        if (it.pin == 1 || it.pin == 3) {
          const float rd = anima(clv(112, kf), hov ? 1.0f : 0.0f, 0.060f);
          if (rd > 0.01f)
            for (int fy = 0; fy < 3; fy++)
              for (int fx = 0; fx < 2; fx++)
                mask9({b.x + b.w - (it.ownPage ? 56.0f : 46.0f) + 5.0f * (float)fx, b.y + b.h * 0.5f - 8.0f + 5.5f * (float)fy, 2.4f, 2.4f}, 0, 1.2f, ink[0], ink[1], ink[2], 0.45f * rd);
        }
        if ((int)i == st_.movingCard) mask9(b, 1, radius, hex(pal_.tarjeta, 0), hex(pal_.tarjeta, 1), hex(pal_.tarjeta, 2), 0.55f);
        const bool badge = !it.pastilla.empty();
        const float warn[3] = {0.96f, 0.71f, 0.30f}, danger[3] = {0.93f, 0.40f, 0.36f};
        const float *sc = badge ? (it.peligro ? danger : warn) : dim;
        const float tx = dashboardTile ? b.x+pad : b.x + pad + base + 2.0f + (slim ? 7.0f : 10.0f) + (slim ? 8.0f : 12.0f), room = dashboardTile ? b.w-2*pad : b.x + b.w - (it.ownPage ? 44.0f : 34.0f) - (it.pin == 1 || it.pin == 3 ? 14.0f : 0.0f) - tx;
        float nameSize = slim ? 16.0f : (b.h >= 140.0f ? 22.0f : b.h >= 120.0f ? 21.0f : 19.5f);
        const float stateSize = b.h >= 120.0f ? 15.0f : 14.0f;
        fuente_ = hayBarlow_ ? 2 : 0;
        /* a long name («Cámara y seguimiento») gets a little smaller; in a tall tile it then goes on two lines, split at the space nearest the
           middle, rather than shrinking further; only then is it cut */
        std::string line1 = it.rotulo, line2;
        while (!slim && nameSize > 17.5f && textWidth(it.rotulo, nameSize) > room) nameSize -= 0.5f;
        if (!slim && (!dashboardTile || b.h >= 140) && b.h >= settingsgrid::kShortHeight && textWidth(it.rotulo, nameSize) > room) {
          size_t best = std::string::npos;
          for (size_t at = it.rotulo.find(' '); at != std::string::npos; at = it.rotulo.find(' ', at + 1))
            if (best == std::string::npos || std::fabs((float)at - 0.5f * (float)it.rotulo.size()) < std::fabs((float)best - 0.5f * (float)it.rotulo.size())) best = at;
          if (best != std::string::npos) line1 = it.rotulo.substr(0, best), line2 = it.rotulo.substr(best + 1);
        }
        const float lines = line2.empty() ? 1.0f : 2.0f;
        while (!slim && nameSize > 15.0f && std::max(textWidth(line1, nameSize), textWidth(line2, nameSize)) > room) nameSize -= 0.5f;
        const float lineStep = nameSize + 4.0f;
        const float block = lineStep * (lines - 1.0f) + nameSize + 7.0f + stateSize;
        const float ny = dashboardTile ? std::max(cyI+base*.5f+5,b.y+b.h-block-14) : slim ? b.y + (b.h - nameSize) * 0.5f - 2.0f : b.y + (b.h - block) * 0.5f - 3.0f;
        textoCabe(line1, tx, ny, nameSize, room, ink[0], ink[1], ink[2], 1.0f);
        if (!line2.empty()) textoCabe(line2, tx, ny + lineStep, nameSize, room, ink[0], ink[1], ink[2], 1.0f);
        fuente_ = hayBarlow_ ? 1 : 0;
        if (!slim) textoCabe(it.nota, tx, ny + lineStep * (lines - 1.0f) + nameSize + 7.0f, stateSize, room + 20.0f, sc[0], sc[1], sc[2], badge ? 1.0f : 0.91f + 0.09f * rh);
        if (badge) {
          const float bw = std::max(22.0f, textWidth(it.pastilla, 12.5f) + 12.0f);
          const Rect p{b.x + b.w - 12.0f - bw, dashboardTile ? cyI-11 : b.y + (b.h - 22.0f) * 0.5f, bw, 22.0f};
          mask9(p, 0, 11.0f, sc[0], sc[1], sc[2], 1.0f);
          fuente_ = hayBarlow_ ? 2 : 0;
          text(it.pastilla, p.x + p.w * 0.5f, p.y + 4.0f, 12.5f, 0.07f, 0.08f, 0.10f, 1.0f, true);
          fuente_ = hayBarlow_ ? 1 : 0;
        } else {
          const float cy = dashboardTile ? cyI : b.y + b.h * 0.5f, step = 3.0f * rh;   /* the arrow steps forward on hover */
          if (it.ownPage) {   /* (3.1) it opens its own page: the arrow in a small framed square, in the accent */
            const Rect f{b.x + b.w - 34.0f, cy - 12.0f, 24.0f, 24.0f};
            mask9(f, 1, 6.0f, accent[0], accent[1], accent[2], 0.55f + 0.35f * rh);
            mask9({f.x + 1.5f, f.y + 1.5f, f.w - 3.0f, f.h - 3.0f}, 1, 5.0f, canalMezcla(pal_.control, pal_.controlHov, 0, rh), canalMezcla(pal_.control, pal_.controlHov, 1, rh),
                  canalMezcla(pal_.control, pal_.controlHov, 2, rh), 1.0f - 0.75f * rh);
            if (rh > 0.004f) mask9({f.x + 1.5f, f.y + 1.5f, f.w - 3.0f, f.h - 3.0f}, 1, 5.0f, accent[0], accent[1], accent[2], 0.30f * rh);
            icono({f.x + 5.0f + 0.6f * step, f.y + 5.0f, 14.0f, 14.0f}, icoAdelante_, accent[0] + 0.15f * rh, accent[1] + 0.15f * rh, accent[2] + 0.15f * rh, 0.75f + 0.25f * rh);
          } else {
            icono({b.x + b.w - 28.0f + step, cy - 7.0f, 14.0f, 14.0f}, icoDerecha_, dim[0] + (accent[0] - dim[0]) * rh, dim[1] + (accent[1] - dim[1]) * rh,
                  dim[2] + (accent[2] - dim[2]) * rh, 0.55f + 0.45f * rh);
          }
        }
        alfaGlobal_ /= dimmed;
        break;
      }
      case ItemPanel::Portada: {   /* (3.0.30) a short section's card: its state large, with its figures beside it */
        const Rect b{z.caja.x + 12.0f, y + 6.0f, z.caja.w - 24.0f, h - 22.0f};
        mask9(b, 1, 14.0f, hex(pal_.filo, 0), hex(pal_.filo, 1), hex(pal_.filo, 2), 1.0f);
        const Rect in{b.x + 1.0f, b.y + 1.0f, b.w - 2.0f, b.h - 2.0f};
        mask9(in, 1, 13.0f, hex(pal_.control, 0), hex(pal_.control, 1), hex(pal_.control, 2), 1.0f);
        const float halo = std::min(108.0f, b.h - 36.0f), hx = b.x + 26.0f, hy = b.y + (b.h - halo) * 0.5f;
        mask9({hx - 6.0f, hy - 6.0f, halo + 12.0f, halo + 12.0f}, 1, 26.0f, accent[0], accent[1], accent[2], 0.07f);
        mask9({hx, hy, halo, halo}, 1, 22.0f, accent[0], accent[1], accent[2], 0.14f);
        if (it.icon >= 0 && it.icon < 16)
          icono({hx + halo * 0.2f, hy + halo * 0.2f, halo * 0.6f, halo * 0.6f}, settingsIcons_[it.icon], accent[0] + 0.12f, accent[1] + 0.12f, 1.0f, 1.0f);
        /* the figures, from the right; the map of the point before them */
        const float sw = 138.0f, sg = 12.0f, sh = b.h - 40.0f, sy = b.y + 20.0f;
        float right = b.x + b.w - 20.0f;
        for (size_t k = it.opciones.size(); k-- > 0;) {
          const Rect c{right - sw, sy, sw, sh};
          right = c.x - sg;
          mask9(c, 1, 10.0f, 1.0f, 1.0f, 1.0f, 0.045f);
          fuente_ = hayBarlow_ ? 2 : 0;
          textoCabe(it.opciones[k], c.x + 14.0f, c.y + c.h * 0.5f - 24.0f, 26.0f, c.w - 28.0f, ink[0], ink[1], ink[2], 1.0f);
          fuente_ = hayBarlow_ ? 1 : 0;
          if (k < it.captions.size()) textoCabe(it.captions[k], c.x + 14.0f, c.y + c.h * 0.5f + 12.0f, 12.5f, c.w - 28.0f, dim[0], dim[1], dim[2], 0.95f);
        }
        if (it.dot[0] >= 0.0f) {
          const Rect m{right - sw, sy, sw, sh};
          right = m.x - sg;
          mask9(m, 1, 10.0f, 1.0f, 1.0f, 1.0f, 0.045f);
          solid(m.x + 10.0f, m.y + m.h * 0.5f, m.w - 20.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.10f);
          solid(m.x + m.w * 0.5f, m.y + 8.0f, 1.0f, m.h - 16.0f, 1.0f, 1.0f, 1.0f, 0.10f);
          const float px = m.x + 10.0f + std::clamp(it.dot[0], 0.0f, 1.0f) * (m.w - 20.0f), py = m.y + 8.0f + std::clamp(it.dot[1], 0.0f, 1.0f) * (m.h - 16.0f);
          mask9({px - 11.0f, py - 11.0f, 22.0f, 22.0f}, 0, 11.0f, accent[0], accent[1], accent[2], 0.22f);
          mask9({px - 6.0f, py - 6.0f, 12.0f, 12.0f}, 0, 6.0f, accent[0] + 0.15f, accent[1] + 0.15f, 1.0f, 1.0f);
        }
        const float tx = hx + halo + 28.0f, room = right - 12.0f - tx;
        fuente_ = hayBarlow_ ? 2 : 0;
        textoCabe(it.rotulo, tx, b.y + b.h * 0.5f - 30.0f, 27.0f, room, 1.0f, 1.0f, 1.0f, 1.0f);
        fuente_ = hayBarlow_ ? 1 : 0;
        textoCabe(it.nota, tx, b.y + b.h * 0.5f + 10.0f, 14.5f, room, dim[0], dim[1], dim[2], 0.95f);
        break;
      }
      case ItemPanel::Avisos: {   /* (3.0.30) the notices, in one line: how many, a chip per notice (it opens its section) and one button */
        const Rect b = z.caja;
        const float warn[3] = {0.96f, 0.71f, 0.30f}, danger[3] = {0.93f, 0.40f, 0.36f};
        mask9(b, 1, 10.0f, warn[0], warn[1], warn[2], 0.30f);
        mask9({b.x + 1.0f, b.y + 1.0f, b.w - 2.0f, b.h - 2.0f}, 1, 9.0f, hex(pal_.tarjeta, 0) * 0.8f + warn[0] * 0.08f,
              hex(pal_.tarjeta, 1) * 0.8f + warn[1] * 0.08f, hex(pal_.tarjeta, 2) * 0.8f + warn[2] * 0.08f, 1.0f);
        icono({b.x + 14.0f, b.y + 13.0f, 20.0f, 20.0f}, settingsIcons_[11], warn[0], warn[1], warn[2], 1.0f);
        fuente_ = hayBarlow_ ? 2 : 0;
        text(it.rotulo, b.x + 44.0f, b.y + 14.0f, 15.0f, ink[0], ink[1], ink[2], 1.0f);
        float x = b.x + 44.0f + textWidth(it.rotulo, 15.0f) + 16.0f;
        fuente_ = hayBarlow_ ? 1 : 0;
        Rect button{-1e6f, -1e6f, 0.0f, 0.0f};
        float right = b.x + b.w - 8.0f;
        if (!it.valorTexto.empty()) {
          const float wb = textWidth(it.valorTexto, 13.5f) + 30.0f;
          button = {right - wb, b.y + 8.0f, wb, 30.0f};
          right = button.x - 12.0f;
        }
        for (size_t k = 0; k < it.opciones.size(); k++) {
          const float wc = textWidth(it.opciones[k], 13.5f) + 32.0f;
          const int left = (int)(it.opciones.size() - k);
          if (x + wc > right - (left > 1 ? 34.0f : 0.0f)) {
            text("+" + std::to_string(left), x + 2.0f, b.y + 15.0f, 13.5f, dim[0], dim[1], dim[2], 1.0f);
            break;
          }
          const Rect c{x, b.y + 9.0f, wc, 28.0f};
          z.subs.push_back(c);
          const float rc = realce(clv(161, kf, (uint64_t)k), dentro && c.inside(mx_, my_));
          mask9(c, 0, 14.0f, 1.0f, 1.0f, 1.0f, 0.06f + 0.06f * rc);
          const float *dc = k < it.estadosOpc.size() && it.estadosOpc[k] == 2 ? danger : warn;
          mask9({c.x + 11.0f, c.y + 11.0f, 6.0f, 6.0f}, 0, 3.0f, dc[0], dc[1], dc[2], 1.0f);
          text(it.opciones[k], c.x + 23.0f, c.y + 6.0f, 13.5f, ink[0], ink[1], ink[2], 1.0f);
          x += wc + 8.0f;
        }
        if (!it.valorTexto.empty()) {
          z.subs.push_back(button);
          const float rb = realce(clv(18, kf), dentro && button.inside(mx_, my_));
          mask9(button, 0, R(15.0f), canalMezcla(pal_.fuerte, pal_.fuerteHov, 0, rb), canalMezcla(pal_.fuerte, pal_.fuerteHov, 1, rb),
                canalMezcla(pal_.fuerte, pal_.fuerteHov, 2, rb), 1.0f);
          text(it.valorTexto, button.x + button.w * 0.5f, button.y + 6.5f, 13.5f, 1.0f, 1.0f, 1.0f, 1.0f, true);
        }
        break;
      }
      case ItemPanel::Seccion:
        if (it.icon >= 0 && it.icon < 16 && !it.letter.empty()) {
          /* (3.0.56) a section's heading in Ajustes' one list: a line above (not the first), its icon and name larger than a group's, after
             them its state in a line, and its notices' count as on its tile of before (amber, red) */
          if (sitio[i].y > listPad + 1.0f) solid(izq, y + 8.0f, der - izq, 1.0f, 1.0f, 1.0f, 1.0f, 0.10f);
          const float cy = y + 38.0f;
          if (desktopControls)
            mask9({izq - 6, cy - 18, 36, 36}, 1, 10, accent[0], accent[1], accent[2], .14f);
          icono({izq, cy - 12.0f, 24.0f, 24.0f}, settingsIcons_[it.icon], accent[0], accent[1], accent[2], 1.0f);
          fuente_ = hayBarlow_ ? 2 : 0;
          const float nx = izq + (desktopControls ? 44.0f : 36.0f);
          const float room = der - nx - (it.pastilla.empty() ? 0.0f : 54.0f);
          const float nw = desktopControls ? std::min(room, textWidth(it.rotulo, 19.0f)) : textWidth(it.rotulo, 19.0f);
          if (desktopControls) textoCabe(it.rotulo, nx, cy - 12, 19, room, 1, 1, 1, 1);
          else text(it.rotulo, nx, cy - 12.0f, 19.0f, 1.0f, 1.0f, 1.0f, 1.0f);
          fuente_ = hayBarlow_ ? 1 : 0;
          float after = nx + nw + 14.0f;
          const float warn[3] = {0.96f, 0.71f, 0.30f}, danger[3] = {0.93f, 0.40f, 0.36f};
          /* (3.0.56) a section out of focus keeps its notices faintly readable */
          const float rowSeen = alfaGlobal_;
          if (!it.pastilla.empty() && rowSection_[i] >= 0)
            alfaGlobal_ = std::max(rowSeen, alfaFilas * revela[i] * settingsindex::seen(settingsAt_, rowSection_[i], true));
          if (!it.pastilla.empty()) {
            const float *pc = it.peligro ? danger : warn, bw = std::max(22.0f, textWidth(it.pastilla, 12.5f) + 12.0f);
            mask9({after, cy - 11.0f, bw, 22.0f}, 0, 11.0f, pc[0], pc[1], pc[2], 1.0f);
            fuente_ = hayBarlow_ ? 2 : 0;
            text(it.pastilla, after + bw * 0.5f, cy - 7.0f, 12.5f, 0.07f, 0.08f, 0.10f, 1.0f, true);
            fuente_ = hayBarlow_ ? 1 : 0;
            after += bw + 12.0f;
          }
          const float *nc = it.pastilla.empty() ? dim : it.peligro ? danger : warn;
          if (!it.nota.empty()) textoCabe(it.nota, after, cy - 9.0f, 14.0f, der - after, nc[0], nc[1], nc[2], 0.92f);
          alfaGlobal_ = rowSeen;
          break;
        }
        if (marco) {   /* (v1.16) like vkDaedalus's groups: in sentence case, semibold and light */
          fuente_ = hayBarlow_ ? 2 : 0;
          if (desktopStyle && !it.rotulo.empty() && !it.nested && !it.plegable && it.nota.empty() && der - izq > 200) {
            mask9({izq, y + 12, 3.5f, 18}, 0, 1.75f, panelLight[0], panelLight[1], panelLight[2], 1);
            textoCabe(it.talCual ? it.rotulo : enFrase(it.rotulo), izq + 13, y + 10.5f, 17, der - izq - 13, ink[0], ink[1], ink[2], 1);
          } else {
            text(it.talCual ? it.rotulo : enFrase(it.rotulo), izq + (it.nested ? 12.0f : 0.0f), y + 13.0f, it.nested ? 14.0f : 15.0f, 1.0f, 1.0f, 1.0f, it.nested ? 0.85f : 0.95f);
          }
          fuente_ = hayBarlow_ ? 1 : 0;
        } else {
          text(it.rotulo, izq, y + 17.0f, 11.5f, accent[0] + 0.22f, accent[1] + 0.25f, 1.0f, 0.95f);
        }
        /* foldable: the arrow on the right, downwards if it is unfolded and sideways if not */
        if (it.plegable)
          icono({der - 14.0f, y + 16.0f, 14.0f, 14.0f}, it.valor ? icoBajar_ : icoDerecha_, accent[0] + 0.22f,
                accent[1] + 0.25f, 1.0f, 0.80f + 0.20f * realce(clv(10, kf), hov));
        /* (v1.18) and its `nota`, next to the arrow (vkDaedalus's and vkBasalt's in Integraciones) */
        if (it.plegable && !it.nota.empty())
          text(it.nota, der - 26.0f - textWidth(it.nota, 12.5f), y + 15.0f, 12.5f, dim[0], dim[1], dim[2], 0.90f);
        /* (2.6.17) and of one that does not fold, after its title: what its rows are («el mismo valor que en KDE») */
        if (!it.plegable && marco && !it.nota.empty() && sitio[i].w > 320.0f) {   /* (3.2.4) not in the slim column */
          fuente_ = hayBarlow_ ? 2 : 0;
          const float after = izq + textWidth(it.talCual ? it.rotulo : enFrase(it.rotulo), 15.0f) + 12.0f;
          fuente_ = hayBarlow_ ? 1 : 0;
          textoCabe(it.nota, after, y + 15.5f, 12.0f, der - after, dim[0], dim[1], dim[2], 0.85f);
        }
        break;
      case ItemPanel::Escena: {   /* (2.0) the desktop, as Full 3D mode shows it */
        const Rect card{izq, y + 4.0f, der - izq, h - 16.0f};
        mask9(card, 1, 10.0f, 0x1B / 255.0f, 0x21 / 255.0f, 0x2B / 255.0f, 1.0f);
        const bool follows = it.valor && card.inside(mx_, my_);
        const float lean = anima(clv(46, kf), follows ? (mx_ - card.x) / card.w * 2.0f - 1.0f : 0.0f, 0.12f) * (float)it.elegido / 100.0f;
        const float apart = anima(clv(47, kf), it.frac, 0.10f), cx = card.x + card.w * 0.5f, cy = card.y + card.h * 0.5f;
        /* from the wallpaper to the one in use: how far it is, where it is and what it measures, in parts of the card */
        const struct { float far, x, y, w, h; } kThere[] = {{2.6f, 0.0f, 0.0f, 1.12f, 1.16f}, {1.7f, -0.20f, -0.14f, 0.34f, 0.50f}, {1.0f, 0.21f, -0.04f, 0.36f, 0.56f}, {0.0f, -0.02f, 0.10f, 0.38f, 0.58f}};
        for (int k = 0; k < 4; k++) {
          const float far = kThere[k].far * apart, size = 1.0f / (1.0f + 0.10f * far);
          const float w = kThere[k].w * card.w * size, hh = kThere[k].h * card.h * size;
          const float x = cx + (kThere[k].x * size + lean * 0.022f * far) * card.w - w * 0.5f, yy = cy + (kThere[k].y * size) * card.h - hh * 0.5f;
          if (k == 0 && it.fondo == 1) {   /* the wallpaper in relief: its hills */
            for (int l = 0; l < 3; l++) {
              const float lw = card.w * (0.62f - 0.10f * (float)l), lh = card.h * (0.34f + 0.16f * (float)l), shift = lean * 0.022f * (2.6f - 0.6f * (float)l) * apart * card.w;
              const float lx = std::max(card.x + 2.0f, std::min(card.x + card.w - lw - 2.0f, card.x + card.w * (l == 1 ? 0.36f : l ? 0.02f : 0.16f) + shift));
              mask9({lx, card.y + card.h - lh, lw, lh}, 1, std::min(10.0f, lh * 0.5f), accent[0], accent[1], accent[2], 0.08f + 0.07f * (float)l);
            }
            continue;
          }
          if (k == 0) {   /* the wallpaper: two soft lights, within the card */
            for (int l = 0; l < 2; l++) {
              const float lw = card.w * (l ? 0.34f : 0.46f), lx = std::max(card.x, std::min(card.x + card.w - lw, cx + (l ? 0.10f : -0.40f) * card.w + lean * 0.022f * far * card.w));
              mask9({lx, card.y + card.h * (l ? 0.16f : 0.10f), lw, card.h * (l ? 0.72f : 0.80f)}, 0, card.h * 0.34f, accent[0], accent[1], accent[2], l ? 0.07f : 0.10f);
            }
            continue;
          }
          const bool used = k == 3;
          const float dark = 1.0f / (1.0f + 0.34f * far);
          const Rect win{x, yy, w, hh};
          mask9({win.x - 5.0f, win.y - 2.0f, win.w + 10.0f, win.h + 12.0f}, 0, 12.0f, 0.0f, 0.0f, 0.0f, 0.26f);   /* its shadow */
          mask9({win.x - 1.2f, win.y - 1.2f, win.w + 2.4f, win.h + 2.4f}, 1, 7.0f, used ? accent[0] : 0.42f * dark, used ? accent[1] : 0.45f * dark, used ? accent[2] : 0.52f * dark, 1.0f);
          mask9(win, 1, 6.0f, 0.115f * dark, 0.130f * dark, 0.160f * dark, 1.0f);
          const float bar = 17.0f * size;
          mask9({win.x, win.y, win.w, bar}, 1, 6.0f, 0.22f * dark, 0.24f * dark, 0.29f * dark, 1.0f);
          solid(win.x, win.y + bar * 0.6f, win.w, bar * 0.4f, 0.22f * dark, 0.24f * dark, 0.29f * dark, 1.0f);
          for (int b = 0; b < 3; b++)
            mask9({win.x + win.w - (10.0f + 11.0f * (float)b) * size - 3.0f, win.y + bar * 0.5f - 2.5f, 5.0f, 5.0f}, 0, 2.5f, 0.60f * dark, 0.62f * dark, 0.68f * dark, 1.0f);
          for (int line = 0; line < 4; line++) {   /* what it has written */
            const float lw = win.w * (line == 0 ? 0.42f : line == 1 ? 0.70f : line == 2 ? 0.58f : 0.33f), ly = win.y + bar + (12.0f + 12.0f * (float)line) * size;
            if (ly + 5.0f > win.y + win.h - 6.0f) break;
            mask9({win.x + 10.0f * size, ly, lw, 4.5f * size}, 0, 2.2f, used && line == 0 ? accent[0] : 0.40f * dark, used && line == 0 ? accent[1] : 0.42f * dark,
                  used && line == 0 ? accent[2] : 0.48f * dark, used ? 0.95f : 0.75f);
          }
        }
        break;
      }
      case ItemPanel::Nota:
        if (i == hintRow) {
          float lineY = y + 0.5f * (h - 16.0f * (float)categoryLines_.size());
          for (const auto &line : categoryLines_) {
            text(line, izq, lineY, 12.5f, dim[0], dim[1], dim[2], 1.0f);
            lineY += 16.0f;
          }
        } else textoCabe(it.rotulo, izq, y + 8.0f, 12.5f, der - izq, dim[0], dim[1], dim[2], 0.85f);
        break;
      case ItemPanel::Info: {
        const Rect an{izq, y + 9.0f, 16.0f, 16.0f};
        icono(an, icoAnillo_, accent[0] + 0.22f, accent[1] + 0.25f, 1.0f, 0.95f);
        text("i", an.x + 8.0f, an.y + 2.0f, 11.0f, accent[0] + 0.22f, accent[1] + 0.25f, 1.0f, 0.95f, true);
        textoCabe(it.rotulo, izq + 24.0f, y + 9.0f, 12.5f, der - izq - 24.0f, ink[0], ink[1], ink[2], 0.92f);
        if (!it.nota.empty()) textoCabe(it.nota, izq + 24.0f, y + 29.0f, 12.0f, der - izq - 24.0f, dim[0], dim[1], dim[2], 0.85f);
        break;
      }
      case ItemPanel::Tarjeta: {
        /* (3.0.34) a compact card: the name and its state on one line, one line of text and the buttons along the bottom */
        const Rect card{z.caja.x, z.caja.y + 2.0f, z.caja.w, z.caja.h - 4.0f};
        if (desktopControls) {   // the surface of the other groups of controls
          const float over = realce(clv(10, kf), hov);
          mask9(card, 1, 15.0f, hex(pal_.elevado, 0), hex(pal_.elevado, 1), hex(pal_.elevado, 2), 0.83f);
          if (over > 0.004f) mask9(card, 1, 15.0f, panelLight[0], panelLight[1], panelLight[2], 0.065f * over);
        } else mask9(card, 1, 12.0f, 1.0f, 1.0f, 1.0f, 0.055f + 0.03f * realce(clv(10, kf), hov));
        const float ix = card.x + 14.0f, dx = card.x + card.w - 14.0f;
        const float wState = it.valorTexto.empty() ? 0.0f : std::min(card.w * 0.5f, textWidth(it.valorTexto, 11.5f) + 20.0f);
        textoCabe(it.rotulo, ix, card.y + 9.0f, 14.5f, dx - ix - (wState > 0.0f ? wState + 8.0f : 0.0f), ink[0], ink[1], ink[2], 1.0f);
        if (wState > 0.0f) {
          const Rect pa{dx - wState, card.y + 8.0f, wState, 22.0f};
          mask9(pa, 0, desktopControls ? 11.0f : R(11.0f), accent[0], accent[1], accent[2], 0.22f);
          textoCabe(it.valorTexto, pa.x + 10.0f, pa.y + 4.5f, 11.5f, pa.w - 20.0f, std::min(1.0f, accent[0] + 0.22f), std::min(1.0f, accent[1] + 0.22f),
                    std::min(1.0f, accent[2] + 0.22f), 1.0f);
        }
        if (!it.nota.empty()) textoCabe(it.nota, ix, card.y + 33.0f, 11.5f, dx - ix, dim[0], dim[1], dim[2], 0.85f);
        float bx = ix;
        // The common button size, or the earlier compact one where a narrow card could not hold them all.
        float textSize = 12.5f, edges = 22.0f;
        if (desktopControls) {
          float total = -6.0f;
          for (const auto &label : it.opciones) total += textWidth(label, kPushText) + 2.0f * kPushPad + 6.0f;
          if (total <= dx - ix) textSize = kPushText, edges = 2.0f * kPushPad;
        }
        for (size_t k = 0; k < it.opciones.size(); k++) {
          const int kind = k < it.estadosOpc.size() ? it.estadosOpc[k] : 0;
          const float wb = textWidth(it.opciones[k], textSize) + edges;
          const Rect b = desktopControls ? Rect{bx, card.y + card.h - kPushHeight - 9.0f, wb, kPushHeight} : Rect{bx, card.y + card.h - 34.0f, wb, 26.0f};
          bx += wb + 6.0f;
          if (b.x + b.w > dx + 0.5f) {   /* out of room: no button beyond the edge (it would be one the card cannot show) */
            z.subs.push_back(Rect{-1e6f, -1e6f, 0.0f, 0.0f});
            continue;
          }
          z.subs.push_back(b);
          const bool hb = dentro && kind != 2 && b.inside(mx_, my_);
          if (desktopControls) {
            pushButton(b, it.opciones[k], kind == 1 ? Push::Primary : kind == 2 ? Push::Off : kind == 3 ? Push::Danger : Push::Plain,
                       realce(clv(18, filaClv[i] + (uint64_t)k), hb), textSize);
            continue;
          }
          if (kind == 2) mask9(b, 0, R(13.0f), 0.28f, 0.29f, 0.33f, 0.70f);
          else if (kind == 3) mask9(b, 0, R(13.0f), 0.82f, 0.33f, 0.36f, hb ? 1.0f : 0.88f);
          else if (kind == 1) {
            const float rb = realce(clv(18, filaClv[i] + (uint64_t)k), hb);
            mask9(b, 0, R(13.0f), canalMezcla(pal_.fuerte, pal_.fuerteHov, 0, rb), canalMezcla(pal_.fuerte, pal_.fuerteHov, 1, rb),
                  canalMezcla(pal_.fuerte, pal_.fuerteHov, 2, rb), 1.0f);
          } else mask9(b, 0, R(13.0f), 1.0f, 1.0f, 1.0f, hb ? 0.20f : 0.11f);
          text(it.opciones[k], b.x + b.w * 0.5f, b.y + 5.0f, 12.5f, 1.0f, 1.0f, 1.0f, kind == 2 ? 0.55f : 1.0f, true);
        }
        break;
      }
      case ItemPanel::Boton: {
        if (st_.unifiedGames) {
          const Rect button{z.caja.x+1, y+6, z.caja.w-2, h-12};
          z.subs.push_back(button);
          const bool picker = i == 2;
          desktopField(button, 10, realce(clv(453,kf), hov),picker);
          if (picker) icono({button.x+button.w-25,y+(h-15)*.5f,15,15},icoBajar_,ink[0],ink[1],ink[2],1);
          textoCabe(it.valorTexto, button.x+button.w*.5f-(picker ? 8 : 0), y+(h-17)*.5f, 15, button.w-(picker ? 38 : 13),
                    ink[0], ink[1], ink[2], 1.f, true);
          break;
        }
        if (it.valorTexto.empty() && !it.borrable) {   /* (1.98) a row that only says something (another store's fields): no button */
          textoCabe(it.rotulo, izq, yr, 15.0f, der - izq, ink[0], ink[1], ink[2], 1.0f);
          if (!it.nota.empty()) textoCabe(it.nota, izq, y + 34.0f, desktopControls ? 12.5f : 11.5f, der - izq, dim[0], dim[1], dim[2], 0.85f);
          z.subs.push_back(Rect{-1e6f, -1e6f, 0.0f, 0.0f});
          break;
        }
        const float wb = textWidth(it.valorTexto, 13.5f) + 30.0f;
        const float huecoAspa = it.borrable ? 32.0f : 0.0f;   /* (v1.18) the little removal cross, to the left of the button */
        textoCabe(it.rotulo, izq, yr, 15.0f, der - wb - 16.0f - izq - huecoAspa, ink[0], ink[1], ink[2], 1.0f);
        if (!it.nota.empty()) textoCabe(it.nota, izq, y + 34.0f, desktopControls ? 12.5f : 11.5f, der - wb - 16.0f - izq - huecoAspa, dim[0], dim[1], dim[2], 0.85f);
        const float buttonH = desktopControls ? kPushHeight : 30.0f;
        const Rect b{der - wb, y + (h - buttonH) * 0.5f, wb, buttonH};
        z.subs.push_back(it.rowAction ? z.caja : b);
        const bool hb = dentro && z.subs[0].inside(mx_, my_);
        /* (v1.18) `borrable`: a little cross to the left of the button (removing what belongs to an effects source);
           `peligro`, already armed */
        if (it.borrable) {
          z.aspa = {b.x - 8.0f - 24.0f, y + (h - 24.0f) * 0.5f, 24.0f, 24.0f};
          const bool hx = (dentro && z.aspa.inside(mx_, my_)) || it.peligro;
          if (hx) mask9(z.aspa, 0, R(12.0f), 0.86f, 0.33f, 0.33f, it.peligro ? 0.45f : 0.22f);
          icono({z.aspa.x + 6.0f, z.aspa.y + 6.0f, 12.0f, 12.0f}, icoCerrar_, hx ? 1.0f : ink[0], hx ? 0.55f : ink[1], hx ? 0.55f : ink[2], hx ? 1.0f : 0.55f);
        }
        if (desktopControls) {
          pushButton(b, it.valorTexto, !it.valor ? Push::Off : it.peligro ? Push::Danger : Push::Primary, realce(clv(18, kf), hb && it.valor));
          break;
        }
        /* `valor` off = a button that cannot be clicked now (a download in progress): it comes out grey */
        if (!it.valor) mask9(b, 0, (marco ? 9.0f : 15.0f), 0.28f, 0.29f, 0.33f, 0.98f);
        else if (it.peligro) mask9(b, 0, (marco ? 9.0f : 15.0f), 0.82f, 0.33f, 0.36f, hb ? 1.0f : 0.90f);
        else if (marco) {
          const float rb = realce(clv(18, kf), hb);   /* (v1.18) */
          mask9(b, 0, (marco ? 9.0f : 15.0f), canalMezcla(pal_.fuerte, pal_.fuerteHov, 0, rb), canalMezcla(pal_.fuerte, pal_.fuerteHov, 1, rb),
                canalMezcla(pal_.fuerte, pal_.fuerteHov, 2, rb), 1.0f);
        } else mask9(b, 0, (marco ? 9.0f : 15.0f), accent[0], accent[1], accent[2], hb ? 1.0f : 0.92f);
        {
          const bool sobreAcento = it.valor && !it.peligro && !marco;   /* (v1.16) in the strong purple, white letters */
          text(it.valorTexto, b.x + b.w * 0.5f, b.y + 6.5f, 13.5f, sobreAcento ? tinta[0] : 1.0f, sobreAcento ? tinta[1] : 1.0f,
               sobreAcento ? tinta[2] : 1.0f, it.valor ? 1.0f : 0.70f, true);
        }
        break;
      }
      case ItemPanel::Interruptor: {
        /* (v1.15) in grey: the label and the switch off, and the pill to its left */
        const float ap = it.apagado ? 0.42f : 1.0f;
        // Keep checkboxes for compact or compound rows and long labels.
        const bool desktopSwitch = desktopControls && !it.centrado && !it.arrastrable && !it.borrable &&
            !it.sitioAspa && it.pastilla.empty() && der - izq >= textWidth(it.rotulo, 15) + 76;
        const bool casilla = marco && !desktopSwitch && !it.pildora && !it.plegable;   /* (v1.18) with `pildora`, the pill switch in the frame too */
        /* (v1.16) vkDaedalus-style, a checkbox to the left of the label instead of the switch */
        /* (v1.16) `centrado`: the checkbox and its label, together in the middle of the row */
        float izqI = it.centrado ? std::floor(sitio[i].x + (sitio[i].w - 30.0f - textWidth(it.rotulo, 15.0f)) * 0.5f) : izq;
        /* (v1.18) an effect of the list: the six-dot handle before the arrow (it is dragged) and the little cross to the
           right of the switch (it removes it) */
        if (it.arrastrable) {
          z.agarre = {izqI - 6.0f, y, 22.0f, h};
          const bool ha = (dentro && z.agarre.inside(mx_, my_)) || st_.moviendoFila == (int)i;
          for (int fy = 0; fy < 3; fy++)
            for (int fx = 0; fx < 2; fx++)
              mask9({izqI + 1.0f + (float)fx * 6.0f, yr + 3.0f + (float)fy * 6.0f, 3.5f, 3.5f}, 0, 1.75f, ink[0], ink[1], ink[2], ha ? 0.95f : 0.45f);
          izqI += 20.0f;
        }
        const float derSw = it.borrable || it.sitioAspa ? der - 30.0f : der;
        if (it.borrable) {
          z.aspa = {der - 24.0f, y + (h - 24.0f) * 0.5f, 24.0f, 24.0f};
          /* (v1.18) `peligro`: the cross already armed (the second click deletes the effect's file), in red without
             hovering */
          const bool hx = (dentro && z.aspa.inside(mx_, my_)) || it.peligro;
          if (hx) mask9(z.aspa, 0, R(12.0f), 0.86f, 0.33f, 0.33f, it.peligro ? 0.45f : 0.22f);
          icono({z.aspa.x + 6.0f, z.aspa.y + 6.0f, 12.0f, 12.0f}, icoCerrar_, hx ? 1.0f : ink[0], hx ? 0.55f : ink[1], hx ? 0.55f : ink[2],
                hx ? 1.0f : 0.55f);
        }
        const float izqT = casilla ? izqI + 30.0f : (it.plegable ? izqI + 24.0f : izqI);
        float derTexto = casilla ? derSw : derSw - 46.0f - 16.0f;
        if (!it.pastilla.empty()) {
          const float wp = textWidth(it.pastilla, 11.5f) + 20.0f;
          const Rect pa{(casilla ? derSw : derSw - 46.0f - 12.0f) - wp, y + (h - 22.0f) * 0.5f, wp, 22.0f};
          if (it.pastillaAcento) {   /* (v1.16) in blue: the already downloaded network */
            mask9(pa, 0, R(11.0f), accent[0], accent[1], accent[2], 0.22f);
            text(it.pastilla, pa.x + pa.w * 0.5f, pa.y + 4.5f, 11.5f, std::min(1.0f, accent[0] + 0.22f), std::min(1.0f, accent[1] + 0.22f),
                 std::min(1.0f, accent[2] + 0.22f), 1.0f, true);
          } else {
            mask9(pa, 0, R(11.0f), 0.30f, 0.31f, 0.36f, 0.95f);
            text(it.pastilla, pa.x + pa.w * 0.5f, pa.y + 4.5f, 11.5f, ink[0], ink[1], ink[2], 0.80f, true);
          }
          derTexto = pa.x - 12.0f;
        }
        /* (v1.18) foldable: the arrow before the label; the arrow and the label fold (sub 1), the pill turns on */
        if (it.plegable) {
          const Rect zona{izqI - 4.0f, y, derTexto - izqI + 4.0f, h};
          z.subs.push_back(zona);
          const bool hz = dentro && zona.inside(mx_, my_);
          icono({izqI, yr + 2.0f, 14.0f, 14.0f}, it.desplegada ? icoBajar_ : icoDerecha_, accent[0] + 0.22f, accent[1] + 0.25f, 1.0f,
                hz ? 1.0f : 0.80f);
        }
        textoCabe(it.rotulo, izqT, yr, 15.0f, derTexto - izqT, ink[0], ink[1], ink[2], ap);
        if (!it.nota.empty()) textoCabe(it.nota, izqT, y + 34.0f, desktopControls ? 12.5f : 11.5f, derTexto - izqT, dim[0], dim[1], dim[2], 0.85f * (it.apagado ? 0.8f : 1.0f));
        if (casilla) {
          const Rect cas{izqI, yr + 1.0f, 18.0f, 18.0f};
          /* (v1.18) the checkbox fills with the accent and the tick grows to its size */
          const float pc = anima(clv(11, kf), it.valor ? 1.0f : 0.0f, 0.050f);
          if (pc < 0.996f) {
            mask9(cas, 1, 4.0f, 0x3A / 255.0f, 0x42 / 255.0f, 0x4C / 255.0f, it.apagado ? 0.5f : 1.0f);
            mask9({cas.x + 1.5f, cas.y + 1.5f, cas.w - 3.0f, cas.h - 3.0f}, 1, 3.0f, 0x0C / 255.0f, 0x0F / 255.0f, 0x13 / 255.0f, 1.0f);
          }
          if (pc > 0.004f) {
            mask9(cas, 1, 4.0f, accent[0], accent[1], accent[2], ap * pc);
            const float lado = 14.0f * (0.55f + 0.45f * pc);
            icono({cas.x + 9.0f - lado * 0.5f, cas.y + 9.0f - lado * 0.5f, lado, lado}, icoPalomita_, 0.07f, 0.06f, 0.10f, ap * pc);
          }
          break;
        }
        const Rect sw{derSw - 46.0f, y + (h - 26.0f) * 0.5f, 46.0f, 26.0f};
        if (it.plegable) z.pista = sw;   // separate focus targets for expanding and switching
        /* (v1.18) the knob slides and the track goes from grey to the accent with it */
        const float ps = anima(clv(12, kf), it.valor ? 1.0f : 0.0f, 0.060f);
        if (desktopControls) {
          const float lit = realce(clv(18, kf), hov && !it.apagado);
          const auto track = [&](int c) { return mezcla(canalMezcla(pal_.filo, pal_.controlHov, c, lit), accent[c], ps); };
          mask9(sw, 0, 13, track(0), track(1), track(2), ap);
          const float x = sw.x + 3 + ps * 20;
          mask9({x, sw.y + 3, 20, 20}, 0, 10, .94f, .96f, 1, ap);
          if (ps > .01f) icono({x + 4, sw.y + 7, 12, 12}, icoPalomita_, .07f, .12f, .19f, ps * ap);
          break;
        }
        mask9(sw, 0, R(13.0f), mezcla(0.28f, accent[0], ps), mezcla(0.29f, accent[1], ps), mezcla(0.33f, accent[2], ps),
              mezcla(it.apagado ? 0.55f : 0.98f, 0.98f * ap, ps));
        mask9({sw.x + 3.0f + ps * (sw.w - 26.0f), sw.y + 3.0f, 20.0f, 20.0f}, 0, R(10.0f), 0.97f, 0.97f, 0.99f, it.apagado ? 0.40f : 1.0f);
        break;
      }
      case ItemPanel::Desplegable: {
        /* (v1.16) the box with what was chosen, its label and the arrow; open, the list is painted at the end (on top) */
        const std::string &thumb = chosenVideo(it);
        const float hBox = thumb.empty() ? (desktopControls ? kPushHeight : 34.0f) : 50.0f, outer = desktopControls ? 0.0f : 4.0f;
        const Rect caja{izq - outer, y + (h - hBox) * 0.5f, der - izq + 2.0f * outer, hBox};
        z.subs.push_back(caja);
        const bool abierto = st_.desplegado == (int)i, hc = dentro && caja.inside(mx_, my_);
        const float rd = realce(clv(19, kf), hc || abierto);   /* (v1.18) */
        if (desktopControls) desktopField(caja, 10, rd, it.prominentChoice);
        else mask9(caja, 0, R(6.0f), canalMezcla(pal_.control, pal_.controlHov, 0, rd), canalMezcla(pal_.control, pal_.controlHov, 1, rd),
              canalMezcla(pal_.control, pal_.controlHov, 2, rd), 1.0f);
        if (it.prominentChoice) {
          if (!desktopControls) mask9(caja, 0, R(6.0f), accent[0], accent[1], accent[2], 0.17f + 0.12f * rd);
          mask9({caja.x + 3.0f, caja.y + 6.0f, 3.0f, hBox - 12.0f}, 0, R(1.5f), accent[0], accent[1], accent[2], 1.0f);
        }
        float derT = caja.x + caja.w - (desktopControls ? 46.0f : 32.0f);
        if (it.elegido >= 0 && (size_t)it.elegido < it.ayudas.size() && !it.ayudas[(size_t)it.elegido].empty()) {
          const std::string &et = it.ayudas[(size_t)it.elegido];
          const float wp = textWidth(et, 11.5f) + 20.0f;
          const Rect pa{derT - wp, caja.y + (hBox - 22.0f) * 0.5f, wp, 22.0f};
          mask9(pa, 0, R(11.0f), accent[0], accent[1], accent[2], 0.22f);
          text(et, pa.x + pa.w * 0.5f, pa.y + 4.5f, 11.5f, std::min(1.0f, accent[0] + 0.22f), std::min(1.0f, accent[1] + 0.22f),
               std::min(1.0f, accent[2] + 0.22f), 1.0f, true);
          derT = pa.x - 10.0f;
        }
        float textX = caja.x + 12.0f;
        if (!thumb.empty()) {
          drawVideoPreview({caja.x + 5.0f, caja.y + 5.0f, 71.0f, hBox - 10.0f}, thumb, false);
          textX = caja.x + 86.0f;
        }
        textoCabe(it.valorTexto, textX, caja.y + (hBox - 18.0f) * 0.5f, 14.5f, derT - textX, ink[0], ink[1], ink[2], 1.0f);
        if (desktopControls) {
          const float x = caja.x + caja.w - 38;
          solid(x, caja.y + 8, 1, hBox - 16, ink[0], ink[1], ink[2], .16f);
          icono({x + 11, caja.y + (hBox - 16) * .5f, 16, 16}, abierto ? icoSubir_ : icoBajar_,
                panelLight[0], panelLight[1], panelLight[2], .82f + .18f * rd);
        } else icono({caja.x + caja.w - 26.0f, caja.y + (hBox - 16.0f) * 0.5f, 16.0f, 16.0f}, icoBajar_, ink[0], ink[1], ink[2], 0.75f + 0.25f * rd);
        if (abierto) despCaja = caja;
        break;
      }
      case ItemPanel::Atajo: {
        /* the combination on a key; waiting for the new one, the key lights up */
        const float wc = std::max(130.0f, textWidth(it.valorTexto, 13.5f) + 32.0f);
        const float keyH = desktopControls ? kPushHeight : 30.0f;
        const Rect c{der - wc, y + (h - keyH) * 0.5f, wc, keyH};
        z.subs.push_back(c);
        const bool hc2 = dentro && c.inside(mx_, my_);
        if (desktopControls) desktopField(c, kPushRadius, realce(clv(18, kf), hc2), it.valor);
        else if (it.valor) {
          mask9(c, 0, R(9.0f), accent[0], accent[1], accent[2], 1.0f);
        } else {
          mask9(c, 0, R(9.0f), 0.42f, 0.43f, 0.50f, hc2 ? 0.95f : 0.70f);
          mask9({c.x + 1.0f, c.y + 1.0f, c.w - 2.0f, c.h - 3.0f}, 0, R(8.0f), 0.15f, 0.155f, 0.19f, 1.0f);
        }
        text(it.valorTexto, c.x + c.w * 0.5f, c.y + (desktopControls ? 7.5f : 6.5f), 13.5f, ink[0], ink[1], ink[2], it.apagado ? (hc2 ? 0.80f : 0.45f) : it.valor || hc2 ? 1.0f : 0.90f, true);
        float izqControl = c.x;
        /* (v1.80) the little cross that leaves it without a key (Rodolfo: «que se puedan eliminar atajos existentes y quedar sin tecla algunas
           cosas con un tachecito»), and to its left the arrow, always in their places */
        z.aspa = {c.x - 8.0f - 24.0f, c.y + 3.0f, 24.0f, 24.0f};
        if (it.borrable) {
          const bool hx = dentro && z.aspa.inside(mx_, my_);
          if (hx) mask9(z.aspa, 0, R(12.0f), 0.86f, 0.33f, 0.33f, 0.22f);
          icono({z.aspa.x + 6.0f, z.aspa.y + 6.0f, 12.0f, 12.0f}, icoCerrar_, hx ? 1.0f : ink[0], hx ? 0.55f : ink[1], hx ? 0.55f : ink[2], hx ? 1.0f : 0.55f);
          izqControl = z.aspa.x;
        }
        if (it.quitar) {
          const Rect r{c.x - 8.0f - 24.0f - 6.0f - 30.0f, c.y, 30.0f, 30.0f};
          z.subs.push_back(r);
          const bool hr = dentro && r.inside(mx_, my_);
          if (hr) mask9(r, 0, R(15.0f), 1.0f, 1.0f, 1.0f, 0.14f);
          text("\u21BA", r.x + 15.0f, r.y + 5.0f, 16.0f, ink[0], ink[1], ink[2], hr ? 1.0f : 0.65f, true);
          izqControl = r.x;
        }
        textoCabe(it.rotulo, izq, yr, 15.0f, izqControl - 14.0f - izq, ink[0], ink[1], ink[2], 1.0f);
        if (!it.nota.empty()) textoCabe(it.nota, izq, y + 34.0f, desktopControls ? 12.5f : 11.5f, izqControl - 14.0f - izq, dim[0], dim[1], dim[2], 0.85f);
        break;
      }
      case ItemPanel::Opciones: {
        if (it.tabs && !it.opciones.empty()) {
          /* (2.6.17) Fondos' own tabs (Rodolfo approved them in place of a list that «looked like a setting») and, with `badges`, its
             screens: from edge to edge, all the same width, and the set one's background slides to the new one. With the controller
             the tabs carry LB and RB at their ends, which is what changes them */
          const bool chips = !it.badges.empty(), shoulders = !chips && st_.pad;
          const float hBox = chips ? 32.0f : 38.0f, ends = shoulders ? 36.0f : 3.0f, outer = desktopControls ? 0.0f : 4.0f;
          const Rect caja{izq - outer, y + (h - hBox) * 0.5f, der - izq + 2.0f * outer, hBox};
          const float w = (caja.w - 2.0f * ends) / (float)it.opciones.size();
          if (desktopControls) mask9(caja, 1, kPushRadius, hex(pal_.ventana, 0), hex(pal_.ventana, 1), hex(pal_.ventana, 2), .95f);
          else mask9(caja, 0, R(6.0f), 0.17f, 0.175f, 0.21f, 0.98f);
          if (shoulders) {
            const float g = 16.0f;
            padGlyph(padGuideButton(pad::LB), caja.x + (ends - padGlyph(padGuideButton(pad::LB), 0.0f, 0.0f, g, false)) * 0.5f, caja.y + hBox * 0.5f, g);
            padGlyph(padGuideButton(pad::RB), caja.x + caja.w - ends + (ends - padGlyph(padGuideButton(pad::RB), 0.0f, 0.0f, g, false)) * 0.5f, caja.y + hBox * 0.5f, g);
          }
          if (it.elegido >= 0 && (size_t)it.elegido < it.opciones.size()) {
            const Rect o{caja.x + ends + anima(clv(13, kf), (float)it.elegido * w, 0.060f, 240.0f), caja.y + 3.0f, w, hBox - 6.0f};
            if (desktopControls) desktopField(o, 8, 0, true);
            else mask9(o, 0, R(5.0f), Hud::canal(pal_.suave, 0), Hud::canal(pal_.suave, 1), Hud::canal(pal_.suave, 2), 1.0f);
            if (!chips && !desktopControls) mask9({o.x + 12.0f, o.y + o.h - 3.0f, o.w - 24.0f, 2.0f}, 0, 1.0f, accent[0], accent[1], accent[2], 0.95f);
          }
          for (size_t k = 0; k < it.opciones.size(); k++) {
            const Rect o{caja.x + ends + (float)k * w, caja.y + 3.0f, w, hBox - 6.0f};
            z.subs.push_back(o);
            const bool puesta = (int)k == it.elegido, grey = k < it.estadosOpc.size() && it.estadosOpc[k] == 2, ho = dentro && !grey && o.inside(mx_, my_);
            const float ro = realce(clv(15, kf, k), ho && !puesta), rp = anima(clv(16, kf, k), puesta ? 1.0f : 0.0f, 0.060f);
            if (ro > 0.004f) mask9(o, 0, desktopControls ? 8.0f : R(5.0f), 1.0f, 1.0f, 1.0f, 0.08f * ro);
            const float lit = grey ? 0.30f : 0.66f + 0.34f * std::max(ro, rp), size = chips ? 13.0f : 14.5f;
            if (chips && k < it.badges.size() && !it.badges[k].empty()) {
              /* the tag and the name, together in the middle of their chip */
              const float wb = textWidth(it.badges[k], 10.5f) + 12.0f, room = o.w - 16.0f - wb - 7.0f;
              const float wn = std::min(room, textWidth(it.opciones[k], size)), x0 = o.x + (o.w - wb - 7.0f - wn) * 0.5f;
              const Rect tag{x0, o.y + (o.h - 17.0f) * 0.5f, wb, 17.0f};
              mask9(tag, 0, R(4.0f), accent[0], accent[1], accent[2], 0.16f + 0.14f * rp);
              text(it.badges[k], tag.x + tag.w * 0.5f, tag.y + 2.5f, 10.5f, std::min(1.0f, accent[0] + 0.22f), std::min(1.0f, accent[1] + 0.22f),
                   std::min(1.0f, accent[2] + 0.22f), lit, true);
              textoCabe(it.opciones[k], tag.x + wb + 7.0f, o.y + (o.h - size - 4.0f) * 0.5f, size, room, ink[0], ink[1], ink[2], lit);
            } else {
              if (puesta && !chips) fuente_ = hayBarlow_ ? 2 : 0;
              textoCabe(it.opciones[k], o.x + o.w * 0.5f, o.y + (o.h - size - 4.0f) * 0.5f, size, o.w - 12.0f, ink[0], ink[1], ink[2], lit, true);
              fuente_ = marco && hayBarlow_ ? 1 : 0;
            }
          }
          break;
        }
        /* (2.0) the cursor's: each one with its picture before its name */
        const float pic = it.cursores ? 26.0f : 0.0f;
        /* (2.7.5) frame generation's: the power button first, as wide as a multiplier's, and the multipliers lit only while on */
        const auto optionWidth = [&](size_t k) { return it.power && k == 0 ? 44.0f : textWidth(it.opciones[k], 13.5f) + 26.0f + pic; };
        const int litIndex = it.power ? (it.valor ? it.elegido : 0) : it.elegido;   /* the one under the sliding background */
        const float powerOn = it.power ? anima(clv(198, kf), it.valor ? 1.0f : 0.0f, 0.060f) : 1.0f;
        const float offRed[3] = {0.86f, 0.24f, 0.26f}, offRedLit[3] = {1.0f, 0.46f, 0.46f};
        float total = 6.0f;
        for (size_t k = 0; k < it.opciones.size(); k++) total += optionWidth(k);
        const float inner = desktopControls ? kPushHeight - 6.0f : 28.0f;
        const Rect caja{der - total, y + (desktopControls ? 11.0f : 10.0f), total, inner + 6.0f};
        textoCabe(it.rotulo, izq, y + 17.0f, 15.0f, caja.x - 14.0f - izq, ink[0], ink[1], ink[2], 1.0f);
        /* (3.0.44) one line under the choice saying what the chosen option does (the rest on hovering) */
        if (const std::string line = choiceLine(it); !line.empty())
          textoCabe(line, izq, y + 44.0f, 12.0f, der - izq, dim[0], dim[1], dim[2], 0.92f);
        if (desktopControls) mask9(caja, 1, 10, hex(pal_.ventana, 0), hex(pal_.ventana, 1), hex(pal_.ventana, 2), .95f);
        else mask9(caja, 0, R(17.0f), 0.17f, 0.175f, 0.21f, 0.98f);
        float ox = caja.x + 3.0f;
        /* (v1.18) the set one's background slides from the previous to the new one (and changes width on the way) */
        {
          float xe = -1.0f, we = 0.0f, xx = 3.0f;
          for (size_t k = 0; k < it.opciones.size(); k++) {
            const float w = optionWidth(k);
            if ((int)k == litIndex) xe = xx, we = w;
            xx += w;
          }
          if (xe >= 0.0f) {
            const Rect o{caja.x + anima(clv(13, kf), xe, 0.060f, 120.0f), caja.y + 3.0f, anima(clv(14, kf), we, 0.060f, 120.0f), inner};
            /* (v1.16) the set one, like vkDaedalus's: a lighter background and white letters, not the accent */
            if (desktopControls) desktopField(o, 8, 0, true);
            else if (marco) mask9(o, 0, R(14.0f), Hud::canal(pal_.suave, 0), Hud::canal(pal_.suave, 1), Hud::canal(pal_.suave, 2), 1.0f);
            else mask9(o, 0, R(14.0f), accent[0], accent[1], accent[2], 0.98f);
            /* off: the power button's background turns red */
            if (powerOn < 0.997f) mask9(o, 0, desktopControls ? 8.0f : R(14.0f), offRed[0] * 0.55f, offRed[1] * 0.55f, offRed[2] * 0.55f, 1.0f - powerOn);
          }
        }
        for (size_t k = 0; k < it.opciones.size(); k++) {
          const float w = optionWidth(k);
          const Rect o{ox, caja.y + 3.0f, w, inner};
          z.subs.push_back(o);
          const bool puesta = (int)k == litIndex && !(it.power && k == 0), grey = k < it.estadosOpc.size() && it.estadosOpc[k] == 2, ho = dentro && !grey && o.inside(mx_, my_);
          const float ro = realce(clv(15, kf, k), ho && !puesta), rp = anima(clv(16, kf, k), puesta ? 1.0f : 0.0f, 0.060f);
          if (ro > 0.004f) mask9(o, 0, desktopControls ? 8.0f : R(14.0f), 1.0f, 1.0f, 1.0f, 0.10f * ro);
          const bool sobreAc = puesta && !marco;
          if (it.cursores) {   /* its picture: the desktop's white arrow, the hub's in the mode's colour, the controller's round one */
            const Rect p{o.x + 12.0f, o.y + (inner - 20.0f) * 0.5f, 20.0f, 20.0f};
            const float lit = 0.75f + 0.25f * std::max(ro, rp);
            if (k == 2) {
              mask9({p.x + 1.0f, p.y + 1.0f, 18.0f, 18.0f}, 0, 9.0f, 0.0f, 0.0f, 0.0f, 0.45f * lit);
              mask9({p.x + 3.5f, p.y + 3.5f, 13.0f, 13.0f}, 0, 6.5f, 1.0f, 1.0f, 1.0f, 0.96f * lit);
              mask9({p.x + 7.0f, p.y + 7.0f, 6.0f, 6.0f}, 0, 3.0f, accent[0], accent[1], accent[2], lit);
            } else if (k == 0) {
              icono(p, icoPunteroBorde_, 0.03f, 0.035f, 0.05f, 0.95f * lit);
              icono(p, icoPuntero_, 1.0f, 1.0f, 1.0f, lit);
            } else {   /* the jewel: the shaded facet in the mode's colour, the lit one towards white (as cursor3d::draw) */
              const Rect q{p.x - 1.0f, p.y - 1.0f, 22.0f, 22.0f};
              icono(q, icoJoyaBorde_, 0.03f, 0.035f, 0.05f, 0.95f * lit);
              icono(q, icoJoya_, accent[0] * 0.80f, accent[1] * 0.80f, accent[2] * 0.80f, lit);
              float luz[3];
              for (int c = 0; c < 3; c++) luz[c] = std::min(1.0f, accent[c] * 1.30f + 0.30f * 0.55f * (1.0f - accent[c]));
              icono(q, icoJoyaLuz_, luz[0], luz[1], luz[2], lit);
            }
          }
          if (it.power && k == 0) {   /* the power icon: red while off, the hub's accent while on */
            float c[3];
            for (int i = 0; i < 3; i++) c[i] = mezcla(offRedLit[i], accent[i], powerOn);
            icono({o.x + (o.w - 18.0f) * 0.5f, o.y + (inner - 18.0f) * 0.5f, 18.0f, 18.0f}, icoEncender_, c[0], c[1], c[2], grey ? 0.35f : 0.88f + 0.12f * ro);
            ox += w;
            continue;
          }
          /* off, the multiplier kept says so, a little brighter than the others */
          const float kept = it.power && !it.valor && (int)k == it.elegido && !grey ? 0.12f : 0.0f;
          const bool readout = it.power && it.elegido < 0 && it.opciones.size() == 4 && k == 2;
          if (kept > 0.0f) mask9(o, 0, desktopControls ? 8.0f : R(14.0f), 1.0f, 1.0f, 1.0f, 0.06f);
          text(it.opciones[k], o.x + pic + (o.w - pic) * 0.5f, o.y + (inner - 17.0f) * 0.5f, 13.5f, sobreAc ? tinta[0] : ink[0], sobreAc ? tinta[1] : ink[1],
               sobreAc ? tinta[2] : ink[2], readout ? 1.0f : grey ? 0.30f : 0.70f + kept + 0.30f * std::max(ro, rp), true);
          ox += w;
        }
        break;
      }
      case ItemPanel::Texto: {
        /* (v1.15) the field: the label on the left and the box on the right. While typing, the accent's border and the
           cursor's line; what does not fit is scrolled so that the cursor is seen */
        /* the fields, in a column: the label has its third (and shrinks if it does not fit) */
        const float wRot = st_.unifiedGames ? -14.f : (der - izq) * 0.30f;
        if (wRot > 0) textoCabe(it.rotulo, izq, y + (h - 20.0f) * 0.5f, 15.0f, wRot, ink[0], ink[1], ink[2], 1.0f);
        const float cx0 = st_.unifiedGames ? z.caja.x+1 : izq + wRot + 14.0f;
        const Rect caja = st_.unifiedGames ? Rect{cx0,y+4,z.caja.w-2,h-8} :
                          Rect{cx0, y + (h - 32.0f) * 0.5f, der - cx0, 32.0f};
        z.subs.push_back(caja);
        const bool editando = it.cursor >= 0, hcaja = dentro && caja.inside(mx_, my_);
        if (desktopControls) desktopField(caja, kPushRadius, editando ? 1.0f : hcaja ? .55f : 0.0f);
        else {
          if (editando) mask9(caja, 0, R(9.0f), accent[0], accent[1], accent[2], 1.0f);
          else mask9(caja, 0, R(9.0f), 0.42f, 0.43f, 0.50f, hcaja ? 0.95f : 0.55f);
          mask9({caja.x + 1.5f, caja.y + 1.5f, caja.w - 3.0f, caja.h - 3.0f}, 0, R(8.0f), 0.10f, 0.105f, 0.13f, 1.0f);
        }
        Rect input = caja;
        if (st_.unifiedGames) {
          const float cx = caja.x+17, cy = caja.y+caja.h*.5f-1;
          mask9({cx-7,cy-7,13,13},0,6.5f,panelLight[0],panelLight[1],panelLight[2],1);
          mask9({cx-5,cy-5,9,9},0,4.5f,hex(pal_.ventana,0),hex(pal_.ventana,1),hex(pal_.ventana,2),1);
          for (int k=4;k<10;++k) solid(cx+k,cy+k,2,2,panelLight[0],panelLight[1],panelLight[2],1);
          input.x += 24;
          input.w -= 24;
          if (!it.valorTexto.empty()) {
            input.w -= 31;
            clearSearch_ = {caja.x+caja.w-33,caja.y,33,caja.h};
            icono({clearSearch_.x+10,cy-6,14,14},icoCerrar_,1,1,1,clearSearch_.inside(mx_,my_) ? 1 : .68f);
          }
        }
        const float tam = st_.unifiedGames ? 15.f : 13.5f, tx0 = input.x + 10.0f, util = input.w - 20.0f, ty = input.y + 7.5f;
        const std::string &t = it.valorTexto;
        if (t.empty() && !editando) {
          textoCabe(it.nota, tx0, ty, tam, util, dim[0], dim[1], dim[2], 0.50f);
        } else if (!editando) {
          textoCabe(t, tx0, ty, tam, util, ink[0], ink[1], ink[2], 0.95f);
        } else {
          drawEditingText(it, input, tam, accent, ink);
        }
        break;
      }
      case ItemPanel::Linea: {
        /* (v1.15) Steam's line, split in lines, and its Copiar button (just copied, green) */
        const float wCaja = anchoLinea(it);
        const Rect caja{izq, y + 4.0f, wCaja, h - 8.0f};
        mask9(caja, 0, R(9.0f), 0.10f, 0.105f, 0.13f, 1.0f);
        const bool vacia = it.valorTexto.empty();
        const std::vector<std::string> ls = renglones(vacia ? it.rotulo : it.valorTexto, 13.0f, wCaja - 20.0f);
        for (size_t k = 0; k < ls.size(); k++)
          text(ls[k], caja.x + 10.0f, caja.y + 7.0f + 19.0f * (float)k, 13.0f, vacia ? dim[0] : ink[0], vacia ? dim[1] : ink[1],
               vacia ? dim[2] : ink[2], vacia ? 0.70f : 0.95f);
        if (!it.nota.empty()) {
          const float wb = textWidth(it.nota, 12.5f) + 28.0f;
          const Rect b{der - wb, y + 6.0f, wb, 26.0f};
          z.subs.push_back(b);
          const bool hb = dentro && b.inside(mx_, my_);
          if (it.valor) mask9(b, 0, R(13.0f), 0.27f, 0.68f, 0.42f, 0.95f);
          else mask9(b, 0, R(13.0f), accent[0], accent[1], accent[2], hb ? 1.0f : 0.92f);
          text(it.nota, b.x + wb * 0.5f, b.y + 5.5f, 12.5f, it.valor ? 1.0f : tinta[0], it.valor ? 1.0f : tinta[1],
               it.valor ? 1.0f : tinta[2], 1.0f, true);
        }
        break;
      }
      case ItemPanel::Deslizador: {
        /* (3.0.22) the value's room is as wide as its text: «100 % · ahorra 22 %» ran over the track's end with a fixed 70 */
        const float cy = y + h * 0.5f, labelGap = 18.0f;
        const float valueRoom = std::max(70.0f, std::ceil(textWidth(it.valorTexto, 13.5f)) + (desktopControls ? 28.0f : 16.0f));
        float anchoPista = 220.0f;
        if (desktopControls || st_.neuralPassEditor || (st_.vistaFondos && st_.pestana == 6)) {
          const float labelRoom = std::ceil(textWidth(it.rotulo, 15.0f));
          const float resetRoom = it.fracDefecto >= 0.0f ? 45.0f : 0.0f;
          anchoPista = std::clamp(der - izq - valueRoom - labelGap - resetRoom - labelRoom, 56.0f, anchoPista);
        }
        z.pista = {der - valueRoom - anchoPista, cy - 2.0f, anchoPista, 4.0f};
        /* (v1.16, PR #1) the arrow to go back to the factory value, to the left of the track (like the shortcuts' one) */
        float izqControl = z.pista.x;
        if (it.fracDefecto >= 0.0f) {
          const Rect r{z.pista.x - 45.0f, cy - 15.0f, 30.0f, 30.0f};
          z.subs.push_back(r);
          const bool hr = dentro && r.inside(mx_, my_) && st_.arrastrando < 0;
          if (hr) mask9(r, 0, R(15.0f), 1.0f, 1.0f, 1.0f, 0.14f);
          text("\u21BA", r.x + 15.0f, r.y + 5.0f, 16.0f, ink[0], ink[1], ink[2], hr ? 1.0f : 0.65f, true);
          izqControl = r.x;
        }
        textoCabe(it.rotulo, izq, yr, 15.0f, izqControl - labelGap - izq, ink[0], ink[1], ink[2], 1.0f);
        if (!it.nota.empty())
          textoCabe(it.nota, izq, y + 34.0f, desktopControls ? 12.5f : 11.5f, izqControl - labelGap - izq, dim[0], dim[1], dim[2], 0.85f);
        const float f = std::max(0.0f, std::min(1.0f, it.frac));
        /* (v1.18) while dragging it, the knob goes with the mouse; if the value changes in another way (the go-back arrow,
           a key), it slides to it. With the mouse on the row or grabbed, it grows a little */
        const bool agarrada = (int)i == st_.arrastrando;
        const float fv = anima(clv(17, kf), f, agarrada ? 0.001f : 0.060f), kx = z.pista.x + fv * anchoPista;
        const float rk = (marco ? 7.0f : 9.0f) + 1.5f * realce(clv(18, kf), agarrada || (hov && st_.arrastrando < 0));
        if (desktopControls) {
          mask9({kx - rk - 4, cy - rk - 4, 2 * rk + 8, 2 * rk + 8}, 0, rk + 4, accent[0], accent[1], accent[2], agarrada || hov ? .32f : .14f);
          mask9({der - valueRoom + 14, cy - 13, valueRoom - 14, 26}, 1, 8, accent[0], accent[1], accent[2], .14f);
        }
        mask9(z.pista, 0, R(2.0f), 0.30f, 0.31f, 0.36f, 0.98f);
        mask9({z.pista.x, z.pista.y, kx - z.pista.x, 4.0f}, 0, R(2.0f), accent[0], accent[1], accent[2], 1.0f);
        /* the knob, round in vkDaedalus too (of 14) */
        mask9({kx - rk, cy - rk, 2.0f * rk, 2.0f * rk}, 0, rk, 0.97f, 0.97f, 0.99f, 1.0f);
        /* (v1.16, PR #1) while it is being dragged, the value of where the knob is; if not, the stored one as it is */
        const std::string valor = it.textoFraccion && (int)i == st_.arrastrando ? it.textoFraccion(f) : it.valorTexto;
        if (desktopControls)
          textoCabe(valor, der - (valueRoom - 14) / 2, cy - 9, 13.5f, valueRoom - 16, panelLight[0], panelLight[1], panelLight[2], 1, true);
        else text(valor, der - textWidth(valor, 13.5f), cy - 9.0f, 13.5f, ink[0], ink[1], ink[2], 0.95f);
        break;
      }
      case ItemPanel::Fila: {
        textoCabe(it.rotulo, izq, y + 11.0f, 14.5f, 220.0f, ink[0], ink[1], ink[2], 1.0f);
        textoCabe(it.valorTexto, izq + 230.0f, y + 12.0f, 13.0f, der - izq - 230.0f - (it.quitar ? 36.0f : 0.0f), dim[0], dim[1],
                  dim[2], 0.90f);
        if (it.quitar) {
          const Rect q{der - 28.0f, y + 7.0f, 28.0f, 28.0f};
          z.subs.push_back(q);
          const bool hq = dentro && q.inside(mx_, my_);
          if (hq) mask9(q, 0, R(14.0f), 1.0f, 1.0f, 1.0f, 0.14f);
          icono({q.x + 7.0f, q.y + 7.0f, 14.0f, 14.0f}, icoCerrar_, ink[0], ink[1], ink[2], hq ? 1.0f : 0.55f);
        }
        break;
      }
      case ItemPanel::Juego: {
        if (st_.unifiedGames) {
#include "desktop_home_hud.inc"
          if (i == 0 && shelfShown()) {
#include "desktop_shelf_hud.inc"
          }
          break;
        }
        /* a card: the cover (or, if Steam does not have it, a coloured tile with the initial), the name below and to its
           right the little 3D / 2D pill. The card is clicked and it starts; the little pill changes whether that game goes
           into 3D by itself. */
        const Rect cara{z.caja.x, y, z.caja.w, z.caja.w * 1.5f};
        /* (v1.16) inside a game, the other covers in grey and still: only that game's in colour */
        /* (v1.73) with the list running, the covers that pass under a still mouse do not light up and go out one after another */
        /* (1.98) with the controller, the cover with the focus is the one «under the mouse»; the mouse's own does not count */
        const bool padHere = st_.pad && st_.padHit == (int)HitPanelItem && st_.padItem == (int)i;
        const bool hov = (st_.pad ? padHere : hovFila) && !it.gris && !running;
        const float tenue = it.gris || it.notInstalled ? 0.40f : 1.0f;   /* (1.98) not installed: dim too, but it can be clicked */
        if (cara.y + 0.5f * cara.h > panelCuerpo_.y && cara.y + 0.5f * cara.h < panelCuerpo_.y + panelCuerpo_.h) coverBoxes_.push_back({(int)i, cara});
        /* (v1.18) the card tilts towards the mouse (Rodolfo: «una inclinacion de las tarjetas de juego hacia la posicion
           del mouse»): the side that has the mouse goes away, as if pressed there, up to 7 degrees sideways and 5 up and
           down; it grows (2 %; since v1.19, 5 %), the accent's frame comes out and a soft reflection where the mouse is.
           Everything comes and goes little by little (and the tilt follows the mouse with a little delay). Without
           animations, as before: only the frame */
        const float rc = realce(clv(20, kf), hov);
        float haciaX = hov ? std::max(-1.0f, std::min(1.0f, (mx_ - (cara.x + cara.w * 0.5f)) / (cara.w * 0.5f))) : 0.0f;
        float haciaY = hov ? std::max(-1.0f, std::min(1.0f, (my_ - (cara.y + cara.h * 0.5f)) / (cara.h * 0.5f))) : 0.0f;
        /* (1.98) and it tilts towards the face, when the camera follows it (Rodolfo: «en el modo 3d del mando aprovecha la cara para inclinar
           las portadas si no usas raton»): it turns to face whoever looks, as the covers at rest do; without a face, it stays flat */
        if (st_.pad) haciaX = padHere && st_.padHead ? std::max(-1.0f, std::min(1.0f, st_.padHeadX)) : 0.0f,
                     haciaY = padHere && st_.padHead ? std::max(-1.0f, std::min(1.0f, st_.padHeadY)) : 0.0f;
        /* (v1.19) only those of the games set to 3D (Rodolfo: «que solo esten animados los juegos marcados 3d, que los 2d
           no»): that of one in 2D stays still, with its frame on hovering and nothing else. If its switch is changed with
           the mouse on it, it comes and goes little by little, like the rest */
        /* (v1.25) in ShaderHub there is no 3D to mark (Rodolfo: «en el modo shaderhub quita el pill 3d, ahi no existe, ahi
           solo existe la profundidad»): without the little pill, and all are animated */
        const bool conChip = !st_.sin3D && !it.noChip;   /* (1.98) and not in another store's game */
        const float incl = anima(clv(25, kf), animar_ && (it.valor || !conChip) ? 1.0f : 0.0f, 0.090f);
        /* (v1.25) what is 2D, in the red of the uninstall buttons (Rodolfo: «change the border and 2d status pill of games
           to the same red shown in uninstall buttons», «remember to do it on performance mode, keep shaderhub one intact»):
           the frame of the card of a game in 2D and its little pill; in 3D, the mode's accent (blue, or the performance's
           amber). `pb`: where the knob is, from 0 (2D) to 1 (3D); the colour goes from one to the other with it */
        const float pb = anima(clv(23, kf), it.valor ? 1.0f : 0.0f, 0.060f);
        const float rojo2d[3] = {0.82f, 0.33f, 0.36f};
        /* (1.98) towards the face it glides on each screen frame (a small `rango`: the face comes some 60 times a second, the screen goes at
           165; with the mouse's it jumped to each new place and went in little steps) */
        const float rangoT = st_.pad ? 0.15f : 2.0f, tauT = st_.pad ? 0.14f : 0.090f;
        const float tx = anima(clv(21, kf), haciaX * incl, tauT, rangoT), ty = anima(clv(22, kf), haciaY * incl, tauT, rangoT);
        ImagenCpu carta{Rect{cara.x, cara.y + desplazY_, cara.w, cara.h},
                        Rect{panelCuerpo_.x, panelCuerpo_.y + desplazAntes, panelCuerpo_.w, panelCuerpo_.h}, nullptr, 0, 0, R(10.0f),
                        v_.size(), alfaGlobal_, it.gris || it.notInstalled};
        /* (v1.25) more tilt and larger (Rodolfo: «haz la inclinacion con el mouse mas notoria y el cuadro algo mas
           grande»): up to 11 degrees sideways and 8 up and down (before, 7 and 5), and it grows 8 % (before, 5; in v1.19,
           «haz un poco mas grandes las portadas de juego en la animacion», it went from 2 to 5) */
        carta.incY = tx * 0.192f, carta.incX = -ty * 0.140f;
        carta.escala = 1.0f + 0.08f * rc * incl;
        carta.filo = 3.0f, carta.filoAlfa = rc;
        /* (v1.72) and in 3D, the cover's own colour, as at rest (Rodolfo: «los colores de bordes de tus portadas en ese modo los define el
           juego, que en el tab normal de juegos tambien porfa, para estilo consistente, menos con los 2d, que siga el rojo») */
        const bool own = it.glow[0] + it.glow[1] + it.glow[2] > 0.0f;
        for (int k = 0; k < 3; k++) carta.filoColor[k] = conChip ? mezcla(rojo2d[k], own ? it.glow[k] : accent[k], pb) : own ? it.glow[k] : accent[k];
        carta.brilloX = 0.5f + 0.5f * tx, carta.brilloY = 0.5f + 0.5f * ty, carta.brillo = 0.17f * rc * incl;
        if (it.img && it.imgW > 0 && it.imgH > 0) {
          if (desktopStyle) {
            carta.radio = 10;
            // One diagonal reflection per hover. Reversing the pointer
            // continues from the current phase without an idle repaint loop.
            if (animar_ && incl > 0 && !it.notInstalled && !it.gris) {
              const float pass = anima(clv(421, kf), hov ? 1.f : 0.f, .24f, 1.f, 0.f);
              if (pass > 0 && pass < 1) carta.sheen = {-.24f + 1.63f * pass, .21f * rc * incl};
            }
          }
          /* (v1.16) with the interface rising, the cover rises with it */
          carta.px = it.img->data(), carta.w = it.imgW, carta.h = it.imgH;
          imagenes_.push_back(carta);
        } else {
          /* without a cover: the coloured tile, which tilts just the same; the initial, on top */
          unsigned semilla = 2166136261u;
          for (unsigned char ch : it.rotulo) semilla = (semilla ^ ch) * 16777619u;
          const float tono = (float)(semilla % 360u) / 60.0f, xq = 1.0f - std::fabs(std::fmod(tono, 2.0f) - 1.0f);
          float cr = 0.0f, cg = 0.0f, cb = 0.0f;
          switch ((int)tono) {
            case 0: cr = 1, cg = xq; break;
            case 1: cr = xq, cg = 1; break;
            case 2: cg = 1, cb = xq; break;
            case 3: cg = xq, cb = 1; break;
            case 4: cr = xq, cb = 1; break;
            default: cr = 1, cb = xq; break;
          }
          if (it.gris) cr = cg = cb = 0.15f;
          carta.lisa = true, carta.gris = false;
          carta.color[0] = 0.22f + 0.38f * cr, carta.color[1] = 0.20f + 0.34f * cg, carta.color[2] = 0.30f + 0.42f * cb;
          imagenes_.push_back(carta);
          size_t n = 0;
          nextCp(it.rotulo, n);
          text(it.rotulo.substr(0, n), cara.x + cara.w * 0.5f, cara.y + cara.h * 0.5f - 24.0f, 44.0f, 1.0f, 1.0f, 1.0f, 0.96f, true);
        }
        /* (1.98) in the mixed list, the store it comes from, at the top left of its cover (where the tilted card puts that corner) */
        if (it.store >= 0 && it.store < (int)st_.stores.size() && st_.stores.size() > 1) {
          const State::Store &t = st_.stores[(size_t)it.store];
          float sx = cara.x + 20.0f, sy = cara.y + 20.0f;
          ImagenCpu donde = carta;
          donde.caja.y -= desplazY_;
          proyecta(donde, sx, sy, &sx, &sy);
          const Rect b{sx - 14.0f, sy - 14.0f, 28.0f, 28.0f};
          mask9(b, 0, R(8.0f), 0.05f, 0.06f, 0.08f, 0.78f * tenue);
          if (t.icon && t.iconW > 0 && t.iconH > 0) {
            ImagenCpu im{Rect{b.x + 4.0f, b.y + 4.0f + desplazY_, 20.0f, 20.0f}, carta.recorte, t.icon->data(), t.iconW, t.iconH, 0.0f, v_.size(),
                         alfaGlobal_ * tenue, it.gris};
            imagenes_.push_back(im);
          } else if (!t.name.empty()) {
            text(t.name.substr(0, 1), b.x + 14.0f, b.y + 7.0f, 13.0f, 1.0f, 1.0f, 1.0f, 0.95f * tenue, true);
          }
        }
        /* (1.98) installing it: a bar along its foot; and the word of what a click does («Instalar») or of how it goes */
        if (it.progress >= 0.0f || (!it.overlay.empty() && (it.overlayAlways || hov))) {
          ImagenCpu donde = carta;
          donde.caja.y -= desplazY_;
          if (it.progress >= 0.0f) {
            float bx = cara.x + cara.w * 0.5f, by = cara.y + cara.h - 14.0f;
            proyecta(donde, bx, by, &bx, &by);
            const float bw = cara.w - 24.0f;
            const Rect track{bx - bw * 0.5f, by - 3.0f, bw, 6.0f};
            mask9(track, 0, R(3.0f), 0.0f, 0.0f, 0.0f, 0.70f);
            mask9({track.x, track.y, std::max(6.0f, track.w * std::min(1.0f, it.progress / 100.0f)), track.h}, 0, R(3.0f), accent[0], accent[1], accent[2], 0.95f);
          }
          if (!it.overlay.empty()) {
            float ox = cara.x + cara.w * 0.5f, oy = cara.y + cara.h * 0.5f;
            proyecta(donde, ox, oy, &ox, &oy);
            const float tw = textWidth(it.overlay, 14.0f) + 28.0f;
            mask9({ox - tw * 0.5f, oy - 17.0f, tw, 34.0f}, 0, R(17.0f), 0.04f, 0.05f, 0.07f, 0.86f);
            text(it.overlay, ox, oy - 8.0f, 14.0f, 1.0f, 1.0f, 1.0f, 0.97f, true);
          }
        }
        /* the name, cut to what fits, and to its right the 2D | 3D switch (v0.91): the knob on the left is 2D (off), on the
           right 3D (on), with the two letters inside */
        const Rect chip{cara.x + cara.w - 58.0f, cara.y + cara.h + 8.0f, 58.0f, 24.0f};
        z.subs.push_back(conChip ? chip : Rect{-1e6f, -1e6f, 0.0f, 0.0f});   /* it is still sub 1, even if it is not seen */
        std::string nombre = it.rotulo;
        const float cabeN = cara.w - (conChip ? 66.0f : 6.0f);
        const auto previousFace = fuente_;
        if (desktopStyle && hayBarlow_) fuente_ = 2;
        const float titleSize = desktopStyle && cabeN >= 96 ? 15.0f : 13.0f;
        if (textWidth(nombre, titleSize) > cabeN) {
          std::string corto;
          size_t k = 0;
          while (k < nombre.size()) {
            const size_t antes = k;
            nextCp(nombre, k);
            if (textWidth(corto + nombre.substr(antes, k - antes) + "..", titleSize) > cabeN) break;
            corto += nombre.substr(antes, k - antes);
          }
          nombre = corto + "..";
        }
        text(nombre, cara.x + 2.0f, cara.y + cara.h + 13.0f, titleSize, ink[0], ink[1], ink[2], (0.90f + 0.10f * rc) * tenue);
        fuente_ = previousFace;
        if (conChip) {
        const bool hc2 = dentro && chip.inside(mx_, my_) && !it.gris;
        /* (v1.18) the knob slides from one side to the other and the background goes from one colour to the other with it:
           (v1.25) from the 2D's red (before, a grey) to the 3D's accent */
        const float rchip = realce(clv(24, kf), hc2);
        mask9(chip, 0, R(12.0f), mezcla(rojo2d[0], accent[0], pb), mezcla(rojo2d[1], accent[1], pb), mezcla(rojo2d[2], accent[2], pb),
              (0.92f + 0.08f * rchip) * tenue);
        const Rect bola{chip.x + 2.0f + pb * (chip.w - 24.0f), chip.y + 2.0f, 20.0f, 20.0f};
        mask9(bola, 0, R(10.0f), 0.97f, 0.97f, 0.99f, tenue);
        /* the letter of what is set goes on the knob; the other, faint, in the gap it leaves (v0.92: both at the same
           height and the knob 2 px from each border; before, there were 3 above and 1 below) */
        text(it.valor ? "3D" : "2D", bola.x + bola.w * 0.5f, chip.y + 6.0f, 10.5f, 0.12f, 0.12f, 0.16f, tenue, true);
        text(it.valor ? "2D" : "3D", it.valor ? chip.x + 19.0f : chip.x + chip.w - 19.0f, chip.y + 6.0f, 10.5f, 1.0f, 1.0f, 1.0f, 0.70f * tenue, true);
        }
        /* (v1.15) on hovering, at the top right of the cover, the gear of its integrations (Rodolfo:
          «un engranaje que aparezca al pasar el mouse donde te puse en la foto»). It is sub 2 */
        /* (v1.18) and to its left that of its ReShade effects (Rodolfo: «Add a shaders icon to each game on the games
           tab»), sub 3. Each one comes out if it has its help: inside a game, the gear does not (Integraciones goes in
           grey) and the effects do, in that game's */
        /* (v1.18) they come and go with the card's highlight, and go where their place falls on the tilted card */
        if (!it.ayudas.empty()) z.gear = {cara.x + cara.w - 44.0f, cara.y + 2.0f, 42.0f, 42.0f};   /* (v1.77) where its gear is, or will be on hovering */
        if ((hov || rc > 0.004f) && !it.ayudas.empty()) {
          auto boton = [&](const Rect &b0, const Rect &ico, int cual, float seen, bool shieldOn = false) {
            const bool hb = hov && dentro && b0.inside(mx_, my_);
            const float rb = realce(clv(25 + cual, kf), hb);
            float sx = b0.x + b0.w * 0.5f, sy = b0.y + b0.h * 0.5f;
            ImagenCpu donde = carta;
            donde.caja.y -= desplazY_;   /* the card already carries what the interface rises; the squares carry it apart */
            proyecta(donde, sx, sy, &sx, &sy);
            const Rect b{sx - b0.w * 0.5f, sy - b0.h * 0.5f, b0.w, b0.h};
            mask9(b, 0, R(15.0f), 0.0f, 0.0f, 0.0f, (0.66f + 0.22f * rb) * rc * seen);
            if (rb > 0.004f) mask9({b.x - 1.0f, b.y - 1.0f, b.w + 2.0f, b.h + 2.0f}, 0, R(16.0f), accent[0], accent[1], accent[2], 0.55f * rb * rc * seen);
            const bool gold = cual == 3 && it.favourite;
            const float r = cual == 4 ? (shieldOn ? 0.27f : 0.58f) : 1.0f;
            const float g = cual == 4 ? (shieldOn ? 0.59f : 0.60f) : gold ? 0.80f : 1.0f;
            const float blue = cual == 4 ? (shieldOn ? 1.0f : 0.63f) : gold ? 0.30f : 1.0f;
            icono({b.x + 6.0f, b.y + 6.0f, 18.0f, 18.0f}, ico, r, g, blue,
                  (cual == 3 && !gold ? 0.60f + 0.40f * rb : 0.88f + 0.12f * rb) * rc * seen);
          };
          /* (v1.75) only the gear is in sight, at the top right. The others (the star, lit if it is a favourite; the effects; and the eye, which
             hides the game or brings it back) come out of it, downwards, while the mouse is on it or on them. Rodolfo: «en la herramienta de
             settings», «que el hover ahi muestre los otros botones, hacia abajo», «si, solo el engranaje al frente». Subs: 2 the gear, 3 the
             effects, 4 the eye, 5 the star, 6 the shield */
          const Rect gone{-1e6f, -1e6f, 0.0f, 0.0f};
          const Rect eng{cara.x + cara.w - 38.0f, cara.y + 8.0f, 30.0f, 30.0f};
          const bool conEng = !it.ayudas[0].empty(), conEf = it.ayudas.size() > 1 && !it.ayudas[1].empty();
          const bool withEye = it.ayudas.size() > 2 && !it.ayudas[2].empty(), withStar = it.ayudas.size() > 3 && !it.ayudas[3].empty();
          const bool withShield = conEng && static_cast<bool>(it.viewerEffects);
          const int below = withShield + withStar + conEf + withEye;
          const Rect column{eng.x - 6.0f, eng.y - 6.0f, 42.0f, 42.0f + 36.0f * (float)below};
          if (hov && conEng && below > 0 && eng.inside(mx_, my_)) gearOpen_ = kf;
          else if (gearOpen_ == kf && !(hov && column.inside(mx_, my_))) gearOpen_ = 0;
          if (gearOpen_ == kf) z.gear = column;
          const bool open = gearOpen_ == kf || !conEng;   /* without a gear (inside a game), what there is goes in its place */
          const float out = conEng ? anima(clv(41, kf), open ? 1.0f : 0.0f, 0.060f) : 1.0f;
          float down = conEng ? 36.0f : 0.0f;
          auto place = [&](bool there) {
            const Rect r = there ? Rect{eng.x, eng.y + down * out, 30.0f, 30.0f} : gone;
            if (there) down += 36.0f;
            return r;
          };
          const Rect shieldBox = place(withShield), starBox = place(withStar), efx = place(conEf), eyeBox = place(withEye);
          if (hov) {
            z.subs.push_back(conEng ? eng : gone);
            z.subs.push_back(conEf && open ? efx : gone);
            z.subs.push_back(withEye && open ? eyeBox : gone);
            z.subs.push_back(withStar && open ? starBox : gone);
            z.subs.push_back(withShield && open ? shieldBox : gone);
          }
          if (withEye && out > 0.01f) boton(eyeBox, it.hidden ? icoEye_ : icoEyeShut_, 2, out);
          if (conEf && out > 0.01f) boton(efx, icoEfectos_, 1, out);
          if (withStar && out > 0.01f) boton(starBox, icoStar_, 3, out);
          if (withShield && out > 0.01f) boton(shieldBox, settingsIcons_[settingssections::Smoke], 4, out, it.viewerEffects());
          if (conEng) boton(eng, icoEngranaje_, 0, 1.0f);
        }
        break;
      }
    }
  }
  alfaGlobal_ = alfaFilas;
  // The D-pad moves between complete effects. Highlight the source and put the
  // insertion line on the near edge of the destination, even with a long expanded group.
  if (st_.padOrder.effect >= 0 && (size_t)st_.padOrder.effect < st_.items.size()) {
    const int source = st_.padOrder.effect;
    int slot = 0;
    for (size_t i = 0; i < zonas_.size() && i < st_.items.size(); ++i) {
      if (!st_.items[i].arrastrable) continue;
      const Rect &r = zonas_[i].caja;
      if (r.w > 0.0f && (int)i == source) mask9(r, 1, 6.0f, accent[0], accent[1], accent[2], 0.20f);
      if (slot++ == st_.padOrder.slot && r.w > 0.0f && (int)i != source) {
        const float y = r.y + ((int)i > source ? r.h : 0.0f);
        mask9({r.x + 5.0f, y - 1.5f, r.w - 10.0f, 3.0f}, 0, 1.5f, accent[0], accent[1], accent[2], 1.0f);
      }
    }
  }
  /* (v1.18) while an effect is dragged by its handle: its block (the header and its settings) in the accent and a line
     where it would fall */
  if (st_.moviendoFila >= 0 && (size_t)st_.moviendoFila < st_.items.size()) {
    const int bl = st_.items[(size_t)st_.moviendoFila].bloque;
    std::vector<size_t> cabezas;
    for (size_t i = 0; i < st_.items.size() && i < zonas_.size(); i++) {
      if (st_.items[i].bloque == bl && zonas_[i].caja.w > 0.0f) {
        const Rect &c = zonas_[i].caja;
        mask9({c.x, c.y + 1.0f, c.w, c.h - 2.0f}, 1, 6.0f, accent[0], accent[1], accent[2], 0.14f);
      }
      if (st_.items[i].arrastrable && (int)i != st_.moviendoFila) cabezas.push_back(i);
    }
    const int k = destinoFila();
    if (k >= 0 && !cabezas.empty()) {
      /* on top of header k (of those left), or below the last row of the last block */
      float yRaya = 0.0f, xRaya = 0.0f, wRaya = 0.0f;
      if ((size_t)k < cabezas.size()) {
        const Rect &c = zonas_[cabezas[(size_t)k]].caja;
        yRaya = c.y, xRaya = c.x, wRaya = c.w;
      } else {
        const int ultimo = st_.items[cabezas.back()].bloque;
        for (size_t i = 0; i < st_.items.size() && i < zonas_.size(); i++)
          if (st_.items[i].bloque == ultimo && zonas_[i].caja.w > 0.0f) {
            const Rect &c = zonas_[i].caja;
            yRaya = std::max(yRaya, c.y + c.h), xRaya = c.x, wRaya = c.w;
          }
      }
      if (wRaya > 0.0f) mask9({xRaya + 4.0f, yRaya - 1.5f, wRaya - 8.0f, 3.0f}, 0, 1.5f, accent[0], accent[1], accent[2], 1.0f);
    }
  }
  hayRecorte_ = false;
  alfaGlobal_ = alfaAntes, desplazY_ = desplazAntes;   /* (v1.18) the rest, without the contents coming in */
  /* (v1.18) The edges of the scrolling list, blurred (Rodolfo: «que los bordes de las secciones en el area donde puedes
     hacer scroll no se corten a secas y el borde este un poco difuminado»): where there is list left to see, above or
     below, the rows do not end in a straight cut but melt into the card's background over 28 points. They are strips of one
     point of the background's colour, opaque at the edge and lighter and lighter inwards. Each side comes out according to
     what is left to scroll (whole from 24 points): with the list at the very top there is no veil above, nor below at the
     end */
  if (tope > 0.5f) {
    const float altoVelo = std::min(28.0f, panelCuerpo_.h * 0.25f);
    const int tiras = std::max(1, (int)std::lround(altoVelo));
    const float fr = marco ? hex(pal_.tarjeta, 0) : 0.0f, fg = marco ? hex(pal_.tarjeta, 1) : 0.0f, fb = marco ? hex(pal_.tarjeta, 2) : 0.0f;
    const float corrV = std::max(0.0f, std::min(tope, corr));
    const float arribaV = std::min(1.0f, corrV / 24.0f), abajoV = std::min(1.0f, (tope - corrV) / 24.0f);
    for (int k = 0; k < tiras; k++) {
      /* from 1 at the edge to 0 inwards, with the smooth curve at both ends */
      const float u = 1.0f - ((float)k + 0.5f) / (float)tiras, al = u * u * (3.0f - 2.0f * u);
      const float h1 = altoVelo / (float)tiras;
      if (arribaV > 0.004f) solid(panelCuerpo_.x, panelCuerpo_.y + (float)k * h1, panelCuerpo_.w, h1, fr, fg, fb, al * arribaV);
      if (abajoV > 0.004f)
        solid(panelCuerpo_.x, panelCuerpo_.y + panelCuerpo_.h - (float)(k + 1) * h1, panelCuerpo_.w, h1, fr, fg, fb, al * abajoV);
    }
  }
  if (dentro && !st_.menuIdioma && st_.desplegado < 0 && st_.arrastrando < 0)   /* (v1.16, PR #1) while dragging, without help on top; (v1.16) nor with an open drop-down */
    for (size_t i = 0; i < st_.items.size() && i < zonas_.size(); i++) {
      const ItemPanel &it = st_.items[i];
      const ZonaItem &z = zonas_[i];
      if (z.caja.w <= 0.0f || !z.caja.inside(mx_, my_) || (i < rowFocus_.size() && rowFocus_[i] < 0.5f)) continue;   /* (3.0.56) not a faded one's */
      if (it.tipo == ItemPanel::Opciones && !it.ayudas.empty())
        for (size_t k = 0; k < z.subs.size() && k < it.ayudas.size(); k++)
          if (z.subs[k].inside(mx_, my_)) ayudaRaton = it.ayudas[k];
      /* (v1.15) a cover's gear: its help goes in ayudas[0] */
      if (it.tipo == ItemPanel::Juego && running) break;
      if (it.tipo == ItemPanel::Juego && z.subs.size() > 1 && z.subs[1].w > 0.0f) helpX0 = z.subs[1].x - 6.0f, helpX1 = z.subs[1].x + 36.0f;   /* (v1.75) */
      if (it.tipo == ItemPanel::Juego && z.subs.size() > 1 && !it.ayudas.empty() && z.subs[1].inside(mx_, my_))
        ayudaRaton = it.ayudas[0];
      if (it.tipo == ItemPanel::Juego && z.subs.size() > 2 && it.ayudas.size() > 1 && z.subs[2].inside(mx_, my_))
        ayudaRaton = it.ayudas[1];   /* (v1.18) the effects' one */
      if (it.tipo == ItemPanel::Juego && z.subs.size() > 3 && it.ayudas.size() > 2 && z.subs[3].inside(mx_, my_))
        ayudaRaton = it.ayudas[2];   /* (v1.74) the eye's */
      if (it.tipo == ItemPanel::Juego && z.subs.size() > 4 && it.ayudas.size() > 3 && z.subs[4].inside(mx_, my_))
        ayudaRaton = it.ayudas[3];   /* (v1.75) the star's */
      if (it.tipo == ItemPanel::Juego && z.subs.size() > 5 && it.viewerEffects && z.subs[5].inside(mx_, my_))
        ayudaRaton = std::string(idioma::tr(it.viewerEffects() ? "Escudo anticheat · Solo visor" : "Escudo anticheat · Desactivado")) +
                     " · " + idioma::tr("Se aplica al volver a abrir el juego");
      /* (v1.16, PR #1) a slider's arrow: which value it goes back to */
      if (it.tipo == ItemPanel::Deslizador && it.textoFraccion && it.fracDefecto >= 0.0f && !z.subs.empty() && z.subs[0].inside(mx_, my_))
        ayudaRaton = idioma::trf("Volver a {}", {it.textoFraccion(it.fracDefecto)});
      if (ayudaRaton.empty()) ayudaRaton = it.ayuda;
      break;
    }
  /* the bar on the right, only if there is more list than box. (v1.61, Noa3's PR #5) The thumb goes where the list really is
     (`st_.corrida`), not where the animation is: held with the mouse it has to follow the cursor and not lag behind. The area it is
     taken by is wider than the thumb, so that it is easy to take, and a click on the track takes the list there */
  // The visible index owns the edge, including its hit area during a side change.
  const int indexCount = categoryPage ? 0 : (int)letters_.size();
  if (tope > 0.0f && !indexCount && (!marco || st_.unifiedGames)) {
    const float largo = std::max(30.0f, panelCuerpo_.h * panelCuerpo_.h / contenidoAlto_);
    const float der = panelCuerpo_.x + panelCuerpo_.w;
    const float corrV = std::max(0.0f, std::min(tope, st_.corrida));
    const float sy = panelCuerpo_.y + (panelCuerpo_.h - largo) * (corrV / tope);
    // Keep the conventional drag handle for unindexed lists such as Recent.
    const bool barLeft = marco && st_.unifiedGames && gutterLeft_;
    panelScrollPulgar_ = {barLeft ? panelCuerpo_.x + 3.0f : der - 9.0f, sy, 6.0f, largo};
    panelScrollCaja_ = {barLeft ? panelCuerpo_.x : der - 16.0f, panelCuerpo_.y, 16.0f, panelCuerpo_.h};
    panelScrollTope_ = tope;
    mask9(panelScrollPulgar_, 0, 3.0f, 1.0f, 1.0f, 1.0f, 0.30f * (marco && st_.unifiedGames ? gutterFade_ : 1.0f));
  }
  /* (v1.74) the strip of letters, outside the section's edge: the one the list is at in the accent, and around the mouse a wave that
     takes them out and enlarges them, as in the Niagara launcher. On pressing or dragging, the list goes to that letter. (v1.77) On the side
     the mouse is nearer to, fading from one to the other (Rodolfo: «que la barra se mueva al extremo mas cercano al puntero»); and under it, the
     button that turns on and off scrolling with the mouse near the edges (v1.76) */
  lettersBox_ = edgeBox_ = {-10.0f, -10.0f, 0.0f, 0.0f};
  /* (v1.89) in halves, the strip goes between the two, and the button on the other's outer side */
  const bool fixedLeft = gamesHalf_.on && st_.gamesRight;
  const bool withEdge = marco && tope > 0.0f && pane == 0 && !enColumna();
  if (!letters_.empty() || withEdge) {
    if (!gamesHalf_.on) stripSide();
    const bool inGutter = gutter_.w > 0.0f && !gamesHalf_.on;   /* (3.1) in the card's own gutter */
    const bool onLeft = gamesHalf_.on ? fixedLeft : inGutter ? gutter_.x + 0.5f * gutter_.w < panelCuerpo_.x + 0.5f * panelCuerpo_.w : stripLeft_ && panelCuerpo_.x - 74.0f > panelCaja_.x;
    const float toRight = gamesHalf_.on || inGutter ? (onLeft ? 0.0f : 1.0f) : anima(clv(74), onLeft ? 0.0f : 1.0f, 0.070f);
    const int n = indexCount;
    const bool index = settingsIndex();   /* (3.0.56) Ajustes' sections: icons, further apart than letters */
    const float most = index ? settingsindex::kStep : games::kStep;
    const float step = games::stripStep(n, panelCuerpo_.h, most), y0 = panelCuerpo_.y + games::stripY(0, n, panelCuerpo_.h, most) - 0.5f * step;
    int here = 0;
    for (int k = 0; k < n; k++)
      if (letters_[(size_t)k].y <= corr + 40.0f && (!st_.unifiedGames || k == 0 ||
          letters_[(size_t)k].y != letters_[(size_t)k-1].y)) here = k;
    /* (3.0.56) Ajustes' index: the section in focus (settingsAt_, worked out before the rows), its icon in the accent going to the next one
       as its rows come into focus */
    if (index && n > 0) {
      here = std::max(0, std::min(n - 1, settingsindex::here(settingsAt_)));
      st_.settingsHere = letters_[(size_t)here].text;
    }
    /* (1.98) with the controller's carousel, the letter of the one in front, and marked: larger, in the accent, on a light that slides to it */
    /* (3.0.56) Ajustes' index has no light: its section in focus is its icon in the accent, a little larger, as Juegos' letter. Rodolfo:
       «pero si pintas el icono del tono de acento quita el círculo» */
    const bool carousel = st_.padCarousel && !st_.padCarouselLetter.empty();
    if (carousel)
      for (int k = 0; k < n; k++)
        if (letters_[(size_t)k].text == st_.padCarouselLetter) here = k;
    auto side = [&](bool left, float seen) {
      if (seen < 0.01f) return;
      const bool live = left == onLeft;   /* the one it is going to: what is clicked is there */
      /* (3.1) in the gutter: its middle, and the wave that enlarges them under the mouse goes towards the list, never out of the card */
      const float x = inGutter ? gutter_.x + 0.5f * gutter_.w : left ? panelCuerpo_.x - 34.0f : panelCuerpo_.x + panelCuerpo_.w + 34.0f;
      const float out = inGutter ? (left ? 14.0f : -14.0f) : left ? -34.0f : 34.0f;
      if (inGutter && live && !st_.unifiedGames && (n > 0 || (withEdge && !settingsHome && !categoryPage && !(desktopControls && st_.pestana == 2)))) {   /* the gutter's ground: a little darker than the card, rounded, a soft shadow inside */
        mask9(gutter_, 1, 10.0f, 0.0f, 0.0f, 0.0f, 0.20f * seen);
        mask9({gutter_.x + 1.0f, gutter_.y + 1.0f, gutter_.w - 2.0f, 6.0f}, 0, 3.0f, 0.0f, 0.0f, 0.0f, 0.16f * seen);
        mask9({left ? gutter_.x + 1.0f : gutter_.x + gutter_.w - 4.0f, gutter_.y + 6.0f, 3.0f, gutter_.h - 12.0f}, 0, 1.5f, 0.0f, 0.0f, 0.0f, 0.10f * seen);
      }
      if (n > 0) {
        const Rect box = inGutter ? Rect{left ? gutter_.x : gutter_.x - 40.0f, y0 - 8.0f, gutter_.w + 40.0f, step * (float)n + 16.0f}
                                  : Rect{left ? x - 66.0f : x - 20.0f, y0 - 8.0f, 86.0f, step * (float)n + 16.0f};
        if (live) lettersBox_ = st_.unifiedGames ? Rect{gutter_.x,box.y,gutter_.w,box.h} : box;
        const float w = anima(clv(75, left ? 2 : 1), live && box.inside(mx_, my_) ? 1.0f : 0.0f, 0.070f), fit = std::min(1.0f, step / 17.0f);
        if (carousel && live) {
          const float yl = anima(clv(78), panelCuerpo_.y + games::stripY(here, n, panelCuerpo_.h), 0.060f, 400.0f), d = 34.0f * std::max(0.8f, fit);
          mask9({x - 0.5f * d, yl - 0.5f * d, d, d}, 0, 0.5f * d, accent[0], accent[1], accent[2], 0.30f * seen);
          mask9({x - 0.5f * d - 3.0f, yl - 0.5f * d - 3.0f, d + 6.0f, d + 6.0f}, 2, 0.5f * d + 3.0f, accent[0], accent[1], accent[2], 0.55f * seen);
        }
        for (int k = 0; k < n; k++) {
          const float y = panelCuerpo_.y + games::stripY(k, n, panelCuerpo_.h, most), near = w * games::wave(y - my_);
          const float lit = index ? settingsindex::weight(settingsAt_, k) : k == here ? 1.0f : 0.0f;
          const bool library = desktopStyle && !index && !carousel;
          const float size = (index ? 16.0f + 6.0f * lit + 6.0f * near : carousel ? (lit > 0.0f ? 22.0f : 14.0f)
                              : library ? 15.0f + 3.0f * lit + 8.0f * near : 13.0f + 13.0f * near) * fit;
          const float alpha = seen * std::min(1.0f, index ? 0.60f + 0.40f * lit + 0.40f * near : carousel ? 0.62f + 0.38f * lit
                                             : (library ? .72f : .42f) + .50f * lit + .58f * near);
          if (library && lit > 0)
            panelGlow({x + out * near - 18, y - step / 2, 36, step}, .32f * seen);
          /* (3.0.56) the section under the pointer says its whole name */
          if (index && live && box.inside(mx_, my_) && games::stripAt(my_ - panelCuerpo_.y, n, panelCuerpo_.h, most) == k) ayudaRaton = letters_[(size_t)k].name;
          /* (1.98) on the carousel's light, white. (3.0.56) Ajustes' index: the section in focus in the accent, as Juegos' letter is, crossing
             over with the fading. Rodolfo: «pintar el icono de azul como en el de juegos también sirve» */
          const float onPill = index ? settingsindex::weight(settingsAt_, k) : carousel ? 0.0f : lit;
          const float cr = mezcla(ink[0], accent[0], onPill), cg = mezcla(ink[1], accent[1], onPill), cb = mezcla(ink[2], accent[2], onPill);
          const std::string &t = letters_[(size_t)k].text;
          if (const Letter &l = letters_[(size_t)k]; l.icon >= 0 && l.icon < 16) {   /* (3.0.56) a section of Ajustes: its icon */
            const float is = size + 4.0f;
            icono({x + out * near - 0.5f * is, y - 0.5f * is, is, is}, settingsIcons_[l.icon], cr, cg, cb, alpha);
            if (l.notice > 0)   /* its notices stay in sight, as on its heading */
              mask9({x + out * near + 0.5f * is - 3.0f, y - 0.5f * is - 2.0f, 6.0f, 6.0f}, 0, 3.0f, l.notice == 2 ? 0.93f : 0.96f, l.notice == 2 ? 0.40f : 0.71f,
                    l.notice == 2 ? 0.36f : 0.30f, seen);
          } else if (t == "*" || t == "!")   /* (v1.75) the top (favourites and recent) and the hidden ones */
            icono({x + out * near - 0.5f * size - 1.0f, y - 0.5f * size - 1.0f, size + 2.0f, size + 2.0f}, t == "*" ? icoStar_ : icoEyeShut_, cr, cg, cb, alpha);
          else
            text(t, x + out * near, y - 0.62f * size, size, cr, cg, cb, alpha, true);
        }
      }
      if (withEdge) {
        const Rect box{x - 14.0f, panelCuerpo_.y + panelCuerpo_.h + 8.0f, 28.0f, 28.0f};   /* (3.1) in the gutter's column: inside the card */
        if (live) edgeBox_ = box;
        const bool he = live && box.inside(mx_, my_);
        const float re = realce(clv(76, left ? 2 : 1), he), on = anima(clv(77), st_.edgeScroll ? 1.0f : 0.0f, 0.060f);
        mask9(box, 0, R(14.0f), mezcla(1.0f, accent[0], on), mezcla(1.0f, accent[1], on), mezcla(1.0f, accent[2], on), (0.06f + 0.12f * on + 0.08f * re) * seen);
        icono({box.x + 5.0f, box.y + 5.0f, 18.0f, 18.0f}, icoEdge_, mezcla(ink[0], accent[0], on), mezcla(ink[1], accent[1], on), mezcla(ink[2], accent[2], on), (0.45f + 0.45f * on + 0.10f * re) * seen);
        if (he) ayudaRaton = idioma::tr(st_.edgeScroll ? "La lista corre al acercar el puntero a su borde. Pulsa para quitarlo (la rueda sigue)" : "La lista corre solo con la rueda. Pulsa para que corra al acercar el puntero a su borde");
      }
    };
    /* (3.1) in the gutter, its fade when it changes side */
    side(false, toRight * (inGutter ? gutterFade_ : 1.0f));
    side(true, (1.0f - toRight) * (inGutter ? gutterFade_ : 1.0f));
  }
  if (pane == 1) swapHalves();
  }
  /* the footer; (3.1) its right end leaves room for the gutter's button, which is now inside the card */
  solid(pieCaja.x + 20.0f, pieCaja.y + 2.0f, pieCaja.w - 40.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.08f);
  if (edgeBox_.w > 0.0f && edgeBox_.x > pieCaja.x + pieCaja.w * 0.5f) pieCaja.w = std::max(200.0f, edgeBox_.x - 8.0f - pieCaja.x + 28.0f);
  else if (edgeBox_.w > 0.0f && edgeBox_.x < pieCaja.x + 60.0f) {
    const float right = pieCaja.x + pieCaja.w;
    pieCaja.x = edgeBox_.x + edgeBox_.w + 8.0f - 28.0f, pieCaja.w = right - pieCaja.x;
  }
  constexpr std::string_view versionPrefix = "SpatialHub ";
  const std::string shaderVersion = st_.version.compare(0, versionPrefix.size(), versionPrefix) == 0
      ? std::string(st_.productName()) + " " + st_.version.substr(versionPrefix.size()) : std::string{};
  const std::string &version = shaderVersion.empty() ? st_.version : shaderVersion;
  const float versionWidth = textWidth(version, 12.0f);
  float pieMax = pieCaja.w - 56.0f - versionWidth - 20.0f;
  /* (v1.14) in the Juegos tab, in the middle: Steam's parameter and its Copiar button (just copied, in green and saying
     «Copiado» for a moment); the footer's sentence stays on its left */
  panelCopiar_ = {-10.0f, -10.0f, 0.0f, 0.0f};
  if (gamesHalf_.on) solid(gamesHalf_.foot.x + 20.0f, gamesHalf_.foot.y + 2.0f, gamesHalf_.foot.w - 40.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.08f);
  if (!st_.pieParametro.empty() && st_.pieInterruptor) {
    const Rect &footP = gamesHalf_.on ? gamesHalf_.foot : pieCaja;   /* (v1.89) in halves, under its games */
    /* (v1.16) the ODYSSEYVK=1 for all checkbox, in the middle of the footer: checkbox and label are clicked together */
    const float tamP = 13.0f, ty = footP.y + 14.0f;
    const float wP = textWidth(st_.pieParametro, tamP), grupo = 18.0f + 10.0f + wP;
    /* (v1.74) at the right edge, in the version's place (which has its tile at the top). Rodolfo: «tambien el pill se odysseyvk en todos los
       juegos si lo consideras mejor en otro lado me dices, como mas al borde». The checkbox stays still: if the count changes, the label grows
       towards the left */
    const float gx = footP.x + footP.w - 28.0f - grupo;
    panelCopiar_ = {gx - 8.0f, ty - 6.0f, grupo + 16.0f, 28.0f};
    const bool hb = panelCopiar_.inside(mx_, my_);
    if (hb) mask9(panelCopiar_, 0, R(4.0f), 1.0f, 1.0f, 1.0f, 0.06f);
    const Rect cas{gx + wP + 10.0f, ty - 1.0f, 18.0f, 18.0f};
    if (st_.pieValor) {
      mask9(cas, 1, 4.0f, accent[0], accent[1], accent[2], 1.0f);
      icono({cas.x + 2.0f, cas.y + 2.0f, 14.0f, 14.0f}, icoPalomita_, 0.07f, 0.06f, 0.10f, 1.0f);
    } else {
      mask9(cas, 1, 4.0f, Hud::canal(pal_.filoCasilla, 0), Hud::canal(pal_.filoCasilla, 1), Hud::canal(pal_.filoCasilla, 2), 1.0f);
      mask9({cas.x + 1.5f, cas.y + 1.5f, cas.w - 3.0f, cas.h - 3.0f}, 1, 3.0f, Hud::canal(pal_.pozo, 0), Hud::canal(pal_.pozo, 1),
            Hud::canal(pal_.pozo, 2), 1.0f);
    }
    text(st_.pieParametro, gx, ty - 0.5f, tamP, ink[0], ink[1], ink[2], hb ? 1.0f : 0.90f);
    if (hb && !st_.pieAyuda.empty()) ayudaRaton = st_.pieAyuda;   /* the reminder, only on hovering */
    if (!gamesHalf_.on) pieMax = std::min(pieMax, gx - (pieCaja.x + 28.0f) - 16.0f);
  } else if (!st_.pieParametro.empty()) {
    const float tamP = 13.0f, tamB = 12.5f, ty = pieCaja.y + 14.0f;
    const std::string &etq = st_.pieCopiado ? st_.pieCopiadoTexto : st_.pieCopiar;
    const float wP = textWidth(st_.pieParametro, tamP);
    const float wB = std::max(textWidth(st_.pieCopiar, tamB), textWidth(st_.pieCopiadoTexto, tamB)) + 28.0f;
    const float grupo = wP + 12.0f + wB;
    const float gx = pieCaja.x + (pieCaja.w - grupo) * 0.5f;
    text(st_.pieParametro, gx, ty - 0.5f, tamP, ink[0], ink[1], ink[2], 0.95f);
    panelCopiar_ = {gx + wP + 12.0f, ty - 5.5f, wB, 26.0f};
    const bool hb = panelCopiar_.inside(mx_, my_);
    if (st_.pieCopiado) mask9(panelCopiar_, 0, 13.0f, 0.27f, 0.68f, 0.42f, 0.95f);
    else mask9(panelCopiar_, 0, 13.0f, accent[0], accent[1], accent[2], hb ? 1.0f : 0.92f);
    text(etq, panelCopiar_.x + wB * 0.5f, ty, tamB, st_.pieCopiado ? 1.0f : tinta[0], st_.pieCopiado ? 1.0f : tinta[1],
         st_.pieCopiado ? 1.0f : tinta[2], 1.0f, true);
    if (hb && !st_.pieAyuda.empty()) ayudaRaton = st_.pieAyuda;
    pieMax = std::min(pieMax, gx - (pieCaja.x + 28.0f) - 16.0f);
  }
  /* (3.1) the covers' wait, in Juegos' footer, at the left of the checkbox: an icon, the number and its two little arrows (the wheel over
     it and the controller's left and right too). Under the footer's sentence, which gives it room */
  panelEspera_ = {-10.0f, -10.0f, 0.0f, 0.0f};
  panelEsperaFlecha_[0] = panelEsperaFlecha_[1] = panelEspera_;
  if (st_.pieEsperaOn && !st_.pieEsperaTexto.empty()) {
    const Rect &footE = gamesHalf_.on ? gamesHalf_.foot : pieCaja;
    const float tam = 13.0f, ty = footE.y + 14.0f;
    const float campoW = std::max(textWidth(st_.pieEsperaTexto, tam), textWidth("300 s", tam)) + 16.0f;
    const float total = 22.0f + campoW + 4.0f + 16.0f;   /* icon, field, arrows */
    float rightEdge = footE.x + footE.w - 28.0f;
    if (panelCopiar_.w > 0.0f) rightEdge = panelCopiar_.x - 18.0f;
    else if (gamesHalf_.on || st_.pieParametro.empty() || !st_.pieInterruptor) rightEdge = footE.x + footE.w - 28.0f - (gamesHalf_.on || st_.version.empty() ? 0.0f : versionWidth + 20.0f);
    const float ex = rightEdge - total;
    panelEspera_ = {ex - 6.0f, ty - 8.0f, total + 12.0f, 30.0f};
    const bool he = panelEspera_.inside(mx_, my_);
    const bool pad = st_.pad && !st_.padPointer && st_.padHit == (int)HitPanelEspera;
    if (he || pad) mask9(panelEspera_, 0, R(4.0f), 1.0f, 1.0f, 1.0f, 0.06f);
    icono({ex, ty - 1.0f, 16.0f, 16.0f}, icoTemporizador_, ink[0], ink[1], ink[2], he || pad ? 0.95f : 0.70f);
    const Rect campo{ex + 22.0f, ty - 5.0f, campoW, 24.0f};
    mask9(campo, 1, 7.0f, Hud::canal(pal_.filoCasilla, 0), Hud::canal(pal_.filoCasilla, 1), Hud::canal(pal_.filoCasilla, 2), 1.0f);
    mask9({campo.x + 1.0f, campo.y + 1.0f, campo.w - 2.0f, campo.h - 2.0f}, 1, 6.0f, Hud::canal(pal_.pozo, 0), Hud::canal(pal_.pozo, 1), Hud::canal(pal_.pozo, 2), 1.0f);
    text(st_.pieEsperaTexto, campo.x + campo.w * 0.5f, ty - 0.5f + 0.5f, tam, ink[0], ink[1], ink[2], st_.pieEspera <= 0 ? 0.65f : 1.0f, true);
    /* the arrows, one on top of the other, next to the field: up gives more wait, down less */
    for (int k = 0; k < 2; k++) {   /* 0 = down (lower half), 1 = up (upper half) */
      const Rect a{campo.x + campo.w + 4.0f, k == 1 ? campo.y - 1.0f : campo.y + campo.h * 0.5f, 16.0f, campo.h * 0.5f + 1.0f};
      panelEsperaFlecha_[k] = a;
      const bool off = k == 1 ? st_.pieEspera >= attract::kWaitMax : st_.pieEspera <= 0;
      const bool ha = a.inside(mx_, my_);
      if (ha && !off) mask9(a, 0, R(3.0f), 1.0f, 1.0f, 1.0f, 0.12f);
      icono({a.x + 2.0f, a.y + (a.h - 12.0f) * 0.5f, 12.0f, 12.0f}, k == 1 ? icoChevronUp_ : icoChevronDown_, ink[0], ink[1], ink[2], off ? 0.25f : ha ? 1.0f : 0.75f);
    }
    if (he && !st_.pieEsperaAyuda.empty()) ayudaRaton = st_.pieEsperaAyuda;
    pieMax = std::min(pieMax, panelEspera_.x - (pieCaja.x + 28.0f) - 16.0f);
  }
  if (!st_.pie.empty() && pieMax > 40.0f)
    textoCabe(st_.pie, pieCaja.x + 28.0f, pieCaja.y + 14.0f, 12.5f, pieMax, ink[0], ink[1], ink[2], 0.88f);
  if (!st_.version.empty() && (st_.pieParametro.empty() || !st_.pieInterruptor || gamesHalf_.on))
    text(version, pieCaja.x + pieCaja.w - 28.0f - versionWidth, pieCaja.y + 14.0f, 12.0f, dim[0], dim[1], dim[2],
         0.75f);
  /* the languages' list, hanging from the button and on top of the rows */
  panelIdiomaOpc_.clear();
  if (st_.menuIdioma) {
    float wl = 0.0f;
    for (int k = 0; k < idioma::kLenguas; k++) wl = std::max(wl, textWidth(idioma::nombre(k), 14.0f));
    wl = std::max(wl + 92.0f, panelIdioma_.w);   /* code, name and the tick without treading on each other */
    const float fila = 34.0f, alto = 12.0f + fila * (float)idioma::kLenguas;
    /* (v1.79) upwards if it does not fit below: its option is at the bottom */
    const bool upI = panelIdioma_.y + panelIdioma_.h + 8.0f + alto > (float)vh - 8.0f;
    const Rect m{std::max(8.0f, std::min(panelIdioma_.x, px + pw - 20.0f - wl)), upI ? std::max(8.0f, panelIdioma_.y - 8.0f - alto) : panelIdioma_.y + panelIdioma_.h + 8.0f, wl, alto};
    /* (v1.18) it drops down, like the drop-downs */
    const float aI = anima(clv(53), 1.0f, 0.055f, 1.0f, 0.0f), alfaI = alfaGlobal_, despI = desplazY_;
    alfaGlobal_ *= aI, desplazY_ += (upI ? 6.0f : -6.0f) * (1.0f - aI);
    mask9({m.x - 1.0f, m.y - 1.0f, m.w + 2.0f, m.h + 2.0f}, 1, 13.0f, 0.42f, 0.43f, 0.50f, 0.85f);
    mask9(m, 1, 12.0f, 0.0f, 0.0f, 0.0f, 0.90f);
    for (int k = 0; k < idioma::kLenguas; k++) {
      const Rect o{m.x + 6.0f, m.y + 6.0f + fila * (float)k, m.w - 12.0f, fila};
      panelIdiomaOpc_.push_back(o);
      const bool puesta = k == lengua, ho = o.inside(mx_, my_);
      if (puesta) mask9(o, 0, 12.0f, accent[0], accent[1], accent[2], 0.95f);
      else if (ho) mask9(o, 0, 12.0f, 1.0f, 1.0f, 1.0f, 0.10f);
      std::string cod = idioma::codigo(k);
      for (char &ch : cod) ch = (char)std::toupper((unsigned char)ch);
      text(cod, o.x + 12.0f, o.y + 9.5f, 11.0f, ink[0], ink[1], ink[2], puesta || ho ? 0.85f : 0.55f);
      text(idioma::nombre(k), o.x + 40.0f, o.y + 7.5f, 14.0f, ink[0], ink[1], ink[2], puesta || ho ? 1.0f : 0.85f);
      if (puesta) icono({o.x + o.w - 26.0f, o.y + 9.0f, 16.0f, 16.0f}, icoPalomita_, 1.0f, 1.0f, 1.0f, 1.0f);
    }
    alfaGlobal_ = alfaI, desplazY_ = despI;
  } else if (hi) {
    /* on hovering the closed button: «Idioma: Español», in the set language */
    const std::string r = std::string(idioma::tr("Idioma")) + ": " + idioma::nombre(lengua);
    const float w = textWidth(r, 12.5f) + 24.0f;
    const Rect rr{std::min(panelIdioma_.x, px + pw - 20.0f - w), panelIdioma_.y + panelIdioma_.h + 8.0f, w, 30.0f};
    mask9(rr, 0, 10.0f, 0.0f, 0.0f, 0.0f, 0.90f);
    text(r, rr.x + 12.0f, rr.y + 8.0f, 12.5f, ink[0], ink[1], ink[2], 0.95f);
  }
  /* (v1.16) the open drop-down: its list, on top of the rows and the footer. Below the box, or above if it does not fit;
     each option with its label in blue (it is there) or in grey (clicking it downloads it) and the tick on the set one */
  panelDespOpc_.clear();
  panelDropdownFirst_ = 0;
  int listHover = -1;   /* (2.6.17) the option of an open list of videos the mouse is on */
  const int lastVideoDropdown = videoDropdownRow_;
  videoDropdownRow_ = -1;
  panelDespCaja_ = {-10.0f, -10.0f, 0.0f, 0.0f};
  /* (v1.18) the drop-down by groups (ItemPanel::grupos): instead of hanging from its box it takes the card's body, the
     groups side by side (in the preview's column, one on top of the other: the column is the input region), each one with
     its title and how many it has, its options in as many ~200-point columns as fit and, if they do not fit, the buttons to
     scroll up and down, which scroll by themselves with the mouse on them (autodesplazar) */
  {
    const Rect nada{-10.0f, -10.0f, 0.0f, 0.0f};
    int grupoRaton = -1, dirRaton = 0;
    for (int g = 0; g < 2; g++) despGrupo_[g] = despBoton_[g][0] = despBoton_[g][1] = nada;
    despCerrar_ = nada;
    const bool porGrupos = st_.desplegado >= 0 && (size_t)st_.desplegado < st_.items.size() &&
                           st_.items[(size_t)st_.desplegado].tipo == ItemPanel::Desplegable && !st_.items[(size_t)st_.desplegado].grupos.empty();
    const float alfaG = alfaGlobal_;
    if (porGrupos) {
      alfaGlobal_ *= anima(clv(52, (uint64_t)st_.desplegado), 1.0f, 0.060f, 1.0f, 0.0f);   /* (v1.18) it appears little by little */
      const ItemPanel &it = st_.items[(size_t)st_.desplegado];
      const bool columna = enColumna();
      /* in the panel, from edge to edge and down to the bottom (the input region is the whole screen: there is room for
         more columns than in the card); in the column, the column */
      const Rect zona = st_.items[(size_t)st_.desplegado].passEditorRow ? passEditorBox_ : columna ? Rect{panelCuerpo_.x, panelCuerpo_.y, panelCuerpo_.w - 4.0f, panelCuerpo_.h}
                                : Rect{panelCaja_.x + 24.0f, panelCuerpo_.y, panelCaja_.w - 48.0f,
                                       std::max(panelCuerpo_.h, panelCaja_.y + panelCaja_.h - panelCuerpo_.y - 24.0f)};
      panelDespCaja_ = zona;
      mask9(zona, 1, 8.0f, Hud::canal(pal_.filo, 0), Hud::canal(pal_.filo, 1), Hud::canal(pal_.filo, 2), 1.0f);
      mask9({zona.x + 1.0f, zona.y + 1.0f, zona.w - 2.0f, zona.h - 2.0f}, 1, 7.0f, Hud::canal(pal_.tarjeta, 0),
            Hud::canal(pal_.tarjeta, 1), Hud::canal(pal_.tarjeta, 2), 1.0f);
      panelDespOpc_.assign(it.opciones.size(), nada);
      /* the cross: it closes it (in the column there is no outside to click) */
      despCerrar_ = {zona.x + zona.w - 34.0f, zona.y + 8.0f, 26.0f, 26.0f};
      {
        const bool hc = despCerrar_.inside(mx_, my_);
        if (hc) mask9(despCerrar_, 0, R(13.0f), Hud::canal(pal_.controlHov, 0), Hud::canal(pal_.controlHov, 1), Hud::canal(pal_.controlHov, 2), 1.0f);
        icono({despCerrar_.x + 4.0f, despCerrar_.y + 4.0f, 18.0f, 18.0f}, icoCerrar_, ink[0], ink[1], ink[2], hc ? 1.0f : 0.75f);
      }
      const int nG = std::min<int>(2, (int)it.grupos.size());
      const float pad = 12.0f, entre = 16.0f, hTit = 30.0f, hBot = 26.0f, hCel = 32.0f;
      for (int g = 0; g < nG; g++) {
        const Rect pane = columna ? Rect{zona.x + pad, zona.y + pad + (float)g * ((zona.h - 2.0f * pad - entre * (float)(nG - 1)) / (float)nG + entre),
                                         zona.w - 2.0f * pad, (zona.h - 2.0f * pad - entre * (float)(nG - 1)) / (float)nG}
                                  : Rect{zona.x + pad + (float)g * ((zona.w - 2.0f * pad - entre * (float)(nG - 1)) / (float)nG + entre),
                                         zona.y + pad, (zona.w - 2.0f * pad - entre * (float)(nG - 1)) / (float)nG, zona.h - 2.0f * pad};
        despGrupo_[g] = pane;
        std::vector<size_t> ks;
        for (size_t k = 0; k < it.opciones.size(); k++)
          if (k < it.grupoOpc.size() && it.grupoOpc[k] == g) ks.push_back(k);
        fuente_ = hayBarlow_ ? 2 : 0;
        textoCabe(it.grupos[(size_t)g], pane.x + 4.0f, pane.y + 5.0f, 15.0f, pane.w - 60.0f, 1.0f, 1.0f, 1.0f, 0.95f);
        fuente_ = hayBarlow_ ? 1 : 0;
        const std::string cuantas = std::to_string(ks.size());
        const float bajoAspa = (columna ? g == 0 : g == nG - 1) ? 34.0f : 0.0f;   /* the group at the top right leaves room for the cross */
        text(cuantas, pane.x + pane.w - 4.0f - bajoAspa - textWidth(cuantas, 12.5f), pane.y + 7.0f, 12.5f, dim[0], dim[1], dim[2], 0.9f);
        const Rect rejilla{pane.x, pane.y + hTit + hBot, pane.w, std::max(hCel, pane.h - hTit - 2.0f * hBot)};
        const int cols = std::max(1, (int)(rejilla.w / 200.0f));
        const float wCel = rejilla.w / (float)cols;
        const float alto = (float)((ks.size() + (size_t)cols - 1) / (size_t)cols) * hCel;
        despTope_[g] = std::max(0.0f, alto - rejilla.h);
        float &corr = st_.despCorrida[g];
        corr = std::max(0.0f, std::min(despTope_[g], corr));
        /* the scroll buttons: only if it can go that way */
        auto boton = [&](const Rect &b, int dir, bool puede) {
          if (!puede) return;
          despBoton_[g][dir > 0 ? 1 : 0] = b;
          const bool hb = b.inside(mx_, my_);
          if (hb) grupoRaton = g, dirRaton = dir;
          const uint32_t c = hb ? pal_.controlHov : pal_.control;
          mask9(b, 0, R(6.0f), Hud::canal(c, 0), Hud::canal(c, 1), Hud::canal(c, 2), 1.0f);
          icono({b.x + b.w * 0.5f - 8.0f, b.y + (b.h - 16.0f) * 0.5f, 16.0f, 16.0f}, dir < 0 ? icoFlecha_ : icoBajar_, ink[0], ink[1],
                ink[2], hb ? 1.0f : 0.75f);
        };
        boton({pane.x, pane.y + hTit, pane.w, hBot - 4.0f}, -1, corr > 0.5f);
        boton({pane.x, rejilla.y + rejilla.h + 4.0f, pane.w, hBot - 4.0f}, 1, corr < despTope_[g] - 0.5f);
        /* the options, clipped to their grid */
        const Rect antes = recorte_;
        const bool habia = hayRecorte_;
        recorte_ = rejilla, hayRecorte_ = true;
        for (size_t j = 0; j < ks.size(); j++) {
          const size_t k = ks[j];
          const Rect o{rejilla.x + (float)(j % (size_t)cols) * wCel + 2.0f, rejilla.y + (float)(j / (size_t)cols) * hCel - corr + 2.0f,
                       wCel - 4.0f, hCel - 4.0f};
          if (o.y + o.h < rejilla.y || o.y > rejilla.y + rejilla.h) continue;
          const float y0 = std::max(o.y, rejilla.y), y1 = std::min(o.y + o.h, rejilla.y + rejilla.h);
          panelDespOpc_[k] = {o.x, y0, o.w, y1 - y0};
          const bool ho = panelDespOpc_[k].inside(mx_, my_) && dirRaton == 0;
          if (ho) mask9(o, 0, R(6.0f), Hud::canal(pal_.controlHov, 0), Hud::canal(pal_.controlHov, 1), Hud::canal(pal_.controlHov, 2), 1.0f);
          textoCabe(it.opciones[k], o.x + 10.0f, o.y + 7.0f, 14.0f, o.w - 20.0f, ink[0], ink[1], ink[2], ho ? 1.0f : 0.92f);
        }
        recorte_ = antes, hayRecorte_ = habia;
      }
    }
    alfaGlobal_ = alfaG;
    if (grupoRaton != autoGrupo_ || dirRaton != autoDir_)
      autoDesde_ = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    autoGrupo_ = grupoRaton, autoDir_ = dirRaton;
  }
  if (st_.desplegado >= 0 && (size_t)st_.desplegado < st_.items.size() && despCaja.w > 0.0f &&
      st_.items[(size_t)st_.desplegado].tipo == ItemPanel::Desplegable && st_.items[(size_t)st_.desplegado].grupos.empty()) {
    const Rect &menuCard = st_.items[(size_t)st_.desplegado].passEditorRow ? passEditorBox_ : panelCaja_;
    const ItemPanel &it = st_.items[(size_t)st_.desplegado];
    const bool videoOptions = !it.previewFiles.empty();
    const size_t columns = st_.pestana == panellayout::kGamepadTab ? 2 : 1;
    const size_t rows = (it.opciones.size() + columns - 1) / columns;
    const float hOp = videoOptions ? (it.captions.empty() ? 54.0f : 44.0f) : 36.0f;   /* (2.6.17) a list by groups is long: lower rows */
    const float available = std::max(1.0f, std::min(menuCard.y + menuCard.h, (float)vh) - std::max(menuCard.y, 0.0f) - 8.0f);
    /* (2.6.17) up to eight in sight (before, six), and eleven in a list by groups */
    const size_t visibleRows = videoOptions
        ? std::min(rows, (size_t)std::clamp((int)((available - 8.0f) / hOp), 1, it.captions.empty() ? 8 : 11))
        : rows;
    const float hLista = videoOptions ? std::min(available, hOp * (float)visibleRows + 8.0f) : hOp * (float)rows + 8.0f;
    if (videoOptions) {
      videoDropdownRow_ = st_.desplegado;
      videoDropdownRowHeight_ = hOp;
      videoDropdownMaxScroll_ = (float)(rows - visibleRows) * hOp;
      float &scroll = st_.despCorrida[0];
      if (lastVideoDropdown != st_.desplegado && it.elegido >= 0) {
        scroll = (float)std::max(0, it.elegido - (int)visibleRows / 2) * hOp;
        /* (2.6.17) and the controller's ring starts on the one in use, not on the first in sight */
        if (st_.pad) st_.padHit = (int)HitPanelItem, st_.padItem = st_.desplegado, st_.padSub = 100 + it.elegido;
      }
      scroll = std::clamp(scroll, 0.0f, videoDropdownMaxScroll_);
      panelDropdownFirst_ = (size_t)(scroll / hOp);
    }
    /* inside the panel's box (the input region: in the debug view, the column) */
    float yL = despCaja.y + despCaja.h + 4.0f;
    if (yL + hLista > menuCard.y + menuCard.h - 4.0f) yL = std::max(menuCard.y + 4.0f, despCaja.y - 4.0f - hLista);
    if (videoOptions) {
      const float top = std::max(menuCard.y, 0.0f) + 4.0f;
      yL = std::clamp(yL, top, std::max(top, std::min(menuCard.y + menuCard.h, (float)vh) - 4.0f - hLista));
    }
    const Rect lista{despCaja.x, yL, despCaja.w, hLista};
    panelDespCaja_ = lista;
    /* (v1.18) the list drops down: it goes down six points and becomes opaque */
    const float aL = anima(clv(50, (uint64_t)st_.desplegado), 1.0f, 0.055f, 1.0f, 0.0f), alfaL = alfaGlobal_, despL = desplazY_;
    alfaGlobal_ *= aL, desplazY_ -= (1.0f - aL) * 6.0f;
    if (desktopControls) mask9({lista.x - 3, lista.y - 2, lista.w + 6, lista.h + 7}, 1, 15, 0, 0, 0, .26f);
    mask9(lista, 1, desktopControls ? 12.0f : 8.0f, Hud::canal(pal_.filo, 0), Hud::canal(pal_.filo, 1), Hud::canal(pal_.filo, 2), 1.0f);
    mask9({lista.x + 1.0f, lista.y + 1.0f, lista.w - 2.0f, lista.h - 2.0f}, 1, desktopControls ? 11.0f : 7.0f, Hud::canal(pal_.tarjeta, 0),
          Hud::canal(pal_.tarjeta, 1), Hud::canal(pal_.tarjeta, 2), 0.99f);
    const Rect savedClip = recorte_;
    const bool wasClipped = hayRecorte_;
    if (videoOptions) {
      recorte_ = {lista.x + 4.0f, lista.y + 4.0f, lista.w - 8.0f, std::max(0.0f, lista.h - 8.0f)};
      hayRecorte_ = true;
    }
    const size_t end = videoOptions ? std::min(it.opciones.size(), panelDropdownFirst_ + visibleRows) : it.opciones.size();
    for (size_t k = panelDropdownFirst_; k < end; k++) {
      const bool scrollable = videoOptions && rows > visibleRows;
      const float optionWidth = (lista.w - (scrollable ? 16.0f : 8.0f)) / (float)columns;
      const size_t row = videoOptions ? k - panelDropdownFirst_ : k % rows;
      const size_t column = videoOptions ? 0 : k / rows;
      const Rect o{lista.x + 4.0f + (float)column * optionWidth, yL + 4.0f + (float)row * hOp, optionWidth, hOp};
      Rect hitBox = o;
      if (videoOptions) hitBox.h = std::clamp(recorte_.y + recorte_.h - o.y, 0.0f, o.h);
      panelDespOpc_.push_back(hitBox);
      const int est = k < it.estadosOpc.size() ? it.estadosOpc[k] : 0;
      const bool ho = hitBox.h > 0.0f && hitBox.inside(mx_, my_) && est != 2 && (!videoOptions || !st_.pad);
      if (desktopControls && (int)k == it.elegido && est != 2)
        mask9(o, 1, 8, accent[0], accent[1], accent[2], ho ? .23f : .14f);
      else if (ho) mask9(o, 0, desktopControls ? 8.0f : R(6.0f), Hud::canal(pal_.controlHov, 0), Hud::canal(pal_.controlHov, 1), Hud::canal(pal_.controlHov, 2), 1.0f);
      if (ho) listHover = (int)k;
      /* (2.6.17) the first of a group: a line over it (not over the list's first one) and the group's name */
      const bool captioned = videoOptions && k < it.captions.size() && !it.captions[k].empty();
      if (captioned && k > panelDropdownFirst_) solid(lista.x + 10.0f, o.y, lista.w - 20.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.09f);
      if ((int)k == it.elegido)
        icono({o.x + 10.0f, o.y + (hOp - 16.0f) * 0.5f, 16.0f, 16.0f}, icoPalomita_, accent[0], accent[1], accent[2], 1.0f);
      float textX = o.x + 34.0f;
      if (videoOptions && k < it.previewFiles.size() && !it.previewFiles[k].empty()) {
        const float thumbWidth = std::min((hOp - 12.0f) * 16.0f / 9.0f, o.w * 0.35f);
        drawVideoPreview({textX, o.y + 6.0f, thumbWidth, hOp - 12.0f}, it.previewFiles[k], false);
        textX += thumbWidth + 10.0f;
      }
      if (captioned)
        text(it.captions[k], textX, o.y + 3.0f, 10.5f, std::min(1.0f, accent[0] + 0.22f), std::min(1.0f, accent[1] + 0.22f),
             std::min(1.0f, accent[2] + 0.22f), 0.90f);
      float derO = o.x + o.w - 10.0f;
      if (k < it.ayudas.size() && !it.ayudas[k].empty()) {
        const std::string &et = it.ayudas[k];
        const float wp = textWidth(et, 11.5f) + 20.0f;
        const Rect pa{derO - wp, o.y + (hOp - 22.0f) * 0.5f, wp, 22.0f};
        if (est == 0) {
          mask9(pa, 0, R(11.0f), accent[0], accent[1], accent[2], 0.22f);
          text(et, pa.x + pa.w * 0.5f, pa.y + 4.5f, 11.5f, std::min(1.0f, accent[0] + 0.22f), std::min(1.0f, accent[1] + 0.22f),
               std::min(1.0f, accent[2] + 0.22f), 1.0f, true);
        } else {
          mask9(pa, 0, R(11.0f), 0.30f, 0.31f, 0.36f, 0.95f);
          text(et, pa.x + pa.w * 0.5f, pa.y + 4.5f, 11.5f, ink[0], ink[1], ink[2], est == 2 ? 0.45f : 0.80f, true);
        }
        derO = pa.x - 10.0f;
      }
      textoCabe(it.opciones[k], textX, o.y + (hOp - 18.0f) * 0.5f + (captioned ? 6.0f : 0.0f), 14.5f, derO - textX, ink[0], ink[1], ink[2],
                est == 1 || (videoOptions && est == 2) ? 0.6f : 1.0f);
    }
    if (videoOptions && rows > visibleRows && recorte_.h > 0.0f) {
      const float thumb = std::min(recorte_.h, std::max(12.0f, recorte_.h * (float)visibleRows / (float)rows));
      const float offset = (recorte_.h - thumb) * (float)panelDropdownFirst_ / (float)(rows - visibleRows);
      mask9({lista.x + lista.w - 7.0f, recorte_.y + offset, 3.0f, thumb}, 0, 1.5f,
            canal(pal_.filo, 0), canal(pal_.filo, 1), canal(pal_.filo, 2), 1.0f);
    }
    recorte_ = savedClip, hayRecorte_ = wasClipped;
    alfaGlobal_ = alfaL, desplazY_ = despL;
  }
  /* (v1.17) a tile's menu (the FPS box's): what can be watched, with its checkbox. It hangs from the tile, against its
     right edge if it is one of those on the right; it stays open when ticking */
  panelMenuOpc_.clear();
  if (st_.teselaMenu >= 0 && panelMenuAncla_.w > 0.0f && !st_.menuOpciones.empty()) {
    const float hOp = 34.0f;
    float wL = 0.0f;
    for (const std::string &o : st_.menuOpciones) wL = std::max(wL, textWidth(o, 14.0f));
    wL = std::max(panelMenuAncla_.w, 12.0f + 18.0f + 12.0f + wL + 18.0f);
    const float hL = hOp * (float)st_.menuOpciones.size() + 8.0f;
    const bool derecha = panelMenuAncla_.x + panelMenuAncla_.w * 0.5f > (float)vw * 0.5f;
    float xL = derecha ? panelMenuAncla_.x + panelMenuAncla_.w - wL : panelMenuAncla_.x;
    xL = std::max(8.0f, std::min(xL, (float)vw - 8.0f - wL));
    /* (v1.79) upwards if it does not fit below */
    const bool upL = panelMenuAncla_.y + panelMenuAncla_.h + 4.0f + hL > (float)vh - 8.0f;
    const float yL = upL ? std::max(8.0f, panelMenuAncla_.y - 4.0f - hL) : panelMenuAncla_.y + panelMenuAncla_.h + 4.0f;
    const Rect lista{xL, yL, wL, hL};
    /* (v1.18) it drops down, like the drop-downs */
    const float aM = anima(clv(51, (uint64_t)st_.teselaMenu), 1.0f, 0.055f, 1.0f, 0.0f), alfaM = alfaGlobal_, despM = desplazY_;
    alfaGlobal_ *= aM, desplazY_ += (upL ? 6.0f : -6.0f) * (1.0f - aM);
    mask9(lista, 1, 8.0f, Hud::canal(pal_.filo, 0), Hud::canal(pal_.filo, 1), Hud::canal(pal_.filo, 2), 1.0f);
    mask9({lista.x + 1.0f, lista.y + 1.0f, lista.w - 2.0f, lista.h - 2.0f}, 1, 7.0f, Hud::canal(pal_.tarjeta, 0),
          Hud::canal(pal_.tarjeta, 1), Hud::canal(pal_.tarjeta, 2), 0.99f);
    for (size_t k = 0; k < st_.menuOpciones.size(); k++) {
      const Rect o{lista.x + 4.0f, yL + 4.0f + (float)k * hOp, lista.w - 8.0f, hOp};
      panelMenuOpc_.push_back(o);
      const bool gris = k < st_.menuGrises.size() && st_.menuGrises[k], redonda = k < st_.menuRedondas.size() && st_.menuRedondas[k];
      if (o.inside(mx_, my_) && !gris)
        mask9(o, 0, R(6.0f), Hud::canal(pal_.controlHov, 0), Hud::canal(pal_.controlHov, 1), Hud::canal(pal_.controlHov, 2), 1.0f);
      const bool marcada = k < st_.menuMarcadas.size() && st_.menuMarcadas[k];
      const Rect cas{o.x + 8.0f, o.y + (hOp - 18.0f) * 0.5f, 18.0f, 18.0f};
      const float alfaO = alfaGlobal_;
      if (gris || (redonda && !marcada)) alfaGlobal_ *= gris ? 0.35f : 0.55f;   /* the one off, or the other of the pair: grey */
      if (redonda) {   /* one of a pair: a round mark, with its dot */
        mask9(cas, 0, 9.0f, marcada ? accent[0] : 0.55f, marcada ? accent[1] : 0.57f, marcada ? accent[2] : 0.62f, 1.0f);
        mask9({cas.x + 1.75f, cas.y + 1.75f, cas.w - 3.5f, cas.h - 3.5f}, 0, 7.25f, Hud::canal(pal_.tarjeta, 0), Hud::canal(pal_.tarjeta, 1),
              Hud::canal(pal_.tarjeta, 2), 1.0f);
        if (marcada) mask9({cas.x + 5.0f, cas.y + 5.0f, cas.w - 10.0f, cas.h - 10.0f}, 0, 4.0f, accent[0], accent[1], accent[2], 1.0f);
      } else if (marcada) {
        mask9(cas, 1, 4.0f, accent[0], accent[1], accent[2], 1.0f);
        icono({cas.x + 2.0f, cas.y + 2.0f, 14.0f, 14.0f}, icoPalomita_, 0.07f, 0.06f, 0.10f, 1.0f);
      } else {
        mask9(cas, 1, 4.0f, 0.55f, 0.57f, 0.62f, 1.0f);
        mask9({cas.x + 1.5f, cas.y + 1.5f, cas.w - 3.0f, cas.h - 3.0f}, 1, 3.0f, Hud::canal(pal_.tarjeta, 0),
              Hud::canal(pal_.tarjeta, 1), Hud::canal(pal_.tarjeta, 2), 1.0f);
      }
      textoCabe(st_.menuOpciones[k], cas.x + 30.0f, o.y + 9.0f, 14.0f, o.w - 46.0f, ink[0], ink[1], ink[2], 1.0f);
      alfaGlobal_ = alfaO;
    }
    if (st_.previewFps) drawFpsPreview(lista);   /* (v1.38) */
    alfaGlobal_ = alfaM, desplazY_ = despM;
  }
  /* (2.6.17) the video's preview beside Fondos' column: with a list of videos open, the one the controller's ring or the mouse is on (a
     scene has none: its screen saver is behind), and without one, the chosen video of the tab in sight */
  if (sideRoom_) {
    std::string file = st_.sidePreview, title = st_.sidePreviewName;
    if (st_.desplegado >= 0 && (size_t)st_.desplegado < st_.items.size() && !st_.items[(size_t)st_.desplegado].previewFiles.empty()) {
      const ItemPanel &list = st_.items[(size_t)st_.desplegado];
      int k = st_.pad ? (st_.padItem == st_.desplegado && st_.padSub >= 100 ? st_.padSub - 100 : -1) : listHover;
      if (k < 0) k = list.elegido;
      const bool has = k >= 0 && (size_t)k < list.previewFiles.size() && !list.previewFiles[(size_t)k].empty();
      file = has ? list.previewFiles[(size_t)k] : std::string();
      title = has && (size_t)k < list.opciones.size() ? list.opciones[(size_t)k] : std::string();
    }
    drawSidePreview(vw, vh, file, title);
  }
  if (!chipHelp.empty() && ayudaRaton.empty()) ayudaRaton = chipHelp;   /* (3.0.56) */
  if (gripHelp && ayudaRaton.empty()) ayudaRaton = idioma::tr("Arrastra para cambiar el ancho en este monitor. Doble clic: el inicial");   /* (v1.79) */
  /* the help of the value under the mouse: a box of up to 460 points, split in lines */
  if (!ayudaRaton.empty()) {
    const float tam = 12.5f;
    /* (2.7.7) never over the picture: as wide as the panel at most and a few lines (Rodolfo: «una descripción larga tapando todo el
       cuadro»); what does not fit belongs in the page, not in the hover */
    /* full screen the panel is the whole screen: the list's column (panelCuerpo_) is what it must stay inside */
    const bool overList = marco && panelCuerpo_.w > 0.0f && mx_ >= panelCuerpo_.x && mx_ <= panelCuerpo_.x + panelCuerpo_.w;
    const float hx0 = overList ? panelCuerpo_.x : px, hx1 = overList ? panelCuerpo_.x + panelCuerpo_.w : px + pw;
    const float room = std::max(160.0f, std::min(460.0f, hx1 - hx0 - 48.0f));
    const std::vector<std::string> lineas = helpLines(ayudaRaton, tam, room, 4);
    float w = 0.0f;
    for (const std::string &l : lineas) w = std::max(w, textWidth(l, tam));
    w += 24.0f;
    const float h = 14.0f + 19.0f * (float)lineas.size();
    float bx = std::min(mx_ + 14.0f, hx1 - 12.0f - w), by = my_ + 18.0f;
    if (helpX1 > helpX0 && mx_ >= helpX0 && mx_ <= helpX1) {   /* (v1.75) a cover's column of buttons: beside it, not over the next one */
      bx = helpX1 + 6.0f + w <= px + pw - 12.0f ? helpX1 + 6.0f : helpX0 - 6.0f - w;
      by = my_ - 0.5f * h;
    }
    if (by + h > py + ph - 8.0f) by = my_ - 10.0f - h;   /* with no room below: above the mouse */
    bx = std::max(hx0 + 12.0f, bx);
    /* (v1.18) it appears little by little: each text, from zero */
    const float antes = alfaGlobal_;
    alfaGlobal_ *= anima(clv(49, clvTexto(ayudaRaton)), 1.0f, 0.060f, 1.0f, 0.0f);
    cajaAyuda(lineas, bx, by, tam);
    alfaGlobal_ = antes;
  }
  /* the bottom right corner (experimental branch): six little dots in steps; dragging it changes the panel's size */
  if (!marco) {   /* (v1.16) full screen there is no size to change */
    panelEsquina_ = {px + pw - 28.0f, py + ph - 28.0f, 24.0f, 24.0f};
    const bool he = panelEsquina_.inside(mx_, my_);
    const float c = he ? 0.95f : 0.55f;
    for (int fila = 0; fila < 3; fila++)
      for (int k = 0; k <= fila; k++)
        mask9({panelEsquina_.x + 18.0f - 5.0f * (float)k, panelEsquina_.y + 8.0f + 5.0f * (float)fila, 3.0f, 3.0f}, 0, 1.5f, c, c,
              c + 0.02f, 1.0f);
  }
  drawDragGhost();   /* (3.1) the tab row's drag in progress, over everything */
  /* (v1.18) and that of a tab's pin */
  if (pinPestanaHov_ >= 0 && (size_t)pinPestanaHov_ < panelPinPestana_.size() && !st_.menuIdioma) {
    const std::string r = idioma::tr(pinPestanaHov_ == st_.pestanaInicio ? "Esta pestaña se abre de entrada" : "Abrir esta pestaña de entrada");
    const Rect &pin = panelPinPestana_[(size_t)pinPestanaHov_];
    const float w = textWidth(r, 12.5f) + 24.0f;
    const float tx = std::clamp(pin.x + pin.w - w, 4.0f, std::max(4.0f, float(vw) - w - 4.0f));
    const float ty = pin.y + pin.h + 40.0f < vh ? pin.y + pin.h + 6.0f : pin.y - 36.0f;
    const Rect rr{tx, ty, w, 30.0f};
    mask9(rr, 0, 10.0f, 0.0f, 0.0f, 0.0f, 0.90f);
    text(r, rr.x + 12.0f, rr.y + 8.0f, 12.5f, ink[0], ink[1], ink[2], 0.95f);
  }
  /* the pin's label, on hovering it */
  if (hfij) {
    const std::string r = idioma::tr(st_.fijado ? "Fijado encima: un clic en el juego no cierra el panel. Pica para soltarlo."
                                                 : "Fijar encima: que un clic en el juego no cierre el panel.");
    const float w = textWidth(r, 12.5f) + 24.0f;
    const Rect rr{panelFijar_.x, panelFijar_.y + panelFijar_.h + 8.0f, w, 30.0f};
    mask9(rr, 0, 10.0f, 0.0f, 0.0f, 0.0f, 0.90f);
    text(r, rr.x + 12.0f, rr.y + 8.0f, 12.5f, ink[0], ink[1], ink[2], 0.95f);
  }
  /* the update button's label, on hovering it: on top of everything else */
  if (ha && !rotuloActualizar.empty() && !st_.menuIdioma) {
    const float w = textWidth(rotuloActualizar, 12.5f) + 24.0f;
    const Rect &an = anclaActualizar.w > 0.0f ? anclaActualizar : panelActualizar_;
    const float derR = anclaActualizar.w > 0.0f ? an.x + an.w : panelCerrar_.x + panelCerrar_.w;
    const bool upR = an.y + an.h + 8.0f + 30.0f > py + ph - 4.0f;   /* (v1.79) the Version option is at the bottom */
    const Rect r{std::max(px + 20.0f, derR - w), upR ? an.y - 38.0f : an.y + an.h + 8.0f, w, 30.0f};
    mask9(r, 0, 10.0f, 0.0f, 0.0f, 0.0f, 0.90f);
    text(rotuloActualizar, r.x + 12.0f, r.y + 8.0f, 12.5f, ink[0], ink[1], ink[2], 0.95f);
  }
  /* (3.2.4) the monitor's full name, only over its chip's own rectangle and after a short wait */
  if (chipTip_.k >= 0 && (size_t)chipTip_.k < st_.pantallas.size() && st_.chipMenu < 0) {
    const std::string name = st_.pantallas[(size_t)chipTip_.k].rotulo;
    const float ts = chipTip_.s, size = 12.5f * ts;
    const float w = textWidth(name, size) + 24.0f * ts;
    const Rect &c = chipTip_.chip;
    const Rect r{std::max(6.0f * ts, std::min(c.x, (float)vw - w - 6.0f * ts)), c.y + c.h + 6.0f * ts, w, 30.0f * ts};
    mask9(r, 0, 10.0f * ts, 0.0f, 0.0f, 0.0f, 0.90f);
    text(name, r.x + 12.0f * ts, r.y + (r.h - size) * 0.5f - ts, size, ink[0], ink[1], ink[2], 0.95f);
  }
  drawFull3dHint(vw);   /* (2.2) the hint inviting to try it, while the switch is not out */
  /* (2.0) Full 3D mode's switch under the 3D monitor's chip (placed with the top bar), over everything */
  if (full3dDrop_.w > 0.0f) {
    const float s = full3dS_, tam = 12.5f * s;
    auto mix = [](float a, float b, float t) { return a + (b - a) * t; };
    const Rect all{full3dDrop_.x, full3dDrop_.y + 4.0f * s, full3dDrop_.w, full3dDrop_.h - 4.0f * s};
    const bool anyOn = (panelFull3d_.w > 0.0f && st_.full3dOn) || (panel2d_.w > 0.0f && st_.forced2D) || (panelShaderHub_.w > 0.0f && st_.shaderHubChoice == 1);
    mask9({all.x - s, all.y - s, all.w + 2.0f * s, all.h + 2.0f * s}, 0, 7.0f * s, anyOn ? accent[0] : 0.22f, anyOn ? accent[1] : 0.23f, anyOn ? accent[2] : 0.27f, 0.9f);
    mask9(all, 0, 6.0f * s, Hud::canal(pal_.elevado, 0), Hud::canal(pal_.elevado, 1), Hud::canal(pal_.elevado, 2), 1.0f);
    /* one switch: its icon, its name and its knob. (2.2) keys of their own: clv(44) and clv(45) are the first tab's, and both pulled the
       same number towards different targets each frame, so the knob stayed halfway («y el pill sigue a la mitad») */
    auto row = [&](const Rect &box, const Rect &icon, const std::string &name, bool isOn, uint64_t key) {
      if (box.w <= 0.0f) return;
      const Rect r{box.x, box.y + 4.0f * s, box.w, box.h - 4.0f * s};
      const float on = anima(clv(110, key), isOn ? 1.0f : 0.0f, 0.070f), lit = realce(clv(111, key), box.inside(mx_, my_));
      if (lit > 0.004f) mask9(r, 0, 6.0f * s, 1.0f, 1.0f, 1.0f, 0.06f * lit);
      const float alto = r.h;
      icono({r.x + 12.0f * s, r.y + (alto - 16.0f * s) * 0.5f, 16.0f * s, 16.0f * s}, icon, mix(dim[0], accent[0], on), mix(dim[1], accent[1], on),
            mix(dim[2], accent[2], on), 0.95f);
      fuente_ = hayBarlow_ ? 1 : 0;
      text(name, r.x + 36.0f * s, r.y + (alto - tam) * 0.5f - s, tam, ink[0], ink[1], ink[2], 0.85f + 0.15f * std::max(on, lit));
      const Rect sw{r.x + r.w - 10.0f * s - 32.0f * s, r.y + (alto - 18.0f * s) * 0.5f, 32.0f * s, 18.0f * s};
      mask9(sw, 0, 9.0f * s, mix(0.28f, accent[0], on), mix(0.29f, accent[1], on), mix(0.33f, accent[2], on), 1.0f);
      mask9({sw.x + 2.0f * s + on * 14.0f * s, sw.y + 2.0f * s, 14.0f * s, 14.0f * s}, 0, 7.0f * s, 0.97f, 0.97f, 0.99f, 1.0f);
    };
    row(panelFull3d_, icoCapas_, "Full 3D", st_.full3dOn, 0);
    row(panel2d_, settingsIcons_[settingssections::Display], idioma::tr("Modo 2D"), st_.forced2D, 1);
    if (panel2d_.inside(mx_, my_))   /* what it does, said once */
      cajaAyuda(renglones(idioma::tr(st_.forced2D ? "Este monitor está en 2D (ShaderHub), sin lente ni trama. Apágalo para volver al 3D."
                                                   : "Usa este monitor 3D como pantalla normal: todo pasa a ShaderHub (2D), sin lente ni trama. Para cuando su 3D no funciona o aún no está soportado."),
                          12.5f, 360.0f),
                panel2d_.x, full3dDrop_.y + full3dDrop_.h + 6.0f * s, 12.5f);
    /* (3.2.14) ShaderHub on a monitor without 3D: on, off, or not chosen yet (the service asks the first time) */
    row(panelShaderHub_, icoEfectos_, "ShaderHub", st_.shaderHubChoice == 1, 2);
    if (panelShaderHub_.inside(mx_, my_))
      cajaAyuda(renglones(idioma::tr(st_.shaderHubChoice == 1 ? "ShaderHub pone efectos y generación de cuadros sobre lo que se ponga a pantalla completa en este monitor. Apágalo para dejarlo en 2D."
                                     : st_.shaderHubChoice == 0 ? "ShaderHub está apagado en este monitor: lo que se ponga a pantalla completa se queda en 2D. Enciéndelo para tener efectos y generación de cuadros."
                                                                : "Aún no has elegido: la primera vez que algo se ponga a pantalla completa en este monitor se te pregunta. Enciéndelo o apágalo aquí para no preguntar."),
                          12.5f, 360.0f),
                panelShaderHub_.x, full3dDrop_.y + full3dDrop_.h + 6.0f * s, 12.5f);
  }
  /* (3.1) the window's edges, easier to find (Rodolfo: «que haya ícono al borde para la redimensión en todas las direcciones»): a grip
     of dots in the bottom right corner, and the edge or corner under the pointer lit in the accent while it would resize */
  if (marco && st_.windowLayout() && panelCaja_.w > 0.0f) {
    const Rect &W = panelCaja_;
    const int e = panelwindow::edgesAt({W.x, W.y, W.w, W.h}, mx_, my_);
    const float lit = anima(clv(212), e != panelwindow::None ? 1.0f : 0.0f, 0.050f);
    if (e != panelwindow::None) litEdges_ = e;   /* kept while it fades */
    const int litEdges = litEdges_;
    if (lit > 0.004f && litEdges != panelwindow::None) {
      const bool corner = (litEdges & (panelwindow::Left | panelwindow::Right)) && (litEdges & (panelwindow::Top | panelwindow::Bottom));
      const float arm = corner ? 44.0f : 1e9f, th = 2.5f, al = 0.85f * lit;
      auto bar = [&](float x, float y, float w, float h) { mask9({x, y, w, h}, 0, 1.25f, accent[0], accent[1], accent[2], al); };
      const float r = 8.0f;   /* the frame's rounded corner */
      if (litEdges & panelwindow::Left) {
        const float h = std::min(arm, W.h - 2.0f * r), y = litEdges & panelwindow::Bottom ? W.y + W.h - r - h : litEdges & panelwindow::Top ? W.y + r : W.y + r;
        bar(W.x, y, th, corner ? h : W.h - 2.0f * r);
      }
      if (litEdges & panelwindow::Right) {
        const float h = std::min(arm, W.h - 2.0f * r), y = litEdges & panelwindow::Bottom ? W.y + W.h - r - h : W.y + r;
        bar(W.x + W.w - th, y, th, corner ? h : W.h - 2.0f * r);
      }
      if (litEdges & panelwindow::Top) {
        const float w = std::min(arm, W.w - 2.0f * r), x = litEdges & panelwindow::Right ? W.x + W.w - r - w : W.x + r;
        bar(x, W.y, corner ? w : W.w - 2.0f * r, th);
      }
      if (litEdges & panelwindow::Bottom) {
        const float w = std::min(arm, W.w - 2.0f * r), x = litEdges & panelwindow::Right ? W.x + W.w - r - w : W.x + r;
        bar(x, W.y + W.h - th, corner ? w : W.w - 2.0f * r, th);
      }
    }
    const bool gripOn = e == (panelwindow::Bottom | panelwindow::Right);
    for (int i = 0; i < 3; i++)
      for (int j = 0; i + j < 3; j++) {
        const float cx = W.x + W.w - 7.0f - 4.5f * (float)i, cy = W.y + W.h - 7.0f - 4.5f * (float)j;
        mask9({cx - 1.3f, cy - 1.3f, 2.6f, 2.6f}, 0, 1.3f, gripOn ? accent[0] : ink[0], gripOn ? accent[1] : ink[1], gripOn ? accent[2] : ink[2], gripOn ? 0.95f : 0.38f);
      }
  }
#include "desktop_search.inc"
#include "desktop_library_menu.inc"
  fuente_ = 0;   /* (v1.16) the rest (the pill, the card) with the usual letter, still and opaque */
  alfaGlobal_ = 1.0f;
  desplazY_ = 0.0f;
}

/* (v1.16) a small tile's icon (State::Tesela::icono) */
const Hud::Rect &Hud::iconoTesela(int k) const {
  switch (k) {
    case 1: return icoChip_;
    case 2: return icoCapas_;
    case 3: return icoCabeza_;
    case 4: return icoBarras_;
    case 5: return icoFlecha_;
    case 6: return icoGlobo_;
    case 7: return icoCubo_;
    case 8: return icoEngranaje_;
    case 9: return icoRayo_;
    default: return icoAnillo_;
  }
}

bool Hud::rayaBounds(float *x, float *y, float *w, float *h) const {
  if (!st_.panel || rayaZona_.w <= 0.0f) return false;
  *x = rayaZona_.x * sc_, *y = rayaZona_.y * sc_, *w = rayaZona_.w * sc_, *h = rayaZona_.h * sc_;
  return true;
}
void Hud::arrastraRaya(float mxa) {
  const int clase = vistaClase();
  if (clase < 0 || rayaDer_ - rayaIzq_ < 8.0f) return;
  st_.vistaRaya[clase] = std::max(0.02f, std::min(0.98f, (mxa / sc_ - rayaIzq_) / (rayaDer_ - rayaIzq_)));
}

/* (v1.61, Noa3's PR #5) the panel's bar on the right. `agarre` is what there is between the click and the beginning of the thumb: that
   way, wherever it is taken, the thumb does not jump under the mouse. A click on the track (outside the thumb) centres it there */
float Hud::agarreScroll(float mya) const {
  if (panelScrollTope_ <= 0.0f || panelScrollPulgar_.h <= 0.0f) return 0.0f;
  const float my = mya / sc_;
  if (my >= panelScrollPulgar_.y && my <= panelScrollPulgar_.y + panelScrollPulgar_.h)
    return my - panelScrollPulgar_.y;
  return panelScrollPulgar_.h * 0.5f;
}

void Hud::arrastraScroll(float mya, float agarre) {
  if (panelScrollTope_ <= 0.0f || panelScrollPulgar_.h <= 0.0f) return;
  const float viaje = panelScrollCaja_.h - panelScrollPulgar_.h;
  auto &offset = st_.corrida;
  if (viaje <= 0.0f) {
    offset = 0.0f;
    return;
  }
  const float y = mya / sc_ - agarre - panelScrollCaja_.y;
  const float t = std::max(0.0f, std::min(1.0f, y / viaje));
  offset = t * panelScrollTope_;
}

/* (v1.89) what the list in sight has of its own goes for what Juegos' half has, and back */
void Hud::swapHalves() {
  GamesHalf &g = gamesHalf_;
  std::swap(st_.items, st_.games), std::swap(st_.corrida, st_.gamesScroll), std::swap(st_.pestana, g.tab);
  std::swap(st_.desplegado, g.desplegado), std::swap(st_.arrastrando, g.arrastrando), std::swap(st_.moviendoFila, g.moviendoFila);
  std::swap(zonas_, g.zones), std::swap(panelCuerpo_, g.body), std::swap(contenidoAlto_, g.content);
  std::swap(letters_, g.letters), std::swap(lettersBox_, g.lettersBox), std::swap(edgeBox_, g.edgeBox);
  std::swap(edgeAt_, g.edgeAt), std::swap(edgeIn_, g.edgeIn), std::swap(edgeHold_, g.edgeHold), std::swap(listRuns_, g.listRuns);
  std::swap(split_, g.split), std::swap(splitTab_, g.splitTab);
}
bool Hud::autodesplazando() const {
  return autoDir_ != 0 || edgeSpeed() != 0.0f || (gamesHalf_.on && inGames([](Hud *h) { return h->edgeSpeed(); }) != 0.0f);
}

/* (v1.79) */
void Hud::grabEdge(int side, float mx) {
  st_.resizingWidth = true, st_.resizingSide = side;
  widthFrom_ = totalW_, widthAt_ = mx / sc_;
}
void Hud::dragEdge(float mx) {
  if (!st_.resizingWidth) return;
  const float by = (mx / sc_ - widthAt_) / std::max(0.01f, contentS_);
  if (gamesHalf_.on) st_.contentW = panellayout::halvesWidth(std::max(1.0f, widthFrom_ + 2.0f * (st_.resizingSide == 0 ? -by : by)), canvasW_);
  else st_.contentW = panellayout::dragged(widthFrom_, st_.resizingSide == 0 ? -1 : 1, by, canvasW_);
}
void Hud::grabTile(int k, float mx) {
  if (k < 0 || (size_t)k >= panelTeselas_.size()) return;
  st_.movingTile = k;
  movingGrab_ = mx / sc_ - panelTeselas_[(size_t)k].x;
}
int Hud::tabAt(float mx, float my) const {
  if (!st_.panel || !st_.marco) return -1;
  for (size_t i = 0; i < panelPestanas_.size(); i++)
    if (panelPestanas_[i].inside(mx / sc_, my / sc_)) return (int)i;
  return -1;
}
void Hud::grabTab(int i, float mx, float my) {
  if (i < 0 || (size_t)i >= panelPestanas_.size() || tabsSeen_.empty()) return;
  if (i == panellayout::kDesktopHome) return;
  st_.movingTab = i;
  movingGrab_ = mx / sc_ - panelPestanas_[(size_t)i].x;
  movingGrabY_ = my / sc_ - panelPestanas_[(size_t)i].y;
}
void Hud::drawDragGhost() {
  const DragGhost &g = ghost_;
  const float s = g.s;
  const float accent[3] = {canal(pal_.acento, 0), canal(pal_.acento, 1), canal(pal_.acento, 2)}, ink[3] = {0.92f, 0.94f, 0.96f};
  auto line = [&](const Rect &e, float a) { solid(e.x, e.y, e.w, e.h, accent[0], accent[1], accent[2], a); };
  if (g.edge.w > 0.0f) {   /* the edge the row would go to */
    mask9(g.edge, 1, 10.0f * s, accent[0], accent[1], accent[2], 0.18f);
    for (const Rect &e : {Rect{g.edge.x, g.edge.y, g.edge.w, 2.0f}, Rect{g.edge.x, g.edge.y + g.edge.h - 2.0f, g.edge.w, 2.0f}, Rect{g.edge.x, g.edge.y, 2.0f, g.edge.h},
                          Rect{g.edge.x + g.edge.w - 2.0f, g.edge.y, 2.0f, g.edge.h}})
      line(e, 0.9f);
  }
  float below = my_ + 22.0f * s;
  if (g.chip) {
    const int font = fuente_;
    fuente_ = hayBarlow_ ? 2 : 0;
    const float fs = 15.0f * s, w = 54.0f * s + textWidth(g.name, fs) + 18.0f * s;
    const Rect chip{mx_ - 26.0f * s, my_ - 24.0f * s, w, 48.0f * s};
    mask9(chip, 1, 8.0f * s, canal(pal_.elevado, 0), canal(pal_.elevado, 1), canal(pal_.elevado, 2), 0.95f);
    for (const Rect &e : {Rect{chip.x, chip.y, chip.w, 1.5f}, Rect{chip.x, chip.y + chip.h - 1.5f, chip.w, 1.5f}, Rect{chip.x, chip.y, 1.5f, chip.h},
                          Rect{chip.x + chip.w - 1.5f, chip.y, 1.5f, chip.h}})
      line(e, 1.0f);
    if (g.icon) icono({chip.x + 16.0f * s, chip.y + 12.0f * s, 24.0f * s, 24.0f * s}, *g.icon, accent[0], accent[1], accent[2], 1.0f);
    text(g.name, chip.x + 52.0f * s, chip.y + (chip.h - fs) * 0.5f - 1.0f * s, fs, 1.0f, 1.0f, 1.0f, 1.0f);
    fuente_ = font;
    below = chip.y + chip.h + 6.0f * s;
  }
  if (!g.says.empty()) {
    const float fs = 13.0f * s, w = textWidth(g.says, fs) + 24.0f * s;
    const Rect r{std::min(mx_ + 18.0f * s, g.frame.x + g.frame.w - w - 8.0f * s), std::min(below, g.frame.y + g.frame.h - 40.0f * s), w, 30.0f * s};
    mask9(r, 1, 8.0f * s, canal(pal_.tarjeta, 0), canal(pal_.tarjeta, 1), canal(pal_.tarjeta, 2), 0.96f);
    text(g.says, r.x + 12.0f * s, r.y + (r.h - fs) * 0.5f - 1.0f * s, fs, g.warn ? 0.96f : ink[0], g.warn ? 0.71f : ink[1], g.warn ? 0.30f : ink[2], 1.0f);
  }
}
bool Hud::carriable(const PadTarget &t) const {
  if (st_.controllerLayout || !st_.panel || !st_.marco) return false;
  if (t.hit == HitPanelPestana) return tabBox(t.sub, nullptr, nullptr);
  if (t.hit != HitPanelItem || t.item < 0 || (size_t)t.item >= st_.items.size()) return false;
  const ItemPanel &it = st_.items[(size_t)t.item];
  return it.tipo == ItemPanel::Mosaico && !it.pinKey.empty() && it.pin != 2;
}
void Hud::carryStep(int dx, int dy, float *x, float *y) const {
  using pinnedtabs::Side;
  const auto primary = (Side)tabSide_;
  const bool upper = upperTabRow_.inside(*x, *y), lower = lowerTabRow_.inside(*x, *y);
  const bool left = leftTabColumn_.inside(*x, *y);
  const Side side = upper ? Side::Top : lower ? Side::Bottom : left ? Side::Left : primary;
  const Rect &row = upper ? upperTabRow_ : lower ? lowerTabRow_ : left ? leftTabColumn_ : tabRow_;
  const bool col = pinnedtabs::upright(side);
  const float thick = col ? row.w : row.h;
  pinnedtabs::DragPlace p{*x, *y, row.x, row.y, row.w, row.h, panelCaja_.x, panelCaja_.y, panelCaja_.x + panelCaja_.w, panelCaja_.y + panelCaja_.h, side};
  const bool on = pinnedtabs::onRow(p);
  /* which way is the content, seen from the row */
  const int inX = side == pinnedtabs::Side::Left ? 1 : side == pinnedtabs::Side::Right ? -1 : 0, inY = side == pinnedtabs::Side::Top ? 1 : side == pinnedtabs::Side::Bottom ? -1 : 0;
  if (dx == 0 && dy == 0) {   /* the nudge: across the row by a third of it, or a tile a little towards the row */
    if (on) *x += (float)inX * 0.35f * thick + (inY != 0 ? 14.0f : 0.0f), *y += (float)inY * 0.35f * thick + (inX != 0 ? 14.0f : 0.0f);
    else *x -= (float)inX * 14.0f, *y -= (float)inY * 14.0f;
    return;
  }
  if (st_.movingTab >= 0 && dy != 0 && (!on || !col)) {
    const int band = dy > 0 ? 1 : 0;
    const Rect &target = tabBandTargets_[band];
    if (target.w > 8.0f) {
      *x = std::clamp(*x, target.x + 4.0f, target.x + target.w - 4.0f);
      *y = target.y + target.h * 0.5f;
      return;
    }
  }
  if (st_.movingTab >= 0 && pinnedtabs::upright(primary) && (upper || lower || left) &&
      dx == (primary == Side::Left ? -1 : 1)) {
    const Rect &first = tabRow_.w > 0.0f ? tabRow_ : row;
    if (first.x != row.x && first.h > 8.0f) {
      *x = first.x + first.w * 0.5f;
      *y = std::clamp(*y, first.y + 4.0f, first.y + first.h - 4.0f);
      return;
    }
  }
  if (st_.movingTab >= 0 && dx < 0 && side != Side::Left &&
      (!on || col || *x <= row.x + 5.0f)) {
    const Rect &target = tabBandTargets_[2];
    if (target.h > 8.0f) {
      *x = target.x + target.w * 0.5f;
      *y = std::clamp(*y, target.y + 4.0f, target.y + target.h - 4.0f);
      return;
    }
  }
  const bool across = col ? dx != 0 : dy != 0;
  if (across) {
    const int way = col ? dx : dy, toContent = col ? inX : inY;
    if (way == toContent && on) {   /* out of the row, into the content */
      if (col) *x = (inX > 0 ? row.x + row.w : row.x) + (float)inX * 3.0f * thick;
      else *y = (inY > 0 ? row.y + row.h : row.y) + (float)inY * 3.0f * thick;
    } else if (way == -toContent && !on) {   /* onto the row, at the same place along it */
      if (col) *x = row.x + 0.5f * row.w, *y = std::clamp(*y, row.y + 4.0f, row.y + row.h - 4.0f);
      else *y = row.y + 0.5f * row.h, *x = std::clamp(*x, row.x + 4.0f, row.x + row.w - 4.0f);
    }
    return;
  }
  const int way = col ? dy : dx;
  float &along = col ? *y : *x;
  if (!on) {
    along += (float)way * 80.0f;
    return;
  }
  /* along the row: just past the next tab's middle that way (the tab in the hand is not counted), or past the row's end */
  float best = way > 0 ? 1e9f : -1e9f;
  for (int i : tabsSeen_) {
    if (i == st_.movingTab || (size_t)i >= panelPestanas_.size() || panelPestanas_[(size_t)i].w <= 0.0f) continue;
    const Rect &r = panelPestanas_[(size_t)i];
    if (!row.inside(r.x + 0.5f * r.w, r.y + 0.5f * r.h)) continue;
    const float m = col ? r.y + 0.5f * r.h : r.x + 0.5f * r.w;
    if (way > 0 ? m > along + 1.5f && m < best : m < along - 1.5f && m > best) best = m;
  }
  if (std::fabs(best) < 1e8f) along = best + (float)way * 2.0f;
  else along = way > 0 ? (col ? row.y + row.h - 4.0f : row.x + row.w - 4.0f) : (col ? row.y + 4.0f : row.x + 4.0f);
}
void Hud::grabCard(int item, float, float) {
  if (item < 0 || (size_t)item >= st_.items.size() || st_.items[(size_t)item].tipo != ItemPanel::Mosaico || st_.items[(size_t)item].pinKey.empty()) return;
  st_.movingCard = item;
}
int Hud::tileSlot() const {
  const int n = (int)st_.teselas.size();
  if (st_.movingTile < 0 || n < 1) return -1;
  if (st_.marco) {   /* (3.0.56) in the title bar: as many go before it as the others whose middle is left of the mouse */
    int slot = 0;
    for (int k = 0; k < n && (size_t)k < panelTeselas_.size(); k++)
      if (k != st_.movingTile && panelTeselas_[(size_t)k].w > 0.0f && panelTeselas_[(size_t)k].x + 0.5f * panelTeselas_[(size_t)k].w < mx_) slot++;
    return slot;
  }
  return panellayout::place((mx_ - movingGrab_ - contentX_) / std::max(0.01f, contentS_) + 0.5f * panellayout::share(contentW_, n), contentW_, n);
}

/* (v1.74) */
void Hud::toLetter(float my, float mx) {
  /* (3.0.56) with Juegos in its half, the strip pressed: this list's (Ajustes' index) or Juegos'. Dragging, the one pressed */
  if (mx >= 0.0f) lettersOwn_ = !gamesHalf_.on || st_.pestana == 1 || (!letters_.empty() && lettersBox_.inside(mx / sc_, my / sc_));
  if (gamesHalf_.on && st_.pestana != 1 && !lettersOwn_) {   /* (v1.89) its letters are in its half */
    inGames([my](Hud *h) { return h->toLetter(my), 0; });
    return;
  }
  const float most = std::max(0.0f, contenidoAlto_ - panelCuerpo_.h);
  if (settingsIndex()) {   /* (3.0.56) Ajustes' index: the list follows the pointer from one section to the next, not only to each one */
    const int n = (int)letters_.size();
    const float place = games::stripPlace(my / sc_ - panelCuerpo_.y, n, panelCuerpo_.h, settingsindex::kStep);
    if (!st_.categoryIndex.empty()) {
      if (place >= 0) settingsFocus(std::clamp(int(std::round(place)),0,n-1));
      return;
    }
    std::vector<float> starts(letters_.size());
    for (size_t k = 0; k < letters_.size(); k++) starts[k] = letters_[k].y;
    if (place >= 0.0f) st_.corrida = std::min(most, settingsindex::scrollFor(starts, place, most, panelCuerpo_.h, contenidoAlto_));
    return;
  }
  const int k = games::stripAt(my / sc_ - panelCuerpo_.y, (int)letters_.size(), panelCuerpo_.h);
  if (k < 0) return;
  st_.corrida = std::max(0.0f, std::min(most, letters_[(size_t)k].y));
}

bool Hud::settingsIndex() const { return !letters_.empty() && letters_.front().icon >= 0; }

/* (3.0.56) */
bool Hud::settingsStep(int dir) {
  if (!settingsIndex()) return false;
  const int n = (int)letters_.size(), from = std::max(0, settingsindex::here(settingsAt_));
  const int to = (from + (dir > 0 ? 1 : -1) + n) % n;
  if (!st_.categoryIndex.empty()) {
    if (n < 2) return false;   // A category on its own tab: the bumpers walk the tabs.
    settingsFocus(to);
    return true;
  }
  const float most = std::max(0.0f, contenidoAlto_ - panelCuerpo_.h);
  std::vector<float> starts(letters_.size());
  for (size_t k = 0; k < letters_.size(); k++) starts[k] = letters_[k].y;
  st_.corrida = std::min(most, settingsindex::scrollFor(starts, (float)to, most, panelCuerpo_.h, contenidoAlto_));
  st_.settingsHere = letters_[(size_t)to].text;
  padIntoSection(letters_[(size_t)to].text);
  return true;
}

/* (3.0.56) */
void Hud::settingsFocus(int k) {
  if (!settingsIndex() || k < 0 || (size_t)k >= letters_.size()) return;
  if (!st_.categoryIndex.empty()) {
    st_.requestedCategory = letters_[k].text;
    return;
  }
  const float most = std::max(0.0f, contenidoAlto_ - panelCuerpo_.h);
  std::vector<float> starts(letters_.size());
  for (size_t j = 0; j < letters_.size(); j++) starts[j] = letters_[j].y;
  st_.corrida = std::min(most, settingsindex::scrollFor(starts, (float)k, most, panelCuerpo_.h, contenidoAlto_));
}

/* (3.0.56) the ring, to a section's first control once the list stops there: from its heading's row up to the next heading */
void Hud::padIntoSection(const std::string &key) {
  padJumpRow_ = padJumpEnd_ = -1;
  for (size_t i = 0; i < st_.items.size(); i++)
    if (st_.items[i].letter == key && st_.items[i].icon >= 0) {
      padJumpRow_ = (int)i + 1, padJumpEnd_ = (int)st_.items.size();
      for (size_t j = i + 1; j < st_.items.size(); j++)
        if (!st_.items[j].letter.empty() && st_.items[j].icon >= 0) {
          padJumpEnd_ = (int)j;
          break;
        }
      return;
    }
}

int Hud::pageDock() const {
  const bool fromChip = isPage(st_.pestana) && st_.chipPage == st_.pestana;
  return (int)chippage::dockSide(fromChip, st_.halves && st_.ultrawide && !enColumna(), st_.tabsSide);
}

std::string Hud::backLabel() const {
  if (st_.launcherBack) return idioma::tr("Atrás");
  if (st_.effectsFromViewer && st_.pestana == 5 && st_.pageFrom < 0)
    return idioma::tr(st_.videoEffects ? "Vídeo" : "Juego");
  if (!st_.backTo.empty()) return st_.backTo;
  if (st_.pestana == 3 && st_.reportPage) return idioma::tr("Ajustes");   /* (3.0.56) the report's page: back to where Ajustes was */
  /* (3.0.30) Ajustes' list: back to its tiles, by the title, wherever the list is */
  if (st_.pestana == 3 && !st_.settingsSection.empty()) return st_.categoryTab ? std::string() : std::string(idioma::tr("Categorías"));
  // Gamepad off the tab row is one of Ajustes' categories: back to its tiles.
  if (st_.pestana == panellayout::kGamepadTab) return st_.dashboardChild || tabInRow(st_.pestana) ? std::string() : std::string(idioma::tr("Categorías"));
  if (!isPage(st_.pestana)) return std::string();
  const int from = st_.pageFrom;
  /* (3.1) a page pinned as a tab, opened from its tab: no way back, it is a tab */
  if (from < 0 && std::find(st_.ordenPestanas.begin(), st_.ordenPestanas.end(), st_.pestana) != st_.ordenPestanas.end()) return std::string();
  if (from == 0) return idioma::tr("3D");
  if (from > 0 && (size_t)from < st_.pestanas.size() && !isPage(from) && !st_.pestanas[(size_t)from].empty()) return st_.pestanas[(size_t)from];
  return idioma::tr("Hub");
}

bool Hud::passEditorBounds(float *x, float *y, float *w, float *h) const {
  if (!st_.panel || !st_.neuralPassEditor || passEditorBox_.w <= 0) return false;
  if (x) *x = passEditorBox_.x * sc_;
  if (y) *y = passEditorBox_.y * sc_;
  if (w) *w = passEditorBox_.w * sc_;
  if (h) *h = passEditorBox_.h * sc_;
  return true;
}

bool Hud::panelBounds(float *x, float *y, float *w, float *h) const {
  if (!st_.panel || panelCaja_.w <= 0.0f) return false;
  if (x) *x = panelCaja_.x * sc_;
  if (y) *y = panelCaja_.y * sc_;
  if (w) *w = panelCaja_.w * sc_;
  if (h) *h = panelCaja_.h * sc_;
  return true;
}

Hud::Hit Hud::hitDetalle(float mxa, float mya, int *item, int *sub, float *frac) const {
  if (item) *item = -1;
  if (sub) *sub = 0;
  if (frac) *frac = 0.0f;
  if (st_.panel && layoutEditor.open) {
    const float scale = sc_*layoutEditor.factor;
    for (int k = 0; k < hudlayout::Actions; ++k)
      if (layoutEditor.buttons[k].inside(mxa/scale,mya/scale)) {
        if (item) *item = k;
        return HitLayoutAction;
      }
    return HitPanel;
  }
  if (!st_.passiveNotice.empty()) return HitNone;
  if (st_.panelKeyboard && (st_.panel || st_.padLauncher.visible)) {
    const float mx = mxa / sc_, my = mya / sc_;
    const float *close = st_.padKbHide;
    if (Rect{close[0], close[1], close[2], close[3]}.inside(mx, my)) return HitPanelKey;
    for (size_t i = 0; i < st_.padKeys.size(); ++i) {
      const auto &k = st_.padKeys[i];
      if (Rect{k.x, k.y, k.w, k.h}.inside(mx, my)) {
        if (item) *item = (int)i;
        return HitPanelKey;
      }
    }
    if (item) *item = -2;   // Consume clicks on the backdrop without committing or discarding the draft.
    return HitPanelKey;
  }
  if (st_.padLauncher.visible && st_.dashboard.acceptsPointer() && !st_.padLauncher.pulse) {
    const auto &model = st_.dashboard;
    const auto inside = [&](Rect r) { return r.inside(mxa / sc_, mya / sc_); };
    for (const auto &key : consoleKeys_) {
      if (inside(key.first) && (!model.confirming || key.second == pad::A || key.second == pad::B)) {
        if (item) *item = key.second;
        return HitConsoleKey;
      }
    }
    if (!model.confirming && !model.picking()) {
      for (int i = 0; i < model.pages(); ++i)
        if (inside(consolePages_[i])) {
          if (item) *item = i;
          return HitConsolePage;
        }
      for (size_t i = 0; i < consoleLetters_.size(); ++i)
        if (inside(consoleLetters_[i])) {
          if (item) *item = int(i);
          return HitConsoleLetter;
        }
      if (model.browsing() && model.focus < int(consoleTiles_.size()) && inside(consoleTiles_[model.focus])) {
        if (item) *item = model.focus;
        return HitConsoleTile;
      }
      for (size_t i = 0; i < consoleTiles_.size(); ++i)
        if (inside(consoleTiles_[i])) {
          if (item) *item = (int)i;
          return HitConsoleTile;
        }
    }
    return HitNone;
  }
  if (!st_.panel) return hit(mxa, mya);
  const float mx = mxa / sc_, my = mya / sc_;
  /* (3.2.7) while the head calibration covers the screen only its way back is clickable: nothing of the panel behind */
  if (st_.headCal.on) return headCalClose_.w > 0.0f && headCalClose_.inside(mx, my) ? HitHeadCalClose : HitNone;
  /* (1.98) the MAKO FG offer, on top of everything: until it is answered, nothing else is clicked */
  if (st_.makoOffer.on && makoBox_.w > 0.0f) return makoMain_.inside(mx, my) ? HitMakoInstall : makoSkip_.inside(mx, my) ? HitMakoSkip : HitMakoBox;
  /* (2.8.2) and the first start's plugin picker the same way: a row (sub), its buttons, or the rest of the screen, which does nothing */
  if (st_.picker.on && pickerBox_.w > 0.0f) {
    if (pickerMain_.inside(mx, my)) return HitPickerMain;
    if (pickerSkip_.inside(mx, my)) return HitPickerSkip;
    if (pickerList_.inside(mx, my))
      for (size_t k = 0; k < pickerRows_.size(); k++)
        if (pickerRows_[k].w > 0.0f && pickerRows_[k].inside(mx, my)) {
          if (sub) *sub = (int)k;
          return HitPickerRow;
        }
    return HitPickerBox;
  }
  if (st_.unifiedGames && !st_.library.modal()) {
    if (clearSearch_.w > 0 && clearSearch_.inside(mx,my)) {
      if (item) *item = 1;
      if (sub) *sub = desktophome::ClearSearch;
      return HitPanelItem;
    }
    if (st_.library.editing && searchBox_.w>0 && searchBox_.inside(mx,my)) {
      for (const auto &result : searchResults_) if (result.second.inside(mx,my)) {
        if (item) *item = result.first;
        if (sub) *sub = desktophome::SearchPick;
        return HitPanelItem;
      }
      return HitPanel;
    }
  }
  if (st_.unifiedGames && st_.library.modal()) {
    if (item) *item = st_.library.row;
    for (const auto &target : libraryButtons_) {
      if (!target.second.inside(mx,my)) continue;
      if (sub) *sub = target.first;
      return HitPanelItem;
    }
    if (libraryBox_.inside(mx,my)) return HitPanel;
    if (sub) *sub = desktophome::Dismiss;
    return HitPanelItem;
  }
  if (st_.full3dHint && full3dHintBox_.inside(mx, my)) return HitFull3dHint;   /* (2.2) the Full 3D hint's card, over the panel */
  /* (3.1) the window's edges and corners resize it: a band inside its border (the canvas ends a few points past it) */
  if (st_.marco && st_.windowLayout() && panelCaja_.w > 0.0f)
    if (const int e = panelwindow::edgesAt({panelCaja_.x, panelCaja_.y, panelCaja_.w, panelCaja_.h}, mx, my); e != panelwindow::None) {
      if (sub) *sub = e;
      return HitPanelResize;
    }
  /* (v1.23) the preview's line, outside the column */
  if (rayaZona_.w > 0.0f && rayaZona_.inside(mx, my) && !panelCaja_.inside(mx, my) && !passEditorBox_.inside(mx, my)) return HitPanelRaya;
  /* the languages' list hangs on top of everything (and may go a little below the header) */
  if (st_.menuIdioma)
    for (size_t k = 0; k < panelIdiomaOpc_.size(); k++)
      if (panelIdiomaOpc_[k].inside(mx, my)) {
        if (sub) *sub = (int)k;
        return HitPanelIdiomaOpcion;
      }
  /* (v1.17) a tile's menu: 2000 + the option */
  if (st_.teselaMenu >= 0)
    for (size_t k = 0; k < panelMenuOpc_.size(); k++)
      if (panelMenuOpc_[k].inside(mx, my)) {
        if (k < st_.menuGrises.size() && st_.menuGrises[k]) return HitNone;   /* (2.0) off because of another one */
        if (sub) *sub = 2000 + (int)k;
        return HitPanelTesela;
      }
  /* (v1.16) the open drop-down's options: its row and 100 + the option's number */
  if (st_.desplegado >= 0)
    for (size_t k = 0; k < panelDespOpc_.size(); k++)
      if (panelDespOpc_[k].w > 0.0f && panelDespOpc_[k].h > 0.0f && panelDespOpc_[k].inside(mx, my)) {
        if (item) *item = st_.desplegado;
        if (sub) *sub = 100 + (int)(panelDropdownFirst_ + k);
        return HitPanelItem;
      }
  /* (v1.18) the rest of a drop-down by groups (its background, its titles, its scroll buttons): sub 50, which does nothing
     (it does not even close it) */
  if (st_.desplegado >= 0 && (size_t)st_.desplegado < st_.items.size() && !st_.items[(size_t)st_.desplegado].grupos.empty() &&
      panelDespCaja_.inside(mx, my)) {
    if (item) *item = st_.desplegado;
    /* the cross 51; each scroll button its own (52 to 55: the panel repaints when what is under the mouse changes, and that
       is how it starts scrolling), and the background 50 */
    int s = despCerrar_.inside(mx, my) ? 51 : 50;
    for (int g = 0; g < 2; g++)
      for (int d = 0; d < 2; d++)
        if (despBoton_[g][d].inside(mx, my)) s = 52 + g * 2 + d;
    if (sub) *sub = s;
    return HitPanelItem;
  }
  if (st_.marco && panelError_.inside(mx, my)) return HitPanelError;   /* (v1.18) in the frame, outside the card */
  if (st_.marco && panelPuerto_.inside(mx, my)) return HitPanelPuerto3D;
  if (st_.marco && panelFull3d_.inside(mx, my)) return HitPanelFull3d;   /* (2.0) */
  if (st_.marco && panel2d_.inside(mx, my)) return HitPanel2D;   /* (3.1) */
  if (st_.marco && panelShaderHub_.inside(mx, my)) return HitPanelShaderHub;   /* (3.2.14) */
  if (st_.marco)   /* (v1.18) the top bar's screens */
    for (size_t k = 0; k < panelPantallas_.size(); k++)
      if (panelPantallas_[k].inside(mx, my)) {
        if (sub) *sub = (int)k;
        return HitPanelPantalla;
      }
  /* (1.98) a store's icon next to Juegos' title (in the games' half too, which may be outside the card) */
  if (!st_.menuIdioma && st_.teselaMenu < 0 && st_.desplegado < 0)
    if (panelStoreSync_.w>0 && panelStoreSync_.inside(mx,my)) return HitPanelStoreSync;
  if (!st_.menuIdioma && st_.teselaMenu < 0 && st_.desplegado < 0)
    for (size_t k = 0; k < panelStores_.size(); k++)
      if (panelStores_[k].inside(mx, my)) {
        if (sub) *sub = (int)k;
        return HitPanelStore;
      }
  if (st_.neuralPassEditor && passEditorBox_.inside(mx, my)) return rowsHit(mx, my, item, sub, frac);
  if (!panelCaja_.inside(mx, my)) return HitNone;
  if (panelConsole_.w > 0 && panelConsole_.inside(mx, my)) return HitPanelConsole;
  if (panelCerrar_.inside(mx, my)) return HitPanelCerrar;
  if (st_.marco && panelVolver_.inside(mx, my)) return HitPanelVolver;   /* (v1.16) */
  if (st_.marco && panelBack_.w > 0.0f && panelBack_.inside(mx, my)) return HitPanelBack;   /* (v1.77) */
  for (size_t k = 0; k < panelPages_.size(); k++)   /* (2.2) */
    if (panelPages_[k].w > 0.0f && panelPages_[k].inside(mx, my)) {
      if (sub) *sub = (int)k;
      return HitPanelPage;
    }
  if (panelDebugView_.w > 0.0f && panelDebugView_.inside(mx, my)) return HitPanelDebugView;   /* (3.1) */
  if (panelFijar_.inside(mx, my)) return HitPanelFijar;
  if (panelEsquina_.inside(mx, my)) return HitPanelRedimensionar;
  if (panelLogo_.inside(mx, my)) {   /* the logo: the first tab */
    if (sub) *sub = 0;
    return HitPanelPestana;
  }
  /* (v1.86) not `panelIdioma_`: it is the place of its tile, which is hit as a tile further down. Answered here, it could not be dragged
     (Rodolfo: «no me deja arrastrar la pestaña de idioma») */
  if (panelActualizar_.inside(mx, my)) return HitPanelActualizar;
  if (panelCopiar_.inside(mx, my)) return HitPanelCopiar;
  if (panelEspera_.w > 0.0f && panelEspera_.inside(mx, my)) {   /* (3.1) */
    if (sub) *sub = panelEsperaFlecha_[0].inside(mx, my) ? 0 : panelEsperaFlecha_[1].inside(mx, my) ? 1 : 2;
    return HitPanelEspera;
  }
  for (int k = 0; k < 2; k++)   /* (3.1) the window's pill */
    if (st_.marco && panelWinMode_[k].w > 0.0f && panelWinMode_[k].inside(mx, my)) {
      if (sub) *sub = k;
      return HitPanelWindowMode;
    }
  for (size_t i = 0; i < panelPinPestana_.size(); i++)   /* (v1.18) the tab's pin, before the tab */
    if (panelPinPestana_[i].inside(mx, my)) {
      if (sub) *sub = (int)i;
      return HitPanelPinPestana;
    }
  for (size_t j = 0; j < std::size(titlePages_); j++)
    if (st_.marco && titlePages_[j].w > 0.0f && titlePages_[j].inside(mx, my)) {
      const int i = pinnedtabs::kQuickPages[j];
      if ((size_t)i < st_.pestanaGris.size() && st_.pestanaGris[(size_t)i]) return HitPanel;
      if (sub) *sub = i;
      return HitPanelPestana;
    }
  for (size_t i = 0; i < panelPestanas_.size(); i++)
    if (panelPestanas_[i].inside(mx, my)) {
      if ((i < st_.pestanaGris.size() && st_.pestanaGris[i]) || (st_.sin3D && i == 0)) return HitPanel;   /* (v1.16) in grey: it does not open */
      if (sub) *sub = (int)i;
      return HitPanelPestana;
    }
  /* (v1.16) the small tiles, and full screen nothing is dragged */
  if (st_.marco)
    for (size_t k = 0; k < panelTeselas_.size() && k < st_.teselas.size(); k++)
      if (panelTeselas_[k].inside(mx, my) && !st_.teselas[k].id.empty() && !st_.teselas[k].apagada) {
        /* (v1.17) its arrow opens or closes its menu: 1000 + the tile */
        if (sub) *sub = k < panelTeselaFlecha_.size() && panelTeselaFlecha_[k].inside(mx, my) ? 1000 + (int)k : (int)k;
        return HitPanelTesela;
      }
  /* (v1.79) the interface's edges; with a list hanging open, the click only closes it */
  if (st_.marco && !st_.windowLayout() && !st_.menuIdioma && st_.teselaMenu < 0 && st_.desplegado < 0)
    for (int g = 0; g < 2; g++)
      if (panelGrip_[g].w > 0.0f && panelGrip_[g].inside(mx, my)) {
        if (sub) *sub = g;
        return HitPanelWidth;
      }
  if (gamesHalf_.on) {   /* (v1.89) Juegos' half, with the same code */
    int row = -1;
    const Hit h = inGames([&](Hud *self) {
      const Hit s = self->stripHit(mx, my);
      return s != HitNone ? s : self->panelCuerpo_.inside(mx, my) ? self->rowsHit(mx, my, &row, sub, frac) : HitNone;
    });
    if (h != HitNone) {
      if (item) *item = row < 0 ? -1 : kGamesRow + row;
      return h;
    }
  }
  if (const Hit s = stripHit(mx, my); s != HitNone) return s;
  if (!st_.marco && my < panelCaja_.y + 106.0f) return HitPanelTitulo;
  if (st_.marco && st_.windowLayout() && my < panelCaja_.y + 56.0f) return HitPanelTitulo;   /* (v1.16) the window, by its bar */
  return rowsHit(mx, my, item, sub, frac);
}

Hud::Hit Hud::stripHit(float mx, float my) const {
  if (edgeBox_.w > 0.0f && edgeBox_.inside(mx, my)) return HitPanelEdge;   /* (v1.76) */
  if (!letters_.empty() && lettersBox_.inside(mx, my)) return HitPanelLetters;   /* (v1.74) */
  return HitNone;
}

Hud::Hit Hud::rowsHit(float mx, float my, int *item, int *sub, float *frac) const {
  if (!panelCuerpo_.inside(mx, my) && !(st_.neuralPassEditor && passEditorBox_.inside(mx, my))) return HitPanel;
  /* (v1.61) the bar on the right, before the rows: the area it is taken by is wider than the thumb and steps a little on the row's edge,
     but there is no button there */
  if (panelScrollCaja_.w > 0.0f && panelScrollCaja_.inside(mx, my)) return HitPanelScroll;
  if (listRuns_ && !st_.unifiedGames) return HitPanel;
  if (st_.unifiedGames && !listRuns_ && my >= panelCuerpo_.y + desktophome::toolbar(panelCuerpo_.w))
    for (const auto &arrow : shelfArrows_)
      if (arrow.second.inside(mx, my)) {
        if (sub) *sub = arrow.first;
        return HitShelfTurn;
      }
  // A jacket of the favourites' row stands for its cover in the grid.
  if (st_.unifiedGames && !listRuns_ && my >= panelCuerpo_.y + desktophome::toolbar(panelCuerpo_.w))
    for (const auto &jacket : shelfBoxes_)
      if (jacket.second.inside(mx, my)) {
        if (item) *item = jacket.first;
        if (sub) *sub = 0;
        return HitPanelItem;
      }
  for (size_t i = 0; i < zonas_.size() && i < st_.items.size(); i++) {
    const ZonaItem &z = zonas_[i];
    if (z.caja.w <= 0.0f || !z.caja.inside(mx, my)) continue;
    if (st_.unifiedGames && !desktophome::pinned(int(i)) &&
        (listRuns_ || (my < panelCuerpo_.y + desktophome::toolbar(panelCuerpo_.w) &&
                       !(i == 0 && desktophome::belowFeature(panelCuerpo_.w,panelCuerpo_.h))))) continue;

    if (i < rowFocus_.size() && rowFocus_[i] < 0.5f) {   /* (3.0.56) a faded section's row: first its section comes into focus */
      if (sub) *sub = rowSection_[i];
      return HitSettingsFaded;
    }
    const ItemPanel &it = st_.items[i];
    if (item) *item = (int)i;
    switch (it.tipo) {
      case ItemPanel::Interruptor:   /* in grey it is not turned on (if it was already set, it can be turned off) */
        /* (v1.18) an effect's handle (it is dragged) and its little cross (it removes it), even if it is in grey */
        if (it.arrastrable && z.agarre.inside(mx, my)) {
          if (sub) *sub = 2;
          return HitPanelItem;
        }
        if (it.borrable && z.aspa.inside(mx, my)) {
          if (sub) *sub = 3;
          return HitPanelItem;
        }
        /* (v1.18) the arrow and the label of a foldable one: they fold, even if it is in grey */
        if (it.plegable && !z.subs.empty() && z.subs[0].inside(mx, my)) {
          if (sub) *sub = 1;
          return HitPanelItem;
        }
        return it.apagado && !it.valor && !it.descargable ? HitPanel : HitPanelItem;
      case ItemPanel::Seccion:
        return it.plegable ? HitPanelItem : HitPanel;
      case ItemPanel::Juego:
        if (it.gris) return HitPanel;   /* (v1.16) in grey, still */
        if (st_.unifiedGames && i == 0 &&
            !z.pista.inside(mx, my) && !z.agarre.inside(mx, my) &&
            std::none_of(z.subs.begin(), z.subs.end(), [&](const Rect &r) { return r.inside(mx, my); }))
          return HitPanel;
        /* 1 the little pill, 2 the gear, 3 the effects, 4 the eye, 5 the star, 6 the shield. (v1.75) All of them, and not the first three:
           the eye's click fell through to the cover and started the game (Rodolfo: «dar click a ocultar esta abriendo el juego») */
        for (size_t k = 0; k < z.subs.size(); k++)
          if (z.subs[k].inside(mx, my) && sub) *sub = (int)k + 1;
        return HitPanelItem;
      case ItemPanel::Texto:   /* (v1.15) the whole row starts typing in the field */
        return HitPanelItem;
      case ItemPanel::Linea:
        if (!z.subs.empty() && z.subs[0].inside(mx, my)) {
          if (sub) *sub = 0;
          return HitPanelItem;
        }
        return HitPanel;
      case ItemPanel::Tarjeta:   /* (3.0.34) its buttons; the card itself does nothing */
        for (size_t k = 0; k < z.subs.size(); k++)
          if (z.subs[k].inside(mx, my)) {
            if (k < it.estadosOpc.size() && it.estadosOpc[k] == 2) return HitPanel;
            if (sub) *sub = (int)k;
            return HitPanelItem;
          }
        return HitPanel;
      case ItemPanel::Opciones:
        for (size_t k = 0; k < z.subs.size(); k++)
          if (z.subs[k].inside(mx, my)) {
            if (k < it.estadosOpc.size() && it.estadosOpc[k] == 2) return HitPanel;   /* (v1.86) in grey */
            if (sub) *sub = (int)k;
            return HitPanelItem;
          }
        return HitPanel;
      case ItemPanel::Desplegable:   /* (v1.16) its box: opening or closing the list (the options go above, before) */
        return HitPanelItem;
      case ItemPanel::Deslizador: {
        if (it.apagado) return HitPanel;   /* (3.0.6) in grey: another option makes it do nothing (option_conflicts.h) */
        if (it.fracDefecto >= 0.0f && !z.subs.empty() && z.subs[0].inside(mx, my)) {   /* (v1.16, PR #1) its arrow */
          if (sub) *sub = 1;
          if (frac) *frac = it.fracDefecto;
          return HitPanelItem;
        }
        const Rect p{z.pista.x - 12.0f, z.caja.y, z.pista.w + 24.0f, z.caja.h};
        if (!p.inside(mx, my)) return HitPanel;
        if (frac) *frac = std::max(0.0f, std::min(1.0f, (mx - z.pista.x) / std::max(1.0f, z.pista.w)));
        return HitPanelItem;
      }
      case ItemPanel::Fila:
        if (!z.subs.empty() && z.subs[0].inside(mx, my)) {
          if (sub) *sub = 1;
          return HitPanelItem;
        }
        return HitPanel;
      case ItemPanel::Atajo:
        /* the arrow to go back to the factory one is 1; (v1.80) the cross, 3; the rest of the row, the key (0) */
        if (!it.borrable && z.aspa.inside(mx, my)) return HitPanel;   /* where the cross was: a second click does not start waiting for a key */
        if (sub) *sub = z.aspa.inside(mx, my) ? 3 : (z.subs.size() > 1 && z.subs[1].inside(mx, my)) ? 1 : 0;
        return HitPanelItem;
      case ItemPanel::Mosaico:   /* (3.0.30) the whole tile (3.1: dragged onto the tab row, it is pinned there) */
        if (sub) *sub = 0;
        return HitPanelItem;
      case ItemPanel::Avisos:    /* a chip (its section), or the strip's button (100) */
        for (size_t k = 0; k < z.subs.size(); k++)
          if (z.subs[k].inside(mx, my)) {
            if (sub) *sub = k + 1 == z.subs.size() && !it.valorTexto.empty() ? 100 : (int)k;
            return HitPanelItem;
          }
        return HitPanel;
      case ItemPanel::Boton:
        if (it.borrable && z.aspa.inside(mx, my)) {   /* (v1.18) its little cross, even if the button is in grey */
          if (sub) *sub = 3;
          return HitPanelItem;
        }
        if (it.valor && !z.subs.empty() && z.subs[0].inside(mx, my)) {
          if (sub) *sub = 0;
          return HitPanelItem;
        }
        return HitPanel;
      default:
        return HitPanel;
    }
  }
  return HitPanel;
}

float Hud::fracDeslizador(int item, float mxa) const {
  if (item < 0 || (size_t)item >= st_.items.size()) return 0.0f;
  /* (v1.16, PR #1) a row out of view has no track: it stays where it was */
  if ((size_t)item >= zonas_.size() || zonas_[(size_t)item].pista.w <= 0.0f) return st_.items[(size_t)item].frac;
  const Rect &p = zonas_[(size_t)item].pista;
  return std::max(0.0f, std::min(1.0f, (mxa / sc_ - p.x) / std::max(1.0f, p.w)));
}

int Hud::destinoFila() const {
  if (st_.moviendoFila < 0) return -1;
  /* the headers of the other effects that are above the mouse: that is the place */
  int k = 0;
  for (size_t i = 0; i < st_.items.size() && i < zonas_.size(); i++) {
    if (!st_.items[i].arrastrable || (int)i == st_.moviendoFila) continue;
    if (zonas_[i].yCentro < my_) k++;
  }
  return k;
}

bool Hud::vistaPantalla(float *x, float *y, float *w, float *h, float *corte) const {
  if (vistaRect_.w <= 0.0f || vistaRect_.h <= 0.0f || lienzoW_ <= 0.0f || lienzoH_ <= 0.0f) return false;
  *x = vistaRect_.x / lienzoW_, *y = vistaRect_.y / lienzoH_, *w = vistaRect_.w / lienzoW_, *h = vistaRect_.h / lienzoH_;
  *corte = corteVista_ / lienzoW_;
  return true;
}

bool Hud::movePreviewSplit(float delta) {
  const int view = vistaClase();
  if (view < 0 || vistaRect_.w <= 0.0f) return false;
  float &position = st_.vistaRaya[view];
  const float next = std::clamp(position + delta, 0.02f, 0.98f);
  if (position == next) return false;
  position = next;
  return true;
}

// A re-mapped surface gets a pointer enter at the old screen position.
// Neither that event nor a cached coordinate should move the new layout.
void Hud::resetPanelMotion() {
  // After first opening, both compositor and CPU transitions only fade.
  stationaryPanel_ = waitForMotion_ = true;
  mx_ = my_ = -1.f;
  edgeIn_ = -1;
  edgeHold_ = false;
  shelfDrift_ = shelfWheel_ = 0;
  shelfStill_ = -1e9f;
  shelfHeld_ = 0;
  shelfAsked_ = -1;
  forgetAnimations();
}

void Hud::setMouse(float x, float y) {
  if (x >= 0 && y >= 0) waitForMotion_ = false;
  const float nx = x / sc_, ny = y / sc_;
  if (nx != mx_ || ny != my_) {   /* (v1.77) only when it is the mouse that moves, and not the list under it; nor when it is being scrolled with the mouse */
    const double t = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    auto hold = [&](Hud *h) { return h->edgeHold_ = h->onCoverButton(nx, ny) && (h->edgeHold_ || h->edgeIn_ < 0.0 || t - h->edgeIn_ < edge::kApproach); };
    hold(this);
    if (gamesHalf_.on) inGames(hold);   /* (v1.89) */
  }
  if (nx >= 0 && ny >= 0 && nx != mx_ && lienzoW_ > 0 &&
      !(st_.neuralPassEditor && (panelCaja_.inside(nx, ny) || passEditorBox_.inside(nx, ny))))
    followColumnPointer(nx / lienzoW_);
  mx_ = nx, my_ = ny;
}

bool Hud::followColumnPointer(float fraction) {
  if (!st_.panel || !st_.marco || st_.windowLayout() || !enColumna() || st_.pad || st_.arrastrandoRaya ||
      st_.arrastrando >= 0 || st_.moviendoFila >= 0 || st_.desplegado >= 0 || st_.teselaMenu >= 0 || st_.menuIdioma) return false;
  const int side = fraction < 0.42f ? (int)pinnedtabs::Side::Left : fraction > 0.58f ? (int)pinnedtabs::Side::Right : floatingSide_;
  if (side == floatingSide_) return false;
  floatingSide_ = side;
  passLastDivider_ = -1.0f;
  columnDodging_ = false;
  return true;
}

bool Hud::stripSide() {
  const bool before = stripLeft_;
  if (my_ >= panelCuerpo_.y - 60.0f && my_ <= panelCuerpo_.y + panelCuerpo_.h + 60.0f && mx_ >= 0.0f) {
    const float at = (mx_ - panelCuerpo_.x) / std::max(1.0f, panelCuerpo_.w);
    if (at < 0.42f) stripLeft_ = true;
    else if (at > 0.58f) stripLeft_ = false;   /* in the middle it stays where it is */
  }
  return stripLeft_ != before;
}

bool Hud::onCoverButton(float x, float y) const {
  for (size_t i = 0; i < zonas_.size() && i < st_.items.size(); i++) {
    if (st_.items[i].tipo != ItemPanel::Juego) continue;
    const ZonaItem &z = zonas_[i];
    if (z.gear.inside(x, y) || (!z.subs.empty() && z.subs[0].inside(x, y))) return true;
  }
  return false;
}

float Hud::edgeSpeed() const {
  if (st_.library.modal() || (st_.unifiedGames && st_.library.editing)) return 0;
  if (edgeHold_ && st_.pestana == 1) return 0.0f;   /* (v1.77) */
  /* (1.98) nor with the controller's ring in sight: the mouse left still near an edge scrolled the list under the focus, and the focus
     went from cover to cover (Rodolfo: «las portadas de juego tiemblan») */
  if (layoutEditor.open || !st_.panel || !st_.edgeScroll || st_.pad || st_.desplegado >= 0 || st_.teselaMenu >= 0 || st_.chipMenu >= 0 || st_.menuIdioma || st_.arrastrando >= 0 || st_.moviendoFila >= 0 || !panelCuerpo_.inside(mx_, my_))
    return 0.0f;
  return edge::speed(my_ - panelCuerpo_.y, panelCuerpo_.h, st_.corrida, std::max(0.0f, contenidoAlto_ - panelCuerpo_.h), st_.pestana != 1);
}

bool Hud::autodesplazar(float dt) {
  if (overGames() && st_.pestana != 1) return inGames([dt](Hud *h) { return h->autodesplazar(dt); });   /* (v1.89) */
  if (const float v = edgeSpeed(); v != 0.0f && autoDir_ == 0) {
    const double t = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    if (edgeIn_ < 0.0) edgeIn_ = t;
    if (t - edgeIn_ < edge::wait(st_.pestana == 1)) return false;   /* (v1.76) */
    if (animar_) return false;   /* (v1.73) it goes in the painting itself, a frame of the compositor each time (dibujaPanel) */
    const float before = st_.corrida;
    st_.corrida = std::max(0.0f, std::min(std::max(0.0f, contenidoAlto_ - panelCuerpo_.h), before + v * std::max(0.0f, std::min(dt, 0.1f))));
    return st_.corrida != before;
  }
  if (autoDir_ == 0 || autoGrupo_ < 0 || autoGrupo_ > 1) return false;
  const double t = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count() - autoDesde_;
  /* nor too fast (Rodolfo: «just not extremely quick»): it starts at ~4 lines per second and reaches ~10 */
  const float v = 140.0f + 180.0f * (float)std::min(1.0, std::max(0.0, t) / 1.5);
  float &c = st_.despCorrida[autoGrupo_];
  const float antes = c;
  c = std::max(0.0f, std::min(despTope_[autoGrupo_], c + (float)autoDir_ * v * std::max(0.0f, std::min(dt, 0.1f))));
  return c != antes;
}

int Hud::shelfAt(float x, float y, desktophome::ShelfPoint &point) const {
  // Use the last painted hit boxes even when there was no preceding mouse move.
  if (!st_.panel || !st_.unifiedGames || st_.library.modal() || !shelfShown()) return -1;
  int row = -1, sub = -1;
  if (hitDetalle(x,y,&row,&sub,nullptr) != HitPanelItem || sub != 0 ||
      row < desktophome::firstCover || size_t(row) >= st_.items.size()) return -1;
  const auto &card = st_.items[row];
  if (!card.favourite || card.gris || card.hidden || card.notInstalled) return -1;
  // The jacket and the grid share a row. Only the visible jacket opens this menu.
  for (const auto &jacket : shelfBoxes_) {
    if (jacket.first == row && jacket.second.inside(x/sc_,y/sc_)) {
      point = {x/sc_,y/sc_,shelfRevision_};
      return row;
    }
  }
  return -1;
}

bool Hud::shelfTurn(int by) {
  if (st_.library.modal() || shelfCount_ < 2 || by == 0) return false;
  const int to = shelfRing_ ? shelfFocus_ + by : std::clamp(shelfFocus_ + by, 0, shelfCount_ - 1);
  if (to == shelfFocus_) return false;
  shelfFocus_ = to;
  return true;
}

bool Hud::shelfWheel(float by) {
  constexpr float notch = 30;   // A wheel's click arrives as 37.5; a touchpad adds up to it.
  if (by == 0 || !st_.unifiedGames || shelfArea_.w <= 0 || !shelfArea_.inside(mx_, my_)) return shelfWheel_ = 0, false;
  if (!shelfRing_ && (by > 0 ? shelfFocus_ >= shelfCount_ - 1 : shelfFocus_ <= 0)) return shelfWheel_ = 0, false;
  if ((by > 0) != (shelfWheel_ > 0)) shelfWheel_ = 0;
  shelfWheel_ += by;
  const int steps = int(shelfWheel_ / notch);
  if (steps) shelfWheel_ -= float(steps) * notch, shelfTurn(steps);
  return true;
}

void Hud::correr(float cuanto) {
  if (layoutEditor.open) return;
  if (st_.unifiedGames && st_.library.modal()) return;
  if (st_.unifiedGames && st_.library.editing && !st_.picker.on && !st_.makoOffer.on &&
      searchBox_.w > 0 && searchBox_.inside(mx_,my_)) {
    if (!searchResults_.empty() && cuanto != 0) {
      const int last = searchResults_.back().first - desktophome::firstCover;
      const int end = int(st_.items.size()) - desktophome::firstCover - 1;
      st_.library.match = std::clamp(last + (cuanto > 0 ? 1 : -1),0,std::max(0,end));
    }
    return;
  }
  if (st_.panelKeyboard && !padpanel::modal(st_)) return;
  if (!st_.picker.on && st_.desplegado < 0 && shelfWheel(cuanto)) return;
  if (st_.picker.on) {   /* (2.8.2) the plugin picker's rows, and nothing behind it */
    pickerScroll_ = std::max(0.0f, std::min(pickerScroll_, pickerMaxScroll_) + cuanto);   /* the drawing keeps it under its end */
    return;
  }
  if (videoDropdownRow_ >= 0 && st_.desplegado == videoDropdownRow_) {
    st_.despCorrida[0] = std::clamp(st_.despCorrida[0] + cuanto, 0.0f, videoDropdownMaxScroll_);
    return;
  }
  /* (v1.18) with a drop-down by groups open, the wheel scrolls the group it has below it (and not the list behind) */
  if (st_.desplegado >= 0 && (size_t)st_.desplegado < st_.items.size() && !st_.items[(size_t)st_.desplegado].grupos.empty()) {
    for (int g = 0; g < 2; g++)
      if (despGrupo_[g].inside(mx_, my_)) st_.despCorrida[g] = std::max(0.0f, std::min(despTope_[g], st_.despCorrida[g] + cuanto));
    return;
  }
  if (st_.neuralPassEditor && passEditorBox_.inside(mx_, my_)) {
    scrollRows(true, cuanto);
    return;
  }
  if (overGames() && st_.pestana != 1) {   /* (v1.89) the wheel, in the half the mouse is on */
    inGames([cuanto](Hud *h) { return h->correr(cuanto), 0; });
    return;
  }
  const float tope = std::max(0.0f, contenidoAlto_ - panelCuerpo_.h);
  st_.corrida = std::max(0.0f, std::min(tope, st_.corrida + cuanto));
}

bool Hud::askBounds(float *x, float *y, float *w, float *h) const {
  if ((!st_.ask && !st_.padDeskHints && st_.padGameGuide == pad::GameGuideView::Hidden && !st_.compactDepthCard && !st_.padLauncher.visible &&
       st_.passiveNotice.empty()) || askPanel_.w <= 0.0f) return false;
  if (x) *x = askPanel_.x * sc_;
  if (y) *y = askPanel_.y * sc_;
  if (w) *w = askPanel_.w * sc_;
  if (h) *h = askPanel_.h * sc_;
  return true;
}

bool Hud::oemAskBounds(float *x, float *y, float *w, float *h) const {
  if (!st_.oemAsk || oemBox_.w <= 0.0f) return false;
  *x = oemBox_.x * sc_, *y = oemBox_.y * sc_, *w = oemBox_.w * sc_, *h = oemBox_.h * sc_;
  return true;
}

Hud::Rect Hud::controlBounds() const {
  /* with the bolt's menu open, the box that covers it all: the input region needs it */
  float x0 = pillPanel_.x, y0 = pillPanel_.y, x1 = x0 + pillPanel_.w, y1 = y0 + pillPanel_.h;
  if (menuRend_.w > 0.0f) {
    x0 = std::min(x0, menuRend_.x);
    x1 = std::max(x1, menuRend_.x + menuRend_.w);
    y0 = std::min(y0, menuRend_.y);
    y1 = std::max(y1, menuRend_.y + menuRend_.h);
  }
  return {x0,y0,x1-x0,y1-y0};
}

bool Hud::pillBounds(float *x, float *y, float *w, float *h) const {
  if (!st_.overlayOn || pillPanel_.w <= 0.0f) return false;
  const Rect r = controlMap_.bounds(controlBounds());
  if (x) *x = r.x*sc_;
  if (y) *y = r.y*sc_;
  if (w) *w = r.w*sc_;
  if (h) *h = r.h*sc_;
  return true;
}

bool Hud::huecoDeLaPastilla(float *x, float *y, float *w, float *h) const {
  if (W_ <= 0 || sc_ <= 0) return false;
  const Rect r = hudlayout::strip(layout,hudlayout::Controls,W_/sc_,H_/sc_,6,0,0,st_.fgEdge,st_.fgEdge && st_.gpu.available);
  if (x) *x = r.x*sc_;
  if (y) *y = r.y*sc_;
  if (w) *w = r.w*sc_;
  if (h) *h = r.h*sc_;
  return true;
}

Hud::Hit Hud::hit(float mxa, float mya) const {
  if (st_.launcherCover.on && !st_.panel) return HitNone;   // faded while the launcher has the controller: nothing to click
  if (!st_.passiveNotice.empty() || st_.padLauncher.visible || st_.padDeskHints ||
      (st_.padGameGuide != pad::GameGuideView::Hidden && !st_.overlayOn && !st_.ask && !st_.oemAsk))
    return HitNone;
  float mx = mxa / sc_, my = mya / sc_;
  if (st_.panel) return hitDetalle(mxa, mya, nullptr, nullptr, nullptr);
  if (poseCaptureBox_.w > 0.0f && poseCaptureBox_.inside(mx, my)) return HitPoseCapture;
  if (st_.oemAsk && oemBox_.w > 0.0f && oemBox_.inside(mx,my)) {
    const auto q = oemMap_.local(mx,my);
    return oemYes_.inside(q.x,q.y) ? HitOemYes : oemNo_.inside(q.x,q.y) ? HitOemNo : HitOemBox;
  }
  if (st_.ask) {
    const auto q = askMap_.local(mx,my);
    if (askClose_.inside(q.x,q.y)) return HitAskClose;
    if (askActualizar_.inside(q.x,q.y)) return HitAskActualizar;
    if (askLuego_.inside(q.x,q.y)) return HitAskLuego;
    if (askNoAvisar_.inside(q.x,q.y)) return HitAskNoAvisar;
    if (askAyuda_.inside(q.x,q.y)) return HitAskAyuda;
    if (askConv_.inside(q.x,q.y)) return HitAskConv;
    if (askFlat_.inside(q.x,q.y)) return HitAskFlat;   /* (v1.16) the question's 2D */
    if (askSbs_.inside(q.x,q.y)) return HitAskSbs;
    if (askDont_.inside(q.x,q.y)) return HitAskDont;
  }
  /* (v1.18) the frame generation menu (with the pill hidden too) */
  const auto d = drawerMap_.local(mx,my);
  if (st_.menuFg && menuFg_.inside(d.x,d.y)) {
    for (int f = 0; f < kFgRows; f++)
      for (int k = 0; k < 8; k++)   /* one in grey is there for its card, and a click on it is a click on the menu's ground */
        if (fgOpc_[f][k].w > 0.0f && fgOpc_[f][k].inside(d.x,d.y)) return fgCan_[f][k] ? (Hit)(HitFgOpcion0 + f * 8 + k) : HitFgFondo;
    return HitFgFondo;
  }
  if (!st_.overlayOn) return HitNone;
  const auto local = controlMap_.local(mx,my);
  mx = local.x;
  my = local.y;
  if (previewingPill()) return pillPanel_.inside(mx, my) ? HitExpandPill : HitNone;
  if (sw3D_.inside(mx, my)) return Hit3D;   /* the power button */
  if (pillModo_.w > 0.0f && pillModo_.inside(mx, my)) return HitModoRed;   /* Neural | Rendimiento, live */
  if (!st_.fg.outsideOnly && btnOem_.w > 0.0f && btnOem_.inside(mx, my)) return HitOemPill;   /* (v1.48) */
  if (btnPeli_.w > 0.0f && btnPeli_.inside(mx, my)) return HitPeli;   /* (v1.18) «Movie Mode» */
  float pad = 10.0f;
  if (st_.parallaxAxes >= 0 && (st_.rendimiento ? st_.menuRendimiento : st_.menuNormal) && menuRend_.inside(mx, my))
    for (int k = 0; k < (st_.parallaxAxes == 0 ? 3 : 4); ++k)
      if (parallaxOptions_[k].inside(mx, my)) return (Hit)(HitParallaxOff + k);
  /* the performance mode: the bolt's button and, open, its menu (the presets and four sliders) */
  if (st_.rendimiento) {
    if (btnRayo_.inside(mx, my)) return HitRendimientoMenu;
    if (st_.menuRendimiento && menuRend_.inside(mx, my)) {
      for (int k = 0; k < 3; k++)
        if (btnPre_[k].inside(mx, my)) return (Hit)(HitPreajuste1 + k);
      for (int k = 0; k < 4; k++) {
        const Rect &t = rendTrack_[k];
        if (t.w > 0.0f && Rect{t.x - pad, t.y - 14.0f, t.w + 2.0f * pad, t.h + 26.0f}.inside(mx, my)) return (Hit)(HitRendMezcla + k);
      }
      return HitRendFondo;
    }
  } else {
    if (btnFoco_.inside(mx, my)) return HitFocoAuto;
    /* the normal hub's menu: Auto | Manual, the sliders (Manual), the kind of video and the checkbox */
    if (st_.menuNormal && menuRend_.inside(mx, my)) {   /* (v1.12) without a converter too: only Manual */
      if (btnAM_[0].inside(mx, my)) return HitNormalAuto;
      if (btnAM_[1].inside(mx, my)) return HitNormalManual;
      if (depTrack_.w > 0.0f && Rect{depTrack_.x - pad, depTrack_.y - 14.0f, depTrack_.w + 2.0f * pad, 26.0f}.inside(mx, my))
        return HitDepth;
      if (popTrack_.w > 0.0f && Rect{popTrack_.x - pad, popTrack_.y - 14.0f, popTrack_.w + 2.0f * pad, 26.0f}.inside(mx, my))
        return HitPopout;
      for (int k = 0; k < 3; k++)   /* (v1.68) */
        if (btnRelief_[k].w > 0.0f && btnRelief_[k].inside(mx, my)) return (Hit)(HitReliefPreset1 + k);
      if (strengthTrack_.w > 0.0f && Rect{strengthTrack_.x - pad, strengthTrack_.y - 14.0f, strengthTrack_.w + 2.0f * pad, 26.0f}.inside(mx, my))
        return HitReliefStrength;
      if (reachTrack_.w > 0.0f && Rect{reachTrack_.x - pad, reachTrack_.y - 14.0f, reachTrack_.w + 2.0f * pad, 26.0f}.inside(mx, my))
        return HitReach;
      if (parallaxTrack_.w > 0.0f && Rect{parallaxTrack_.x - pad, parallaxTrack_.y - 14.0f, parallaxTrack_.w + 2.0f * pad, 26.0f}.inside(mx, my))
        return HitHeadParallax;
      if (btnNormal_.inside(mx, my)) return HitModoNormal;
      if (btnDividido_.inside(mx, my)) return HitModoDividido;
      if (chkRecordar_.inside(mx, my)) return HitRecordar;
      return HitRendFondo;
    }
    Rect dt = {depTrack_.x - pad, depTrack_.y - pad, depTrack_.w + 2.0f * pad, depTrack_.h + 2.0f * pad};
    Rect pt = {popTrack_.x - pad, popTrack_.y - pad, popTrack_.w + 2.0f * pad, popTrack_.h + 2.0f * pad};
    if (depTrack_.w > 0.0f && dt.inside(mx, my)) return HitDepth;
    if (pt.inside(mx, my)) return HitPopout;
  }
  if (btnNormal_.inside(mx, my)) return HitModoNormal;
  if (btnDividido_.inside(mx, my)) return HitModoDividido;
  if (chkRecordar_.inside(mx, my)) return HitRecordar;
  if (st_.pastilla2D) {   /* (v1.18) the pill without 3D */
    if (p2dCerrar_.inside(mx, my)) return HitP2dCerrar;
    if (p2dEfectos_.inside(mx, my)) return HitP2dEfectos;
    if (p2dRend_.inside(mx, my)) return HitP2dRend;
    if (p2dFgMenos_.inside(mx, my)) return HitP2dFgMenos;
    if (p2dFgMas_.inside(mx, my)) return HitP2dFgMas;
    if (p2dFg_.inside(mx, my)) return HitP2dFg;
  }
  if (btnEffectsEditor_.inside(mx, my)) return HitEffectsEditor;
  if (btnFpsToggle_.inside(mx, my)) return HitFpsToggle;
  if (btnEngranaje_.inside(mx, my)) return HitEngranaje;
  return HitNone;
}

void Hud::dragTo(Hit which, float mxa, float mya) {
  dragTo(which,controlMap_.local(mxa/sc_,mya/sc_).x*sc_);
}

void Hud::dragTo(Hit which, float mxa) {
  const float mx = mxa / sc_;
  if ((which == HitReliefStrength && strengthTrack_.w <= 0.0f) || (which == HitReach && reachTrack_.w <= 0.0f) ||
      (which == HitHeadParallax && parallaxTrack_.w <= 0.0f)) return;   /* (v1.68) the menu closed with the button down: there is nothing to drag */
  if (which == HitDepth) {
    float f = (mx - depTrack_.x) / std::max(1.0f, depTrack_.w);
    const int most = st_.depthSource == depthmem::kOem ? oem::kDepthBarMax : 100;   /* (v1.48) */
    st_.depth = std::max(0, std::min(most, (int)std::lround(f * (float)most)));
  } else if (which == HitPopout) {
    float f = (mx - popTrack_.x) / std::max(1.0f, popTrack_.w);
    /* the slider goes from -50 to +50 (it is painted at (salida + 50) / 100): before, f * 100 was taken and half of the
       track already gave 50, the knob jumped to the end and the negative part could not be reached with the mouse */
    st_.popout = std::max(-50, std::min(50, (int)std::lround(f * 100.0f) - 50));
  } else if (which == HitHeadParallax) {   /* (v1.50) by 5 % */
    const float f = (mx - parallaxTrack_.x) / std::max(1.0f, parallaxTrack_.w);
    st_.headParallax = std::max(0, std::min(st_.headParallaxMost, (int)std::lround(f * (float)st_.headParallaxMost / 5.0f) * 5));
  } else if (which == HitReliefStrength) {   /* (v1.68) by 5 % */
    const float f = (mx - strengthTrack_.x) / std::max(1.0f, strengthTrack_.w);
    st_.reliefStrength = relief::strengthIn(relief::kStrengthLeast + (int)std::lround(f * (float)(relief::kStrengthMost - relief::kStrengthLeast) / 5.0f) * 5);
  } else if (which == HitReach) {   /* (v1.50) */
    const float f = (mx - reachTrack_.x) / std::max(1.0f, reachTrack_.w);
    st_.reachMargin = std::max(0, std::min(reach::kMost, (int)std::lround(f * (float)reach::kMost)));
  } else if (which >= HitRendMezcla && which <= HitRendParalaje) {
    /* the bolt menu's sliders: the viewer sees the new value and puts it to work */
    const int k = (int)which - (int)HitRendMezcla;
    const Rect &t = rendTrack_[k];
    if (t.w <= 0.0f) return;
    const float f = std::max(0.0f, std::min(1.0f, (mx - t.x) / std::max(1.0f, t.w)));
    const rendimiento::Rango &r = rendimiento::kRangos[k];
    st_.rendValor[k] = rendimiento::ajusta(k, r.lo + f * (r.hi - r.lo));
  }
}

/* ---------------------------------------------------------------- (1.98) the controller
   Its focus goes over the same boxes the mouse hits (padTargets mirrors hit() and hitDetalle(): what is not hit is not reached
   either), so a new button is reached by the controller as soon as the mouse can click it. */

std::vector<Hud::PadTarget> Hud::padTargets() const {
  std::vector<PadTarget> v;
  if (layoutEditor.open || (st_.panelKeyboard && !padpanel::modal(st_))) return v;
  auto add = [&](const Rect &r, Hit h, int group, int item = -1, int sub = 0, bool slider = false) {
    if (r.w <= 0.0f || r.h <= 0.0f || r.x < -5.0f || r.y < -5.0f) return;
    /* what the menu's hit list holds but sits on the pill (the video's two buttons) is the pill's */
    if (group == 1 && !st_.panel && menuRend_.w > 0.0f && !menuRend_.inside(r.x + r.w * 0.5f, r.y + r.h * 0.5f)) group = 0;
    for (const PadTarget &o : v)
      if (o.hit == h && o.item == item && o.sub == sub) return;   /* the same control in two lists (the video's buttons) */
    PadTarget t;
    t.x = r.x, t.y = r.y, t.w = r.w, t.h = r.h, t.hit = h, t.item = item, t.sub = sub, t.slider = slider, t.group = group;
    if (!st_.panel) {
      const auto &map = group == 2 ? drawerMap_ : group != 3 ? controlMap_ : st_.oemAsk ? oemMap_ : askMap_;
      const auto box = map.bounds(r);
      t.x = box.x; t.y = box.y; t.w = box.w; t.h = box.h;
    }
    v.push_back(t);
  };
  const float pad = 10.0f;
  /* a menu's slider: its whole row, the label and the value above the track included (the click only needs the track) */
  auto track = [&](const Rect &t) { return Rect{t.x - pad, t.y - 26.0f, t.w + 2.0f * pad, 38.0f}; };
  if (st_.panel) {
    /* (2.8.2) the first start's plugin picker, on top of everything: only its rows and buttons until it is answered */
    if (st_.makoOffer.on) {
      add(makoSkip_, HitMakoSkip, 3);
      add(makoMain_, HitMakoInstall, 3);
      return v;
    }
    if (st_.picker.on) {
      for (size_t k = 0; k < pickerRows_.size(); k++) add(pickerRows_[k], HitPickerRow, 3, -1, (int)k);
      add(pickerMain_, HitPickerMain, 3), add(pickerSkip_, HitPickerSkip, 3);
      return v;
    }
    /* an open list of options is the only thing reached until it closes (B) */
    if (st_.menuIdioma && !panelIdiomaOpc_.empty()) {
      for (size_t k = 0; k < panelIdiomaOpc_.size(); k++) add(panelIdiomaOpc_[k], HitPanelIdiomaOpcion, 12, -1, (int)k);
      return v;
    }
    /* (3.2.4) a monitor chip's open drop-down is the only thing reached until it closes (B): its switches */
    if (st_.chipMenu >= 0 && (panelFull3d_.w > 0.0f || panel2d_.w > 0.0f || panelShaderHub_.w > 0.0f)) {
      add(panelFull3d_, HitPanelFull3d, 12);
      add(panel2d_, HitPanel2D, 12);
      add(panelShaderHub_, HitPanelShaderHub, 12);   /* (3.2.14) */
      return v;
    }
    if (st_.teselaMenu >= 0 && !panelMenuOpc_.empty()) {
      for (size_t k = 0; k < panelMenuOpc_.size(); k++)
        if (!(k < st_.menuGrises.size() && st_.menuGrises[k])) add(panelMenuOpc_[k], HitPanelTesela, 12, -1, 2000 + (int)k);
      return v;
    }
    if (st_.desplegado >= 0 && (size_t)st_.desplegado < st_.items.size() && !panelDespOpc_.empty()) {
      const auto &options = st_.items[(size_t)st_.desplegado];
      for (size_t k = 0; k < panelDespOpc_.size(); k++) {
        const size_t index = panelDropdownFirst_ + k;
        if (videoDropdownRow_ == st_.desplegado && index < options.estadosOpc.size() && options.estadosOpc[index] == 2) continue;
        add(panelDespOpc_[k], HitPanelItem, 12, st_.desplegado, 100 + (int)index);
      }
      return v;
    }
    /* the header: the tabs, the way back, the cross (and the screens of the top bar, the tiles of the sides) */
    for (size_t i = 0; i < panelPestanas_.size(); i++)
      if (!isPage((int)i) && !((i < st_.pestanaGris.size() && st_.pestanaGris[i]) || (st_.sin3D && i == 0))) add(panelPestanas_[i], HitPanelPestana, 10, -1, (int)i);
    if (st_.marco) add(panelVolver_, HitPanelVolver, 10);
    if (st_.marco && panelBack_.w > 0.0f) add(panelBack_, HitPanelBack, 10);
    for (size_t k = 0; k < panelPages_.size(); k++)   /* (2.2) */
      if (panelPages_[k].w > 0.0f) add(panelPages_[k], HitPanelPage, 10, -1, (int)k);
    add(panelDebugView_, HitPanelDebugView, 10);   /* (3.1) */
    if (panelStoreSync_.w>0) add(panelStoreSync_,HitPanelStoreSync,10);
    for (size_t k = 0; k < panelStores_.size(); k++) add(panelStores_[k], HitPanelStore, 10, -1, (int)k);   /* the stores' icons next to Juegos' title */
    add(panelActualizar_, HitPanelActualizar, 10);
    add(panelFijar_, HitPanelFijar, 10);
    add(panelCerrar_, HitPanelCerrar, 10);
    if (st_.marco)
      for (size_t k = 0; k < panelPantallas_.size(); k++) add(panelPantallas_[k], HitPanelPantalla, 10, -1, (int)k);
    if (st_.marco) add(panelFull3d_, HitPanelFull3d, 10);   /* (2.0) Full 3D mode's switch, in the top bar */
    if (st_.marco) add(panel2d_, HitPanel2D, 10);   /* (3.1) and the 2D mode's */
    if (st_.marco) add(panelShaderHub_, HitPanelShaderHub, 10);   /* (3.2.14) and ShaderHub's */
    if (st_.marco)
      for (int k = 0; k < 2; k++) add(panelWinMode_[k], HitPanelWindowMode, 10, -1, k);   /* (3.1) the window's pill */
    if (st_.marco)
      for (size_t j = 0; j < std::size(titlePages_); ++j) {
        const int page = pinnedtabs::kQuickPages[j];
        if ((size_t)page < st_.pestanas.size() && ((size_t)page >= st_.pestanaGris.size() || !st_.pestanaGris[(size_t)page]))
          add(titlePages_[j], HitPanelPestana, 10, -1, page);
      }
    if (st_.marco && st_.full3dHint) add(full3dHintBox_, HitFull3dHint, 10);   /* (2.2) and the hint under it, which closes */
    if (st_.marco)
      for (size_t k = 0; k < panelTeselas_.size() && k < st_.teselas.size(); k++)
        if (!st_.teselas[k].id.empty() && !st_.teselas[k].apagada) {
          Rect button = panelTeselas_[k];
          if (k < panelTeselaFlecha_.size() && panelTeselaFlecha_[k].w > 0.0f) {
            button.w -= panelTeselaFlecha_[k].w;
            add(panelTeselaFlecha_[k], HitPanelTesela, 13, -1, 1000 + (int)k);
          }
          add(button, HitPanelTesela, 13, -1, (int)k);
        }
    if (gamesHalf_.on) return v;   /* (v1.89) Juegos in its half of a wide screen: only the mouse reaches it for now */
    /* the list: the rows in sight, each the way a click on it works (rowsHit) */
    for (size_t i = 0; i < zonas_.size() && i < st_.items.size(); i++) {
      const ZonaItem &z = zonas_[i];
      const ItemPanel &it = st_.items[i];
      if (z.caja.w <= 0.0f || (i < rowFocus_.size() && rowFocus_[i] < 0.5f)) continue;   /* (3.0.56) the ring stays in the section in focus */
      const int n = (int)i;
      switch (it.tipo) {
        case ItemPanel::Interruptor:
          if (it.plegable && !z.subs.empty()) add(z.subs[0], HitPanelItem, 11, n, 1);
          if (!(it.apagado && !it.valor && !it.descargable))
            add(it.plegable && z.pista.w > 0 ? z.pista : z.caja, HitPanelItem, 11, n, 0);
          break;
        case ItemPanel::Seccion:
          if (it.plegable) add(z.caja, HitPanelItem, 11, n, 0);
          break;
        case ItemPanel::Juego:
          if (!it.gris) add(z.caja, HitPanelItem, 11, n, 0);
          break;
        case ItemPanel::Texto:
        case ItemPanel::Desplegable:
          add(z.caja, HitPanelItem, 11, n, 0);
          break;
        case ItemPanel::Linea:
          if (!z.subs.empty()) add(z.subs[0], HitPanelItem, 11, n, 0);
          break;
        case ItemPanel::Tarjeta:   /* (3.0.34) each button, so the D-pad walks the grid button by button */
        case ItemPanel::Opciones:
          for (size_t k = 0; k < z.subs.size(); k++)
            if (!(k < it.estadosOpc.size() && it.estadosOpc[k] == 2)) add(z.subs[k], HitPanelItem, 11, n, (int)k);
          break;
        case ItemPanel::Deslizador:
          if (!it.apagado) add(z.caja, HitPanelItem, 11, n, 0, true);   /* (3.0.6) in grey: the ring skips it */
          break;
        case ItemPanel::Fila:
          if (!z.subs.empty()) add(z.subs[0], HitPanelItem, 11, n, 1);
          break;
        case ItemPanel::Boton:
          if (it.valor && !z.subs.empty()) add(z.subs[0], HitPanelItem, 11, n, 0);
          break;
        case ItemPanel::Mosaico:   /* (3.0.30) */
          add(z.caja, HitPanelItem, 11, n, 0);
          if (!z.subs.empty()) add(z.subs[0], HitPanelItem, 11, n, 1);   /* (3.1) its ↑ */
          break;
        case ItemPanel::Avisos:
          for (size_t k = 0; k < z.subs.size(); k++) add(z.subs[k], HitPanelItem, 11, n, k + 1 == z.subs.size() && !it.valorTexto.empty() ? 100 : (int)k);
          break;
        default:   /* a shortcut waits for a key: the keyboard's */
          break;
      }
    }
    add(edgeBox_, HitPanelEdge, 14);
    add(panelCopiar_, HitPanelCopiar, 14);
    add(panelEspera_, HitPanelEspera, 14, -1, 2, true);   /* (3.1) left and right change it */
    if (st_.marco) add(panelError_, HitPanelError, 14), add(panelPuerto_, HitPanelPuerto3D, 14);
    return v;
  }
  /* the OEM mode's notice is on top of everything: only its yes and no */
  if (st_.oemAsk && oemBox_.w > 0.0f) {
    add(oemYes_, HitOemYes, 3), add(oemNo_, HitOemNo, 3);
    return v;
  }
  if (st_.ask) {
    add(askConv_, HitAskConv, 3), add(askSbs_, HitAskSbs, 3), add(askFlat_, HitAskFlat, 3), add(askDont_, HitAskDont, 3);
    add(askActualizar_, HitAskActualizar, 3), add(askLuego_, HitAskLuego, 3), add(askNoAvisar_, HitAskNoAvisar, 3);
    add(askClose_, HitAskClose, 3);
  }
  if (st_.menuFg)
    for (int f = 0; f < kFgRows; f++)   /* the ones in grey too: the ring reaches them to read why (fgOptionEnabled says they do nothing) */
      for (int k = 0; k < 8; k++) add(fgOpc_[f][k], (Hit)(HitFgOpcion0 + f * 8 + k), 2);
  if (!st_.overlayOn || previewingPill()) return v;
  add(sw3D_, Hit3D, 0);
  if (pillModo_.w > 0.0f) add(pillModo_, HitModoRed, 0);
  if (!st_.fg.outsideOnly && btnOem_.w > 0.0f) add(btnOem_, HitOemPill, 0);
  if (btnPeli_.w > 0.0f) add(btnPeli_, HitPeli, 0);
  if (st_.parallaxAxes >= 0 && (st_.rendimiento ? st_.menuRendimiento : st_.menuNormal))
    for (int k = 0; k < (st_.parallaxAxes == 0 ? 3 : 4); ++k)
      add(parallaxOptions_[k], (Hit)(HitParallaxOff + k), 1);
  if (st_.rendimiento) {
    add(btnRayo_, HitRendimientoMenu, 0);
    if (st_.menuRendimiento) {
      for (int k = 0; k < 3; k++) add(btnPre_[k], (Hit)(HitPreajuste1 + k), 1);
      for (int k = 0; k < 4; k++)
        if (rendTrack_[k].w > 0.0f) add(track(rendTrack_[k]), (Hit)(HitRendMezcla + k), 1, -1, 0, true);
    }
  } else {
    add(btnFoco_, HitFocoAuto, 0);
    if (st_.menuNormal) {
      add(btnAM_[0], HitNormalAuto, 1), add(btnAM_[1], HitNormalManual, 1);
      if (depTrack_.w > 0.0f) add(track(depTrack_), HitDepth, 1, -1, 0, true);
      if (popTrack_.w > 0.0f) add(track(popTrack_), HitPopout, 1, -1, 0, true);
      for (int k = 0; k < 3; k++)
        if (btnRelief_[k].w > 0.0f) add(btnRelief_[k], (Hit)(HitReliefPreset1 + k), 1);
      if (strengthTrack_.w > 0.0f) add(track(strengthTrack_), HitReliefStrength, 1, -1, 0, true);
      if (reachTrack_.w > 0.0f) add(track(reachTrack_), HitReach, 1, -1, 0, true);
      if (parallaxTrack_.w > 0.0f) add(track(parallaxTrack_), HitHeadParallax, 1, -1, 0, true);
      add(btnNormal_, HitModoNormal, 1), add(btnDividido_, HitModoDividido, 1), add(chkRecordar_, HitRecordar, 1);
    } else {
      if (depTrack_.w > 0.0f) add(Rect{depTrack_.x - pad, depTrack_.y - pad, depTrack_.w + 2.0f * pad, depTrack_.h + 2.0f * pad}, HitDepth, 0, -1, 0, true);
      if (popTrack_.w > 0.0f) add(Rect{popTrack_.x - pad, popTrack_.y - pad, popTrack_.w + 2.0f * pad, popTrack_.h + 2.0f * pad}, HitPopout, 0, -1, 0, true);
    }
  }
  add(btnNormal_, HitModoNormal, 0), add(btnDividido_, HitModoDividido, 0), add(chkRecordar_, HitRecordar, 0);
  if (st_.pastilla2D) {
    add(p2dCerrar_, HitP2dCerrar, 0), add(btnFpsToggle_, HitFpsToggle, 0);
    add(p2dEfectos_, HitP2dEfectos, 0), add(p2dRend_, HitP2dRend, 0);
    add(p2dFgMenos_, HitP2dFgMenos, 0), add(p2dFg_, HitP2dFg, 0), add(p2dFgMas_, HitP2dFgMas, 0);
  } else add(btnFpsToggle_, HitFpsToggle, 0);
  add(btnEffectsEditor_, HitEffectsEditor, 0);
  add(btnEngranaje_, HitEngranaje, 0);
  return v;
}

static std::vector<padfocus::Box> padBoxes(const std::vector<Hud::PadTarget> &t) {
  std::vector<padfocus::Box> b;
  for (const Hud::PadTarget &x : t) {
    padfocus::Box o;
    o.x = x.x, o.y = x.y, o.w = x.w, o.h = x.h, o.group = x.group;
    b.push_back(o);
  }
  return b;
}

/* where the focus is among `t`: its control, or failing that another part of its row (-1 if none) */
static int padIndex(const std::vector<Hud::PadTarget> &t, const Hud::State &st) {
  for (size_t i = 0; i < t.size(); i++)
    if ((int)t[i].hit == st.padHit && t[i].item == st.padItem && t[i].sub == st.padSub) return (int)i;
  if (st.padItem >= 0)
    for (size_t i = 0; i < t.size(); i++)
      if ((int)t[i].hit == st.padHit && t[i].item == st.padItem) return (int)i;
  return -1;
}

bool Hud::padCurrent(PadTarget *t) const {
  const std::vector<PadTarget> all = padTargets();
  const int i = padIndex(all, st_);
  if (i < 0) return false;
  if (t) *t = all[(size_t)i];
  return true;
}

bool Hud::scrollRows(bool editor, float delta) {
  float &scroll = editor ? passEditorScroll_ : st_.corrida;
  const float limit = editor ? passEditorHeight_ - passEditorBox_.h : contenidoAlto_ - panelCuerpo_.h;
  const float old = scroll;
  scroll = std::clamp(scroll + delta, 0.0f, std::max(0.0f, limit));
  return scroll != old;
}

void Hud::padSetFocus(const PadTarget &t, bool intoView) {
  st_.padHit = (int)t.hit, st_.padItem = t.item, st_.padSub = t.sub;
  /* a row of the panel's list half out of sight comes into view (not while the triggers scroll: it pulled the list back against them, and
     it got stuck at each section, where a cover is always half out. Rodolfo: «se trabo por secciones») */
  if (intoView && st_.panel && t.group == 11 && panelCuerpo_.h > 0.0f) {
    const bool editor = inPassEditor(t.item);
    const Rect &body = editor ? passEditorBox_ : panelCuerpo_;
    const float margin = 12.0f, top = body.y + margin, bottom = body.y + body.h - margin;
    float d = 0.0f;
    if (t.y < top) d = t.y - top;
    else if (t.y + t.h > bottom) d = std::min(t.y + t.h - bottom, t.y - top);
    if (d != 0.0f) scrollRows(editor, d);
  }
}

void Hud::padHome() {
  padAnchored_ = false;
  const std::vector<PadTarget> t = padTargets();
  if (t.empty()) return;
  if (st_.panel && st_.makoOffer.on) {
    padSetFocus(t.front());
    return;
  }
  /* what is on top first (an open list, a notice, the card), then the panel's list or the pill */
  for (int g : {12, 3, 11, 0, 1, 2, 10, 13, 14}) {
    std::vector<PadTarget> of;
    for (const PadTarget &x : t)
      if (x.group == g && x.hit != HitP2dCerrar && x.hit != HitAskClose && x.hit != HitPanelCerrar) of.push_back(x);
    if (of.empty()) continue;
    /* an open list starts on what is chosen in it: the row it hangs from says which */
    int k = padfocus::first(padBoxes(of), g);
    if (g == 12 && st_.desplegado >= 0 && (size_t)st_.desplegado < st_.items.size())
      for (size_t i = 0; i < of.size(); i++)
        if (of[i].sub == 100 + st_.items[(size_t)st_.desplegado].elegido) k = (int)i;
    if (g == 10)   /* the header: the open tab */
      for (size_t i = 0; i < of.size(); i++)
        if (of[i].hit == HitPanelPestana && of[i].sub == st_.pestana) k = (int)i;
    if (g == 11) {   /* the first row in sight, not one half hidden above */
      for (size_t i = 0; i < of.size(); i++)
        if (of[i].y >= panelCuerpo_.y && (k < 0 || of[i].y < of[(size_t)k].y || of[(size_t)k].y < panelCuerpo_.y)) k = (int)i;
    }
    if (k >= 0) padSetFocus(of[(size_t)k]);
    return;
  }
}

/* the next row of the list that way that can have the focus, whether in sight or not (-1 if none) */
static int padNextRow(const std::vector<Hud::ItemPanel> &items, int from, int dir) {
  for (int i = from + dir; i >= 0 && i < (int)items.size(); i += dir) {
    const Hud::ItemPanel &it = items[(size_t)i];
    switch (it.tipo) {
      case Hud::ItemPanel::Interruptor:
        if (it.plegable || !(it.apagado && !it.valor && !it.descargable)) return i;
        break;
      case Hud::ItemPanel::Seccion:
        if (it.plegable) return i;
        break;
      case Hud::ItemPanel::Juego:
        if (!it.gris) return i;
        break;
      case Hud::ItemPanel::Deslizador:
        if (!it.apagado) return i;   /* (3.0.6) in grey: skipped */
        break;
      case Hud::ItemPanel::Fila:
        if (it.quitar) return i;
        break;
      case Hud::ItemPanel::Boton:
        if (it.valor) return i;
        break;
      case Hud::ItemPanel::Linea:
        if (!it.nota.empty()) return i;
        break;
      case Hud::ItemPanel::Texto:
      case Hud::ItemPanel::Desplegable:
      case Hud::ItemPanel::Opciones:
      case Hud::ItemPanel::Mosaico:   /* (3.0.30) */
      case Hud::ItemPanel::Avisos:
        return i;
      case Hud::ItemPanel::Tarjeta:
        for (size_t k = 0; k < it.opciones.size(); k++)
          if (!(k < it.estadosOpc.size() && it.estadosOpc[k] == 2)) return i;
        break;
      default:
        break;
    }
  }
  return -1;
}

bool Hud::padMove(int dx, int dy) {
  padAnchored_ = false;   /* moved by hand: the triggers' anchor goes */
  const std::vector<PadTarget> t = padTargets();
  if (t.empty()) return false;
  const int cur = padIndex(t, st_);
  if (cur < 0) {
    if (st_.panel && listRuns_ && st_.padHit == (int)HitPanelItem && !padpanel::modal(st_)) return false;
    padHome();
    return true;
  }
  /* (2.6.17) in a list by groups (the screen saver's «Qué sale»: nineteen scenes before the videos), left and right go to the group before
     and to the next one, whose first option comes to the top */
  if (videoDropdownRow_ >= 0 && st_.desplegado == videoDropdownRow_ && t[(size_t)cur].group == 12 && dx != 0 && dy == 0) {
    const auto &options = st_.items[(size_t)videoDropdownRow_];
    const int at = t[(size_t)cur].sub - 100, n = (int)options.opciones.size();
    auto heads = [&](int i) { return i >= 0 && (size_t)i < options.captions.size() && !options.captions[(size_t)i].empty(); };
    int to = -1;
    if (dx > 0) {
      for (int i = at + 1; i < n && to < 0; i++)
        if (heads(i)) to = i;
    } else {
      int start = at;
      while (start > 0 && !heads(start)) start--;
      for (int i = (start < at ? start : at - 1); i >= 0 && to < 0; i--)
        if (heads(i)) to = i;
    }
    while (to >= 0 && to < n && (size_t)to < options.estadosOpc.size() && options.estadosOpc[(size_t)to] == 2) to++;   /* in grey: the one after it */
    if (to < 0 || to >= n) return false;
    st_.despCorrida[0] = std::clamp((float)to * videoDropdownRowHeight_, 0.0f, videoDropdownMaxScroll_);
    st_.padHit = (int)HitPanelItem, st_.padItem = videoDropdownRow_, st_.padSub = 100 + to;
    return true;
  }
  if (videoDropdownRow_ >= 0 && st_.desplegado == videoDropdownRow_ && t[(size_t)cur].group == 12 && dy != 0) {
    const auto &options = st_.items[(size_t)videoDropdownRow_];
    const int first = (int)panelDropdownFirst_, count = (int)panelDespOpc_.size();
    const int step = dy > 0 ? 1 : -1;
    for (int i = t[(size_t)cur].sub - 100 + step; i >= 0 && i < (int)options.opciones.size(); i += step) {
      if ((size_t)i < options.estadosOpc.size() && options.estadosOpc[(size_t)i] == 2) continue;
      const int nextFirst = std::min(i, std::max(first, i - count + 1));
      st_.despCorrida[0] = std::clamp((float)nextFirst * videoDropdownRowHeight_, 0.0f, videoDropdownMaxScroll_);
      st_.padHit = (int)HitPanelItem, st_.padItem = videoDropdownRow_, st_.padSub = 100 + i;
      return true;
    }
    return false;
  }
  /* (2.8.2) the plugin picker's rows: up and down go row by row, also to those out of sight (the card scrolls to them); past the last
     one, to the buttons */
  if (st_.picker.on && t[(size_t)cur].hit == HitPickerRow && dy != 0) {
    const auto &rows = st_.picker.rows;
    int r = t[(size_t)cur].sub + dy;
    while (r >= 0 && r < (int)rows.size() && !rows[(size_t)r].active) r += dy;
    if (r >= 0 && r < (int)rows.size()) {
      st_.padHit = (int)HitPickerRow, st_.padItem = -1, st_.padSub = r;
      return true;
    }
    if (dy < 0) return false;
    for (const PadTarget &x : t)
      if (x.hit == HitPickerMain || x.hit == HitPickerSkip) {
        padSetFocus(x);
        return true;
      }
    return false;
  }
  /* (3.0.36) on a grid of tiles or cards, the D-pad goes along its rows and columns (panellayout::gridMove); off its edges, as anywhere */
  if (st_.panel && t[(size_t)cur].group == 11 && t[(size_t)cur].hit == HitPanelItem)
    for (const GridRun &run : gridRuns_) {
      const int at = t[(size_t)cur].item - run.first;
      if (at < 0 || at >= run.count + (run.heading >= 0)) continue;
      int to = settingsgrid::move(run.count, run.columns, at, dx, dy, run.heading);
      // A disabled cover is never a destination, even when it is beyond the viewport.
      while (to >= 0 && (size_t)(run.first + to) < st_.items.size() &&
             st_.items[(size_t)(run.first + to)].tipo == ItemPanel::Juego && st_.items[(size_t)(run.first + to)].gris)
        to = settingsgrid::move(run.count, run.columns, to, dx, dy, run.heading);
      if (to < 0 || (size_t)(run.first + to) >= st_.items.size()) break;
      const int row = run.first + to;
      for (const PadTarget &x : t)
        if (x.hit == HitPanelItem && x.item == row) {
          padSetFocus(x);
          return true;
        }
      const auto type = st_.items[(size_t)row].tipo;
      if (dy && (type == ItemPanel::Juego || type == ItemPanel::Mosaico)) {
        padFocusRow(row);
        return true;
      }
      break;
    }
  const int n = padfocus::next(padBoxes(t), cur, dx, dy);
  /* down or up the list, past the rows in sight: the next one, which scrolls into view on the next layout */
  if (st_.panel && t[(size_t)cur].group == 11 && dy != 0 && (n < 0 || t[(size_t)n].group != 11)) {
    const int row = padNextRow(st_.items, t[(size_t)cur].item, dy);
    if (row >= 0 && (size_t)row < zonas_.size() && zonas_[(size_t)row].caja.w <= 0.0f) {   /* in sight, the direction decides */
      const ItemPanel &it = st_.items[(size_t)row];
      st_.padHit = (int)HitPanelItem, st_.padItem = row;
      st_.padSub = it.tipo == ItemPanel::Fila || (it.tipo == ItemPanel::Interruptor && it.plegable) ? 1 :
                   it.tipo == ItemPanel::Opciones ? std::max(0, it.elegido) : 0;
      const bool editor = inPassEditor(row);
      const Rect &body = editor ? passEditorBox_ : panelCuerpo_;
      const float y = zonas_[(size_t)row].yCentro, top = body.y + 40.0f, bottom = body.y + body.h - 40.0f;
      const float d = y < top ? y - top : y > bottom ? y - bottom : 0.0f;
      scrollRows(editor, d);
      return true;
    }
  }
  if (n < 0) return false;
  padSetFocus(t[(size_t)n]);
  return true;
}

bool Hud::padGroup(int dir) {
  padAnchored_ = false;
  const std::vector<PadTarget> t = padTargets();
  if (t.empty()) return false;
  std::vector<int> groups;
  for (const PadTarget &x : t)
    if (std::find(groups.begin(), groups.end(), x.group) == groups.end()) groups.push_back(x.group);
  std::sort(groups.begin(), groups.end());
  if (groups.size() < 2) return false;
  const int cur = padIndex(t, st_);
  const int g0 = cur < 0 ? groups[0] : t[(size_t)cur].group;
  const long at = std::find(groups.begin(), groups.end(), g0) - groups.begin();
  const int g = groups[(size_t)((at + (dir > 0 ? 1 : (long)groups.size() - 1)) % (long)groups.size())];
  std::vector<PadTarget> of;
  for (const PadTarget &x : t)
    if (x.group == g && x.hit != HitP2dCerrar && x.hit != HitAskClose && x.hit != HitPanelCerrar) of.push_back(x);
  const int k = padfocus::first(padBoxes(of), g);
  if (k < 0) return false;
  padSetFocus(of[(size_t)k]);
  return true;
}

bool Hud::padFocusFrameGeneration() {
  for (const auto &target : padTargets()) {
    if (target.hit < HitFgOpcion0 || target.hit > HitFgOpcionFin) continue;
    padAnchored_ = false;
    padSetFocus(target);
    return true;
  }
  return false;
}

int Hud::padTab(int dir) const {
  if (st_.dashboardChild) return -1;
  /* (3.1) the row as seen (pinned_tabs.h): past the last one, the first */
  std::vector<bool> opens;
  for (int i : tabsSeen_) opens.push_back(!((i < (int)st_.pestanaGris.size() && st_.pestanaGris[(size_t)i]) || (st_.sin3D && i == 0)));
  int current = st_.pestana;
  if (current == 3 && !st_.settingsSection.empty() && !st_.reportPage)
    for (int tab : tabsSeen_)
      if (tab >= pinnedtabs::kSectionTab && pinnedtabs::keyOf(tab) == "ajustes:" + st_.settingsSection) current = tab;
  return pinnedtabs::cycle(tabsSeen_, opens, current, dir);
}

float Hud::padSliderFrac(Hit h) const {
  auto part = [](float v, float lo, float hi) { return hi > lo ? std::max(0.0f, std::min(1.0f, (v - lo) / (hi - lo))) : 0.0f; };
  switch (h) {
    case HitDepth: return part((float)st_.depth, 0.0f, (float)(st_.depthSource == depthmem::kOem ? oem::kDepthBarMax : 100));
    case HitPopout: return part((float)st_.popout, -50.0f, 50.0f);
    case HitHeadParallax: return part((float)st_.headParallax, 0.0f, (float)std::max(1, st_.headParallaxMost));
    case HitReliefStrength: return part((float)st_.reliefStrength, (float)relief::kStrengthLeast, (float)relief::kStrengthMost);
    case HitReach: return part((float)st_.reachMargin, 0.0f, (float)reach::kMost);
    case HitRendMezcla:
    case HitRendFuerza:
    case HitRendAlcance:
    case HitRendParalaje: {
      const int k = (int)h - (int)HitRendMezcla;
      return part(st_.rendValor[k], rendimiento::kRangos[k].lo, rendimiento::kRangos[k].hi);
    }
    default: return -1.0f;
  }
}

bool Hud::padSlide(int dir, float *frac) {
  PadTarget t;
  if (!padCurrent(&t) || !t.slider) return false;
  if (st_.panel) {   /* the panel applies it as the click at that place, which rounds it to its steps */
    if (t.item < 0 || (size_t)t.item >= st_.items.size()) return false;
    const float f = st_.items[(size_t)t.item].frac, nf = std::max(0.0f, std::min(1.0f, f + 0.05f * (float)dir));
    if (frac) *frac = nf;
    return nf != f;
  }
  const Rect *tr = t.hit == HitDepth ? &depTrack_ : t.hit == HitPopout ? &popTrack_ : t.hit == HitHeadParallax ? &parallaxTrack_
                   : t.hit == HitReliefStrength ? &strengthTrack_ : t.hit == HitReach ? &reachTrack_
                   : t.hit >= HitRendMezcla && t.hit <= HitRendParalaje ? &rendTrack_[(int)t.hit - (int)HitRendMezcla] : nullptr;
  const float f = padSliderFrac(t.hit);
  if (!tr || tr->w <= 0.0f || f < 0.0f) return false;
  /* a twentieth of its travel; if that does not reach its next value (they go by 5), a little more */
  for (int k = 1; k <= 10; k++) {
    const float nf = std::max(0.0f, std::min(1.0f, f + 0.05f * (float)(k * dir)));
    dragTo(t.hit, (tr->x + nf * tr->w) * sc_);
    if (padSliderFrac(t.hit) != f) return true;
    if (nf <= 0.0f || nf >= 1.0f) break;
  }
  return false;
}

void Hud::padScroll(float by) {
  if (!st_.panel || panelCuerpo_.h <= 0.0f || by == 0.0f) return;
  const bool editor = inPassEditor(st_.padItem) || (st_.neuralPassEditor && padAnchored_ && passEditorBox_.inside(padAnchorX_, padAnchorY_));
  if (!scrollRows(editor, by) || !st_.pad) return;
  if (!padAnchored_ && padRing_.w > 0.0f) padAnchored_ = true, padAnchorX_ = padRing_.x + padRing_.w * 0.5f, padAnchorY_ = padRing_.y + padRing_.h * 0.5f;
  st_.padHit = (int)HitNone, st_.padItem = -1, st_.padSub = 0;
}

bool Hud::padCarouselBox(float *x, float *y, float *w, float *h) const {
  if (!st_.panel || st_.pestana != 1 || gamesHalf_.on || panelCuerpo_.w < 200.0f || panelCuerpo_.h < 200.0f) return false;
  float right = panelCuerpo_.x + panelCuerpo_.w;
  if (lettersBox_.w > 0.0f && lettersBox_.x > panelCuerpo_.x + 0.5f * panelCuerpo_.w) right = std::min(right, lettersBox_.x - 8.0f);
  if (panelScrollCaja_.w > 0.0f && panelScrollCaja_.x > panelCuerpo_.x + 0.5f * panelCuerpo_.w) right = std::min(right, panelScrollCaja_.x - 4.0f);
  *x = panelCuerpo_.x, *y = panelCuerpo_.y, *w = right - panelCuerpo_.x, *h = panelCuerpo_.h;
  return true;
}

void Hud::padOrderFocus(int item, int sub) {
  if (item < 0 || (size_t)item >= st_.items.size()) return;
  padAnchored_ = false;
  for (const auto &t : padTargets())
    if (t.hit == HitPanelItem && t.item == item && t.sub == sub) {
      padSetFocus(t);
      return;
    }
  padFocusRow(item);
  st_.padSub = sub;
}

void Hud::padFocusRow(int item) {
  if (item < 0 || (size_t)item >= st_.items.size()) return;
  padAnchored_ = false;
  st_.padHit = (int)HitPanelItem, st_.padItem = item, st_.padSub = 0;
  if ((size_t)item < zonas_.size() && panelCuerpo_.h > 0.0f) {   /* its middle in the middle of the list, as far as it goes */
    const float d = zonas_[(size_t)item].yCentro - (panelCuerpo_.y + 0.5f * panelCuerpo_.h);
    st_.corrida = std::max(0.0f, std::min(std::max(0.0f, contenidoAlto_ - panelCuerpo_.h), st_.corrida + d));
  }
}

int Hud::padKeep(const std::vector<PadTarget> &t) {
  if (t.empty()) return -1;
  const int current = padIndex(t, st_);
  if (current >= 0) return current;
  if (st_.panel && st_.makoOffer.on) {
    padSetFocus(t.front());
    return 0;
  }
  // Until a requested row comes into view, keep its identity. A press cannot activate a neighbour.
  if (st_.panel && listRuns_ && !padAnchored_ && st_.padHit == (int)HitPanelItem &&
      !padpanel::modal(st_) && !padpanel::menu(st_)) return -1;
  /* what it was on went away (a menu closed, the list scrolled): the nearest one to where the ring was; at first, the starting one */
  if (padRing_.w <= 0.0f) {
    padHome();
    return padIndex(t, st_);
  }
  const float ax = padAnchored_ ? padAnchorX_ : padRing_.x + padRing_.w * 0.5f, ay = padAnchored_ ? padAnchorY_ : padRing_.y + padRing_.h * 0.5f;
  const int k = padfocus::nearest(padBoxes(t), ax, ay);
  if (k >= 0) padSetFocus(t[(size_t)k], !padAnchored_);
  return k;
}

void Hud::drawPadFocus(const float accent[3]) {
  if (!st_.pad || st_.padPointer || (st_.padCarousel && !padpanel::modal(st_))) {
    padRing_ = {-10.0f, -10.0f, 0.0f, 0.0f};
    return;
  }
  const auto targets = padTargets();
  if (padJumpRow_ >= 0 && !padpanel::modal(st_)) {   /* (3.0.56) after LB/RB in Ajustes: no ring while the list runs to the section, then its first control */
    if (listRuns_) {
      padRing_ = {-10.0f, -10.0f, 0.0f, 0.0f};
      return;
    }
    for (const PadTarget &x : targets)
      if (x.group == 11 && x.item >= padJumpRow_ && x.item < padJumpEnd_) {
        padSetFocus(x, false);
        break;
      }
    padJumpRow_ = padJumpEnd_ = -1;
  }
  const int index = padKeep(targets);
  if (index < 0) return;
  const PadTarget &t = targets[(size_t)index];
  /* the ring a little outside the control, moving to the next one instead of jumping (Steam's and the PS5's) */
  const float out = 3.0f;
  const Rect goal{t.x - out, t.y - out, t.w + 2.0f * out, t.h + 2.0f * out};
  const Rect r{anima(clv(96, 0), goal.x, 0.045f, 60.0f, padRing_.w > 0.0f ? padRing_.x : goal.x),
               anima(clv(96, 1), goal.y, 0.045f, 60.0f, padRing_.w > 0.0f ? padRing_.y : goal.y),
               anima(clv(96, 2), goal.w, 0.045f, 60.0f, padRing_.w > 0.0f ? padRing_.w : goal.w),
               anima(clv(96, 3), goal.h, 0.045f, 60.0f, padRing_.w > 0.0f ? padRing_.h : goal.h)};
  padRing_ = goal;
  /* a cover is its own highlight (its frame, larger and tilted, as under the mouse): the ring would go behind its edge */
  const bool cover = st_.panel && t.item >= 0 && (size_t)t.item < st_.items.size() && st_.items[(size_t)t.item].tipo == ItemPanel::Juego;
  const bool clip = st_.panel && t.group == 11;
  const bool hadClip = hayRecorte_;
  const Rect hadRect = recorte_;
  if (clip) recorte_ = panelCuerpo_, hayRecorte_ = true;
  else hayRecorte_ = false;
  /* the mode's colour (3D: Neural's blue, the performance's amber, OEM's purple; without 3D, ShaderHub's red), towards white: it
     reads as «here» and not as «chosen», which is the accent's outline */
  float c[3];
  for (int i = 0; i < 3; i++) c[i] = accent[i] + (1.0f - accent[i]) * 0.55f;
  const float rad = std::max(6.0f, std::min(14.0f, std::min(r.w, r.h) * 0.5f));
  if (!cover) {
    mask9({r.x - 3.0f, r.y - 3.0f, r.w + 6.0f, r.h + 6.0f}, 2, rad + 3.0f, accent[0], accent[1], accent[2], 0.22f);   /* a soft glow */
    mask9({r.x - 1.5f, r.y - 1.5f, r.w + 3.0f, r.h + 3.0f}, 2, rad + 1.5f, accent[0], accent[1], accent[2], 0.35f);
    mask9(r, 2, rad, c[0], c[1], c[2], 0.96f);
  }
  hayRecorte_ = hadClip, recorte_ = hadRect;
}

// The left stick moves this pointer without moving the compositor's focus.
void Hud::drawPadPointer() {
  if (!st_.padPointer || (!st_.panel && !st_.pad)) return;
  drawPadPointer(st_.padPointerX, st_.padPointerY);
}

void Hud::drawPadPointer(float x, float y) {
  const bool hadClip = hayRecorte_;
  hayRecorte_ = false;
  float accent[3];
  cursorAccent(accent);
  /* (3.1) over an edge of the panel's window that resizes: the same double arrow as the mouse's cursor there (panel_window.h arrowFor),
     white with the colour in its middle, as the controller's dot; A held on it pulls that edge */
  if (const int arrow = st_.marco && st_.windowLayout() && panelCaja_.w > 0.0f
                            ? panelwindow::arrowFor(panelwindow::edgesAt({panelCaja_.x, panelCaja_.y, panelCaja_.w, panelCaja_.h}, x, y))
                            : panelwindow::NoArrow;
      arrow != panelwindow::NoArrow) {
    const Rect &m = icoResize_[arrow - 1];
    icono({x - 15.0f, y - 15.0f + 1.5f, 30.0f, 30.0f}, m, 0.0f, 0.0f, 0.0f, 0.55f);   /* its shadow */
    icono({x - 14.0f, y - 14.0f, 28.0f, 28.0f}, m, 1.0f, 1.0f, 1.0f, 0.97f);
    mask9({x - 2.5f, y - 2.5f, 5.0f, 5.0f}, 0, 2.5f, accent[0], accent[1], accent[2], 1.0f);
    hayRecorte_ = hadClip;
    return;
  }
  mask9({x - 11.0f, y - 11.0f, 22.0f, 22.0f}, 0, 11.0f, 0.0f, 0.0f, 0.0f, 0.45f);
  mask9({x - 8.0f, y - 8.0f, 16.0f, 16.0f}, 0, 8.0f, 1.0f, 1.0f, 1.0f, 0.96f);
  mask9({x - 3.5f, y - 3.5f, 7.0f, 7.0f}, 0, 3.5f, accent[0], accent[1], accent[2], 1.0f);
  hayRecorte_ = hadClip;
}

void Hud::setDepthThumbnail(const std::vector<uint8_t> &gray, int w, int h, const std::string &status) {
  depthThumbnail_.resize(gray.size() * 4);
  for (size_t p = 0; p < gray.size(); ++p) {
    uint8_t *pixel = depthThumbnail_.data() + p * 4;
    pixel[0] = pixel[1] = pixel[2] = gray[p];
    pixel[3] = 255;
  }
  depthThumbW_ = w;
  depthThumbH_ = h;
  depthStatus_ = status;
}

void Hud::setDepthImage(std::vector<uint8_t> rgba, int w, int h) {
  if (w <= 0 || h <= 0 || rgba.size() != (size_t)w * h * 4u) rgba.clear(), w = h = 0;
  depthThumbnail_ = std::move(rgba);
  depthThumbW_ = w;
  depthThumbH_ = h;
  depthStatus_.clear();
}

void Hud::drawDepthThumbnail(int vw, int vh) {
  const float width = std::min(320.0f, (float)vw - 24.0f);
  const float height = width * 9.0f / 16.0f;
  const Rect box{(float)vw - width - 24.0f, (float)vh - height - 24.0f, width, height};
  askPanel_ = box;
  mask9(box, 0, 8.0f, 0.10f, 0.12f, 0.15f, 1.0f);
  mask9(box, 2, 8.0f, 0.36f, 0.48f, 0.61f, 0.92f);
  if (!depthThumbnail_.empty()) {
    const Rect image{box.x + 2.0f, box.y + 2.0f, box.w - 4.0f, box.h - 4.0f};
    imagenes_.push_back({image, image, depthThumbnail_.data(), depthThumbW_, depthThumbH_, 6.0f, v_.size()});
  } else {
    fuente_ = hayBarlow_ ? 1 : 0;
    textoCabe(depthStatus_, box.x + 12.0f, box.y + box.h * 0.5f - 7.0f, 14.0f, box.w - 24.0f,
              0.93f, 0.94f, 0.96f, 1.0f);
    fuente_ = 0;
  }
}

void Hud::drawDepthDivider() {
  const auto &divider = st_.depthDivider;
  const float width = W_ / sc_, height = H_ / sc_, split = divider.position * width;
  solid(split - 1.0f, 0.0f, 2.0f, height, 1.0f, 1.0f, 1.0f, 1.0f);
  float accent[3]{0.96f, 0.96f, 0.98f};
  if (divider.dragging || (divider.cursor && divider.near(width))) cursorAccent(accent);
  mask9({split - 5.0f, height * 0.5f - 34.0f, 10.0f, 68.0f}, 0, 5.0f, accent[0], accent[1], accent[2], 0.95f);
  if (divider.cursor) drawPadPointer(divider.x * width, divider.y * height);
}

/* (2.7.9) the foveation's zones over the whole picture: the full-detail area green, the faded edge's end yellow with the band
   between them lightly tinted, each face's box cyan (as bright as it shows), and a cross where the area is going, with what it
   follows. Lines and fills only: no picture enters the HUD */
void Hud::drawFoveaZones(int vw, int vh) {
  const auto &z = st_.foveaZones;
  const float W = (float)vw, H = (float)vh, line = 2.0f;
  const auto box = [&](const float r[4], float cr, float cg, float cb, float ca, float fill) {
    const float x0 = (r[0] - r[2]) * W, y0 = (r[1] - r[3]) * H, w = 2.0f * r[2] * W, h = 2.0f * r[3] * H;
    if (fill > 0.0f) solid(x0, y0, w, h, cr, cg, cb, fill);
    solid(x0, y0, w, line, cr, cg, cb, ca), solid(x0, y0 + h - line, w, line, cr, cg, cb, ca);
    solid(x0, y0, line, h, cr, cg, cb, ca), solid(x0 + w - line, y0, line, h, cr, cg, cb, ca);
  };
  box(z.outer, 1.0f, 0.86f, 0.25f, 0.85f, 0.06f);
  box(z.full, 0.25f, 1.0f, 0.4f, 0.95f, 0.05f);
  for (int k = 0; k < std::min(3, z.faces); k++) {
    const float a = std::max(0.15f, std::min(1.0f, z.face[k][4]));
    box(z.face[k], 0.2f, 0.9f, 1.0f, a, 0.08f * a);
  }
  const float px = z.point[0] * W, py = z.point[1] * H;
  solid(px - 14.0f, py - 1.0f, 28.0f, 2.0f, 1.0f, 1.0f, 1.0f, 0.95f);
  solid(px - 1.0f, py - 14.0f, 2.0f, 28.0f, 1.0f, 1.0f, 1.0f, 0.95f);
  if (!z.follows.empty()) text(z.follows, px + 18.0f, py - 26.0f, 22.0f, 1.0f, 1.0f, 1.0f, 0.95f);
}

void Hud::drawHeadFace(Rect box, float size) {
  const float faceScale = size / 64.0f;
  // The head pose rotates a generic wireframe. No camera pixels enter the HUD.
  constexpr float radians = 0.01745329252f;
  const auto &pose = st_.headPosePreview;
  const float yaw = pose.valid ? pose.yaw * radians : 0.0f;
  const float pitch = pose.valid ? pose.pitch * radians : 0.0f;
  const float roll = pose.valid ? pose.roll * radians : 0.0f;
  const float cy = std::cos(yaw), sy = std::sin(yaw);
  const float cp = std::cos(pitch), sp = std::sin(pitch);
  const float cr = std::cos(roll), sr = std::sin(roll);
  using Point = std::array<float, 3>;
  constexpr Point outline[]{
      {0, -22, 1}, {10, -19, 0}, {16, -12, -1}, {17, 0, -1}, {13, 11, 1},
      {7, 18, 4}, {0, 20, 6}, {-7, 18, 4}, {-13, 11, 1}, {-17, 0, -1},
      {-16, -12, -1}, {-10, -19, 0}};
  constexpr Point leftEye[]{{-12, -5, 6}, {-8, -7, 9}, {-4, -6, 11}};
  constexpr Point rightEye[]{{4, -6, 11}, {8, -7, 9}, {12, -5, 6}};
  constexpr Point nose[]{{0, -7, 10}, {1, -2, 13}, {2, 3, 17}, {-2, 5, 12}};
  constexpr Point mouth[]{{-6, 10, 8}, {0, 11, 11}, {6, 10, 8}};
  const auto project = [&](const Point &point) {
    const auto &[x, y, z] = point;
    const float side = cy * x + sy * z, forward = -sy * x + cy * z;
    const float vertical = cp * y + sp * forward;
    return std::array<float, 2>{box.x + size * 0.5f + faceScale * (cr * side - sr * vertical),
                               box.y + size * 0.5f + faceScale * (sr * side + cr * vertical)};
  };
  const float u = (white_.x + 2.0f) / aw_, v = (white_.y + 2.0f) / ah_;
  const float visible = pose.valid ? 1.0f : 0.38f;
  const auto stroke = [&](const auto &from, const auto &to, float ink, bool accent) {
    const float ax = from[0], ay = from[1], bx = to[0], by = to[1];
    const float dx = bx - ax, dy = by - ay, length = std::hypot(dx, dy);
    if (length < 0.05f) return;
    const float nx = -dy / length, ny = dx / length;
    const float feather = 0.85f / sc_;
    const float opacity = ink * visible;
    const auto strip = [&](float lo, float hi, float a0, float a1) {
      const auto vertex = [&](float x, float y, float width, float alpha) {
        return HudVertex{(x + nx * width) * sc_, (y + ny * width) * sc_, u, v,
                         accent ? 0.50f : 0.80f, accent ? 0.85f : 0.87f, 0.95f, alpha};
      };
      const auto a = vertex(ax, ay, lo, a0), b = vertex(bx, by, lo, a0);
      const auto c = vertex(ax, ay, hi, a1), d = vertex(bx, by, hi, a1);
      v_.insert(v_.end(), {a, b, c, d, c, b});
    };
    const float half = 0.42f * faceScale;
    strip(-half - feather, -half, 0.0f, opacity);
    strip(-half, half, opacity, opacity);
    strip(half, half + feather, opacity, 0.0f);
  };
  const auto curve = [&](const auto &path, bool closed, float opacity, bool accent = false) {
    const int count = static_cast<int>(std::size(path));
    const auto knot = [&](int index) -> const Point & {
      return path[closed ? (index + count) % count : std::clamp(index, 0, count - 1)];
    };
    auto previous = project(knot(0));
    for (int i = 0; i < (closed ? count : count - 1); ++i) {
      const auto &a = knot(i - 1), &b = knot(i), &c = knot(i + 1), &d = knot(i + 2);
      for (const float t : {0.5f, 1.0f}) {
        const float t2 = t * t, t3 = t2 * t;
        Point point{};
        for (size_t axis = 0; axis < point.size(); ++axis)
          point[axis] = 0.5f * ((-t3 + 2 * t2 - t) * a[axis] + (3 * t3 - 5 * t2 + 2) * b[axis] +
                               (-3 * t3 + 4 * t2 + t) * c[axis] + (t3 - t2) * d[axis]);
        const auto next = project(point);
        stroke(previous, next, opacity, accent);
        previous = next;
      }
    }
  };
  poseStrokeBegin_ = v_.size();
  curve(outline, true, 0.92f);
  curve(leftEye, false, 0.78f);
  curve(rightEye, false, 0.78f);
  curve(nose, false, 0.94f, true);
  curve(mouth, false, 0.60f);
  poseStrokeEnd_ = v_.size();
}

void Hud::drawHeadCalibration(int vw, int vh) {
  const State::HeadCalibration &c = st_.headCal;
  float accent[3];
  pillAccent(accent);
  const float green[3] = {0.36f, 0.86f, 0.46f};
  solid(0.0f, 0.0f, (float)vw, (float)vh, 0.02f, 0.03f, 0.05f, c.big ? 1.0f : 0.92f);   /* (3.0.56) the probe: nothing of the panel shows */
  fuente_ = hayBarlow_ ? 1 : 0;
  /* (3.2.7) the way back on screen, between the centre and the top target so it covers neither. Before, only B or Esc
     left the calibration and there was no button to return to the settings. */
  const float bw = 210.0f, bh = 40.0f;
  headCalClose_ = {((float)vw - bw) * 0.5f, (float)vh * 0.28f - bh * 0.5f, bw, bh};
  mask9({headCalClose_.x - 1.0f, headCalClose_.y - 1.0f, headCalClose_.w + 2.0f, headCalClose_.h + 2.0f}, 1, 11.0f,
        accent[0], accent[1], accent[2], 0.90f);
  mask9(headCalClose_, 1, 10.0f, 0.07f, 0.09f, 0.13f, 0.96f);
  text(idioma::trf("Volver a {}", {idioma::tr("Ajustes")}), headCalClose_.x + headCalClose_.w * 0.5f,
       headCalClose_.y + 11.0f, 15.0f, 0.92f, 0.94f, 0.97f, 1.0f, true);
  if (c.result) {   /* the end: each target's error and the grade, in the middle */
    const float w = std::min(640.0f, (float)vw - 40.0f), x = ((float)vw - w) * 0.5f;
    float y = (float)vh * 0.5f - 40.0f - 26.0f * (float)c.lines.size() * 0.5f;
    fuente_ = hayBarlow_ ? 2 : 0;
    text(c.line, (float)vw * 0.5f, y, 26.0f, 1.0f, 1.0f, 1.0f, 1.0f, true);
    fuente_ = hayBarlow_ ? 1 : 0;
    y += 48.0f;
    for (const std::string &l : c.lines) textoCabe(l, x + 40.0f, y, 15.0f, w - 80.0f, 0.86f, 0.89f, 0.93f, 1.0f), y += 26.0f;
    text(c.sub, (float)vw * 0.5f, y + 20.0f, 14.0f, 0.62f, 0.67f, 0.74f, 1.0f, true);
    return;
  }
  /* a target: a ring that fills while it is held, a dot in it, green once it counts (with a short pulse) */
  auto target = [&](float fx, float fy, float hold, bool done, float pulse) {
    const float tx = fx * (float)vw, ty = fy * (float)vh, r = 22.0f;
    const float *col = done ? green : accent;
    if (done && pulse >= 0.0f && pulse < 0.35f) {
      const float p = pulse / 0.35f, pr = r + 26.0f * p;
      mask9({tx - pr, ty - pr, 2.0f * pr, 2.0f * pr}, 0, pr, green[0], green[1], green[2], 0.35f * (1.0f - p));
    }
    mask9({tx - r - 10.0f, ty - r - 10.0f, 2.0f * r + 20.0f, 2.0f * r + 20.0f}, 0, r + 10.0f, col[0], col[1], col[2], 0.14f);
    icono({tx - r, ty - r, 2.0f * r, 2.0f * r}, icoAnillo_, col[0], col[1], col[2], 0.55f);
    const float hr = 4.0f + (r - 6.0f) * std::clamp(done ? 1.0f : hold, 0.0f, 1.0f);
    mask9({tx - hr, ty - hr, 2.0f * hr, 2.0f * hr}, 0, hr, col[0], col[1], col[2], done ? 0.95f : 0.55f);
    mask9({tx - 4.0f, ty - 4.0f, 8.0f, 8.0f}, 0, 4.0f, 1.0f, 1.0f, 1.0f, 1.0f);
  };
  const bool ring = !c.dots.empty();
  if (ring) {   /* the centre stays green, and the eight around it */
    target(0.5f, 0.5f, 1.0f, true, -1.0f);
    for (size_t k = 0; k < c.dots.size(); k++)
      target(c.dots[k][0], c.dots[k][1], k < c.dotHold.size() ? c.dotHold[k] : 0.0f, k < c.dotDone.size() && c.dotDone[k], -1.0f);
  } else {
    target(c.target[0], c.target[1], c.hold, c.green, c.greenFor);
  }
  if (c.big) {   /* (3.0.56) the head probe: the cross, then the words big in the middle, away from the dot */
    if (c.look[0] >= 0.0f && c.look[1] >= 0.0f) {
      const float lx = std::clamp(c.look[0], 0.0f, 1.0f) * (float)vw, ly = std::clamp(c.look[1], 0.0f, 1.0f) * (float)vh;
      mask9({lx - 12.0f, ly - 12.0f, 24.0f, 24.0f}, 0, 12.0f, 1.0f, 1.0f, 1.0f, 0.22f);
      solid(lx - 20.0f, ly - 1.5f, 40.0f, 3.0f, 1.0f, 1.0f, 1.0f, 0.85f);
      solid(lx - 1.5f, ly - 20.0f, 3.0f, 40.0f, 1.0f, 1.0f, 1.0f, 0.85f);
    }
    const bool centred = c.target[1] > 0.3f && c.target[1] < 0.7f && c.target[0] > 0.3f && c.target[0] < 0.7f;
    const float lineY = centred ? (float)vh * 0.5f + 70.0f : c.target[1] < 0.3f ? (float)vh * 0.5f - 20.0f : (float)vh * 0.5f - 110.0f;
    fuente_ = hayBarlow_ ? 2 : 0;
    text(c.line, (float)vw * 0.5f, lineY, 48.0f, 1.0f, 1.0f, 1.0f, 1.0f, true);
    fuente_ = hayBarlow_ ? 1 : 0;
    text(pad::prompt(c.sub, st_.padFamily, st_.padGuideBindings, st_.padConfirmEast), (float)vw * 0.5f, lineY + 70.0f, 34.0f, 0.80f, 0.84f, 0.90f, 1.0f, true);
    return;
  }
  const float tx = c.target[0] * (float)vw, ty = ring ? (float)vh * 0.5f : c.target[1] * (float)vh;
  /* where the head points now: a small cross-hair */
  if (c.look[0] >= 0.0f && c.look[1] >= 0.0f) {
    const float lx = std::clamp(c.look[0], 0.0f, 1.0f) * (float)vw, ly = std::clamp(c.look[1], 0.0f, 1.0f) * (float)vh;
    mask9({lx - 9.0f, ly - 9.0f, 18.0f, 18.0f}, 0, 9.0f, 1.0f, 1.0f, 1.0f, 0.22f);
    solid(lx - 14.0f, ly - 1.0f, 28.0f, 2.0f, 1.0f, 1.0f, 1.0f, 0.85f);
    solid(lx - 1.0f, ly - 14.0f, 2.0f, 28.0f, 1.0f, 1.0f, 1.0f, 0.85f);
  }
  /* the face, turned as the head, under the middle; and the line to read */
  const float fs = std::min(150.0f, (float)vh * 0.18f);
  const bool low = !ring && c.target[1] > 0.7f;   /* a target at the bottom: the words and the face go up */
  (void)tx;
  /* with the ring, the words under the centre and the face above it: the edges are all taken */
  const float lineY = ring ? (float)vh * 0.5f + 56.0f : low ? 60.0f : (float)vh - 92.0f, subY = ring ? (float)vh * 0.5f + 90.0f : low ? 94.0f : (float)vh - 58.0f;
  const Rect face{(float)vw * 0.5f - fs * 0.5f, ring ? (float)vh * 0.5f - fs - 56.0f : low ? 130.0f : (float)vh - fs - 110.0f, fs, fs};
  if (ring || std::fabs(ty - (face.y + fs * 0.5f)) > fs) {
    mask9(face, 0, 14.0f, 0.06f, 0.08f, 0.11f, 0.85f);
    drawHeadFace(face, fs);
  }
  fuente_ = hayBarlow_ ? 2 : 0;
  text(c.line, (float)vw * 0.5f, lineY, 22.0f, 1.0f, 1.0f, 1.0f, 1.0f, true);
  fuente_ = hayBarlow_ ? 1 : 0;
  std::string sub = c.sub;
  if (c.steps > 1) sub = idioma::trf("{} de {}", {std::to_string(c.step), std::to_string(c.steps)}) + (sub.empty() ? "" : " · " + sub);
  text(sub, (float)vw * 0.5f, subY, 14.0f, 0.66f, 0.71f, 0.78f, 1.0f, true);
}

void Hud::drawHeadPosePreview(int vw, int vh) {
  constexpr float margin = 20.0f;
  const float size = st_.compactDepthCard ? 64.0f : 180.0f;
  const float faceScale = size / 64.0f;
  if (vw < size + 2.0f * margin || vh < size + 2.0f * margin) return;
  const Rect box = st_.compactDepthCard ? Rect{askPanel_.x + askPanel_.w - size - 8.0f, askPanel_.y + 8.0f, size, size}
                                       : Rect{vw - margin - size, margin, size, size};
  mask9(box, 0, 9.0f * faceScale, 0.06f, 0.08f, 0.11f, 0.76f);

  drawHeadFace(box, size);
  if (st_.headPosePreview.captureAvailable) {
    constexpr float width = 128.0f, height = 26.0f;
    if (vw < width + 2.0f * margin || vh < box.y + box.h + height + margin) return;
    poseCaptureBox_ = {box.x + (size - width) * 0.5f, box.y + box.h + 6.0f, width, height};
    mask9(poseCaptureBox_, 0, 7.0f, 0.07f, 0.11f, 0.16f, 0.94f);
    if (st_.headPosePreview.capturing) mask9(poseCaptureBox_, 2, 7.0f, 0.44f, 0.78f, 0.93f, 0.88f);
    const auto label = idioma::tr(st_.headPosePreview.capturing ? "Detener captura" : "Tomar foco y capturar");
    textoCabe(label, poseCaptureBox_.x + width * 0.5f, poseCaptureBox_.y + 7.0f, 11.5f, width - 12.0f,
              0.88f, 0.94f, 0.98f, 1.0f, true);
  }
}

bool Hud::poseCaptureBounds(float *x, float *y, float *w, float *h) const {
  if (poseCaptureBox_.w <= 0.0f) return false;
  *x = poseCaptureBox_.x * sc_, *y = poseCaptureBox_.y * sc_;
  *w = poseCaptureBox_.w * sc_, *h = poseCaptureBox_.h * sc_;
  return true;
}

std::string Hud::padGuideButton(pad::Button button) const {
  const pad::Button bound = st_.padGuideBindings.input[button];
  if (st_.padFamily != pad::Family::Xbox) return pad::symbol(st_.padFamily, bound);
  if (bound == pad::View) return idioma::tr("Vista");
  if (bound == pad::Menu) return "menu";
  if (bound == pad::Guide) return "guide";
  return pad::symbol(st_.padFamily, bound);
}

std::string Hud::padGuideDirections() const {
  const auto &input = st_.padGuideBindings.input;
  if (input[pad::Up] == pad::Up && input[pad::Down] == pad::Down && input[pad::Left] == pad::Left && input[pad::Right] == pad::Right)
    return "D-pad";
  return padGuideButton(pad::Up) + " " + padGuideButton(pad::Down) + " " + padGuideButton(pad::Left) + " " + padGuideButton(pad::Right);
}

void Hud::drawDeskHints(int vw, int vh) {
  float accent[3];
  pillAccent(accent);
  const bool east = st_.padConfirmEast;
  std::vector<PadHint> hints = {{padGuideButton(east ? pad::B : pad::A), idioma::tr("Clic")},
                                {padGuideButton(east ? pad::A : pad::B), idioma::tr("Clic derecho")},
                                {"LS", idioma::tr("Cursor")},
                                {padGuideDirections(), idioma::tr("Navegar")},
                                {"RS", idioma::tr("Desplazar")}};
  hints.push_back({padGuideButton(pad::LT) + " " + padGuideButton(pad::RT),
                   st_.padDeskYoutube ? idioma::tr("Retroceder / avanzar") : st_.padDeskVideo ? idioma::tr("Desplazar")
                                                                                           : idioma::tr("Pista anterior / siguiente")});
  hints.push_back({padGuideButton(pad::LB) + " " + padGuideButton(pad::RB), idioma::tr("Volumen")});
  if (st_.padDeskKeyboard) hints.push_back({padGuideButton(pad::Y), idioma::tr("Teclado")});
  hints.push_back({padGuideButton(pad::Menu), st_.padDeskVideo ? idioma::tr("Intro") : idioma::tr("Maximizar / restaurar")});
  hints.push_back({padGuideButton(pad::Guide), idioma::tr("Lanzador")});
  askPanel_ = drawPadGuide(vw, vh, accent, hints);
}

void Hud::drawGameHints(int vw, int vh) {
  float accent[3];
  pillAccent(accent);
  askPanel_ = drawPadGuide(vw, vh, accent, {{padGuideButton(pad::Guide), idioma::tr("Lanzador")}}, true);
}

Hud::Rect Hud::drawPadGuide(int vw, int vh, const float accent[3], const std::vector<PadHint> &hints, bool game) {
  const int font = fuente_;
  const float restoreAlpha = alfaGlobal_;
  fuente_ = hayBarlow_ ? 1 : 0;
  const std::string back = !game ? padGuideButton(pad::View) : st_.padFamily == pad::Family::Xbox ?
      idioma::tr("Vista") : pad::symbol(st_.padFamily, pad::View);
  // Full-screen panels have a dedicated bottom strip. Keep the guide away from the focused
  // control and the tab column, including when the player moves between them with the D-pad.
  const float footer = game ? 0.0f : padpanel::footerHeight(st_, vw, vh, fondoVelado());
  if (footer > 0) {
    const PadHint hide{back, idioma::tr("Ocultar guía")};
    const float glyph = 22.0f, label = 16.0f, gap = 18.0f, inset = 18.0f;
    const size_t count = hints.size() + 1;
    float fixed = 2 * inset + gap * (float)(count - 1), words = 0.0f;
    for (size_t i = 0; i < count; ++i) {
      const auto &hint = i < hints.size() ? hints[i] : hide;
      fixed += padGlyph(hint.glyph, 0, 0, glyph, false) + 7.0f;
      words += textWidth(hint.text, label);
    }
    const float ratio = std::clamp(((float)vw - 36.0f - fixed) / std::max(1.0f, words), 0.0f, 1.0f);
    const float width = fixed + words * ratio;
    const Rect bar{std::floor(((float)vw - width) * 0.5f), (float)vh - footer, width, footer - 10.0f};
    const float cy = bar.y + bar.h * 0.5f;
    float x = bar.x + inset;
    alfaGlobal_ *= clearOfLauncher(0, bar);
    mask9(bar, 1, 10.0f, canal(pal_.tarjeta, 0), canal(pal_.tarjeta, 1), canal(pal_.tarjeta, 2), 0.97f);
    mask9(bar, 2, 10.0f, accent[0], accent[1], accent[2], 0.34f);
    for (size_t i = 0; i < count; ++i) {
      const auto &hint = i < hints.size() ? hints[i] : hide;
      x += padGlyph(hint.glyph, x, cy, glyph) + 7.0f;
      const float available = ratio * textWidth(hint.text, label);
      textoCabe(hint.text, x, cy - 10.0f, label, available + 0.1f, 0.94f, 0.95f, 0.98f, 1.0f);
      x += available + gap;
    }
    fuente_ = font;
    alfaGlobal_ = restoreAlpha;
    padGuideBox_ = {};   // only the side guide can obstruct a wallpaper preview
    return bar;
  }
  const bool folded = game ? st_.padGameGuide == pad::GameGuideView::Folded : st_.padGuideCollapsed;
  const bool floating = st_.panel && (!st_.marco || st_.windowLayout()) && panelCaja_.w > 0.0f;
  float right = floating ? panelCaja_.x + panelCaja_.w : (float)vw;
  if (!st_.panel && !game && !st_.padDeskHints) {
    if (!st_.gpu.left && menuFg_.w > 0.0f && menuFg_.x > 120.0f) right = menuFg_.x;
    if (fgHelp_.w > 0.0f && fgHelp_.x > 120.0f) right = std::min(right, fgHelp_.x);   /* (2.6.17) nor on the card of the option the ring is on */
    if (menuRend_.w > 0.0f && menuRend_.x > 120.0f) right = std::min(right, menuRend_.x);
  }
  const float center = floating ? panelCaja_.y + panelCaja_.h * 0.5f : vh * 0.5f;
  const float height = 64.0f + 37.0f * (hints.size() + 1);
  const float usableWidth = floating ? panelCaja_.w : right;
  const float usableHeight = floating ? panelCaja_.h : (float)vh;
  const float scale = std::max(0.3f, std::min({1.0f, usableWidth / 328.0f, usableHeight / (height + 40.0f)}));
  const float margin = 20.0f * scale;
  // The expanded and folded views retain identical bounds inside the right-anchored surface.
  Rect box{right - margin - 288.0f * scale, center - height * scale * 0.5f, 288.0f * scale, height * scale};
  if (st_.panel && !game && !st_.padPointer && padRing_.w > 0.0f) {
    const float left = (floating ? panelCaja_.x : 0.0f) + margin;
    const float reach = folded ? 110.0f * scale : box.w;
    if (padRing_.x + padRing_.w > right - margin - reach && padRing_.x > left + reach &&
        padRing_.y < box.y + box.h && padRing_.y + padRing_.h > box.y)
      box.x = left + reach - box.w;
  }
  const auto card = [&](Rect rect) {
    mask9(rect, 1, 12.0f * scale, canal(pal_.tarjeta, 0), canal(pal_.tarjeta, 1), canal(pal_.tarjeta, 2), 0.97f);
    mask9(rect, 2, 12.0f * scale, accent[0], accent[1], accent[2], 0.42f);
  };
  const auto smooth = [](float e0, float e1, float v) {
    const float k = std::clamp((v - e0) / (e1 - e0), 0.0f, 1.0f);
    return k * k * (3.0f - 2.0f * k);
  };
  // The guide comes in from the right edge, and folding shrinks its card into the chip: the rows fade out first, the card
  // changes size, and the chip's own drawing fades in last (and back the same way).
  const uint64_t which = game ? 1 : st_.padDeskHints ? 2 : 0;
  const float appear = anima(clv(174, which), 1.0f, 0.065f, 1.0f, 0.0f);
  const float fold = anima(clv(175, which), folded ? 1.0f : 0.0f, 0.060f);
  const float morph = smooth(0.18f, 0.90f, fold), rowsAlpha = 1.0f - smooth(0.0f, 0.30f, fold), chipAlpha = smooth(0.60f, 1.0f, fold);
  const float guideAlpha = alfaGlobal_ * (0.15f + 0.85f * appear) * clearOfLauncher(which, folded ? Rect{box.x + box.w - 110.0f * scale, center - 19.0f * scale, 110.0f * scale, 38.0f * scale} : box);
  const float glyph = 20.0f * scale, backWidth = padGlyph(back, 0.0f, 0.0f, glyph, false);
  const float chipW = backWidth + (game ? 62.0f : 41.0f) * scale, chipH = 38.0f * scale;
  const float slide = (1.0f - appear) * 14.0f * scale;
  const Rect chip{box.x + box.w - chipW + slide, center - chipH * 0.5f, chipW, chipH};
  const Rect open{box.x + slide, box.y, box.w, box.h};
  alfaGlobal_ = guideAlpha;
  const Rect shown{mezcla(open.x, chip.x, morph), mezcla(open.y, chip.y, morph), mezcla(open.w, chip.w, morph), mezcla(open.h, chip.h, morph)};
  if (st_.panel && !game) padGuideBox_ = shown;   /* (2.6.17) Fondos' preview stays clear of it */
  card(shown);
  if (chipAlpha > 0.0f) {
    alfaGlobal_ = guideAlpha * chipAlpha;
    const float glyphWidth = backWidth;
    icono({chip.x + 9.0f * scale, chip.y + 11.0f * scale, 16.0f * scale, 16.0f * scale}, icoChevronIzq_,
          0.93f, 0.95f, 1.0f, 0.95f);
    padGlyph(back, chip.x + 31.0f * scale, center, glyph);
    if (game) text("×2", chip.x + glyphWidth + 36.0f * scale, chip.y + 10.0f * scale, 14.0f * scale, 0.93f, 0.95f, 1.0f, 0.95f);
  }
  if (rowsAlpha > 0.0f) {
    alfaGlobal_ = guideAlpha * rowsAlpha;
    const Rect box = open;
    const float left = box.x + 18.0f * scale, label = box.x + 124.0f * scale;
    text(idioma::tr("Mando"), left, box.y + 16.0f * scale, 20.0f * scale, 0.95f, 0.96f, 0.98f, 1.0f);
    solid(left, box.y + 48.0f * scale, box.w - 36.0f * scale, scale, accent[0], accent[1], accent[2], 0.32f);
    const auto drawRow = [&](const PadHint &hint, size_t i) {
      const float cy = box.y + (71.0f + (float)i * 37.0f) * scale;
      float size = 22.0f * scale;
      const float maxWidth = 90.0f * scale;
      const float preferred = padGlyph(hint.glyph, 0.0f, 0.0f, size, false);
      if (preferred > maxWidth) size *= maxWidth / preferred;
      const float glyphWidth = padGlyph(hint.glyph, 0.0f, 0.0f, size, false);
      padGlyph(hint.glyph, left + (maxWidth - glyphWidth) * 0.5f, cy, size);
      textoCabe(hint.text, label, cy - 10.0f * scale, 16.0f * scale, box.x + box.w - label - 16.0f * scale,
                0.94f, 0.95f, 0.98f, 1.0f);
    };
    const float alpha = alfaGlobal_;
    const float keyboardUp = anima(clv(176, which), st_.padDeskKeyboardUp ? 1.0f : 0.0f, 0.060f);
    for (size_t i = 0; i < hints.size(); ++i) {
      const std::string &key = hints[i].glyph;
      const bool keyboardUses = st_.padDeskKeyboardUp && (key == padGuideButton(pad::A) || key == padGuideButton(pad::B) ||
                                                        key == padGuideButton(pad::Y) || key == padGuideButton(pad::Menu));
      alfaGlobal_ = alpha * (keyboardUses ? 1.0f - 0.65f * keyboardUp : 1.0f);
      drawRow(hints[i], i);
    }
    alfaGlobal_ = alpha;
    drawRow({back, idioma::tr("Ocultar guía")}, hints.size());
  }
  alfaGlobal_ = restoreAlpha;
  fuente_ = font;
  return box;
}

/* (2.0) a controller button as the hints draw it, its middle at height `cy`: A, B, X and Y in their colours, the central button and Menu in
   a grey circle, the shoulders and triggers in a small capsule with their names. Its width; `draw` false only measures it */
void Hud::drawPadShape(int shape, float cx, float cy, float size) {
  constexpr float color[4][3] = {{.44f,.75f,1.f},{1.f,.48f,.48f},{1.f,.61f,.88f},{.36f,.93f,.76f}};
  const auto &c = color[shape];
  icono({cx-size*.5f, cy-size*.5f, size, size}, padShapes_[shape], c[0], c[1], c[2], 1.f);
}

void Hud::drawBackContent(bool forward, float scale, const std::string &label, const float *ink) {
  const Rect &r = panelBack_;
  if (st_.launcherBack || st_.controllerLayout) {
    const auto button = padGuideButton(st_.padConfirmEast ? pad::A : pad::B);
    const float d = 23 * scale, x = r.x + 10 * scale, cy = r.y + r.h * .5f;
    mask9({x, cy-d*.5f, d, d}, 0, d*.5f, .07f,.09f,.13f,.98f);
    const int shape = pad::shape(button);
    if (shape >= 0) drawPadShape(shape, x+d*.5f, cy, d*.75f);
    else {
      const std::string key = button == "menu" ? "≡" : button;
      textoCabe(key, x+d*.5f, cy-8*scale, 14*scale, d-3*scale, 1.f,1.f,1.f,1.f,true);
    }
    forward = false;
  } else {
    icono({forward ? r.x+r.w-32*scale : r.x+14*scale, r.y+8*scale, 18*scale, 18*scale},
          forward ? icoAdelante_ : icoBack_, ink[0], ink[1], ink[2], 1.f);
  }
  text(label, r.x + (forward ? 16.f : 40.f)*scale, r.y+8*scale, 15*scale, ink[0], ink[1], ink[2], 1.f);
}

float Hud::padGlyph(const std::string &glyph, float x, float cy, float g, bool draw) {
  const float ink[3] = {0.93f, 0.94f, 0.96f};
  const int shape = pad::shape(glyph);
  if (shape >= 0) {
    if (draw) {
      mask9({x,cy-g*.5f,g,g}, 0, g*.5f, .07f,.09f,.13f,.95f);
      drawPadShape(shape, x+g*.5f, cy, g*.82f);
    }
    return g;
  }
  if (glyph == "A" || glyph == "B" || glyph == "X" || glyph == "Y") {
    if (draw) {
      const char g0 = glyph[0];
      const float cr = g0 == 'A' ? 0.42f : g0 == 'B' ? 0.90f : g0 == 'X' ? 0.33f : 0.95f;
      const float cg = g0 == 'A' ? 0.78f : g0 == 'B' ? 0.36f : g0 == 'X' ? 0.58f : 0.80f;
      const float cb = g0 == 'A' ? 0.36f : g0 == 'B' ? 0.36f : g0 == 'X' ? 0.95f : 0.30f;
      mask9({x, cy - g * 0.5f, g, g}, 0, g * 0.5f, cr, cg, cb, 0.95f);
      text(glyph, x + (g - textWidth(glyph, 12.0f)) * 0.5f, cy - 7.0f, 12.0f, 0.06f, 0.06f, 0.07f, 1.0f);
    }
    return g;
  }
  if (glyph == "guide" || glyph == "menu") {
    if (draw) {
      mask9({x, cy - g * 0.5f, g, g}, 0, g * 0.5f, canal(pal_.controlHov, 0), canal(pal_.controlHov, 1),
            canal(pal_.controlHov, 2), 1.0f);
      if (glyph == "guide") icono({x + 3.0f, cy - g * 0.5f + 3.0f, g - 6.0f, g - 6.0f}, icoAnillo_, ink[0], ink[1], ink[2], 0.95f);
      else
        for (int k = -1; k <= 1; k++) solid(x + 5.5f, cy - 0.75f + 4.0f * (float)k, g - 11.0f, 1.5f, ink[0], ink[1], ink[2], 0.95f);
    }
    return g;
  }
  const float w = textWidth(glyph, 9.5f) + 12.0f;
  if (draw) {
    mask9({x, cy - 9.0f, w, 18.0f}, 0, 5.0f, canal(pal_.controlHov, 0), canal(pal_.controlHov, 1),
          canal(pal_.controlHov, 2), 1.0f);
    text(glyph, x + 6.0f, cy - 5.5f, 9.5f, ink[0], ink[1], ink[2], 0.95f);
  }
  return w;
}

// Keep the caret in view both in the original row and in the larger copy above the keyboard.
void Hud::drawEditingText(const ItemPanel &field, const Rect &box, float size, const float accent[3], const float ink[4]) {
  const float left = box.x + 10.0f, room = box.w - 20.0f, top = box.y + 7.5f;
  const std::string &value = field.valorTexto;
  const size_t cursor = std::min((size_t)field.cursor, value.size());
  const float beforeCursor = textWidth(value.substr(0, cursor), size);
  const float scroll = beforeCursor > room - 4.0f ? beforeCursor - (room - 4.0f) : 0.0f;
  if (field.seleccion && !value.empty())
    mask9({left - 3.0f, box.y + 6.0f, std::min(textWidth(value, size), room) + 6.0f, 20.0f}, 0, 4.0f, accent[0], accent[1],
          accent[2], 0.50f);
  const Rect clip = recorte_;
  const float x0 = std::max(clip.x, box.x + 5.0f), x1 = std::min(clip.x + clip.w, box.x + box.w - 5.0f);
  const float y0 = std::max(clip.y, box.y), y1 = std::min(clip.y + clip.h, box.y + box.h);
  recorte_ = {x0, y0, std::max(0.0f, x1 - x0), std::max(0.0f, y1 - y0)};
  text(value, left - scroll, top, size, ink[0], ink[1], ink[2], 0.97f);
  solid(left - scroll + beforeCursor, box.y + 7.0f, 1.5f, 18.0f, ink[0], ink[1], ink[2], 0.95f);
  recorte_ = clip;
}

/* (2.0) the controller's on-screen keyboard, like a phone's (Rodolfo: «tipo linux movil»): the panel in the hub's colours, the controller's
   buttons in a line at the top (with the button that hides it, for the mouse), and the keys as pad_keyboard.h placed them, with the hub's
   ring on the one the d-pad is on */
void Hud::drawPadKeyboard() {
  float accent[3];
  pillAccent(accent);
  const float ink[4] = {0.93f, 0.94f, 0.96f, 1.0f};
  const Rect box{st_.padKbBox[0], st_.padKbBox[1], st_.padKbBox[2], st_.padKbBox[3]};
  if (box.w <= 0.0f || box.h <= 0.0f) return;
  if (!st_.panelKeyboard) askPanel_ = box;
  fuente_ = hayBarlow_ ? 1 : 0;
  // It rises from the foot as it comes in, and sinks back as it goes.
  const float shown = anima(clv(101), st_.padKbClosing ? 0.0f : 1.0f, st_.padKbClosing ? 0.040f : 0.065f, 1.0f, 0.0f) * launcherAway_;
  const float sunk = desplazY_;
  alfaGlobal_ *= shown;
  desplazY_ += (1.0f - shown) * 22.0f;
  mask9(box, 1, 18.0f, Hud::canal(pal_.barra, 0), Hud::canal(pal_.barra, 1), Hud::canal(pal_.barra, 2), st_.panelKeyboard ? 1.0f : 0.95f);
  mask9(box, 2, 18.0f, accent[0], accent[1], accent[2], 0.35f);

  /* the line of the buttons, in the middle of the top; the hide button at its right end */
  const Rect hide{st_.padKbHide[0], st_.padKbHide[1], st_.padKbHide[2], st_.padKbHide[3]};
  const float cy = hide.h > 0.0f ? hide.y + hide.h * 0.5f : box.y + 20.0f;
  struct Hint {
    std::string glyph, text;
  };
  const bool east = st_.padConfirmEast;
  const bool embedded = st_.panelKeyboard;
  if (embedded) {
    // Use the live field (including its selection), even when the keyboard covers its row.
    auto field = [&](const ItemPanel &it) {
      const float label = std::min(box.w * 0.25f, textWidth(it.rotulo, 15.0f) + 14.0f);
      textoCabe(it.rotulo, box.x + 15, box.y + 18, 15, label - 10, ink[0], ink[1], ink[2], 0.90f);
      const Rect input{box.x + 15 + label, box.y + 12, hide.x - (box.x + 15 + label) - 8, 32};
      mask9(input, 1, 6, 0.04f, 0.05f, 0.08f, 1.0f);
      mask9(input, 2, 6, accent[0], accent[1], accent[2], 0.80f);
      drawEditingText(it, input, 16, accent, ink);
    };
    if (st_.padLauncher.visible) {
      const auto &board = st_.dashboard;
      ItemPanel it;
      it.rotulo = idioma::tr("Buscar");
      it.valorTexto = board.query;
      it.cursor = int(board.query.size());
      field(it);
      const auto result = board.found ? board.games[board.current().game].name : idioma::trf("Ninguno lleva «{}»",{board.query});
      const float resultW = std::min(box.w-12,textWidth(result,21)+48);
      const Rect badge{box.x+(box.w-resultW)*.5f,box.y-54,resultW,45};
      mask9(badge,1,14,.035f,.060f,.092f,.99f);
      mask9(badge,2,14,accent[0],accent[1],accent[2],.58f);
      textoCabe(result,box.x+box.w/2,box.y-44,21,resultW-24,1,1,1,1,true);
    } else for (const auto &it : st_.items) {
      if (it.tipo != ItemPanel::Texto || it.cursor < 0) continue;
      field(it);
      break;
    }
  }
  auto glyph = [&](pad::Button key) {
    if (embedded) return padGuideButton(key);
    return std::string(key == pad::Menu && st_.padFamily == pad::Family::Xbox ? "menu" : pad::symbol(st_.padFamily, key));
  };
  std::vector<Hint> hints = {{glyph(east ? pad::B : pad::A), idioma::tr("Escribir")},
                             {glyph(east ? pad::A : pad::B), idioma::tr("Borrar")},
                             {glyph(pad::X), idioma::tr("Espacio")},
                             {glyph(pad::LB), idioma::tr("Mayúsculas")},
                             {glyph(pad::RB), st_.padKbSigns ? "ABC" : "?123"}};
  if (embedded && !st_.padLauncher.visible) {
    hints.push_back({glyph(pad::LT), idioma::tr("Seleccionar todo")});
    hints.push_back({glyph(pad::RT), idioma::tr("Pegar")});
  }
  hints.push_back({glyph(pad::Menu), idioma::tr("Intro")});
  hints.push_back({glyph(pad::Y), embedded ? idioma::tr("Cancelar") : idioma::tr("Ocultar")});
  const float tam = 12.5f, g = 20.0f, inGap = 6.0f, outGap = embedded ? 12.0f : 18.0f;
  auto row = [&](size_t first, size_t end, float center) {
    float fixed = outGap * (float)(end - first - 1), words = 0;
    for (size_t i = first; i < end; ++i) {
      fixed += padGlyph(hints[i].glyph, 0, 0, g, false) + inGap;
      words += textWidth(hints[i].text, tam);
    }
    const float available = box.w - (embedded ? 24.0f : hide.w * 2 + 30.0f);
    const float ratio = std::clamp((available - fixed) / std::max(1.0f, words), 0.0f, 1.0f);
    float hx = std::round(box.x + (box.w - fixed - words * ratio) * 0.5f);
    for (size_t i = first; i < end; ++i) {
      const Hint &h = hints[i];
      hx += padGlyph(h.glyph, hx, center, g) + inGap;
      const float width = textWidth(h.text, tam) * ratio;
      textoCabe(h.text, hx, center - tam * 0.5f - 1.0f, tam, width + 0.1f, ink[0], ink[1], ink[2], 0.80f);
      hx += width + outGap;
    }
  };
  if (embedded && box.w < 900) {
    row(0, 5, box.y + 62);
    row(5, hints.size(), box.y + 88);
  } else row(0, hints.size(), embedded ? box.y + 65 : cy);
  if (hide.w > 0.0f) {
    mask9(hide, 0, hide.h * 0.5f, 1.0f, 1.0f, 1.0f, st_.padKbHideUnder ? 0.22f : 0.10f);
    const float s = hide.h * 0.55f;
    icono({hide.x + (hide.w - s) * 0.5f, hide.y + (hide.h - s) * 0.5f, s, s}, embedded ? icoCerrar_ : icoBajar_, ink[0], ink[1], ink[2], 0.95f);
  }

  /* the keys */
  const Rect *ring = nullptr;
  Rect focusBox{};
  for (const State::PadKey &k : st_.padKeys) {
    const Rect r{k.x, k.y, k.w, k.h};
    const float rad = std::min(8.0f, std::min(k.w, k.h) * 0.25f);
    float veil = k.command ? 0.07f : 0.14f;
    if (k.under) veil += 0.07f;
    if (k.lit) veil = 0.36f;
    // A pressed key lights at once and fades back; the mouse's highlight and the shift's state ease both ways.
    const uint64_t slot = (uint64_t)(&k - st_.padKeys.data());
    const float press = anima(clv(98, slot), k.lit ? 1.0f : 0.0f, k.lit ? 0.012f : 0.070f);
    veil = std::max(veil, anima(clv(99, slot), veil, k.lit ? 0.012f : 0.060f));
    mask9(r, 1, rad, 1.0f, 1.0f, 1.0f, veil);
    if (k.icon == 3) mask9(r, 1, rad, accent[0], accent[1], accent[2], 0.55f + 0.30f * press);
    if (k.icon == 1) {
      const float held = anima(clv(100, slot), k.on == 2 ? 0.80f : k.on == 1 ? 0.45f : 0.0f, 0.055f);
      if (held > 0.0f) mask9(r, 1, rad, accent[0], accent[1], accent[2], held);
    } else if (k.on > 0) {
      mask9(r, 1, rad, accent[0], accent[1], accent[2], k.on == 2 ? 0.80f : 0.45f);
    }
    if (k.icon > 0) {
      const Rect *m = k.icon == 1 ? &icoShift_ : k.icon == 2 ? &icoBorrar_ : k.icon == 3 ? &icoIntro_ : k.icon == 4 ? &icoChevronIzq_
                      : k.icon == 5 ? &icoChevronDer_ : &icoGlobo_;
      const float s = std::min(k.h * 0.46f, k.w * 0.5f);
      icono({k.x + (k.w - s) * 0.5f, k.y + (k.h - s) * 0.5f, s, s}, *m, ink[0], ink[1], ink[2], 0.95f);
      if (k.on == 2) solid(k.x + (k.w - s * 0.6f) * 0.5f, k.y + (k.h + s) * 0.5f + 3.0f, s * 0.6f, 2.0f, ink[0], ink[1], ink[2], 0.95f);
    } else if (!k.label.empty()) {
      const float size = std::round(k.label.size() <= 2 ? k.h * 0.42f : k.h * 0.30f);
      text(k.label, k.x + (k.w - textWidth(k.label, size)) * 0.5f, k.y + k.h * 0.5f - size * 0.5f - 1.0f, size, ink[0], ink[1], ink[2],
           k.command ? 0.85f : 1.0f);
    }
    if (!k.alt.empty()) {
      const float size = std::round(k.h * 0.26f);
      text(k.alt, k.x + k.w - textWidth(k.alt, size) - 6.0f, k.y + 3.0f, size, ink[0], ink[1], ink[2], 0.50f);
    }
    if (k.focus) focusBox = r, ring = &focusBox;
  }
  /* the ring, as in the hub (drawPadFocus): a little outside the key, gliding to the next one */
  if (ring) {
    const float out = 3.0f;
    const Rect goal{ring->x - out, ring->y - out, ring->w + 2.0f * out, ring->h + 2.0f * out};
    const Rect r{anima(clv(97, 0), goal.x, 0.040f, 60.0f, goal.x), anima(clv(97, 1), goal.y, 0.040f, 60.0f, goal.y),
                 anima(clv(97, 2), goal.w, 0.040f, 60.0f, goal.w), anima(clv(97, 3), goal.h, 0.040f, 60.0f, goal.h)};
    float c[3];
    for (int i = 0; i < 3; i++) c[i] = accent[i] + (1.0f - accent[i]) * 0.55f;
    const float rad = std::max(6.0f, std::min(11.0f, std::min(r.w, r.h) * 0.3f));
    mask9({r.x - 3.0f, r.y - 3.0f, r.w + 6.0f, r.h + 6.0f}, 2, rad + 3.0f, accent[0], accent[1], accent[2], 0.22f);
    mask9({r.x - 1.5f, r.y - 1.5f, r.w + 3.0f, r.h + 3.0f}, 2, rad + 1.5f, accent[0], accent[1], accent[2], 0.35f);
    mask9(r, 2, rad, c[0], c[1], c[2], 0.96f);
  }
  desplazY_ = sunk;
  fuente_ = 0;
}

void Hud::drawPadHints(int vw, int vh, const float accent[3]) {
  if (st_.gamepadTesting) return;
  const bool menuOpen = st_.panel ? padpanel::menu(st_) : (st_.menuNormal || st_.menuRendimiento);
  const bool modal = st_.panel && padpanel::modal(st_);
  const std::string ok = padGuideButton(st_.padConfirmEast ? pad::B : pad::A), back = padGuideButton(st_.padConfirmEast ? pad::A : pad::B);
  const std::string shoulders = padGuideButton(pad::LB) + " " + padGuideButton(pad::RB);
  const std::string triggers = padGuideButton(pad::LT) + " " + padGuideButton(pad::RT);
  std::vector<PadHint> hints;
  if (!modal && !menuOpen && st_.panel && (st_.padOrder.active() || st_.movingCard >= 0 || st_.movingTab >= 0) && !st_.padPointer) {
    std::string movement = idioma::tr("Mover");
    if (st_.padOrder.active()) {
      movement += st_.padOrder.effect >= 0 ? " ↑↓ " : " ←→ ";
      movement += std::to_string(st_.padOrder.slot + 1) + " / " + std::to_string(st_.padOrder.count);
    }
    drawPadGuide(vw, vh, accent, {{padGuideDirections(), movement}, {ok, idioma::tr("Soltar")}, {back, idioma::tr("Cancelar")}});
    return;
  }
  const bool canGoBack = st_.panel && !modal && (st_.desdePastilla || panelBack_.w > 0.0f || st_.pageFrom >= 0);
  hints.push_back({ok, idioma::tr(st_.panel && st_.padCarousel && !modal ? "Jugar" : "Elegir")});
  hints.push_back({back, idioma::tr(menuOpen || canGoBack ? "Atrás" : "Cerrar")});
  hints.push_back({padGuideDirections(), idioma::tr("Navegar")});
  if (st_.panel && st_.desplegado >= 0 && (size_t)st_.desplegado < st_.items.size() && !st_.items[(size_t)st_.desplegado].captions.empty())
    hints.push_back({std::string(idioma::tr("‹")) + " " + idioma::tr("›"), idioma::tr("Cambiar de grupo")});   /* (2.6.17) left and right */
  if (modal) {
    drawPadGuide(vw, vh, accent, hints);
    return;
  }
  if (!menuOpen && !st_.padPointer && padorder::candidate(st_, (Hit)st_.padHit, st_.padItem, st_.padSub))
    hints.push_back({ok, idioma::tr("Mantén para mover")});
  if (st_.padCarousel ? padcover::canOpen(st_) : st_.padHit == (int)HitPanelItem && padcover::available(st_, st_.padItem))
    hints.push_back({padGuideButton(pad::X), idioma::tr("Integraciones")});
  if (st_.panel && st_.padCarousel) {
    hints.push_back({padGuideButton(pad::Y), idioma::tr("Cuadrícula")});
    hints.push_back({"RS", idioma::tr("Girar")});
    hints.push_back({triggers, idioma::tr("Pestaña")});
  } else {
    if (st_.panel && st_.controllerMenu) {
      if (!menuOpen) hints.push_back({padGuideButton(pad::L3), idioma::tr(st_.padPointer ? "Navegar" : "Cursor")});
    } else hints.push_back({"LS", idioma::tr("Cursor")});
    if (st_.panel) {
      hints.push_back({"RS", idioma::tr("Desplazar")});
      if ((st_.effectsFromViewer || st_.videoEffects || st_.desktopPreview) && st_.pestana == 5 && vistaClase() >= 0)
        hints.push_back({triggers, idioma::tr("Vista previa")});
      const bool section = st_.pestana == 3 && !st_.settingsSection.empty() && !st_.reportPage;
      const bool localTabs = st_.pestana == 6 || (st_.pestana == 5 && !st_.neuralPassEditor);
      if (!menuOpen && (!st_.dashboardChild || localTabs)) hints.push_back({st_.pestana == 1 ? triggers : shoulders, idioma::tr(section ? "Sección" : "Pestaña")});
      if (st_.pestana == 1 && !gamesHalf_.on && st_.padCarouselOk) hints.push_back({padGuideButton(pad::Y), idioma::tr("Carrusel")});
    } else {
      hints.push_back({triggers, idioma::tr("Volumen")});
      hints.push_back({shoulders, idioma::tr(st_.fg.controllerMenu() ? "Generación de cuadros" : "Sección")});
      if (st_.engranaje) hints.push_back({padGuideButton(pad::Menu), idioma::tr("Ajustes")});
    }
  }
  hints.push_back({padGuideButton(pad::Guide), idioma::tr(st_.panel ? "Ocultar el hub" : "Lanzador")});
  drawPadGuide(vw, vh, accent, hints);
}
