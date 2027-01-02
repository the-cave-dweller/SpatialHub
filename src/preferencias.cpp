/* preferencias.cpp — see preferencias.h. */
#include "preferencias.h"
#include "cover_poster.h"
#include "store_sync.h"
#include "image_viewer.h"
#include "panel_cache.h"
#include "dashboard_art.h"
#include "desktop_home.h"
#include <unordered_map>
#include <string_view>
#include "steam_store.h"
#include "pad_symbols.h"
#include "console_login.h"
#include "hub_pages.h"
#include "plugin_panel.h"   /* (2.8.0) plugins' pages */
#include "video_profile.h"
#include "parallax_axes.h"
#include "priority_choice.h"

#include "monitor.h"

#include <stdexcept>
#include "idioma.h"

#include <algorithm>
#include <chrono>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <functional>
#include <atomic>
#include <map>
#include <set>
#include <system_error>
#include <thread>

#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <sys/xattr.h>
#include <unistd.h>

#include "bususuario.h"
#include "teclado.h"     /* (2.0) the controller's on-screen keyboard, KWin's input method */
#include "depth_memory.h"
#include "fg_memory.h"
#include "fg_menu.h"
#include "fg_video_edit.h"
#include "option_conflicts_state.h"   /* (3.0.6) options that break each other */
#include "cpu_placement.h"   /* (3.5.12) the game's CPU cores on a CPU with two L3 sizes */
#include "fg_pacing.h"
#include "fg_defaults.h"   /* (3.0.12) the frame generation by default */
#include "handover.h"
#include "aspect.h"      /* (v1.57) the shape on a 4:3 monitor */

extern char **environ;

#include "ajuste.h"
#include "atajos.h"
#include "wallpaper.h" /* (v1.96) the desktop's wallpaper */
#include "lockscreen.h"
#include "screensavers.h" /* (1.98) */
#include "service.h"   /* (v1.95) the service under any init system */
#include "informe.h"   /* (v1.18) the bug report for GitHub */
#include "report_capture.h"   /* (3.0.14) and its game capture */
#include "crash_report.h"     /* (3.0.56) and a game Smoke saw die */
#include "wheel_pulse.h"   /* (3.0.14) the controller wheel's pulse, its switch in Ajustes */
#include "versiones.h"   /* (v1.18) going back to an earlier version */
#include "entorno.h"     /* (2.0) where Full 3D mode can be done */
#include "pantallas.h"   /* (v1.18) the connected screens and which one does 3D */
#include "camera.h"      /* (3.0.22) the webcams, for «Detalle donde miras» */
#include "headshare.h"
#include "head_calibration.h"   /* (3.0.44) the head's calibration */
#include "camera_hang.h"        /* (3.0.56) the monitor camera that hung */
#include "panel.h"
#include "puerto3d.h"    /* (v1.18) the request to port a monitor's 3D */
#include "plataforma.h"  /* (v1.18) what is asked of the system, through its interface */
#include "shaderhub.h"    /* (v1.18) ShaderHub's performance mode */
#include "reescala.h"     /* (v1.18) the videos' upscaling */
#include "integraciones.h"
#include "close_and_apply.h"   /* (3.0.4) «Cerrar y aplicar» */
#include "fg_next_launch_state.h"   /* (3.2.18) a generator chosen with the game open, and what it holds off */
#include "settings_sections.h"   /* (3.0.30) Ajustes by sections */
#include "pinned_tabs.h"         /* (3.1) the tab row, chosen by each user */
#include "headshare.h"   /* (3.0.30) Cámara y seguimiento's card: the head as the tracker shares it */
#include "../capa/feature_guard.h"   /* (3.0.30) Smoke's section: its per-game memory */
#include "ownlist.h"   /* (v1.18, v1.86) what the user adds in Integraciones: parameters, commands and options */
#include "mako.h"
#include "attract.h"   /* (v1.72) the covers' colour */
#include "games_order.h"   /* (v1.74) */
#include "fx_modules.h"
#include "efectos.h"   /* (v1.18) the ReShade effects: General and each cover's icon */
#include "forge_presence.h"
#include "neural_forge_app.h"   /* (2.7.0) Neural Forge's app in the background: its setting */
#include "neural_forge_ctl.h"   /* (2.6.22) Efectos → Renderizado neuronal: Neural Forge's settings */
#include "neural_in_game.h"    /* (2.7.1) and what the running game has loaded of either */
#include "neural_model.h"       /* (2.6.22) and the model the user extracted */
#include "dlss_import.h"        /* (2.8.0) the user's nvngx_dlssnr.dll in Downloads */
#include "plugin_updates.h"     /* (3.0.2) plugin updates: Complementos, the picker and the notice in Ajustes */
#include "version_compare.h"
#include "plugin_actions.h"     /* (2.8.0) Ajustes › Complementos: the distribution, commands run apart */
#include "neural_models.h"      /* (2.7.5) the plugin's own models: the list, importing, downloading, removing */
#include "neural_plugin_ctl.h"  /* (2.6.31) SpatialHub's own neural rendering inside the game */
#include "neural_slots.h"
#include "neural_profiles.h"    /* (2.7.0) and the section's named profiles */
#include "neural_switch.h"      /* (2.7.3) which of the two acts in a game that runs with both, and the hand-over between them */
#include "neural_viewer_host.h" /* (2.7.5) the plugin's pass in the viewer: the desktop, videos and any game, with settings of their own */
#include "neural_fovea.h"       /* (2.7.9) «Detalle donde miras»: the plugin's foveation, steered by the head or the motion */
#include "neural_compare.h"     /* (2.7.11) «Comparar con»: two models or two looks on the preview's line */
#include "neural_offload.h"     /* (3.0) which card runs our neural rendering */
#include "vm_device_bridge.h"   /* (3.6.2) the pads in a Guesthouse Windows VM (vm-device-bridge): its row and its status */
#include "util.h"
#include "library_focus.h"
#include "compositor_card.h"   /* (2.6.20) the card KWin composites on */
#include "json_mini.h"
#include "panel_layout.h"
#include "pad_profiles.h"
#include "hdr_eyes.h"

#include "stores.h"   /* (1.98) Heroic, Lutris and Faugus in Juegos */
#include "accounts.h"   /* (1.98) and Epic, GOG and Amazon with the user's account */
#include <mutex>
#if defined(HAVE_PNG)
#include <png.h>
#endif

#if defined(HAVE_JPEG)
#include <jpeglib.h>
#elif defined(HAVE_OPENCV_IMAGES)   /* (3.6.28) only without libjpeg: the tracker's OpenCV is in its module (track_module.h) */
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>
#endif

namespace prefs {

/* (v1.48) the game whose depth mode the settings show and change: the one the panel was opened over or, under gamescope, the one
   writing its depth. Empty = none (what new games get) */
static std::string depthGameKey();
static std::string selectedLaunchOutput();
static handover::LaunchTarget gameLaunchTarget(const std::string &id, const std::string &connector);
namespace {

bool leeTexto(const std::string &ruta, std::string &sal) {
  FILE *f = std::fopen(ruta.c_str(), "re");
  if (!f) return false;
  char buf[8192];
  size_t n;
  sal.clear();
  while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) sal.append(buf, n);
  std::fclose(f);
  return true;
}

/* the value of `"key"   "value"` in a Steam file (VDF): the first time the key appears */
std::string valorVdf(const std::string &txt, const std::string &clave) {
  const std::string aguja = "\"" + clave + "\"";
  size_t p = txt.find(aguja);
  if (p == std::string::npos) return {};
  p = txt.find('"', p + aguja.size());
  if (p == std::string::npos) return {};
  std::string v;
  for (size_t i = p + 1; i < txt.size() && txt[i] != '"'; i++) {
    if (txt[i] == '\\' && i + 1 < txt.size()) i++;
    v += txt[i];
  }
  return v;
}

std::vector<std::string> todosVdf(const std::string &txt, const std::string &clave) {
  std::vector<std::string> sal;
  const std::string aguja = "\"" + clave + "\"";
  size_t p = 0;
  while ((p = txt.find(aguja, p)) != std::string::npos) {
    size_t q = txt.find('"', p + aguja.size());
    if (q == std::string::npos) break;
    std::string v;
    size_t i = q + 1;
    for (; i < txt.size() && txt[i] != '"'; i++) {
      if (txt[i] == '\\' && i + 1 < txt.size()) i++;
      v += txt[i];
    }
    sal.push_back(v);
    p = i;
  }
  return sal;
}

// A portrait cannot fill the featured landscape. Its thumbnail stays in the card.
std::string featuredFile(const std::string &root, const std::string &id) {
  const auto dir = std::filesystem::path(root)/"appcache"/"librarycache"/id;
  std::error_code ec;
  for (std::filesystem::recursive_directory_iterator it(dir,ec),end; !ec && it!=end; it.increment(ec)) {
    if (it.depth()>=2) it.disable_recursion_pending();
    if (it->path().filename()=="library_hero.jpg" && coverart::readable(it->path())) return it->path().string();
  }
  return {};
}
#if defined(HAVE_JPEG)
/* `whole`: as it is, and not at half or less */
bool readJpeg(const std::string &ruta, bool whole, std::vector<uint8_t> &src, int &sw, int &sh) {
  /* (v1.16) with libjpeg, without OpenCV: that way the light panel (spatialhub-panel) does not load OpenCV. It is already
     decompressed at half or less (Steam's measures 600 x 900: it comes out 300 x 450) and brought down to 280 x 420 with
     each block's average, like the earlier INTER_AREA */
  FILE *f = std::fopen(ruta.c_str(), "rbe");
  if (!f) return false;
  jpeg_decompress_struct cinfo{};
  jpeg_error_mgr jerr{};
  cinfo.err = jpeg_std_error(&jerr);
  jerr.error_exit = [](j_common_ptr c) { throw std::runtime_error(c->err->jpeg_message_table[c->err->msg_code]); };
  sw = sh = 0;
  try {
    jpeg_create_decompress(&cinfo);
    jpeg_stdio_src(&cinfo, f);
    jpeg_read_header(&cinfo, TRUE);
    /* those of four components (CMYK or YCCK, like Alice: Madness Returns's) are not converted to RGB by libjpeg: they are
       requested in CMYK and converted here (Adobe's keep the ink the other way round) */
    const bool cmyk = cinfo.jpeg_color_space == JCS_CMYK || cinfo.jpeg_color_space == JCS_YCCK;
    const bool adobe = cinfo.saw_Adobe_marker;
    cinfo.out_color_space = cmyk ? JCS_CMYK : JCS_RGB;
    cinfo.scale_num = 1;
    cinfo.scale_denom = 1;
    while (!whole && cinfo.scale_denom < 8 && (int)cinfo.image_width / (int)(cinfo.scale_denom * 2) >= 280 &&
           (int)cinfo.image_height / (int)(cinfo.scale_denom * 2) >= 420)
      cinfo.scale_denom *= 2;
    jpeg_calc_output_dimensions(&cinfo);
    if (uint64_t(cinfo.output_width)*cinfo.output_height > (32u<<20))
      throw std::runtime_error("Image exceeds the cover pixel limit");
    jpeg_start_decompress(&cinfo);
    sw = (int)cinfo.output_width, sh = (int)cinfo.output_height;
    src.resize((size_t)sw * sh * 3u);
    std::vector<uint8_t> fila4(cmyk ? (size_t)sw * 4u : 0u);
    while (cinfo.output_scanline < cinfo.output_height) {
      const size_t y = cinfo.output_scanline;
      JSAMPROW fila = cmyk ? fila4.data() : src.data() + y * sw * 3u;
      jpeg_read_scanlines(&cinfo, &fila, 1);
      if (cmyk)
        for (int x = 0; x < sw; x++) {
          const uint8_t *q = fila4.data() + (size_t)x * 4u;
          for (int c = 0; c < 3; c++) {
            const unsigned t = adobe ? q[c] : 255u - q[c], k = adobe ? q[3] : 255u - q[3];
            src[(y * sw + x) * 3u + c] = (uint8_t)((t * k + 127u) / 255u);
          }
        }
    }
    jpeg_finish_decompress(&cinfo);
  } catch (const std::exception &) {
    sw = sh = 0;
  }
  jpeg_destroy_decompress(&cinfo);
  std::fclose(f);
  return sw >= 16 && sh >= 16;
}
#endif
#if defined(HAVE_PNG)
/* (1.98) the other stores' covers and icons come as PNG too: RGBA, as it is */
bool readPng(const std::string &path, std::vector<uint8_t> &rgba, int &w, int &h) {
  png_image img{};
  img.version = PNG_IMAGE_VERSION;
  if (!png_image_begin_read_from_file(&img, path.c_str())) return false;
  img.format = PNG_FORMAT_RGBA;
  w = (int)img.width, h = (int)img.height;
  if (w < 16 || h < 16 || (size_t)w * (size_t)h > (size_t)(32u << 20)) {
    png_image_free(&img);
    return false;
  }
  rgba.resize(PNG_IMAGE_SIZE(img));
  if (!png_image_finish_read(&img, nullptr, rgba.data(), 0, nullptr)) {
    png_image_free(&img);
    return false;
  }
  return true;
}
#endif
/* (1.98) a cover to the list's 280 x 420 (2:3): what does not fit is cut from the middle (Steam's already come at 2:3, Heroic's and
   Lutris's at 3:4) and each block becomes its average, like the earlier INTER_AREA. `ch`: 3 (RGB) or 4 (RGBA) */
static std::shared_ptr<std::vector<uint8_t>> shrinkCover(const std::vector<uint8_t> &src, int sw, int ch,
                                                           int cx, int cy, int cw, int chh, int dw, int dh) {
  auto px = std::make_shared<std::vector<uint8_t>>((size_t)dw * dh * 4u);
  for (int y = 0; y < dh; y++) {
    const int y0 = cy + y * chh / dh, y1 = std::max(y0 + 1, cy + (y + 1) * chh / dh);
    for (int x = 0; x < dw; x++) {
      const int x0 = cx + x * cw / dw, x1 = std::max(x0 + 1, cx + (x + 1) * cw / dw);
      unsigned sum[3] = {0, 0, 0}, n = 0;
      for (int yy = y0; yy < y1; yy++)
        for (int xx = x0; xx < x1; xx++, n++)
          for (int c = 0; c < 3; c++) sum[c] += src[((size_t)yy * sw + xx) * (size_t)ch + c];
      uint8_t *d = px->data() + ((size_t)y * dw + x) * 4u;
      for (int c = 0; c < 3; c++) d[c] = (uint8_t)((sum[c] + n / 2) / n);
      d[3] = 255;
    }
  }
  return px;
}
std::shared_ptr<std::vector<uint8_t>> fitCover(const std::vector<uint8_t> &src, int sw, int sh, int ch, Juego &game) {
  const int dw = 280, dh = 420;
  int cx = 0, cy = 0, cw = sw, chh = sh;
  if ((long long)sw * dh > (long long)sh * dw) cw = (int)((long long)sh * dw / dh), cx = (sw - cw) / 2;
  else chh = (int)((long long)sw * dh / dw), cy = (sh - chh) / 2;
  // Retain the original aspect for the desktop without changing legacy
  // thumbnails, the controller carousel or the image used for colour sampling.
  if (cw != sw || chh != sh) {
    const float scale = std::min(280.f/sw,420.f/sh);
    game.originalW = std::max(1,int(std::round(sw*scale)));
    game.originalH = std::max(1,int(std::round(sh*scale)));
    game.originalAspect = shrinkCover(src,sw,ch,0,0,sw,sh,game.originalW,game.originalH);
  }
  return shrinkCover(src,sw,ch,cx,cy,std::max(1,cw),std::max(1,chh),dw,dh);
}

/* (1.98) an image file read whole, whichever of the two it is (by its first bytes: Heroic's cache has no extension); RGBA */
bool readImage(const std::string &path, std::vector<uint8_t> &rgba, int &w, int &h, bool whole) {
  unsigned char head[8] = {0};
  if (FILE *f = std::fopen(path.c_str(), "rbe")) {
    const size_t n = std::fread(head, 1, sizeof head, f);
    std::fclose(f);
    if (n < 4) return false;
  } else {
    return false;
  }
#if defined(HAVE_JPEG)
  if (head[0] == 0xFF && head[1] == 0xD8) {
    std::vector<uint8_t> rgb;
    if (!readJpeg(path, whole, rgb, w, h)) return false;
    rgba.resize((size_t)w * h * 4u);
    for (size_t k = 0; k < (size_t)w * h; k++)
      rgba[4 * k] = rgb[3 * k], rgba[4 * k + 1] = rgb[3 * k + 1], rgba[4 * k + 2] = rgb[3 * k + 2], rgba[4 * k + 3] = 255;
    return true;
  }
#endif
#if defined(HAVE_PNG)
  if (head[0] == 0x89 && head[1] == 'P' && head[2] == 'N' && head[3] == 'G') return readPng(path, rgba, w, h);
#endif
#if defined(HAVE_OPENCV_IMAGES) && !defined(HAVE_JPEG)
  try {
    const cv::Mat image = cv::imread(path,cv::IMREAD_COLOR);
    if (image.empty() || image.cols<16 || image.rows<16 || image.total()>(32u<<20)) return false;
    cv::Mat converted;
    cv::cvtColor(image,converted,cv::COLOR_BGR2RGBA);
    w=image.cols; h=image.rows;
    rgba.assign(converted.datastart,converted.dataend);
    return true;
  } catch (const cv::Exception &) { return false; }
#endif
  (void)whole, (void)w, (void)h, (void)rgba;
  return false;
}
// Keep just the last featured landscape, at its original quality. The card can
// be rebuilt a second time when its portrait finishes loading.
bool featuredImage(const std::string &file,std::vector<uint8_t> &pixels,int &w,int &h) {
  constexpr size_t maxBytes=16u<<20;
  const auto version=panelcache::stamp(file);
  const auto slot=panelcache::slot("featured.rgba");
  std::string data;
  if (!version.empty() && panelcache::read(slot,maxBytes+512,data)) {
    const auto end=data.find('\n');
    if (end<512) {
      std::istringstream header(data.substr(0,end));
      std::string key;
      if ((header>>key>>w>>h) && key==version && w>1 && h>1 && w<=16384 && h<=16384 &&
          data.size()-end-1==size_t(w)*h*4) {
        pixels.assign(data.begin()+end+1,data.end());
        if (panelcache::tracing()) std::fprintf(stderr,"[cache] featured landscape reused\n");
        return true;
      }
    }
  }
  if (!readImage(file,pixels,w,h,true)) return false;
  if (!slot.empty() && !version.empty() && pixels.size()<=maxBytes && version==panelcache::stamp(file)) {
    data=version+" "+std::to_string(w)+" "+std::to_string(h)+"\n";
    data.append(reinterpret_cast<const char*>(pixels.data()),pixels.size());
    panelcache::save(slot,data);
  }
  return true;
}

// Only thumbnail workers use the disk cache. Full-size previews still load on demand.
// Standard portraits retain their existing cache keys. The other candidates
// can contain a small icon, whose derived poster depends on the game title.
std::string posterRecipe(const std::string &path,const Juego &game) {
  if (path.find("/library_600x900.")!=path.npos || path.find("/library_capsule.")!=path.npos) return {};
  return "poster2-"+std::to_string(panelcache::tag(game.id+"|"+game.nombre));
}
struct CachedCover {
  Juego &game;
  panelcache::Artwork artwork;
  bool hit = false;
  CachedCover(const std::string &path,Juego &j,int width=280,int height=420)
      : game(j), artwork(path,width,height,posterRecipe(path,j)) {
    if (panelcache::active && (hit=artwork.get(j))) {
      ++panelcache::active->reused;
      if (width==280) attract::coverGlow(j.cara->data(),width,height,j.glow);
    }
  }
  ~CachedCover() {
    if (panelcache::active && !hit && game.cara) {
      ++panelcache::active->decoded;
      if (artwork.put(game)) ++panelcache::active->saved;
    }
  }
};
/* (1.98) the cover of another store's game, from its file */
void loadCoverFile(const std::string &path, Juego &j, bool steam = false) {
  if (path.empty()) return;
  CachedCover cache(path,j);
  if (cache.hit) return;
  std::vector<uint8_t> rgba;
  int w = 0, h = 0;
  if (!readImage(path, rgba, w, h, false)) return;
  coverart::prepare(rgba,w,h,j.nombre,steam);
  auto px = fitCover(rgba, w, h, 4, j);
  j.cara = px;
  j.caraW = 280, j.caraH = 420;
  attract::coverGlow(px->data(), 280, 420, j.glow);
}
// Called only after every local image candidate failed. A newly available
// real cover therefore wins even if the title poster is still cached.
void titlePoster(Juego &game) {
  if (game.cara || game.id.empty() || game.nombre.empty() || !game.installed) return;
  CachedCover cache("",game);
  if (cache.hit) return;
  auto pixels=std::make_shared<std::vector<uint8_t>>();
  coverart::poster(*pixels,game.caraW,game.caraH,game.nombre);
  game.cara=pixels;
  attract::coverGlow(pixels->data(),game.caraW,game.caraH,game.glow);
}
/* (1.98) the other stores' covers by id, for coverWhole (which may go on another thread) */
std::mutex g_coverPathsMutex;
std::map<std::string, std::string> g_coverPaths;
// Use the same fallback order for grid thumbnails and full-size previews.
// Read the game's own installation folder only when the client has no usable image.
template<class Load>
bool steamPicture(const std::string &root, const std::string &id, Load load, bool installed = true) {
  if (root.empty() || !coverart::appId(id)) return false;
  if (coverart::steam(root,id,integ::rutaLocalconfig(),load)) return true;
  if (const auto *home=std::getenv("HOME")) {
    std::error_code ec;
    for (const auto *rel : {"/.local/share/Steam", "/.steam/steam", "/.var/app/com.valvesoftware.Steam/.local/share/Steam"}) {
      const auto other=std::string(home)+rel;
      if (other==root || !fileExists(other+"/steamapps/libraryfolders.vdf") ||
          std::filesystem::equivalent(root,other,ec)) continue;
      if (coverart::steam(other,id,{},load)) return true;
    }
  }
  if (!installed) return false;
  std::string vdf;
  leeTexto(root+"/steamapps/libraryfolders.vdf",vdf);
  auto folders=todosVdf(vdf,"path");
  if (std::find(folders.begin(),folders.end(),root)==folders.end()) folders.push_back(root);
  for (const auto &library:folders) {
    const auto apps=std::filesystem::path(library)/"steamapps";
    const auto file=apps/("appmanifest_"+id+".acf");
    std::string text;
    if (coverart::readable(file) && leeTexto(file.string(),text) && valorVdf(text,"appid")==id &&
        coverart::installIcon(apps,valorVdf(text,"installdir"),load)) return true;
  }
  return false;
}
void cargaCaratula(const std::string &root, Juego &game) {
  if (game.cara) return;
  steamPicture(root,game.id,[&](const std::string &path) {
    loadCoverFile(path,game,true);
    return bool(game.cara);
  });
  titlePoster(game);
}

/* (v1.16, from Noa3's PR #2) whether a game goes into 3D: what it has noted (the last one, as the service reads it) or,
   with nothing, what `modo` says (with `modo = flat` it stays in 2D). Juegos' switch and launching it say the same */
bool juegoEn3D(const Valores &v, const std::string &id) {
  const std::string app = "steam_app_" + id;
  for (auto it = v.recordadas.rbegin(); it != v.recordadas.rend(); ++it)
    if (it->first == app) return it->second != "flat";
  return v.modo != "flat";
}

bool esHerramienta(const std::string &nombre) {
  static const char *kPrefijos[] = {"Proton ", "Steam Linux Runtime", "Steamworks Common", "Steam Controller"};
  for (const char *p : kPrefijos)
    if (nombre.rfind(p, 0) == 0) return true;
  return nombre == "Proton" || nombre.empty();
}

bool si(const std::string &v, bool porDefecto) {
  const std::string s = strLower(v);
  if (s.empty()) return porDefecto;
  return !(s == "no" || s == "0" || s == "off" || s == "apagado" || s == "quitado" || s == "false");
}

double numero(const std::string &v, double porDefecto) {
  if (v.empty()) return porDefecto;
  std::string s = v;
  for (char &c : s)
    if (c == ',') c = '.';
  char *fin = nullptr;
  const double d = std::strtod(s.c_str(), &fin);
  return fin == s.c_str() ? porDefecto : d;
}

std::string conComa(double v, int decimales) {
  char buf[48];
  std::snprintf(buf, sizeof buf, "%.*f", decimales, v);
  std::string s = buf;
  for (char &c : s)
    if (c == '.') c = ',';
  return s;
}

namespace {
/* to show (not for serve.conf, which always goes with a comma): with the language's comma or point */
std::string conDecimal(double v, int decimales) {
  std::string s = conComa(v, decimales);
  for (char &c : s)
    if (c == ',') c = idioma::decimal();
  return s;
}
/* (v1.16, from Noa3's PR #1) each slider: from its fraction to the value that is saved, rounded the same on releasing as on
   showing it while dragging (the number on the right follows the knob and says what is going to be saved) */
float fr01(float f) { return std::max(0.0f, std::min(1.0f, f)); }
double relieveDe(float f) { return std::round((0.5 + fr01(f) * 1.5) / 0.05) * 0.05; }
double fantasmaDe(float f) { return std::round(fr01(f) * 0.10 / 0.002) * 0.002; }
double mezclaDe(float f) { return std::round((0.10 + fr01(f) * 0.90) / 0.05) * 0.05; }
int topeCapaDe(float f) {
  int n = (int)std::lround(fr01(f) * 48.0f) * 5;
  return n > 0 && n < 10 ? 10 : n;
}
int anticipacionDe(float f) { return (int)std::lround(fr01(f) * desk3d::kHeadLeadMax); }
std::string textoRelieve(float f) { return conDecimal(relieveDe(f), 2); }
/* Where a slider of the depth comparison was dragged to, in %. It rules for a moment, until the viewer or the service
   publishes it back: after that the row follows them again, so a line dragged on the screen moves its slider too */
struct DraggedPercent {
  int value = -1;
  std::chrono::steady_clock::time_point at{};
  void set(int percent) { value = percent, at = std::chrono::steady_clock::now(); }
  int recent() const {
    return value >= 0 && std::chrono::steady_clock::now() - at < std::chrono::milliseconds(2500) ? value : -1;
  }
};
DraggedPercent g_verMezcla, g_depthBlend;
int percentOf(float f) { return static_cast<int>(std::lround(fr01(f) * 100.0f)); }
std::string percentText(float f) { return std::to_string(percentOf(f)) + " %"; }
std::string textoFantasma(float f) { return conDecimal(fantasmaDe(f) * 100.0, 1) + " %"; }
std::string textoFull3d(float f) { return std::to_string((int)std::lround(f * (float)desk3d::kMost)) + " %"; }   /* (2.0) */
std::string textoMezcla(float f) { return std::to_string((int)std::lround(mezclaDe(f) * 100.0)) + " %"; }
std::string textoTopeCapa(float f) {
  const int n = topeCapaDe(f);
  return n > 0 ? std::to_string(n) + " fps" : std::string(idioma::tr("sin tope"));
}
std::string textoAnticipacion(float f) { return std::to_string(anticipacionDe(f)) + " ms"; }
}  // namespace

const char *nombreModo(const std::string &m) {
  if (m == "conv") return idioma::tr("vídeo normal");
  if (m == "sbs" || m == "suave") return idioma::tr("vídeo dividido");
  if (m == "tb") return idioma::tr("arriba y abajo");
  if (m == "flat") return idioma::tr("sin 3D");
  return m.c_str();
}

/* tell the open viewer (if there is one): a loose order through the settings channel */
void avisarVisor(const std::map<std::string, double> &numeros, const std::map<std::string, std::string> &palabras) {
  std::string e;
  ajuste::escribir(numeros, std::string(), palabras, &e);
}

/* (v1.14) what has to be put in a Steam game's launch options for DLSS's depth */
const char *const kParametroSteam = "ODYSSEYVK=1 %command%";

/* (v1.14) a text to the desktop's clipboard. On Wayland a window's clipboard goes away with it (and the panel closes when
   clicking outside), so on KDE it is given to Klipper, Plasma's clipboard, over the session bus (org.kde.klipper /klipper
   setClipboardContents): Klipper keeps it. Without Klipper (another desktop), wl-copy if installed (it stays in the
   background serving it). */
bool copiarAlPortapapeles(const std::string &texto, std::string *err) {
#ifdef HAVE_SDBUS
  sd_bus *bus = nullptr;
  if (abrirBusUsuario(&bus) >= 0) {
    sd_bus_error e = SD_BUS_ERROR_NULL;
    const int r = sd_bus_call_method(bus, "org.kde.klipper", "/klipper", "org.kde.klipper.klipper", "setClipboardContents",
                                     &e, nullptr, "s", texto.c_str());
    sd_bus_error_free(&e);
    sd_bus_flush_close_unref(bus);
    if (r >= 0) return true;
  }
#endif
  pid_t pid = 0;
  const char *argv[] = {"wl-copy", "--", texto.c_str(), nullptr};
  if (posix_spawnp(&pid, "wl-copy", nullptr, nullptr, (char *const *)argv, environ) == 0) {
    int st = 0;
    if (waitpid(pid, &st, 0) == pid && WIFEXITED(st) && WEXITSTATUS(st) == 0) return true;
  }
  if (err) *err = idioma::tr("no hay portapapeles de KDE ni wl-copy");
  return false;
}

/* (v1.15) what is in the clipboard (Ctrl+V in a text field): from Klipper or, without it, from wl-paste */
bool leerPortapapeles(std::string &texto) {
  texto.clear();
#ifdef HAVE_SDBUS
  sd_bus *bus = nullptr;
  if (abrirBusUsuario(&bus) >= 0) {
    sd_bus_error e = SD_BUS_ERROR_NULL;
    sd_bus_message *m = nullptr;
    const int r = sd_bus_call_method(bus, "org.kde.klipper", "/klipper", "org.kde.klipper.klipper", "getClipboardContents",
                                     &e, &m, "");
    const char *t = nullptr;
    const bool ok = r >= 0 && sd_bus_message_read(m, "s", &t) >= 0 && t;
    if (ok) texto = t;
    sd_bus_message_unref(m);
    sd_bus_error_free(&e);
    sd_bus_flush_close_unref(bus);
    if (ok) return true;
  }
#endif
  FILE *p = ::popen("wl-paste -n 2>/dev/null", "r");
  if (!p) return false;
  char buf[4096];
  size_t n;
  while ((n = std::fread(buf, 1, sizeof buf, p)) > 0 && texto.size() < 65536) texto.append(buf, n);
  return ::pclose(p) == 0;
}

}  // namespace

bool excludedFrom3D(const Valores &values, const std::string &app) {
  if (imageviewer::matches(app)) return true;
  const auto it = std::find_if(values.recordadas.rbegin(), values.recordadas.rend(),
                               [&](const auto &rule) { return rule.first == app; });
  return it != values.recordadas.rend() && it->second == "flat";
}

bool toggleDesktop3D(const std::string &app, std::string *notice) {
  if (imageviewer::matches(app)) {
    if (notice) *notice = idioma::trf("{} se queda en 2D", {app});
    return false;
  }
  if (app.empty() || app.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789._-") != std::string::npos) return false;
  const bool restore = excludedFrom3D(leer(), app);
  std::string err;
  if (!ajuste::fijarAutoEnServeConf(app, restore ? "" : "flat", &err)) {
    if (notice) *notice = idioma::trf("no se pudo guardar: {}", {err});
    return false;
  }
  if (notice) *notice = idioma::trf(restore ? "{} vuelve al modo 3D habitual" : "{} se queda en 2D", {app});
  return true;
}

bool readWallpaperImage(const std::string &path, std::vector<uint8_t> &rgba, int &w, int &h) {
  return readImage(path, rgba, w, h, false);
}

bool coverWhole(const std::string &id, std::vector<uint8_t> &rgba, int &w, int &h, const std::string &name) {
  const auto fallback=[&] {
    if (id.empty() || name.empty()) return false;
    rgba.clear();
    w=h=0;
    coverart::poster(rgba,w,h,name);
    return true;
  };
  if (stores::isOther(id)) {   /* (1.98) another store's, from the file allGames found */
    std::string path;
    {
      std::lock_guard<std::mutex> lock(g_coverPathsMutex);
      if (const auto it = g_coverPaths.find(id); it != g_coverPaths.end()) path = it->second;
    }
    if (path.empty() || !readImage(path,rgba,w,h,true)) return fallback();
    coverart::prepare(rgba,w,h,name,false);
    return true;
  }
  const auto root=integ::raizSteam();
  return steamPicture(root,id,[&](const std::string &file) {
    if (!readImage(file,rgba,w,h,true)) return false;
    coverart::prepare(rgba,w,h,name,true);
    return true;
  }) || fallback();
}

static bool g_seeHidden = false;   /* (v1.74) Juegos shows the hidden ones */
static int g_storeView = -1;       /* (1.98) Juegos shows only that store's games (stores::kSteam...); -1 = all of them, mixed */
// Account management must never replace the library when a filter changes.
static int g_accountPage = -1;
void accountView(int store) {
  g_accountPage = store >= stores::kEpic && store <= stores::kAmazon ? store : int(stores::kCount);
}

static int heroicSource(const Juego &j) {
  if (j.store == stores::kHeroic) {
    if (j.id.rfind("heroic:legendary:",0)==0) return stores::kEpic;
    if (j.id.rfind("heroic:gog:",0)==0) return stores::kGog;
    if (j.id.rfind("heroic:nile:",0)==0) return stores::kAmazon;
  }
  return -1;
}

bool inStore(const Juego &game, int store) {
  return store < 0 || store == game.store || store == heroicSource(game);
}

static std::array<int, stores::kCount> installedCounts(const std::vector<Juego> &games) {
  std::array<int, stores::kCount> counts{};
  for (const auto &j : games) {
    if (!j.installed || j.store < 0 || j.store >= stores::kCount) continue;
    ++counts[j.store];
    // A Heroic game is visible by launcher or original store, once in All.
    if (int source = heroicSource(j); source >= 0) ++counts[source];
  }
  return counts;
}
static bool g_seeNotInstalled = true;   /* (1.98) Juegos' «No instalados» section, unfolded */
static std::string g_librarySearch;
static std::string g_gameSearch;        /* (1.98) what is looked for among them */

/* (1.98) a store's icon for Juegos, 48 x 48 RGBA from its PNG in the icon theme, read once (empty: its initial is drawn) */
static Hud::State::Store storeFor(int t) {
  static std::map<int, Hud::State::Store> made;
  if (const auto it = made.find(t); it != made.end()) return it->second;
  Hud::State::Store s;
  s.id = t, s.name = stores::info(t).name;
  std::vector<uint8_t> src;
  int w = 0, h = 0;
  const std::string file = stores::iconFile(t);
  if (!file.empty() && readImage(file, src, w, h, true)) {
    const int d = 48;
    auto px = std::make_shared<std::vector<uint8_t>>((size_t)d * d * 4u);
    for (int y = 0; y < d; y++)
      for (int x = 0; x < d; x++) {
        /* each block's average, weighed by its alpha (the transparent pixels do not darken the edge) */
        const int x0 = x * w / d, x1 = std::max(x0 + 1, (x + 1) * w / d), y0 = y * h / d, y1 = std::max(y0 + 1, (y + 1) * h / d);
        double sum[3] = {0, 0, 0}, alpha = 0;
        int n = 0;
        for (int yy = y0; yy < y1; yy++)
          for (int xx = x0; xx < x1; xx++, n++) {
            const uint8_t *q = src.data() + ((size_t)yy * w + xx) * 4u;
            for (int c = 0; c < 3; c++) sum[c] += q[c] * (double)q[3];
            alpha += q[3];
          }
        uint8_t *o = px->data() + ((size_t)y * d + x) * 4u;
        for (int c = 0; c < 3; c++) o[c] = alpha > 0 ? (uint8_t)std::lround(sum[c] / alpha) : 0;
        o[3] = (uint8_t)std::lround(alpha / std::max(1, n));
      }
    s.icon = px, s.iconW = d, s.iconH = d;
  }
  made[t] = s;
  return s;
}

// Decode a private copy. The panel publishes a batch only for its original catalogue.
void loadPanelCover(Juego &game) {
  if (game.store == stores::kSteam) {
    if (const char *home = std::getenv("HOME")) {
      for (const char *rel : {"/.local/share/Steam", "/.steam/steam", "/.var/app/com.valvesoftware.Steam/.local/share/Steam"}) {
        const auto root = std::string(home) + rel;
        if (!fileExists(root + "/steamapps/libraryfolders.vdf")) continue;
        cargaCaratula(root, game);
        break;
      }
    }
  } else {
    std::string path;
    {
      std::lock_guard<std::mutex> lock(g_coverPathsMutex);
      if (const auto it = g_coverPaths.find(game.id); it != g_coverPaths.end()) path = it->second;
    }
    if (!path.empty()) loadCoverFile(path, game);
    titlePoster(game);
  }
}

std::vector<Juego> juegosSteam(bool conCaratulas, const std::atomic<bool> *cancelled) {
  std::vector<Juego> sal;
  const char *home = std::getenv("HOME");
  if (!home) return sal;
  std::vector<std::string> raices;
  for (const char *rel : {"/.local/share/Steam", "/.steam/steam", "/.var/app/com.valvesoftware.Steam/.local/share/Steam"}) {
    const std::string base = std::string(home) + rel;
    std::string vdf;
    if (!leeTexto(base + "/steamapps/libraryfolders.vdf", vdf)) continue;
    raices.push_back(base);
    for (const std::string &p : todosVdf(vdf, "path")) raices.push_back(p);
  }
  panelcache::Index index;
  std::vector<std::string> vistas, ids;
  for (const std::string &r : raices) {
    std::error_code ec;
    if (cancelled && *cancelled) return {};
    const std::filesystem::path real = std::filesystem::weakly_canonical(r, ec);
    const std::string clave = ec ? r : real.string();
    if (std::find(vistas.begin(), vistas.end(), clave) != vistas.end()) continue;
    vistas.push_back(clave);
    // A removable library may disappear during the scan. Keep the remaining libraries.
    for (std::filesystem::directory_iterator it(clave + "/steamapps", ec), end; !ec && it != end; it.increment(ec)) {
      if (cancelled && *cancelled) return {};
      const auto &e = *it;
      const std::string n = e.path().filename().string();
      if (n.rfind("appmanifest_", 0) != 0 || n.size() < 17 || n.substr(n.size() - 4) != ".acf") continue;
      Juego j;
      panelcache::Title title;
      if (!index.get(e.path().string(),title,[&](panelcache::Title &t) {
        std::string txt;
        if (!leeTexto(e.path().string(),txt)) return false;
        t.id = valorVdf(txt,"appid");
        t.name = valorVdf(txt,"name");
        t.last = std::atoll(valorVdf(txt,"LastPlayed").c_str());
        t.flags = std::atoi(valorVdf(txt,"StateFlags").c_str());
        return !t.id.empty() && !t.name.empty();
      },j.manifestRevision)) continue;
      if (title.id.find_first_not_of("0123456789") != std::string::npos ||
          title.id.empty() || esHerramienta(title.name) || !(title.flags & 4)) continue;
      j.id=std::move(title.id);
      j.nombre=std::move(title.name);
      j.ultimaVez=title.last;
      if (std::find(ids.begin(), ids.end(), j.id) != ids.end()) continue;
      ids.push_back(j.id);
      if (conCaratulas) cargaCaratula(raices.front(), j);
      sal.push_back(j);
    }
  }
  if (!cancelled || !*cancelled) index.finish();
  std::sort(sal.begin(), sal.end(), [](const Juego &a, const Juego &b) {
    if (a.ultimaVez != b.ultimaVez) return a.ultimaVez > b.ultimaVez;
    return a.nombre < b.nombre;
  });
  return sal;
}

std::shared_ptr<const std::vector<Juego>> steamHistory(std::set<std::string> installed) {
  auto results = std::make_shared<std::vector<Juego>>();
  const auto root = integ::raizSteam();
  panelcache::BatchScope cache;
  size_t thumbnails = 0;
  auto append = [&](Juego game, const std::string &path) {
    game.installed = false;
    // Keep the history cache local and bounded regardless of account size.
    auto decode=[&](const std::string &candidate) {
      CachedCover thumbnail(candidate,game,144,216);
      if (thumbnail.hit) return true;
      std::vector<uint8_t> rgba;
      int w=0,h=0;
      if (!readImage(candidate,rgba,w,h,false) || w<=0 || h<=0) return false;
      coverart::prepare(rgba,w,h,game.nombre,game.store==stores::kSteam);
      game.caraW=144;
      game.caraH=216;
      game.cara=shrinkCover(rgba,w,4,0,0,w,h,game.caraW,game.caraH);
      return true;
    };
    if (thumbnails<384 && (game.store==stores::kSteam ? steamPicture(root,game.id,decode,false) :
                           !path.empty() && decode(path))) ++thumbnails;
    results->push_back(std::move(game));
  };
  if (!root.empty()) for (const auto &[id,name] : integ::steamPlayHistory()) {
    if (esHerramienta(name) || !installed.insert(id).second) continue;
    Juego game;
    game.id = id;
    game.nombre = name;
    append(std::move(game), {});
  }
  for (const auto &o : stores::availableGames()) {
    if (!installed.insert(o.id).second) continue;
    Juego game;
    game.id = o.id;
    game.store = o.store;
    game.nombre = o.name;
    game.detail = o.detail;
    game.ultimaVez = o.lastPlayed;
    if (const int t = heroicSource(game); t >= 0) {
      const auto key = std::string(accounts::key(t-stores::kEpic)) + ":" + o.id.substr(o.id.find(':',7)+1);
      if (installed.count(key)) continue; // Prefer the native account installation action.
    }
    append(std::move(game), o.cover);
  }
  return results;
}

std::vector<Juego> allGames(bool withCovers) {
  return includeOtherStores(juegosSteam(withCovers), withCovers);
}

// Launchers without a last-played field can still participate in Recents.
// Only remember successful local launches, never an install or a store visit.
static std::string recentPath(const std::string &id) {
  return panelcache::slot(std::to_string(panelcache::tag(id)) + ".played");
}

std::vector<Juego> includeOtherStores(std::vector<Juego> all, bool withCovers) {
  std::map<std::string, std::string> paths;
  const std::vector<stores::Game> others = stores::games();
  std::set<std::string> heroic;
  for (const auto &g : others)
    if (g.store == stores::kHeroic) heroic.insert(g.id);
  // Prefer the installed launcher when the native account lists the same game.
  auto inHeroic = [&](const stores::Game &g) {
    const int a = accounts::ofId(g.id);
    if (a < 0) return false;
    static const char *kRunner[accounts::kCount] = {"legendary", "gog", "nile"};
    const std::string twin = std::string("heroic:") + kRunner[a] + ":" + g.id.substr(std::strlen(accounts::key(a)) + 1);
    return heroic.count(twin) != 0;
  };
  for (const stores::Game &g : others) {
    if (inHeroic(g)) continue;
    Juego j;
    j.id = g.id, j.nombre = g.name, j.ultimaVez = g.lastPlayed, j.store = g.store, j.detail = g.detail, j.installed = g.installed;
    if (j.installed) {
      std::string when;
      if (panelcache::read(recentPath(j.id), 32, when))
        j.ultimaVez = std::max(j.ultimaVez, std::atoll(when.c_str()));
    }
    if (withCovers) { loadCoverFile(g.cover, j); titlePoster(j); }
    if (!g.cover.empty()) paths[g.id] = g.cover;
    all.push_back(std::move(j));
  }
  {
    std::lock_guard<std::mutex> lock(g_coverPathsMutex);
    g_coverPaths = std::move(paths);
  }
  /* mixed: one list, not one per store (Rodolfo: «la vista general no debe tener tiendas separadas (…) los juegos») */
  std::stable_sort(all.begin(), all.end(), [](const Juego &a, const Juego &b) {
    if (a.ultimaVez != b.ultimaVez) return a.ultimaVez > b.ultimaVez;
    return a.nombre < b.nombre;
  });
  return all;
}

bool lanzarJuego(const std::string &id, std::string *err, const std::string &connector) {
  const bool external = stores::isOther(id);
  if (!external && !handover::isNumber(id)) {
    if (err) *err = idioma::tr("ese no es un juego de Steam");
    return false;
  }
  /* (v1.25) which screen what is launched from the panel goes to: the one chosen at the top (`pantalla_hub`). It is noted,
     with the game, in ~/.local/state/odysseyvk/lanzado-en, and the service sends its window there when it appears
     (main.cpp, serve) */
  {
    const auto target = gameLaunchTarget(id, connector);
    if (!target) ::unlink(handover::launchPath().c_str());
    else if (!handover::noteLaunch(target)) std::fprintf(stderr, "[launch] Could not record the selected output %s\n", target.output.c_str());
  }
  if (external) {
    if (stores::launch(id, err)) {
      panelcache::save(recentPath(id), std::to_string(::time(nullptr)));
      return true;
    }
    if (err && err->empty()) *err = idioma::tr("no se pudo arrancar");
    return false;
  }
  const std::string url = "steam://rungameid/" + id;
  const pid_t pid = ::fork();
  if (pid < 0) {
    if (err) *err = std::string("no se pudo arrancar: ") + std::strerror(errno);
    return false;
  }
  if (pid == 0) {
    /* fully loose: its own session and without our descriptors, so that it stays alive when the panel closes */
    ::setsid();
    if (::fork() != 0) ::_exit(0);
    const int nulo = ::open("/dev/null", O_RDWR);
    if (nulo >= 0) {
      ::dup2(nulo, 0);
      ::dup2(nulo, 1);
      ::dup2(nulo, 2);
    }
    ::execlp("steam", "steam", url.c_str(), (char *)nullptr);
    ::execlp("xdg-open", "xdg-open", url.c_str(), (char *)nullptr);
    ::_exit(127);
  }
  int st = 0;
  ::waitpid(pid, &st, 0);
  return true;
}

Valores leer() {
  Valores v;
  const std::map<std::string, std::string> c = ajuste::leerServeConf();
  auto de = [&](const char *k) {
    const auto it = c.find(k);
    return it == c.end() ? std::string() : it->second;
  };
  const std::string modo = strLower(de("modo"));
  /* (v1.16, PR #2) `flat` is respected: what is not noted stays in 2D (it used to be read as `ask`) */
  v.modo = (modo == "conv" || modo == "sbs" || modo == "flat") ? modo : (modo == "suave" ? "sbs" : "ask");
  {
    const std::string ds = strLower(de("dividido_suavizado"));
    v.suavizar = (ds == "auto" || ds == "automatico") ? 2 : (si(ds, true) ? 1 : 0);
  }
  v.rastreo = si(de("rastreo"), false);
  v.atajos = si(de("atajos_globales"), true);
  v.fantasma = std::max(0.0, std::min(0.10, numero(de("crosstalk_base"), 0.0128535)));
  v.mezclaVistas = std::max(0.10, std::min(1.0, 1.0 / std::max(1.0, numero(de("filtro"), 10.0))));
  v.relieve = std::max(0.5, std::min(2.0, numero(de("relieve"), 1.0)));
  v.modelo = de("modelo");
  v.nuestra = de("nuestra");
  v.modeloVideo = de("modelo_video");
  v.avisarActualizaciones = si(de("actualizaciones"), true);
  v.actualizarAuto = si(de("actualizar_auto"), false);
  v.enBarraTareas = si(de("barra_tareas"), true);
  v.fondos = si(de("fondos"), true);   /* (2.2) on unless turned off: Rodolfo, «que los fondos de pantalla esten activos por default» */
  v.animaciones = si(de("animaciones"), true);
  v.startupMode = consolestart::parse(de("startup_mode"));
  v.gameIntro = si(de("game_intro"), true);
  v.mando = si(de("mando"), true);
  v.mandoDerecha = de("mando_confirmar") == "derecha";
  v.guiaASteam = si(de("guia_a_steam"), false);
  v.mandoRaton = si(de("mando_raton"), true);
  {
    const std::string t = de("teclado_mando");
    v.tecladoMando = t.empty() ? -1 : si(t, true) ? 1 : 0;
  }
  v.tecladoCampo = de("teclado_lugar") == "campo";
  v.mandoColumna = si(de("mando_columna"), true);
  auto appids = [&](const char *key, std::vector<std::string> &to) {   /* (v1.74) */
    std::istringstream ids(de(key));
    for (std::string one; ids >> one;)
      if (one != "no") to.push_back(one);
  };
  appids("juegos_ocultos", v.juegosOcultos);
  appids("juegos_favoritos", v.juegosFavoritos);
  v.correrBorde = si(de("correr_borde"), true);
  v.caratulasCamara = si(de("caratulas_camara"), false);
  {   /* (v1.72) */
    const std::string cr = strLower(de("caratulas_reposo"));
    v.caratulasReposo = cr.empty() ? 8 : cr == "no" ? 0 : attract::clampWait(std::atoi(cr.c_str()));
  }
  v.desenfoqueSiempre = de("desenfoque") == "siempre";
  v.desenfoque = v.desenfoqueSiempre || si(de("desenfoque"), true);
  v.enBandeja = si(de("bandeja"), true);
  v.reducedGameInput = de("game_depth_input") == "392";
  v.expRed = de("exp_red");
  if (v.expRed != "518" && v.expRed != "770") v.expRed = "cuadrado";   /* 1022 does not open on CUDA */
  v.expMapa = std::atoi(de("exp_mapa").c_str());
  if (v.expMapa != 770 && v.expMapa != 1022) v.expMapa = 518;
  v.expTope = si(de("exp_tope_arrastre"), false);
  v.weftMotionGuard = si(de("weft_motion_guard"), true);
  {
    const std::string lead = de("exp_anticipacion");   /* never saved = the default; a saved 0 stays off */
    v.expAnticipacion = lead.empty() ? desk3d::kHeadLeadDefault : std::max(0, std::min(desk3d::kHeadLeadMax, std::atoi(lead.c_str())));
  }
  {
    std::string t = de("exp_topes_red");
    for (char &c : t)
      if (c == ',') c = '.';
    v.expTopesRed = t.empty() ? 1.0 : std::max(1.0, std::min(4.0, std::atof(t.c_str())));
  }
  v.expSinRed = de("exp_sin_red");
  {
    const std::string antes = v.expSinRed;
    v.expSinRed = (antes == "si" || antes == "suelo" || antes == "imagen") ? "si" : "no";
  }
  v.vrrEn3d = si(de("vrr_en_3d"), false);
  v.edgeSync = si(de("edgesync"), false);
  v.hdrNoMix = si(de("hdr_sin_mezcla"), false);
  /* (v1.48) the mode of the game that is open, or the one new ones get (`*`): see depth_memory.h */
  {
    const std::string mode = [] {
      const std::string own = depthmem::modeOf(depthGameKey());
      return own.empty() ? depthmem::modeOf("*") : own;
    }();
    v.depthSource = mode == "dlss" ? 1 : mode == "neural" ? 2 : mode == "oem" ? 3 : 0;
  }
  v.profDlss = v.depthSource != 2;
  v.oemPill = si(de("pildora_oem"), true);
  v.full3d = si(de("full3d"), false);   /* (2.0) */
  v.full3dOptions = desk3d::options(ajuste::leerServeConf());
  v.hubCursor = si(de("cursor_3d"), true);
  v.cursorEstilo = de("cursor_3d") == "mando" ? 2 : v.hubCursor ? 1 : 0;
  if (v.cursorEstilo == 2) v.hubCursor = true;
  v.hudExcludeSmall = si(de("hud_exclude_small"), true);
  v.hudPlano = si(de("hud_plano"), true);
  v.fpsJuego = si(de("fps_juego"), true);
  v.capaTope = std::max(0, std::min(240, std::atoi(de("capa_fps_tope").c_str())));
  v.priorityVideo = priority::overVideo(strLower(de("prioridad_video")), strLower(de("exp_prioridad")));
  v.priorityGame = priority::overGame(strLower(de("prioridad_juego")), strLower(de("exp_prioridad")));
  for (std::string *m : {&v.modelo, &v.nuestra, &v.modeloVideo})
    if (!m->empty() && (*m)[0] == '~') {
      const char *home = std::getenv("HOME");
      *m = std::string(home ? home : "") + m->substr(1);
    }
  v.recordadas = ajuste::leerAutoEnServeConf();
  return v;
}

/* ---- the open network and its download (v0.92) ------------------------------------------------------ */
/* since the experimental branch the fp16 (49.6 MB) is downloaded; the usual one (fp32, 99 MB) is still valid and since 1.16
   it is offered too (Rodolfo: «ofrece descargar la red FP32 tambien, sugiere por defecto la fp16») */
const char *const kUrlRedAbierta = "https://huggingface.co/onnx-community/depth-anything-v2-small/resolve/main/onnx/model_fp16.onnx";
const char *const kUrlRedFp32 = "https://huggingface.co/onnx-community/depth-anything-v2-small/resolve/main/onnx/model.onnx";
/* (v1.16) the video network: small Video Depth Anything (Apache-2.0), exported to ONNX by the community (looplj); there is
   no official one. Fixed to the revision measured on 27 Nov (its SHA-256, eb5926ad…bb99) */
const char *const kUrlRedVideo = "https://huggingface.co/looplj/video-depth-anything-small-onnx/resolve/"
                                 "ff810849333df46d37ea18a885fc11689661fe96/video-depth-anything-small-dynamic-fp32.onnx";

namespace {
bool tamanoEs(const std::string &ruta, long bytes) {
  struct stat sb {};
  return ::stat(ruta.c_str(), &sb) == 0 && sb.st_size == bytes;
}
}  // namespace

bool redLigeraPresente() { return tamanoEs(rutaRedLigera(), kBytesRedAbierta); }
bool redFp32Presente() { return tamanoEs(rutaRedVieja(), kBytesRedVieja); }
bool redVideoPresente() { return tamanoEs(rutaRedVideo(), kBytesRedVideo); }
bool redAbiertaPresente() { return redLigeraPresente() || redFp32Presente(); }

namespace {
struct Descarga {
  pid_t pid = 0;            /* curl, while it runs */
  int cual = 0;             /* 0 = the fp16, 1 = the fp32 */
  std::string parte;        /* the half-done file */
  std::string texto;        /* what the panel shows */
  std::string lista;        /* (v1.16) the one just downloaded whole (to set it), until it is collected */
  bool fallo = false;
  bool habiaRed = true;     /* (v1.16) when it started there already was some network (otherwise, the panel closes at the end) */
  long bytes = 0;
} g_descarga;
const char *urlDe(int cual) {
  if (const char *u = entornoOdyssey("ODYSSEYVK_RED_URL")) return u;   /* for the tests: a file:// instead of Hugging Face */
  return cual == 2 ? kUrlRedVideo : (cual == 1 ? kUrlRedFp32 : kUrlRedAbierta);
}
std::string destinoDe(int cual) { return cual == 2 ? rutaRedVideo() : (cual == 1 ? rutaRedVieja() : rutaRedLigera()); }
long bytesDe(int cual) { return cual == 2 ? kBytesRedVideo : (cual == 1 ? kBytesRedVieja : kBytesRedAbierta); }
std::string megasDe(int cual) { return cual == 2 ? "117" : (cual == 1 ? "99" : "50"); }
}  // namespace

bool descargaEnMarcha() { return g_descarga.pid > 0; }
int descargaCual() { return g_descarga.pid > 0 ? g_descarga.cual : -1; }
std::string textoDescarga() { return g_descarga.texto; }
bool descargaHabiaRed() { return g_descarga.habiaRed; }
std::string recogerRedBajada() {
  std::string r;
  r.swap(g_descarga.lista);
  return r;
}

bool descargar(std::string *err) { return descargar(1, err); }   /* (v1.18) the default is the FP32 */

bool descargar(int cual, std::string *err) {
  if (g_descarga.pid > 0) return true;
  cual = cual == 1 || cual == 2 ? cual : 0;   /* (v1.16) 2 = the video one */
  const std::string destino = destinoDe(cual);
  const std::string dir = destino.substr(0, destino.rfind('/'));
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  g_descarga.habiaRed = !redPuesta(leer()).empty();
  g_descarga.cual = cual;
  g_descarga.lista.clear();
  g_descarga.parte = destino + ".parte";
  ::unlink(g_descarga.parte.c_str());
  const pid_t pid = ::fork();
  if (pid < 0) {
    if (err) *err = std::string("no se pudo arrancar la descarga: ") + std::strerror(errno);
    return false;
  }
  if (pid == 0) {
    /* the child: curl on its own, without inheriting the terminal or anything of ours */
    const int nulo = ::open("/dev/null", O_RDWR);
    if (nulo >= 0) { ::dup2(nulo, 0); ::dup2(nulo, 1); ::dup2(nulo, 2); }
    ::execlp("curl", "curl", "-fsSL", "--max-time", "1800", "--retry", "2", "-o", g_descarga.parte.c_str(),
             urlDe(cual), (char *)nullptr);
    ::_exit(127);
  }
  g_descarga.pid = pid;
  g_descarga.fallo = false;
  g_descarga.bytes = 0;
  g_descarga.texto = idioma::trf("descargando… {} de {} MB", {"0", megasDe(cual)});
  return true;
}

bool vigilarDescarga() {
  if (g_descarga.pid <= 0) return false;
  int estado = 0;
  const pid_t r = ::waitpid(g_descarga.pid, &estado, WNOHANG);
  const int cual = g_descarga.cual;
  if (r == 0) {
    struct stat sb {};
    const long bytes = ::stat(g_descarga.parte.c_str(), &sb) == 0 ? (long)sb.st_size : 0;
    if (bytes / 1000000 == g_descarga.bytes / 1000000 && bytes != 0) return false;
    g_descarga.bytes = bytes;
    g_descarga.texto = idioma::trf("descargando… {} de {} MB", {std::to_string(bytes / 1000000), megasDe(cual)});
    return true;
  }
  g_descarga.pid = 0;
  const bool bien = r > 0 && WIFEXITED(estado) && WEXITSTATUS(estado) == 0;
  const bool entera = tamanoEs(g_descarga.parte, bytesDe(cual));
  if (bien && entera && ::rename(g_descarga.parte.c_str(), destinoDe(cual).c_str()) == 0) {
    g_descarga.texto = idioma::tr(cual == 2 ? "lista: la red de vídeo ya está en su carpeta"
                                            : (cual == 1 ? "lista: la FP32 ya está en su carpeta" : "lista: la red abierta ya está en su carpeta"));
    g_descarga.fallo = false;
    g_descarga.lista = destinoDe(cual);
  } else {
    ::unlink(g_descarga.parte.c_str());
    g_descarga.fallo = true;
    g_descarga.texto = !bien ? (r > 0 && WIFEXITED(estado) && WEXITSTATUS(estado) == 127
                                    ? idioma::tr("falta `curl`: instálalo y vuelve a intentarlo")
                                    : idioma::tr("la descarga falló (¿hay conexión?): vuelve a intentarlo"))
                             : idioma::tr("el archivo bajó incompleto: vuelve a intentarlo");
  }
  return true;
}

/* ---- (v1.16) the folder's networks and the one that is set ----------------------------------------- */
std::string redPuesta(const Valores &v) {
  /* the same the service chooses (elegirRedes, src/main.cpp): `modelo =` if it is there; otherwise, the Samsung program's
     if it is in the folder; otherwise, the open one (the fp16 before the fp32) */
  if (!v.modelo.empty() && fileExists(v.modelo)) return std::filesystem::path(v.modelo).lexically_normal().string();
  const std::string samsung = carpetaRedes() + "mde_large.onnx";
  if (fileExists(samsung)) return samsung;
  if (!v.nuestra.empty() && fileExists(v.nuestra)) return std::filesystem::path(v.nuestra).lexically_normal().string();
  const std::string n = rutaRedNuestra();
  return fileExists(n) ? n : std::string();
}

std::vector<RedDisco> redesDelDisco(const Valores &v) {
  std::vector<RedDisco> r;
  /* (v1.18) the recommended one, first: now the FP32 (see rutaRedNuestra) */
  r.push_back({rutaRedVieja(), "Depth Anything V2 pequeña · FP32", 2, redFp32Presente(), kBytesRedVieja});
  r.push_back({rutaRedLigera(), "Depth Anything V2 pequeña · FP16", 1, redLigeraPresente(), kBytesRedAbierta});
  /* any other .onnx of the folder (Rodolfo: «pueden colocar cualquier red en la carpeta ... y la herramienta la
     empezara a listar»), except the head tracking's face detector */
  std::vector<RedDisco> otras;
  std::error_code ec;
  const std::string dir = carpetaRedes();
  for (const auto &e : std::filesystem::directory_iterator(dir, ec)) {
    std::error_code e2;
    const std::string nombre = e.path().filename().string();
    if (e.path().extension() != ".onnx" || !e.is_regular_file(e2)) continue;
    if (e.path().string() == rutaRedLigera() || e.path().string() == rutaRedVieja()) continue;
    if (nombre.rfind("face_detection", 0) == 0) continue;
    if (esRedDeVideo(nombre)) continue;   /* (v1.16) the video ones go in their own list (redesDeVideo) */
    otras.push_back({e.path().string(), nombre.substr(0, nombre.size() - 5), 0, true, (long)e.file_size(e2)});
  }
  /* and `modelo =`'s if it is outside the folder */
  if (!v.modelo.empty() && fileExists(v.modelo) && !esRedDeVideo(v.modelo)) {
    const std::string m = std::filesystem::path(v.modelo).lexically_normal().string();
    bool ya = m == rutaRedLigera() || m == rutaRedVieja();
    for (const RedDisco &o : otras) ya = ya || o.ruta == m;
    if (!ya) {
      struct stat sb {};
      const std::string nombre = std::filesystem::path(m).filename().string();
      otras.push_back({m, nombre.size() > 5 ? nombre.substr(0, nombre.size() - 5) : nombre, 0, true,
                       ::stat(m.c_str(), &sb) == 0 ? (long)sb.st_size : 0});
    }
  }
  std::sort(otras.begin(), otras.end(), [](const RedDisco &a, const RedDisco &b) { return a.nombre < b.nombre; });
  r.insert(r.end(), otras.begin(), otras.end());
  return r;
}

bool ponerRed(const std::string &ruta, std::string *aviso) {
  std::string e;
  if (!ajuste::fijarEnServeConf("modelo", ruta, &e)) {
    if (aviso) *aviso = idioma::trf("no se pudo guardar: {}", {e});
    return false;
  }
  /* whichever viewer is open changes it now (it reads the live settings every tenth); if there is none, the next one takes
     it */
  ajuste::escribir(std::map<std::string, double>(), ruta, &e);
  std::string nombre = std::filesystem::path(ruta).filename().string();
  for (const RedDisco &r : redesDelDisco(leer()))
    if (r.ruta == ruta) nombre = r.conocida ? std::string(idioma::tr(r.conocida == 1 ? "la FP16" : "la FP32")) : r.nombre;
  if (aviso) *aviso = idioma::trf("red puesta: {} (la cambia el visor abierto, o el siguiente vídeo)", {nombre});
  return true;
}

/* (v1.16) the video networks: the one downloaded from here and any .onnx of the folder with «video» in its name (and
   `modelo_video =`'s if it is outside) */
std::vector<RedDisco> redesDeVideo(const Valores &v) {
  std::vector<RedDisco> r;
  r.push_back({rutaRedVideo(), "Video Depth Anything pequeña", 3, redVideoPresente(), kBytesRedVideo});
  std::error_code ec;
  for (const auto &e : std::filesystem::directory_iterator(carpetaRedes(), ec)) {
    std::error_code e2;
    const std::string nombre = e.path().filename().string();
    if (e.path().extension() != ".onnx" || !e.is_regular_file(e2) || !esRedDeVideo(nombre) || e.path().string() == rutaRedVideo()) continue;
    r.push_back({e.path().string(), nombre.substr(0, nombre.size() - 5), 0, true, (long)e.file_size(e2)});
  }
  if (!v.modeloVideo.empty() && fileExists(v.modeloVideo)) {
    const std::string m = std::filesystem::path(v.modeloVideo).lexically_normal().string();
    bool ya = false;
    for (const RedDisco &o : r) ya = ya || o.ruta == m;
    if (!ya) {
      struct stat sb {};
      const std::string nombre = std::filesystem::path(m).filename().string();
      r.push_back({m, nombre.size() > 5 ? nombre.substr(0, nombre.size() - 5) : nombre, 0, true,
                   ::stat(m.c_str(), &sb) == 0 ? (long)sb.st_size : 0});
    }
  }
  return r;
}

bool ponerRedVideo(const std::string &ruta, std::string *aviso) {
  std::string e;
  if (!ajuste::fijarEnServeConf("modelo_video", ruta, &e)) {
    if (aviso) *aviso = idioma::trf("no se pudo guardar: {}", {e});
    return false;
  }
  /* a viewer open with a video is changed now; with a game it takes no notice (see vkview.cpp) */
  ajuste::escribir(std::map<std::string, double>(), std::string(), {{"modelo_video", ruta.empty() ? std::string("no") : ruta}}, &e);
  if (aviso)
    *aviso = ruta.empty() ? std::string(idioma::tr("red de vídeo quitada: los vídeos vuelven a la de siempre"))
                          : std::string(idioma::tr("red de vídeo puesta: vale con los vídeos (la cambia el visor abierto, o el siguiente vídeo)"));
  return true;
}

/* ---- (v1.17) what the FPS box watches ---------------------------------------------------- */
namespace {
std::set<std::string> monitorElegido() {
  const auto conf = ajuste::leerServeConf();
  const auto it = conf.find("monitor");
  return it == conf.end() ? std::set<std::string>() : monitor::deTexto(it->second);
}
}  // namespace

void opcionesMonitor(std::vector<std::string> &rotulos, std::vector<bool> &marcadas, std::vector<std::string> &claves) {
  rotulos.clear(), marcadas.clear(), claves.clear();
  const std::set<std::string> el = monitorElegido();
  auto pon = [&](const std::string &rot, const std::string &clave) {
    rotulos.push_back(rot), claves.push_back(clave), marcadas.push_back(el.count(clave) > 0);
  };
  /* (v1.18) at the top, the style (one of the five: Hud::State::fpsEstilo); below, what it watches */
  {
    const auto conf = ajuste::leerServeConf();
    const auto ie = conf.find("fps_estilo");
    const std::string ahora = ie == conf.end() || ie->second.empty() ? std::string("completo") : strLower(ie->second);
    const std::pair<const char *, const char *> estilos[] = {{"completo", "Estilo: completo"},
                                                             {"pastilla", "Estilo: como la pastilla"},
                                                             {"cuadrado", "Estilo: cuadrado"},
                                                             {"compacto", "Estilo: compacto"},
                                                             {"basico", "Estilo: básico (solo los FPS)"}};
    for (const auto &es : estilos)
      rotulos.push_back(idioma::tr(es.second)), claves.push_back(std::string("estilo:") + es.first), marcadas.push_back(ahora == es.first);
  }
  for (const monitor::Tarjeta &t : monitor::leer().tarjetas) pon(idioma::trf("Tarjeta {}", {t.nombre}), t.clave);
  pon(idioma::tr("Temperatura de las tarjetas"), monitor::kTemp);
  pon(idioma::tr("Memoria de las tarjetas"), monitor::kVram);
  pon(idioma::tr("Consumo de las tarjetas"), monitor::kVatios);
  pon(idioma::tr("Uso del procesador"), monitor::kCpu);
  pon(idioma::tr("Temperatura del procesador"), monitor::kCpuTemp);
  pon(idioma::tr("Memoria del sistema"), monitor::kRam);
  pon(idioma::tr("Tiempo por cuadro del juego"), monitor::kMs);
}

/* (2.0) the controller's on-screen keyboard is KWin's input method: in KDE. On: chosen here, or by itself while KWin has no other one (what
   KWin has is looked at again every 2 s at most: the service registers it) */
static bool keyboardCan() {
  const char *d = std::getenv("XDG_CURRENT_DESKTOP");
  return d && std::strstr(d, "KDE") != nullptr;
}
static bool keyboardOn(const prefs::Valores &v) {
  if (v.tecladoMando >= 0) return v.tecladoMando == 1;
  static double looked = -10.0;
  static int seen = 0;
  const double now = (double)std::time(nullptr);
  if (now - looked >= 2.0) looked = now, seen = keyboardRegistered();
  return seen != 2;
}
bool alternarMonitor(const std::string &clave, std::string *aviso) {
  if (clave.rfind("estilo:", 0) == 0) {   /* (v1.18) the FPS monitor's style: it is saved and the open viewer takes it at once */
    const std::string es = clave.substr(7);
    std::string e;
    if (!ajuste::fijarEnServeConf("fps_estilo", es, &e)) {
      if (aviso) *aviso = idioma::trf("no se pudo guardar: {}", {e});
      return false;
    }
    ajuste::escribir(std::map<std::string, double>(), std::string(), {{"fps_estilo", es}}, &e);
    if (aviso) *aviso = idioma::trf("FPS monitor: estilo {}", {es});
    return true;
  }
  std::set<std::string> el = monitorElegido();
  const bool quitar = el.erase(clave) > 0;
  if (!quitar) el.insert(clave);
  const std::string texto = monitor::aTexto(el);
  std::string e;
  if (!ajuste::fijarEnServeConf("monitor", texto, &e)) {
    if (aviso) *aviso = idioma::trf("no se pudo guardar: {}", {e});
    return false;
  }
  ajuste::escribir(std::map<std::string, double>(), std::string(), {{"monitor", texto.empty() ? std::string("no") : texto}}, &e);
  if (aviso)
    *aviso = el.empty() ? std::string(idioma::tr("el FPS monitor ya no vigila nada más"))
                        : idioma::trf("el FPS monitor vigila {} cosas", {std::to_string(el.size())});
  return true;
}

/* ---- the update (v0.95) ---------------------------------------------------------------- */
const char *const kRepoGitHub = "https://github.com/the-cave-dweller/SpatialHub";
const char *const kUrlVersionRemota = "https://raw.githubusercontent.com/the-cave-dweller/SpatialHub/main/VERSION";
const char *const kUrlLatestRelease = "https://api.github.com/repos/the-cave-dweller/SpatialHub/releases/latest";
/* GitHub's API gives the file at once. raw.githubusercontent goes through a cache of up to 5 min (MEASURED on 26 Nov 00:31:
   with 1.00 already uploaded, raw kept giving 0.98, «x-cache: HIT») and a look that falls in that window leaves the old
   version noted until the next one (v1.01). The API is asked and, if it fails (no network connection or past its limit of
   60 per hour), raw. */
const char *const kUrlVersionApi = "https://api.github.com/repos/the-cave-dweller/SpatialHub/contents/VERSION?ref=main";

/* (3.0.2) the rules live in version_compare.h, shared with the plugin updater (plugin_updates.h) */
bool versionMasNueva(const std::string &a, const std::string &b) { return versioncmp::newer(a, b); }

std::string versionFromReleaseTag(const std::string &tag) { return versioncmp::fromTag(tag, "v"); }

namespace {
std::string g_capturando;   /* the action waiting for its new shortcut (v1.09) */
/* Ajustes' foldable sections that are unfolded (experimental branch): folded by default. They are remembered between one
   opening of the panel and the next in ~/.config/spatialhub/panel-secciones, with the rest of how the panel is left
   (panel-ventana, panel-fijado, panel-pestana); before, in ~/.local/state. */
std::set<std::string> &seccionesAbiertas() {
  static std::set<std::string> abiertas = [] {
    std::set<std::string> s;
    if (FILE *f = std::fopen(rutaAjusteOdyssey("panel-secciones").c_str(), "re")) {
      char linea[128];
      while (std::fgets(linea, sizeof linea, f)) {
        std::string l(linea);
        while (!l.empty() && (l.back() == '\n' || l.back() == ' ')) l.pop_back();
        if (!l.empty()) s.insert(l);
      }
      std::fclose(f);
    }
    return s;
  }();
  return abiertas;
}
/* (3.0.30) Ajustes by sections (settings_sections.h): the one open (empty: the tiles), and while Ajustes' rows are being made, where each
   section starts (the row it starts at, and the section, plus 0x100 for the advanced ones that go in its «Avanzado» fold) */
std::string g_settingsSection;
std::string g_settingsJump;   /* (3.0.56) the section to bring to the top of Ajustes' list (State::settingsJump) */
int g_onlySection = -1;       /* (3.1) settingsRows for one section alone: that section pinned as a tab */
unsigned g_sectionsShown = ~0u;   /* (3.1) the sections that applied in the last fill of Ajustes, for the pinned ones' tabs */
/* (3.1) the tab row in its order (pinned_tabs.h): what the user pinned, or the factory one (3D only with a lens monitor) */
bool g_lensSeen = true;   /* a lens monitor among those of the last fill */
std::vector<std::string> factoryTabPins() { return pinnedtabs::defaults(g_lensSeen, tabsOrder()); }
std::vector<std::string> pinsOf(const pinnedtabs::Layout &layout, bool includeHidden = false) {
  if (!layout.pins.empty()) return pinnedtabs::normal(layout.pins);
  /* An edit on a screen without a lens must keep a factory display tab the user has already placed. */
  const bool hadDisplay = includeHidden && layout.find(pinnedtabs::kDisplayKey) != layout.order.end();
  return pinnedtabs::defaults(g_lensSeen || hadDisplay, tabsOrder());
}
std::vector<std::string> pinnedNow() {
  return pinsOf(savedTabLayout());
}
struct SettingsMarks {
  bool on = false;
  std::vector<std::pair<size_t, int>> at;
} g_settingsMarks;
constexpr int kAdvanced = 0x100;
void markSection(const Hud::State &st, int section, bool advanced = false) {
  if (g_settingsMarks.on) g_settingsMarks.at.push_back({st.items.size(), section | (advanced ? kAdvanced : 0)});
}
long g_confirmarDesinstalar = 0;   /* the uninstaller asks for two clicks in a row: until when the first one holds */
long g_confirmAll = 0;   /* (v1.93) «Desinstalar todo»: until when its second click is valid */
long g_confirmarMako = 0, g_confirmarMakoFg = 0;   /* (v1.18) MAKO's, the same */
struct Comprobacion {
  pid_t pid = 0;
  std::string parte;
} g_comprobacion;
std::string rutaActualizacion() { return rutaEstadoOdyssey(isNativePackage() ? "actualizacion-release" : "actualizacion"); }
}  // namespace

bool comprobacionEnMarcha() { return g_comprobacion.pid > 0; }

bool comprobarActualizacion(std::string *err) {
  if (g_comprobacion.pid > 0) return true;
  g_comprobacion.parte = rutaActualizacion() + ".parte";
  ::unlink(g_comprobacion.parte.c_str());
  const pid_t pid = ::fork();
  if (pid < 0) {
    if (err) *err = std::string("no se pudo arrancar la comprobacion: ") + std::strerror(errno);
    return false;
  }
  if (pid == 0) {
    const int nulo = ::open("/dev/null", O_RDWR);
    if (nulo >= 0) { ::dup2(nulo, 0); ::dup2(nulo, 1); ::dup2(nulo, 2); }
    const char *url = std::getenv("ODYSSEYVK_URL_VERSION");   /* workshop: another address (file:// is valid) */
    if (isNativePackage())
      ::execlp("curl", "curl", "-q", "-fsSL", "--max-time", "25", "-o", g_comprobacion.parte.c_str(), kUrlLatestRelease, (char *)nullptr);
    else if (url)
      ::execlp("curl", "curl", "-fsSL", "--max-time", "25", "-o", g_comprobacion.parte.c_str(), url, (char *)nullptr);
    else
      ::execlp("sh", "sh", "-c",
               "curl -fsSL --max-time 20 -H 'Accept: application/vnd.github.raw' -o \"$0\" \"$1\" || "
               "curl -fsSL --max-time 20 -o \"$0\" \"$2\"",
               g_comprobacion.parte.c_str(), kUrlVersionApi, kUrlVersionRemota, (char *)nullptr);
    ::_exit(127);
  }
  g_comprobacion.pid = pid;
  return true;
}

bool vigilarComprobacion() {
  if (g_comprobacion.pid <= 0) return false;
  int estado = 0;
  if (::waitpid(g_comprobacion.pid, &estado, WNOHANG) == 0) return false;
  g_comprobacion.pid = 0;
  std::string txt;
  const bool bien = WIFEXITED(estado) && WEXITSTATUS(estado) == 0 && leeTexto(g_comprobacion.parte, txt);
  ::unlink(g_comprobacion.parte.c_str());
  std::string remota;
  if (isNativePackage()) {
    json::Value release;
    if (json::parse(txt, release)) remota = versionFromReleaseTag(release.text("tag_name"));
  } else {
    for (char ch : txt)
      if ((ch >= '0' && ch <= '9') || ch == '.') remota += ch;
      else if (!remota.empty()) break;
  }
  if (bien && !remota.empty() && remota.size() < 16) {
    if (FILE *f = std::fopen(rutaActualizacion().c_str(), "we")) {
      std::fprintf(f, "remota = %s\nhora = %ld\n", remota.c_str(), (long)::time(nullptr));
      std::fclose(f);
    }
  }
  return true;
}

Actualizacion estadoActualizacion() {
  Actualizacion a;
  std::string txt;
  if (!leeTexto(rutaActualizacion(), txt)) return a;
  size_t ini = 0;
  while (ini < txt.size()) {
    size_t fin = txt.find('\n', ini);
    if (fin == std::string::npos) fin = txt.size();
    const std::string l = strTrim(txt.substr(ini, fin - ini));
    ini = fin + 1;
    const size_t eq = l.find('=');
    if (eq == std::string::npos) continue;
    const std::string k = strTrim(l.substr(0, eq)), val = strTrim(l.substr(eq + 1));
    if (k == "remota") a.remota = val;
    else if (k == "hora") a.hora = std::atol(val.c_str());
  }
  if (!a.remota.empty()) {
    a.pendiente = versionMasNueva(a.remota, ODYSSEYVK_VERSION);
    a.alDia = !a.pendiente;
  }
  return a;
}

namespace {
/* an order of ours apart from the service (service::apart: with systemd, in a transient unit) */
bool lanzarAparte(const char *orden, std::string *err, const char *arg = nullptr) {   /* (v1.18) `arg`: «rollback 1» */
  // Update, uninstall, and rollback are commands of the main program.
  const std::string exe = rutaProgramaPrincipal();
  const std::string unidad = std::string("spatialhub-") + orden + "-" + std::to_string((long)::time(nullptr));
  std::vector<std::string> todo = {exe, orden};
  if (arg) todo.push_back(arg);
  std::string why;
  if (service::apart(todo, unidad, &why)) return true;
  if (err) *err = std::string("no se pudo arrancar: ") + why;
  return false;
}
}  // namespace

bool lanzarActualizacion(std::string *err) { return lanzarAparte("update", err); }
bool lanzarDesinstalacion(std::string *err, bool all) { return lanzarAparte("uninstall", err, all ? "all" : nullptr); }

bool desktopDepthVisible(const std::map<std::string, std::string> &hub, const std::string &output) {
  auto matches = [&](const char *key) {
    const auto it = hub.find(key);
    return output.empty() || (it != hub.end() && it->second == output);
  };
  const auto flat = hub.find("desktop_depth_view");
  if (flat != hub.end() && flat->second == "si" && matches("desktop_depth_output")) return true;
  const auto session = hub.find("sesion");
  if (session == hub.end() || session->second != "full3d" || !matches("runtime_output")) return false;
  const auto viewer = ajuste::leerEstado();
  const auto enabled = viewer.find("ver_profundidad");
  return enabled != viewer.end() && enabled->second == "si";
}

namespace {
/* The depth network (v1.16): the FP32 (the recommended one since 1.18), the FP16 and any .onnx put in the folder, each with
   its checkbox: the set one goes ticked (a single one). One not downloaded comes out grey with «Descargar · 50 MB», and
   clicking it downloads and sets it; those that are there, with «Descargada» (or «En la carpeta») in blue (Rodolfo:
   «activalas con un toggle, en gris la no descargada y en azul la que si»). Without any, at the very top and with the
   notice of what it is needed for. Half and half (Rodolfo: «I want a dropdown button for Depth network once the user
   exceeds 2 models, Add to the right side, like half and half one for video only models»): the usual ones on the left and
   those only for videos on the right, and a side with more than two networks is a drop-down. At the top, in the middle, the
   debug view's checkbox («a debug view on and off button for live testing in the middle top between both sides»): ticked,
   the panel leaves only this in a column on the left, the usual ones at the top and the video ones below, and next to the
   checkbox how the network performs («if there is a way to see the model performance measure it on the left panel mentioned
   beside the debug toggle»). In the earlier floating panel (ODYSSEYVK_PANEL_VIEJO=1) they go across the width and without
   the checkbox */
struct OpcionRed {
  std::string nombre, etiqueta, id;
  int estado = 0;   /* 0 = it is there (blue), 1 = it is downloaded on clicking it (grey), 2 = not possible now (another one downloading) */
};

void filasDeLaRed(Hud::State &st, const Valores &v, std::vector<std::string> &ids) {
  const std::vector<RedDisco> redes = redesDelDisco(v), deVideo = redesDeVideo(v);
  const std::string puesta = redPuesta(v);
  const bool dep = st.depuracion && st.marco;
  const int ladoRed = st.marco ? 1 : 0, ladoVideo = st.marco ? 2 : 0;
  const int bajando = descargaCual();
  static const char *const kMb[] = {"50", "99", "117"};   /* what each download weighs: the FP16, the FP32, the video one */
  auto pon = [&](Hud::ItemPanel it, const std::string &id) {
    st.items.push_back(std::move(it));
    ids.push_back(id);
  };
  auto nombreDe = [](const RedDisco &r) {
    return r.conocida == 1   ? std::string(idioma::tr("Depth Anything V2 pequeña · FP16"))
           : r.conocida == 2 ? std::string(idioma::tr("Depth Anything V2 pequeña · FP32 (recomendada)"))
           : r.conocida == 3 ? std::string(idioma::tr("Video Depth Anything pequeña"))
                             : r.nombre;
  };
  /* the notes, short: they fit in half a row */
  auto notaDe = [](const RedDisco &r) {
    if (r.conocida == 1) return std::string(idioma::tr("La mitad de grande y más rápida con su tarjeta despierta; en una tarjeta aparte y en reposo, mucho más lenta."));
    if (r.conocida == 2) return std::string(idioma::tr("Va a su paso en cualquier tarjeta; y por la CPU, 5 veces más rápida que la FP16."));
    if (r.conocida == 3) return std::string(idioma::tr("ONNX de la comunidad (no hay una oficial) · 117 MB · Apache-2.0"));
    return idioma::trf("{} · {} MB", {r.ruta.rfind(carpetaRedes(), 0) == 0 ? r.ruta.substr(carpetaRedes().size()) : r.ruta,
                                      std::to_string(std::max(1L, r.bytes / 1000000))});
  };
  /* which one is being downloaded: 0 = the FP16, 1 = the FP32, 2 = the video one */
  auto cualDe = [](const RedDisco &r) { return r.conocida == 3 ? 2 : (r.conocida == 2 ? 1 : 0); };
  /* a network with its checkbox; `previo` is the beginning of its order («red:» or «redvid:») */
  auto ponCasilla = [&](const RedDisco &r, bool marcada, int lado, const char *previo) {
    Hud::ItemPanel it;
    it.tipo = Hud::ItemPanel::Interruptor, it.lado = lado;
    it.rotulo = nombreDe(r), it.nota = notaDe(r);
    it.valor = r.presente && marcada;
    if (r.presente) {
      it.pastilla = idioma::tr(r.conocida ? "Descargada" : "En la carpeta");
      it.pastillaAcento = true;
      pon(it, previo + r.ruta);
    } else {
      const int cual = cualDe(r);
      it.apagado = true;
      it.descargable = bajando < 0;   /* one download at a time: while one downloads, the other is not clickable */
      it.pastilla = bajando == cual ? textoDescarga() : idioma::trf("Descargar · {} MB", {kMb[cual]});
      pon(it, "red_bajar:" + std::to_string(cual));
    }
  };
  /* a side with more than two: the drop-down. Its id carries behind the head each option's order (its checkbox's),
     separated by \x1f; the panel takes that of the one clicked (panel_ajustes.cpp) */
  auto opcionDe = [&](const RedDisco &r, const char *previo) {
    OpcionRed o;
    o.nombre = nombreDe(r);
    if (r.presente) {
      o.etiqueta = idioma::tr(r.conocida ? "Descargada" : "En la carpeta");
      o.id = previo + r.ruta;
    } else {
      const int cual = cualDe(r);
      o.estado = bajando < 0 ? 1 : 2;
      o.etiqueta = bajando == cual ? textoDescarga() : idioma::trf("Descargar · {} MB", {kMb[cual]});
      o.id = "red_bajar:" + std::to_string(cual);
    }
    return o;
  };
  auto ponDesplegable = [&](const std::string &cabeza, const std::vector<OpcionRed> &ops, int elegido, int lado) {
    Hud::ItemPanel d;
    d.tipo = Hud::ItemPanel::Desplegable, d.lado = lado, d.elegido = elegido;
    std::string id = cabeza;
    for (const OpcionRed &o : ops) {
      d.opciones.push_back(o.nombre), d.ayudas.push_back(o.etiqueta), d.estadosOpc.push_back(o.estado);
      id += '\x1f' + o.id;
    }
    d.valorTexto = elegido >= 0 && (size_t)elegido < ops.size() ? ops[(size_t)elegido].nombre : std::string(idioma::tr("Ninguna"));
    pon(d, id);
  };

  // Desktop diagnostics cover the display. Media sessions keep their network controls.
  if (st.marco) {
    const auto hub = ajuste::leerEstadoHub();
    const auto ses = hub.find("sesion");
    const bool desktop3D = ses != hub.end() && ses->second == "full3d";
    const bool desktop2D = ses != hub.end() && ses->second == "ninguna";
    const bool abierta = ses != hub.end() && !ses->second.empty() && !desktop2D && !desktop3D;
    Hud::ItemPanel d;
    d.tipo = Hud::ItemPanel::Interruptor;
    d.rotulo = idioma::tr("Vista de depuración");
    d.valor = dep;
    d.centrado = !dep;
    d.apagado = !abierta && !dep;
    d.ayuda = idioma::tr(abierta ? "El mapa de profundidad en vivo (Meta+Mayús+V), con las dos listas a un lado: prueba las redes con el vídeo a la vista."
                                 : "Hace falta un vídeo o un juego en 3D abierto: enseña su mapa de profundidad, en vivo.");
    /* The comparison's two sliders, in the column: where its line goes and how much of the image shows through the map */
    auto comparisonSliders = [&](const std::string &dividerValue, const std::string &blendValue) {
      const auto percent = [](int moved, const std::string &said, float fallback) {
        return std::clamp(moved >= 0 ? moved : said.empty() || said == "-" ? (int)std::lround(fallback * 100.0f) : std::atoi(said.c_str()), 0, 100);
      };
      Hud::ItemPanel mz;
      mz.tipo = Hud::ItemPanel::Deslizador, mz.rotulo = idioma::tr("Divisor");   /* short: in the column a slider's label has ~110 points */
      mz.ayuda = idioma::tr("Mueve la línea entre la imagen y el mapa de profundidad");
      int pct = percent(g_verMezcla.recent(), dividerValue, depthdiag::kCenter);
      mz.frac = (float)pct / 100.0f, mz.valorTexto = std::to_string(pct) + " %", mz.textoFraccion = percentText;
      mz.fracDefecto = depthdiag::kCenter;
      pon(mz, "ver_mezcla");
      Hud::ItemPanel blend;
      blend.tipo = Hud::ItemPanel::Deslizador, blend.rotulo = idioma::tr("Ver la imagen");
      blend.ayuda = idioma::tr("Deja ver la imagen encima del mapa de profundidad: a medias se ve si los cantos del mapa caen en los de la imagen");
      pct = percent(g_depthBlend.recent(), blendValue, depthdiag::kImageBlend);
      blend.frac = (float)pct / 100.0f, blend.valorTexto = std::to_string(pct) + " %", blend.textoFraccion = percentText;
      blend.fracDefecto = depthdiag::kImageBlend;
      pon(blend, "depth_blend");
    };
    if (desktop3D || desktop2D) {
      /* The desktop's own view, flat or Full 3D: ticked, the panel stays in its column on the left with this switch at
         the top, which is the way back to the menu */
      d.valor = dep || desktopDepthVisible(hub, st.panelOutput);
      d.apagado = false;
      d.ayuda = idioma::tr("Vista de profundidad del escritorio");
      if (dep) d.nota = idioma::tr("blanco = cerca · naranja = delante de la pantalla · cian = plano de la pantalla");
      pon(d, "desktop-depth-preview");
      if (dep) {
        const auto said = [](const std::map<std::string, std::string> &state, const char *key) {
          const auto it = state.find(key);
          return it == state.end() ? std::string() : it->second;
        };
        const bool flat = said(hub, "desktop_depth_view") == "si" &&
                          (st.panelOutput.empty() || said(hub, "desktop_depth_output") == st.panelOutput);
        if (flat) comparisonSliders(said(hub, "desktop_depth_divider"), said(hub, "desktop_depth_blend"));
        else {
          const auto viewer = ajuste::leerEstado();
          comparisonSliders(said(viewer, "ver_mezcla"), said(viewer, "depth_blend"));
        }
      }
    } else if (!dep) {
      pon(d, "depuracion");
    } else {
      /* what the viewer tells in its `estado` (twice per second; the panel reads it again every second) */
      const auto e = ajuste::leerEstado();
      auto de = [&](const char *k) {
        const auto it = e.find(k);
        return it == e.end() || it->second.empty() ? std::string("-") : it->second;
      };
      auto coma = [](std::string t) {
        for (char &c : t)
          if (c == '.') c = idioma::decimal();
        return t;
      };
      const bool conv = de("conversor") == "puesto";
      const std::string pj = de("prof_juego");
      const bool dlss = conv && pj != "-";
      std::string modelo = de("modelo");
      if (const size_t b = modelo.rfind('/'); b != std::string::npos) modelo = modelo.substr(b + 1);
      if (dlss) {
        d.nota = idioma::tr("sin usar: la profundidad viene del juego");
      } else if (conv) {
        d.nota = modelo + " · " + de("tarjeta");
        d.pastilla = idioma::trf("{} ms por mapa", {coma(de("red_ms"))});
        d.pastillaAcento = true;
      } else {
        d.nota = idioma::tr("Sin red ahora: el vídeo dividido ya trae sus dos vistas.");
      }
      pon(d, "depuracion");
      if (conv && !dlss) {
        auto fila = [&](const std::string &que, const std::string &cuanto) {
          Hud::ItemPanel f;
          f.tipo = Hud::ItemPanel::Fila, f.rotulo = que, f.valorTexto = cuanto;
          pon(f, "");
        };
        /* the network alone and with what goes before and after (preparing the picture, cleaning and uploading the map) */
        fila(idioma::tr("Tiempo por mapa"), idioma::trf("{} ms la red · {} ms en total", {coma(de("red_ms")), coma(de("mapa_ms"))}));
        fila(idioma::tr("Mapas por segundo"), coma(de("mapas_s")));
        fila(idioma::tr("Cuadros por segundo"), coma(de("fps")));
      }
      // The viewer accepts the standalone divider position through the existing ver_mezcla order.
      if (conv) comparisonSliders(de("ver_mezcla"), de("depth_blend"));
    }
  }

  /* 2) the usual ones: on the left (at the top in the debug view) */
  Hud::ItemPanel s;
  s.tipo = Hud::ItemPanel::Seccion, s.lado = ladoRed;
  s.rotulo = idioma::tr(puesta.empty() ? "FALTA LA RED DE PROFUNDIDAD" : "RED DE PROFUNDIDAD");
  pon(s, "");
  if (puesta.empty() && !dep) {
    Hud::ItemPanel i;
    i.tipo = Hud::ItemPanel::Info, i.lado = ladoRed;
    i.rotulo = idioma::tr("Sin ella no hay datos de profundidad: el vídeo normal no se puede pasar a 3D (el dividido sí).");
    i.nota = idioma::tr("Depth Anything V2 pequeña (huggingface.co/onnx-community): la FP32 es la recomendada.");
    pon(i, "");
  }
  if (redes.size() > 2 && st.marco) {
    std::vector<OpcionRed> ops;
    int elegido = -1;
    for (const RedDisco &r : redes) {
      if (r.presente && r.ruta == puesta) elegido = (int)ops.size();
      ops.push_back(opcionDe(r, "red:"));
    }
    ponDesplegable("lista:red", ops, elegido, ladoRed);
  } else {
    for (const RedDisco &r : redes) ponCasilla(r, r.ruta == puesta, ladoRed, "red:");
  }
  /* (v1.17) where to put more, at the foot of each list (Rodolfo: «lo de video mencionalo para los modelos de la derecha,
     esto esta mal redactado»): the folder (with ~, each user's) in the left one and the part about the name in the right
     one */
  std::string carpeta = carpetaRedes().substr(0, carpetaRedes().size() - 1);
  if (const char *home = std::getenv("HOME"); home && *home && carpeta.rfind(std::string(home) + "/", 0) == 0)
    carpeta = "~" + carpeta.substr(std::strlen(home));
  if (!dep) {
    Hud::ItemPanel n;
    n.tipo = Hud::ItemPanel::Nota, n.lado = ladoRed;
    n.rotulo = idioma::trf("Las redes .onnx que dejes en {} salen aquí.", {carpeta});
    pon(n, "");
  }

  /* 3) only for videos (Rodolfo: «can we try this for videos only?»): Video Depth Anything looks at the last 32 frames at
     once. MEASURED on 27 Nov on the RTX 5080 with two videos at 6 maps per second: fewer jumps of near and far from one map
     to the next (half in a landscape), but 123 ms per map against the usual one's 4, and 2.8 GB. It is set or removed
     (without any, videos go with the usual one); games, always with the usual one. On the right (below in the debug
     view) */
  Hud::ItemPanel sv;
  sv.tipo = Hud::ItemPanel::Seccion, sv.lado = ladoVideo, sv.rotulo = idioma::tr("SOLO PARA VÍDEOS (EXPERIMENTAL)");
  pon(sv, "");
  if (!dep) {
    Hud::ItemPanel nv;
    nv.tipo = Hud::ItemPanel::Info, nv.lado = ladoVideo;
    nv.rotulo = idioma::tr("Mira los últimos 32 cuadros: menos saltos de profundidad. Los juegos no la usan.");
    nv.nota = idioma::tr("Unos 120 ms por mapa y 2,8 GB en una RTX 5080 (no va por la CPU).");
    pon(nv, "");
  }
  if (deVideo.size() > 2 && st.marco) {
    /* the first, none: videos with the usual one */
    std::vector<OpcionRed> ops;
    OpcionRed nada;
    nada.nombre = idioma::tr("Ninguna: los vídeos con la de siempre");
    nada.id = "redvid:";
    ops.push_back(nada);
    int elegido = 0;
    for (const RedDisco &r : deVideo) {
      if (r.presente && r.ruta == v.modeloVideo) elegido = (int)ops.size();
      ops.push_back(opcionDe(r, "redvid:"));
    }
    ponDesplegable("lista:redvid", ops, elegido, ladoVideo);
  } else {
    for (const RedDisco &r : deVideo) ponCasilla(r, r.ruta == v.modeloVideo, ladoVideo, "redvid:");
  }
  if (!dep) {
    Hud::ItemPanel n;
    n.tipo = Hud::ItemPanel::Nota, n.lado = ladoVideo;
    n.rotulo = idioma::tr("Las de esa carpeta con «video» en el nombre salen en esta lista.");
    pon(n, "");
  }
}
/* (3.0.44) the 3D tab without the networks' lists (Rodolfo: «quita el modelo para vídeos y su sección, el de depth»): the program uses
   the depth network there is (Depth Anything V2 small, or one already chosen, which keeps working), and while there is none, one
   button that downloads it, the same as Complementos › Lo esencial. The lists stay in the debug view */
void depthNetworkRows(Hud::State &st, std::vector<std::string> &ids) {
  auto pon = [&](Hud::ItemPanel it, const std::string &id) {
    st.items.push_back(std::move(it));
    ids.push_back(id);
  };
  Hud::ItemPanel s;
  s.tipo = Hud::ItemPanel::Seccion, s.rotulo = idioma::tr("FALTA LA RED DE PROFUNDIDAD");
  pon(s, "");
  /* (3.1) its download is Complementos › Lo esencial's (one place): the warning stays here, with the way there */
  Hud::ItemPanel b;
  b.tipo = Hud::ItemPanel::Boton, b.rotulo = idioma::tr("Red de profundidad");
  const bool busy = descargaEnMarcha();
  b.nota = idioma::tr(busy ? "Descargando…" : "Sin ella el vídeo normal no se puede pasar a 3D (el dividido sí) · unos 50 MB");
  b.valorTexto = idioma::trf("En Ajustes › {}", {idioma::tr("Complementos")}), b.valor = true;
  pon(b, "ajustes:abrir:plugins");
}
/* Performance (v0.86): what the viewer tells in its `estado` (twice per second) and what nvidia-smi says of the cards.
   Since the experimental branch it goes inside Programa (Rodolfo: «mete la info de rendimiento en la casilla de programa»);
   it is filled in every second while in sight. */
/* (2.6.20) KWin composites on the other card. KWin picks its card once at login (most monitors; a tie goes to the first by
   PCI path) and the viewer cannot import the frames of a compositor on another card: the capture falls back to memory.
   MEASURED on 5 Dec (/var/tmp/spatialhub-kwin-gpu/REPORT.md): 37 instead of 164 fps captured, 39-49 instead of 3.3 ms. The
   hub says so in Ajustes, under the cards, with how to fix it; it writes nothing (the env file is the user's) */
struct KwinCardNotice {
  bool otherCard = false;          /* the compositor is not on the 3D monitor's card */
  std::string compositorPci, displayPci;
  bool memory = false;             /* the open viewer's capture fell back to memory */
  std::string memoryReason;        /* «other-card» or «format» (compositor_card.h) */
  std::string line;                /* export KWIN_DRM_DEVICES=... for this machine; empty off KDE or when unknown */
};
double g_kwinLineCopiedUntil = 0.0;
double monotonicSeconds() {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (double)ts.tv_sec + 1e-9 * (double)ts.tv_nsec;
}
/* (2.7.0) Efectos in two tabs by kind. Rodolfo: «me mezclaste todo en el panel de efectos y es demasiado», «no son lo mismo los
   efectos de shader que los efectos neurales»: 0 = the shader effects (where they run, the ReShade list and ShaderBeam) ·
   1 = neural rendering (Neural Forge, or SpatialHub's own renderer), with nothing of one in the other. Only the games' pages
   have the second: the videos and the desktop have no neural rendering */
int g_efectosTab = 0;
double g_neuralCopiedUntil = 0.0;    /* the plugin's install line was just copied: its button says so */
double g_neuralLineLooked = -10.0;   /* when `neural_compare_line` was last read for the preview's line (neuralPreviewLine) */
/* (2.7.3) THE HAND-OVER BETWEEN NEURAL FORGE AND SPATIALHUB'S RENDERER runs on a thread of its own: it blocks for 0.2 to 0.7 s, and up
   to 4 s when it fails (neural_switch.h), and the panel must not freeze. While it runs, nfctl's own state (its last status, what it has
   saved) belongs to that thread: the panel does not touch it, and shows what it had (neuralNfStatus, neuralNfSaved) */
std::atomic<bool> g_neuralSwitchBusy{false};
std::atomic<int> g_neuralSwitchTarget{-1};   /* while it runs: 1 to SpatialHub's renderer, 0 to Neural Forge */
struct NeuralHandOver {
  std::mutex mutex;
  bool finished = false;   /* a result is waiting to be taken (takeNeuralNotice) */
  bool toOurs = false;
  neuralswitch::Done done;
};
NeuralHandOver g_neuralHandOver;
/* (3.5.6) why Neural Forge's route is blocked (launch_decision.h, ForgeWhy), in the menu's words; one-GPU blocks keep the old sentence */
static std::string forgeWhyText(launchdecision::ForgeWhy why) {
  using W = launchdecision::ForgeWhy;
  switch (why) {
    case W::OldLayer: return idioma::tr("Neural Forge necesita la versión 4.8 o posterior para usar dos GPU.");
    case W::NoLayer: return idioma::tr("No se encontró la capa de Neural Forge.");
    case W::Gamescope: return idioma::tr("Con dos GPU, Neural Forge no funciona dentro de gamescope.");
    case W::Hdr: return idioma::tr("Con dos GPU, Neural Forge no admite HDR.");
    case W::InGameGenerator: return idioma::tr("Con dos GPU, Neural Forge no funciona con un generador de cuadros dentro del juego.");
    case W::ViewerStageMoved: return idioma::tr("Con dos GPU, Neural Forge necesita el visor en la tarjeta del monitor.");
    case W::OtherOffloadTarget: return idioma::tr("La línea del juego manda Neural Forge a otra tarjeta.");
    case W::OutputNotNvidia: return idioma::tr("Con dos GPU, Neural Forge necesita una tarjeta NVIDIA en el monitor.");
    case W::NoViewer: return idioma::tr("Con dos GPU, Neural Forge necesita que el visor muestre el juego.");
    case W::UserSaid: return idioma::tr("La línea del juego desactiva la entrega a la segunda GPU.");
    default: return idioma::tr("Neural Forge está desactivado mientras se usan dos GPU juntas.");
  }
}
/* (3.5.6) the note of a route that hands the finished frame to the viewer: the monitor's card by name */
static std::string forgeSinkNote(const integ::ForgeRoute &route) {
  return idioma::trf("Neural Forge entrega el cuadro terminado al visor en {}.", {route.outputName.empty() ? std::string("GPU") : route.outputName});
}
static integ::ForgeRoute forgeRouteForGame(const std::string &app);
static bool forgeBlockedForGame(const std::string &app);
/* why Neural Forge is blocked for that game (empty: the panel's own game) */
static std::string forgeRouteReason(const std::string &app = std::string()) { return forgeWhyText(forgeRouteForGame(app).why); }
nfctl::Status neuralNfStatus(double every = 2.0) {
  if (!forgepresence::available()) return {};
  static nfctl::Status last;
  if (!g_neuralSwitchBusy.load(std::memory_order_acquire)) last = nfctl::status(every);
  return last;
}
nfctl::Saved neuralNfSaved(const std::string &game) {
  if (!forgepresence::available()) return {};
  if (!g_neuralSwitchBusy.load(std::memory_order_acquire)) return nfctl::saved(game);
  /* the files are read here, not through nfctl::saved's kept copy, which the other thread's change may be rewriting */
  nfctl::Saved s;
  s.all = nfctl::parseSaved(nfctl::fileText(nfctl::configDir() + "/config.ini"));
  s.game = nfctl::parseGame(nfctl::fileText(nfctl::configDir() + "/games.ini"), game);
  return s;
}
/* The card of the connected 3D monitor (by its EDID), or empty: without a 3D monitor there is nothing to warn about */
std::string threeDMonitorCard() {
  for (const supported::Monitor &m : supported::all())
    if (m.edidText)
      if (const std::string p = pciDeConector(conectorConEdid(m.edidText)); !p.empty()) return p;
  return {};
}
/* «RTX 4090» for a PCI address, else the address */
std::string cardName(const std::string &pci) {
  std::string vendor, device;
  const std::string dir = "/sys/bus/pci/devices/" + pci + "/";
  if (readSmallFile(dir + "vendor", vendor) && readSmallFile(dir + "device", device)) {
    std::string n = nombrePciIds(vendor, device);
    for (const char *q : {"GeForce ", "NVIDIA "})
      if (n.rfind(q, 0) == 0) n = n.substr(std::strlen(q));
    if (!n.empty()) return n + " (" + (pci.rfind("0000:", 0) == 0 ? pci.substr(5) : pci) + ")";
  }
  return pci;
}
const KwinCardNotice &kwinCardNotice() {
  static KwinCardNotice n;
  static double at = -10.0;
  static std::string logged;
  const double now = monotonicSeconds();
  if (now - at < 2.0) return n;   /* the hub fills its rows often: sysfs and the state, every 2 s at most */
  at = now;
  n = KwinCardNotice{};
  const compositorcard::Card comp = compositorcard::compositorCard();
  n.displayPci = threeDMonitorCard();
  n.compositorPci = comp.pci;
  n.otherCard = compositorcard::shouldWarn(comp, n.displayPci);
  /* what the open viewer measured: its capture went to memory, and why */
  const auto hub = ajuste::leerEstadoHub();
  const auto ses = hub.find("sesion");
  if (ses != hub.end() && !ses->second.empty() && ses->second != "ninguna") {
    const auto est = ajuste::leerEstado();
    compositorcard::MemoryFallback m;
    if (const auto it = est.find("captura_memoria"); it != est.end() && compositorcard::memoryFallbackOf(it->second, m)) {
      n.memory = true, n.memoryReason = m.reason;
      if (m.reason == "other-card" && !m.compositorPci.empty() && !m.viewerPci.empty()) {
        n.otherCard = true;
        if (comp.source != compositorcard::Source::Wayland) n.compositorPci = m.compositorPci;
        if (n.displayPci.empty()) n.displayPci = m.viewerPci;
      }
    }
  }
  if (n.otherCard) {
    const char *desk = std::getenv("XDG_CURRENT_DESKTOP");
    if (desk && std::strstr(desk, "KDE")) n.line = compositorcard::kwinDrmDevicesLine(compositorcard::kwinDrmDevicesValue(
          n.displayPci, "/dev/dri/by-path", [](const std::string &pci) { return compositorcard::hasConnectedOutput(pci); }));
    const std::string key = n.compositorPci + " " + n.displayPci + (n.memory ? " memory" : "");
    if (key != logged) {
      logged = key;
      std::printf("[compositor] warning: the compositor composites on %s and the 3D monitor is on %s: the viewer cannot "
                  "import its frames, so capture goes through memory (slower)%s. Fix: turn the 3D monitor on before logging in%s%s\n",
                  n.compositorPci.c_str(), n.displayPci.c_str(), n.memory ? "; the open viewer already fell back to memory" : "",
                  n.line.empty() ? "" : ", or in ", n.line.empty() ? "" : (std::string(compositorcard::kwinEnvFile()) + ": " + n.line).c_str());
      std::fflush(stdout);
    }
  }
  return n;
}
/* The notice's rows: what happens, how to fix it and the line to copy */
void kwinCardRows(const std::function<void(Hud::ItemPanel, const std::string &)> &pon) {
  const KwinCardNotice &n = kwinCardNotice();
  if (n.otherCard) {
    Hud::ItemPanel w;
    w.tipo = Hud::ItemPanel::Info;
    w.rotulo = idioma::trf("KWin compone en la {} y el monitor 3D está en la {}: la captura va más lenta.",
                           {cardName(n.compositorPci), cardName(n.displayPci)});
    std::string how = n.memory ? std::string(idioma::tr("Ahora mismo la captura va por memoria.")) + " " : std::string();
    how += n.line.empty() ? idioma::tr("Para arreglarlo, enciende el monitor 3D antes de entrar en la sesión.")
                          : idioma::trf("Para arreglarlo, enciende el monitor 3D antes de entrar en la sesión, o pon esta línea en {} y vuelve a entrar.",
                                        {compositorcard::kwinEnvFile()});
    w.nota = how;
    w.ayuda = idioma::tr("KWin elige su tarjeta al entrar en la sesión y no la cambia después. El visor no puede importar los cuadros de otra tarjeta y los copia por memoria.");
    pon(w, "");
    if (!n.line.empty()) {
      Hud::ItemPanel l;
      l.tipo = Hud::ItemPanel::Linea, l.valorTexto = n.line;
      l.valor = monotonicSeconds() < g_kwinLineCopiedUntil;
      l.nota = idioma::tr(l.valor ? "Copiado" : "Copiar");
      l.ayuda = idioma::tr("La tarjeta del monitor 3D va primero; la otra sigue en la lista para que su monitor no se apague. Para deshacerlo, borra el archivo y vuelve a entrar.");
      pon(l, "kwin_card:copy");
    }
  } else if (n.memory && n.memoryReason == "format") {
    Hud::ItemPanel w;
    w.tipo = Hud::ItemPanel::Info;
    w.rotulo = idioma::tr("La captura va por memoria: esta tarjeta no sabe importar los cuadros del compositor (más lenta).");
    pon(w, "");
  }
}

/* (3.0) Rodolfo: the workshop is its own package since 3.0, and 2.6.29's updater installs only the core one, so whoever used it
   lost it on update. On a native install without it and with signs it was used (plugins::workshopUsedBefore), one notice at the
   top of Ajustes with «Instalar» (the package manager asks for the password through pkexec) and the command to copy, until it
   is installed or put aside with «Ahora no» */
static double g_workshopCmdCopiedUntil = 0;
static bool workshopNoticeDue() {
  static const bool candidate = isNativePackage() && plugins::workshopUsedBefore();
  return candidate && !plugins::inPath("spatialhub-workshop") && !fileExists(rutaAjusteOdyssey("workshop-notice-dismissed"));
}
void workshopNoticeRows(const std::function<void(Hud::ItemPanel, const std::string &)> &pon) {
  if (!workshopNoticeDue()) return;
  const pluginactions::Apart run = pluginactions::apartState("workshop");
  Hud::ItemPanel w;
  w.tipo = Hud::ItemPanel::Info;
  w.rotulo = idioma::tr("El Taller ahora es un paquete aparte");
  w.nota = run == pluginactions::Apart::Failed
               ? idioma::trf("No se pudo: mira {}", {pluginactions::installLog("workshop")})
               : std::string(idioma::tr("Venía dentro de SpatialHub y la actualización desde la 2.6 lo dejó fuera. Instálalo para volver a tenerlo; el gestor de paquetes pide tu clave."));
  w.ayuda = idioma::tr("La ventana de ajustes finos de la trama, los perfiles y la cámara (Qt).");
  pon(w, "");
  Hud::ItemPanel b;
  b.tipo = Hud::ItemPanel::Boton, b.rotulo = idioma::tr("Taller");
  b.valorTexto = idioma::tr(run == pluginactions::Apart::Running ? "Instalando…" : "Instalar");
  b.valor = run != pluginactions::Apart::Running;
  pon(b, "plugin:install:workshop");
  Hud::ItemPanel l;
  l.tipo = Hud::ItemPanel::Linea, l.valorTexto = "spatialhub plugin install-workshop";
  l.valor = monotonicSeconds() < g_workshopCmdCopiedUntil;
  l.nota = idioma::tr(l.valor ? "Copiado" : "Copiar");
  pon(l, "workshop_notice:copy");
  Hud::ItemPanel n;
  n.tipo = Hud::ItemPanel::Boton, n.rotulo = idioma::tr("No volver a avisar"), n.valorTexto = idioma::tr("Ahora no"), n.valor = true;
  pon(n, "workshop_notice:dismiss");
}

/* (3.0.8) the service is relaunching the viewer to install it (plugin_updates.h markDue) */
static bool pluginUpdateApplying(const pluginupdates::State &us, long now) {
  return us.applyingAt > 0 && now - us.applyingAt < 60 && pluginupdates::offered(us);
}
/* (3.0.8) a distribution package whose repositories do not have the new version yet: nothing to press, and no red badge */
static bool pluginUpdateWaitsForDistro(const pluginupdates::State &us) {
  return us.pkgSource == "repo" && !us.repoVersion.empty() && !versioncmp::newer(us.repoVersion, us.installed);
}
/* (3.0.8) whether the badge says «Actualización X»: only when something can be done about it */
static bool pluginUpdateBadge(const pluginupdates::State &us) {
  if (us.latest.empty()) return false;
  if (pluginupdates::canUpdate(us)) return true;
  return us.status == "newer" && !pluginUpdateWaitsForDistro(us) && pluginupdates::toolKind(us) != "decky";   /* (3.0.20) MAKO Decky's own */
}
/* (3.0.8) what an update that waits says: for a game, until it closes; for the viewer, that it comes back in a moment */
static std::string pluginDeferredNote(const pluginupdates::State &us) {
  if (us.status != "deferred") return {};
  if (us.waitsFor == "game" || us.inUseKind == "game") return idioma::tr("Se actualizará al cerrar el juego");
  if (us.waitsFor == "viewer") return idioma::tr("Se actualizará al cerrar el visor 3D");
  if (us.inUseKind == "viewer") return idioma::tr("Lo usa el visor 3D: al actualizar se cierra y vuelve en un momento");
  return idioma::trf("Se instala cuando nada lo use (ahora: {})", {us.inUse});
}
/* (3.0.20) a tool's «Actualizar» (pluginupdates::updateTool) running now: started from this panel, or its process still alive */
static bool toolJobRunning(const std::string &id, const pluginupdates::State &us) {
  return pluginactions::apartState(id) == pluginactions::Apart::Running || (us.jobPid > 0 && ::kill((pid_t)us.jobPid, 0) == 0);
}
/* (3.0.20) the Steam game whose process holds a tool's layer (`in_use` «comm (pid)»): its reaper, or 0 */
static pid_t toolHolderReaper(const pluginupdates::State &us) {
  const size_t open = us.inUse.rfind('(');
  long pid = open == std::string::npos ? 0 : std::atol(us.inUse.c_str() + open + 1);
  const std::vector<closeapply::RunningGame> games = closeapply::runningSteamGames();
  for (int depth = 0; pid > 1 && depth < 64; depth++) {
    for (const closeapply::RunningGame &g : games)
      if ((long)g.reaper == pid) return g.reaper;
    std::string stat;
    if (!plugins::readText("/proc/" + std::to_string(pid) + "/stat", &stat)) break;
    const size_t close = stat.rfind(')');
    if (close == std::string::npos) break;
    const std::vector<std::string> w = plugins::words(stat.substr(close + 1));   /* «S PPID …» */
    pid = w.size() > 1 ? std::atol(w[1].c_str()) : 0;
  }
  return 0;
}
/* (3.0.20) Rodolfo: «esas que no se autoapliquen, que solo avisen». A tool's own setting: «Avisar» (its new versions are said, with
   «Actualizar») or «No buscar»; never «Aplicar solas» */
static void toolModeRow(const std::string &id, pluginupdates::Mode mode, const std::function<void(Hud::ItemPanel, const std::string &)> &pon) {
  Hud::ItemPanel o;
  o.tipo = Hud::ItemPanel::Opciones, o.rotulo = idioma::tr("Sus actualizaciones");
  o.opciones = {idioma::tr("Avisar"), idioma::tr("No buscar")};
  o.elegido = mode == pluginupdates::Mode::Off ? 1 : 0;
  o.ayuda = idioma::tr("Las versiones nuevas de lo que no es de SpatialHub nunca se instalan solas: se avisa y se instalan al pulsar «Actualizar».");
  pon(o, "plugin:updmode3:" + id);
}
/* (3.0.20) a tool SpatialHub does not install (MAKO Renderer, gamescope, lsfg-vk…): its newer version and «Actualizar» the way it
   was installed (pluginupdates::updateTool), what it is doing, how it ended, «Volver a la anterior» when a version is kept, and its
   setting. True when the developer's link was shown */
static bool toolUpdateRows(const plugins::Item &it, const pluginupdates::State &us, pluginupdates::Mode mode, long now,
                           const std::function<void(const std::string &, const std::string &)> &note,
                           const std::function<void(const std::string &, const std::string &, const std::string &)> &copyLine,
                           const std::function<void(Hud::ItemPanel, const std::string &)> &pon) {
  const std::string &id = it.entry.id;
  const std::string kind = pluginupdates::toolKind(us);
  const std::string pkg = us.via.rfind("package:", 0) == 0 ? us.via.substr(8) : std::string();
  const bool running = toolJobRunning(id, us);
  const bool recent = !running && us.resultAt > 0 && now - us.resultAt < 3600;
  bool link = false;
  auto button = [&](const std::string &nota) {
    Hud::ItemPanel b;
    b.tipo = Hud::ItemPanel::Boton, b.rotulo = idioma::trf("Versión {} disponible", {us.latest});
    b.nota = nota;
    b.valorTexto = idioma::tr(running ? "Actualizando…" : "Actualizar");
    b.valor = !running;
    pon(b, "plugin:update:" + id);
  };
  if (mode != pluginupdates::Mode::Off) {
    if (us.status == "applied" && !kind.empty() && now - us.appliedAt < 3 * 86400 && !running) {
      note(idioma::trf("Actualizado a {}", {us.applied}), "");
    } else if (us.status == "newer" && !us.latest.empty()) {
      note(idioma::trf("Hay versión nueva: {} (tienes {})", {us.latest, us.installed}), "");
      /* what an «Actualizar» running now is doing */
      const std::string doing = !running                    ? std::string()
                                : us.jobStep == "waiting-game" ? std::string(idioma::tr("Se actualizará al cerrar el juego"))
                                : us.jobStep == "terminal"     ? std::string(idioma::tr("Sigue en la ventana de la terminal: responde allí"))
                                : us.jobStep == "download"     ? std::string(idioma::tr("Bajando la versión oficial y comprobando su SHA-256…"))
                                                               : std::string();
      const std::string failed = !recent                       ? std::string()
                                 : us.result == "failed"       ? idioma::trf("No se pudo: {}", {us.resultDetail})
                                 : us.result == "bad-checksum" ? std::string(idioma::tr("La descarga no coincide con su suma SHA-256"))
                                                               : std::string();
      if (kind == "decky") {
        note(idioma::tr("Lo instaló MAKO Decky: actualízalo desde MAKO Decky"), "");
      } else if (kind == "aur") {
        const std::string aur = pluginupdates::aurUpdateCommand(pkg);
        if (aur.empty()) {
          note(idioma::tr("No viene de los repositorios de tu distribución: actualízalo desde su página de AUR (Arch User Repository)"), "");
          copyLine(pluginupdates::aurPage(pkg), "aur:" + id, "plugin:copyaur:" + id);
        } else {
          const std::string helper = std::filesystem::path(aur.substr(0, aur.find(' '))).filename().string();
          button(!doing.empty()                    ? doing
                 : recent && us.result == "cancelled"   ? std::string(idioma::tr("No se terminó en la terminal: no se actualizó"))
                 : recent && us.result == "no-terminal" ? std::string(idioma::tr("No se pudo abrir una terminal: cópialo en una"))
                 : !failed.empty()                      ? failed
                                                        : idioma::trf("Viene de AUR (Arch User Repository): se abre una terminal con {} y ahí revisas lo que construye y das tu clave", {helper}));
          if (recent && us.result == "no-terminal") copyLine(aur, "aur:" + id, "plugin:copyaur:" + id);
        }
      } else if (kind == "official-pkg" || kind == "standalone") {
        button(!doing.empty()                  ? doing
               : recent && us.result == "cancelled" ? std::string(idioma::tr("No se dio la clave: no se actualizó"))
               : !failed.empty()                    ? failed
               : kind == "official-pkg"             ? std::string(idioma::tr("Baja el paquete oficial de su GitHub, comprueba su SHA-256 y lo instala el gestor de paquetes, que pide tu clave"))
                                                    : std::string(idioma::tr("Baja la versión oficial de su GitHub, comprueba su SHA-256 y la instala en tu carpeta, sin pedir clave")));
      } else if (kind == "repo" && pluginUpdateWaitsForDistro(us)) {
        note(idioma::trf("Tu distribución todavía no tiene la {} (sus repositorios: {}); llegará con la próxima actualización del sistema", {us.latest, us.repoVersion}), "");
      } else if (kind == "repo") {
        button(!doing.empty()                       ? doing
               : !recent                                 ? std::string(idioma::tr("Lo actualiza el gestor de paquetes de tu distribución, que pide tu clave"))
               : us.result == "cancelled"                ? std::string(idioma::tr("No se dio la clave: no se actualizó"))
               : us.result == "no-pkexec"                ? std::string(idioma::tr("Falta pkexec: cópialo en una terminal"))
                                                         : failed);
        if (recent && (us.result == "cancelled" || us.result == "no-pkexec" || us.result == "failed"))
          if (const std::string cmd = pluginupdates::packageUpgradeCommand(pluginactions::distroTag(), pkg, true); !cmd.empty()) {
            note(idioma::tr("O cópialo en una terminal:"), "");
            copyLine(cmd, "upgrade:" + id, "plugin:copyupgrade:" + id);
          }
      } else {
        note(idioma::tr("Descárgala del desarrollador"), "");
      }
      /* (3.0.20) «Cerrar y aplicar»: a Steam game holds its layer and the update waits for it */
      if (running && us.jobStep == "waiting-game" && toolHolderReaper(us) > 0) {
        Hud::ItemPanel c;
        c.tipo = Hud::ItemPanel::Boton, c.rotulo = idioma::tr("El juego usa su capa");
        c.nota = idioma::tr("Cierra el juego y actualiza al momento");
        c.valorTexto = idioma::tr("Cerrar y aplicar"), c.valor = true;
        pon(c, "plugin:closeapply:" + id);
      }
      if (!it.entry.homepage.empty()) copyLine(it.entry.homepage, "home:" + id, "plugin:copyhome:" + id), link = true;
    }
    /* the version replaced, kept as its official release */
    if (const std::string prev = pluginupdates::previousToolVersion(id); !prev.empty() && prev != us.installed && !us.installed.empty()) {
      Hud::ItemPanel b;
      b.tipo = Hud::ItemPanel::Boton;
      b.rotulo = versioncmp::newer(prev, us.installed) ? idioma::trf("Volver a la {}", {prev}) : idioma::trf("Volver a la anterior ({})", {prev});
      b.valorTexto = idioma::tr(running ? "Actualizando…" : "Volver");
      b.valor = !running;
      pon(b, "plugin:rollback:" + id);
    }
  }
  toolModeRow(id, mode, pon);
  return link;
}
/* (3.0.2) «Preguntar» (plugin_updates.h): a plugin with a newer version fetched and checked gets one line at the top of Ajustes with
   «Actualizar», until it is installed or the setting changes. «Aplicar solas» needs none: its notice comes once it is installed */
static void pluginUpdateNoticeRows(const std::function<void(Hud::ItemPanel, const std::string &)> &pon) {
  const std::map<std::string, plugins::Choice> chosen = plugins::choices();
  for (const plugins::Installed &in : plugins::installed()) {
    if (!in.user) continue;
    const std::string &id = in.manifest.id;
    if (pluginupdates::modeFor(chosen, id) != pluginupdates::Mode::Ask) continue;
    const pluginupdates::State us = pluginupdates::readState(id);
    if (!pluginupdates::offered(us) || us.latest.empty() || !versioncmp::newer(us.latest, in.manifest.version)) continue;
    const pluginactions::Apart run = pluginactions::apartState(id);
    Hud::ItemPanel b;
    b.tipo = Hud::ItemPanel::Boton, b.rotulo = idioma::trf("Complemento {}: versión {}", {id, us.latest});
    const bool working = run == pluginactions::Apart::Running || pluginUpdateApplying(us, (long)::time(nullptr));
    b.nota = pluginDeferredNote(us);
    b.valorTexto = idioma::tr(working ? "Actualizando…" : "Actualizar");
    b.valor = !working;
    pon(b, "plugin:update:" + id);
  }
  /* (3.0.20) a tool SpatialHub does not install with a newer version it can update («Aplicar solas» or «Preguntar» alike: they only
     say it): one line, «Actualizar» runs it the way it was installed */
  const std::vector<plugins::Installed> inst = plugins::installed();
  for (const plugins::Item &it : plugins::catalogue(inst, plugins::Facts{}, chosen)) {
    const pluginupdates::Source src = pluginupdates::sourceOf(it);
    if (src.installable || src.repo.empty() || pluginupdates::modeFor(chosen, it.entry.id) == pluginupdates::Mode::Off) continue;
    const pluginupdates::State us = pluginupdates::readState(it.entry.id);
    const std::string kind = pluginupdates::toolKind(us);
    if (us.status != "newer" || us.latest.empty() || kind.empty() || kind == "decky" || (kind == "repo" && pluginUpdateWaitsForDistro(us)) ||
        (kind == "aur" && pluginupdates::aurCommand(us.via.substr(8)).empty()))
      continue;
    const bool working = toolJobRunning(it.entry.id, us);
    Hud::ItemPanel b;
    b.tipo = Hud::ItemPanel::Boton, b.rotulo = idioma::trf("{}: versión {}", {idioma::tr(it.entry.name.c_str()), us.latest});
    b.nota = working && us.jobStep == "waiting-game" ? std::string(idioma::tr("Se actualizará al cerrar el juego"))
             : working && us.jobStep == "terminal"   ? std::string(idioma::tr("Sigue en la ventana de la terminal: responde allí"))
             : kind == "aur"                         ? std::string(idioma::tr("Se abre una terminal para tu ayudante de AUR (Arch User Repository)"))
                                                     : std::string();
    b.valorTexto = idioma::tr(working ? "Actualizando…" : "Actualizar");
    b.valor = !working;
    pon(b, "plugin:update:" + it.entry.id);
  }
}

/* (3.0.22) a camera's name as its driver says it, «HP 320 FHD Webcam: HP 320 FHD W»: the part before the colon when the
   rest repeats it */
static std::string headCameraName(const std::string &driver) {
  const size_t colon = driver.find(':');
  if (colon == std::string::npos) return driver;
  std::string first = driver.substr(0, colon), rest = driver.substr(colon + 1);
  while (!rest.empty() && rest.front() == ' ') rest.erase(0, 1);
  return !rest.empty() && first.compare(0, rest.size(), rest) == 0 ? first : driver;
}

/* (3.0.56) nvidia-smi on a thread of its own: once a second while Ajustes keeps asking (it stops 3 s after the last ask), and the panel
   reads the last answer at once. Each card: name, use %, memory used and total (MiB), temperature. `ready`: it has answered once */
struct NvidiaCards {
  std::mutex m;
  std::vector<std::vector<std::string>> cards;
  bool ready = false, came = false, running = false;
  double asked = 0.0;
};
NvidiaCards &nvidiaCardsState() {
  static NvidiaCards n;
  return n;
}
double nvidiaNow() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
std::vector<std::vector<std::string>> nvidiaAsk() {
  std::vector<std::vector<std::string>> out;
  if (FILE *f = ::popen("nvidia-smi --query-gpu=name,utilization.gpu,memory.used,memory.total,temperature.gpu "
                        "--format=csv,noheader,nounits 2>/dev/null", "r")) {
    char linea[256];
    while (std::fgets(linea, sizeof linea, f)) {
      std::vector<std::string> c;
      std::string campo;
      for (const char *q = linea; *q; q++) {
        if (*q == ',' || *q == '\n') {
          c.push_back(strTrim(campo));
          campo.clear();
        } else {
          campo += *q;
        }
      }
      if (c.size() >= 5) out.push_back(std::move(c));
    }
    ::pclose(f);
  }
  return out;
}
std::vector<std::vector<std::string>> nvidiaCards(bool *ready) {
  NvidiaCards &n = nvidiaCardsState();
  const std::lock_guard<std::mutex> lock(n.m);
  n.asked = nvidiaNow();
  if (!n.running) {
    n.running = true;
    std::thread([] {
      NvidiaCards &n = nvidiaCardsState();
      for (;;) {
        std::vector<std::vector<std::string>> cards = nvidiaAsk();
        {
          const std::lock_guard<std::mutex> lock(n.m);
          n.came = n.came || !n.ready;   /* the first answer; later figures come with the usual refill */
          n.cards = std::move(cards), n.ready = true;
          if (nvidiaNow() - n.asked > 3.0) {
            n.running = false;
            return;
          }
        }
        std::this_thread::sleep_for(std::chrono::seconds(1));
      }
    }).detach();
  }
  if (ready) *ready = n.ready;
  return n.cards;
}
void filasRendimiento(Hud::State &st, const Valores &v, std::vector<std::string> &ids) {
  auto pon = [&](Hud::ItemPanel it, const std::string &id) {
    st.items.push_back(std::move(it));
    ids.push_back(id);
  };
  markSection(st, settingssections::Plugins);   /* (3.0.30) the notices of plugins go with Complementos */
  workshopNoticeRows(pon);   /* (3.0) the workshop left out by an update from 2.6.x, first in Ajustes */
  pluginUpdateNoticeRows(pon);   /* (3.0.2) a plugin update to accept («Preguntar») */
  markSection(st, settingssections::Display);
  /* Performance (v0.86): what the viewer tells in its `estado` (twice per second) and what nvidia-smi says of the cards. It
     is filled in again every second while in sight. */
  auto fila = [&](const std::string &que, const std::string &cuanto) {
    Hud::ItemPanel f;
    f.tipo = Hud::ItemPanel::Fila, f.rotulo = que, f.valorTexto = cuanto;
    pon(f, "");
  };
  Hud::ItemPanel s;
  s.tipo = Hud::ItemPanel::Seccion, s.rotulo = idioma::tr("VISOR 3D");
  if (!st.sin3D) pon(s, "");
  const auto hub = ajuste::leerEstadoHub();
  const auto ses = hub.find("sesion");
  const bool abierta = ses != hub.end() && !ses->second.empty() && ses->second != "ninguna" && ses->second != "full3d";
  const auto activity = hub.find("runtime_activity");
  if (activity != hub.end()) {
    std::string label;
    if (activity->second == "full3d") label = "Full 3D";
    else if (activity->second == "desktop") label = idioma::tr("Escritorio");
    else if (activity->second == "game") label = idioma::tr("Juego");
    else if (activity->second == "video") {
      label = idioma::tr("Vídeo");
      auto viewer = ajuste::leerEstado();
      const auto pid = hub.find("runtime_viewer_pid");
      if (pid != hub.end() && viewer["viewer_pid"] == pid->second && viewer["video_profile"] == "youtube") label = "YouTube";
    }
    else if (activity->second == "idle") label = idioma::tr("Ninguna");
    const auto output = hub.find("runtime_output");
    if (!label.empty()) {
      if (output != hub.end() && !output->second.empty()) label += " · " + output->second;
      fila(idioma::tr("Sesión del runtime"), label);
    }
  }
  if (st.sin3D) {
  } else if (!abierta && activity == hub.end()) {
    Hud::ItemPanel n;
    n.tipo = Hud::ItemPanel::Nota, n.rotulo = idioma::tr("No hay ningún vídeo ni juego en 3D ahora mismo.");
    pon(n, "");
  } else if (abierta) {
    const auto e = ajuste::leerEstado();
    auto de = [&](const char *k) {
      const auto it = e.find(k);
      return it == e.end() ? std::string("-") : it->second;
    };
    std::string fps = de("fps"), ms = de("mapa_ms"), modelo = de("modelo");
    for (char &c : fps) if (c == '.') c = idioma::decimal();
    for (char &c : ms) if (c == '.') c = idioma::decimal();
    const size_t barra = modelo.rfind('/');
    if (barra != std::string::npos) modelo = modelo.substr(barra + 1);
    fila(idioma::tr("Cuadros por segundo"), fps);
    const bool conv = de("conversor") == "puesto";
    fila(idioma::tr("Conversor de relieve"), conv ? idioma::trf("puesto · {} ms por mapa", {ms}) : std::string(idioma::tr("apagado")));
    /* (v1.13) DLSS's depth: if it arrives, the network is not used («que aparezca aqui que se esta procesando
       con DLSS», Rodolfo). `prof_juego` is «1920x1080 D32_SFLOAT, Z invertida»: here only the measure */
    std::string pj = de("prof_juego");
    const bool dlss = conv && pj != "-" && !pj.empty();
    if (conv) fila(idioma::tr("Red de profundidad"), dlss ? std::string(idioma::tr("sin usar: la profundidad viene del juego"))
                                                          : modelo + " · " + de("tarjeta"));
    if (dlss) {
      const size_t esp = pj.find(' ');
      if (esp != std::string::npos) pj = pj.substr(0, esp);
      const size_t x = pj.find('x');
      if (x != std::string::npos) pj = pj.substr(0, x) + " × " + pj.substr(x + 1);
      auto coma = [](std::string t) {
        for (char &c : t) if (c == '.') c = idioma::decimal();
        return t;
      };
      fila(idioma::tr("Profundidad del juego"), idioma::trf("Nativa · {} (la resolución interna)", {pj}));
      fila(idioma::tr("FPS del juego"), coma(de("fps_juego")));
      fila(idioma::tr("FPS de la capa"), coma(de("fps_capa")));
      const std::string hud = de("hud_juego");
      fila(idioma::tr("HUD del juego"), hud != "-" ? idioma::trf("en el plano de la pantalla · {} % de la imagen", {coma(hud)})
                                                   : std::string(idioma::tr("no se encontró su capa")));
    }
    /* (3.0.22) which camera, and when a webcam stands in for the monitor's because that one does not answer, said */
    const bool trackingOpen = de("facetracking") == "abierto";
    const std::string cameraName = de("camara");
    const std::string cameraNote = de("camara_nota");
    fila(idioma::tr("Cámara"), trackingOpen || de("camara_sin_calibrar") == "si"
                                   ? (trackingOpen && cameraName != "-" && !cameraName.empty() ? headCameraName(cameraName) + " · " : std::string()) +
                                         idioma::tr(cameraNote.c_str())
                                   : std::string(idioma::tr("sin abrir")));
    if (trackingOpen && de("camara_respaldo") != "-" && !de("camara_respaldo").empty())
      fila(idioma::tr("Cámara del monitor"), idioma::trf("No responde: la webcam «{}» sigue tu cabeza en su lugar", {headCameraName(cameraName)}));
    if (camhang::hungNow())   /* (3.0.56) no webcam takes its place on a monitor with a lens */
      fila(idioma::tr("Cámara del monitor"), idioma::tr("La cámara del monitor no responde: apágalo y enciéndelo para recuperarla"));
  }
  /* (v1.16) the depth network is no longer repeated here: it goes in the 3D tab, with its checkboxes */
  markSection(st, settingssections::Offload);   /* (3.0.30) the cards, with what Offload moves between them */
  kwinCardRows(pon);   /* (2.6.20) KWin on the other card: only when it is */
}

static void offloadCardFigures(std::vector<Hud::ItemPanel> &rows) {
  auto add = [&](const std::string &name, const std::string &value) {
    Hud::ItemPanel row;
    row.tipo = Hud::ItemPanel::Fila, row.rotulo = name, row.valorTexto = value;
    rows.push_back(std::move(row));
  };
  const size_t start = rows.size();
  /* (3.0.56) nvidia-smi's figures, asked on a thread of its own (it took ~24 ms, and Ajustes' list fills again every 1–5 s) */
  bool cardsReady = false;
  for (const std::vector<std::string> &c : nvidiaCards(&cardsReady)) {
    std::string nombre = c[0];
    if (nombre.rfind("NVIDIA GeForce ", 0) == 0) nombre = nombre.substr(15);
    char txt[128];
    std::snprintf(txt, sizeof txt, "%s %% · %.1f / %.0f GB · %.0f °C", c[1].c_str(), std::atof(c[2].c_str()) / 1024.0,
                  std::atof(c[3].c_str()) / 1024.0, std::atof(c[4].c_str()));
    std::string t = txt;
    for (char &ch : t) if (ch == '.') ch = idioma::decimal();
    add(nombre, t);
  }
  /* (v1.16) and AMD's, from what amdgpu tells in sysfs (with ROCm the network can go on them too) */
  for (const TarjetaAmd &t : tarjetasAmd()) {
    std::string txt = t.ocupada >= 0 ? std::to_string(t.ocupada) + " %" : std::string("—");
    if (t.usadaMiB >= 0 && t.totalMiB > 0) {
      char b[64];
      std::snprintf(b, sizeof b, " · %.1f / %.0f GB", t.usadaMiB / 1024.0, t.totalMiB / 1024.0);
      txt += b;
    }
    if (t.tempC >= 0.0) {
      char b[32];
      std::snprintf(b, sizeof b, " · %.0f °C", t.tempC);
      txt += b;
    }
    for (char &ch : txt) if (ch == '.') ch = idioma::decimal();
    add(t.nombre, txt);
  }
  if (rows.size() == start && cardsReady) {
    Hud::ItemPanel n;
    n.tipo = Hud::ItemPanel::Nota, n.rotulo = idioma::tr("Ni nvidia-smi ni amdgpu dieron datos de las tarjetas.");
    rows.push_back(std::move(n));
  }
}
}  // namespace

/* ---- the Integraciones tab (v1.15) ------------------------------------------------------------------------- */
/* (3.0.6) `loaded` and `now`: the game's pairs (option_conflicts.h); without them, those of the executable's frame generation */
void filasPerfilMako(Hud::State &st, std::vector<std::string> &ids, const std::string &exe, const std::string &deJuego,
                     const optconflict::State *loaded = nullptr, const optconflict::State *now = nullptr);
/* (3.0.12) a game's frame-generation model (its own or the games' default) and, with Weft, Weft's rows */
static void filasModeloJuego(Hud::State &st, std::vector<std::string> &ids, const std::string &exe, const optconflict::State *loaded,
                             const optconflict::State *now, bool viewerOnly);
static bool aplicarFgJuego(const std::string &what, int sub, const std::vector<Juego> &juegos, std::string *aviso);
static std::string appidOfExe(const std::string &exe);   /* (3.2.18) */
static std::string fgScreenKey();
static std::string fgModelName(fgdefaults::Model m, bool full);

static fgmenu::Choices fgChoices() {
  const bool layer = mako::instalado();
  return {layer, mako::generadorInstalado(), layer && !mako::dllLossless().empty()};
}

static bool gameGeneratorAvailable() {
  return mako::instalado() && (mako::generadorInstalado() || !mako::dllLossless().empty());
}
/* (2.6.25) see preferencias.h. A second card named by hand with Neural Forge's trial left on (what `nf_offload = 1` always
   wrote) is Automatic where the layer has the trial, as it does the same there; without the trial it is the round trip */
int nfSecondCardOption(const launchdecision::NfInput &in) {
  using launchdecision::NfMode;
  if (in.mode == NfMode::Auto) return 0;
  if (in.mode == NfMode::GameCard) return 1;
  if (in.mode == NfMode::SecondShows) return 3;
  return !in.keepOnSecond && in.layer.known && in.layer.trial ? 0 : 2;
}
void nfSecondCardRows(const NfSecondCard &c, Hud::ItemPanel &choice, Hud::ItemPanel &comes) {
  using namespace launchdecision;
  const NfDecision d = nfSecondCard(c.in);
  const NfLayer &layer = c.in.layer;
  choice = Hud::ItemPanel{};
  choice.tipo = Hud::ItemPanel::Opciones, choice.rotulo = idioma::tr("Neural Forge procesa en"), choice.propio = c.own;
  choice.opciones = {idioma::tr("Automática"), c.gameCard, idioma::trf("{} · ida y vuelta", {c.secondCard}),
                     idioma::trf("{} · la muestra ella", {c.secondCard})};
  choice.elegido = nfSecondCardOption(c.in);
  const bool trial = layer.known && layer.trial;
  choice.ayudas.push_back(trial ? idioma::trf("Neural Forge arranca el modelo en la {}, lo prueba unos segundos en la {} y lo deja en la que dé más cuadros hasta cerrar el juego. Cada cambio son como un segundo de cuadros sin modelo.",
                                              {c.secondCard, c.gameCard})
                          : layer.known ? std::string(idioma::tr("Este Neural Forge no compara las dos tarjetas (lo hace desde la 4.7.0), así que no hay nada automático: el modelo se queda en la tarjeta del juego, lo más seguro, sin cruces ni retoque tarde."))
                                        : std::string(idioma::tr("No se encontró la capa de Neural Forge para saber si compara las dos tarjetas: el modelo se queda en la tarjeta del juego, lo más seguro.")));
  choice.ayudas.push_back(idioma::tr("La misma del juego: sin cruces entre tarjetas ni retraso. El modelo le quita tiempo de cuadro al juego."));
  const bool noSecond = layer.known && !layer.offload;
  choice.ayudas.push_back(noSecond ? std::string(idioma::tr("Este Neural Forge no sabe usar una segunda tarjeta."))
                                   : idioma::trf("El modelo siempre en la {} ({}), aunque vaya más lenta. Antes o después de DLSS solo vuelve el retoque, que se aplica al cuadro siguiente: va un cuadro tarde y nada se muestra más tarde. En el fotograma terminado el cuadro entero va y vuelve por la memoria del equipo y se muestra un cuadro más tarde. El juego espera la respuesta: una segunda tarjeta lenta le baja los cuadros.",
                                                 {c.secondCard, c.link}));
  const bool noShows = noSecond || (layer.known && !layer.secondPresent);
  choice.ayudas.push_back(noShows ? std::string(idioma::tr("Este Neural Forge no trae «Second GPU shows the frame» (llega con la 4.7.0)."))
                          : !c.steamGame ? std::string(idioma::tr("Neural Forge guarda este ajuste por juego de Steam: para este juego, ponlo en su ventana."))
                                         : idioma::trf("Solo ida: la {} corre el modelo y presenta el cuadro ella misma. Nada vuelve y el juego no espera; si no da abasto se saltan cuadros. Pide «Dónde actúa: Fotograma terminado» y que el escritorio dibuje la ventana del juego en la {}; si no, Neural Forge sigue con ida y vuelta. El V-Sync del juego deja de limitarlo (ponle un límite de FPS) y Reflex no hace nada. Vale al volver a abrir el juego.",
                                                       {c.secondCard, c.secondCard}));
  /* in grey what cannot be chosen; what is already chosen stays in sight, with its why */
  choice.estadosOpc = {0, 0, noSecond && choice.elegido != 2 ? 2 : 0, (noShows || !c.steamGame) && choice.elegido != 3 ? 2 : 0};

  /* what comes of it, with where the model acts («Dónde actúa», Efectos › Renderizado neuronal) */
  static const char *const kPlacements[4] = {"Auto", "Antes de DLSS", "Después de DLSS", "Fotograma terminado"};
  comes = Hud::ItemPanel{};
  comes.tipo = Hud::ItemPanel::Info, comes.rotulo = idioma::trf("Con «{}»", {idioma::tr(kPlacements[(int)c.in.placement])});
  std::string says;
  switch (d.applied) {
    case NfApplied::GameCard:
      says = d.notes & kNfNoTrial ? (layer.known ? idioma::tr("Este Neural Forge no compara las tarjetas: el modelo se queda en la del juego")
                                                 : idioma::tr("No se sabe si este Neural Forge compara las tarjetas: el modelo se queda en la del juego"))
             : d.notes & kNfAfterDlssStays ? idioma::tr("Después de DLSS, este Neural Forge deja el modelo en la tarjeta del juego")
             : d.notes & kNfNotInLayer ? idioma::tr("Este Neural Forge no usa una segunda tarjeta: el modelo se queda en la del juego")
                                       : idioma::tr("El modelo corre en la tarjeta del juego");
      break;
    case NfApplied::ByGame: says = idioma::trf("{}: con DLSS, el retoque va un cuadro tarde; sin DLSS, el cuadro va y vuelve", {c.secondCard}); break;
    case NfApplied::EditLate: says = idioma::trf("{}: el retoque se aplica al cuadro siguiente; nada se muestra más tarde", {c.secondCard}); break;
    case NfApplied::RoundTrip: says = idioma::trf("{}: cada cuadro va y vuelve, y se muestra un cuadro más tarde", {c.secondCard}); break;
    case NfApplied::SecondShows: says = idioma::trf("{} corre el modelo y muestra el cuadro: un solo cruce, nada vuelve", {c.secondCard}); break;
  }
  /* why «shows it itself» is not what happens goes first: a long line is cut at its end */
  std::string why, help;
  if (d.secondPresent && (d.notes & kNfNotInLayer)) why = idioma::tr("Este Neural Forge no trae ese modo");
  else if (d.notes & kNfNeedsFinishedFrame) {
    why = idioma::tr("Para que la muestre ella hace falta «Fotograma terminado»");
    help = idioma::tr("Elige «Fotograma terminado» en Efectos › Renderizado neuronal › «Dónde actúa». Con el modelo antes o después de DLSS, Neural Forge usa la segunda tarjeta con ida y vuelta.");
  } else if (d.notes & kNfDesktopOnOtherCard) {
    why = idioma::trf("El escritorio dibuja en la {}: la {} no puede mostrar la ventana", {c.desktopCard, c.secondCard});
    help = idioma::trf("Solo puede mostrar la ventana del juego la tarjeta en la que dibuja el escritorio ({}). Si eliges la {} en «Tarjeta del juego», la segunda de Neural Forge pasa a ser la {} y sí puede. Mientras tanto, Neural Forge sigue con ida y vuelta.",
                       {c.desktopCard, c.secondCard, c.desktopCard});
  }
  comes.nota = why.empty() ? says : why + " · " + says;
  if (d.notes & kNfTrialMayReturn) comes.nota += " · " + std::string(idioma::tr("Neural Forge la compara con la del juego y deja el modelo en la más rápida"));
  if (d.notes & kNfGamescopeUnmeasured) comes.nota += " · " + std::string(idioma::tr("dentro de gamescope no está medido"));
  if (!c.live.empty()) comes.nota = idioma::trf("Ahora: {}", {c.live}) + " · " + comes.nota;
  comes.ayuda = help.empty() ? comes.nota : help;
}

namespace {
std::string g_integJuego;     /* the game whose integrations are shown (empty = everybody's) */
static bool windowsSupport = false;
bool g_integFromGames = false; /* (v1.77) it was opened from a cover's gear */
int g_pestanaPedida = -1;
bool g_browser = false;   /* (v1.88) see takeBrowser() */
std::string g_monitorKey; /* (v1.89) the monitor the panel is on, for what is kept for each one */
double g_copiadoHasta = 0.0;  /* the line just copied: its button says «Copiado» */
struct {
  std::string ticket, notice;
  double nextCheck = 0.0, until = 0.0;
} recenterFeedback;
struct Edicion {
  std::string id, texto;      /* id = "integ:<key>" */
  size_t cursor = 0;
  bool todo = false;          /* all marked */
} g_edit;

/* (3.0.6) options that break each other (option_conflicts.h). Rodolfo: «si una opción rompe otra no permitas su selección». The
   reason a value cannot be chosen now, translated (empty: it can) */
std::string conflictWhy(const optconflict::State &s, optconflict::Opt o) {
  const optconflict::Verdict v = optconflict::check(s, o);
  return v.allowed ? std::string() : std::string(idioma::tr(v.reason));
}
/* (3.0.6) legacy mode as serve.conf asks for it (the switch of the settings window, `ctl legacy`): the viewer moves no weave number
   but relief and support while it is on (vkview.cpp aplicarAjuste) */
bool legacyOn() {
  const auto conf = ajuste::leerServeConf();
  const auto it = conf.find("legado");
  return it != conf.end() && si(it->second, false);
}
std::string weaveTuningWhy() {
  return conflictWhy(optconflict::State().set(optconflict::kLegacy, legacyOn()), optconflict::kWeaveTuning);
}
/* why `o` is inactive in a file that had it on together with what breaks it (resolve kept the other side) */
std::string conflictInactive(const optconflict::State &loaded, const optconflict::State &resolved, optconflict::Opt o) {
  if (!loaded[o] || resolved[o]) return std::string();
  return idioma::trf("Inactiva: {}", {conflictWhy(resolved, o)});
}
/* the notice of a file's clashing pairs: once per scope and pair (a line «scope id» in the state directory), in the footer */
std::string g_conflictNotice;
void noteClashes(const std::string &scope, const std::vector<optconflict::Clash> &clashes, const optconflict::State &resolved) {
  std::vector<const optconflict::Clash *> fresh;
  for (const optconflict::Clash &c : clashes)
    if (c.rule->kind == optconflict::kExcludes || c.inactive == optconflict::kLegacyCard) fresh.push_back(&c);   /* a need is said on its row: no notice */
  if (fresh.empty()) return;
  const std::string path = rutaEstadoOdyssey("option-conflicts");
  std::string seen;
  readSmallFile(path, seen);
  std::string add;
  for (const optconflict::Clash *c : fresh) {
    const std::string line = scope + " " + c->rule->id + "\n";
    if (("\n" + seen).find("\n" + line) != std::string::npos || add.find(line) != std::string::npos) continue;
    add += line;
    /* what is not a choice (lsfg-vk by hand) has no verdict: the rule's own words */
    std::string why = conflictWhy(resolved, c->inactive);
    if (why.empty()) why = idioma::tr(c->inactive == c->rule->a ? c->rule->whyA : c->rule->whyB);
    g_conflictNotice = idioma::trf("Opción inactiva: {}. {}", {idioma::tr(optconflict::labelOf(c->inactive)), why});
    std::printf("[conflicts] %s: %s inactive, %s kept (%s)\n", scope.c_str(), optconflict::nameOf(c->inactive), optconflict::nameOf(c->kept), c->rule->id);
  }
  if (add.empty()) return;
  std::fflush(stdout);
  if (FILE *f = std::fopen(path.c_str(), "ae")) {
    std::fputs(add.c_str(), f);
    std::fclose(f);
  }
}
/* a game's pairs as its files say them and as they stay (the inactive side off), noting the clashes once */
std::pair<optconflict::State, optconflict::State> gameConflicts(const integ::Estado &e, const std::string &app) {
  optconflict::State loaded = optconflict::gameState(e, app), resolved = loaded;
  if (!app.empty()) {
    const std::vector<optconflict::Clash> clashes = optconflict::resolve(resolved);
    noteClashes("game:" + app, clashes, resolved);
  }
  return {loaded, resolved};
}

double ahoraSeg() {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (double)ts.tv_sec + 1e-9 * (double)ts.tv_nsec;
}

std::vector<std::string> idsDe(const std::vector<Juego> &juegos) {
  std::vector<std::string> ids;
  for (const Juego &j : juegos) ids.push_back(j.id);
  return ids;
}

std::string nombreDeJuego(const std::vector<Juego> &juegos, const std::string &app);

/* (v1.86) a cross that gives something of a game back to everybody's: the first click arms it for 12 s and the second one does it */
std::string g_resetWhat;
long g_resetUntil = 0;
bool armedReset(const std::string &what) { return g_resetWhat == what && (long)std::time(nullptr) < g_resetUntil; }
bool armReset(const std::string &what, std::string *aviso) {
  const bool armed = armedReset(what);
  g_resetWhat = armed ? std::string() : what, g_resetUntil = armed ? 0 : (long)std::time(nullptr) + 12;
  if (!armed && aviso) *aviso = idioma::tr("¿seguro? pica otra vez en los próximos 12 segundos");
  return armed;
}

/* what is said in the footer after saving a change */
std::string dichoDe(const integ::Resultado &r) {
  std::string said;
  if (!r.ok) said = idioma::trf("guardado, pero no se pudo escribir en Steam: {}", {r.error});
  else if (r.escritos == 1) said = idioma::tr("guardado y escrito en Steam");
  else if (r.escritos > 1) said = idioma::trf("guardado y escrito en Steam: {} juegos", {std::to_string(r.escritos)});
  else if (r.pendientes > 0 && r.steamAbierto) said = idioma::tr("guardado · Steam está abierto: se escribe en cuanto lo cierres");
  else said = idioma::tr("guardado");
  /* (1.98) and the other stores' games, in their own files */
  auto names = [](const std::vector<int> &v) {
    std::string n;
    for (int t : v) n += std::string(n.empty() ? "" : ", ") + stores::info(t).name;
    return n;
  };
  if (!r.storesError.empty()) said += " · " + idioma::trf("no se pudo escribir en su tienda: {}", {r.storesError});
  if (r.storesWritten > 0) said += " · " + idioma::trf("escrito en {}", {names(r.storesWrittenIn)});
  if (r.storesPending > 0 && !r.storesWaiting.empty()) said += " · " + idioma::trf("{} está abierto: se escribe en cuanto lo cierres", {names(r.storesWaiting)});
  return said;
}

/* changes a key (in all or in the set game) and takes it to Steam */
/* (v1.18) the lists of what the user adds (ownlist.h) and what was detected on clicking «Detectar» */
/* the parameters' was once in the state; the other lists never were */
std::string ownPath(ownlist::Kind k) { return k == ownlist::kVariables ? rutaAjusteOdyssey("integraciones-propias") : rutaConfigOdyssey(ownlist::about(k).file); }
std::vector<std::string> readOwn(ownlist::Kind k) {
  std::string t;
  readSmallFile(ownPath(k), t);
  return ownlist::fromText(k, t);
}
bool saveOwn(ownlist::Kind k, const std::vector<std::string> &v) {
  const std::string r = ownPath(k);
  FILE *f = std::fopen((r + ".nuevo").c_str(), "we");
  if (!f) return false;
  const std::string t = ownlist::toText(k, v);
  const bool ok = std::fwrite(t.data(), 1, t.size(), f) == t.size();
  return std::fclose(f) == 0 && ok && std::rename((r + ".nuevo").c_str(), r.c_str()) == 0;
}
bool g_integDetectado = false;   /* «Detectar» was already clicked: the list of what was found comes out */
/* (v1.18) the bug report's page (informe.h): open it takes the Ajustes tab. What is collected is read once on opening it
   (and with «Volver a leer»): the log is not consulted on each repaint */
bool g_informe = false;
informe::Datos g_informeDatos;
std::string g_informeDiag;
/* (3.0.14) the game capture (report_capture.h): run apart by `spatialhub report capture --out PATH` (it waits a second on the game and
   a few on eu-stack: not in the panel's thread); its file once written, and when it was asked for */
std::string g_captureAsked, g_captureFile;
long g_captureSince = 0;
/* (v1.18) going back to an earlier version from that page: two clicks in a row, like the uninstaller */
int g_volverCual = 0;
long g_volverHasta = 0;
/* (3.0.56) a game Smoke saw die (crash_report.h), on the report's page; and its draft once the user said yes */
crashreport::Record g_crash;
bool g_crashDraft = false;
crashreport::Draft g_crashDraftData;

/* (v1.18) a 16:9 resolution in its 16:10 version (the same width, taller: 2560x1440 -> 2560x1600) or the other way round;
   the others (4:3's QXGA) stay. Rodolfo: «en monitores con escala de CRT 4:3 tambien pon un boton para convertir
   resoluciones [de] juegos en 16:9 a resolucion 16:10 [...] lo obligo a hacer el output a 2560 x 1600, me gusta que se vea
   mas largo pero dar stretch lo alarga mucho en la pantalla, en fit lo deja con barritas negras mas pequeñas» */
static std::string medidaA(const std::string &m, bool a1610) {
  int w = 0, h = 0;
  if (std::sscanf(m.c_str(), "%dx%d", &w, &h) != 2 || w <= 0 || h <= 0) return m;
  if (a1610 && h * 16 == w * 9) return std::to_string(w) + "x" + std::to_string(w * 10 / 16);
  if (!a1610 && h * 16 == w * 10) return std::to_string(w) + "x" + std::to_string(w * 9 / 16);
  return m;
}
static bool es1610(const std::string &m) {
  int w = 0, h = 0;
  return std::sscanf(m.c_str(), "%dx%d", &w, &h) == 2 && w > 0 && h * 16 == w * 10;
}

/* ---- (v1.86) the sizes, for RESOLUCIÓN. Rodolfo: «que las opciones de resolucion sean lo mas sencillas posibles» ---- */
static bool sizeOf(const std::string &m, int &w, int &h) { return std::sscanf(m.c_str(), "%dx%d", &w, &h) == 2 && w > 0 && h > 0; }
static bool sameShape(const std::string &a, const std::string &b) {
  int aw = 0, ah = 0, bw = 0, bh = 0;
  if (!sizeOf(a, aw, ah) || !sizeOf(b, bw, bh)) return false;
  return std::fabs((double)aw / ah - (double)bw / bh) < 0.02;
}
/* the usual abbreviation (the 16:10 version has its 16:9's), or the numbers */
static std::string sizeName(const std::string &m) {
  for (const integ::Resolucion &x : integ::resoluciones())
    if (m == x.medida || medidaA(m, false) == x.medida) return x.abrev;
  std::string t = m;
  if (const size_t x = t.find('x'); x != std::string::npos) t.replace(x, 1, "×");
  return t.empty() ? std::string("—") : t;
}
static std::string sizeText(const std::string &m) {
  std::string t = m;
  if (const size_t x = t.find('x'); x != std::string::npos) t.replace(x, 1, " × ");
  return t;
}
static const std::vector<pantallas::Pantalla> &seenScreens();   /* further down */
static const pantallas::Pantalla *chosenScreen();
std::vector<std::pair<std::string, std::pair<int, int>>> g_modes;   /* each screen's, as the system has it */
static gsmode::Size modeOf(const std::string &connector) {
  for (const auto &m : g_modes)
    if (m.first == connector) return {m.second.first, m.second.second};
  return {};
}
static std::string textOf(gsmode::Size s) { return std::to_string(s.w) + "x" + std::to_string(s.h); }
/* a connected screen's: the one of its EDID and, if it has a bigger one of the same shape (a CRT), the biggest */
static std::vector<std::string> sizesOfScreen(const pantallas::Pantalla &p) {
  std::vector<std::string> v;
  if (p.ancho <= 0 || p.alto <= 0) return v;
  const std::string own = std::to_string(p.ancho) + "x" + std::to_string(p.alto);
  if (const gsmode::Size now = modeOf(p.conector); now.valid() && textOf(now) != own) {   /* (v1.92) the one the system has it in, and the others of its shape */
    v.push_back(textOf(now));
    if (!sameShape(textOf(now), own)) return v;
  }
  v.push_back(own);
  std::error_code ec;
  std::string biggest = own;
  for (const auto &d : std::filesystem::directory_iterator("/sys/class/drm", ec)) {
    const std::string n = d.path().filename().string();
    const size_t dash = n.find('-');
    std::string modes;
    if (dash == std::string::npos || n.substr(dash + 1) != p.conector || !readSmallFile(d.path().string() + "/modes", modes)) continue;
    std::istringstream in(modes);
    std::string m;
    int w = 0, h = 0, bw = 0, bh = 0;
    while (in >> m)
      if (sizeOf(m, w, h) && sizeOf(biggest, bw, bh) && w > bw && sameShape(m, own)) biggest = std::to_string(w) + "x" + std::to_string(h);
  }
  if (biggest != own) v.push_back(biggest);
  return v;
}
/* (v1.91) the screen the hub is on, if it is 4:3 (a CRT): its size. Rodolfo: «ajusta las opciones de resolucion que se le muestran al crt en
   gamescope a las proporciones del monitor, porque se mantienen igual sin importar la proporcion».
   (v1.92) And: «proporcion de este monitor en un crt siempre es la del sistema, pero es la proporcion a la que se desea hacer upscale la que
   debe ser dinamica». The monitor's is the one of the mode the system has it in; what is chosen is the shape that is upscaled to (aspect.h),
   and the sizes, and what they are upscaled to, follow it. The Steam line is the same on every screen */
static gsmode::Size chosen43();   /* further down */
static std::string shapeName(gsmode::Size s) {   /* 4:3, 5:4... as the mode says */
  int a = s.w, b = s.h;
  while (b) std::swap(a, b), b %= std::max(1, a);
  const int w = a > 0 ? s.w / a : 0, h = a > 0 ? s.h / a : 0;
  return w > 0 && w < 30 && h < 30 ? std::to_string(w) + ":" + std::to_string(h) : std::string("4:3");
}
static std::string plainSize(const std::string &m) {
  std::string t = m;
  if (const size_t x = t.find('x'); x != std::string::npos) t.replace(x, 1, "×");
  return t;
}
/* what a game whose line says `m` draws at on that screen, and what that is upscaled to; `shape` >= 0, with that one chosen */
static std::string drawnOn(const std::string &m, gsmode::Size screen, const std::string &appid, int shape = -1) {
  gsmode::Size own;
  if (!screen.valid() || !sizeOf(m, own.w, own.h)) return m;
  aspect::Kept k = aspect::of(appid);
  if (shape >= 0) k.choice = (aspect::Choice)shape;
  return textOf(aspect::inner(own, screen.w, screen.h, k));
}
static std::string upscaledOn(const std::string &m, gsmode::Size screen, const std::string &appid, int shape = -1) {
  gsmode::Size d;
  if (!sizeOf(drawnOn(m, screen, appid, shape), d.w, d.h)) return m;
  return textOf(aspect::upscaled(d, screen.w, screen.h));
}
/* where it can be shown: the hub's screen's sizes, from the smallest, and the one that is set. (v1.91) Only that screen's: the others are chosen
   with the hub on them */
static std::vector<std::string> outputSizes(const std::string &current) {
  std::vector<std::string> v;
  const pantallas::Pantalla *here = chosenScreen();
  for (const pantallas::Pantalla &p : seenScreens())
    if (!here || p.conector == here->conector)
      for (const std::string &m : sizesOfScreen(p)) v.push_back(m);
  if (!current.empty()) v.push_back(current);
  auto width = [](const std::string &m) { return std::atoi(m.c_str()); };
  std::sort(v.begin(), v.end(), [&](const std::string &a, const std::string &b) { return width(a) != width(b) ? width(a) < width(b) : a < b; });
  v.erase(std::unique(v.begin(), v.end()), v.end());
  return v;
}
/* what the game can draw at for that output: down to 2.5 times less (MAKO, 2); bigger than it, the two next ones, and only without
   upscaling. And the one that is set, if it is not any of those */
static std::vector<std::string> renderSizes(const std::string &current, const std::string &output, bool gamescope, bool mako) {
  std::vector<std::string> v;
  int ow = 0, oh = 0, w = 0, h = 0;
  const bool known = sizeOf(output, ow, oh), upscaling = gamescope || mako;
  const bool tall = es1610(current) || es1610(output);   /* (v1.18) in 16:10, the same ones but taller */
  if (known && (double)ow / oh > 1.9) {   /* a wide screen: the same shape, at the usual heights */
    for (const int k : {720, 900, 1080, 1440, 2160})
      if (k < oh && (double)oh / k <= (mako ? 2.001 : 2.501)) v.push_back(std::to_string((int)std::lround((double)k * ow / oh / 2.0) * 2) + "x" + std::to_string(k));
    if (!upscaling) v.push_back(output);
  } else {
    int above = 0;
    for (const integ::Resolucion &x : integ::resoluciones()) {
      if (!sizeOf(x.medida, w, h)) continue;
      const std::string m = medidaA(x.medida, tall);
      sizeOf(m, w, h);
      const bool smaller = !known || (long)w * h < (long)ow * oh;
      if (known && smaller && (double)oh / h > (mako ? 2.001 : 2.501)) continue;
      if (!smaller && upscaling) continue;
      if (!smaller && m != output && above++ >= 2) continue;
      v.push_back(m);
    }
  }
  if (!current.empty() && std::find(v.begin(), v.end(), current) == v.end()) v.push_back(current);
  return v;
}
/* (v1.91) on a 4:3 screen, with gamescope: a line for each different size the game ends up drawing at, the one that is set among them */
static std::vector<std::string> renderSizes43(const std::string &current, gsmode::Size screen, const std::string &appid, bool upscaling) {
  std::vector<std::string> v, drawn;
  const std::string now = drawnOn(current, screen, appid);
  for (const integ::Resolucion &x : integ::resoluciones()) {
    const std::string d = drawnOn(x.medida, screen, appid);
    int w = 0, h = 0;
    int uw = 0, uh = 0;
    if (!sizeOf(d, w, h) || !sizeOf(upscaledOn(x.medida, screen, appid), uw, uh) || (double)uh / h > 2.501 || std::find(drawn.begin(), drawn.end(), d) != drawn.end()) continue;
    if (upscaling && w >= uw && d != now) continue;   /* (v1.92) nothing to upscale */
    drawn.push_back(d);
    v.push_back(d == now && !current.empty() ? current : x.medida);
  }
  if (!current.empty() && std::find(drawn.begin(), drawn.end(), now) == drawn.end()) v.push_back(current), drawn.push_back(now);
  std::sort(v.begin(), v.end(), [&](const std::string &a, const std::string &b) { return std::atoi(drawnOn(a, screen, appid).c_str()) < std::atoi(drawnOn(b, screen, appid).c_str()); });
  return v;
}
static bool scalesWithMako(const std::vector<std::string> &exes) {
  return !exes.empty() && std::all_of(exes.begin(), exes.end(), [](const std::string &x) { return mako::leer(x).escala; });
}

/* the monitor's resolution, for a game that goes at it (integ::isNative): that of the hub's screen. Empty = not known */
static std::string nativeSize() {
  const pantallas::Pantalla *p = chosenScreen();
  if (!p) return {};
  gsmode::Size s = modeOf(p->conector);
  if (!s.valid()) s = {p->ancho, p->alto};
  return s.valid() ? textOf(aspect::nativeOn(s.w, s.h)) : std::string();
}
/* what «Resolución del juego» offers. (1.98) Without the monitor's: that one is «Gamescope nativo», in «Reescalar con», and with it no size
   comes out (Rodolfo: «si picas en gamescope nativo ya no debe presentarse nada sobre resoluciones») */
static std::vector<std::string> gameSizes(const integ::Ajustes &ef, gsmode::Size crt, const std::string &appid, bool withGs, bool withMako) {
  const auto of = [&](const char *k) { const auto it = ef.find(k); return it == ef.end() ? std::string() : it->second; };
  const std::string now = integ::isNative(ef) ? std::string() : of("render");
  return crt.valid() ? renderSizes43(now, crt, appid, withGs) : renderSizes(now, of("salida"), withGs, withMako);
}

/* (v1.18) the MAKO factor of each game that upscales with it, to the one due for its resolutions (integ::factorMako).
   Rodolfo: «que los botones de factor esten ligados a la resolucion de gamescope [...] o que si no se usa gamescope igual
   puedas seleccionarlo en botones simples». `aviso`: what was left, if given */
static void ataFactorMako(const std::vector<Juego> &juegos, std::string *aviso) {
  if (!mako::instalado()) return;
  const integ::Estado e = integ::cargar();
  double ultimo = 0.0;
  auto uno = [&](const std::string &id) {
    const std::string x = mako::exeDeJuego(id, integ::exeDe(e, id));
    if (x.empty()) return;
    const mako::Perfil pf = mako::leer(x);
    const double f = integ::factorMako(integ::efectivo(e, id));
    if (!pf.escala || f <= 0.0) return;
    ultimo = f;
    if (std::fabs(pf.escalaFactor - f) < 0.005) return;
    char num[16];
    std::snprintf(num, sizeof num, "%.2f", f);
    std::string err;
    mako::fijar(x, {{"scaling_factor", num}}, &err);
  };
  if (!g_integJuego.empty()) uno(g_integJuego);
  else
    for (const Juego &j : juegos) uno(j.id);
  if (aviso && ultimo > 0.0) *aviso = idioma::trf("MAKO sube ×{}: el juego lo toma al abrirse", {conDecimal(ultimo, 2)});
}

/* (2.6.25) several keys in one go: what was changed from outside is taken first, and the lines are made once */
static bool cambiarIntegraciones(const std::vector<std::pair<std::string, std::string>> &changes, const std::vector<Juego> &juegos, std::string *aviso);
bool cambiarIntegracion(const std::string &clave, const std::string &valor, const std::vector<Juego> &juegos,
                        std::string *aviso) {
  return cambiarIntegraciones({{clave, valor}}, juegos, aviso);
}
static bool cambiarIntegraciones(const std::vector<std::pair<std::string, std::string>> &changes, const std::vector<Juego> &juegos, std::string *aviso) {
  const std::vector<std::string> ids = idsDe(juegos);
  integ::Estado e = integ::cargar();
  std::map<std::string, std::string> steam;
  if (integ::leerSteam(steam, nullptr)) integ::sincronizar(e, ids, steam);   /* what was changed from outside, first */
  bool sizes = false;
  for (const auto &[clave, valor] : changes) {
    if (integ::gameLayerKey(clave) && integ::effectsViewerOnly(e, g_integJuego)) {
      if (aviso) *aviso = idioma::tr("Escudo activo. Solo se usa el visor. Si el juego ya estaba abierto, reinícialo.");
      return false;
    }
    if ((clave == "neural_forge" && valor == "1" && integ::forgeUsesTwoCards(integ::efectivo(e, g_integJuego))) ||
        (clave == "nf_offload" && valor == "1")) {
      if (aviso) *aviso = clave == "nf_offload" ? forgeWhyText(launchdecision::ForgeWhy::OneCardBlocked)
                                                : forgeWhyText(integ::forgeRoute(integ::efectivo(e, g_integJuego)).why);
      return false;
    }
    integ::fijar(e, g_integJuego, clave, valor);
    sizes = sizes || clave == "render" || clave == "salida";
  }
  std::string err;
  if (!integ::guardar(e, &err)) {
    if (aviso) *aviso = idioma::trf("no se pudo guardar: {}", {err});
    return true;
  }
  if (sizes) ataFactorMako(juegos, nullptr);   /* (v1.18) MAKO's factor goes with them */
  if (aviso) *aviso = dichoDe(integ::aplicar(ids, true));
  return true;
}

/* (v1.86) pieces to one of the user's lists, and on in what is being looked at (everybody's or a game's) */
static bool addOwn(ownlist::Kind k, const std::vector<std::string> &typed, const integ::Ajustes &ef, const std::vector<Juego> &juegos, std::string *aviso) {
  const char *key = ownlist::about(k).key;
  std::vector<std::string> list = readOwn(k);
  const std::string before = ef.count(key) ? ef.at(key) : std::string();
  std::string value = before, added;
  for (const std::string &piece : typed) {
    const ownlist::Why why = ownlist::check(k, piece);
    if (why != ownlist::kOk) {
      if (aviso)
        *aviso = why == ownlist::kNotVariable ? idioma::trf("{} no vale: ha de ser VARIABLE=valor", {piece})
                 : why == ownlist::kIsVariable ? idioma::trf("{} es un parámetro: va en su lista", {piece})
                 : why == ownlist::kNotCommand ? idioma::trf("{} es una opción, no un comando", {piece})
                 : why == ownlist::kNotFlag    ? idioma::trf("{} no vale: las opciones de gamescope empiezan por un guion", {piece})
                 : why == ownlist::kHasRow     ? idioma::trf("{} ya tiene su propio ajuste en esta pestaña", {piece})
                                               : idioma::trf("{} no vale: la línea de Steam no puede llevarlo", {piece});
      return true;
    }
    if (std::find(list.begin(), list.end(), piece) == list.end()) list.push_back(piece);
    value = ownlist::with(k, value, list, piece, true);
    added += (added.empty() ? "" : ", ") + piece;
  }
  if (added.empty()) return true;
  if (!saveOwn(k, list)) return false;
  std::string said;
  if (value != before) cambiarIntegracion(key, value, juegos, &said);
  if (aviso) *aviso = idioma::trf("{} añadido y encendido", {added}) + (said.empty() ? "" : " · " + said);
  return true;
}

size_t cpAntes(const std::string &s, size_t i) {
  if (i == 0) return 0;
  i--;
  while (i > 0 && ((unsigned char)s[i] & 0xC0) == 0x80) i--;
  return i;
}
size_t cpDespues(const std::string &s, size_t i) {
  if (i >= s.size()) return s.size();
  i++;
  while (i < s.size() && ((unsigned char)s[i] & 0xC0) == 0x80) i++;
  return i;
}

/* (v1.18) the executables MAKO's upscaling goes to: that of the game `jid`, or without a game («todos los juegos») those of
   all the Steam games whose one is known (the one the viewer noted or the one in Neural Forge's list). Without MAKO,
   none */
static std::vector<std::string> exesDeMako(const integ::Estado &e, const std::string &jid, const std::vector<Juego> &juegos) {
  std::vector<std::string> v;
  if (!mako::instalado()) return v;
  auto pon = [&](const std::string &id) {
    const std::string x = mako::exeDeJuego(id, integ::exeDe(e, id));
    if (!x.empty() && std::find(v.begin(), v.end(), x) == v.end()) v.push_back(x);
  };
  if (!jid.empty()) pon(jid);
  else
    for (const Juego &j : juegos) pon(j.id);
  return v;
}

/* (3.5.12) why a game's CPU cores cannot be chosen: GameMode or the user's taskset or numactl in its commands decides them (the
   launch stands aside for them, cpu_placement.h); empty when they can */
static std::string cpuCoresHeldBy(const std::string &commands) {
  if (commands.find("gamemoderun") != std::string::npos)
    return idioma::tr("GameMode fija los núcleos de este juego: SpatialHub solo mueve sus procesos al otro lado");
  if (commands.find("taskset") != std::string::npos || commands.find("numactl") != std::string::npos)
    return idioma::tr("Tu taskset o numactl decide los núcleos de este juego: SpatialHub no los toca");
  return {};
}

void filasIntegraciones(Hud::State &st, const std::vector<Juego> &juegos, std::vector<std::string> &ids) {
  auto pon = [&](Hud::ItemPanel it, const std::string &id) {
    st.items.push_back(std::move(it));
    ids.push_back(id);
  };
  const std::vector<std::string> appids = idsDe(juegos);
  std::string nombreJuego;
  for (const Juego &j : juegos)
    if (j.id == g_integJuego) nombreJuego = j.nombre;
  if (nombreJuego.empty()) g_integJuego.clear();
  const std::string &jid = g_integJuego;
  const bool vmGame = stores::storeOf(jid) == stores::kGuesthouse;
  if (jid.empty() || vmGame) {
    const bool present = stores::installed(stores::kGuesthouse);
    if (!present) windowsSupport = false;
    if (present && jid.empty()) {
      Hud::ItemPanel tabs;
      tabs.tipo = Hud::ItemPanel::Opciones;
      tabs.tabs = true;
      tabs.opciones = {idioma::tr("Juegos"), idioma::tr("Soporte de Windows")};
      tabs.elegido = windowsSupport ? 1 : 0;
      pon(tabs, "guesthouse:tabs");
    }
    if (vmGame) {
      Hud::ItemPanel back;
      back.tipo = Hud::ItemPanel::Boton;
      back.rotulo = nombreJuego;
      back.nota = "Guesthouse";
      back.valorTexto = idioma::tr("Todos los juegos");
      back.valor = true;
      pon(back, "integ:volver");
    }
    if (!present || vmGame || windowsSupport) {
      st.virtualSurface = vmGame || (present && windowsSupport);
      Hud::ItemPanel setup;
      setup.tipo = Hud::ItemPanel::Boton;
      setup.rotulo = present ? "Guesthouse" : idioma::tr("Soporte de Windows");
      setup.nota = present ? idioma::tr("Administrar Guesthouse y Windows 11 Pro") : "Guesthouse";
      setup.valorTexto = idioma::tr(present ? "Abrir" : "Instalar");
      setup.valor = true;
      pon(setup, "guesthouse:setup");
      if (present || vmGame) {
        Hud::ItemPanel note;
        note.tipo = Hud::ItemPanel::Nota;
        note.rotulo = idioma::tr("Los accesos de juegos publicados en Guesthouse aparecen en Juegos.");
        pon(note, "");
        for (const auto &game : juegos) {
          if (game.store != stores::kGuesthouse || (vmGame && game.id != jid)) continue;
          Hud::ItemPanel row;
          row.tipo = Hud::ItemPanel::Info;
          row.rotulo = game.nombre;
          row.nota = game.detail;
          pon(row, "");
        }
        return;
      }
    }
  }
  // Global defaults live in the local profile. Show them while the folder checks
  // run, but never construct an editable Steam row from a partial result.
  const bool preview = st.steamLibraryPending;
  if (preview) {
    st.steamChecksRequested = true;
    // Use the desktop heading for progress so removing it never shifts the rows.
    const auto label = "Steam · " + std::string(idioma::tr("Actualizando…"));
    if (st.marco && st.onDesktop && jid.empty() && !st.catalogPending) {
      st.steamCheckLabel = label;
    } else {
      Hud::ItemPanel status;
      status.tipo = Hud::ItemPanel::Nota;
      status.rotulo = label;
      pon(std::move(status), "");
    }
    if (!jid.empty() || st.catalogPending) return;
  }
  const auto globalStart = ids.size();
  /* what there is now: integraciones.conf with what was changed in Steam from outside (without saving: it is only looked
     at) */
  integ::Estado e = integ::cargar();
  std::map<std::string, std::string> steam;
  std::string errSteam;
  const bool haySteam = !preview && integ::leerSteam(steam, &errSteam);
  if (haySteam) integ::sincronizar(e, appids, steam);
  const integ::Ajustes ef = integ::efectivo(e, jid);
  const auto jj = jid.empty() ? e.juegos.end() : e.juegos.find(jid);
  const bool hayJuego = jj != e.juegos.end();
  auto propio = [&](const char *k) { return hayJuego && jj->second.propios.count(k) > 0; };
  auto val = [&](const char *k) {
    const auto it = ef.find(k);
    return it == ef.end() ? std::string() : it->second;
  };
  /* (v1.18) Rodolfo: «los juegos con dlss que tienen anticheat deberían usar una alternativa para la profundidad y que no
     se detecte»: this game's anticheat, if it carries one (anticheat.h) */
  const bool hideGameLayers = integ::effectsViewerOnly(e, jid);
  const std::string anticheatJuego = jid.empty() ? std::string() : integ::sinCapa(jid);
  /* (3.0.6) what in this game breaks what (option_conflicts.h): as its files say it, and with the inactive side off */
  const std::pair<optconflict::State, optconflict::State> conf = gameConflicts(e, jid);
  const optconflict::State &confLoaded = conf.first, &confNow = conf.second;
  auto interruptor = [&](const char *clave, const std::string &rotulo, const std::string &ayuda) {
    Hud::ItemPanel it;
    it.tipo = Hud::ItemPanel::Interruptor, it.rotulo = rotulo, it.valor = val(clave) == "1", it.ayuda = ayuda;
    it.propio = propio(clave);
    /* (v1.15) what is not on the computer, in grey (Rodolfo: «que la pill diga Proyecto no instalado», «o lo que
       supongas mejor»); and what is one or the other, in grey while the other is on */
    const char *otra = integ::excluyente(clave);
    if (!integ::instalado(clave)) {
      it.apagado = true, it.pastilla = idioma::tr("No instalada");
      it.ayuda = std::string(idioma::tr("Esta herramienta no está instalada en el equipo")) + (ayuda.empty() ? "" : " · " + ayuda);
    } else if (integ::gameLayerKey(clave) && integ::effectsViewerOnly(e, jid)) {
      it.apagado = true, it.pastilla = idioma::tr("Anticheat");
      it.nota = idioma::tr("Escudo activo. Solo se usa el visor. Si el juego ya estaba abierto, reinícialo.");
    } else if (!anticheatJuego.empty() && std::strcmp(clave, "odysseyvk") == 0) {
      /* (v1.18) with anticheat our layer does not go into the game, however the switch is (integ::efectivo) */
      it.apagado = true, it.pastilla = idioma::tr("Anticheat");
      it.nota = idioma::tr("En este juego no se pone: lleva anticheat");
    } else if (otra[0] && !it.valor && val(otra) == "1") {
      it.apagado = true;
      it.nota = idioma::trf("Es una u otra: está puesto {}", {std::strcmp(otra, "vkdaedalus") == 0 ? "ENABLE_VKDAEDALUS" : "vkdaedalus-run"});
    } else if (const optconflict::Opt o = std::strcmp(clave, "hdr_gamescope") == 0  ? optconflict::kHdrGamescope
                                         : std::strcmp(clave, "neural_forge") == 0 ? optconflict::kNeuralForge
                                         : std::strcmp(clave, "mako") == 0         ? optconflict::kMakoLoaded
                                                                                   : optconflict::kCount;
               o != optconflict::kCount) {
      /* (3.0.6) in grey while what it breaks is on, saying why; on together in the file, shown off and inactive */
      if (const std::string off = conflictInactive(confLoaded, confNow, o); !off.empty()) it.valor = false, it.apagado = true, it.nota = off;
      else if (const std::string why = it.valor ? std::string() : conflictWhy(confNow, o); !why.empty()) it.apagado = true, it.nota = why;
    }
    pon(it, std::string("integ:") + clave);
    return st.items.size() - 1;
  };
  /* (v1.86) one of the lists of what the user adds (ownlist.h): a row per piece with its checkbox and its cross, those that were found (if
     «Detectar» was clicked) and the field to add one */
  auto ownRows = [&](ownlist::Kind k, const std::string &label, const char *example, const std::string &help) {
    const std::vector<std::string> list = readOwn(k);
    const std::string value = val(ownlist::about(k).key), id = std::to_string((int)k);
    const bool mine = propio(ownlist::about(k).key);
    const std::vector<ownlist::Piece> set = ownlist::pieces(k, value, list);
    auto row = [&](const std::string &piece, bool on, const std::string &about) {
      Hud::ItemPanel it;
      it.tipo = Hud::ItemPanel::Interruptor, it.rotulo = piece, it.valor = on, it.ayuda = about, it.borrable = true, it.propio = mine;
      pon(it, "integ:own:" + id + ":" + piece);
    };
    for (const std::string &piece : list)
      row(piece, std::any_of(set.begin(), set.end(), [&](const ownlist::Piece &p) { return p.text == piece; }), idioma::tr("Lo añadiste tú: su aspa lo quita de la lista y de todos los juegos"));
    for (const ownlist::Piece &p : set)
      if (!p.listed) row(p.text, true, idioma::tr("Venía en la línea de Steam: su aspa lo quita de ella"));
    if (g_integDetectado && !preview) {
      std::vector<integ::Detectado> found;
      for (const integ::Detectado &d : integ::detect(k, e))
        if (std::find(list.begin(), list.end(), d.pieza) == list.end() && !ownlist::isSet(k, value, list, d.pieza)) found.push_back(d);
      if (!found.empty()) {
        Hud::ItemPanel dsp;
        dsp.tipo = Hud::ItemPanel::Desplegable, dsp.elegido = -1;
        dsp.valorTexto = idioma::trf("Añadir uno de los {} encontrados…", {std::to_string(found.size())});
        std::string idd = "lista:integ-own" + id;
        for (const integ::Detectado &d : found) {
          dsp.opciones.push_back(d.pieza), dsp.ayudas.push_back(d.origen == "Steam" ? std::string(idioma::tr("de una línea de Steam")) : d.origen);
          dsp.estadosOpc.push_back(0);
          idd += '\x1f' + std::string("integ:ownadd:") + id + ":" + d.pieza;
        }
        pon(dsp, idd);
      }
    }
    Hud::ItemPanel tx;
    tx.tipo = Hud::ItemPanel::Texto, tx.rotulo = label, tx.nota = example, tx.ayuda = help;
    if (g_edit.id == "integ:ownnew:" + id) tx.valorTexto = g_edit.texto, tx.cursor = (int)g_edit.cursor, tx.seleccion = g_edit.todo;
    pon(tx, "integ:ownnew:" + id);
  };
  Hud::ItemPanel sec;
  sec.tipo = Hud::ItemPanel::Seccion;

  /* (v1.90) what was changed from Steam, offered for the lists (ownlist.h, integ::offers) */
  auto offerRows = [&] {
    std::vector<integ::Offer> news;
    for (const integ::Offer &o : integ::offers(e))
      if (jid.empty() || o.appid == jid) news.push_back(o);
    if (news.empty()) return;
    Hud::ItemPanel so;
    so.tipo = Hud::ItemPanel::Seccion, so.rotulo = idioma::tr("CAMBIASTE EN STEAM");
    pon(so, "");
    const std::string what[ownlist::kKinds] = {idioma::tr("Parámetro"), idioma::tr("Comando"), idioma::tr("Opción del juego"), idioma::tr("Opción de gamescope")};
    for (const integ::Offer &o : news) {
      Hud::ItemPanel b;
      b.tipo = Hud::ItemPanel::Boton, b.rotulo = o.piece, b.nota = what[o.kind] + " · " + nombreDeJuego(juegos, o.appid);
      b.valorTexto = idioma::tr("Añadir a mi lista"), b.valor = true, b.borrable = true;
      b.ayuda = idioma::tr("Lo pusiste en las opciones de lanzamiento de Steam y ya va en ese juego. Añadirlo lo deja en tu lista, para encenderlo en otros; el aspa deja de ofrecerlo.");
      const std::string target = std::to_string((int)o.kind) + ":" + o.appid + ":" + o.piece;
      pon(b, "integ:offer:" + target);
      if (o.previous) {
        Hud::ItemPanel undo;
        undo.tipo = Hud::ItemPanel::Boton;
        undo.rotulo = o.previous->empty() ? idioma::tr("Quitar este cambio del juego") : *o.previous;
        undo.valorTexto = idioma::tr("Volver al valor anterior");
        undo.valor = true;
        pon(undo, "integ:offer-undo:" + target);
      }
    }
  };
  if (jid.empty() && !preview) offerRows();

  /* a game's: its name at the top and the button to go back to everybody's */
  if (!jid.empty()) {
    Hud::ItemPanel b;
    b.tipo = Hud::ItemPanel::Boton, b.rotulo = nombreJuego;
    if (!(hayJuego && jj->second.propia))   /* the one that cannot be read says so below */
      b.nota = hayJuego && !jj->second.propios.empty() ? idioma::tr("Lo marcado con un punto es solo de este juego; lo demás, como todos los juegos")
                                                       : idioma::tr("Como todos los juegos: lo que cambies aquí será solo de este");
    b.valorTexto = idioma::tr("Todos los juegos"), b.valor = true;
    pon(b, "integ:volver");
    offerRows();
    if (hayJuego && jj->second.propia) {
      Hud::ItemPanel in;
      in.tipo = Hud::ItemPanel::Info, in.rotulo = idioma::trf("Su línea de Steam no la sé leer, así que {} no la toca", {st.productName()});
      in.nota = idioma::tr("Lleva algo que no se puede poner por piezas (un ;, una tubería, una redirección...).");
      pon(in, "");
      Hud::ItemPanel l;
      l.tipo = Hud::ItemPanel::Linea, l.valorTexto = steam.count(jid) ? steam.at(jid) : std::string();
      pon(l, "");
      Hud::ItemPanel u;
      u.tipo = Hud::ItemPanel::Boton, u.rotulo = idioma::trf("Usar la de {}", {st.productName()});
      u.nota = idioma::tr("Se cambia por la que salga de aquí (antes se guarda una copia de la configuración de Steam)");
      u.valorTexto = idioma::tr("Usar"), u.valor = true;
      pon(u, "integ:usar");
      return;
    }
    if (!anticheatJuego.empty()) {   /* (v1.18) */
      Hud::ItemPanel in;
      in.tipo = Hud::ItemPanel::Info;
      in.rotulo = idioma::trf("Este juego lleva anticheat ({}): la capa de SpatialHub no entra en él", {anticheatJuego == "anticheat" ? std::string(idioma::tr("por sus archivos")) : anticheatJuego});
      in.nota = idioma::tr("La profundidad del 3D y de los efectos sale de la red, por fuera del juego. Las demás capas de esta lista (MangoHud, MAKO…) son de otros programas y sí entran en el juego si las enciendes.");
      pon(in, "");
    }
  }

  /* (v1.18) UPSCALING. Rodolfo: «si ves que hay un parametro para escalado con Gamescope, puedes hacer que ese se esconda
     en opcion y opcionalmente puedas añadir escalado con Maco sobre la misma pestaña». Before, it was a loose switch inside
     GAMESCOPE; now what to upscale with is chosen (nothing, gamescope or MAKO) and only the chosen one's settings come out.
     MAKO's goes in the game's profile (mako.h), so it is chosen game by game */
  /* (v1.38) above PARAMETROS and a drop-down (Rodolfo: «mueve upscaling sobre los parametros y que ese sea dropdown»):
     folded by default, and what is set on the right */
  /* (v1.86) RESOLUTION, all of it here (Rodolfo: «que las opciones de resolucion sean lo mas sencillas posibles, y que los menus que
     dependan de otros se muestren / oculten de acuerdo a ello»). The sizes were in GAMESCOPE, which folds away when it is off, and MAKO's
     note sent there for the output one. Each row only with what it depends on: without gamescope or MAKO, only what to upscale with */
  {
    /* (v1.18) in «todos los juegos», MAKO's goes to the profiles of all the games whose executable is known (MAKO has no
       profile for all). Rodolfo: «al presionar reescalado por mako ofrece instalarlo, o no hace nada»: only a note below
       came out there */
    const std::vector<std::string> exesEsc = exesDeMako(e, jid, juegos);
    const std::string exeEsc = exesEsc.empty() ? std::string() : exesEsc.front();
    const mako::Perfil pe = exeEsc.empty() ? mako::Perfil{} : mako::leer(exeEsc);
    const bool conGs = val("reescalado") == "1", conMako = !conGs && scalesWithMako(exesEsc), gsOn = val("gamescope") == "1";
    const bool native = integ::isNative(ef);
    const std::string drawn = native ? nativeSize() : val("render");
    const gsmode::Size crt = gsOn ? chosen43() : gsmode::Size{};   /* (v1.91) */
    const std::string sizes = native ? std::string() : crt.valid() ? plainSize(drawnOn(drawn, crt, jid)) + " → " + plainSize(upscaledOn(drawn, crt, jid)) : gsOn || conMako ? sizeName(val("render")) + " → " + sizeName(val("salida")) : std::string();
    Hud::ItemPanel se;
    se.tipo = Hud::ItemPanel::Seccion, se.rotulo = idioma::tr("RESOLUCIÓN"), se.plegable = true;
    se.valor = seccionesAbiertas().count("integ-reescalado") > 0;
    se.nota = conGs ? std::string(val("filtro") == "nis" ? "Gamescope · NIS" : "Gamescope · FSR") : conMako ? std::string("MAKO") : native ? std::string(idioma::tr("Gamescope nativo")) : gsOn ? std::string("Gamescope") : std::string(idioma::tr("La del juego"));
    if (!sizes.empty()) se.nota += " · " + sizes;
    pon(se, "plegar:integ-reescalado");
    Hud::ItemPanel r;
    r.tipo = Hud::ItemPanel::Opciones, r.rotulo = idioma::tr("Reescalar con"), r.opciones = {idioma::tr("Nada"), idioma::tr("Gamescope nativo"), "Gamescope", "MAKO"};
    r.ayudas = {idioma::tr("El juego dibuja a la resolución de la pantalla"),
                idioma::tr("El juego se abre dentro de gamescope a la resolución del monitor al que va, sin reescalar: su línea va sin -w -h -W -H"),
                idioma::tr("Gamescope dibuja el juego más pequeño y lo sube con FSR o NIS (pone gamescope y quita el reescalado de MAKO)"),
                idioma::tr("MAKO dibuja el juego más pequeño y lo sube dentro del propio juego, sin gamescope (si estaba puesto, lo quita)")};
    r.elegido = native ? 1 : conGs ? 2 : conMako ? 3 : 0, r.propio = propio("reescalado") || propio("native") || conMako;
    /* (v1.86) what cannot be chosen, in grey, and its help says what is missing (before, a note below and a click that did nothing) */
    const int noGs = integ::instalado("gamescope") || conGs || native ? 0 : 2;
    r.estadosOpc = {0, noGs, noGs, conMako || (mako::instalado() && !exeEsc.empty()) ? 0 : 2};
    if (noGs) r.ayudas[1] = r.ayudas[2] = idioma::tr("Hace falta tener gamescope instalado");
    if (!conMako && !mako::instalado()) {
      r.opciones.pop_back(), r.ayudas.pop_back(), r.estadosOpc.pop_back();
    } else if (r.estadosOpc[3]) {
      r.ayudas[3] = idioma::tr("Ábrelo una vez con el 3D para saber su ejecutable (el perfil de MAKO va por él).");
    }
    if (se.valor) pon(r, "integ:reescalar");
    /* (1.98) Rodolfo: «aqui en resolucion, no es la del juego, es a la que quieres escalar, si gustas separa una seccion para la del juego».
       Here, the one it is upscaled to; the game's, in a section of its own below. With «Gamescope nativo», no size at all */
    const bool sized = se.valor && (gsOn || conMako) && !native;
    std::function<void()> gameSection;
    if (sized) {
      auto sizeRow = [&](const char *key, const std::string &label, const std::vector<std::string> &choices, const std::string &help) {
        Hud::ItemPanel x;
        x.tipo = Hud::ItemPanel::Opciones, x.rotulo = label, x.elegido = -1, x.propio = propio(key), x.ayuda = help;
        const bool game = std::strcmp(key, "render") == 0;
        for (const std::string &m : choices) {
          if (m.empty() ? game && native : m == val(key) && !(game && native)) x.elegido = (int)x.opciones.size();
          if (m.empty()) {   /* the monitor's */
            const std::string here = nativeSize();
            x.opciones.push_back(idioma::tr("La del monitor"));
            x.ayudas.push_back(idioma::trf("La del monitor al que va el juego ({} en este), sin reescalar: su línea va sin -w -h -W -H", {sizeText(crt.valid() ? drawnOn(here, crt, jid) : here)}));
            continue;
          }
          if (crt.valid()) {   /* (v1.91) what it will be here, and what its line says for the others */
            x.opciones.push_back(plainSize(drawnOn(m, crt, jid)));
            x.ayudas.push_back(idioma::trf("{} aquí, reescalada a {}; en los demás monitores, {}", {sizeText(drawnOn(m, crt, jid)), sizeText(upscaledOn(m, crt, jid)), sizeText(m)}));
            continue;
          }
          x.opciones.push_back(sizeName(m));
          x.ayudas.push_back(sizeText(m) + (conMako ? std::string() : game ? std::string(" · -w -h") : std::string(" · -W -H")));
        }
        pon(x, std::string("integ:") + key);
      };
      /* (v1.18) 16:9 or 16:10: see medidaA. (v1.37) Only with the hub on a 4:3 monitor (Rodolfo: «16:9 and 16:10 option must
         only be shown if a 4:3 monitor is currently shown, not on normal scale monitor menus»). Before, having one connected
         was enough, or being in 16:10 already. (v1.91) Before the sizes, which follow it */
      if (crt.valid()) {
        Hud::ItemPanel pr;
        /* (v1.57) the shape on the 4:3 monitor, apart from the Steam line (aspect.h): it changes with the monitor, also with the
           game open. Before, 16:9 and 16:10 were written in the line and went with it to the other monitor */
        pr.tipo = Hud::ItemPanel::Opciones, pr.rotulo = idioma::tr("Proporción a la que se reescala"), pr.opciones = {"Auto", shapeName(crt), "16:10", "16:9"};
        pr.ayuda = idioma::trf("El monitor está en {} ({}), como lo tiene el sistema", {sizeText(textOf(crt)), shapeName(crt)});
        pr.ayudas = {idioma::tr("La del monitor si el juego la llena; si no, 16:10. Se mira la primera vez y se recuerda"),
                     idioma::tr("El juego dibuja en la proporción del monitor y lo llena"),
                     idioma::tr("Más alto que en 16:9 y encajado sin deformar: barras más pequeñas"),
                     idioma::tr("Lo que diga su línea de Steam, con sus barras")};
        for (size_t c = 0; c < pr.ayudas.size(); c++) pr.ayudas[c] += " · " + idioma::trf("se reescala a {}", {sizeText(upscaledOn(drawn, crt, jid, (int)c))});
        const auto kept = aspect::load();
        const auto own = kept.find(jid);
        pr.elegido = (int)aspect::of(jid).choice, pr.propio = !jid.empty() && own != kept.end() && own->second.choice != aspect::kAuto;
        pon(pr, "integ:proporcion");
      }
      /* the screen's sizes and the one the line carries. (v1.91) On a 4:3 one the game always fills the mode that is set (what the line says
         is for the others): there it is the mode in the shape above, to be seen and not chosen */
      if (crt.valid()) {
        Hud::ItemPanel to;
        to.tipo = Hud::ItemPanel::Opciones, to.rotulo = idioma::tr("Resolución a la que se reescala"), to.elegido = 0;
        to.opciones = {plainSize(upscaledOn(drawn, crt, jid))};
        to.ayuda = idioma::trf("El modo del monitor ({}) en la proporción de arriba. El modo se cambia en la configuración de pantallas del sistema", {sizeText(textOf(crt))});
        pon(to, "");
      } else {
        sizeRow("salida", idioma::tr("Resolución a la que se reescala"), outputSizes(val("salida")), idioma::tr("La de la pantalla a la que va el juego"));
      }
      gameSection = [&, sizeRow]() {
        Hud::ItemPanel gs;
        gs.tipo = Hud::ItemPanel::Seccion, gs.rotulo = idioma::tr("RESOLUCIÓN DEL JUEGO");
        gs.nota = plainSize(crt.valid() ? drawnOn(drawn, crt, jid) : drawn);
        pon(gs, "");
        sizeRow("render", idioma::tr("El juego dibuja a"), gameSizes(ef, crt, jid, conGs, conMako),
                idioma::tr(conMako ? "MAKO la sube a la de arriba" : "Gamescope la sube a la de arriba"));
      };
    }
    if (!se.valor) {
      /* folded */
    } else if (conGs && !native) {
      Hud::ItemPanel f;
      f.tipo = Hud::ItemPanel::Opciones, f.rotulo = idioma::tr("Filtro"), f.opciones = {"FSR", "NIS"};
      f.ayudas = {"AMD FidelityFX Super Resolution 1.0 · -F fsr", "NVIDIA Image Scaling · -F nis"};
      f.elegido = val("filtro") == "nis" ? 1 : 0, f.propio = propio("filtro") || propio("reescalado");
      pon(f, "integ:filtro");
    } else if (conMako) {
      const bool hayLs = !mako::dllLossless().empty();
      Hud::ItemPanel m;
      m.tipo = Hud::ItemPanel::Opciones, m.rotulo = idioma::tr("Método"), m.opciones = {"MAKO", "LS1", idioma::tr("LS1 rendimiento")};
      m.ayudas = {idioma::tr("El escalador de MAKO: no necesita nada más"),
                  idioma::tr(hayLs ? "El de Lossless Scaling, calidad" : "El de Lossless Scaling: hace falta tenerlo instalado en Steam"),
                  idioma::tr(hayLs ? "El de Lossless Scaling, más ligero" : "El de Lossless Scaling: hace falta tenerlo instalado en Steam")};
      m.elegido = pe.escalaMetodo == "ls1" ? 1 : pe.escalaMetodo == "ls1-performance" ? 2 : 0;
      /* (v1.86) Rodolfo: «que los metodos de losless scaling en mako esten grayed out y el cursor muestre que debe de estar instalado» */
      if (!hayLs) m.estadosOpc = {0, 2, 2};
      pon(m, "integ:mako_metodo");
      /* (v1.18) the factor is no longer chosen on its own: it comes from the resolutions (integ::factorMako). Rodolfo: «que los botones
         de factor esten ligados a la resolucion de gamescope, para no confundir y poder quitarlos» */
      Hud::ItemPanel ni;
      ni.tipo = Hud::ItemPanel::Opciones, ni.rotulo = idioma::tr("Nitidez"), ni.opciones = {"0,3", "0,5", "0,8", "1"};
      const double ns[4] = {0.3, 0.5, 0.8, 1.0};
      ni.elegido = -1;
      for (int k = 0; k < 4; k++)
        if (std::fabs(pe.escalaNitidez - ns[k]) < 0.01) ni.elegido = k;
      if (ni.elegido < 0) ni.elegido = 4, ni.opciones.push_back(conDecimal(pe.escalaNitidez, 2));
      pon(ni, "integ:mako_nitidez");
      const double fac = integ::factorMako(ef);
      Hud::ItemPanel nm;
      nm.tipo = Hud::ItemPanel::Nota;
      nm.rotulo = idioma::trf("MAKO sube ×{}", {conDecimal(fac > 0.0 ? fac : pe.escalaFactor, 2)}) + " · " +
                  (jid.empty() ? idioma::trf("{} juegos", {std::to_string(exesEsc.size())}) : exeEsc) + " · " +
                  std::string(idioma::tr("va en su perfil de MAKO; se aplica al abrir el juego"));
      pon(nm, "");
    }
    if (se.valor && gsOn) {
      /* (v1.86) with the same shape in both there is nothing to fit: the row only comes out when they differ */
      if (!crt.valid() && !native && !sameShape(val("render"), val("salida"))) {   /* on a 4:3 one the fit is chosen by itself (aspect::scalerFor) */
        Hud::ItemPanel es;
        es.tipo = Hud::ItemPanel::Opciones, es.rotulo = idioma::tr("Si no cuadra con la pantalla"), es.opciones = {idioma::tr("Estirar"), idioma::tr("Con barras")};
        es.ayudas = {idioma::tr("Estira la imagen a la pantalla entera · -S stretch"), idioma::tr("La encaja sin deformarla · -S fit")};
        const std::string esc = val("escala");
        es.elegido = esc == "stretch" ? 0 : (esc == "fit" ? 1 : -1);
        if (es.elegido < 0 && !esc.empty()) es.elegido = 2, es.opciones.push_back(esc), es.ayudas.push_back("-S " + esc);
        es.propio = propio("escala");
        pon(es, "integ:escala");
      }
    }
    if (gameSection) gameSection();
  }

  /* PARAMETERS: each layer's variables; off, without the =1 (Rodolfo: «les quitas el =1 si no lo activan») */
  sec.rotulo = idioma::tr("PARÁMETROS");
  pon(sec, "");
  /* (3.0.40) each by a plain name, the variable it writes in small letters under it */
  struct Var {
    const char *clave, *nombre, *ayuda, *claro;
  };
  /* (v1.16) ODYSSEYVK with its switch again, like the others (Rodolfo: «return it as an option») */
  const Var vars[] = {{"odysseyvk", "ODYSSEYVK", "La capa de SpatialHub: el 3D usa la profundidad nativa del juego", "Profundidad real del juego (capa de SpatialHub)"},
                      {"mangohud", "MANGOHUD", "El contador de MangoHud encima del juego", "Contador de MangoHud"},
                      {"vkdaedalus", "ENABLE_VKDAEDALUS", "La capa de vkDaedalus", "Capa de vkDaedalus"},
                      {"neural_forge", "NEURAL_FORGE_ENABLE", "La capa de Neural Forge; su ejecutable (NEURAL_FORGE_TARGET_EXE) se toma de Neural Forge", "Neural Forge"},
                      {"vkbasalt", "ENABLE_VKBASALT", "Los filtros de vkBasalt", "Filtros de vkBasalt"}};
  /* (v1.25) ENABLE_MAKO no longer comes out here (Rodolfo: «el parametro, de hecho escondelo», «el toggle debe depender del
     que incluye gamescope o sin escalar»): it is set by itself (integ::paraLinea). Without gamescope it is on; with
     gamescope, only in the game with frame generation on, and its upscaling never goes with gamescope («Reescalar con»,
     below) */
  /* (v1.18) vkDaedalus's and vkBasalt's, apart and folded (Rodolfo: «esconde los parametros de vksaedalus y vkbasalt en un
     dropdown si estan o no instalados, en el menu de activacion, recordando al usuario junto al boton de dropdown que
     SpatialHub tiene su propio sistema de sombreadores y efectos»): they go after the others, with their note in the
     header */
  auto esAjena = [](const char *clave) { return std::strcmp(clave, "vkdaedalus") == 0 || std::strcmp(clave, "vkbasalt") == 0; };
  for (const Var &v : vars) {
    if (hideGameLayers || esAjena(v.clave)) continue;
    if (std::strcmp(v.clave, "neural_forge") == 0 && !forgepresence::available()) continue;
    const bool puesto = val(v.clave) == "1";
    const size_t k = interruptor(v.clave, idioma::tr(v.claro), idioma::tr(v.ayuda));
    if (std::strcmp(v.clave, "neural_forge") == 0) {
      /* (3.5.6) with two GPUs, only the route that hands the finished frame to the viewer: the switch then says on which card */
      const integ::ForgeRoute route = integ::forgeRoute(ef);
      if (!route.allowed) {
        st.items[k].apagado = true;
        st.items[k].valor = false;
        st.items[k].nota = forgeWhyText(route.why);
        continue;
      }
      if (route.sink) st.items[k].nota = forgeSinkNote(route);   /* a game's own executable, below, still says itself */
    }
    if (st.items[k].nota.empty()) st.items[k].nota = std::string(v.nombre) + (puesto ? "=1" : "");
    /* (v1.18) turned off here because the game crashed with it (spatialhub game): it comes out off, with the time */
    if (!jid.empty() && puesto && std::strcmp(v.clave, "neural_forge") == 0 &&
        fileExists(rutaEstadoOdyssey(("nf-apagado-" + jid).c_str()))) {
      std::string txt;
      readSmallFile(rutaEstadoOdyssey(("nf-apagado-" + jid).c_str()), txt);
      long hora = 0;
      if (const size_t h = txt.find("hora = "); h != std::string::npos) hora = std::atol(txt.c_str() + h + 7);
      char cuando[32] = "";
      if (hora > 0) {
        const time_t tt = (time_t)hora;
        std::strftime(cuando, sizeof cuando, "%d/%m %H:%M", std::localtime(&tt));
      }
      st.items[k].valor = false;
      st.items[k].nota = idioma::trf("Apagado aquí: el juego se cerró con él por un fallo de la tarjeta ({}). Ponlo para probar otra vez.", {cuando});
      continue;
    }
    /* a game's: the executable that goes with Neural Forge (it is not asked for: it is taken from Neural Forge) */
    if (!jid.empty() && puesto && std::strcmp(v.clave, "neural_forge") == 0 && !st.items[k].apagado) {   /* (3.0.6) an inactive one says why */
      const std::string exe = integ::exeDe(e, jid);
      if (!exe.empty()) st.items[k].nota = "NEURAL_FORGE_TARGET_EXE=" + exe;
      /* (v1.18) without the executable, Neural Forge does not know which of the game's processes to go into (Rodolfo:
         «needs the game added to their list»): its Setup tab does that */
      else st.items[k].nota = idioma::tr("No está en la lista de Neural Forge: añádelo en su pestaña Setup");
    }
    /* (2.7.0) Neural Forge's app, opened in the background for the game when it is not running (neural_forge_app.h). One
       setting for every game, in serve.conf */
    if (puesto && std::strcmp(v.clave, "neural_forge") == 0) {
      const std::map<std::string, std::string> conf = ajuste::leerServeConf();
      const auto it = conf.find(nfapp::kSetting);
      Hud::ItemPanel ap;
      ap.tipo = Hud::ItemPanel::Interruptor, ap.rotulo = idioma::tr("Abrir Neural Forge en segundo plano");
      ap.valor = it == conf.end() || strTrim(it->second) != "0";
      ap.nota = idioma::tr("Al iniciar el juego, Neural Forge queda minimizado. Puedes controlarlo desde Efectos.");
      ap.ayuda = idioma::tr("Al abrirse, Neural Forge pone al día su capa y su envoltorio de NGX, y en su ventana están la tecla, el estado y los ajustes. Sigue abierto al cerrar el juego. Vale para todos los juegos.");
      pon(ap, "integ:nf_app_fondo");
    }
    /* (v1.18) with Neural Forge on, its model on the second card: NEURAL_FORGE_OFFLOAD_GPU with the card and its link
       (Rodolfo: «remember to consider some users use x8»; see integ::secundariaNf) */
    /* (2.6.12) only without a TARJETA GRÁFICA section (one discrete card): there, «Neural Forge procesa en» says it */
    if (puesto && std::strcmp(v.clave, "neural_forge") == 0 && integ::tarjetasParaJuego().size() <= 1) {
      integ::Secundaria s;
      const bool hay = integ::secundariaNf(s, integ::pciJuego());
      const bool offload = val("nf_offload") == "1";
      const std::string propia = jid.empty() ? std::string() : integ::gpuDe(e, jid);
      const std::string g = !propia.empty() ? propia : (hay ? s.valor() : std::string());
      if (hay || offload) {   /* (v1.86) without a second card there is nothing to choose */
        const size_t ko = interruptor("nf_offload", std::string("NEURAL_FORGE_OFFLOAD_GPU") + (offload && !g.empty() ? "=" + g : ""),
                                      idioma::tr("El modelo de Neural Forge en la segunda tarjeta (su offloading), no en la del juego. Cada cuadro cruza el PCIe hasta ella y vuelve: con x4 o x8 puede ir más lento que en la tarjeta del juego. Neural Forge pide una NVIDIA RTX 40 o más nueva."));
        if (hay) {
          std::string nota = s.nombre + " · PCIe " + std::to_string(s.gen) + ".0 x" + std::to_string(s.ancho);
          if ((s.ancho > 0 && s.ancho < 16) || (s.gen > 0 && s.gen < 4))
            nota += " · " + std::string(idioma::tr("cada cuadro va y vuelve por ahí: puede ir más lento que en la tarjeta del juego"));
          /* (v1.18) with the game on a card other than the monitor's, Neural Forge's second one is the monitor's: each game
             frame already crosses through there (Neural Forge asks for the monitor on the game's card) */
          if (s.delMonitor) nota += " · " + std::string(idioma::tr("también da el monitor 3D: cada cuadro del juego ya cruza hasta ella"));
          st.items[ko].nota = nota;
        } else {
          st.items[ko].pastilla = idioma::tr("Sin segunda tarjeta");
          st.items[ko].ayuda = idioma::tr("No hay una segunda tarjeta NVIDIA: el modelo se queda en la del juego");
        }
      }
    }
  }
  /* (v1.18) the user's parameters: each with its checkbox and its cross, the button that detects other programs' ones with its list to add
     them, and the field for one written by hand. (v1.86) And the same for the commands and the options (ownlist.h); «Otros parámetros»,
     the loose field, went away: what it carried comes out here as pieces, and several can be typed at once */
  {
    Hud::ItemPanel bd;
    bd.tipo = Hud::ItemPanel::Boton, bd.rotulo = idioma::tr("Lo de otros programas");
    bd.nota = idioma::tr("Busca parámetros, comandos y opciones en lo instalado y en tus líneas de Steam");
    bd.valorTexto = idioma::tr("Detectar"), bd.valor = true;
    if (!g_integDetectado) pon(bd, "integ:detectar");
  }
  ownRows(ownlist::kVariables, idioma::tr("Añadir un parámetro"), "VARIABLE=valor", idioma::tr("Va delante del juego. Escríbelo y pulsa Intro: queda encendido en la lista, con su casilla y su aspa. Puedes escribir varios."));
  /* (2.6.32) the game's own WSI words, left out of its line (integ::ignoredWsiWords; since 3.0.4 everywhere MAKO or lsfg-vk does
     not generate in the game): what is kept stays as the user wrote it, and here it is said that the line goes without it */
  if (const std::vector<std::string> ignored = integ::ignoredWsiWords(integ::paraLinea(e, jid)); !ignored.empty()) {
    std::string words;
    for (const std::string &w : ignored) words += (words.empty() ? "" : " ") + w;
    Hud::ItemPanel nx;
    nx.tipo = Hud::ItemPanel::Nota;
    nx.rotulo = idioma::trf("Se ignora {}: las variables de la capa WSI de gamescope solo van con MAKO o lsfg-vk generando cuadros en el juego", {words});
    pon(nx, "");
  }

  /* (v1.18) vkDaedalus and vkBasalt, folded. With any on the section comes out open: what is on is not hidden */
  if (!hideGameLayers) {
    const bool algunaPuesta = val("vkdaedalus") == "1" || val("vkbasalt") == "1" || val("vkdaedalus_run") == "1";
    Hud::ItemPanel sp;
    sp.tipo = Hud::ItemPanel::Seccion, sp.rotulo = "vkDaedalus · vkBasalt", sp.talCual = true, sp.plegable = true;
    sp.nota = idioma::trf("{} ya trae sus sombreadores y efectos: pestaña Efectos", {st.productName()});
    sp.valor = algunaPuesta || seccionesAbiertas().count("integ-ajenas") > 0;
    pon(sp, "plegar:integ-ajenas");
    if (sp.valor) {
      for (const Var &v : vars)
        if (esAjena(v.clave)) {
          const size_t k = interruptor(v.clave, idioma::tr(v.claro), idioma::tr(v.ayuda));
          if (st.items[k].nota.empty()) st.items[k].nota = std::string(v.nombre) + (val(v.clave) == "1" ? "=1" : "");
        }
      interruptor("vkdaedalus_run", "vkdaedalus-run", idioma::tr("Arranca el juego a través de vkdaedalus-run"));
    }
  }

  /* COMMANDS: what goes in front of the game, and what goes behind (v1.86, in lists like the parameters) */
  sec.rotulo = idioma::tr("COMANDOS");
  pon(sec, "");
  ownRows(ownlist::kCommands, idioma::tr("Añadir un comando"), "gamemoderun", idioma::tr("Corre delante del juego, justo antes de %command%. Escríbelo y pulsa Intro: queda encendido en la lista, con su casilla y su aspa."));
  sec.rotulo = idioma::tr("OPCIONES DEL JUEGO");
  pon(sec, "");
  ownRows(ownlist::kOptions, idioma::tr("Añadir una opción"), "--launcher-skip", idioma::tr("Va detrás de %command%: se le pasa al juego. Escríbela y pulsa Intro: queda encendida en la lista, con su casilla y su aspa."));

  /* (v1.18) THIS game's frame generation: its MAKO profile, by its executable (the one the viewer noted on seeing it, or
     the one in Neural Forge's list) */
  /* (3.0.12) with or without MAKO: Weft needs nothing in the game. Its model first (the games' default, Weft, MAKO FG or LSFG),
     then the chosen one's rows */
  if (!jid.empty()) {
    Hud::ItemPanel sfg;
    sfg.tipo = Hud::ItemPanel::Seccion, sfg.rotulo = idioma::tr("GENERACIÓN DE CUADROS");
    pon(sfg, "");
    const std::string exe = mako::exeDeJuego(jid, integ::exeDe(e, jid));
    Hud::ItemPanel ne;
    ne.tipo = Hud::ItemPanel::Nota;
    if (exe.empty()) {
      ne.rotulo = idioma::tr("Ábrelo una vez con el 3D para saber su ejecutable (su generación de cuadros va por él).");
      pon(ne, "");
    } else {
      /* (v1.25) with gamescope MAKO only comes in with the generation on: it is said */
      const bool weftOnly = hideGameLayers || !gameGeneratorAvailable();
      ne.rotulo = exe + (weftOnly || val("gamescope") != "1" ? std::string() : " · " + std::string(idioma::tr("con gamescope, MAKO solo entra en el juego con la generación encendida")));
      pon(ne, "");
      filasModeloJuego(st, ids, exe, &confLoaded, &confNow, weftOnly);
      if (!weftOnly && !weftprofile::rules(weftprofile::of(exe, fgScreenKey()))) filasPerfilMako(st, ids, exe, jid, &confLoaded, &confNow);
    }
  }
  /* (v1.18) the game's card, with the 3D monitor on another one (Rodolfo: «haz una opcion de offload con el monitor
     conectado a otra tarjeta tambien»; see integ::tarjetasParaJuego): with two or more discrete ones */
  if (const std::vector<integ::TarjetaJuego> &tjs = integ::tarjetasParaJuego(); tjs.size() > 1) {
    sec.rotulo = idioma::tr("TARJETA GRÁFICA");   /* (v1.86) it went inside PARÁMETROS (and in a game's, inside its frame generation) */
    pon(sec, "");
    /* (2.6.12) Rodolfo: «solo permite que se asigne en ese campo la tarjeta que muestra el cuadro, y que abajo decida cual
       renderiza, si ambas son iguales actua normal» and «solo ofrece la tarjeta que lo enseña en el hub cuando esta conectada
       al monitor actual, si no haz el display en la normal». The game's card is the one that drives the current monitor
       (integ::pciJuego: SpatialHub's display, else the 3D monitor, else the boot card); below, where Neural Forge's model runs */
    const std::string pj = integ::pciJuego();
    const integ::TarjetaJuego *juego = nullptr;
    for (const integ::TarjetaJuego &x : tjs)
      if ((pj.empty() && x.predeterminada) || x.pci == pj) juego = &x;
    if (juego) {
      /* (2.6.20) and again a card to DRAW on can be chosen, here for what is being looked at (a game's own rules over
         everybody's, which is also the Offload section's «Tarjeta de render»): `tarjeta_render`. The first one is always the
         card that shows the game; with another, the viewer's card is the one opposite to the game's (offload.h) */
      const std::string drawn = offload::drawingCard(integ::offloadCards(), strTrim(val("tarjeta_render")), juego->pci);
      const integ::TarjetaJuego *draws = juego;
      Hud::ItemPanel tj;
      tj.tipo = Hud::ItemPanel::Opciones, tj.rotulo = idioma::tr("Tarjeta del juego"), tj.elegido = 0, tj.propio = propio("tarjeta_render");
      tj.opciones.push_back(!pj.empty() ? idioma::trf("La del monitor · {}", {juego->nombre}) : juego->nombre);
      tj.ayudas.push_back(!pj.empty() ? std::string(idioma::tr("La que da el monitor actual: el juego se dibuja donde se muestra, sin copias"))
                                      : std::string(idioma::tr("La predeterminada: no se sabe qué tarjeta da el monitor actual")));
      for (const integ::TarjetaJuego &x : tjs) {
        if (&x == juego || pj.empty()) continue;   /* without knowing which card shows the game there is nothing to choose against */
        if (x.pci == drawn) tj.elegido = (int)tj.opciones.size(), draws = &x;
        tj.opciones.push_back(x.nombre);
        tj.ayudas.push_back(idioma::trf("Se dibuja en la {}; la {} lo muestra y lleva el visor. Cada cuadro cruza una vez. Vale al volver a abrir el juego.", {x.nombre, juego->nombre}));
      }
      pon(tj, "integ:tarjeta_render");
      juego = draws;   /* below, where Neural Forge's model runs: against the card that draws */
      integ::Secundaria s;
      if (forgepresence::available() && val("neural_forge") == "1" && integ::secundariaNf(s, juego->pci)) {
        /* (2.6.25) the ways Neural Forge has of using that card (nfSecondCardRows). Whether it shows the frame itself and where
           the model acts are settings Neural Forge keeps: read from its files, for this game or for all */
        const bool steamGame = jid.empty() || !stores::isOther(jid);
        const nfctl::Saved kept = neuralNfSaved(steamGame ? jid : std::string());
        NfSecondCard c;
        c.gameCard = juego->nombre, c.secondCard = s.nombre;
        c.link = "PCIe " + std::to_string(s.gen) + ".0 x" + std::to_string(s.ancho);
        c.in = integ::nfInput(ef, nfctl::secondPresentOn(kept.value("second_gpu_present")), nfctl::placementOf(kept.value("placement")));
        if (const compositorcard::Card desk = compositorcard::compositorCard(); desk.source == compositorcard::Source::Wayland && !desk.pci.empty()) {
          c.in.desktopOnSecond = desk.pci == s.pci ? launchdecision::Tri::Yes : launchdecision::Tri::No;
          for (const integ::TarjetaJuego &x : tjs)
            if (x.pci == desk.pci && desk.pci != s.pci) c.desktopCard = x.nombre;
          if (c.desktopCard.empty() && desk.pci != s.pci) c.desktopCard = desk.pci;
        }
        c.own = propio("nf_offload") || propio("nf_trial") || (!jid.empty() && steamGame && kept.own("second_gpu_present"));
        c.steamGame = steamGame;
        if (c.in.mode == launchdecision::NfMode::SecondShows) c.live = nfctl::nowOf(neuralNfStatus()).secondCard;
        Hud::ItemPanel nf, comes;
        nfSecondCardRows(c, nf, comes);
        nf.estadosOpc.resize(4);
        nf.estadosOpc[2] = nf.estadosOpc[3] = 2;
        nf.ayudas.resize(4);
        nf.ayudas[0] = idioma::trf("Usa la tarjeta del juego: {}.", {c.gameCard});
        const integ::ForgeRoute route = integ::forgeRoute(ef);
        nf.nota = !route.allowed ? forgeWhyText(route.why) : nf.ayudas[0];
        nf.ayudas[2] = nf.ayudas[3] = forgeWhyText(launchdecision::ForgeWhy::OneCardBlocked);
        if (route.sink) {   /* (3.5.6) the route decides the card: the row only says which */
          nf.nota = forgeSinkNote(route);
          for (size_t o = 0; o < nf.estadosOpc.size(); o++) nf.estadosOpc[o] = 2, nf.ayudas[o] = nf.nota;
        }
        pon(nf, "integ:nf_tarjeta");

      }
    }
  }
  /* (3.5.12) the game's CPU cores (cpu_placement.h), only on a CPU with two L3 sizes, where it applies (Rodolfo: options only
     where they apply). `spatialhub game` pins the game once at its start and serve moves our helpers to the other side while
     it runs; everything goes back when it ends. (3.6.2) Only while serve.conf turns CPU placement on (cpu_placement = on), as
     it is off by default: with it off the row would change nothing */
  static const cpuplace::Topology cpus = cpuplace::readTopology();
  if (cpus.split() && cpuplace::placementOn(ajuste::leerServeConf())) {
    sec.rotulo = idioma::tr("PROCESADOR");
    pon(sec, "");
    const std::string cache = cpuplace::listText(cpus.cache), other = cpuplace::listText(cpus.other);
    Hud::ItemPanel cc;
    cc.tipo = Hud::ItemPanel::Opciones, cc.rotulo = idioma::tr("Núcleos del juego"), cc.propio = propio("cpu_cores");
    cc.elegido = (int)cpuplace::coresOf(val("cpu_cores"));
    cc.opciones = {idioma::tr("Automático"), idioma::tr("Caché 3D"), idioma::tr("Frecuencia"), idioma::tr("Sin cambiar")};
    cc.ayudas = {idioma::trf("Mientras juegas, el juego va a los núcleos con más caché ({}) y los procesos de SpatialHub a los demás ({}). Al cerrarlo, todo vuelve a todos los núcleos.", {cache, other}),
                 idioma::trf("El juego, en los núcleos con caché 3D ({}, {}); los procesos de SpatialHub, en los otros. Vale al volver a abrir el juego.", {cache, cpuplace::sizeText(cpus.cacheKiB)}),
                 idioma::trf("Para juegos que prefieren reloj: el juego, en los núcleos de más frecuencia ({}); los procesos de SpatialHub, en los de caché. Vale al volver a abrir el juego.", {other}),
                 idioma::tr("SpatialHub no toca los núcleos de este juego.")};
    /* GameMode's own pinning, or a taskset of the user's, comes first, as the launch stands aside for them: the two sides cannot
       be chosen then, with the reason on them and under the row (a row of options this wide has no room for a note under its name) */
    std::string held = cpuCoresHeldBy(val("comando"));
    if (!held.empty()) cc.estadosOpc = {0, 2, 2, 0}, cc.ayudas[1] = cc.ayudas[2] = held;
    /* a game whose line goes without `spatialhub game` (nothing else needs it) is pinned by nobody: Automático cannot keep its
       promise there, and is greyed with the reason; Caché 3D or Frecuencia bring the wrapper into the line */
    else if (cpuplace::coresOf(val("cpu_cores")) == cpuplace::Cores::Auto && !integ::recipeOf(e, jid).gameWrapper) {
      held = idioma::tr("Este juego se abre sin el lanzador de SpatialHub: en Automático sus núcleos no cambian. Con Caché 3D o Frecuencia, SpatialHub lo añade a su línea y coloca el juego.");
      cc.estadosOpc = {2, 0, 0, 0}, cc.ayudas[0] = held;
    }
    pon(cc, "integ:cpu_cores");
    if (!held.empty()) {
      Hud::ItemPanel n;
      n.tipo = Hud::ItemPanel::Nota, n.rotulo = held;
      pon(n, "");
    }
  }
  /* (v1.18) HDR. Rodolfo: «añade el poder activar y apagar hdr con un boton, detecta en automatico si activas el de
     gamescope o el del juego de acuerdo a lo que aplique, y que tambien se pueda desactivar o activar individualmente». A
     button that sets or removes both settings (`hdr_gamescope`, `hdr_juego`); the line carries what applies of each one
     (integ::linea) and its note says what it is setting now. The two loose ones hang from it (Rodolfo: «Que solo el boton
     principal de hdr se muestre directo, que los demas esten en un dropdown que parta de el»): the button is a foldable
     switch, like the effects, with the arrow and the label on the left (they unfold: sub 1) and the lozenge on the right
     (turns on); folded by default, and what is open is remembered with the other sections */
  sec.rotulo = "HDR", sec.talCual = true;
  pon(sec, "");
  sec.talCual = false;
  {
    const bool gsOn = val("gamescope") == "1";
    const bool hg = val("hdr_gamescope") == "1", hj = val("hdr_juego") == "1";
    const bool aplGs = gsOn && hg && confNow[optconflict::kHdrGamescope];   /* (3.0.6) an inactive one is not applied */
    Hud::ItemPanel m;
    const bool abierto = seccionesAbiertas().count("integ-hdr") > 0;
    m.tipo = Hud::ItemPanel::Interruptor, m.rotulo = "HDR", m.valor = hg || hj;
    m.pildora = true, m.plegable = true, m.desplegada = abierto, m.bloque = 0;
    m.propio = propio("hdr_gamescope") || propio("hdr_juego");
    m.ayuda = idioma::tr("Enciende el HDR que toque: el de gamescope si el juego va dentro de gamescope, y el del propio juego");
    if (m.valor) {
      m.nota = aplGs && hj ? idioma::tr("Ahora: el de gamescope y el del juego")
               : aplGs ? idioma::tr("Ahora: solo el de gamescope")
               : hj && !gsOn ? idioma::tr("Ahora: el del juego, por Wayland; así el 3D no lo reconoce como juego de Steam")
               : hj ? idioma::tr("Ahora: solo las variables del juego; gamescope no le da HDR")
               : idioma::tr("Ahora no pone nada: este juego no usa gamescope");
    }
    pon(m, "integ:hdr");
    if (abierto) {
      if (gsOn) {   /* (v1.86) only where it applies */
        const size_t kg = interruptor("hdr_gamescope", idioma::tr("HDR de gamescope"), "--hdr-enabled");
        st.items[kg].bloque = 0;
        if (hg && !st.items[kg].apagado) st.items[kg].nota = idioma::tr("Va con la capa WSI de gamescope y __NV_DISABLE_EXPLICIT_SYNC=1 en el juego, para que gamescope no se caiga");
      }
      const size_t kj = interruptor("hdr_juego", idioma::tr("HDR del juego"),
                                    gsOn ? "PROTON_ENABLE_HDR=1 DXVK_HDR=1" : "PROTON_ENABLE_WAYLAND=1 PROTON_ENABLE_HDR=1 DXVK_HDR=1");
      st.items[kj].bloque = 0;
      if (hj && !gsOn) st.items[kj].nota = idioma::tr("Va por Wayland en vez de X11: el 3D no lo reconoce como juego de Steam");
    }
  }
  /* GAMESCOPE (Rodolfo: «no menciones de que es, solo da a elegir la resolucion de salida y la de renderizado, solo
     las abreviaturas»; and the upscaling, which turns gamescope on, with FSR and NIS) */
  /* (v1.27) the FPS limit (Rodolfo: «si quiero un refresh rate limitado, que se autoajusten para que no se conflictuen y no
     causen los tirones»). A single one, and our layer applies it inside the game: gamescope and MAKO need not be touched */
  if (val("odysseyvk") == "1") {   /* (v1.86) our layer applies it: without ODYSSEYVK=1 it does nothing */
    sec.rotulo = idioma::tr("FLUIDEZ");   /* (v1.38) it went under REESCALADO, which moved up */
    pon(sec, "");
    /* «Pantalla» (Rodolfo: «siempre considera el max de cada monitor», «un limite bajo como el de 75 si no corre en fifo
       corre horrendo», «no te lo exijo, pero detectalo»): forced FIFO, one frame per refresh of the screen the game runs
       on, 165 on one and 75 on another. It is not the default: it is chosen */
    /* and «Automático», the default («en un monitor moderno no me afecta pero en un crt si»): FIFO only if the screen the
       game goes to has a low refresh; `spatialhub game` decides it on launching */
    static const int kLim[8] = {-2, -1, 30, 45, 60, 90, 120, 0};
    Hud::ItemPanel lf;
    lf.tipo = Hud::ItemPanel::Opciones, lf.rotulo = idioma::tr("Límite de FPS"), lf.elegido = -1, lf.propio = propio("fps");
    const std::string vf = val("fps");
    const int puesto = vf == "pantalla" ? -1 : (vf == "0" ? 0 : (std::atoi(vf.c_str()) >= 10 ? std::atoi(vf.c_str()) : -2));
    const std::string ay = idioma::tr("Limita los cuadros de verdad del juego, dentro del juego (con ODYSSEYVK=1), y los presenta sincronizados con la pantalla (FIFO). Gamescope y MAKO no chocan con él: MAKO genera los que falten hasta el refresco. Vale al volver a abrir el juego.");
    for (int k = 0; k < 8; k++) {
      if (kLim[k] == puesto) lf.elegido = k;
      lf.opciones.push_back(kLim[k] == 0 ? std::string(idioma::tr("Sin límite"))
                            : kLim[k] == -1 ? std::string(idioma::tr("Pantalla"))
                            : kLim[k] == -2 ? std::string(idioma::tr("Automático")) : std::to_string(kLim[k]));
      lf.ayudas.push_back(kLim[k] == 0 ? std::string(idioma::tr("El juego presenta como él quiera: ni límite ni sincronía forzada"))
                          : kLim[k] == -1 ? std::string(idioma::tr("Sincronizado con la pantalla en la que corre el juego (FIFO): un cuadro por refresco, como mucho el máximo de esa pantalla. Con un refresco bajo, sin esto se ve a saltos. Vale al volver a abrir el juego."))
                          : kLim[k] == -2 ? std::string(idioma::tr("Mira a qué pantalla va el juego al abrirlo: en una de refresco bajo (un CRT a 75 Hz) lo sincroniza con ella (FIFO); en una de 100 Hz o más lo deja presentar como quiera."))
                                          : ay);
    }
    if (lf.elegido < 0) lf.elegido = 8, lf.opciones.push_back(std::to_string(puesto)), lf.ayudas.push_back(ay);
    /* (3.0.6) «Pantalla» forces FIFO, which LSFG does not take (option_conflicts.h): in grey with LSFG on, and said */
    lf.estadosOpc.assign(lf.opciones.size(), 0);
    std::string fpsWhy = conflictInactive(confLoaded, confNow, optconflict::kFpsDisplay);
    if (fpsWhy.empty() && puesto != -1) fpsWhy = conflictWhy(confNow, optconflict::kFpsDisplay);
    if (!fpsWhy.empty()) lf.estadosOpc[1] = 2, lf.ayudas[1] = fpsWhy;
    pon(lf, "integ:fps");
    if (!fpsWhy.empty()) {   /* a row of options this wide has no room for a note under its name: the reason goes under it */
      Hud::ItemPanel n;
      n.tipo = Hud::ItemPanel::Nota, n.rotulo = fpsWhy;
      pon(n, "");
    }
  }

  /* GAMESCOPE, folded while not used (the same: «que ese se esconda») */
  sec.rotulo = "GAMESCOPE";
  sec.talCual = true, sec.plegable = true;
  sec.valor = val("gamescope") == "1" || seccionesAbiertas().count("integ-gamescope") > 0;
  sec.nota = val("gamescope") == "1" ? std::string() : std::string(idioma::tr("apagado"));
  pon(sec, "plegar:integ-gamescope");
  const bool gsAbierto = sec.valor;
  sec.talCual = false, sec.plegable = false, sec.valor = false, sec.nota.clear();
  if (gsAbierto) {
    const size_t kg = interruptor("gamescope", "Gamescope", "");
    /* (v1.18) the variable that goes with gamescope, stated (see integ::linea) */
    if (val("gamescope") == "1" && val("otros").find("GAMESCOPE_WSI=") == std::string::npos &&
        val("hdr_gamescope") != "1")   /* with gamescope's HDR it goes with its layer */
      st.items[kg].nota = idioma::tr("Los juegos van por la capa WSI de gamescope con __NV_DISABLE_EXPLICIT_SYNC=1; solo los que generan cuadros con MAKO o lsfg-vk van por Xwayland con DISABLE_GAMESCOPE_WSI=1. MAKO no reescala");
  }
  /* (v1.36) Steam's overlay, next to gamescope: it is turned on with it. What Steam says now, in the note */
  if (!preview && gsAbierto && val("gamescope") == "1" && !stores::isOther(jid)) {   /* (1.98) Steam's own: not in another store's game */
    const size_t ks = interruptor("superposicion", idioma::tr("Superposición de Steam"),
                                  idioma::tr("Dentro de gamescope, Steam sabe por ella que el juego tiene el foco: sin ella no le activa el mando. Se enciende al poner gamescope; apagada aquí, no se toca la de Steam."));
    if (val("superposicion") == "1") {
      std::vector<std::string> ids;
      if (!jid.empty()) ids.push_back(jid);
      else ids = idsDe(juegos);
      const size_t n = integ::superposicionApagada(ids).size();
      st.items[ks].nota = n == 0 ? std::string(idioma::tr("Encendida en Steam"))
                          : integ::steamAbierto() ? idioma::trf("Apagada en Steam en {}: se enciende al cerrarlo", {n == 1 ? std::string(idioma::tr("un juego")) : idioma::trf("{} juegos", {std::to_string(n)})})
                                                  : std::string(idioma::tr("Se está encendiendo en Steam"));
    }
  }
  if (gsAbierto && val("gamescope") == "1") {
    interruptor("pantalla_completa", idioma::tr("Pantalla completa"), "-f");
    interruptor("cursor", idioma::tr("Atrapar el cursor"), "--force-grab-cursor");
    /* (v1.27) gamescope's adaptive sync (Rodolfo: «si quiero adaptativo, o si tengo el monitor asi»). Off by default: it
       could not be measured here (the test compositor has no screen) */
    interruptor("vrr", idioma::tr("Sincronía adaptativa (VRR)"), idioma::tr("Gamescope sigue el ritmo del juego cuando la pantalla tiene la frecuencia variable activa · --adaptive-sync"));
    ownRows(ownlist::kGamescope, idioma::tr("Añadir una opción de gamescope"), "-r 60", idioma::tr("Las que no tienen fila aquí. Escríbela y pulsa Intro: queda encendida en la lista, con su casilla y su aspa."));
  }

  if (preview) {
    // Folds only change layout. Erase every other action, including dropdown
    // subcommands, so keyboard, controller and mouse share the same guard.
    for (size_t i = globalStart; i < ids.size(); ++i) {
      if (ids[i].empty() || ids[i].rfind("plegar:", 0) == 0) continue;
      auto &row = st.items[i];
      ids[i].clear();
      row.apagado = true;
      row.borrable = false;
      row.estadosOpc.assign(row.opciones.size(), 2);
      if (row.tipo == Hud::ItemPanel::Boton) row.valor = false;
    }
    return;
  }
  /* (1.98) another store's game: what goes in each of its own fields, by the name that store gives them, and whether its file says it */
  if (stores::isOther(jid)) {
    const int t = stores::storeOf(jid);
    const std::string store = stores::info(t).name;
    std::string upper = store;
    for (char &c : upper) c = (char)std::toupper((unsigned char)c);
    sec.rotulo = idioma::trf("EN {}", {upper});
    pon(sec, "");
    const integ::Recipe r = integ::recipeOf(e, jid);
    const std::vector<stores::Field> fields = stores::fields(jid, r);
    for (const stores::Field &f : fields) {
      Hud::ItemPanel l;
      l.tipo = Hud::ItemPanel::Boton, l.rotulo = f.name, l.nota = f.value, l.valor = false;
      l.ayuda = idioma::trf("Así se llama ese campo en {}: lo tuyo que había en él se queda, y esto va junto", {store});
      pon(l, "");
    }
    if (fields.empty()) {
      Hud::ItemPanel n;
      n.tipo = Hud::ItemPanel::Nota, n.rotulo = idioma::trf("Nada: {} arranca el juego tal cual", {store});
      pon(n, "");
    }
    if (accounts::ofId(jid) >= 0 && accounts::available(accounts::ofId(jid))) {   /* installed from here: and removed from here */
      bool inst = false;
      for (const Juego &j : juegos)
        if (j.id == jid) inst = j.installed;
      if (inst) {
        Hud::ItemPanel u;
        u.tipo = Hud::ItemPanel::Boton, u.rotulo = idioma::trf("Desinstalar {}", {nombreJuego});
        u.nota = idioma::tr("Borra sus archivos del disco; sigue en tu biblioteca para volver a instalarlo");
        const bool armed = armedReset("uninstall:" + jid);
        u.valorTexto = armed ? idioma::tr("¿Seguro? Pica otra vez") : idioma::tr("Desinstalar"), u.valor = true, u.peligro = armed;
        pon(u, "uninstall:" + jid);
      }
    }
    if (!stores::writable(t)) {   /* (1.98) Epic, GOG, Amazon: SpatialHub launches it, with this, each time */
      Hud::ItemPanel n;
      n.tipo = Hud::ItemPanel::Nota, n.rotulo = idioma::trf("Se aplica cada vez que lo lanzas desde aquí, con {}: no hay nada que escribir.", {accounts::tool(t - stores::kEpic)});
      pon(n, "");
    }
    Hud::ItemPanel b;
    b.tipo = Hud::ItemPanel::Boton;
    const auto it = e.juegos.find(jid);
    const bool upToDate = stores::upToDate(jid, r, it == e.juegos.end() ? std::string() : it->second.written);
    const bool open = t != stores::kLutris && stores::isOpen(t);
    const std::string file = stores::fileOf(jid);
    if (upToDate) {
      b.rotulo = idioma::trf("{} está al día", {store});
      b.nota = file, b.valorTexto = idioma::tr("Escribir"), b.valor = false;
    } else if (open) {
      b.rotulo = idioma::trf("{} está abierto: reescribe su archivo con lo que tiene en memoria", {store});
      b.nota = idioma::tr("Se escribe solo en cuanto lo cierres");
      b.valorTexto = idioma::trf("Al cerrar {}", {store}), b.valor = !integ::storesMarkSet();
    } else {
      b.rotulo = idioma::tr("Por escribir en su archivo");
      b.nota = file, b.valorTexto = idioma::tr("Escribir ahora"), b.valor = true;
    }
    if (stores::writable(t)) pon(b, "integ:escribir");
    if (hayJuego && !jj->second.propios.empty()) {
      Hud::ItemPanel v;
      v.tipo = Hud::ItemPanel::Boton, v.rotulo = idioma::tr("Volver a lo de todos los juegos");
      v.nota = idioma::tr("Este juego deja lo suyo y toma lo de todos");
      v.valorTexto = idioma::tr("Como todos"), v.valor = true;
      pon(v, "integ:como_todos");
    }
    return;
  }
  /* THE LINE: the one that goes to Steam, with its Copiar button, and whether it still has to be written */
  sec.rotulo = idioma::tr("LÍNEA DE STEAM");
  pon(sec, "");
  {
    Hud::ItemPanel l;
    l.tipo = Hud::ItemPanel::Linea, l.valorTexto = integ::linea(integ::paraLinea(e, jid), jid.empty() ? std::string() : integ::exeDe(e, jid), jid.empty() ? std::string() : integ::gpuDe(e, jid), integ::makoEscalaDe(e, jid));
    l.rotulo = idioma::tr("Nada: Steam arranca el juego tal cual");
    l.valor = ahoraSeg() < g_copiadoHasta;
    l.nota = idioma::tr(l.valor ? "Copiado" : "Copiar");
    l.ayuda = jid.empty() ? idioma::tr("La de los juegos sin nada propio. Con Steam abierto puedes pegarla tú: Propiedades del juego → General → Opciones de lanzamiento.")
                          : idioma::tr("Con Steam abierto puedes pegarla tú: Propiedades del juego → General → Opciones de lanzamiento.");
    if (l.valorTexto.empty()) l.nota.clear();
    pon(l, "integ:copiar");
  }
  {
    Hud::ItemPanel b;
    b.tipo = Hud::ItemPanel::Boton;
    // Only Steam's write status needs the whole-library comparison.
    const int n = haySteam ? (int)integ::porEscribir(e, appids, steam).size() : 0;
    const bool abierto = integ::steamAbierto();
    if (!haySteam) {
      b.rotulo = idioma::tr("No se encontró la configuración de Steam");
      b.nota = errSteam, b.valorTexto = idioma::tr("Escribir"), b.valor = false;
    } else if (n == 0) {
      b.rotulo = idioma::tr("Steam está al día");
      b.nota = idioma::tr("Cada juego tiene en Steam la línea que sale de aquí");
      b.valorTexto = idioma::tr("Escribir"), b.valor = false;
    } else {
      b.rotulo = n == 1 ? std::string(idioma::tr("1 juego con la línea por escribir"))
                        : idioma::trf("{} juegos con la línea por escribir", {std::to_string(n)});
      if (!abierto) {
        b.nota = idioma::tr("Steam está cerrado: se escribe ya (antes se guarda una copia de su configuración)");
        b.valorTexto = idioma::tr("Escribir ahora"), b.valor = true;
      } else if (integ::hayMarca()) {
        b.nota = idioma::tr("Steam está abierto: se escribe solo en cuanto lo cierres");
        b.valorTexto = idioma::tr("Esperando a Steam"), b.valor = false;
      } else {
        b.nota = idioma::tr("Steam está abierto: solo lee esto al arrancar y lo reescribe al salir");
        b.valorTexto = idioma::tr("Al cerrar Steam"), b.valor = true;
      }
    }
    pon(b, "integ:escribir");
    /* (3.0.4) Rodolfo: «siempre que haya parámetros pendientes ofrece cerrar y aplicar los nuevos» (close_and_apply.h): Steam is
       closed, the lines written and Steam opened again. With a game running, it is said, and the first press only asks */
    if (haySteam && n > 0 && abierto) {
      Hud::ItemPanel c;
      c.tipo = Hud::ItemPanel::Boton;
      c.rotulo = idioma::tr("Cerrar Steam y aplicar ya");
      const std::vector<closeapply::RunningGame> running = closeapply::runningSteamGames();
      std::string gameName;
      for (const Juego &j : juegos)
        if (!running.empty() && j.id == running.front().appid) gameName = j.nombre;
      if (!running.empty() && gameName.empty()) gameName = running.front().appid;
      c.nota = running.empty() ? std::string(idioma::tr("Steam se cierra, se escriben las líneas y se vuelve a abrir"))
                               : idioma::trf("{} está abierto: se cierra también y se vuelve a abrir. Lo que no tengas guardado se pierde", {gameName});
      c.valorTexto = idioma::tr("Cerrar y aplicar"), c.valor = true;
      pon(c, "integ:cerrar_aplicar");
    }
  }
  /* (1.98) everybody's also goes to the other stores' games, each one in its store's file: how each store is */
  if (jid.empty()) {
    for (int t = stores::kHeroic; t <= stores::kAmazon; t++) {
      std::vector<std::string> ofStore;
      for (const Juego &j : juegos)
        if (j.store == t) ofStore.push_back(j.id);
      if (ofStore.empty()) continue;
      const size_t left = integ::storesPending(e, ofStore).size();
      const std::string store = stores::info(t).name;
      Hud::ItemPanel b;
      b.tipo = Hud::ItemPanel::Boton;
      if (left == 0) {
        b.rotulo = idioma::trf("{} está al día", {store});
        b.nota = ofStore.size() == 1 ? std::string(idioma::tr("1 juego")) : idioma::trf("{} juegos", {std::to_string(ofStore.size())});
        b.valorTexto = idioma::tr("Escribir"), b.valor = false;
      } else {
        b.rotulo = left == 1 ? idioma::trf("{}: 1 juego por escribir", {store}) : idioma::trf("{}: {} juegos por escribir", {store, std::to_string(left)});
        const bool open = t != stores::kLutris && stores::isOpen(t);
        b.nota = open ? idioma::trf("{} está abierto: se escribe solo en cuanto lo cierres", {store}) : std::string(idioma::tr("Cada juego en su archivo, con lo suyo dentro"));
        b.valorTexto = open ? idioma::trf("Al cerrar {}", {store}) : std::string(idioma::tr("Escribir ahora"));
        b.valor = !open;
      }
      pon(b, "integ:escribir");
    }
  }

  if (!jid.empty()) {
    if (hayJuego && !jj->second.propios.empty()) {
      Hud::ItemPanel v;
      v.tipo = Hud::ItemPanel::Boton, v.rotulo = idioma::tr("Volver a lo de todos los juegos");
      v.nota = idioma::tr("Este juego deja lo suyo y toma lo de todos");
      v.valorTexto = idioma::tr("Como todos"), v.valor = true;
      pon(v, "integ:como_todos");
    }
    return;
  }
  /* everybody's: the games that carry something of their own, to go to them (or they open with their cover's gear) */
  sec.rotulo = idioma::tr("JUEGOS CON LO SUYO");
  int cuantos = 0;
  for (const Juego &j : juegos)
    if (const auto it = e.juegos.find(j.id); it != e.juegos.end() && !(it->second.propios.empty() && !it->second.propia)) cuantos++;
  sec.plegable = cuantos > 0, sec.valor = sec.plegable && seccionesAbiertas().count("integ-juegos") > 0;
  if (cuantos > 0) sec.nota = std::to_string(cuantos);
  pon(sec, sec.plegable ? "plegar:integ-juegos" : "");
  const bool unfolded = sec.valor;
  sec.plegable = sec.valor = false, sec.nota.clear();
  for (const Juego &j : juegos) {
    const auto it = e.juegos.find(j.id);
    if (!unfolded || it == e.juegos.end() || (it->second.propios.empty() && !it->second.propia)) continue;
    Hud::ItemPanel b;
    b.tipo = Hud::ItemPanel::Boton, b.rotulo = j.nombre;
    b.nota = it->second.propia ? std::string(idioma::tr("su línea de Steam no la sé leer: no la toco"))
                               : integ::linea(integ::paraLinea(e, j.id), integ::exeDe(e, j.id), integ::gpuDe(e, j.id), integ::makoEscalaDe(e, j.id));
    if (b.nota.empty()) b.nota = idioma::tr("Nada: Steam arranca el juego tal cual");
    if (stores::isOther(j.id)) {   /* (1.98) another store's: what goes in its fields, and which store */
      b.nota = stores::info(j.store).name;
      for (const stores::Field &f : stores::fields(j.id, integ::recipeOf(e, j.id))) b.nota += " · " + f.name + ": " + f.value;
    }
    b.valorTexto = idioma::tr("Abrir"), b.valor = true;
    /* (v1.86) its cross gives it back to everybody's, in two clicks; before, only from inside */
    b.borrable = !it->second.propia, b.peligro = false;
    if (armedReset("integ:" + j.id)) b.valorTexto = idioma::tr("¿Quitar lo suyo? Pica el aspa otra vez");
    pon(b, "integ:juego:" + j.id);
  }
  if (cuantos == 0) {
    Hud::ItemPanel n;
    n.tipo = Hud::ItemPanel::Nota, n.rotulo = idioma::tr("Ninguno: todos toman lo de aquí. En Juegos, el engranaje de cada carátula abre lo de ese juego.");
    pon(n, "");
  }
}

/* a hit on an Integraciones row ("integ:<what>") */
bool aplicarIntegracion(const std::string &que, int sub, const std::vector<Juego> &juegos, std::string *aviso) {
  /* (3.0.6) turning on what breaks another option of this game is refused with the reason (option_conflicts.h); turning off,
     never */
  if (const optconflict::Opt o = que == "hdr_gamescope" ? optconflict::kHdrGamescope
                                 : que == "neural_forge" ? optconflict::kNeuralForge
                                 : que == "mako" ? optconflict::kMakoLoaded
                                 : que == "fps" && sub == 1 ? optconflict::kFpsDisplay
                                                            : optconflict::kCount;
      o != optconflict::kCount && !g_integJuego.empty()) {
    const integ::Estado e = integ::cargar();
    optconflict::State s = optconflict::gameState(e, g_integJuego);
    if (!s[o] || o == optconflict::kFpsDisplay) {
      s.set(o, false);
      optconflict::resolve(s);
      if (const std::string why = conflictWhy(s, o); !why.empty()) {
        if (aviso) *aviso = why;
        return false;
      }
    }
  }
  if (que == "nf_app_fondo") {   /* (2.7.0) every game's: serve.conf */
    const std::map<std::string, std::string> conf = ajuste::leerServeConf();
    const auto it = conf.find(nfapp::kSetting);
    const bool on = it == conf.end() || strTrim(it->second) != "0";
    std::string err;
    if (!ajuste::fijarEnServeConf(nfapp::kSetting, on ? "0" : "1", &err)) {
      if (aviso) *aviso = idioma::trf("no se pudo guardar: {}", {err});
      return true;
    }
    if (aviso) *aviso = on ? idioma::tr("Neural Forge ya no se abre solo con los juegos") : idioma::tr("Neural Forge se abre en segundo plano con los juegos que lo usan");
    return true;
  }
  if (que == "nf_tarjeta" && sub >= 2) {
    if (aviso) *aviso = forgeWhyText(launchdecision::ForgeWhy::OneCardBlocked);
    return false;
  }
  if (que == "nf_tarjeta" && forgeRouteForGame(g_integJuego).sink) {   /* (3.5.6) the two-GPU route decides the card */
    if (aviso) *aviso = forgeSinkNote(forgeRouteForGame(g_integJuego));
    return false;
  }
  if (que == "nf_tarjeta") {
    /* (2.6.25) where Neural Forge's model runs (nfSecondCardRows): 0 Automatic, 1 the game's card, 2 the second one and back,
       3 the second one, which shows the frame. The card and the trial go in the game's line; that the second card shows the
       frame is Neural Forge's own setting, and is told to it first: if it does not take it, nothing is changed */
    if (sub < 0 || sub > 3) return false;
    const bool steamGame = g_integJuego.empty() || !stores::isOther(g_integJuego);
    if (sub == 3 && !steamGame) return false;
    if (g_neuralSwitchBusy.load()) {   /* (2.7.3) Neural Forge's settings are being handed over: not now */
      if (aviso) *aviso = idioma::tr("Se está cambiando entre Neural Forge y SpatialHub: espera un momento");
      return true;
    }
    if (sub != 1 && steamGame) {   /* with the model on the game's card that setting does nothing: left as it is */
      const bool shows = sub == 3;
      if (nfctl::secondPresentOn(neuralNfSaved(g_integJuego).value("second_gpu_present")) != shows) {
        std::string why;
        if (!nfctl::set(g_integJuego, "second_gpu_present", shows ? "1" : "0", &why) && (shows || !nfctl::cli().empty())) {
          if (aviso) *aviso = idioma::trf("Neural Forge no lo aceptó: {}", {why});
          return true;
        }
      }
    }
    if (sub == 0) return cambiarIntegraciones({{"nf_offload", "auto"}, {"nf_trial", "auto"}}, juegos, aviso);
    if (sub == 1) return cambiarIntegracion("nf_offload", "0", juegos, aviso);
    return cambiarIntegraciones({{"nf_offload", "1"}, {"nf_trial", sub == 2 ? "off" : "auto"}}, juegos, aviso);
  }
  if (que.rfind("bug_", 0) == 0) {   /* (v1.18) a field of the bug report: start typing */
    const std::string &ahora = que == "bug_que" ? g_informeDatos.que : que == "bug_esperaba" ? g_informeDatos.esperaba : g_informeDatos.pasos;
    g_edit = Edicion{};
    g_edit.id = "integ:" + que, g_edit.texto = ahora, g_edit.cursor = ahora.size();
    if (aviso) *aviso = idioma::tr("escribe y pulsa Intro para guardarlo (Esc lo deja como estaba)");
    return true;
  }
  const std::vector<std::string> ids = idsDe(juegos);
  if (que == "volver") {
    g_integJuego.clear(), g_integFromGames = false;
    g_pestanaPedida = 2;   /* at the very top */
    return true;
  }
  if (que.rfind("juego:", 0) == 0) {
    if (sub == 3) {   /* (v1.86) its cross */
      const std::string id = que.substr(6);
      if (!armReset("integ:" + id, aviso)) return true;
      integ::Estado all = integ::cargar();
      std::map<std::string, std::string> now;
      if (integ::leerSteam(now, nullptr)) integ::sincronizar(all, ids, now);   /* first, or its line would be read as its own again */
      integ::comoTodos(all, id);
      std::string err;
      if (!integ::guardar(all, &err)) {
        if (aviso) *aviso = idioma::trf("no se pudo guardar: {}", {err});
        return true;
      }
      const std::string said = dichoDe(integ::aplicar(ids, true));
      if (aviso) *aviso = idioma::trf("{} vuelve a lo de todos los juegos", {nombreDeJuego(juegos, id)}) + " · " + said;
      return true;
    }
    g_integJuego = que.substr(6);
    g_pestanaPedida = 2;
    return true;
  }
  integ::Estado e = integ::cargar();
  std::map<std::string, std::string> steam;
  const bool steamRead = integ::leerSteam(steam, nullptr);
  if (steamRead) integ::sincronizar(e, ids, steam);
  const integ::Ajustes ef = integ::efectivo(e, g_integJuego);
  if (que == "copiar") {
    const std::string l = integ::linea(integ::paraLinea(e, g_integJuego), g_integJuego.empty() ? std::string() : integ::exeDe(e, g_integJuego),
                                     g_integJuego.empty() ? std::string() : integ::gpuDe(e, g_integJuego), integ::makoEscalaDe(e, g_integJuego));
    std::string err;
    if (l.empty()) return false;
    if (copiarAlPortapapeles(l, &err)) {
      g_copiadoHasta = ahoraSeg() + 2.5;
      if (aviso) *aviso = idioma::tr("copiada: pégala en Steam, en Propiedades → General → Opciones de lanzamiento");
    } else if (aviso) {
      *aviso = idioma::trf("no se pudo copiar ({}): escríbelo a mano", {err});
    }
    return true;
  }
  /* (3.0.4) «Cerrar y aplicar» (close_and_apply.h), apart: the panel does not wait for Steam. With a game running, the first press
     arms it and the second one closes the game too */
  if (que == "cerrar_aplicar") {
    const bool gameRunning = !closeapply::runningSteamGames().empty();
    if (gameRunning && !armReset("cerrar_aplicar", aviso)) {
      if (aviso) *aviso = idioma::tr("se cerrará también el juego abierto: pica otra vez en los próximos 12 segundos");
      return true;
    }
    if (aviso)
      *aviso = closeapply::spawnApply(gameRunning) ? std::string(idioma::tr("cerrando Steam para aplicar las líneas; se vuelve a abrir solo"))
                                                     : std::string(idioma::tr("no se pudo cerrar Steam: ciérralo tú y se escriben solas"));
    return true;
  }
  if (que == "escribir") {
    const integ::Resultado r = integ::aplicar(ids, true);
    if (aviso && (r.storesWritten > 0 || r.storesPending > 0 || !r.storesError.empty()) && r.escritos == 0 && r.pendientes == 0 && r.ok) {
      *aviso = dichoDe(r);   /* (1.98) only another store had something to write */
      return true;
    }
    if (aviso) {
      if (!r.ok) *aviso = idioma::trf("no se pudo escribir en Steam: {}", {r.error});
      else if (r.escritos > 0) *aviso = idioma::trf("escrito en Steam: {} juegos (hay copia de antes en ~/.local/state/odysseyvk/steam)", {std::to_string(r.escritos)});
      else if (r.pendientes > 0) *aviso = idioma::tr("se escribe en cuanto cierres Steam");
      else *aviso = idioma::tr("Steam ya estaba al día");
    }
    return true;
  }
  if (que == "como_todos" || que == "usar") {
    if (g_integJuego.empty()) return false;
    integ::comoTodos(e, g_integJuego);
    std::string err;
    if (!integ::guardar(e, &err)) {
      if (aviso) *aviso = idioma::trf("no se pudo guardar: {}", {err});
      return true;
    }
    if (aviso) *aviso = dichoDe(integ::aplicar(ids, true));
    return true;
  }
  /* (v1.18) what the user adds (ownlist.h); (v1.86) in the four lists */
  if (que == "detectar") {
    g_integDetectado = true;
    int n = 0;
    for (int k = 0; k < ownlist::kKinds; k++) {
      const std::vector<std::string> list = readOwn((ownlist::Kind)k);
      const std::string value = ef.count(ownlist::about((ownlist::Kind)k).key) ? ef.at(ownlist::about((ownlist::Kind)k).key) : std::string();
      for (const integ::Detectado &d : integ::detect((ownlist::Kind)k, e))
        if (std::find(list.begin(), list.end(), d.pieza) == list.end() && !ownlist::isSet((ownlist::Kind)k, value, list, d.pieza)) n++;
    }
    if (aviso) *aviso = n ? idioma::trf("{} encontrados: elige en cada lista los que quieras añadir", {std::to_string(n)})
                          : std::string(idioma::tr("No hay nada que no esté ya en las listas"));
    return true;
  }
  /* (3.1.2) the new name of a neural profile («perfil_neural_ren:page|owner|name»): its field, clicked again, keeps what is typed; else it
     starts from the name, marked */
  if (que.rfind("perfil_neural_ren:", 0) == 0) {
    if (g_edit.id == "integ:" + que) return true;
    g_edit = Edicion{};
    g_edit.id = "integ:" + que, g_edit.texto = que.substr(que.rfind('|') + 1), g_edit.cursor = g_edit.texto.size(), g_edit.todo = true;
    if (aviso) *aviso = idioma::tr("escribe el nombre nuevo y pulsa Intro (Esc lo deja como estaba)");
    return true;
  }
  /* (1.98) and the code of a store's sign in (accounts.h) */
  /* (2.7.0) and the name of a profile of the neural rendering section (neural_profiles.h) */
  if (que == "perfil" || que.rfind("perfil_juego:", 0) == 0 || que.rfind("perfil_neural:", 0) == 0 || que == "app" || que == "games_search" || que == "library_search" ||
      que.rfind("account_code_", 0) == 0) {
    g_edit = Edicion{};
    g_edit.id = "integ:" + que;
    if (que == "games_search" || que == "library_search") {
      g_edit.texto = que == "library_search" ? g_librarySearch : g_gameSearch;
      g_edit.cursor = g_edit.texto.size();
      g_edit.todo = !g_edit.texto.empty();
    }
    if (aviso) *aviso = idioma::tr("escribe y pulsa Intro para guardarlo (Esc lo deja como estaba)");
    return true;
  }
  const bool undoOffer = que.rfind("offer-undo:", 0) == 0;
  if (undoOffer || que.rfind("offer:", 0) == 0) {
    const size_t offset = undoOffer ? 11 : 6;
    const size_t a = que.find(':', offset), b = a == std::string::npos ? a : que.find(':', a + 1);
    const int n = std::atoi(que.c_str() + offset);
    if (b == std::string::npos || n < 0 || n >= ownlist::kKinds) return false;
    const auto kind = (ownlist::Kind)n;
    const std::string id = que.substr(a + 1, b - a - 1), piece = que.substr(b + 1);
    if (undoOffer) {
      if (!steamRead || !integ::restoreOffer(e, id, kind, piece)) {
        if (aviso) *aviso = idioma::tr("Ya no se puede restaurar este cambio de Steam");
        return true;
      }
    } else {
      if (!e.juegos.count(id)) return false;
      if (sub != 3) {
        std::vector<std::string> list = readOwn(kind);
        if (std::find(list.begin(), list.end(), piece) == list.end()) list.push_back(piece);
        if (!saveOwn(kind, list)) return false;
      }
      // Adding it to the list dismisses the offer for every game. Dismissing it alone affects this game.
      for (auto &[appid, game] : e.juegos) {
        if (sub == 3 && appid != id) continue;
        game.offers.erase(std::remove_if(game.offers.begin(), game.offers.end(), [&](const integ::SteamChange &o) {
          return o.kind == kind && o.piece == piece;
        }), game.offers.end());
      }
    }
    std::string err;
    if (!integ::guardar(e, &err)) {
      if (aviso) *aviso = idioma::trf("no se pudo guardar: {}", {err});
      return true;
    }
    if (undoOffer) {
      const integ::Resultado result = integ::aplicar(ids, true);
      if (aviso) *aviso = dichoDe(result);
    } else if (aviso) {
      *aviso = sub == 3 ? idioma::trf("{} no se vuelve a ofrecer", {piece}) : idioma::trf("{} está en tu lista: enciéndelo donde quieras", {piece});
    }
    return true;
  }
  if (que.rfind("ownnew:", 0) == 0) {
    g_edit = Edicion{};
    g_edit.id = "integ:" + que;
    if (aviso) *aviso = idioma::tr("escribe y pulsa Intro para guardarlo (Esc lo deja como estaba)");
    return true;
  }
  if (que.rfind("own:", 0) == 0 || que.rfind("ownadd:", 0) == 0) {
    const size_t a = que.find(':'), b = que.find(':', a + 1);
    const int n = std::atoi(que.substr(a + 1).c_str());
    if (b == std::string::npos || n < 0 || n >= ownlist::kKinds) return false;
    const ownlist::Kind k = (ownlist::Kind)n;
    const std::string piece = que.substr(b + 1);
    if (que.rfind("ownadd:", 0) == 0) return addOwn(k, {piece}, ef, juegos, aviso);
    const char *key = ownlist::about(k).key;
    std::vector<std::string> list = readOwn(k);
    const bool listed = std::find(list.begin(), list.end(), piece) != list.end();
    const std::string value = ef.count(key) ? ef.at(key) : std::string();
    if (sub != 3) {   /* its checkbox: in or out of what is being looked at */
      const bool on = ownlist::isSet(k, value, list, piece);
      /* one that came in a line stays in the list on turning it off: it can be turned on again */
      if (!listed && on) {
        list.push_back(piece);
        if (!saveOwn(k, list)) return false;
      }
      return cambiarIntegracion(key, ownlist::with(k, value, list, piece, !on), juegos, aviso);
    }
    if (!listed) return cambiarIntegracion(key, ownlist::with(k, value, list, piece, false), juegos, aviso);
    /* its cross: out of the list, and of everybody's line and of each game's that carries it */
    bool changed = false;
    auto out = [&](const std::string &id, const std::string &now) {
      if (!ownlist::isSet(k, now, list, piece)) return;
      integ::fijar(e, id, key, ownlist::with(k, now, list, piece, false));
      changed = true;
    };
    out("", e.todos[key]);
    std::vector<std::pair<std::string, std::string>> theirs;
    for (const auto &j : e.juegos)
      if (const auto o = j.second.propios.find(key); o != j.second.propios.end()) theirs.emplace_back(j.first, o->second);
    for (const auto &g : theirs) out(g.first, g.second);
    list.erase(std::remove(list.begin(), list.end(), piece), list.end());
    if (!saveOwn(k, list)) return false;
    if (changed) {
      std::string err;
      if (!integ::guardar(e, &err)) {
        if (aviso) *aviso = idioma::trf("no se pudo guardar: {}", {err});
        return true;
      }
      integ::aplicar(ids, true);
    }
    if (aviso) *aviso = idioma::trf("{} quitado de la lista", {piece});
    return true;
  }
  /* (v1.18) the HDR button: sets or removes both (gamescope's and the game's); the line carries what applies */
  if (que == "hdr") {
    if (sub == 1) {   /* the arrow or the label: it folds or unfolds (it does not change the settings) */
      std::set<std::string> &ab = seccionesAbiertas();
      if (!ab.erase("integ-hdr")) ab.insert("integ-hdr");
      if (FILE *f = std::fopen(rutaAjusteOdyssey("panel-secciones").c_str(), "we")) {
        for (const std::string &c : ab) std::fprintf(f, "%s\n", c.c_str());
        std::fclose(f);
      }
      return true;
    }
    auto puesto = [&](const char *k) { return ef.count(k) && ef.at(k) == "1"; };
    const char *nuevoHdr = puesto("hdr_gamescope") || puesto("hdr_juego") ? "0" : "1";
    cambiarIntegracion("hdr_gamescope", nuevoHdr, juegos, nullptr);
    return cambiarIntegracion("hdr_juego", nuevoHdr, juegos, aviso);
  }
  /* (v1.57) the shape on a 4:3 monitor (aspect.h) */
  if (que == "proporcion") {
    if (sub < 0 || sub > 3) return false;
    if (!aspect::choose(g_integJuego, (aspect::Choice)sub)) return false;
    /* (v1.57) a line that was left in 16:10 goes back to 16:9: the shape no longer goes in it */
    const std::string r = medidaA(ef.at("render"), false), sa = medidaA(ef.at("salida"), false);
    if (r != ef.at("render") && !integ::isNative(ef)) cambiarIntegracion("render", r, juegos, nullptr);
    if (sa != ef.at("salida") && !integ::isNative(ef)) cambiarIntegracion("salida", sa, juegos, nullptr);
    if (aviso)
      *aviso = sub == 0 ? std::string(idioma::tr("En el monitor 4:3: 4:3 si el juego lo llena; si no, 16:10"))
                        : idioma::trf("En el monitor 4:3, el juego va en {}", {aspect::nameOf((aspect::Choice)sub)});
    return true;
  }
  /* (v1.18) what to upscale with: nothing, gamescope (`reescalado`, which sets gamescope) or MAKO (the game's profile in
     its conf.toml: mako.h). One or the other. And the three settings of MAKO's */
  if (que == "reescalar" || que == "mako_metodo" || que == "mako_factor" || que == "mako_nitidez") {
    /* (v1.18) the game's, or in «todos los juegos» everybody's (see filasIntegraciones) */
    const std::vector<std::string> exes = exesDeMako(e, g_integJuego, juegos);
    const std::string exe = exes.empty() ? std::string() : exes.front();
    const mako::Perfil pe = exe.empty() ? mako::Perfil{} : mako::leer(exe);
    auto perfil = [&](const std::map<std::string, std::string> &claves) {
      for (const std::string &x : exes) {
        std::string err;
        if (mako::fijar(x, claves, &err)) continue;
        if (aviso) *aviso = idioma::trf("MAKO no aceptó el cambio: {}", {err});
        return false;
      }
      return !exes.empty();
    };
    if (que == "reescalar") {
      const bool conGs = ef.count("reescalado") && ef.at("reescalado") == "1", native = integ::isNative(ef);
      if (sub == 3) {
        if (!mako::instalado()) {
          if (aviso) *aviso = idioma::tr("Con MAKO: hace falta tener MAKO instalado.");
          return false;
        }
        if (exe.empty()) {
          if (aviso) *aviso = idioma::tr("Ábrelo una vez con el 3D para saber su ejecutable (el perfil de MAKO va por él).");
          return false;
        }
        char fac[16] = "", nit[16];
        /* each profile keeps its method, factor and sharpness (the defaults if new) */
        for (const std::string &x : exes) {
          const mako::Perfil px = mako::leer(x);
          std::snprintf(fac, sizeof fac, "%.2f", std::max(1.0, std::min(2.0, px.escalaFactor)));
          std::snprintf(nit, sizeof nit, "%.2f", std::max(0.0, std::min(1.0, px.escalaNitidez)));
          std::map<std::string, std::string> claves = {{"scaling_enabled", "true"}, {"scaling_method", "'" + px.escalaMetodo + "'"}, {"scaling_factor", fac}, {"scaling_sharpness", nit}};
          /* a new profile only to upscale: the frame generation, clearly off (it is turned on in its menu) */
          if (!px.existe) claves["frame_generation_enabled"] = "false";
          std::string err;
          if (!mako::fijar(x, claves, &err)) {
            if (aviso) *aviso = idioma::trf("MAKO no aceptó el cambio: {}", {err});
            return true;
          }
        }
        /* (v1.25) what clashes is turned off, both ways (Rodolfo: «cualquier cosa que tenga conflictos entre si debe
           desactivar a la otra, y viceversa»): MAKO goes without gamescope, so choosing it removes gamescope (and with it
           its upscaling: integ::fijar), not only the upscaling as before */
        const bool habiaGs = ef.count("gamescope") && ef.at("gamescope") == "1";
        if (habiaGs) cambiarIntegracion("gamescope", "0", juegos, nullptr);
        else if (conGs) cambiarIntegracion("reescalado", "0", juegos, nullptr);
        if (!(ef.count("mako") && ef.at("mako") == "1")) cambiarIntegracion("mako", "1", juegos, nullptr);
        if (aviso)
          *aviso = habiaGs ? std::string(idioma::tr("reescalado con MAKO: gamescope queda apagado, que no van a la vez"))
                   : g_integJuego.empty() ? idioma::trf("reescalado con MAKO en {} juegos: cada uno lo toma al abrirse", {std::to_string(exes.size())})
                                          : idioma::trf("reescalado con MAKO ×{}: el juego lo toma al abrirse", {conDecimal(std::atof(fac), 2)});
        /* the factor, to the one due for the resolutions; and the Steam line, which with gamescope changes
           (integraciones.h) */
        ataFactorMako(juegos, g_integJuego.empty() ? nullptr : aviso);
        integ::aplicar(idsDe(juegos), true);
        return true;
      }
      if (sub < 0 || sub > 2) return false;
      if (sub > 0 && !integ::instalado("gamescope") && !conGs && !native) return false;
      /* nothing or gamescope: MAKO's, out (if it had it) */
      for (const std::string &x : exes) {
        std::string err;
        if (!mako::leer(x).escala || mako::fijar(x, {{"scaling_enabled", "false"}}, &err)) continue;
        if (aviso) *aviso = idioma::trf("MAKO no aceptó el cambio: {}", {err});
        return true;
      }
      if (sub == 1 && !native) return cambiarIntegracion("native", "1", juegos, aviso);
      if (sub == 0 && native) return cambiarIntegracion("gamescope", "0", juegos, aviso);   /* it was there for this */
      if (sub != 1 && (sub == 2) != conGs) return cambiarIntegracion("reescalado", sub == 2 ? "1" : "0", juegos, aviso);
      integ::aplicar(idsDe(juegos), true);   /* (v1.18) without MAKO's, the line with gamescope goes back to the usual one */
      if (aviso) *aviso = idioma::tr(sub == 2 ? "reescalado con gamescope" : "sin reescalado");
      return true;
    }
    if (exe.empty() || !pe.escala) return false;
    if (que == "mako_metodo") {
      const char *ms[3] = {"mako", "ls1", "ls1-performance"};
      if (sub < 0 || sub > 2 || pe.escalaMetodo == ms[sub]) return false;
      if (sub > 0 && mako::dllLossless().empty()) {
        if (aviso) *aviso = idioma::tr("El de Lossless Scaling: hace falta tenerlo instalado en Steam");
        return false;
      }
      if (perfil({{"scaling_method", std::string("'") + ms[sub] + "'"}}) && aviso) *aviso = idioma::trf("reescalado de MAKO: método {}", {ms[sub]});
      return true;
    }
    const double fs[4] = {1.25, 1.5, 1.75, 2.0}, ns[4] = {0.3, 0.5, 0.8, 1.0};
    if (sub < 0 || sub > 3) return false;
    char num[16];
    std::snprintf(num, sizeof num, "%.2f", que == "mako_factor" ? fs[sub] : ns[sub]);
    if (perfil({{que == "mako_factor" ? "scaling_factor" : "scaling_sharpness", num}}) && aviso)
      *aviso = que == "mako_factor" ? idioma::trf("reescalado con MAKO ×{}: el juego lo toma al abrirse", {conDecimal(fs[sub], 2)})
                                    : idioma::trf("nitidez del reescalado de MAKO: {}", {conDecimal(ns[sub], 1)});
    return true;
  }
  const auto fab = integ::deFabrica().find(que);
  if (fab == integ::deFabrica().end()) return false;
  const std::string ahora = ef.count(que) ? ef.at(que) : fab->second;
  std::string nuevo;
  /* (v1.18) Neural Forge turned off in a game after crashing with it (spatialhub game): the switch comes out off and
     clicking it sets it again (removes the mark) */
  if (que == "neural_forge" && !g_integJuego.empty() && fileExists(rutaEstadoOdyssey(("nf-apagado-" + g_integJuego).c_str()))) {
    ::unlink(rutaEstadoOdyssey(("nf-apagado-" + g_integJuego).c_str()).c_str());
    if (aviso) *aviso = idioma::tr("Neural Forge vuelve a este juego desde la próxima vez que lo abras");
    if (ahora != "1") return cambiarIntegracion(que, "1", juegos, aviso);
    return true;
  }
  if (integ::esInterruptor(que)) {
    nuevo = ahora == "1" ? "0" : "1";
    /* (v1.15) what is grey is not turned on: what is not installed, or with its other one on */
    const char *otra = integ::excluyente(que);
    if (nuevo == "1" && (!integ::instalado(que) || (otra[0] && ef.count(otra) && ef.at(otra) == "1"))) return false;
    /* (v1.18) nor our layer in a game with anticheat (`ef` already brings it off: integ::efectivo) */
    if (que == "odysseyvk" && !g_integJuego.empty() && !integ::sinCapa(g_integJuego).empty()) {
      if (aviso) *aviso = idioma::tr("En este juego no se pone: lleva anticheat");
      return false;
    }
  } else if (que == "filtro") {
    nuevo = sub == 1 ? "nis" : "fsr";
  } else if (que == "render" || que == "salida") {   /* (v1.86) the same ones the row offers */
    const bool withGs = ef.count("reescalado") && ef.at("reescalado") == "1";
    const bool withMako = !withGs && scalesWithMako(exesDeMako(e, g_integJuego, juegos));
    const gsmode::Size crt = ef.count("gamescope") && ef.at("gamescope") == "1" ? chosen43() : gsmode::Size{};
    const std::vector<std::string> rs = que != "render" ? outputSizes(ef.at("salida")) : gameSizes(ef, crt, g_integJuego, withGs, withMako);
    if (sub < 0 || (size_t)sub >= rs.size()) return false;
    nuevo = rs[(size_t)sub];
    if (que == "render" && nuevo.empty()) return !integ::isNative(ef) && cambiarIntegracion("native", "1", juegos, aviso);
    if (integ::isNative(ef)) return cambiarIntegracion(que, nuevo, juegos, aviso);   /* also the one that was set before */
    if (withMako && nuevo != ahora) {   /* (v1.18) its factor goes with them (ataFactorMako) */
      integ::Ajustes two = ef;
      two[que] = nuevo;
      cambiarIntegracion(que, nuevo, juegos, nullptr);
      if (aviso) *aviso = idioma::trf("MAKO sube ×{}: el juego lo toma al abrirse", {conDecimal(integ::factorMako(two), 2)});
      return true;
    }
  } else if (que == "tarjeta_render") {   /* (2.6.20) the card to draw on: the row's first one is the card that shows the game (empty) */
    const std::vector<integ::TarjetaJuego> &tjs = integ::tarjetasParaJuego();
    const std::string shows = integ::pciJuego();
    std::vector<std::string> row = {std::string()};
    for (const integ::TarjetaJuego &x : tjs)
      if (!shows.empty() && x.pci != shows) row.push_back(x.pci);
    if (sub < 0 || (size_t)sub >= row.size()) return false;
    nuevo = row[(size_t)sub];
  } else if (que == "cpu_cores") {   /* (3.5.12) the row's order is cpuplace::Cores' */
    static const char *const kCores[] = {"auto", "cache", "frequency", "off"};
    if (sub < 0 || sub > 3) return false;
    nuevo = kCores[sub];
    if (nuevo == ahora) return false;
    if (const std::string held = cpuCoresHeldBy(ef.count("comando") ? ef.at("comando") : std::string()); !held.empty() && (sub == 1 || sub == 2)) {
      if (aviso) *aviso = held;
      return false;
    }
    const bool done = cambiarIntegracion(que, nuevo, juegos, nullptr);
    if (done && aviso) *aviso = idioma::tr("Núcleos del juego: vale al volver a abrir el juego");
    return done;
  } else if (que == "juego_tarjeta") {   /* (v1.18) the default (where Proton puts it) is empty */
    const std::vector<integ::TarjetaJuego> &tjs = integ::tarjetasParaJuego();
    if (sub < 0 || (size_t)sub >= tjs.size()) return false;
    nuevo = tjs[(size_t)sub].predeterminada ? std::string() : tjs[(size_t)sub].pci;
  } else if (que == "escala") {
    if (sub == 0) nuevo = "stretch";
    else if (sub == 1) nuevo = "fit";
    else return false;
  } else if (que == "fps") {   /* (v1.27) */
    static const int kLim[8] = {-2, -1, 30, 45, 60, 90, 120, 0};
    if (sub < 0 || sub > 7) return false;
    nuevo = kLim[sub] == -2 ? std::string("auto") : kLim[sub] == -1 ? std::string("pantalla") : std::to_string(kLim[sub]);
  } else {
    return false;
  }
  if (nuevo == ahora) return false;
  /* (v1.25) and the other way round: setting gamescope (its switch) removes MAKO's upscaling from those games, which would
     no longer be loaded (the «Reescalar con» selector would stop saying MAKO with gamescope on), and it is said */
  if (que == "gamescope" && nuevo == "1") {
    bool tenia = false;
    for (const std::string &x : exesDeMako(e, g_integJuego, juegos)) {
      std::string err;
      if (mako::leer(x).escala && mako::fijar(x, {{"scaling_enabled", "false"}}, &err)) tenia = true;
    }
    const bool hecho = cambiarIntegracion(que, nuevo, juegos, aviso);
    if (hecho && aviso && tenia) *aviso = idioma::tr("gamescope puesto: el reescalado de MAKO queda apagado, que no van a la vez");
    return hecho;
  }
  return cambiarIntegracion(que, nuevo, juegos, aviso);
}
}  // namespace

bool editandoTexto() { return !g_edit.id.empty(); }
const std::string &idEditando() { return g_edit.id; }
void cancelarTexto() { g_edit = Edicion{}; }
void clearLibrarySearch() { cancelarTexto(); g_librarySearch.clear(); }

namespace {
std::string efectosDeQuien();   /* (v1.18) whose effects the tab shows (defined further down) */

bool isGameEffectTarget(const std::string &target) {
  return !target.empty() && target != efectos::kVideos && target != efectos::kDesktop;
}

std::string sharedEffectProfiles(const std::string &target) {
  return target == efectos::kVideos || target == efectos::kDesktop ? target : std::string{};
}
}
/* (2.7.1) the settings of SpatialHub's own renderer for a page, as the panel works with them: it has no permanent compare any
   more (neural_plugin_ctl.h), so what the file says about one is not carried into what the panel writes back */
static neuralown::Settings neuralOwnSettings(const std::string &game) {
  neuralown::Settings s = neuralown::read(game);
  s.compare = false;
  return s;
}
/* (2.7.3) «Dónde actúa» of our own renderer lists Auto first (neural_plugin_ctl.h: placement 3), then before DLSS, after it and both:
   the order of the options, and the settings' own numbers (0 before · 1 after · 2 both · 3 auto) */
static int ownPlacementShown(int placement) { return placement == 3 ? 0 : std::max(0, std::min(2, placement)) + 1; }
static int ownPlacementOfShown(int shown) { return shown == 0 ? 3 : shown - 1; }
/* (2.7.0) Efectos › Renderizado neuronal: is SpatialHub's own renderer the one a page edits (neural_plugin_ctl.h)? Else it
   is Neural Forge's settings the page shows */
static bool neuralPageIsOurs(const std::string &game) {
  return !forgepresence::available() || (!neuralown::installedLibrary().empty() && neuralown::read(game).enabled);
}
/* what a page shows now, kept under a name (neural_profiles.h): the game's own profile, or one for all games */
static std::string neuralViewerOwner(const std::string &section);
static neuralfovea::Settings foveaSettings(const std::string &scope);
static double foveaAspect();
static bool foveaCamera(const neuralfovea::Settings &f);
extern std::string g_foveaScreen;
/* (3.1.2) the page of «Detalle donde miras» a neural page's profiles go with (neural_fovea.h scopes); empty: none (Neural Forge's) */
static bool neuralProfileFovea(const std::string &game, std::string *scope) {
  if (!game.empty() && game[0] == '@') return *scope = "sec:" + game.substr(1), true;
  if (!neuralPageIsOurs(game)) return false;
  *scope = game.empty() ? std::string() : "app:" + game;
  return true;
}
/* (3.1.2) everything a neural page shows now, as a profile keeps it: its look, its cost and passes, and «Detalle donde miras» */
static neuralprofiles::Values neuralProfileNow(const std::string &game) {
  neuralprofiles::Values out;
  if (!game.empty() && game[0] == '@') out = neuralviewer::look(neuralviewer::read(game.substr(1)));
  else if (neuralPageIsOurs(game)) out = neuralown::look(neuralOwnSettings(game));
  else {
    const nfctl::Saved saved = neuralNfSaved(game);
    return neuralprofiles::forgeSnapshot([&](const std::string &k) { return saved.value(k); });
  }
  std::string scope;
  if (neuralProfileFovea(game, &scope))
    for (auto &line : neuralfovea::profileLines(foveaSettings(scope))) out.push_back(std::move(line));
  return out;
}
/* (3.1.2) and a profile's «Detalle donde miras» put back over the page's (one saved before 3.1.2 says nothing of it) */
static bool wearNeuralFovea(const std::string &game, const neuralprofiles::Values &profile, std::string *why) {
  std::string scope;
  if (!neuralfovea::inProfile(profile) || !neuralProfileFovea(game, &scope)) return true;
  neuralfovea::Settings f = foveaSettings(scope);
  neuralfovea::take(f, profile);
  return neuralfovea::writeScope(scope, f, foveaCamera(f), g_foveaScreen, why, foveaAspect());
}
/* (3.1.2) the backend and owners of a page's profiles: its own, and on a game's page the ones for all games */
static const char *neuralProfileBackend(const std::string &game) {
  return !game.empty() && game[0] == '@' ? neuralprofiles::kViewer : neuralPageIsOurs(game) ? neuralprofiles::kOurs : neuralprofiles::kForge;
}
static std::vector<neuralprofiles::Pick> neuralPicks(const std::string &game) {
  if (!game.empty() && game[0] == '@') {
    const std::string section = game.substr(1), owner = neuralViewerOwner(section);
    return neuralprofiles::picks(neuralprofiles::kViewer, owner, neuralviewer::baseOf(section).rfind("viewer:", 0) == 0 ? neuralprofiles::kEveryone : "");
  }
  return neuralprofiles::picks(neuralProfileBackend(game), neuralprofiles::ownerOf(game), game.empty() ? "" : neuralprofiles::kEveryone);
}
static std::vector<neuralprofiles::Pick> visibleNeuralProfiles(const std::string &game) {
  auto out = neuralPicks(game);
  if (std::string(neuralProfileBackend(game)) != neuralprofiles::kForge) {
    for (const auto &p : neuralprofiles::builtins(neuralown::profilesDir())) {
      if (std::none_of(out.begin(), out.end(), [&](const auto &candidate) { return candidate.name == p.name; }))
        out.push_back({neuralprofiles::kBuiltin, p.name});
    }
  }
  return out;
}
static bool saveNeuralProfile(const std::string &game, const std::string &name, std::string *err) {
  /* (2.7.5) «@section»: a page of the viewer's own pass, whose profiles are its own (the desktop's, the videos', the viewer's games') */
  const std::string owner = !game.empty() && game[0] == '@' ? neuralViewerOwner(game.substr(1)) : neuralprofiles::ownerOf(game);
  return neuralprofiles::save(neuralProfileBackend(game), owner, name, neuralProfileNow(game), err);
}

bool terminarTexto(const std::vector<Juego> &juegos, std::string *aviso) {
  if (g_edit.id.empty()) return false;
  const Edicion ed = g_edit;
  g_edit = Edicion{};
  const std::string clave = ed.id.substr(6);
  if (clave.rfind("bug_", 0) == 0) {   /* (v1.18) a field of the bug report */
    std::string &dst = clave == "bug_que" ? g_informeDatos.que : clave == "bug_esperaba" ? g_informeDatos.esperaba : g_informeDatos.pasos;
    dst = strTrim(ed.texto);
    return true;
  }
  if (clave.rfind("perfil_neural_ren:", 0) == 0) {   /* (3.1.2) «perfil_neural_ren:page|owner|name»: a profile of the page renamed */
    const std::string rest = clave.substr(18);
    const size_t a = rest.find('|'), b = a == std::string::npos ? a : rest.find('|', a + 1);
    if (b == std::string::npos) return false;
    const std::string game = rest.substr(0, a), owner = rest.substr(a + 1, b - a - 1), from = rest.substr(b + 1);
    const std::string to = neuralprofiles::cleanName(ed.texto);
    if (strTrim(ed.texto).empty() || to == from) return true;
    if (to.empty()) {
      if (aviso) *aviso = idioma::tr("ese nombre no vale: hasta 40 letras, sin / : ni puntos");
      return true;
    }
    const char *backend = neuralProfileBackend(game);
    const std::vector<std::string> taken = neuralprofiles::list(backend, owner);
    const bool clash = std::find(taken.begin(), taken.end(), to) != taken.end();
    const bool done = !clash && neuralprofiles::rename(backend, owner, from, to);
    if (aviso) *aviso = done ? idioma::trf("perfil «{}» ahora se llama «{}»", {from, to})
                         : clash ? idioma::trf("ya hay un perfil «{}»", {to}) : std::string(idioma::tr("no se pudo renombrar"));
    return true;
  }
  if (clave.rfind("perfil_neural:", 0) == 0) {   /* (2.7.0) a profile of the neural rendering section: what its page shows now */
    if (strTrim(ed.texto).empty()) return true;
    const std::string n = neuralprofiles::cleanName(ed.texto);
    if (n.empty()) {
      if (aviso) *aviso = idioma::tr("ese nombre no vale: hasta 40 letras, sin / : ni puntos");
      return true;
    }
    std::string err;
    if (saveNeuralProfile(clave.substr(14), n, &err)) {
      if (aviso) *aviso = idioma::trf("perfil «{}» guardado", {n});
    } else if (aviso) {
      *aviso = idioma::trf("no se pudo guardar: {}", {err});
    }
    return true;
  }
  const bool gameProfile = clave.rfind("perfil_juego:", 0) == 0;
  if (clave == "perfil" || gameProfile) {
    if (strTrim(ed.texto).empty()) return true;
    const std::string n = efectos::nombrePerfil(ed.texto);
    if (n.empty()) {
      if (aviso) *aviso = idioma::tr("ese nombre no vale: hasta 40 letras, sin / : ni puntos");
      return true;
    }
    const std::string appP = gameProfile ? clave.substr(13) : efectosDeQuien();
    if (gameProfile && !isGameEffectTarget(appP)) return false;
    const std::string owner = gameProfile ? appP : sharedEffectProfiles(appP);
    std::string err;
    if (efectos::guardarPerfil(owner, n, efectos::cargar(appP), &err)) {
      if (aviso) *aviso = idioma::trf("perfil «{}» guardado", {n});
    } else if (aviso) {
      *aviso = idioma::trf("no se pudo guardar: {}", {err});
    }
    return true;
  }
  if (clave == "library_search") {
    g_librarySearch = strTrim(ed.texto);
    return true;
  }
  if (clave == "games_search") {   /* (1.98) what is looked for among the not installed games: it stays */
    g_gameSearch = strTrim(ed.texto);
    return true;
  }
  if (clave.rfind("account_code_", 0) == 0) {   /* (1.98) the code of a store's sign in (accounts.h) */
    const int a = std::atoi(clave.c_str() + 13);
    if (strTrim(ed.texto).empty() || a < 0 || a >= accounts::kCount) return true;
    std::string err;
    if (accounts::signIn(a, ed.texto, &err)) {
      if (aviso) *aviso = idioma::trf("iniciando sesión en {}…", {accounts::name(a)});
    } else if (aviso) {
      *aviso = idioma::tr("no encontré un código en lo que pegaste");
    }
    return true;
  }
  if (clave == "app") {   /* (v1.86) an application that goes in without asking */
    std::string app = strLower(strTrim(ed.texto));
    if (app.empty()) return true;
    if (app.find_first_of(" \t,:=#") != std::string::npos || app.size() > 100) {
      if (aviso) *aviso = idioma::tr("ese nombre no vale: es el de su ventana, sin espacios ni comas");
      return true;
    }
    for (const auto &r : leer().recordadas)
      if (r.first == app) {
        if (aviso) *aviso = idioma::trf("{} ya está en la lista", {app});
        return true;
      }
    std::string err;
    const bool done = ajuste::fijarAutoEnServeConf(app, "conv", &err);
    if (aviso) *aviso = done ? app + ": " + nombreModo("conv") : idioma::trf("no se pudo guardar: {}", {err});
    return true;
  }
  integ::Estado e = integ::cargar();
  const integ::Ajustes ef = integ::efectivo(e, g_integJuego);
  std::string t = strTrim(ed.texto);
  if (clave.rfind("ownnew:", 0) == 0) {   /* (v1.18, v1.86) what is written by hand goes to its list */
    const int n = std::atoi(clave.c_str() + 7);
    if (t.empty() || n < 0 || n >= ownlist::kKinds) return true;
    return addOwn((ownlist::Kind)n, ownlist::typed((ownlist::Kind)n, t), ef, juegos, aviso);
  }
  if (ef.count(clave) && ef.at(clave) == t) {
    if (aviso) *aviso = idioma::tr("sin cambios");
    return true;
  }
  return cambiarIntegracion(clave, t, juegos, aviso);
}

bool teclaTexto(const std::string &combo, const std::string &texto, const std::vector<Juego> &juegos, std::string *aviso) {
  Edicion &ed = g_edit;
  if (ed.id.empty()) return false;
  if (combo == "Escape") {
    cancelarTexto();
    if (aviso) *aviso = idioma::tr("sin cambios");
    return true;
  }
  if (combo == "Return" || combo == "Tab" || combo == "Shift+Tab") return terminarTexto(juegos, aviso);
  auto insertar = [&](std::string t) {
    for (char &c : t)
      if (c == '\n' || c == '\r' || c == '\t') c = ' ';
    // A refused or empty paste must not erase the current selection.
    if (t.empty() || (ed.todo ? 0 : ed.texto.size()) + t.size() > 1000) return;
    if (ed.todo) ed.texto.clear(), ed.cursor = 0, ed.todo = false;
    ed.texto.insert(ed.cursor, t);
    ed.cursor += t.size();
  };
  if (combo == "Ctrl+A") {
    ed.todo = !ed.texto.empty();
    ed.cursor = ed.texto.size();
    return true;
  }
  if (combo == "Ctrl+V" || combo == "Shift+Insert") {
    std::string p;
    if (!leerPortapapeles(p)) {
      if (aviso) *aviso = idioma::tr("no pude leer el portapapeles");
      return true;
    }
    insertar(strTrim(p));
    return true;
  }
  if (!texto.empty()) {
    insertar(texto);
    return true;
  }
  if (combo == "Backspace" || combo == "Delete") {
    if (ed.todo) {
      ed.texto.clear(), ed.cursor = 0, ed.todo = false;
    } else if (combo == "Backspace" && ed.cursor > 0) {
      const size_t a = cpAntes(ed.texto, ed.cursor);
      ed.texto.erase(a, ed.cursor - a);
      ed.cursor = a;
    } else if (combo == "Delete" && ed.cursor < ed.texto.size()) {
      ed.texto.erase(ed.cursor, cpDespues(ed.texto, ed.cursor) - ed.cursor);
    }
    return true;
  }
  if (combo == "Left" || combo == "Right" || combo == "Home" || combo == "End") {
    if (combo == "Left") ed.cursor = ed.todo ? 0 : cpAntes(ed.texto, ed.cursor);
    else if (combo == "Right") ed.cursor = ed.todo ? ed.texto.size() : cpDespues(ed.texto, ed.cursor);
    else ed.cursor = combo == "Home" ? 0 : ed.texto.size();
    ed.todo = false;
    return true;
  }
  return false;
}

bool takeBrowser() {
  const bool b = g_browser;
  g_browser = false;
  return b;
}
namespace {
void calTarget(std::string *key, std::string *model, std::string *camera);
}
void headCalibrationTarget(std::string *key, std::string *model, std::string *camera) { calTarget(key, model, camera); }
int g_headCalibrationAsked = 0;
int takeHeadCalibration() {
  const int k = g_headCalibrationAsked;
  g_headCalibrationAsked = 0;
  return k;
}

bool reportOpen() { return g_informe; }

void cleanAutomaticReports() {
  informe::pruneReports();
  crashreport::prune();
  namespace fs = std::filesystem;
  const auto dir = fs::path(rutaConfigOdyssey("backups"));
  std::error_code ec;
  if (fs::is_symlink(dir, ec)) return;
  std::vector<fs::path> backups;
  const auto cutoff = fs::file_time_type::clock::now() - std::chrono::hours(24 * 7);
  const std::string prefix = "before-import-", suffix = ".tar.zst";
  for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
    const auto &e = *it;
    const auto name = e.path().filename().string();
    if (name.size() != prefix.size() + 19 + suffix.size() || name.rfind(prefix, 0) ||
        name.substr(name.size() - suffix.size()) != suffix ||
        name.find_first_not_of("0123456789", prefix.size()) != prefix.size() + 19 ||
        !fs::is_regular_file(e.symlink_status(ec))) continue;
    const auto stamp = e.last_write_time(ec);
    if (ec) continue;
    if (stamp < cutoff) fs::remove(e.path(), ec);
    else backups.push_back(e.path());
  }
  std::sort(backups.begin(), backups.end());
  for (size_t i = 0; i + 5 < backups.size(); ++i) fs::remove(backups[i], ec);
}

static pid_t archivePid = -1;
static std::string archiveAction;
bool archiveRunning() { return archivePid > 0; }
bool windowsSetupRunning() { return archiveRunning() && archiveAction == "guesthouse"; }
static bool startArchive(const std::string &action, std::string *notice) {
  if (archiveRunning() || (action != "import" && action != "settings" && action != "diagnostic")) return false;
  const std::string helper = versiones::prefijo() + "/lib/odysseyvk/settings_archive.py";
  const auto executable = rutaProgramaPrincipal();
  const char *title = action == "import" ? idioma::tr("Importar configuración") :
                      action == "settings" ? idioma::tr("Exportar configuración") : idioma::tr("Guardar diagnóstico");
  const char *args[] = {"python3", "-I", helper.c_str(), action.c_str(), title, executable.c_str(), nullptr};
  pid_t child = -1;
  if (::access(helper.c_str(), R_OK) != 0 || ::posix_spawnp(&child, args[0], nullptr, nullptr, (char *const *)args, environ) != 0) {
    if (notice) *notice = idioma::tr("Hace falta Python 3, zstd y KDialog o Zenity.");
    return false;
  }
  archiveAction = action;
  archivePid = child;
  return true;
}

bool takeArchiveResult(std::string *notice) {
  if (!archiveRunning()) return false;
  int status = 0;
  const auto ended = ::waitpid(archivePid, &status, WNOHANG);
  if (!ended || (ended < 0 && errno == EINTR)) return false;
  archivePid = -1;
  const int result = ended > 0 && WIFEXITED(status) ? WEXITSTATUS(status) : 1;
  if (archiveAction == "guesthouse") {
    windowsSupport = stores::installed(stores::kGuesthouse);
    if (notice) *notice = result ? idioma::tr("No se pudo abrir el asistente. Comprueba Python 3 y PySide6.") : "";
    return true;
  }
  if (!result && archiveAction == "import") {
    cleanAutomaticReports();
    integ::ponerMarca();
  }
  if (notice) {
    if (result == 2) notice->clear();
    else if (result == 3) *notice = idioma::tr("Hace falta Python 3, zstd y KDialog o Zenity.");
    else if (result) *notice = idioma::tr("No se pudo procesar el archivo. Revisa el formato y los permisos.");
    else *notice = archiveAction == "import" ? idioma::tr("Se importó la configuración. Reinicia SpatialHub para aplicar todos los cambios.") :
                   archiveAction == "settings" ? idioma::tr("Se exportó la configuración.") : idioma::tr("Se guardó el diagnóstico. Revísalo antes de compartirlo.");
  }
  return true;
}
int tomarPestana() {
  const int p = g_pestanaPedida;
  g_pestanaPedida = -1;
  return p;
}

void integracionesDe(const std::string &appid) { g_integJuego = appid, g_integFromGames = false; }

static std::string neuralSignature();   /* (2.7.3) what SpatialHub's plugin says of the running game, for the tab's signature */
static std::string neuralViewerSignature();   /* (2.7.5) and what its viewer module says of itself */
static bool neuralViewerHasContrast();

/* (v1.18) the part of the effect sources: it changes while checking or downloading (the panel remakes the tab) */
std::string firmaEfectos() {
  std::string f;
  for (const char *n : {"efectos-fuentes", "efectos-bajada", "efectos-comprobando"}) {
    struct stat sb {};
    if (::stat(rutaEstadoOdyssey(n).c_str(), &sb) == 0) f += std::to_string((long long)sb.st_mtim.tv_sec) + "." + std::to_string(sb.st_mtim.tv_nsec);
    f += "|";
  }
  /* (2.6.25) and, with RENDERIZADO NEURONAL open, what Neural Forge is doing and what it has saved: «Ahora» and «Dónde actúa»
     follow the game that runs and what is changed from Neural Forge's own window */
  if (g_efectosTab == 1) f += forgepresence::available() ? "|nf1" : "|nf0";
  if (g_efectosTab == 1 && forgepresence::available() && !nfctl::cli().empty()) {   /* (2.7.0) with that tab in sight */
    const nfctl::Now n = nfctl::nowOf(neuralNfStatus());
    f += "nf" + std::to_string((int)n.acting) + "," + std::to_string(n.placement) + "," + std::to_string(n.composing) + "," + n.words + "," + n.secondCard;
    for (const char *file : {"/config.ini", "/games.ini"}) {
      struct stat sb {};
      if (::stat((nfctl::configDir() + file).c_str(), &sb) == 0) f += "," + std::to_string((long long)sb.st_mtim.tv_sec) + "." + std::to_string(sb.st_mtim.tv_nsec);
    }
  }
  /* (2.7.0) and SpatialHub's own plugin, which may be installed or removed with the panel open, and its copied install line */
  if (g_efectosTab == 1) f += neuralown::installedLibrary().empty() ? "|p0" : "|p1", f += monotonicSeconds() < g_neuralCopiedUntil ? "c" : "";
  /* (2.7.3) and what that plugin says of the game that runs (where it acts, its times), who acts of the two, and the hand-over */
  if (g_efectosTab == 1 && !neuralown::installedLibrary().empty()) f += neuralSignature();
  if (g_efectosTab == 1) f += neuralViewerSignature();   /* (2.7.5) and what the viewer's own pass says of itself */
  else f += neuralViewerHasContrast() ? "|c1" : "|c0";
  return f + (efectos::comprobando() ? "c" : "") + (efectos::leerBajada().enMarcha ? "b" : "");
}

std::string firmaIntegraciones() {
  // Include external installs and removals in the existing two-second panel refresh.
  const auto providers = fgChoices();
  std::string mfg;
  struct stat sb {};
  if (::stat(rutaEstadoOdyssey("mako-fg").c_str(), &sb) == 0) mfg = std::to_string((long long)sb.st_mtim.tv_sec) + "." + std::to_string(sb.st_mtim.tv_nsec);
  /* (2.6.25) and what Neural Forge has saved: «Neural Forge procesa en» reads its Placement and whether its second card
     shows the frame, which may be changed from Efectos or from its own window */
  std::string nf = forgepresence::available() ? "|nf1" : "|nf0";
  for (const char *file : {"/config.ini", "/games.ini"})
    if (::stat((nfctl::configDir() + file).c_str(), &sb) == 0) nf += "|" + std::to_string((long long)sb.st_mtim.tv_sec) + "." + std::to_string(sb.st_mtim.tv_nsec);
  return integ::firma() + (ahoraSeg() < g_copiadoHasta ? "|copiado" : "") + "|" + mfg +
         (providers.layer ? "|layer" : "") + (providers.host ? "|fg" : "") + (providers.lossless ? "|lsfg" : "") + nf;
}

void probarEdicion(const std::string &clave, const std::string &texto) {
  g_edit = Edicion{};
  g_edit.id = "integ:" + clave, g_edit.texto = texto, g_edit.cursor = texto.size();
}

// Frame generation controls share the current game and provider choices with the edge menu.
namespace {
struct JuegoFg {
  std::string exe;
  bool enJuego = false;
};
JuegoFg juegoFg() {
  JuegoFg j;
  const auto e = ajuste::leerEstado();
  if (const auto it = e.find("fg_exe"); it != e.end() && it->second != "-") j.exe = it->second;
  if (const auto it = e.find("fg_en_juego"); it != e.end()) j.enJuego = it->second == "si";
  return j;
}
}  // namespace

/* (v1.18) the videos', in serve.conf: `fg_video_activo` (si/no, the «Activar en vídeos» switch) and `fg_video`, the
   multiplier from 2 to 4 (fgvideo.h); (2.7.5) to 6 when Weft generates them (`fg_video_modelo = weft`). Returns the
   multiplier if it is on, otherwise 0 */
int fgVideoMasAlto() {
  const auto sc = ajuste::leerServeConf();
  const auto vm = sc.find("fg_video_modelo");
  return vm == sc.end() || vm->second != "mako" || !mako::generadorInstalado() ? fgpacing::kWeftMost : 4;   /* (3.0.12) «Automático» or nothing said: Weft */
}
int fgVideoMultiplicador() {
  const auto sc = ajuste::leerServeConf();
  const auto it = sc.find("fg_video");
  const int m = it == sc.end() ? 0 : std::atoi(it->second.c_str());
  return m >= 2 && m <= fgVideoMasAlto() ? m : 2;
}
int fgVideoPuesta() {
  const auto sc = ajuste::leerServeConf();
  if (fgmenu::missingVideoHost(sc)) return 0;
  const auto it = sc.find("fg_video");
  const auto ia = sc.find("fg_video_activo");
  const int m = it == sc.end() ? 0 : std::atoi(it->second.c_str());
  const bool activa = ia != sc.end() ? ia->second == "si" : (m >= 2 && m <= fgVideoMasAlto());
  return activa ? fgVideoMultiplicador() : 0;
}

static double adaptivePanelHz();
static void updateBeamDisplay(const Hud::State &st);
static void adaptiveOptions(const Hud::State &st, Hud::ItemPanel &row, int saved) {
  // The game and default pages can open before the display effects page.
  updateBeamDisplay(st);
  const double hz = adaptivePanelHz();
  row.opciones = {""};
  row.elegido = -1;
  row.estadosOpc.clear();
  row.ayudas = {idioma::tr("Enciende o apaga la generación adaptativa.")};
  if (!weftlimit::maximum(hz)) return;
  row.opciones = {"", "-", std::to_string(weftlimit::display(saved, hz)) + " FPS", "+"};
  row.estadosOpc = {0, weftlimit::enabled(saved, hz, weftlimit::minus) ? 0 : 2, 2,
                    weftlimit::enabled(saved, hz, weftlimit::plus) ? 0 : 2};
  row.ayudas.resize(4, idioma::tr("Ajusta el límite de FPS con − y +. Al máximo, el objetivo sigue el refresco de la pantalla. Solo se aplica en Adaptativo."));
}
static bool stepAdaptiveLimit(int sub, int &saved, std::string &said) {
  const int code = sub == 1 ? weftlimit::minus : sub == 3 ? weftlimit::plus : -1;
  const double hz = adaptivePanelHz();
  if (!weftlimit::enabled(saved, hz, code)) return false;
  saved = weftlimit::adjust(saved, hz, code);
  said = std::to_string(weftlimit::display(saved, hz)) + " FPS";
  return true;
}

/* (3.0.12) a game's frame-generation model on its page: «Por defecto» (it follows «Juegos (por defecto)»: no line of its own),
   Weft, MAKO FG or LSFG, by their full names; with Weft, its power and multiplier, presentation and target, as the right edge's
   menu has them. A choice of its own says «propio»; «Por defecto» is going back to the default */
static void filasModeloJuego(Hud::State &st, std::vector<std::string> &ids, const std::string &exe, const optconflict::State *loaded,
                             const optconflict::State *now, bool viewerOnly) {
  (void)loaded;
  auto pon = [&](Hud::ItemPanel it, const std::string &id) {
    st.items.push_back(std::move(it));
    ids.push_back(id);
  };
  const std::string screen = fgScreenKey();
  weftprofile::Game w = weftprofile::of(exe, screen);
  if (viewerOnly) {
    // Never silently switch on a replacement for an in-game generator.
    if (!w.selected) w.on = false;
  } else {
    const fgdefaults::Scope d = fgdefaults::of(false, screen);
    const mako::Perfil p = mako::instalado() ? mako::leer(exe) : mako::Perfil{};
    Hud::ItemPanel model;
    model.tipo = Hud::ItemPanel::Desplegable, model.rotulo = idioma::tr("Modelo");
    model.opciones = {idioma::trf("Por defecto · {}", {fgModelName(d.model, false)}), fgModelName(fgdefaults::Model::Weft, true),
                      fgModelName(fgdefaults::Model::Mako, true), fgModelName(fgdefaults::Model::Lsfg, true)};
    model.elegido = !w.stored ? 0 : w.selected ? 1 : p.modelo == "lossless-scaling" ? 3 : 2;
    model.valorTexto = model.opciones[(size_t)model.elegido];
    model.nota = w.stored ? idioma::tr("propio · «Por defecto» vuelve a lo de todos los juegos") : idioma::tr("sigue a «Juegos (por defecto)»");
    model.ayuda = idioma::tr("Weft (generación de cuadros de SpatialHub) es el recomendado: genera en el visor, en vivo, sin tocar el juego. MAKO FG y LSFG generan dentro del juego con la capa de MAKO y valen al volver a abrirlo.");
    model.estadosOpc = {0, 0, 0, 0};
    optconflict::State other = now ? *now : optconflict::State();
    other.set(optconflict::kWeftModel, false);
    model.ayudas.assign(4, "");
    /* (3.2.18) what MAKO's generation cannot work with and SpatialHub turns off and puts back by itself (fg_next_launch_state.h: the
       game's HDR) no longer holds it in grey; and in a game it can never run in (32 bits, MAKO's 64-bit layer) it is not selectable */
    for (int o = 0; o < optconflict::kCount; o++)
      if (!fgnext::keysOf((optconflict::Opt)o).empty()) other.set((optconflict::Opt)o, false);
    const fgnext::Verdict inGame = fgnext::whenForGame(launchdecision::Generator::MakoFg, fgnext::bitsOf(exe), mako::instalado() && mako::capa32());
    const std::string neverWhy = inGame.when == fgnext::When::Never ? std::string(idioma::tr(fgnext::reason(inGame.why))) : std::string();
    if (!(mako::instalado() && mako::generadorInstalado())) model.estadosOpc[2] = 2, model.ayudas[2] = idioma::tr("hace falta MAKO FG, que no está instalado");
    else if (!neverWhy.empty()) model.estadosOpc[2] = 2, model.ayudas[2] = neverWhy;
    else if (const std::string why = conflictWhy(other, optconflict::kMakoFg); !why.empty()) model.estadosOpc[2] = 2, model.ayudas[2] = why;
    if (!(mako::instalado() && !mako::dllLossless().empty())) model.estadosOpc[3] = 2, model.ayudas[3] = idioma::tr("hace falta Lossless Scaling en Steam y MAKO");
    else if (!neverWhy.empty()) model.estadosOpc[3] = 2, model.ayudas[3] = neverWhy;
    else if (const std::string why = conflictWhy(other, optconflict::kLsfg); !why.empty()) model.estadosOpc[3] = 2, model.ayudas[3] = why;
    pon(model, "fgw:model:" + exe);
    /* (3.2.18) chosen with the game open and waiting for its next launch: said under the row, with why, until that run ends. And what
       was turned off in this game for MAKO's generation, which comes back by itself */
    const auto note = [&](const std::string &text) {
      Hud::ItemPanel n;
      n.tipo = Hud::ItemPanel::Nota, n.rotulo = text;
      pon(n, "");
    };
    if (const fgnext::Pending waits = fgnext::pendingOf(exe); waits.valid && !weftprofile::rules(w))
      note(idioma::trf("Pendiente hasta que vuelvas a abrir el juego. {}", {idioma::tr(fgnext::reason(waits.why))}) +
           (waits.weftRuns && waits.running.on ? std::string(" ") + idioma::tr("Mientras, Weft sigue generando en el visor hasta que cierres el juego.") : std::string()));
    if (const std::string appid = appidOfExe(exe); !appid.empty() && fgnext::holds(appid, optconflict::kHdrGamescope))
      note(idioma::tr("El HDR queda apagado en este juego mientras MAKO genere en él, y vuelve solo después."));
    if (!weftprofile::rules(w)) return;
  }
  Hud::ItemPanel o;
  o.tipo = Hud::ItemPanel::Opciones, o.rotulo = idioma::tr("Generación de cuadros"), o.power = true;
  o.opciones = {"", "x2", "x3", "x4", "x5", "x6"};
  o.valor = w.on, o.elegido = std::clamp(w.multiplier - 1, 1, fgpacing::kWeftMost - 1);
  o.ayudas = {idioma::tr("Enciende o apaga la generación sin perder el multiplicador elegido. Elegir un multiplicador también la enciende.")};
  if (w.target == 3) {
    adaptiveOptions(st, o, w.adaptiveFps);
  }
  pon(o, (w.target == 3 ? "fgw:limit:" : "fgw:mult:") + exe);
  Hud::ItemPanel pr;
  pr.tipo = Hud::ItemPanel::Opciones, pr.rotulo = idioma::tr("Presentación"), pr.opciones = {"FIFO", idioma::tr("Justo a tiempo"), "Mailbox"};
  pr.elegido = w.justInTime ? 1 : w.mailbox ? 2 : 0;
  if (const std::string why = conflictWhy(now ? *now : optconflict::State(), optconflict::kWeftMailbox); !why.empty() && !w.mailbox)
    pr.estadosOpc = {0, 0, 2}, pr.ayudas = {"", "", why};
  pon(pr, "fgw:present:" + exe);
  Hud::ItemPanel tg;
  tg.tipo = Hud::ItemPanel::Opciones, tg.rotulo = idioma::tr("Ritmo de salida");
  tg.opciones = {idioma::tr("Multiplicador"), idioma::tr("Refresco"), std::string(idioma::tr("Refresco")) + " / 2", idioma::tr("Adaptativo")};
  tg.elegido = w.target;
  pon(tg, "fgw:target:" + exe);
}

/* (3.2.18) the Steam game an executable belongs to: the page's own game, or the one the viewer noted it for */
static std::string appidOfExe(const std::string &exe) {
  if (exe.empty()) return {};
  if (!g_integJuego.empty() && optconflict::exeOfGame(integ::cargar(), g_integJuego) == exe) return g_integJuego;
  return mako::appidDeExe(exe);
}

/* (3.0.12) «fgw:model|mult|present|target:exe» */
static bool aplicarFgJuego(const std::string &what, int sub, const std::vector<Juego> &juegos, std::string *aviso) {
  const size_t colon = what.find(':');
  if (colon == std::string::npos) return false;
  const std::string que = what.substr(0, colon), exe = what.substr(colon + 1);
  if (exe.empty()) return false;
  weftprofile::Game w = weftprofile::of(exe, fgScreenKey());
  if (integ::effectsViewerOnly(integ::cargar(), appidOfExe(exe)) || !gameGeneratorAvailable()) {
    if (que == "model") return false;
    if (!w.selected) w.selected = true, w.on = false;
  }
  std::string said;
  bool lines = false;
  if (que == "model") {
    if (sub == 0) {
      if (!weftprofile::forget(exe)) return aviso && (*aviso = idioma::trf("no se pudo guardar: {}", {weftprofile::path()}), true);
      if (aviso) *aviso = idioma::tr("Este juego sigue ahora a «Juegos (por defecto)»");
      fgnext::clear(exe);   /* (3.2.18) what waited was this game's own choice; what was held off for it follows the default's */
      if (const std::string more = fgnext::said(fgnext::settle(appidOfExe(exe), fgnext::chosenFor(exe)), idioma::tr); aviso && !more.empty()) *aviso += ". " + more;
      integ::aplicar(idsDe(juegos), true);
      return true;
    }
    if (sub == 1) {
      w.selected = true;
      std::string err;
      if (const mako::Perfil p = mako::instalado() ? mako::leer(exe) : mako::Perfil{}; p.existe && p.puesta) mako::fijar(exe, {{"frame_generation_enabled", "false"}}, &err);
      said = "Weft";
    } else if (sub == 2 || sub == 3) {
      if (!mako::instalado() || (sub == 2 ? !mako::generadorInstalado() : mako::dllLossless().empty())) return false;
      /* (3.2.18) never in a game MAKO's layer cannot load into (fg_next_launch.h) */
      if (const fgnext::Verdict v = fgnext::whenForGame(launchdecision::Generator::MakoFg, fgnext::bitsOf(exe), mako::capa32()); v.when == fgnext::When::Never)
        return aviso && (*aviso = idioma::tr(fgnext::reason(v.why)), true);
      w.selected = false;
      std::string err;
      if (!mako::fijar(exe, {{"frame_generation_model", sub == 3 ? "'lossless-scaling'" : "'mako-fg'"}}, &err)) {
        if (aviso) *aviso = err;
        return true;
      }
      said = sub == 3 ? "LSFG" : "MAKO FG";
    } else {
      return false;
    }
    lines = true;
  } else if (que == "limit") {
    if (w.target != 3 || !w.selected) return false;
    if (sub == 0) {
      w.on = !w.on;
      said = idioma::tr(w.on ? "Generación encendida" : "Generación apagada");
    } else if (!stepAdaptiveLimit(sub, w.adaptiveFps, said)) return false;
  } else if (que == "mult") {
    if (sub == 0) w.on = !w.on;
    else if (sub >= 1 && sub <= fgpacing::kWeftMost - 1) w.on = true, w.multiplier = sub + 1;
    else return false;
    said = w.on ? "x" + std::to_string(w.multiplier) : std::string("x0");
  } else if (que == "present") {
    if (sub < 0 || sub > 2) return false;
    if (sub == 2 && !w.mailbox) {
      const integ::Estado e = integ::cargar();
      optconflict::State s = g_integJuego.empty() ? optconflict::State() : optconflict::gameState(e, g_integJuego);
      if (const std::string why = conflictWhy(s, optconflict::kWeftMailbox); !why.empty()) return aviso && (*aviso = why, true);
    }
    w.justInTime = sub == 1, w.mailbox = sub == 2, w.presentDefault = false;
    said = sub == 1 ? idioma::tr("Justo a tiempo") : sub == 2 ? "Mailbox" : "FIFO";
  } else if (que == "target") {
    if (sub < 0 || sub > 3) return false;
    w.target = sub;
    said = sub == 3 ? idioma::tr("Adaptativo") : idioma::tr(sub == 0 ? "Multiplicador" : "Refresco") + std::string(sub == 2 ? " / 2" : "");
  } else {
    return false;
  }
  if (!weftprofile::store(exe, w)) return aviso && (*aviso = idioma::trf("no se pudo guardar: {}", {weftprofile::path()}), true);
  std::printf("[weft] %s · from the panel: %s (its own line, %s)\n", exe.c_str(), que.c_str(), weftprofile::path().c_str());
  std::fflush(stdout);
  /* (3.2.18) the model changed: what MAKO's generation cannot work with in this game goes off, or back to what it was
     (fg_next_launch_state.h), before its line is made; with Weft, nothing waits for another launch */
  std::string held;
  if (lines) {
    if (w.selected) fgnext::clear(exe);
    held = fgnext::said(fgnext::settle(appidOfExe(exe), fgnext::chosenFor(exe)), idioma::tr);
  }
  if (lines) integ::aplicar(idsDe(juegos), true);   /* MAKO in or out of the game's launch line */
  if (aviso) *aviso = idioma::trf("{}: propio de este juego", {said}) + (held.empty() ? std::string() : ". " + held);
  return true;
}

/* (v1.18) the rows of a game's MAKO profile (by its executable): those of the FG tab (the running one, ids «fg:what») and
   those of each game's Integraciones (Rodolfo: «remember generation preferences per game and include them in their
   parameter list»; ids «fgj:what:exe»). The profile is MAKO's (its conf.toml), so it is remembered per game by itself */
void filasPerfilMako(Hud::State &st, std::vector<std::string> &ids, const std::string &exe, const std::string &deJuego,
                     const optconflict::State *loaded, const optconflict::State *now) {
  auto pon = [&](Hud::ItemPanel it, const std::string &id) {
    st.items.push_back(std::move(it));
    ids.push_back(id);
  };
  auto idDe = [&](const char *que) { return deJuego.empty() ? std::string("fg:") + que : std::string("fgj:") + que + ":" + exe; };
  const mako::Perfil p = mako::leer(exe);
  const bool generador = mako::generadorInstalado(), lsfg = !mako::dllLossless().empty();
  const int modelo = p.existe ? (p.modelo == "lossless-scaling" ? 0 : 1) : (generador || !lsfg ? 1 : 0);
  static const int kFlujo[4] = {50, 75, 85, 100};
  int flujo = 0;
  for (int k = 1; k < 4; k++)
    if (std::abs((int)std::lround(p.flujo * 100.0) - kFlujo[k]) < std::abs((int)std::lround(p.flujo * 100.0) - kFlujo[flujo])) flujo = k;
  auto opciones = [&](const std::string &rot, std::vector<std::string> opc, int elegido, const char *que) {
    Hud::ItemPanel o;
    o.tipo = Hud::ItemPanel::Opciones, o.rotulo = rot, o.opciones = std::move(opc), o.elegido = elegido;
    pon(o, idDe(que));
  };
  /* (v1.86) yes or no is a switch, as in the rest of the panel and in the videos', and the multiplier only comes out with it on (x0, which is
     the same as off, stays in the right edge's menu) */
  auto yesNo = [&](const std::string &label, bool on, const char *what) {
    Hud::ItemPanel o;
    o.tipo = Hud::ItemPanel::Interruptor, o.rotulo = label, o.valor = on;
    pon(o, idDe(what));
  };
  /* (3.0.6) what MAKO's generation breaks in this game (option_conflicts.h): Weft as its model, or gamescope's HDR or Neural
     Forge inside gamescope. Off, it cannot be turned on while those are; on together in the files, it shows off and inactive */
  optconflict::State exeLoaded, exeNow;
  if (!loaded || !now) {
    optconflict::addFrameGeneration(exeLoaded, exe);
    exeNow = exeLoaded;
    optconflict::resolve(exeNow);
    loaded = &exeLoaded, now = &exeNow;
  }
  const std::string makoOff = conflictInactive(*loaded, *now, optconflict::kMakoFg);
  const std::string makoWhy = makoOff.empty() && !(p.existe && p.puesta) ? conflictWhy(*now, optconflict::kMakoFg) : std::string();
  /* (2.7.5) one row: the power button where x0 would be, then x2 to x6 (MAKO goes up to x4: x5 and x6 in grey, with why) */
  {
    Hud::ItemPanel o;
    o.tipo = Hud::ItemPanel::Opciones, o.rotulo = idioma::tr("Generación de cuadros"), o.power = true;
    o.opciones = {"", "x2", "x3", "x4", "x5", "x6"};
    o.valor = p.existe && p.puesta && makoOff.empty(), o.elegido = std::max(1, std::min(3, p.multiplicador - 1));
    o.estadosOpc = {0, 0, 0, 0, 2, 2};
    o.ayudas = {idioma::tr("Enciende o apaga la generación sin perder el multiplicador elegido. Elegir un multiplicador también la enciende."), "", "", "",
                idioma::tr("MAKO llega a x4: x5 y x6 son de Weft"), idioma::tr("MAKO llega a x4: x5 y x6 son de Weft")};
    const std::string why = makoOff.empty() ? makoWhy : makoOff;
    if (!why.empty()) {
      o.estadosOpc.assign(o.opciones.size(), 2);
      for (size_t k = 0; k < 4; k++) o.ayudas[k] = why;
    }
    pon(o, idDe("multiplicador"));
    if (!why.empty()) {   /* the power row has no note under its name: the reason, in a line of its own */
      Hud::ItemPanel n;
      n.tipo = Hud::ItemPanel::Nota, n.rotulo = why;
      pon(n, "");
    }
  }
  /* (v1.18) the rest belongs to the generation: off, it is not seen (the profile keeps it and it comes back on turning it
     on) */
  if (!makoOff.empty()) return;
  if (!(p.existe && p.puesta)) {
    Hud::ItemPanel n;   /* (v1.49) fg_memory.h */
    n.tipo = Hud::ItemPanel::Nota;
    n.rotulo = idioma::tr("Apagada en cada juego hasta que la enciendas en él. Cada juego recuerda cómo la dejaste.");
    pon(n, "");
    return;
  }
  /* (v1.18) the model only if there is something to choose: with Lossless Scaling in Steam (Rodolfo: «que no se muestre
     lsfg salvo que este instalado»); without it, MAKO FG */
  if (lsfg) {
    Hud::ItemPanel o;
    o.tipo = Hud::ItemPanel::Opciones, o.rotulo = idioma::tr("Modelo"), o.opciones = {"LSFG", "MAKO FG"}, o.elegido = modelo;
    /* (3.0.6) LSFG does not take the forced FIFO of «Límite de FPS: Pantalla» (option_conflicts.h) */
    const std::string why = modelo == 0 ? std::string() : conflictWhy(*now, optconflict::kLsfg);
    if (!why.empty()) o.estadosOpc = {2, 0}, o.ayudas = {why, ""};
    pon(o, idDe("modelo"));
    if (!why.empty()) {
      Hud::ItemPanel n;
      n.tipo = Hud::ItemPanel::Nota, n.rotulo = why;
      pon(n, "");
    }
  }
  /* (v1.49) the flow and the performance mode, by hand as in the FPS box's menu since 1.48 (Rodolfo: «el test de framegen tarda
     mucho, trae de vuelta las opciones manuales»); here the note of the automatic test had stayed */
  opciones(idioma::tr("Flujo"), {"50 %", "75 %", "85 %", "100 %"}, flujo, "flujo");
  yesNo(idioma::tr("Modo rendimiento"), p.rendimiento, "rendimiento");
  opciones(idioma::tr("Presentación"), {"FIFO", "Mailbox"}, p.mailbox ? 1 : 0, "presentacion");   /* (v1.52) */
  Hud::ItemPanel n;
  n.tipo = Hud::ItemPanel::Nota;
  n.rotulo = idioma::tr("FIFO: un cuadro por refresco, en orden (lo de MAKO). Mailbox: menos espera, puede saltarse cuadros. Vale al volver a abrir el juego.");
  pon(n, "");
}

/* (v1.18) a row of `exe`'s MAKO profile: the FG tab's or a game's Integraciones' */
static bool aplicarPerfilMako(const std::string &exe, const std::string &que, int sub, std::string *aviso);

/* ---- (v1.18) the videos' upscaling (reescala.h), the tab that comes out in the place of Integraciones with the panel over
   a video. Rodolfo: «en videos se puede mostrar una seccion de upscaling en lugar de integraciones?», «recordar la
   resolucion final de preferencia y ajustar cualquier video a ella», «or might not want the function at all turned on»,
   «name it as shader method if that is the way it works». It goes in serve.conf (valid for any video) and the viewer picks
   it up in a second ---- */
static const int kOrigenesReesc[6] = {0, 144, 360, 480, 720, 1080};
/* (v1.86) the final sizes that mean something on the hub's screen: its own (0) and the smaller ones. The bigger ones upscaled and were brought
   down again: measured, they cost more and did not look sharper. One that is set stays in the row */
static std::vector<int> finalsOfVideos(int chosen) {
  int tall = 0;
  for (const pantallas::Pantalla &p : seenScreens()) tall = std::max(tall, p.alto);
  std::vector<int> v = {0};
  for (const int k : {1080, 1440, 2160, 3240, 4320})
    if (k == chosen || tall <= 0 || k < tall) v.push_back(k);
  return v;
}
static void filasReescalado(Hud::State &st, std::vector<std::string> &ids) {
  auto pon = [&](Hud::ItemPanel it, const std::string &id) {
    st.items.push_back(std::move(it));
    ids.push_back(id);
  };
  const reescala::Ajustes a = reescala::deServeConf(ajuste::leerServeConf());
  /* (v1.18) its preview, at the top like Efectos' (Rodolfo: «tambien añade una vista preview como la de depth y efectos»):
     the panel in a column and the video in sight, as it arrives to the left of the line and upscaled to the right */
  if (st.marco) {
    Hud::ItemPanel d;
    d.tipo = Hud::ItemPanel::Interruptor;
    d.rotulo = idioma::tr("Vista previa");
    d.valor = st.vistaEfectos && st.vistaReescalado;
    d.centrado = !d.valor;
    d.apagado = !st.vistaEnVivo && !d.valor;
    if (d.valor) d.nota = idioma::tr("A la izquierda de la raya, el vídeo como llega; a la derecha, reescalado");
    d.ayuda = idioma::tr("El vídeo a pantalla completa partido por una raya: a un lado como llega y al otro reescalado, con los ajustes a la izquierda.");
    pon(d, "vista_reescalado");
  }
  /* what the viewer is doing now (it notes it in its state): «1080p → 3840×2160 · FSR 1», or why it does not upscale */
  {
    std::string ahora;
    if (a.puesto && readSmallFile(rutaEstadoOdyssey("reescalado"), ahora) && !strTrim(ahora).empty()) {
      Hud::ItemPanel n;
      n.tipo = Hud::ItemPanel::Nota;
      n.rotulo = idioma::trf("Ahora: {}", {strTrim(ahora)});
      pon(n, "");
    }
  }
  Hud::ItemPanel s;
  s.tipo = Hud::ItemPanel::Seccion, s.rotulo = idioma::tr("REESCALADO DE LOS VÍDEOS · POR SHADER"), s.talCual = true;
  pon(s, "");
  Hud::ItemPanel p;
  p.tipo = Hud::ItemPanel::Interruptor, p.rotulo = idioma::tr("Reescalado por shader"), p.valor = a.puesto, p.pildora = true;
  p.nota = idioma::tr("FSR 1 en el visor: rehace el estirado del reproductor y enfoca. Vale para cualquier vídeo");
  p.ayuda = idioma::tr("El reproductor ya estira el vídeo hasta la pantalla (un 1080p en 4K, cada punto del vídeo en 2x2 de la pantalla). Encendido, el visor recupera los puntos del vídeo, los vuelve a subir con FSR 1 (que sigue los cantos) y enfoca. Corre en la tarjeta, como un efecto, y vale en 3D y en ShaderHub.");
  pon(p, "reesc:puesto");
  if (!a.puesto) return;
  Hud::ItemPanel f;
  f.tipo = Hud::ItemPanel::Opciones, f.rotulo = idioma::tr("Resolución final");
  f.elegido = 0;
  for (const int k : finalsOfVideos(a.final)) {
    if (k == a.final) f.elegido = (int)f.opciones.size();
    f.opciones.push_back(k == 0 ? std::string(idioma::tr("Pantalla")) : k == 2160 ? std::string("4K") : k == 3240 ? std::string("6K") : k == 4320 ? std::string("8K") : std::to_string(k) + "p");
  }
  f.ayuda = idioma::tr("A la que se lleva cualquier vídeo, y se recuerda. Con una menor que la pantalla, los vídeos que ya llegan a ella no se tocan.");
  pon(f, "reesc:final");
  Hud::ItemPanel o;
  o.tipo = Hud::ItemPanel::Opciones, o.rotulo = idioma::tr("Resolución del vídeo");
  o.opciones = {idioma::tr("Auto"), "144p", "360p", "480p", "720p", "1080p"};
  o.elegido = a.origen == 144 ? 1 : a.origen == 360 ? 2 : a.origen == 480 ? 3 : a.origen == 720 ? 4 : a.origen == 1080 ? 5 : 0;
  o.ayuda = idioma::tr("En Auto el visor la mide sola en la imagen, cada segundo. Si no acierta (lo dice el menú del borde derecho), ponla a mano.");
  pon(o, "reesc:origen");
  Hud::ItemPanel n;
  n.tipo = Hud::ItemPanel::Deslizador, n.rotulo = idioma::tr("Nitidez");
  n.frac = a.nitidez, n.fracDefecto = 0.5f;
  char t[16];
  std::snprintf(t, sizeof t, "%d %%", (int)std::lround(a.nitidez * 100.0f));
  n.valorTexto = t;
  n.ayuda = idioma::tr("El enfoque de FSR 1 (RCAS) sobre lo reescalado, con su freno de ruido. En 0 no enfoca.");
  pon(n, "reesc:nitidez");
  Hud::ItemPanel nt;
  nt.tipo = Hud::ItemPanel::Nota;
  nt.rotulo = idioma::tr("Encendido de fábrica. Se sube todo lo que llegue a menos resolución que la pantalla (desde 1,4 veces: un 1440p o menos en 4K). Lo que ya va a la resolución de la pantalla, y lo que no venga estirado en bilineal, se deja tal como llega.");
  pon(nt, "");
}
static const std::vector<std::string> youtubeStrengths{"", "60", "80", "100", "120", "150"};
static const std::vector<std::string> youtubeUpscale{"", "no", "si"};
/* (2.7.5) YouTube's frame generation, as its row shows it: on or off and the multiplier kept (`youtube_fg_video_last` while
   off); with nothing of its own, the videos' general setting */
struct YoutubeFrames {
  bool on = false, own = false;
  int mult = 2;
};
static YoutubeFrames youtubeFrames(const std::map<std::string, std::string> &config) {
  YoutubeFrames f;
  f.on = fgVideoPuesta() > 0, f.mult = fgVideoMultiplicador();
  const auto it = config.find(videoprofile::kFrames);
  if (it == config.end() || it->second.empty()) return f;
  const int value = std::atoi(it->second.c_str());
  if (it->second != "0" && (value < 2 || value > fgpacing::kWeftMost)) return f;
  f.own = true, f.on = value >= 2;
  if (f.on) f.mult = value;
  else if (const auto last = config.find(videoprofile::kFramesLast); last != config.end()) {
    const int kept = std::atoi(last->second.c_str());
    if (kept >= 2 && kept <= fgpacing::kWeftMost) f.mult = kept;
  }
  f.mult = std::min(f.mult, fgVideoMasAlto());
  if (fgmenu::missingVideoHost(config)) f.on = false;
  return f;
}

static void youtubeRows(Hud::State &st, std::vector<std::string> &ids) {
  const auto config = ajuste::leerServeConf();
  Hud::ItemPanel section;
  section.tipo = Hud::ItemPanel::Seccion;
  section.rotulo = "YouTube";
  st.items.push_back(section);
  ids.emplace_back();
  auto pick = [&](const char *key, const std::string &label, const std::string &inherit, const std::vector<std::string> &values,
                  std::vector<std::string> choices, const std::string &help = {}) {
    Hud::ItemPanel row;
    row.tipo = Hud::ItemPanel::Desplegable;
    row.rotulo = label;
    row.ayuda = help;
    row.opciones.push_back(inherit);
    row.opciones.insert(row.opciones.end(), choices.begin(), choices.end());
    row.elegido = 0;
    if (const auto it = config.find(key); it != config.end()) {
      const auto value = std::find(values.begin(), values.end(), it->second);
      if (value != values.end()) row.elegido = static_cast<int>(value - values.begin());
    }
    row.valorTexto = row.opciones[row.elegido];
    st.items.push_back(std::move(row));
    ids.emplace_back(key);
  };
  if (!st.sin3D)
    pick(videoprofile::kStrength, idioma::tr("Fuerza del relieve"), idioma::tr("Usar el relieve general"), youtubeStrengths,
         {"60 %", "80 %", "100 %", "120 %", "150 %"}, idioma::tr("Para vídeos en el visor con el enfoque automático activo."));
  pick(videoprofile::kUpscale, idioma::tr("Reescalado"), idioma::tr("Usar el reescalado general"), youtubeUpscale, {idioma::tr("Apagado"), idioma::tr("Encendido")});
  /* (2.7.5) one row: the power button where x0 was, then x2 to x6 (MAKO FG's host stops at x4: x5 and x6 in grey, with why) */
  const YoutubeFrames frames = youtubeFrames(config);
  Hud::ItemPanel row;
  row.tipo = Hud::ItemPanel::Opciones, row.rotulo = idioma::tr("Generación de cuadros"), row.power = true;
  row.opciones = {"", "x2", "x3", "x4", "x5", "x6"};
  row.valor = frames.on, row.elegido = std::clamp(frames.mult - 1, 1, fgpacing::kWeftMost - 1);
  row.ayudas = {idioma::tr("Enciende o apaga la generación sin perder el multiplicador elegido. Elegir un multiplicador también la enciende.")};
  if (!frames.own) row.ayudas[0] += std::string(" ") + idioma::tr("Hasta que elijas aquí, sigue el ajuste general de los vídeos.");
  if (fgVideoMasAlto() < 6) {
    row.estadosOpc = {0, 0, 0, 0, 2, 2};
    row.ayudas.resize(6), row.ayudas[4] = row.ayudas[5] = idioma::tr("MAKO llega a x4: x5 y x6 son de Weft");
  }
  st.items.push_back(std::move(row));
  ids.emplace_back(videoprofile::kFrames);
}

static bool aplicarReescalado(const std::string &que, int sub, float frac, std::string *aviso) {
  const reescala::Ajustes a = reescala::deServeConf(ajuste::leerServeConf());
  std::string clave, valor, dicho, e;
  if (que == "puesto") {
    clave = "reescalado", valor = a.puesto ? "no" : "si";
    dicho = idioma::tr(a.puesto ? "Reescalado apagado" : "Reescalado encendido");
  } else if (que == "final") {
    const std::vector<int> finals = finalsOfVideos(a.final);
    if (sub < 0 || (size_t)sub >= finals.size()) return false;
    const int k = finals[(size_t)sub];
    clave = "reescalado_final", valor = k ? std::to_string(k) : std::string("pantalla");
    dicho = idioma::trf("Resolución final: {}", {k == 0 ? std::string(idioma::tr("Pantalla")) : k == 2160 ? std::string("4K") : k == 3240 ? std::string("6K") : k == 4320 ? std::string("8K") : valor + "p"});
  } else if (que == "origen") {
    if (sub < 0 || sub > 5) return false;
    clave = "reescalado_origen", valor = kOrigenesReesc[sub] ? std::to_string(kOrigenesReesc[sub]) : std::string("auto");
    dicho = idioma::trf("Resolución del vídeo: {}", {sub == 0 ? std::string(idioma::tr("Auto")) : valor + "p"});
  } else if (que == "nitidez") {
    char t[16];
    const float v = std::round(std::clamp(frac, 0.0f, 1.0f) * 20.0f) / 20.0f;
    std::snprintf(t, sizeof t, "%.2f", (double)v);
    clave = "reescalado_nitidez", valor = t;
    dicho = idioma::trf("Nitidez {} %", {std::to_string((int)std::lround(v * 100.0f))});
  } else {
    return false;
  }
  if (!ajuste::fijarEnServeConf(clave, valor, &e)) {
    if (aviso) *aviso = idioma::trf("no se pudo guardar: {}", {e});
    return true;
  }
  if (aviso) *aviso = dicho;
  return true;
}

static void appendMakoRemovalButtons(Hud::State &st, std::vector<std::string> &ids, bool hasLayer, bool hasModel) {
  const long now = ::time(nullptr);
  auto pon = [&](Hud::ItemPanel item, const char *id) {
    st.items.push_back(std::move(item));
    ids.emplace_back(id);
  };
  if (hasModel) {   /* the MAKO FG SpatialHub installed: it can be removed alone */
    Hud::ItemPanel b;
    b.tipo = Hud::ItemPanel::Boton, b.rotulo = idioma::tr("Quitar MAKO FG");
    b.nota = idioma::tr("El modelo que instaló SpatialHub; MAKO se queda.");
    b.valorTexto = idioma::tr(g_confirmarMakoFg > now ? "¿Seguro? Pica otra vez" : "Quitar");
    b.valor = true, b.peligro = true;
    pon(b, "fg:quitar_fg");
  }
  if (hasLayer) {   /* (Rodolfo: «tambien añade desinstalador de mako»): two clicks, like SpatialHub's */
    Hud::ItemPanel b;
    b.tipo = Hud::ItemPanel::Boton, b.rotulo = idioma::tr("Desinstalar MAKO");
    b.nota = idioma::tr("La capa y su MAKO FG; pide tu clave para su paquete. Su configuración se queda.");
    b.valorTexto = idioma::tr(g_confirmarMako > now ? "¿Seguro? Pica otra vez" : "Desinstalar");
    b.valor = true, b.peligro = true;
    pon(b, "fg:desinstalar");
  }
}

static void filasFgVideosYJuego(Hud::State &st, std::vector<std::string> &ids);
static void filasFgEstado(Hud::State &st, std::vector<std::string> &ids);
/* (3.0.12) the models by their full names: the short one where room is tight, the full one in lists and help lines */
static std::string fgModelName(fgdefaults::Model m, bool full) {
  switch (m) {
    case fgdefaults::Model::Auto: return std::string(idioma::tr("Automático")) + " (Weft)";
    case fgdefaults::Model::Weft: return full ? std::string("Weft (") + idioma::tr("generación de cuadros de SpatialHub") + ")" : std::string("Weft");
    case fgdefaults::Model::Mako: return full ? std::string("MAKO FG (") + idioma::tr("generación de cuadros de MAKO Renderer") + ")" : std::string("MAKO FG");
    case fgdefaults::Model::Lsfg: return full ? std::string("LSFG (Lossless Scaling Frame Generation)") : std::string("LSFG");
  }
  return {};
}
static std::string fgScreenKey();
static std::string fgScreenName();

/* (3.0.12) «Juegos (por defecto)» and «Vídeos (por defecto)» (fg_defaults.h): what a game or a video with no choice of its own
   follows, live. Rodolfo: «que FG deje editarse para seleccionar el por defecto o preferencias default de juego o video» */
static void filasFgPorDefecto(Hud::State &st, std::vector<std::string> &ids) {
  auto pon = [&](Hud::ItemPanel it, const std::string &id) {
    st.items.push_back(std::move(it));
    ids.push_back(id);
  };
  const std::string screen = fgScreenKey();
  const auto choices = fgChoices();
  Hud::ItemPanel sec;
  sec.tipo = Hud::ItemPanel::Seccion, sec.rotulo = idioma::tr("GENERACIÓN DE CUADROS · POR DEFECTO");
  pon(sec, "");
  Hud::ItemPanel intro;
  intro.tipo = Hud::ItemPanel::Nota;
  intro.rotulo = idioma::trf("Lo que siguen en vivo los juegos y los vídeos sin elección propia. La presentación y el ritmo son de esta pantalla ({}).", {fgScreenName()});
  pon(intro, "");
  auto scopeRows = [&](bool videos) {
    Hud::ItemPanel head;
    // Headings of their own on the desktop, so a wide page sets them side by side.
    head.tipo = st.dashboardChild || st.controllerLayout || st.pad ? Hud::ItemPanel::Nota : Hud::ItemPanel::Seccion;
    head.rotulo = idioma::tr(videos ? "Vídeos (por defecto)" : "Juegos (por defecto)");
    pon(head, "");
    const std::string pre = videos ? "fgdef:videos:" : "fgdef:games:";
    fgdefaults::Scope d = fgdefaults::of(videos, screen);
    if (!videos) d = choices.gameDefaults(d);
    const auto sc = ajuste::leerServeConf();
    if (videos) {   /* the videos' model, power and multiplier are serve.conf's, as the right edge's menu writes them */
      const auto vm = sc.find("fg_video_modelo");
      d.model = !choices.host || vm == sc.end() || vm->second == "auto" ? fgdefaults::Model::Auto : vm->second == "weft" ? fgdefaults::Model::Weft : fgdefaults::Model::Mako;
      if (!d.screenOwn) {
        const auto vp = sc.find("fg_video_presentacion"), vo = sc.find("fg_video_objetivo");
        d.present = vp == sc.end() ? 2 : vp->second == "justo" ? 2 : vp->second == "mailbox" ? 1 : 0;
        d.target = vo == sc.end() ? 0 : vo->second == "refresco" ? 1 : vo->second == "mitad" ? 2 : vo->second == "adaptativo" ? 3 : 0;
      }
    }
    if (choices.selector(videos)) {
      Hud::ItemPanel model;
      model.tipo = Hud::ItemPanel::Desplegable, model.rotulo = idioma::tr("Modelo");
      for (fgdefaults::Model m : {fgdefaults::Model::Auto, fgdefaults::Model::Weft, fgdefaults::Model::Mako, fgdefaults::Model::Lsfg})
        if (!(videos && m == fgdefaults::Model::Lsfg)) model.opciones.push_back(fgModelName(m, true));
      model.elegido = (int)d.model, model.valorTexto = model.opciones[(size_t)model.elegido];
      model.ayuda = idioma::tr("Automático elige el generador por ti: hoy es Weft (generación de cuadros de SpatialHub), el recomendado. MAKO FG y LSFG van dentro del juego, con la capa de MAKO, y valen al volver a abrirlo.");
      model.estadosOpc.assign(model.opciones.size(), 0);
      if (!choices.host) model.estadosOpc[2] = 2;
      if (!videos && !choices.lossless) model.estadosOpc[3] = 2;
      pon(model, pre + "model");
    }
    const bool weft = fgdefaults::weftModel(d.model);
    if (videos) {   /* the videos' power and multiplier: «Activar en vídeos», as before */
      Hud::ItemPanel o;
      o.tipo = Hud::ItemPanel::Opciones, o.rotulo = idioma::tr("Activar en vídeos"), o.power = true;
      o.opciones = {"", "x2", "x3", "x4", "x5", "x6"};
      o.valor = fgVideoPuesta() > 0, o.elegido = fgVideoMultiplicador() - 1;
      o.ayudas = {idioma::tr("Enciende o apaga la generación sin perder el multiplicador elegido. Elegir un multiplicador también la enciende.")};
      if (fgVideoMasAlto() < 6) o.estadosOpc = {0, 0, 0, 0, 2, 2}, o.ayudas.resize(6), o.ayudas[4] = o.ayudas[5] = idioma::tr("MAKO llega a x4: x5 y x6 son de Weft");
      if (weft && d.target == 3) {
        adaptiveOptions(st, o, d.adaptiveFps);
      }
      pon(o, weft && d.target == 3 ? pre + "limit" : "fg:video");
    } else {
      Hud::ItemPanel o;
      o.tipo = Hud::ItemPanel::Opciones, o.rotulo = idioma::tr("Generación de cuadros"), o.power = true;
      o.opciones = {"", "x2", "x3", "x4", "x5", "x6"};
      o.valor = d.on, o.elegido = std::clamp(d.multiplier - 1, 1, weft ? 5 : 3);
      o.ayudas = {idioma::tr("Enciende o apaga la generación sin perder el multiplicador elegido. Elegir un multiplicador también la enciende.")};
      if (!weft) o.estadosOpc = {0, 0, 0, 0, 2, 2}, o.ayudas.resize(6), o.ayudas[4] = o.ayudas[5] = idioma::tr("MAKO llega a x4: x5 y x6 son de Weft");
      if (weft && d.target == 3) {
        adaptiveOptions(st, o, d.adaptiveFps);
      }
      pon(o, pre + (weft && d.target == 3 ? "limit" : "mult"));
    }
    if (!weft) return;
    Hud::ItemPanel pr;
    pr.tipo = Hud::ItemPanel::Opciones, pr.rotulo = idioma::tr("Presentación"), pr.opciones = {"FIFO", idioma::tr("Justo a tiempo"), "Mailbox"};
    pr.elegido = d.present == 2 ? 1 : d.present == 1 ? 2 : 0;
    pr.ayudas = {idioma::tr("Un cuadro por refresco, en orden: lo más fluido."), idioma::tr("FIFO con el cuadro más reciente justo antes de cada refresco: menos latencia."),
                 idioma::tr("Sin esperar al refresco: cuadros de verdad por el multiplicador, la menor latencia.")};
    pon(pr, pre + "present");
    Hud::ItemPanel tg;
    tg.tipo = Hud::ItemPanel::Opciones, tg.rotulo = idioma::tr("Ritmo de salida");
    tg.opciones = {idioma::tr("Multiplicador"), idioma::tr("Refresco"), std::string(idioma::tr("Refresco")) + " / 2", idioma::tr("Adaptativo")};
    tg.elegido = d.target;
    tg.ayudas = {idioma::tr("Tantos cuadros por cada cuadro de verdad (x2 a x6), repartidos en su intervalo."),
                 idioma::tr("Un cuadro para cada refresco de la pantalla, hecho para ese instante, venga el juego al ritmo que venga. Va algo más de un cuadro del juego por detrás."),
                 idioma::tr("Lo mismo para uno de cada dos refrescos: la mitad del ritmo de la pantalla."),
                 idioma::tr("Ajusta el límite de FPS con − y +. Al máximo, el objetivo sigue el refresco de la pantalla. Solo se aplica en Adaptativo.")};
    pon(tg, pre + "target");
    if (!videos && offload::opposite(integ::offloadCards(), integ::pciJuego())) {
      /* (3.1) Weft's analysis on the other card is Offload's «Weft: análisis» (one setting, one place: Rodolfo, «cualquier sección que
         tenga cosas duplicadas ya nada más va a aparecer una vez»): here only the way there */
      Hud::ItemPanel wf;
      wf.tipo = Hud::ItemPanel::Boton, wf.rotulo = idioma::tr("Weft: su análisis en la otra tarjeta");
      wf.nota = idioma::tr(offload::of(screen)[offload::kAnalysis] == offload::kOther ? "En la otra tarjeta" : "En la del monitor");
      wf.valorTexto = idioma::trf("En Ajustes › {}", {idioma::tr("Distribuidor de carga entre tarjetas")}), wf.valor = true;
      pon(wf, "ajustes:abrir:offload");
    }
  };
  scopeRows(false);
  scopeRows(true);
}

/* (3.0.12) the defaults' rows: «fgdef:games|videos:model|mult|present|target» */
static bool aplicarFgPorDefecto(const std::string &what, int sub, const std::vector<Juego> &juegos, std::string *aviso) {
  const bool videos = what.rfind("videos:", 0) == 0;
  const std::string que = what.substr(videos ? 7 : 6);
  const std::string screen = fgScreenKey();
  fgdefaults::Scope d = fgdefaults::of(videos, screen);
  if (!videos && que != "model") d = fgChoices().gameDefaults(d);
  std::string said, e;
  if (videos) {
    const auto sc = ajuste::leerServeConf();
    if (!d.screenOwn) {
      const auto vp = sc.find("fg_video_presentacion"), vo = sc.find("fg_video_objetivo");
      d.present = vp == sc.end() ? 2 : vp->second == "justo" ? 2 : vp->second == "mailbox" ? 1 : 0;
      d.target = vo == sc.end() ? 0 : vo->second == "refresco" ? 1 : vo->second == "mitad" ? 2 : vo->second == "adaptativo" ? 3 : 0;
    }
    if (que == "model") {
      if (sub < 0 || sub > 2 || (sub == 2 && !mako::generadorInstalado())) return false;
      if (!ajuste::fijarEnServeConf("fg_video_modelo", sub == 0 ? "auto" : sub == 1 ? "weft" : "mako", &e)) {
        if (aviso) *aviso = idioma::trf("no se pudo guardar: {}", {e});
        return true;
      }
      if (aviso) *aviso = idioma::trf("Vídeos (por defecto): {}", {fgModelName((fgdefaults::Model)sub, false)});
      return true;
    }
  }
  if (que == "model") {
    if (sub < 0 || sub > 3) return false;
    if ((sub == 2 && !(mako::instalado() && mako::generadorInstalado())) || (sub == 3 && !(mako::instalado() && !mako::dllLossless().empty()))) return false;
    d.model = (fgdefaults::Model)sub, said = fgModelName(d.model, false);
  } else if (que == "limit") {
    if (d.target != 3 || (!videos && !fgdefaults::weftModel(d.model))) return false;
    if (sub == 0 && !videos) {
      d.on = !d.on;
      said = idioma::tr(d.on ? "Generación encendida" : "Generación apagada");
    } else if (!stepAdaptiveLimit(sub, d.adaptiveFps, said)) return false;
  } else if (que == "mult") {
    const bool weft = fgdefaults::weftModel(d.model);
    if (sub == 0) d.on = !d.on;
    else if (sub >= 1 && sub <= (weft ? 5 : 3)) d.on = true, d.multiplier = sub + 1;
    else return false;
    said = d.on ? "x" + std::to_string(d.multiplier) : std::string("x0");
  } else if (que == "present") {
    if (sub < 0 || sub > 2) return false;
    d.present = sub == 1 ? 2 : sub == 2 ? 1 : 0;
    said = sub == 1 ? idioma::tr("Justo a tiempo") : sub == 2 ? "Mailbox" : "FIFO";
  } else if (que == "target") {
    if (sub < 0 || sub > 3) return false;
    d.target = sub;
    said = sub == 3 ? idioma::tr("Adaptativo") : idioma::tr(sub == 0 ? "Multiplicador" : "Refresco") + std::string(sub == 2 ? " / 2" : "");
  } else {
    return false;
  }
  if (!fgdefaults::store(videos, screen, d)) {
    if (aviso) *aviso = idioma::trf("no se pudo guardar: {}", {fgdefaults::path()});
    return true;
  }
  std::printf("[fg] %s' default · model %s, %s x%d, %s, %s (this monitor: %s)\n", videos ? "videos" : "games", fgdefaults::word(d.model), d.on ? "on" : "off",
              d.multiplier, fgdefaults::presentWord(d.present), fgdefaults::targetWord(d.target), screen.c_str());
  std::fflush(stdout);
  /* a model that lives inside the game (MAKO, LSFG) as the default changes the launch lines of the games without a choice */
  if (!videos && que == "model") integ::aplicar(idsDe(juegos), true);
  if (aviso) *aviso = idioma::trf(videos ? "Vídeos (por defecto): {}" : "Juegos (por defecto): {}", {said});
  return true;
}

/* (3.0.56) the FG tab went into Ajustes › Fluidez (Rodolfo: «si vas a poner fluidez ahí pues ya quita la pestaña de FG»); what it had that
   the section did not, here, in two parts. In sight: the videos' FPS monitor. (3.1) The running game's MAKO profile is its page's
   (Juegos › its gear): Fluidez only leads there (settingsRowsAll) */
static void filasFgVideosYJuego(Hud::State &st, std::vector<std::string> &ids) {
  auto pon = [&](Hud::ItemPanel it, const std::string &id) {
    st.items.push_back(std::move(it));
    ids.push_back(id);
  };
  /* (v1.18) the videos' basic monitor, with its switch (apart from the games'); «Activar en vídeos» is in «Vídeos (por defecto)» */
  {
    Hud::ItemPanel sv;
    sv.tipo = Hud::ItemPanel::Seccion, sv.rotulo = idioma::tr("VÍDEOS");
    pon(sv, "");
    Hud::ItemPanel fv;
    fv.tipo = Hud::ItemPanel::Interruptor, fv.rotulo = idioma::tr("Monitor de FPS en vídeos");
    const auto scv = ajuste::leerServeConf();
    const auto ifv = scv.find("fps_video");
    fv.valor = ifv != scv.end() && ifv->second == "si";
    fv.ayuda = idioma::tr("Un cuadrito sobre los vídeos, con el estilo del FPS monitor: los cuadros del vídeo y, con la generación puesta, los generados. Se enciende aparte del de los juegos.");
    pon(fv, "fg:fps_video");
  }
}
/* and in its «Avanzado»: which MAKO FG is there, and Lossless Scaling's notes (MAKO's installers and uninstallers are already in
   Fluidez and in Programa › Zona de peligro) */
static void filasFgEstado(Hud::State &st, std::vector<std::string> &ids) {
  auto pon = [&](Hud::ItemPanel it, const std::string &id) {
    st.items.push_back(std::move(it));
    ids.push_back(id);
  };
  if (!mako::leerInstalacion().enMarcha) {
    const std::string sis = mako::hostSistema(), propio = mako::hostPropio();
    Hud::ItemPanel b;
    b.tipo = Hud::ItemPanel::Nota;
    if (!sis.empty()) b.rotulo = idioma::tr("MAKO FG: el de MAKO, junto a su biblioteca");
    else if (!propio.empty())
      b.rotulo = idioma::trf("MAKO FG {} instalado: los juegos con MAKO lo reciben con MAKO_FG_HOST (uso no comercial, CC BY-NC 4.0)",
                             {mako::kVersionGenerador});
    if (!b.rotulo.empty()) pon(b, "");
  }
  /* (v1.18) Lossless Scaling, only if it is there: its DLL (MAKO's LSFG model) and lsfg-vk, its Linux layer (mako.h) */
  const std::string dll = mako::dllLossless();
  const bool capa = mako::lsfgVkInstalado();
  const bool soloLsfgVk = dll.empty() && !mako::dllLsfgVk().empty();   /* Steam's «lsfg-vk» version: another DLL */
  if (dll.empty() && !capa && !soloLsfgVk) return;
  Hud::ItemPanel sl;
  sl.tipo = Hud::ItemPanel::Seccion, sl.rotulo = "LOSSLESS SCALING · LSFG", sl.talCual = true;
  pon(sl, "");
  auto note = [&](const char *text) {
    Hud::ItemPanel n;
    n.tipo = Hud::ItemPanel::Nota, n.rotulo = idioma::tr(text);
    pon(n, "");
  };
  if (!dll.empty()) note("Instalado en Steam: LSFG sale como modelo en la generación de cada juego, y su DLL se apunta sola en MAKO.");
  if (soloLsfgVk) note("Lossless Scaling está en su versión «lsfg-vk» de Steam (trae lsfg-vk.dll): el modelo LSFG de MAKO necesita Lossless.dll, la de la versión normal. Con MAKO FG no hace falta.");
  if (capa) note("lsfg-vk (su capa de Linux) está instalada: en los juegos con MAKO se apaga (DISABLE_LSFGVK=1) para que no generen las dos a la vez.");
}

/* what each row of the FG tab does: the same as the box's menu (aplicarFg in vkview.cpp) */
static bool aplicarFg(const std::string &que, int sub, std::string *aviso) {
  /* (v1.18) uninstalling MAKO or removing only its MAKO FG: two clicks within 12 s */
  if (que == "desinstalar" || que == "quitar_fg") {
    long &hasta = que == "desinstalar" ? g_confirmarMako : g_confirmarMakoFg;
    const long ahora = (long)::time(nullptr);
    if (hasta <= ahora) {
      hasta = ahora + 12;
      if (aviso) *aviso = idioma::tr("¿seguro? pica otra vez en los próximos 12 segundos");
      return true;
    }
    hasta = 0;
    std::string err;
    if (!mako::lanzarOrden(que == "desinstalar" ? "uninstall" : "remove", &err)) {
      if (aviso) *aviso = err;
      return true;
    }
    const bool todo = que == "desinstalar";
    if (aviso) *aviso = idioma::tr(todo ? "desinstalando MAKO: se pide tu clave" : "quitando MAKO FG…");
    return true;
  }
  if (que == "fps_video") {   /* (v1.18) the basic monitor of the videos */
    std::string e;
    const auto scv = ajuste::leerServeConf();
    const auto ifv = scv.find("fps_video");
    const bool poner = !(ifv != scv.end() && ifv->second == "si");
    if (!ajuste::fijarEnServeConf("fps_video", poner ? "si" : "no", &e)) {
      if (aviso) *aviso = idioma::trf("no se pudo guardar: {}", {e});
      return true;
    }
    avisarVisor({}, {{"fps_video", poner ? "si" : "no"}});   /* (v1.38) at once */
    if (aviso) *aviso = idioma::tr(poner ? "monitor de FPS en vídeos: encendido" : "monitor de FPS en vídeos: apagado");
    return true;
  }
  /* (v1.18) the videos: the switch and the multiplier (the viewer looks at them every 2 s) */
  if (que == "video_activo") {
    std::string e;
    const bool poner = fgVideoPuesta() == 0;
    if (!fgmenu::editVideoPower(false, poner, 0, &e)) {
      if (aviso) *aviso = idioma::trf("no se pudo guardar: {}", {e});
      return true;
    }
    if (aviso) *aviso = poner ? idioma::trf("generación en vídeos: x{}", {std::to_string(fgVideoMultiplicador())})
                              : std::string(idioma::tr("generación en vídeos apagada"));
    return true;
  }
  if (que == "video" && sub == 0) return aplicarFg("video_activo", 0, aviso);   /* (2.7.5) the row's power button */
  if (que == "video") {   /* (2.7.5) xN from the row's second button, and it turns generation on */
    std::string e;
    if (sub + 1 > fgVideoMasAlto()) {
      if (aviso) *aviso = idioma::tr("MAKO llega a x4: x5 y x6 son de Weft");
      return true;
    }
    const int multiplier = std::max(2, sub + 1);
    if (!fgmenu::editVideoPower(false, true, multiplier, &e)) {
      if (aviso) *aviso = idioma::trf("no se pudo guardar: {}", {e});
      return true;
    }
    if (aviso) *aviso = idioma::trf("generación en vídeos: x{}", {std::to_string(multiplier)});
    return true;
  }
  const JuegoFg j = juegoFg();
  return aplicarPerfilMako(j.exe, que, sub, aviso);
}

/* (3.0.6) the reason a change to `exe`'s MAKO profile cannot be made: it would turn on what breaks another option of the game
   (option_conflicts.h). The game of the Integraciones page when it is that executable's, else the executable's own pairs */
static std::string makoConflict(const std::string &exe, const std::string &que, int sub, const mako::Perfil &before) {
  const bool on = before.existe && before.puesta;
  optconflict::Opt o = optconflict::kCount;
  if (!on && (que == "puesta" || que == "multiplicador")) o = optconflict::kMakoFg;
  else if (on && que == "modelo" && sub == 0 && before.modelo != "lossless-scaling") o = optconflict::kLsfg;
  if (o == optconflict::kCount) return std::string();
  const integ::Estado e = integ::cargar();
  optconflict::State s;
  if (!g_integJuego.empty() && optconflict::exeOfGame(e, g_integJuego) == exe) s = optconflict::gameState(e, g_integJuego);
  else optconflict::addFrameGeneration(s, exe);
  s.set(o, false);
  /* (3.2.18) what SpatialHub turns off and puts back by itself for MAKO's generation (the game's HDR) no longer refuses it; and in
     a game it can never run in, the reason is that one */
  if (const fgnext::Verdict v = fgnext::whenForGame(launchdecision::Generator::MakoFg, fgnext::bitsOf(exe), mako::capa32()); v.when == fgnext::When::Never)
    return idioma::tr(fgnext::reason(v.why));
  for (int k = 0; k < optconflict::kCount; k++)
    if (!fgnext::keysOf((optconflict::Opt)k).empty()) s.set((optconflict::Opt)k, false);
  optconflict::resolve(s);
  return conflictWhy(s, o);
}

static bool aplicarPerfilMako(const std::string &exe, const std::string &que, int sub, std::string *aviso) {
  if (exe.empty() || !mako::instalado()) return false;
  static const int kFlujo[4] = {50, 75, 85, 100};
  std::map<std::string, std::string> c;
  const mako::Perfil before = mako::leer(exe);
  if (const std::string why = makoConflict(exe, que, sub, before); !why.empty()) {
    if (aviso) *aviso = why;
    return false;
  }
  bool on = que == "puesta" ? !(before.existe && before.puesta) : true;   /* (v1.86) a switch: the other way round */
  if (que == "puesta") c["frame_generation_enabled"] = on ? "true" : "false";
  else if (que == "modelo") {
    if (sub == 0 ? mako::dllLossless().empty() : !mako::generadorInstalado()) {
      if (aviso) *aviso = idioma::tr(sub == 0 ? "Lossless Scaling no está en Steam: elige MAKO FG." : "hace falta MAKO FG, que no está instalado");
      return true;
    }
    c["frame_generation_model"] = sub == 0 ? "'lossless-scaling'" : "'mako-fg'";
    if (sub == 0) mako::asegurarDll();   /* (v1.18) its DLL, noted in MAKO's [global] */
  } else if (que == "multiplicador" && sub == 0) {   /* (2.7.5) the power button: off or on again, the multiplier kept */
    on = !(before.existe && before.puesta);
    c["frame_generation_enabled"] = on ? "true" : "false";
  } else if (que == "multiplicador") {   /* (2.7.5) xN, from the row's second button: on at that one */
    if (sub > 3) {
      if (aviso) *aviso = idioma::tr("MAKO llega a x4: x5 y x6 son de Weft");
      return true;
    }
    c["frame_generation_enabled"] = "true";
    c["multiplier"] = std::to_string(std::max(2, std::min(4, sub + 1)));
    if (before.adaptativa) c["adaptive_max_multiplier"] = c["multiplier"];
  }
  else if (que == "flujo") {
    char b[16];
    std::snprintf(b, sizeof b, "%.2f", kFlujo[std::max(0, std::min(3, sub))] / 100.0);
    c["flow_scale"] = b;
  } else if (que == "rendimiento") c["performance_mode"] = before.rendimiento ? "false" : "true";
  else if (que == "presentacion") c["mailbox_presentation_compatibility"] = sub == 1 ? "true" : "false";
  else return false;
  /* a new profile carries the rest too, as seen in the tab */
  const mako::Perfil p = mako::leer(exe);
  if (!p.existe) {
    char b[16];
    std::snprintf(b, sizeof b, "%.2f", p.flujo);
    c.emplace("frame_generation_enabled", "false");
    c.emplace("multiplier", std::to_string(p.multiplicador));
    c.emplace("flow_scale", b);
    c.emplace("performance_mode", p.rendimiento ? "true" : "false");
    c.emplace("frame_generation_model", mako::generadorInstalado() || mako::dllLossless().empty() ? "'mako-fg'" : "'lossless-scaling'");
  }
  std::string err;
  if (!mako::fijar(exe, c, &err)) {
    if (aviso) *aviso = idioma::trf("MAKO no lo aceptó: {}", {err});
    return true;
  }
  if (que == "puesta" || que == "multiplicador") fgmem::store(exe, on);   /* (v1.49) this game remembers it */
  if (aviso) *aviso = que == "modelo" || que == "presentacion" ? idioma::tr("guardado; vale al volver a abrir el juego") : idioma::trf("guardado en el perfil de MAKO de {}", {exe});
  /* (3.2.18) turned on or off: what it cannot work with in this game goes off, or back to what it was (fg_next_launch_state.h) */
  if (que == "puesta" || que == "multiplicador" || que == "modelo")
    if (const std::string more = fgnext::said(fgnext::settle(appidOfExe(exe), fgnext::chosenFor(exe)), idioma::tr); aviso && !more.empty()) *aviso += ". " + more;
  return true;
}

/* ---- (v1.18) the ReShade effects tab (efectos.h) ----------------------------------------------------- Rodolfo: «the
   shaders must have a toggle pill, each of them a scrollbar and their respective setting sliders, do the settings in your
   own way» and «beside games, call it effects». Tab 5, seen next to Juegos, opens the effects of all the games; each
   cover's effects icon (Juegos), those of that game. The page: the switch for all, and each effect with its foldable
   header, its lozenge and its sliders (those of its .fx, with the default values of Rodolfo's favourites); below, adding
   one from the folder. What is touched is written at once and the viewer picks it up in half a second */
namespace {
std::string g_efectosDe;               /* the effects the tab shows: empty or "*" = those of all the games, or an appid */
std::string efectosDeQuien() { return g_efectosDe == "*" ? std::string() : g_efectosDe; }   /* (v1.18) empty: those of all the games */
bool g_efectosDesdeJuegos = false;     /* it was opened from a cover: Volver leads to Juegos */
/* (v1.18) the tab in two pages (Rodolfo: «separa las opciones de shader de otros efectos»): 0 = the ReShade shaders (the
   list, adding and the public sources) · 1 = the other effects, which are not shaders (ShaderBeam). Before, ShaderBeam went
   between «Añadir un efecto» and the sources, and could not be found */
int g_efectosPagina = 0;   /* (2.7.0) both inside the shader effects' tab: g_efectosTab, above, says which of the two kinds is in sight */
bool g_debugOnlyInColumn = false;     /* (v1.69) see debugOnlyInColumn() in preferencias.h */
bool g_hazALaVista = false;            /* (v1.25) see hazALaVista() in preferencias.h: filasEfectos notes it */
/* (v1.18) the effect just removed from the list with its cross: a line stays in its place for a while. (2.7.5) It no longer
   deletes anything with a second click of the same cross: Rodolfo lost his LUT-RA.fx that way («me desapareció mi LUT-RA… no
   tiene sentido»; it was in the bin since 3 Dec). Now that line undoes the removal, and sending the file to the effects' bin
   is a separate, labelled button that asks twice (`borrarArmado`, not before 0.8 s), with the bin listed below to get it back */
struct EfxQuitado {
  std::string app, nombre, ruta;
  efectos::Efecto efecto;   /* as it was in the list, with its values: «Deshacer» puts it back */
  size_t puesto = 0;
  double cuando = 0.0;
  double borrarArmado = 0.0;   /* when «Borrar el archivo» was clicked once (0: not armed) */
} g_efxQuitado;
double relojEfx() {
  struct timespec ts{};
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (double)ts.tv_sec + 1e-9 * (double)ts.tv_nsec;
}
bool hayQuitado(const std::string &app) {
  return !g_efxQuitado.nombre.empty() && g_efxQuitado.app == app && relojEfx() - g_efxQuitado.cuando < 60.0;
}
std::string g_juegoDelPanel;           /* the game the panel was opened over (a button to its effects) */
static integ::ForgeRoute forgeRouteForGame(const std::string &app) {
  static std::string previous;
  static double until = -1.0;
  static integ::ForgeRoute route;
  const std::string &key = app.empty() ? g_juegoDelPanel : app;
  const double now = monotonicSeconds();
  if (key != previous || now >= until) {
    previous = key;
    until = now + 0.4;
    route = integ::forgeRoute(integ::efectivo(integ::cargar(), key));
  }
  return route;
}
static bool forgeBlockedForGame(const std::string &app) { return !forgeRouteForGame(app).allowed; }
bool g_sobreVideo = false;             /* (v1.18) the panel is over a video: tab 2 is the upscaling one */
std::string g_perfilBorrar;            /* (v1.18) the effects profile with the delete cross armed, and until when */
long g_perfilBorrarHasta = 0;
std::string g_fuenteQuitar;            /* (v1.18) the public source with the remove cross armed, and until when */
long g_fuenteQuitarHasta = 0;
bool g_fuentesSolas = false;           /* (v1.18) the real panel looks at the sources by itself (the HUD test does not: without network) */

std::string numeroEfecto(float v, const efectos::Control &c) {
  if (c.tipo == efectos::Control::Entero || c.tipo == efectos::Control::Lista) return std::to_string((long)std::lround(v));
  int dec = 3;
  if (c.paso > 0.0f) {
    dec = 0;
    for (float p = c.paso; p < 0.999f && dec < 4; p *= 10.0f) dec++;
  }
  char b[48];
  std::snprintf(b, sizeof b, "%.*f", dec, (double)v);
  std::string s = b;
  if (s.find('.') != std::string::npos) {
    while (!s.empty() && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
  }
  if (s == "-0") s = "0";
  return s;
}
/* a control's default value: Rodolfo's favourites' if they say so, otherwise the .fx's */
float fabricaDe(const std::string &efecto, const efectos::Control &c, int comp) {
  static const efectos::Ajustes fab = efectos::deFabrica();
  if (g_efectosDe != efectos::kVideos && g_efectosDe != efectos::kDesktop) {
    static const auto games = efectos::gameDefaults();
    for (const auto &e : games.lista)
      if (e.nombre == efecto) return efectos::valorDe(e, c, comp);
  }
  for (const efectos::Efecto &e : fab.lista)
    if (e.nombre == efecto) return efectos::valorDe(e, c, comp);
  return c.defecto[std::clamp(comp, 0, 3)];
}
std::string nombreDeJuego(const std::vector<Juego> &juegos, const std::string &app) {
  if (app == efectos::kVideos) return idioma::tr("Vídeos");   /* (v1.18) the videos' effects, apart */
  if (app == efectos::kDesktop) return idioma::tr("Escritorio");   /* (2.7.5) and the Full 3D desktop's */
  for (const Juego &j : juegos)
    if (j.id == app) return j.nombre;
  return app;
}
}  // namespace

/* (v1.18) ShaderBeam (haz.h). Rodolfo, pointing to https://github.com/mausimus/ShaderBeam: «create this one too». It goes
   in the Efectos tab, with the effects' scope (all the games or one), but it is not a ReShade effect: it runs in the weave
   on each panel refresh. Its lozenge and, when on, its settings (those of ShaderBeam needed here) */
static std::string numeroHaz(float v, int decimales) {
  char t[32];
  std::snprintf(t, sizeof t, "%.*f", decimales, (double)v);
  return t;
}
static std::vector<std::string> nombresBarrido() {
  return {idioma::tr("Ninguno (todo a la vez)"), idioma::tr("De arriba abajo"), idioma::tr("De abajo arriba"),
          idioma::tr("De izquierda a derecha"), idioma::tr("De derecha a izquierda")};
}
static BeamDisplay g_beamDisplay;
static double adaptivePanelHz() { return g_beamDisplay.hz; }
static double g_scanHz = 0, g_bfiHz = -1;
static void updateBeamDisplay(const Hud::State &st) {
  static BeamDisplayWatch watch;
  const std::string output = conectorDePantalla(st.pantalla);
  g_beamDisplay = watch.poll(output);
  g_scanHz = 0;
  g_bfiHz = -1;
  struct stat state {};
  if (::stat(ajuste::rutaEstado().c_str(), &state) != 0 || std::time(nullptr) - state.st_mtime > 3) return;
  const auto settings = ajuste::leerEstado();
  const auto out = settings.find("viewer_output");
  if (out == settings.end() || out->second != output) return;
  if (const auto policy = settings.find("beam_desktop_vrr"); policy != settings.end() &&
      beamRefreshPolicy(policy->second) == BeamRefreshPolicy::Variable)
    g_beamDisplay.refresh = BeamRefreshPolicy::Variable;
  if (const auto scan = settings.find("shaderbeam_hz"); scan != settings.end() &&
      settings.count("shaderbeam_mode") && settings.at("shaderbeam_mode") == "auto")
    g_scanHz = std::atof(scan->second.c_str());
  if (const auto scan = settings.find("shaderbeam_hz"); scan != settings.end() &&
      settings.count("shaderbeam_bfi_auto") && settings.at("shaderbeam_bfi_auto") == "1")
    g_bfiHz = std::atof(scan->second.c_str());
  if (const auto mode = settings.find("hz_panel"); mode != settings.end()) {
    const double hz = std::atof(mode->second.c_str());
    if (hz >= 30.0 && hz <= 1000.0) g_beamDisplay.hz = hz;
  }
}
static std::string bfiAutoDicho() {
  if (g_bfiHz > 0.0) return idioma::trf("BFI · {} Hz", {numeroHaz((float)g_bfiHz, 2)});
  if (g_bfiHz == 0.0) return idioma::tr("En espera · sin cuadros negros");
  return idioma::tr("Se activa con una salida estable.");
}
static std::string hazAutoDicho() {
  if (g_scanHz > 0.0) return idioma::trf("CRT · {} Hz", {numeroHaz((float)g_scanHz, 2)});
  return idioma::tr("Sigue el refresco activo del monitor.");
}
bool hazALaVista() { return g_hazALaVista; }
bool debugOnlyInColumn() { return g_debugOnlyInColumn; }
std::string hazAutoFirma(const Hud::State &st) {
  if (g_efectosPagina != 1) return {};
  updateBeamDisplay(st);
  if (g_beamDisplay.variable()) return "vrr";
  const std::string app = g_efectosDe == "*" ? std::string() : g_efectosDe;
  const haz::Ajustes beam = efectos::cargar(app).haz.forOutput(false);
  return beam.puesto ? (beam.automaticBfi() ? bfiAutoDicho() : beam.followsOutput() ? hazAutoDicho() : "on") : "off";
}
/* (3.0.6) ShaderBeam painting one CRT frame over several refreshes, which keeps FIFO (vkview.cpp beamHoldsFifo) */
static bool beamRepeats(const haz::Ajustes &h) {
  if (!h.puesto || h.automaticTiming()) return false;
  if (g_beamDisplay.hz <= 0.0) return true;   /* the monitor's refresh not known: as if it repeated */
  return haz::refrescosDe(h.modo, g_beamDisplay.hz, h.hz) > 1.05f;
}
/* (3.0.6) why this page's ShaderBeam cannot repeat refreshes: its game's Weft presents in Mailbox (option_conflicts.h). As the
   viewer over that game: the beam of the page's app, Weft's line of the app's executable. Everybody's page names no game */
static std::string beamRepeatWhy() {
  const std::string app = g_efectosDe == "*" ? std::string() : g_efectosDe;
  if (app.empty()) return std::string();
  optconflict::State s;
  optconflict::addFrameGeneration(s, optconflict::exeOfGame(integ::cargar(), app));
  return conflictWhy(s, optconflict::kBeamMultiRefresh);
}
template <class Pon> static void filasHaz(const haz::Ajustes &h, bool debugRow, Pon &&pon, const std::string &repeatWhy = std::string()) {
  Hud::ItemPanel s;
  s.tipo = Hud::ItemPanel::Seccion, s.rotulo = idioma::tr("SHADERBEAM · NITIDEZ EN MOVIMIENTO"), s.talCual = true;
  pon(s, "");
  Hud::ItemPanel intro;
  intro.tipo = Hud::ItemPanel::Info;
  intro.rotulo = idioma::tr("Menos estela en escenas rápidas");
  intro.nota = idioma::tr("Simula el barrido de un CRT para ver mejor los detalles en movimiento. Funciona mejor si sobran refrescos entre cuadros.");
  pon(intro, "");
  Hud::ItemPanel p;
  p.tipo = Hud::ItemPanel::Interruptor, p.rotulo = "ShaderBeam", p.valor = h.puesto, p.pildora = true;
  p.apagado = g_beamDisplay.variable();
  p.nota = idioma::tr(g_beamDisplay.variable() ? "Apagado mientras Adaptive Sync esté habilitado en el escritorio."
                   : "Mucha menos estela al moverse, a cambio de brillo. Parpadea: cuidado si eres fotosensible");
  p.ayuda = idioma::tr("Blur Busters CRT Beam Simulator (Mark Rejhon y Timothy Lottes), como en ShaderBeam (mausimus). Va bien con cine y con juegos o vídeos de cuadros fijos; si ya salen casi tantos cuadros como refrescos tiene el monitor, no hace falta.");
  if (!repeatWhy.empty() && !h.puesto && !p.apagado) {   /* (3.0.6) turned on as it is kept, it would repeat refreshes */
    haz::Ajustes on = h;
    on.puesto = true;
    if (beamRepeats(on)) p.apagado = true, p.nota = repeatWhy;
  }
  pon(p, "haz:puesto");
  if (h.followsOutput()) {
    Hud::ItemPanel hint;
    hint.tipo = Hud::ItemPanel::Nota;
    hint.rotulo = idioma::tr("Automático ajusta el barrido a los FPS. Si falta margen, muestra el cuadro completo.");
    pon(hint, "");
  }
  if (!h.puesto) return;
  Hud::ItemPanel m;
  m.tipo = Hud::ItemPanel::Opciones, m.rotulo = idioma::tr("Modo");
  m.opciones = {idioma::tr("Haz del CRT"), idioma::tr("BFI simple")};
  m.elegido = h.modo == haz::BfiSimple ? 1 : 0;
  m.ayuda = idioma::tr("BFI simple: un refresco con imagen y los demás en negro. Más oscuro y parpadea más; el haz del CRT reparte la luz.");
  const bool bfiHeld = !repeatWhy.empty() && !h.bfiAuto && h.modo != haz::BfiSimple;
  if (bfiHeld) m.estadosOpc = {0, 2}, m.ayudas = {std::string(), repeatWhy};
  pon(m, "haz:modo");
  if (bfiHeld) {
    Hud::ItemPanel n;
    n.tipo = Hud::ItemPanel::Nota, n.rotulo = repeatWhy;
    pon(n, "");
  }
  if (h.modo == haz::Crt) {
    Hud::ItemPanel au;
    au.tipo = Hud::ItemPanel::Interruptor, au.rotulo = idioma::tr("Automático"), au.valor = h.automatico;
    if (h.automatico) au.nota = hazAutoDicho();
    au.ayuda = idioma::tr("Adapta el barrido a los cuadros que se muestran. Si hay pocos refrescos libres, da prioridad a la fluidez.");
    if (!repeatWhy.empty() && h.automatico) {   /* (3.0.6) by hand it would repeat refreshes: held, saying why */
      haz::Ajustes manual = h;
      manual.automatico = false;
      if (beamRepeats(manual)) au.apagado = true, au.nota = repeatWhy;
    }
    pon(au, "haz:auto");
  } else if (h.modo == haz::BfiSimple) {
    Hud::ItemPanel au;
    au.tipo = Hud::ItemPanel::Interruptor, au.rotulo = idioma::tr("Automático"), au.valor = h.bfiAuto;
    if (h.bfiAuto) au.nota = g_beamDisplay.hz > 0 && g_beamDisplay.hz < 140.0
        ? idioma::tr("En espera · requiere al menos 140 Hz fijos") : bfiAutoDicho();
    au.ayuda = idioma::tr("Alterna una imagen y un cuadro negro con refresco fijo de 140 Hz o más. Si se pierden refrescos, continúa sin negro hasta que la salida se estabilice.");
    if (!repeatWhy.empty() && h.bfiAuto) au.apagado = true, au.nota = repeatWhy;
    pon(au, "haz:bfi_auto");
  }
  Hud::ItemPanel z;
  z.tipo = Hud::ItemPanel::Deslizador, z.rotulo = idioma::tr("Hz del CRT");
  /* (v1.25) up to the monitor's Hz; and in the BFI how many it really runs at is said (an integer divisor of the
     monitor's) */
  const double hzPanel = g_beamDisplay.hz;
  const float tope = haz::hzTope(hzPanel);
  z.frac = std::clamp((h.hz - haz::kHzMin) / (tope - haz::kHzMin), 0.0f, 1.0f);
  z.fracDefecto = (60.0f - haz::kHzMin) / (tope - haz::kHzMin);
  const double effective = haz::manualCrt(hzPanel, h.hz);
  z.valorTexto = numeroHaz(h.hz, 0) + " Hz";
  if (h.modo == haz::Crt && effective != h.hz)
    z.valorTexto = numeroHaz((float)haz::hzReales(hzPanel, haz::refrescosPorCrt(hzPanel, effective)), 2) + " Hz";
  if (h.modo == haz::BfiSimple && hzPanel > 0.0) {
    const float n = haz::refrescosDe(haz::BfiSimple, hzPanel, h.hz);
    z.valorTexto = numeroHaz((float)haz::hzReales(hzPanel, n), 1) + " Hz";
  }
  z.ayuda = idioma::tr("Los cuadros por segundo del juego o del vídeo: iguálalos. Llega hasta los Hz del monitor; con 2 o más refrescos por cuadro (a 165 Hz, 82 o menos) es cuando más estela quita. El BFI simple va siempre a un divisor entero de los Hz del monitor.");
  if (h.modo == haz::BfiSimple) z.rotulo = idioma::tr("Hz del BFI");
  if (!h.automaticTiming()) pon(z, "haz:hz");
  /* (v1.18) the debug view (haz.h; Rodolfo: «crea un modo de vista de depuracion de shaderbeam en su seccion, que
     haga mas claro si funciona o no, en todos los modos») */
  Hud::ItemPanel dv;
  dv.tipo = Hud::ItemPanel::Interruptor, dv.rotulo = idioma::tr("Vista de depuración"), dv.valor = h.depura;
  dv.nota = idioma::tr("A un lado de la raya sin ShaderBeam y al otro con él, barras en movimiento y un cuadro que dice si funciona");
  dv.ayuda = idioma::tr("Sigue las barras con la vista: a la izquierda de la raya (sin ShaderBeam) se ven corridas y a la derecha finas. La raya se arrastra. Abajo, las cuentas del haz, los refrescos que se pierden y si está funcionando con este monitor. Vale en 3D, en ShaderHub, con juegos y con vídeos; se queda puesta hasta que la quites.");
  if (debugRow) pon(dv, "haz:depura");
  if (h.modo == haz::BfiSimple) return;
  Hud::ItemPanel g;
  g.tipo = Hud::ItemPanel::Deslizador, g.rotulo = idioma::tr("Brillo contra estela");
  g.frac = (h.ganancia - haz::kGananciaMin) / (haz::kGananciaMax - haz::kGananciaMin);
  g.fracDefecto = (0.5f - haz::kGananciaMin) / (haz::kGananciaMax - haz::kGananciaMin);
  g.valorTexto = numeroHaz(h.ganancia, 2);
  g.ayuda = idioma::tr("1 es el brillo de siempre, pero los colores claros no pierden estela; 0,5 es la mitad de brillo y menos estela en todos.");
  pon(g, "haz:ganancia");
  Hud::ItemPanel a;
  a.tipo = Hud::ItemPanel::Deslizador, a.rotulo = idioma::tr("Gamma del panel");
  a.frac = (h.gamma - haz::kGammaMin) / (haz::kGammaMax - haz::kGammaMin);
  a.fracDefecto = (2.2f - haz::kGammaMin) / (haz::kGammaMax - haz::kGammaMin);
  a.valorTexto = numeroHaz(h.gamma, 2);
  a.ayuda = idioma::tr("En SDR, ajusta la gamma si aparecen franjas. La salida HDR10 usa 2.20 antes de convertir a PQ.");
  pon(a, "haz:gamma");
  Hud::ItemPanel b;
  b.tipo = Hud::ItemPanel::Desplegable, b.rotulo = idioma::tr("Barrido");
  const std::vector<std::string> dirs = nombresBarrido();
  b.elegido = std::clamp(h.barrido, 0, 4);
  b.valorTexto = idioma::trf("Barrido: {}", {dirs[(size_t)b.elegido]});   /* the drop-down carries no separate label */
  b.ayuda = idioma::tr("Por donde pasa el haz. Ninguno quita las franjas, pero se ve peor.");
  std::string idl = "lista:haz-barrido";
  for (size_t o = 0; o < dirs.size(); o++) {
    b.opciones.push_back(dirs[o]), b.ayudas.push_back(""), b.estadosOpc.push_back(0);
    idl += '\x1f' + std::string("haz:barrido:") + std::to_string(o);
  }
  pon(b, idl);
}

static bool aplicarHaz(const std::string &que, int sub, float frac, std::string *aviso) {
  const std::string app = g_efectosDe == "*" ? std::string() : g_efectosDe;
  if (g_beamDisplay.variable()) return false;
  efectos::Ajustes a = efectos::cargar(app);
  haz::Ajustes &h = a.haz;
  h = h.forOutput(false);
  std::string dicho;
  const float f = std::clamp(frac, 0.0f, 1.0f);
  if (que == "puesto") {
    h.puesto = !h.puesto;
    h.enabledChoice = true;
    dicho = idioma::tr(h.puesto ? "ShaderBeam encendido" : "ShaderBeam apagado");
  } else if (que == "bfi_auto" && h.modo == haz::BfiSimple) {
    h.bfiAuto = !h.bfiAuto;
    h.timingChoice = true;
    dicho = idioma::tr(h.bfiAuto ? "BFI automático" : "BFI manual");
  } else if (que == "auto") {
    h.automatico = !h.automatico;
    h.timingChoice = true;
    dicho = idioma::tr(h.automatico ? "ShaderBeam: automático" : "ShaderBeam: a mano");
  } else if (que == "depura") {
    h.depura = !h.depura;
    dicho = idioma::tr(h.depura ? "ShaderBeam: vista de depuración puesta (mira el juego o el vídeo)" : "ShaderBeam: vista de depuración quitada");
  } else if (que == "modo") {
    if (sub < 0 || sub > 1) return false;
    h.modo = sub == 1 ? haz::BfiSimple : haz::Crt;
    h.timingChoice = true;
    dicho = idioma::tr(sub == 1 ? "ShaderBeam: BFI simple" : "ShaderBeam: haz del CRT");
  } else if (que == "hz") {
    h.hz = std::round(haz::kHzMin + f * (haz::hzTope(g_beamDisplay.hz) - haz::kHzMin));   /* (v1.25) up to the monitor's */
    dicho = std::string(idioma::tr(h.modo == haz::BfiSimple ? "Hz del BFI" : "Hz del CRT")) + " " + numeroHaz(h.hz, 0);
  } else if (que == "ganancia") {
    h.ganancia = std::round((haz::kGananciaMin + f * (haz::kGananciaMax - haz::kGananciaMin)) * 100.0f) / 100.0f;
    dicho = std::string(idioma::tr("Brillo contra estela")) + " " + numeroHaz(h.ganancia, 2);
  } else if (que == "gamma") {
    h.gamma = std::round((haz::kGammaMin + f * (haz::kGammaMax - haz::kGammaMin)) * 100.0f) / 100.0f;
    dicho = std::string(idioma::tr("Gamma del panel")) + " " + numeroHaz(h.gamma, 2);
  } else if (que.rfind("barrido:", 0) == 0) {
    const int o = std::atoi(que.substr(8).c_str());
    if (o < 0 || o > 4) return false;
    h.barrido = o;
    dicho = idioma::trf("Barrido: {}", {nombresBarrido()[(size_t)o]});
  } else {
    return false;
  }
  /* (3.0.6) a change that makes ShaderBeam repeat refreshes while this game's Weft presents in Mailbox: refused, with why */
  if (beamRepeats(h) && !beamRepeats(efectos::cargar(app).haz.forOutput(false))) {
    if (const std::string why = beamRepeatWhy(); !why.empty()) {
      if (aviso) *aviso = why;
      return false;
    }
  }
  std::string err;
  if (!efectos::guardar(app, a, &err)) {
    if (aviso) *aviso = idioma::trf("no se pudo guardar: {}", {err});
    return false;
  }
  if (aviso) *aviso = dicho;
  return true;
}

/* ---- (2.6.22) Efectos → RENDERIZADO NEURONAL ---- Rodolfo: «que tenga su seccion de neural rendering en efectos, igual con
   side by side», «que se asegure de que tambien tenga los modos de neural forge, before dlss y mas». Neural Forge's own
   settings, changed through its command line (neural_forge_ctl.h): where the model acts (its four placements), its
   network, strength, style, resolution, passes, masks and sharpening.
   For all the games, or a game's own. The model row says whether the user's own extraction is there (neural_model.h), and
   the last row what using it means.
   (2.7.1) One compare only: the effects preview's line (neuralPreviewLine). The rows that placed a permanent compare of
   their own (a wipe or side by side, and its divider and swap) are gone, for Neural Forge and for ours: «COMPARAR» keeps the
   switch that links the line to the model, and says where Neural Forge cannot paint it.
   (2.7.0) Its own tab of Efectos, apart from the shaders'. Rodolfo: «me mezclaste todo en el panel de efectos y es
   demasiado», «no son lo mismo los efectos de shader que los efectos neurales». In groups (who renders and where, the look,
   the cost, the masks, comparing, the profiles, the model); in the hub's page the first three on the left and the rest on
   the right, in the column over a game one under the other, where a row of many options is a drop-down (`narrow`): beside
   its label it did not fit. SpatialHub's own renderer is always among the places to run: in grey while its plugin is not
   installed, with how to install it under the row. «En el visor» stays in grey: it needs our own network and a module of
   the viewer, and what it would cost is in its help */
static std::string neuralFraction2(float f) { return nfctl::decimal(std::round(f * 2.0f * 20.0f) / 20.0f); }   /* 0..2 in steps of 0.05 */
static std::string neuralFraction1(float f) { return nfctl::decimal(std::round(f * 20.0f) / 20.0f); }          /* 0..1 */
/* (2.7.5) -1..1 in steps of 0.05, its centre being 0, with the sign said for the rest («+0.35», «-0.20») */
static float neuralSigned(float f) { return std::round((std::max(0.0f, std::min(1.0f, f)) * 2.0f - 1.0f) * 20.0f) / 20.0f + 0.0f; }   /* + 0: never -0 */
static std::string neuralFractionSigned(float f) {
  const float v = neuralSigned(f);
  if (std::fabs(v) < 0.025f) return "0";
  char b[16];
  std::snprintf(b, sizeof b, "%+.2f", (double)v);
  return b;
}
/* (2.7.0) `neural_compare_line` in serve.conf: the preview's line divides the model too (the header of neural_plugin_ctl.h and
   of neural_forge_ctl.h). On unless it says no */
static bool neuralLineChosen() {
  const auto conf = ajuste::leerServeConf();
  const auto it = conf.find("neural_compare_line");
  return it == conf.end() || it->second != "no";
}
/* (2.7.1) WHAT IS LOADED IN THE GAME UNDER THE PANEL. Where the model runs is decided when the game is opened (neural_in_game.h):
   a choice made now for a game that opened without that place is saved, and counts at its next opening. Asked of the game's own
   process: the one that writes the depth, when it is the game under the panel. SPATIALHUB_NEURAL_GAME_PROC names a folder with
   `environ` and `log` in place of that process (the tests). Looked at once a second */
static neuralingame::Loaded neuralLoadedInGame() {
  static neuralingame::Loaded kept;
  static std::string keptFor = "\x01";
  static double at = -10.0;
  const double now = monotonicSeconds();
  double every = 1.0;
  if (const char *asked = std::getenv("ODYSSEYVK_NEURAL_FORGE_POLL")) every = std::atof(asked);   /* the tests look at once, as for Neural Forge's status */
  if (keptFor == g_juegoDelPanel && now - at < every && now >= at) return kept;
  keptFor = g_juegoDelPanel, at = now, kept = neuralingame::Loaded();
  if (g_juegoDelPanel.empty() || g_sobreVideo) return kept;
  std::string environment, log;
  bool logRead = false;
  const auto head = [](const std::string &path, std::string *into) {   /* the log's start: what it says about the plugin comes first */
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    char buffer[16384];
    f.read(buffer, sizeof buffer);
    into->assign(buffer, (size_t)f.gcount());
    return true;
  };
  if (const char *stand = std::getenv("SPATIALHUB_NEURAL_GAME_PROC"); stand && stand[0]) {
    readSmallFile(std::string(stand) + "/environ", environment);
    logRead = head(std::string(stand) + "/log", &log);
  } else {
    const long pid = depthmem::layerPid();
    if (pid <= 0 || depthmem::keyOf(pid) != g_juegoDelPanel) return kept;   /* not the game under the panel: nothing is known of it */
    readSmallFile("/proc/" + std::to_string(pid) + "/environ", environment);
    logRead = head(neuralingame::layerLogPath(pid), &log);
  }
  kept = neuralingame::loadedFrom(environment, log, logRead);
  return kept;
}
/* a page speaks for the game under the panel: its own page, or everybody's when that game has no section of its own for ours */
static bool neuralPageSpeaksForGame(const std::string &page) {
  if (g_juegoDelPanel.empty() || g_sobreVideo) return false;
  return page.empty() ? !neuralown::read(g_juegoDelPanel).own : page == g_juegoDelPanel;
}
/* (2.7.3) SPATIALHUB'S PLUGIN IN THE GAME UNDER THE PANEL: what it says of itself (its status file, neural_switch.h), what the game
   was opened with, and which of the two renderers acts now. Looked at once a second (at once with ODYSSEYVK_NEURAL_FORGE_POLL=0, as
   Neural Forge's status is, for the tests), and not at all while a hand-over runs: then it is what it was, and the page says «Cambiando…» */
static std::atomic<int> g_neuralSwitchGeneration{0};   /* a hand-over ended: what was kept is old */
struct NeuralGameNow {
  bool found = false;                 /* the plugin of the game under the panel is writing its status */
  neuralswitch::Plugin plugin;
  neuralingame::Loaded loaded;
  neuralswitch::Who acting = neuralswitch::Who::Nobody;
  bool both() const { return found && loaded.known && loaded.both; }   /* it can be handed over from one to the other while the game runs */
};
static NeuralGameNow neuralGameNow() {
  static NeuralGameNow kept;
  static std::string keptFor = "\x01";
  static double at = -10.0;
  static int generation = -1;
  if (g_neuralSwitchBusy.load(std::memory_order_acquire)) return kept;
  const double now = monotonicSeconds();
  double every = 1.0;
  if (const char *asked = std::getenv("ODYSSEYVK_NEURAL_FORGE_POLL")) every = std::atof(asked);
  if (keptFor == g_juegoDelPanel && generation == g_neuralSwitchGeneration.load() && now - at < every && now >= at) return kept;
  keptFor = g_juegoDelPanel, at = now, generation = g_neuralSwitchGeneration.load(), kept = NeuralGameNow();
  if (g_juegoDelPanel.empty() || g_sobreVideo) return kept;
  kept.plugin = neuralswitch::pluginOf(g_juegoDelPanel);
  kept.found = kept.plugin.found;
  if (!kept.found) return kept;
  kept.loaded = neuralLoadedInGame();
  /* the switch file only exists for a game that has both: in one opened with ours alone, ours is what acts, and Neural Forge's channel is
     the one an earlier game left. Where the environment cannot be read, the status files say */
  /* (2.7.5) ours is in every game now, armed with its model off until it is chosen: it acts only when its status says it is on */
  kept.acting = kept.loaded.known && !kept.loaded.both ? (kept.loaded.ours && kept.plugin.enabled ? neuralswitch::Who::Ours : neuralswitch::Who::Nobody)
                                                        : neuralswitch::acting(kept.plugin, 2.0);
  return kept;
}
static std::string neuralSignature() {
  const NeuralGameNow n = neuralGameNow();
  std::string f = std::string("|o") + (n.found ? "1" : "0") + (n.loaded.both ? "b" : "") + std::to_string((int)n.acting) + (g_neuralSwitchBusy.load() ? "w" : "");
  if (n.found) {
    char b[160];
    std::snprintf(b, sizeof b, ",%d,%s,%s,%s,%.1f,%.1f,%.1f,%.1f,%.1f,", n.plugin.holding ? 1 : 0, n.plugin.placementNow.c_str(), n.plugin.network.c_str(),
                  n.plugin.networkSize.c_str(), n.plugin.networkMs, n.plugin.holdMs, n.plugin.passMs[0], n.plugin.passMs[1], n.plugin.passMs[2]);
    f += b + n.plugin.placementReason + "," + n.plugin.reason;
  }
  return f;
}
enum class NeuralNeeds {
  Nothing,   /* it counts at once, or there is nothing to say about it */
  Reopen     /* it is saved, and the game under the panel takes it when it is opened again */
};
/* THE ONE PLACE that says what a choice of where the model runs needs: `page` is the game whose page is shown (empty: all games),
   `ours` the place it chooses. The game under the panel is loaded with that place or it is not. (2.7.3) A game that has both loaded
   switches live, and there is nothing to wait for: neuralChoiceNeeds answers Nothing there. Only a page that speaks for the game under
   the panel (its own, or everybody's when the game has no section of its own for ours) can need anything, and only when what the
   game has loaded is known */
static NeuralNeeds neuralChoiceNeeds(const std::string &page, bool ours) {
  if (!neuralPageSpeaksForGame(page)) return NeuralNeeds::Nothing;
  const neuralingame::Loaded loaded = neuralLoadedInGame();
  if (!loaded.known || loaded.both) return NeuralNeeds::Nothing;
  return (ours ? loaded.ours : loaded.forge) ? NeuralNeeds::Nothing : NeuralNeeds::Reopen;
}
/* a change of Neural Forge's own settings, made on the page of `game` (empty: all games): there is no Neural Forge in the game
   under the panel to take it live, because that game was opened without it. Saved all the same, for its next opening */
static bool neuralForgeNotInRunningGame(const std::string &game) {
  return neuralChoiceNeeds(game.empty() ? g_juegoDelPanel : game, false) == NeuralNeeds::Reopen;
}

/* (2.7.3) a time on the card with one decimal and the language's own decimal sign */
static std::string neuralMs(double ms) {
  char b[32];
  std::snprintf(b, sizeof b, "%.1f", ms);
  std::string t = b;
  for (char &c : t)
    if (c == '.') c = idioma::decimal();
  return t;
}
/* «9,9 ms» and «≈ 9,9 ms» in the language's own words (Chinese says 毫秒, Russian мс): the sign «≈» is in the translation table so that the
   interface's letter atlas has it */
static std::string neuralMsText(double ms) { return idioma::trf("{} ms", {neuralMs(ms)}); }
static std::string neuralMsApprox(double ms) { return idioma::trf("≈ {} ms", {neuralMs(ms)}); }
/* the network's work goes with the area it works on, which is the square of the scale: what a pass measured at `now` would take at `then` */
static double neuralScaledMs(double ms, double now, double then) { return now > 0.0 ? ms * (then / now) * (then / now) : 0.0; }
/* `neural_live_switch` in serve.conf: both renderers are loaded in a game, and only one acts (neural_switch.h). On unless it says no */
static bool neuralLiveSwitchChosen() {
  const auto conf = ajuste::leerServeConf();
  const auto it = conf.find("neural_live_switch");
  return it == conf.end() || it->second != "no";
}

/* ---- (2.7.5) THE VIEWER'S OWN PASS (neural_viewer_host.h): «En el visor» ----
   Rodolfo: «correrlo donde sea con el visor, aprovechando inyectarlo, en juegos o escritorio». The plugin's viewer module runs the
   network on the finished frame, in the viewer: on the desktop (Full 3D), on a video and on any game it shows. His two rules:
   the desktop and videos have their OWN settings and profiles, never a game's (the sections [desktop], [video], [viewer] and
   [viewer:<game>] of the plugin's file, pages of their own here, profile owners of their own), and never two neural passes on
   one picture: the viewer's stands aside while a renderer inside the game acts, and «Ahora» says so.
   What a page of Efectos edits: the videos' page [video], the desktop's [desktop], everybody's [viewer], a game's [viewer:<id>] */
static bool neuralViewerInstalled() {
  static bool kept = false;
  static double at = -10.0;
  const double now = monotonicSeconds();
  double every = 1.0;
  if (const char *asked = std::getenv("ODYSSEYVK_NEURAL_FORGE_POLL")) every = std::atof(asked);   /* the tests look at once */
  if (now - at >= every || now < at) at = now, kept = !neuralviewer::installedModule().empty();
  return kept;
}
static neuralviewer::Status neuralViewerNow() {
  static neuralviewer::Status kept;
  static double at = -10.0;
  const double now = monotonicSeconds();
  double every = 1.0;
  if (const char *asked = std::getenv("ODYSSEYVK_NEURAL_FORGE_POLL")) every = std::atof(asked);   /* the tests look at once */
  if (now - at >= every || now < at) at = now, kept = neuralviewer::statusNow();
  return kept;
}
/* (2.7.7) whether the installed viewer module runs several passes (plugin 0.3.1): looked at once a second, as the module itself */
static bool neuralViewerPasses() {
  static bool kept = false;
  static double at = -10.0;
  const double now = monotonicSeconds();
  double every = 1.0;
  if (const char *asked = std::getenv("ODYSSEYVK_NEURAL_FORGE_POLL")) every = std::atof(asked);
  if (now - at >= every || now < at) at = now, kept = neuralviewer::modulePasses();
  return kept;
}
/* (2.7.23) whether the installed plugin says where each pass runs (0.4.7): looked at once a second */
static bool neuralViewerPassAreas() {
  static bool kept = false;
  static double at = -10.0;
  const double now = monotonicSeconds();
  double every = 1.0;
  if (const char *asked = std::getenv("ODYSSEYVK_NEURAL_FORGE_POLL")) every = std::atof(asked);
  if (now - at >= every || now < at) at = now, kept = neuralviewer::modulePassAreas();
  return kept;
}
static bool neuralViewerHasContrast() {
  static bool kept = false;
  static double at = -10.0;
  const double now = monotonicSeconds();
  double every = 1.0;
  if (const char *asked = std::getenv("ODYSSEYVK_NEURAL_FORGE_POLL")) every = std::atof(asked);
  if (now - at >= every || now < at) at = now, kept = neuralviewer::supportsContrast(neuralviewer::installedModuleVersion());
  return kept;
}
static std::string neuralViewerSignature() {
  if (!neuralViewerInstalled()) return "|v0";
  const neuralviewer::Status n = neuralViewerNow();
  char b[200];
  std::snprintf(b, sizeof b, "|v1%d%d,%s,%s,%s,%s,%.1f,%.1f,%s", n.found ? 1 : 0, n.capable ? 1 : 0, n.content.c_str(), n.aside.c_str(), n.network.c_str(),
                n.networkSize.c_str(), n.networkMs, n.passMs, n.history.c_str());
  return b;
}
/* (2.7.5) the screen chosen at the top of the panel, for the viewer's pass: empty on the 3D monitor, its key on any other (the CRT,
   a second monitor), with its name for the notices. pantallasAlPanel sets them */
std::string g_neuralScreen, g_neuralScreenName, g_neural3dName;
int g_neuralScreenW = 0, g_neuralScreenH = 0;
/* (2.7.9) «Detalle donde miras»: the screen the panel is on (its EDID key, always), its size by its EDID in centimetres, and
   whether it is the 3D monitor (whose camera follows the head) */
std::string g_foveaScreen;
double g_foveaScreenCm[2] = {0.0, 0.0};
bool g_foveaScreen3D = false;
/* this screen's settings, with its size filled in from its EDID when the user never set one */
/* `scope`: the page's (neural_fovea.h: "" every game, "app:<id>" one game, "sec:<section>" a page of the viewer) */
static double foveaAspect() {
  return g_neuralScreenH > 0 ? double(g_neuralScreenW) / g_neuralScreenH : 0.0;
}
static neuralfovea::Settings foveaSettings(const std::string &scope = std::string()) {
  neuralfovea::Settings f = neuralfovea::readScope(scope, g_foveaScreen, foveaAspect());
  if (f.panelCm[0] <= 0.0f && g_foveaScreenCm[0] > 0.0) f.panelCm[0] = (float)g_foveaScreenCm[0], f.panelCm[1] = (float)g_foveaScreenCm[1];
  return f;
}
/* a camera can follow the head here: the 3D monitor's own, or a webcam the user allowed */
static bool foveaCamera(const neuralfovea::Settings &f) { return g_foveaScreen3D || f.webcam; }
static void foveaPanelCm(double cm[2], const neuralfovea::Settings &f) {
  if (f.panelCm[0] > 0.0f) cm[0] = f.panelCm[0], cm[1] = f.panelCm[1];
  else neuralfovea::panelGuess(g_neuralScreenH > 0 ? (double)g_neuralScreenW / g_neuralScreenH : 16.0 / 9.0, cm);
}
static std::string neuralViewerSection(const std::string &app) {
  if (app == efectos::kVideos) return neuralviewer::sectionOf(neuralviewer::Video, {}, g_neuralScreen);
  if (app == efectos::kDesktop) return neuralviewer::sectionOf(neuralviewer::Desktop);   /* Full 3D: the 3D monitor's alone */
  return neuralviewer::sectionOf(neuralviewer::Game, app, g_neuralScreen);
}
static int neuralViewerContentOf(const std::string &sectionWithScreen) {
  const std::string section = neuralviewer::baseOf(sectionWithScreen);
  return section == neuralviewer::kSections[neuralviewer::Desktop] ? neuralviewer::Desktop
         : section == neuralviewer::kSections[neuralviewer::Video] ? neuralviewer::Video : neuralviewer::Game;
}
/* whose profiles a section's page keeps: the desktop's, the videos', every game's through the viewer, or a game's own (the same
   on every screen) */
static std::string neuralViewerOwner(const std::string &sectionWithScreen) {
  const std::string section = neuralviewer::baseOf(sectionWithScreen);
  if (section.rfind("viewer:", 0) == 0) return neuralprofiles::ownerOf(section.substr(7));
  return neuralViewerContentOf(section) == neuralviewer::Game ? std::string(neuralprofiles::kEveryone) : section;
}
/* the viewer's pass is where the model runs for this page of games (empty: everybody's) */
static bool neuralViewerChosen(const std::string &app) { return neuralViewerInstalled() && neuralviewer::read(neuralViewerSection(app)).enabled; }
/* why «En el visor» cannot be chosen now, in the words of its tag; empty when it can */
static std::string neuralViewerCannot() {
  if (!neuralViewerInstalled()) return idioma::tr("sin el módulo");
  const neuralviewer::Status n = neuralViewerNow();
  return n.found && !n.capable ? std::string(idioma::tr("la tarjeta no puede")) : std::string();
}

/* ---- (2.7.5) THE NETWORK'S MODELS (neural_models.h) ----
   The «Modelo» row of a page lists «Oficial» and every model of the user's; «MODELOS» (folded: nothing runs until it is opened) lists what is
   installed with its size, and imports from the downloads folder, downloads from the curated list what holds no NVIDIA weights and
   deletes. The plugin's `neural-models` does the work, one job at a time, in a process of its own. */
/* (2.7.7) how each curated entry's last download ended, by its id: empty when it went well, else why not (shown in its row) */
static std::map<std::string, std::string> g_modelOutcome;
struct NeuralModelChoice {
  std::string name;
  bool usable = true;
  std::string refusal;
};
/* «official», then the user's models by name: what the program listed last, and the folders on disk (a model imported a moment ago
   is a folder before the list is read again). `current`: the one a page has chosen, shown even when it is not there */
static std::vector<NeuralModelChoice> neuralModelChoices(const std::string &current) {
  std::vector<NeuralModelChoice> out;
  const auto installed = neuralmodel::installed();
  out.push_back({"official", installed.official, installed.official ? "" : "not installed"});
  std::vector<NeuralModelChoice> mine;
  const auto add = [&](const std::string &name, bool usable, const std::string &refusal) {
    if (name.empty() || name == "official" || name == "auto") return;
    for (const NeuralModelChoice &c : mine)
      if (c.name == name) return;
    mine.push_back({name, usable, refusal});
  };
  for (const neuralmodels::Model &m : neuralmodels::state().models) {
    if (m.name == "official") out.front() = {m.name, m.installed && m.usable, m.refusal};
    else if (m.installed) add(m.name, m.usable, m.refusal);
  }
  for (const std::string &n : neuralmodels::folderNames()) {
    const bool ready = n != "neural-re-detailer" || installed.detailer;
    add(n, ready, ready ? "" : "not installed");
  }
  add(current, false, "not installed");
  std::sort(mine.begin(), mine.end(), [](const NeuralModelChoice &a, const NeuralModelChoice &b) { return a.name < b.name; });
  out.insert(out.end(), mine.begin(), mine.end());
  return out;
}
static int neuralModelIndex(const std::vector<NeuralModelChoice> &all, const std::string &name) {
  for (size_t i = 0; i < all.size(); i++)
    if (all[i].name == (name.empty() ? std::string(neuralown::kDefaultModel) : name)) return (int)i;
  return -1;
}
// The compact header and the expanded model list share a single choice.
static Hud::ItemPanel modelTabs(const std::string &current) {
  Hud::ItemPanel tabs;
  tabs.tipo = Hud::ItemPanel::Opciones;
  tabs.tabs = true;
  tabs.opciones = {"Neural Re-Detailer", idioma::tr("Oficial (NVIDIA)")};
  tabs.badges.resize(2);
  const auto selected = neuralmodel::effectiveName(current);
  tabs.elegido = selected == "neural-re-detailer" ? 0 : selected == "official" ? 1 : -1;
  const auto models = neuralModelChoices(current);
  for (const char *id : {"neural-re-detailer", "official"}) {
    const int i = neuralModelIndex(models, id);
    const bool ready = i >= 0 && models[i].usable;
    tabs.estadosOpc.push_back(ready ? 0 : 2);
    tabs.ayudas.push_back(ready ? idioma::tr("Cada modelo recuerda sus ajustes.") :
        idioma::tr(tabs.estadosOpc.size()==1 ? "Instala Neural Re-Detailer en Descargas." : "Importa tu DLL de NVIDIA en Descargas."));
  }
  tabs.ayuda = idioma::tr("Cada modelo recuerda sus ajustes.");
  return tabs;
}
/* the choice row of a model: «Oficial» and the user's ones, those the plugin refuses in grey with its reason in their help. `none`:
   a first option «the picture without a model» (the compare row), which shifts the others by one */
static void neuralModelRow(Hud::ItemPanel &row, const std::string &current, const char *none) {
  row.prominentChoice = true;
  const std::vector<NeuralModelChoice> all = neuralModelChoices(current);
  if (none) row.opciones.push_back(none), row.ayudas.push_back(std::string()), row.estadosOpc.push_back(0);
  for (const NeuralModelChoice &c : all) {
    row.opciones.push_back(c.name == "official" ? std::string(idioma::tr("Oficial")) : c.name);
    row.ayudas.push_back(c.usable ? std::string() : c.refusal);
    row.estadosOpc.push_back(c.usable ? 0 : 2);
  }
  if (!none) {
    row.opciones.push_back(std::string(idioma::tr("Automático")) + " · " +
                          (neuralmodel::automaticName() == "official" ? idioma::tr("Oficial") : "Neural Re-Detailer"));
    row.ayudas.emplace_back();
    row.estadosOpc.push_back(0);
    if (current.empty() || current == "auto") { row.elegido = int(all.size()); return; }
  }
  const int at = neuralModelIndex(all, current);
  row.elegido = current.empty() && none ? 0 : at < 0 ? -1 : at + (none ? 1 : 0);
}
/* what a click on the choice row says: the model's name of option `sub` (empty: none, for the compare row); false when it cannot be chosen */
static bool neuralModelOf(int sub, const std::string &current, bool withNone, std::string *name, std::string *why) {
  const std::vector<NeuralModelChoice> all = neuralModelChoices(current);
  if (!withNone && sub == int(all.size())) { *name = "auto"; return true; }
  if (withNone && sub == 0) return name->clear(), true;
  const int at = sub - (withNone ? 1 : 0);
  if (at < 0 || (size_t)at >= all.size()) return false;
  if (!all[(size_t)at].usable) {
    if (why) *why = all[(size_t)at].refusal;
    return false;
  }
  *name = all[(size_t)at].name;
  return true;
}
/* (2.7.11) «Comparar con» (neural_compare.h): «Original» and the installed models but the page's own. (3.0.32) Models only: no looks,
   strengths or presets (Rodolfo: «solo ofrecer modelos en el selector, eso de "Intenso" y otras cosas no»); both sides wear the page's */
struct NeuralCompareChoice {
  std::string label;   /* as the row shows it */
  std::string model;   /* empty for «Original» */
  bool usable = true;
  std::string refusal;
};
/* a model's name as people read it (neural_compare.h, title): «Oficial (DLSS)», a downloaded one by its name in the curated list (the
   plugin's index once read, the names SpatialHub knows before that), and one of the user's own by its folder */
static std::string neuralModelTitle(const std::string &m) {
  std::vector<std::pair<std::string, std::string>> known;
  for (const neuralmodels::Entry &e : neuralmodels::state().index) known.push_back({e.id, e.name});
  for (const auto &e : neuralcompare::kKnownTitles) known.push_back(e);
  return neuralcompare::title(neuralmodel::effectiveName(m), idioma::tr("Oficial (DLSS)"), known);
}
static std::vector<NeuralCompareChoice> neuralCompareChoices(const std::string &pageModel) {
  std::vector<NeuralCompareChoice> out(1);
  out[0].label = idioma::tr("Original");
  for (const NeuralModelChoice &c : neuralModelChoices(std::string()))
    if (c.name != neuralmodel::effectiveName(pageModel)) {
      NeuralCompareChoice m;
      m.label = neuralModelTitle(c.name), m.model = c.name, m.usable = c.usable, m.refusal = c.refusal;
      out.push_back(std::move(m));
    }
  return out;
}
static int neuralCompareIndex(const std::vector<NeuralCompareChoice> &all, const std::string &pageModel, const std::string &model) {
  if (!neuralcompare::comparing(neuralmodel::effectiveName(pageModel), model)) return 0;   /* none, or 2.7.11's look over the page's own model: «Original» */
  for (size_t i = 1; i < all.size(); i++)
    if (all[i].model == model) return (int)i;
  return -1;
}
/* what a click on «Comparar con» chooses, into the page's compare model; false when it cannot be chosen (`why` says it) */
static bool neuralCompareOf(int sub, const std::vector<NeuralCompareChoice> &all, std::string *model, std::string *why) {
  if (sub < 0 || (size_t)sub >= all.size()) return false;
  const NeuralCompareChoice &c = all[(size_t)sub];
  if (!c.usable) return *why = c.refusal, false;
  *model = c.model;
  return true;
}
/* the line's two signs by name, left and right (neural_compare.h): only each model's name, the same effects on both sides; both empty
   when nothing is compared */
static void neuralCompareSigns(const std::string &model, const std::string &compareModel, bool swap, std::string *left, std::string *right) {
  const bool chosen = neuralcompare::comparing(neuralmodel::effectiveName(model), compareModel);
  neuralcompare::sides(neuralModelTitle(model), chosen ? neuralModelTitle(compareModel) : std::string(idioma::tr("Original")), chosen, swap, left, right);
}
/* the two rows: shown while the line divides the model (`lineOn`: in a game, the line's own switch; the viewer's line always does)
   and more than one model is installed. `id` is the rows' id without its end («efx:nf:own_compare» or «efx:nf:nv_compare»),
   `tail` the page's */
template <class Pon, class Fit>
static void neuralCompareRows(Pon &&pon, Fit &&fit, bool lineOn, const std::string &pageModel, const std::string &model, bool swap, const std::string &id,
                              const std::string &tail, bool own, const std::string &modelsBlocked = std::string()) {
  if (!lineOn || neuralModelChoices(std::string()).size() < 2) return;
  const std::vector<NeuralCompareChoice> all = neuralCompareChoices(pageModel);
  Hud::ItemPanel cw;
  cw.tipo = Hud::ItemPanel::Opciones, cw.rotulo = idioma::tr("Comparar con");
  std::vector<std::string> tags;
  for (const NeuralCompareChoice &c : all) cw.opciones.push_back(c.label), tags.push_back(c.usable ? std::string() : c.refusal);
  cw.elegido = neuralCompareIndex(all, pageModel, model);
  fit(cw, true, tags);
  for (size_t i = 0; i < all.size() && i < cw.estadosOpc.size(); i++) cw.estadosOpc[i] = all[i].usable ? 0 : 2;
  /* (3.0.6) another model on the line's other side, in grey while something it breaks is chosen (option_conflicts.h): the others stay */
  bool modelsGrey = false;
  if (!modelsBlocked.empty()) {
    bool &any = modelsGrey;
    for (size_t i = 0; i < all.size() && i < cw.estadosOpc.size(); i++)
      if (!all[i].model.empty() && (int)i != cw.elegido) cw.estadosOpc[i] = 2, any = true;
  }
  cw.ayuda = idioma::tr("Qué modelo se ve al otro lado de la raya, con los mismos efectos y ajustes de esta página; «Original» es la imagen sin modelo. Cada uno corre solo en su lado, así que dos cuestan poco más que uno.");
  cw.propio = own;
  pon(cw, id + "_with" + tail);
  if (modelsGrey) {
    Hud::ItemPanel n;
    n.tipo = Hud::ItemPanel::Nota, n.rotulo = modelsBlocked;
    pon(n, "");
  }
  Hud::ItemPanel sw;
  sw.tipo = Hud::ItemPanel::Interruptor, sw.rotulo = idioma::tr("Cambiar de lado"), sw.valor = swap;
  sw.ayuda = idioma::tr("Cada lado de la raya pasa al de enfrente: el modelo de esta página a la izquierda y el elegido a la derecha.");
  sw.propio = own;
  pon(sw, id + "_swap" + tail);
}
static std::string neuralMegabytes(unsigned long long bytes) {
  char b[32];
  std::snprintf(b, sizeof b, "%.0f", (double)bytes / 1e6);
  return b;
}
/* The selected pass supplies a second list of rows. Its owning game or viewer scope
   and pass count determine whether the editor stays open after a profile change. */
int g_neuralPassPage = 0;
std::string g_neuralPassScope;
bool g_buildingPassEditor = false, g_neuralPassShown = false;

/* its line under «Pases del modelo»: what it is set to, and «Editar» to its page */
template <class Pon> static void filaPaseAparte(Pon &&pon, const std::string &id, int k, const std::string &said) {
  Hud::ItemPanel b;
  b.tipo = Hud::ItemPanel::Boton, b.rowAction = true, b.valor = true;
  b.rotulo = idioma::trf("Pase {}", {std::to_string(k + 1)}), b.nota = said;
  b.valorTexto = idioma::tr("Editar");
  pon(b, id);
}
/* what a later pass's line says: «Igual que el pase 1», or its size · look · strength */
static std::string dichoDePase(const neuralown::Later &l, const neuralown::First &f, const std::vector<std::string> &resolutionNames,
                               const std::vector<std::string> &lookNames) {
  if (!neuralown::laterOwn(l)) return idioma::tr("Igual que el pase 1");
  std::string said = resolutionNames[(size_t)neuralown::resolutionOf(neuralown::laterScale(l, f))];
  const int look = neuralown::laterLook(l, f);
  said += " · " + (look >= 0 ? lookNames[(size_t)look] : std::string(idioma::tr("Aspecto propio")));
  if (std::fabs(l.intensity - 1.0f) >= 0.005f) said += " · " + neuralFraction2(std::max(0.0f, std::min(1.0f, l.intensity / 2.0f)));
  return said;
}
/* the page's rows. `prefix`: «efx:nf:own_» or «efx:nf:nv_»; `tail`: the page's «:game» or «:section». `mine` marks a row as the game's
   own where the page is a game's. `passMs`/`atScale`: what this pass measured and at which size (0: not measured) */
template <class Pon, class Fit, class Mine>
static void filasPaseAparte(Pon &&pon, Fit &&fit, Mine &&mine, int k, const std::string &prefix, const std::string &tail, const neuralown::Later &l,
                            const neuralown::First &f, double passMs, double atScale, const neuralfovea::Settings *area, const std::string &areaScope,
                            const std::vector<std::string> &resolutionNames, const std::vector<std::string> &lookNames, const std::string &model) {
  const std::string n = std::to_string(k + 1);
  Hud::ItemPanel head;
  head.tipo = Hud::ItemPanel::Seccion, head.rotulo = idioma::trf("RENDERIZADO NEURONAL · PASE {}", {n});
  if (k > 0) head.nota = dichoDePase(l, f, resolutionNames, lookNames);
  pon(head, "");
  Hud::ItemPanel back;
  back.tipo = Hud::ItemPanel::Boton, back.rotulo = idioma::trf("Pase {}", {n});
  if (k > 0) back.nota = idioma::tr("La red otra vez sobre lo que dejó el pase anterior");
  back.valorTexto = idioma::tr("Atrás"), back.valor = true;
  pon(back, prefix + "pass_page0" + tail);
  // The plugin loads one network for all passes. Both selectors share a setting.
  Hud::ItemPanel network;
  pon(modelTabs(model), prefix + "model_tabs" + tail);
  network.rotulo = idioma::tr("Modelo de todos los pases");
  neuralModelRow(network, model, nullptr);
  fit(network, true);
  network.ayuda = idioma::tr("El modelo cambia en todos los pases. Cada pase conserva sus ajustes.");
  pon(network, prefix + "shared_model" + tail);
  if (area) {   /* where it runs: the area is the page's, the same for every pass */
    filaCobertura(pon, fit, *area, k, areaScope);
    Hud::ItemPanel same;
    same.tipo = Hud::ItemPanel::Nota, same.nested = true;
    same.rotulo = idioma::tr("El área es la de «Detalle donde miras», la misma para todos los pases.");
    pon(same, "");
  }
  if (k > 0) {
    const bool own = neuralown::laterOwn(l);
    Hud::ItemPanel fo;
    fo.tipo = Hud::ItemPanel::Opciones, fo.rotulo = idioma::tr("Ajustes");
    fo.opciones = {idioma::tr("Igual que el pase 1"), idioma::tr("Propios")};
    fo.ayudas = {idioma::tr("Corre con la resolución, el aspecto, el estilo y la fuerza del pase 1, y cambia con ellos."),
                 idioma::tr("Su propia resolución, aspecto, estilo y fuerza. Empieza como el pase 1: nada cambia hasta que muevas algo.")};
    fo.elegido = own ? 1 : 0;
    fo.ayuda = fo.ayudas[(size_t)fo.elegido];
    mine(fo);
    pon(fo, prefix + "pass" + n + "_follow" + tail);
    if (!own) {
      Hud::ItemPanel note;
      note.tipo = Hud::ItemPanel::Nota;
      note.rotulo = idioma::tr("Elige «Propios» para darle su resolución, su aspecto, su estilo y su fuerza.");
      pon(note, "");
      return;
    }
  }
  const auto control = [&](const std::string &name) {
    if (k == 0) return prefix + (name == "scale" ? "resolution" : name) + tail;
    return prefix + "pass" + n + "_" + name + tail;
  };
  Hud::ItemPanel ps;
  ps.tipo = Hud::ItemPanel::Opciones, ps.rotulo = idioma::tr("Resolución"), ps.opciones = resolutionNames;
  ps.ayuda = idioma::tr("A qué parte del fotograma trabaja este pase. Cuesta más cuanto más grande.");
  ps.elegido = neuralown::resolutionOf(neuralown::laterScale(l, f));
  std::vector<std::string> tags(5);
  if (passMs > 0.0 && atScale > 0.0)
    for (int o = 0; o < 5; o++)
      if (o != ps.elegido) tags[(size_t)o] = neuralMsApprox(neuralScaledMs(passMs, atScale, neuralown::kResolutions[o]));
  mine(ps);
  fit(ps, true, tags);
  pon(ps, control("scale"));
  Hud::ItemPanel pl;
  pl.tipo = Hud::ItemPanel::Opciones, pl.rotulo = idioma::tr("Aspecto"), pl.opciones = lookNames;
  pl.ayuda = idioma::tr("Fija juntas la intensidad, el tono local y la estructura local de este pase. Referencia son los valores de NVIDIA.");
  pl.elegido = neuralown::laterLook(l, f);   /* none marked once its tone or its structure was moved on its own */
  mine(pl);
  fit(pl, true);
  pon(pl, control("preset"));
  Hud::ItemPanel sty;
  sty.tipo = Hud::ItemPanel::Opciones, sty.rotulo = idioma::tr("Estilo");
  sty.opciones = {idioma::tr("Predeterminado"), idioma::tr("Natural"), idioma::tr("Cinematográfico")};
  sty.elegido = std::max(0, std::min(2, neuralown::laterStyle(l, f)));
  mine(sty);
  fit(sty);
  pon(sty, control("style"));
  const auto slider = [&](const char *label, const char *name, float v, float byDefault, const char *help) {
    Hud::ItemPanel d;
    d.tipo = Hud::ItemPanel::Deslizador, d.rotulo = label;
    d.frac = std::max(0.0f, std::min(1.0f, v / 2.0f)), d.textoFraccion = neuralFraction2, d.valorTexto = neuralFraction2(d.frac);
    d.fracDefecto = byDefault / 2.0f, d.ayuda = help;
    mine(d);
    pon(d, control(name));
  };
  if (k == 0) slider(idioma::tr("Intensidad"), "intensity", f.intensity, 1.0f, idioma::tr("Cuánto del cambio del modelo llega a la imagen. Por encima de 1 lo exagera."));
  else slider(idioma::tr("Fuerza"), "intensity", l.intensity, 1.0f, idioma::tr("Cuánto del cambio de este pase llega a la imagen, sobre lo que fija su aspecto. Por encima de 1 lo exagera."));
  const int look = neuralown::laterLook(l, f) >= 0 ? neuralown::laterLook(l, f) : std::max(0, std::min(4, l.preset >= 0 ? l.preset : f.preset));
  slider(idioma::tr("Tono local"), "local_tone", neuralown::laterTone(l, f), neuralown::kPresets[look].tone,
         idioma::tr("Cuánto cambia este pase la luz y el contraste de cada zona."));
  slider(idioma::tr("Estructura local"), "local_structure", neuralown::laterStructure(l, f), neuralown::kPresets[look].structure,
         idioma::tr("Cuánto detalle y relieve añade este pase."));
  Hud::ItemPanel rest;
  rest.tipo = Hud::ItemPanel::Nota;
  rest.rotulo = idioma::tr("El tono y color, el historial y el área son los de la página: valen para todos los pases.");
  pon(rest, "");
}

/* a row of a later pass's page: `what` is its name after «passN_». 1: changed · 0: refused (out of range, or a slider not let go) ·
   -1: not one of its rows. Any value of its own moved while it followed the first makes it a pass of its own first (a copy of the
   first), so that the rest of its values stay what they were on the screen */
static int editarPaseAparte(neuralown::Later &l, const neuralown::First &f, const std::string &what, int sub, float frac, bool soltado) {
  const auto ownFirst = [&] {
    if (!neuralown::laterOwn(l)) l = neuralown::laterOwnFrom(f);
  };
  const auto twoSteps = [&] { return std::round(std::max(0.0f, std::min(1.0f, frac)) * 2.0f * 20.0f) / 20.0f; };
  if (what == "follow") {
    if (sub < 0 || sub > 1) return 0;
    if (sub == 0) l = neuralown::Later{};
    else ownFirst();
  } else if (what == "scale") {
    if (sub < 0 || sub > 4) return 0;
    ownFirst();
    l.scale = neuralown::kResolutions[sub];
  } else if (what == "preset") {
    if (sub < 0 || sub > 4) return 0;
    ownFirst();
    l.preset = sub, l.tone = l.structure = -1.0f;   /* its four values together, as the page's own «Fuerza» */
  } else if (what == "style") {
    if (sub < 0 || sub > 2) return 0;
    ownFirst();
    l.style = sub;
  } else if (what == "intensity" || what == "local_tone" || what == "local_structure") {
    if (!soltado) return 0;
    ownFirst();
    (what == "intensity" ? l.intensity : what == "local_tone" ? l.tone : l.structure) = twoSteps();
  } else {
    return -1;
  }
  return 1;
}
/* where a pass runs while «Detalle donde miras» is on: on the area or on the whole picture. Kept with the area, per monitor
   and per game (neural_fovea.h); only shown where the area is on */
static const char *coberturaDe(const neuralfovea::Settings &f, int k) { return f.passArea[k] ? idioma::tr("Por área") : idioma::tr("Completo"); }
template <class Pon, class Fit> static void filaCobertura(Pon &&pon, Fit &&fit, const neuralfovea::Settings &f, int k, const std::string &scope) {
  Hud::ItemPanel c;
  c.tipo = Hud::ItemPanel::Opciones, c.rotulo = idioma::tr("Cubre"), c.nested = true;
  c.opciones = {idioma::tr("Por área"), idioma::tr("Completo")};
  c.ayudas = {idioma::tr(k == 0 ? "Este pase trabaja en el área de «Detalle donde miras»: completo donde miras y más ligero hacia los lados."
                                : "Este pase trabaja completo en el área y se desvanece poco a poco hasta el borde de la pantalla: no deja un borde que se vea."),
              idioma::tr("Este pase trabaja en toda la imagen, a su resolución. Cuesta lo mismo que sin «Detalle donde miras».")};
  c.elegido = f.passArea[k] ? 0 : 1;
  c.ayuda = c.ayudas[(size_t)c.elegido];
  fit(c);
  pon(c, "efx:nf:fov_cover" + std::to_string(k + 1) + ":" + scope);
}

/* (2.7.9) «DETALLE DONDE MIRAS»: the plugin's foveation, one choice for every game and for the viewer (neural_fovea.h). Rodolfo:
   «que sea sencilla de entender»: the switch, what the area follows, its size with what each one saves and the way back to the
   recommended one; the rest under «Avanzado», right there. `on`, `ms`, `share`: what the game's or the viewer's pass measures now
   (`on` empty: nothing runs) */
/* (3.0.6) `facesBlocked`: why «Caras con detalle» cannot be turned on now (option_conflicts.h); empty: it can */
/* (3.1.2) `part`: kFoveaAll, its switch alone (kFoveaSwitch: the neural pages keep it in sight) or the rest without it (kFoveaDetails,
   under «Más», only while it is on) */
/* (3.2) a row of options as a drop-down that says what is chosen, as a neural page's `fit` makes it (always) */
static Hud::ItemPanel passFeedbackSlider(float value) {
  Hud::ItemPanel it;
  it.tipo = Hud::ItemPanel::Deslizador;
  it.rotulo = idioma::tr("Mezcla entre pases");
  it.ayuda = idioma::tr("Porcentaje del resultado de cada pase que recibe el siguiente. El resto procede de la entrada de ese mismo pase.");
  it.frac = value;
  it.fracDefecto = 1.0f;
  it.textoFraccion = [](float x) { return std::to_string(int(std::lround(x * 100))) + " %"; };
  it.valorTexto = it.textoFraccion(value);
  return it;
}

static void asDropDown(Hud::ItemPanel &it) {
  it.tipo = Hud::ItemPanel::Desplegable;
  const bool chosen = it.elegido >= 0 && (size_t)it.elegido < it.opciones.size();
  it.valorTexto = it.rotulo + ": " + (chosen ? it.opciones[(size_t)it.elegido] : std::string("…"));
  if (chosen && (size_t)it.elegido < it.ayudas.size()) it.ayuda = it.ayudas[(size_t)it.elegido];
  it.ayudas.assign(it.opciones.size(), std::string());
  it.estadosOpc.resize(it.opciones.size(), 0);
}
enum { kFoveaAll = 0, kFoveaSwitch = 1, kFoveaDetails = 2 };
static std::string neuralContrastBlocked(const neuralviewer::Settings &s, const neuralfovea::Settings &f) {
  if (!neuralViewerHasContrast()) return idioma::tr("Requiere SpatialHub Neural 0.5.21 o posterior.");
  if (!s.enabled) return idioma::tr("Activa el renderizado neuronal en el visor.");
  if (!f.on || f.follow != neuralfovea::Depth) return idioma::tr("Activa «Detalle donde miras» en el modo de profundidad.");
  if (s.passes != 1 || !f.passArea[0] || s.farMask > 0.0f)
    return idioma::tr("Requiere un pase por área y «Fondo intacto» en cero.");
  return {};
}

template <class Pon> static void filasFoveado(Pon &&pon, const std::string &scope, const std::string &on, double ms, double share,
                                              int part = kFoveaAll) {
  const neuralfovea::Settings f = foveaSettings(scope);
  const bool camera = foveaCamera(f);
  double cm[2];
  foveaPanelCm(cm, f);
  const int saving = neuralfovea::savingPercent(f.size, f.scale, f.contour, cm, f.faces);
  const int follow = neuralfovea::followOf(f, camera);
  const bool depth = follow == neuralfovea::Depth;
  const bool viewerDepth = depth && scope.rfind("sec:", 0) == 0;
  const char *depthLabel = idioma::tr("Profundidad y caras");
  const char *depthHelp = scope.rfind("sec:", 0) == 0
      ? idioma::tr("El visor conserva el detalle cercano y reduce las muestras del fondo. Requiere profundidad, un pase por área y «Fondo intacto» en cero.")
      : idioma::tr("El visor usa profundidad y caras. En la capa del juego se conservan el centro y las caras.");
  const bool showSaving = follow == neuralfovea::Head && f.passArea[0];
  const std::string note = showSaving ? idioma::trf(saving < 0 ? "Pase 1 · {} % más de píxeles (estimado)" : "Pase 1 · {} % menos de píxeles (estimado)", {std::to_string(std::abs(saving))}) : depth ? depthLabel : "";
  const std::string help = depth ? std::string(depthHelp) : idioma::tr("Conserva el detalle dentro del área y reduce el trabajo de la red hacia los lados.");
  if (part == kFoveaSwitch) {
    Hud::ItemPanel sw;
    sw.tipo = Hud::ItemPanel::Interruptor, sw.rotulo = idioma::tr("Detalle donde miras"), sw.valor = f.on;
    sw.ayuda = help;
    if (f.on) sw.nota = note;
    pon(sw, "efx:nf:fov_on:" + scope);
    return;
  }
  if (part == kFoveaDetails && !f.on) return;
  /* (3.2) under «Más» its rows go nested under their own fold, named for what it holds. Rodolfo: «hay un dropdown también llamado
     "Detalle donde miras", no sirve». It was a second top-level section with the switch's own name (and its «ahorra N %»), so it
     read as a second switch; inside, «Sigue» and «Ahorro» stayed side by side in the column, cut to «Si…» and «A», and «Ver las
     zonas» tinted the picture. Now: «Ajustes del detalle donde miras», only while it is on, its choices as drop-downs, no tint */
  const bool details = part == kFoveaDetails;
  const auto put = [&](Hud::ItemPanel it, const std::string &id) {
    if (details) {
      it.nested = true;
      if (it.tipo == Hud::ItemPanel::Opciones) asDropDown(it);
    }
    pon(it, id);
  };
  Hud::ItemPanel h;
  h.tipo = Hud::ItemPanel::Seccion, h.plegable = true, h.rotulo = idioma::tr("DETALLE DONDE MIRAS");
  if (details) h.rotulo = idioma::tr("Ajustes del detalle donde miras"), h.talCual = true, h.nested = true;
  h.valor = seccionesAbiertas().count("efx-fovea") > 0;
  if (!details) h.nota = f.on ? note : std::string(idioma::tr("Apagado"));
  pon(h, "plegar:efx-fovea");
  if (!h.valor) return;
  if (part != kFoveaDetails) {
    Hud::ItemPanel sw;
    sw.tipo = Hud::ItemPanel::Interruptor, sw.rotulo = idioma::tr("Detalle donde miras"), sw.valor = f.on;
    sw.ayuda = help;
    put(sw, "efx:nf:fov_on:" + scope);
  }
  if (!f.on) return;
  /* what the area follows: the head only where a camera can follow it; without one, never asked for */
  Hud::ItemPanel fo;
  fo.tipo = Hud::ItemPanel::Opciones, fo.rotulo = idioma::tr("Sigue");
  fo.opciones = {depthLabel, idioma::tr("Centro")};
  fo.ayudas = {depthHelp,
               idioma::tr("Siempre en el centro de la pantalla.")};
  if (camera) {
    fo.opciones.push_back(idioma::tr("Tu cabeza"));
    fo.ayudas.push_back(idioma::tr("Sigue tu cabeza con la cámara y vuelve al centro si pierde la cara."));
  }
  fo.elegido = follow;
  fo.ayuda = fo.ayudas[(size_t)fo.elegido];
  put(fo, std::string(camera ? "efx:nf:fov_follow3:" : "efx:nf:fov_follow2:") + scope);
  /* (3.0.22) Rodolfo: «y la webcam». Following the head: which camera does it now, how fast, and when a webcam stands in
     for the monitor's camera because that one does not answer, said so */
  if (camera && follow == neuralfovea::Head) {
    Hud::ItemPanel cm;
    cm.tipo = Hud::ItemPanel::Info, cm.nested = true, cm.rotulo = idioma::tr("Cámara");
    headshare::Source src;
    if (headshare::readSource(src) && src.kind != headshare::Source::None) {
      const std::string name = headCameraName(src.camera);
      std::string speed = idioma::trf("{} poses por segundo", {std::to_string((int)std::lround(src.posesPerSecond))});
      if (src.latencyMs >= 0.0) speed += " · " + idioma::trf("{} ms", {std::to_string((int)std::lround(src.latencyMs))});
      cm.nota = (name.empty() ? std::string(idioma::tr(src.kind == headshare::Source::Monitor ? "La del monitor 3D" : "Una webcam")) : name) + " · " + speed;
      if (src.kind == headshare::Source::WebcamStandIn)
        cm.ayuda = idioma::trf("La cámara del monitor no responde: la webcam «{}» sigue tu cabeza en su lugar.", {name});
    } else {
      cm.nota = idioma::tr("Se abre con un juego en marcha o con una sesión 3D");
    }
    put(cm, "");
    if (src.kind == headshare::Source::WebcamStandIn) {
      Hud::ItemPanel n;
      n.tipo = Hud::ItemPanel::Nota, n.nested = true;
      n.rotulo = idioma::trf("La cámara del monitor no responde: la webcam «{}» sigue tu cabeza en su lugar.", {headCameraName(src.camera)});
      put(n, "");
    }
  }
  /* (2.7.9) three strengths, Rodolfo: «Ligero», «Moderado», «Intenso»: the area large, medium or small around the size
     recommended for this screen, each with what it saves here and, on hovering, what it measured (Raji after DLSS at 4K on
     an RTX 4090, the viewer at 4K on an RTX 5080: plugin 0.4.0, docs/DESIGN.md section 17) */
  if (showSaving) {
    Hud::ItemPanel sz;
    sz.tipo = Hud::ItemPanel::Opciones, sz.rotulo = idioma::tr("Ahorro");
    const char *const strengths[3] = {idioma::tr("Ligero"), idioma::tr("Moderado"), idioma::tr("Intenso")};
    const char *const measured[3] = {
        idioma::tr("Medido a 4K: en el juego, la red de 30,6 a 25,0 ms y de 24 a 27 cuadros por segundo; en el visor, de 8,1 a 6,1 ms."),
        idioma::tr("Medido a 4K: en el juego, la red de 30,6 a 19,5 ms y de 24 a 33 cuadros por segundo; en el visor, de 8,1 a 5,0 ms."),
        idioma::tr("Medido a 4K: en el juego, la red de 30,6 a 15,5 ms y de 24 a 37 cuadros por segundo; en el visor, de 8,1 a 4,1 ms.")};
    for (int i = 0; i < 3; i++) {
      const int size = 2 - i;   /* «Ligero» is the large area, «Intenso» the small one */
      const int reduction = neuralfovea::savingPercent(size, f.scale, f.contour, cm, f.faces);
      sz.opciones.push_back(std::string(strengths[i]) + (reduction < 0 ? " +" : " −") + std::to_string(std::abs(reduction)) + " %");
      sz.ayudas.push_back(measured[i]);
    }
    sz.elegido = 2 - std::max(0, std::min(2, f.size));
    sz.ayuda = sz.ayudas[(size_t)sz.elegido];
    put(sz, "efx:nf:fov_size:" + scope);
  }
  if (!viewerDepth) {
    /* and finer, for this monitor: 50 % to 200 % of the recommended size, with the arrow back to it */
    Hud::ItemPanel sc;
    sc.tipo = Hud::ItemPanel::Deslizador, sc.rotulo = idioma::tr("Tamaño del área");
    sc.frac = (std::max(0.5f, std::min(2.0f, f.scale)) - 0.5f) / 1.5f, sc.fracDefecto = 1.0f / 3.0f;
    /* the number follows this page's own settings: a game's page says what that game saves, not the general one */
    sc.textoFraccion = [](float fr) {
      const float scale = std::round((0.5f + 1.5f * std::clamp(fr, 0.0f, 1.0f)) * 20.0f) / 20.0f;
      return std::to_string((int)std::lround(scale * 100.0f)) + " %";
    };
    sc.valorTexto = sc.textoFraccion(sc.frac);
    sc.ayuda = idioma::tr("El tamaño del área en esta pantalla; 100 % es el recomendado por su tamaño y su forma. Se guarda para este monitor.");
    put(sc, "efx:nf:fov_scale:" + scope);
    if (std::fabs(f.scale - 1.0f) > 0.005f) {
      Hud::ItemPanel rc;
      rc.tipo = Hud::ItemPanel::Boton, rc.rotulo = idioma::tr("Tamaño recomendado"), rc.valorTexto = idioma::tr("Recomendado"), rc.rowAction = true, rc.valor = true;   /* (3.1) clickable */
      rc.ayuda = idioma::tr("Vuelve al tamaño recomendado para esta pantalla.");
      put(rc, "efx:nf:fov_recommended:" + scope);
    }
  }
  if (showSaving && !on.empty() && on != "off") {
    Hud::ItemPanel m;
    m.tipo = Hud::ItemPanel::Info, m.rotulo = idioma::tr("Medido");
    if (on == "on" && share > 0.0 && std::isfinite(share))
      m.nota = idioma::trf("Pase 1 · {} % de píxeles procesados · {}", {std::to_string((int)std::lround(share * 100.0)), neuralMsText(ms)});
    else if (on == "standing-down")
      m.nota = viewerDepth ? idioma::tr("Detalle uniforme en este cuadro") : idioma::tr("El área cubre casi toda la pantalla: la red corre entera");
    else
      m.nota = idioma::tr("Preparando la red para el área");
    put(m, "");
  }
  /* «Avanzado», right there */
  Hud::ItemPanel adv;
  adv.tipo = Hud::ItemPanel::Seccion, adv.talCual = true, adv.nested = true, adv.plegable = true, adv.rotulo = idioma::tr("Avanzado");
  adv.valor = seccionesAbiertas().count("efx-fovea-adv") > 0;
  put(adv, "plegar:efx-fovea-adv");
  if (!adv.valor) return;
  if (!g_foveaScreen3D) {
    Hud::ItemPanel wc;
    wc.tipo = Hud::ItemPanel::Interruptor, wc.nested = true, wc.rotulo = idioma::tr("Usar una webcam"), wc.valor = f.webcam;
    wc.ayuda = idioma::tr("Para que el área siga tu cabeza en una pantalla sin la cámara del monitor 3D. Solo se abre con un juego en marcha y esta opción puesta.");
    put(wc, "efx:nf:fov_webcam:" + scope);
    /* (3.0.22) which one, kept for this monitor: a choice only with more than one, else its name */
    if (f.webcam) {
      const std::vector<Camera::Webcam> cams = Camera::webcams();
      Hud::ItemPanel wn;
      wn.nested = true, wn.rotulo = idioma::tr("Webcam");
      if (cams.size() > 1) {
        wn.tipo = Hud::ItemPanel::Opciones, wn.elegido = 0;
        for (size_t i = 0; i < cams.size(); i++) {
          wn.opciones.push_back(headCameraName(cams[i].name));
          if (cams[i].name == f.webcamName) wn.elegido = (int)i;
        }
        wn.ayuda = idioma::tr("La webcam que sigue tu cabeza en esta pantalla. Se guarda para este monitor.");
        put(wn, "efx:nf:fov_webcam_name:" + scope);
      } else {
        wn.tipo = Hud::ItemPanel::Info;
        wn.nota = cams.empty() ? std::string(idioma::tr("No hay ninguna webcam conectada")) : headCameraName(cams[0].name);
        put(wn, "");
      }
    }
  }
  if (viewerDepth) return;
  Hud::ItemPanel q;
  q.tipo = Hud::ItemPanel::Deslizador, q.nested = true, q.rotulo = idioma::tr("Calidad de los lados");
  q.frac = (f.contour - 0.25f) / 0.65f, q.fracDefecto = (0.5f - 0.25f) / 0.65f;
  q.textoFraccion = [](float fr) { return std::to_string((int)5 * std::lround((0.25f + 0.65f * std::clamp(fr, 0.0f, 1.0f)) * 20.0f)) + " %"; };
  q.valorTexto = q.textoFraccion(q.frac);
  q.ayuda = idioma::tr("Cuánto detalle pone la red entre el área y los bordes: más, menos ahorro.");
  put(q, "efx:nf:fov_contour:" + scope);
}


/* a page of the viewer's pass: `section` of the plugin's settings. `withSwitch`: the page has its own «Encendido» (the desktop's
   and the videos'; on a game's page «Dónde corre» is the switch) */
/* (3.1.2) THE NEURAL PAGES' PROFILES AND THEIR «MÁS». Rodolfo: «que deje hacer presets la sección de neural rendering, y también quita
   los de la comunidad de la parte de abajo, o escóndelos en un dropdown; que todo lo innecesario vaya al dropdown». In sight, at the top:
   a drop-down with the page's profiles (and on a game's page the ones for all games) that puts one back whole, and the field that keeps
   what is set now under a name. Under «Más», folded: renaming and deleting them, the plugin's own looks, and every row that is set once
   or only tells something (the fine sliders, the cost, the passes' own lines, the compare, the models) */
struct NeuralMore {
  std::vector<std::pair<Hud::ItemPanel, std::string>> rows;   /* what was put while `on`, in order */
  /* (3.2) «Diagnóstico», folded at the foot of «Más»: what the page says the network does now, what it costs on the card and the
     preview line's compare. Useful for a bug report, not for setting anything up */
  std::vector<std::pair<Hud::ItemPanel, std::string>> diag, comparison;
  bool on = false;
  bool open = seccionesAbiertas().count("efx-nf-more") > 0;
};
/* the fold, at the foot of the page, and what it keeps when it is open */
template <class Pon, class Side> static void ponMas(NeuralMore &more, Pon &&pon, Side &&side, bool narrow) {
  // A closed colour section must not hide the separate comparison controls.
  if (!more.comparison.empty()) more.comparison.front().first.startsGroup = true;
  for (auto &[row,id] : more.comparison) {
    const bool choice = id.find("_compare_with:") != std::string::npos;
    const bool swap = id.find("_compare_swap:") != std::string::npos;
    side(narrow ? 0 : choice ? 1 : swap ? 2 : 0);
    row.nested = choice || swap;
    pon(row,id);
  }
  side(0);
  if (more.rows.empty() && more.diag.empty()) return;
  Hud::ItemPanel h;
  h.tipo = Hud::ItemPanel::Seccion, h.plegable = true, h.valor = more.open;
  h.rotulo = idioma::tr("Más");
  h.ayuda = idioma::tr("Los ajustes finos, tus perfiles y los del complemento, y el diagnóstico.");
  pon(h, "plegar:efx-nf-more");
  if (!more.open) return;
  for (auto &[row, id] : more.rows) pon(row, id);
  if (more.diag.empty()) return;
  Hud::ItemPanel d;
  d.tipo = Hud::ItemPanel::Seccion, d.talCual = true, d.nested = true, d.plegable = true, d.rotulo = idioma::tr("Diagnóstico");
  d.ayuda = idioma::tr("Lo que hace ahora la red y lo que cuesta en la tarjeta, y la raya de la vista previa: para un informe de errores.");
  d.valor = seccionesAbiertas().count("efx-nf-diag") > 0;
  pon(d, "plegar:efx-nf-diag");
  if (!d.valor) return;
  for (auto &[row, id] : more.diag) {
    row.nested = true;
    pon(row, id);
  }
}
/* (3.2) the one line a page shows when its model cannot be used: not installed, or refused by the plugin. Empty: it can */
static std::string neuralModelBlocked(const std::string &current) {
  const std::vector<NeuralModelChoice> all = neuralModelChoices(current);
  const int at = neuralModelIndex(all, current);
  if (at < 0 || all[(size_t)at].usable) return std::string();
  return all[(size_t)at].refusal == "not installed" ? idioma::tr("Modelo no instalado · elige otro") : idioma::tr("Este modelo no se puede usar · elige otro");
}
/* in sight: the drop-down of the page's profiles and the field to save one. `game`: the page («» every game, a game's id, «@section» a
   page of the viewer's own pass) */
template <class Pon, class Fit> static void filasPerfilesNeural(Pon &&pon, Fit &&fit, const std::string &game) {
  const bool viewer = !game.empty() && game[0] == '@';
  const std::string mine = viewer ? neuralViewerOwner(game.substr(1)) : neuralprofiles::ownerOf(game);
  const std::vector<neuralprofiles::Pick> all = visibleNeuralProfiles(game);
  // The profile picker already labels this group.
  if (!all.empty()) {
    Hud::ItemPanel pk;
    pk.tipo = Hud::ItemPanel::Opciones, pk.rotulo = idioma::tr("Perfil");
    for (const neuralprofiles::Pick &p : all) {
      if (p.owner == neuralprofiles::kBuiltin)
        pk.opciones.push_back(std::string(idioma::tr(p.name.c_str())) + " · " +
                              idioma::tr(neuralprofiles::original(p.name) ? "Incluido con el complemento" : "Descargado"));
      else pk.opciones.push_back(p.owner == mine ? p.name : p.name + " · " + idioma::tr("todos los juegos"));
      pk.ayudas.push_back(std::string());
    }
    pk.elegido = neuralprofiles::shownNow(neuralProfileBackend(game), all, neuralProfileNow(game));
    pk.ayuda = idioma::tr(neuralProfileBackend(game) == std::string(neuralprofiles::kForge)
                              ? "Pone aquí todos sus valores, como Neural Forge los tenía al guardarlo."
                              : "Pone aquí todos sus valores: modelo, aspecto, pases, resolución, historial y «Detalle donde miras».");
    fit(pk, true);
    if (pk.elegido < 0) pk.valorTexto = pk.rotulo + ": " + idioma::tr("sin guardar");
    pon(pk, "efx:nf:perfil_elegir|" + game);
  }
  const std::string field = "integ:perfil_neural:" + game;
  Hud::ItemPanel tx;
  tx.tipo = Hud::ItemPanel::Texto, tx.rotulo = idioma::tr("Guardar perfil"), tx.nota = idioma::tr("Nombre del perfil");
  tx.ayuda = idioma::tr("Escribe un nombre y pulsa Intro: guarda estos ajustes tal como están");
  if (g_edit.id == field) tx.valorTexto = g_edit.texto, tx.cursor = (int)g_edit.cursor, tx.seleccion = g_edit.todo;
  pon(tx, field);
}
/* under «Más»: the page's own profiles, each renamed with its button (the field takes its place while typing) or deleted with its cross
   (twice), and the looks the plugin comes with (`shipped`; one of the user's general ones of the same name hides it) */
template <class Pon> static void filasPerfilesNeuralMas(Pon &&pon, const std::string &game, bool shipped) {
  const bool viewer = !game.empty() && game[0] == '@';
  const std::string mine = viewer ? neuralViewerOwner(game.substr(1)) : neuralprofiles::ownerOf(game);
  const char *backend = neuralProfileBackend(game);
  const std::vector<std::string> names = neuralprofiles::list(backend, mine);
  if (!names.empty()) {
    Hud::ItemPanel sp;
    sp.tipo = Hud::ItemPanel::Seccion, sp.talCual = true, sp.rotulo = idioma::tr("Tus perfiles"), sp.nota = std::to_string(names.size());
    pon(sp, "");
  }
  for (const std::string &n : names) {
    const std::string field = "integ:perfil_neural_ren:" + game + "|" + mine + "|" + n;
    if (g_edit.id == field) {
      Hud::ItemPanel tx;
      tx.tipo = Hud::ItemPanel::Texto, tx.rotulo = idioma::tr("Nombre nuevo"), tx.nota = n;
      tx.ayuda = idioma::tr("Escribe el nombre nuevo y pulsa Intro");
      tx.valorTexto = g_edit.texto, tx.cursor = (int)g_edit.cursor, tx.seleccion = g_edit.todo;
      pon(tx, field);
      continue;
    }
    Hud::ItemPanel b;
    b.tipo = Hud::ItemPanel::Boton, b.rotulo = n;
    b.nota = idioma::tr("El aspa lo borra");
    b.valorTexto = idioma::tr("Renombrar"), b.valor = true, b.borrable = true;
    if (g_perfilBorrar == std::string("neural|") + backend + "|" + mine + "|" + n && (long)std::time(nullptr) < g_perfilBorrarHasta)
      b.valorTexto = idioma::tr("¿Borrar? Pica el aspa otra vez");
    pon(b, "efx:nf:perfil_ren|" + game + "|" + mine + "|" + n);
  }
  if (!shipped) return;
  const std::vector<std::string> general = neuralprofiles::list(backend, neuralprofiles::kEveryone);
  std::vector<neuralprofiles::Builtin> looks;
  for (neuralprofiles::Builtin &b : neuralprofiles::builtins(neuralown::profilesDir()))
    if (std::find(general.begin(), general.end(), b.name) == general.end() && std::find(names.begin(), names.end(), b.name) == names.end())
      looks.push_back(std::move(b));
  if (looks.empty()) return;
  /* (3.2) Rodolfo: «que los perfiles descargados no originales estén ocultos en un dropdown». SpatialHub's own looks in sight; any
     other file in the plugin's folder (downloaded, copied in) under one fold of its own, closed until asked for */
  const auto loadRow = [&](const neuralprofiles::Builtin &one, bool nested) {
    Hud::ItemPanel b;
    b.tipo = Hud::ItemPanel::Boton, b.rotulo = idioma::tr(one.name.c_str()), b.nested = nested;   /* some are in the table; another comes as it is */
    b.nota = idioma::tr(nested ? "Descargado" : "Incluido con el complemento");
    if (viewer) b.ayuda = idioma::tr("Pone su aspecto; la resolución y el historial de esta página se quedan como están.");
    b.valorTexto = idioma::tr("Cargar"), b.valor = true;
    pon(b, "efx:nf:perfil|" + game + "|" + neuralprofiles::kBuiltin + "|" + one.name);
  };
  size_t originals = 0;
  for (const neuralprofiles::Builtin &one : looks) originals += neuralprofiles::original(one.name) ? 1 : 0;
  if (originals > 0) {
    Hud::ItemPanel sp;
    sp.tipo = Hud::ItemPanel::Seccion, sp.talCual = true, sp.rotulo = idioma::tr("Perfiles del complemento"), sp.nota = std::to_string(originals);
    pon(sp, "");
    for (const neuralprofiles::Builtin &one : looks)
      if (neuralprofiles::original(one.name)) loadRow(one, false);
  }
  if (originals == looks.size()) return;
  Hud::ItemPanel dl;
  dl.tipo = Hud::ItemPanel::Seccion, dl.talCual = true, dl.nested = true, dl.plegable = true;
  dl.rotulo = idioma::trf("Perfiles descargados ({})", {std::to_string(looks.size() - originals)});
  dl.valor = seccionesAbiertas().count("efx-nf-downloaded") > 0;
  pon(dl, "plegar:efx-nf-downloaded");
  if (dl.valor)
    for (const neuralprofiles::Builtin &one : looks)
      if (!neuralprofiles::original(one.name)) loadRow(one, true);
}

/* (3.2) the plugin's file without what the panel no longer offers (neuralown::settleFixedLines), when a neural page is opened */
static void settleNeuralFixed() {
  if (neuralown::installedLibrary().empty()) return;
  std::string why;
  if (neuralown::settleFixedLines(&why))
    std::printf("[neural-plugin] history on, the network on every frame and the zones' tint off, as the panel no longer offers them\n"), std::fflush(stdout);
  else if (!why.empty())
    std::printf("[neural-plugin] could not put history and every-frame back: %s\n", why.c_str()), std::fflush(stdout);
}
/* (3.2) a page's one short line about what stops it (empty: nothing) */
template <class Pon> static void reasonRowOf(Pon &&pon, const std::string &why) {
  if (why.empty()) return;
  Hud::ItemPanel n;
  n.tipo = Hud::ItemPanel::Nota, n.rotulo = why;
  pon(n, "");
}
template <class Pon> static void gameNeuralSwitch(Pon &&add, const std::string &app, bool viewer, bool enabled) {
  Hud::ItemPanel item;
  item.tipo = Hud::ItemPanel::Interruptor;
  item.rotulo = idioma::tr("Renderizado neuronal");
  item.valor = enabled;
  add(item, std::string(viewer ? "efx:nf:game_render_viewer:" : "efx:nf:game_render_ours:") + app);
}

static Hud::ItemPanel viewerNeuralSwitch(int content, bool enabled) {
  Hud::ItemPanel sw;
  sw.tipo = Hud::ItemPanel::Interruptor, sw.rotulo = idioma::tr("Renderizado neuronal en el visor"), sw.valor = enabled;
  sw.ayuda = idioma::tr(content == neuralviewer::Desktop
                            ? "La red pasa por el escritorio en Full 3D cada vez que algo cambia en él; quieto, no cuesta nada. Tiene sus propios ajustes, aparte de los juegos y de los vídeos."
                            : "La red pasa por cada fotograma del vídeo antes del 3D; los que genera Weft llevan el retoque consigo. Tiene sus propios ajustes, aparte de los juegos y del escritorio.");
  const std::string cannot = neuralViewerCannot();
  if (!cannot.empty()) sw.nota = cannot;
  return sw;
}

template <class Pon, class Side> static void filasNeuralVisor(const std::string &section, bool narrow, bool withSwitch, Pon &&ponPage, Side &&side, const std::string &gameSwitch = {}) {
  /* (3.1.2) the rows put while `more.on` go under «Más», at the foot (ponMas) */
  NeuralMore more;
  const auto pon = [&](Hud::ItemPanel it, const std::string &id) {
    if (more.on && !g_buildingPassEditor) more.rows.push_back({std::move(it), id});
    else ponPage(it, id);
  };
  settleNeuralFixed();
  const int content = neuralViewerContentOf(section);
  const neuralviewer::Settings s = neuralviewer::read(section);
  const neuralviewer::Status now = neuralViewerNow();
  const std::string tail = ":" + section;
  const auto fit = [&](Hud::ItemPanel &it, bool always = false, std::vector<std::string> tags = {}) {
    if (!narrow && !always) return;
    it.tipo = Hud::ItemPanel::Desplegable;
    const bool chosen = it.elegido >= 0 && (size_t)it.elegido < it.opciones.size();
    it.valorTexto = it.rotulo + ": " + (chosen ? it.opciones[(size_t)it.elegido] : std::string("…"));
    if (chosen && (size_t)it.elegido < it.ayudas.size()) it.ayuda = it.ayudas[(size_t)it.elegido];
    it.ayudas = std::move(tags);
    it.ayudas.resize(it.opciones.size());
    it.estadosOpc.resize(it.opciones.size(), 0);
  };
  const auto heading = [&](const char *name) {
    Hud::ItemPanel h;
    h.tipo = Hud::ItemPanel::Seccion, h.rotulo = name;
    pon(h, "");
  };
  side(1);
  {
    /* what the viewer's module says of itself: its status file, written once a second while a viewer is open */
    static const char *const kModuleContent[3] = {"desktop", "video", "game"};
    Hud::ItemPanel i;
    i.tipo = Hud::ItemPanel::Info, i.rotulo = idioma::tr("Ahora");
    std::string size = now.networkSize;
    if (size == "0x0") size.clear();
    else if (const size_t x = size.find('x'); x != std::string::npos) size.replace(x, 1, "×");
    if (!now.found) {
      i.nota = idioma::tr("El visor no está abierto: lo que cambies se guarda para cuando lo esté.");
    } else if (!now.capable) {
      i.nota = idioma::tr("La tarjeta del visor no puede correr la red"), i.ayuda = now.reason;
    } else if (now.aside.rfind(neuralviewer::kElsewhere, 0) == 0) {
      /* (2.7.7) one screen at a time: another screen's game or video has it, or the desktop waits for it */
      i.nota = idioma::trf("En pausa: el renderizado neuronal está ahora en {}", {now.aside.substr(std::strlen(neuralviewer::kElsewhere))});
      i.ayuda = idioma::tr("Una pantalla a la vez: un juego o un vídeo se lo quedan mientras duran, y al terminar vuelve solo a donde estaba.");
    } else if (!now.aside.empty()) {
      const bool ours = now.aside.rfind("ours:", 0) == 0;
      i.nota = idioma::tr(ours || !forgepresence::available() ? "En pausa: ya actúa el renderizado de SpatialHub dentro del juego" : "En pausa: ya actúa Neural Forge dentro del juego");
      i.ayuda = idioma::tr("Nunca dos pasadas neuronales sobre la misma imagen: la del visor se aparta mientras algo actúa dentro del juego y vuelve sola cuando deja de hacerlo.");
    } else if (now.network == "loading") {
      i.nota = idioma::tr("La red se está cargando");
    } else if (s.enabled && (now.network == "failed" || now.network == "unavailable")) {
      /* (2.7.5) said as what it is: the pass is off, and why (a build that failed, no memory, a model missing). The frames still go on as
         they came (Rodolfo: «primero ya no mostró el modelo»: it looked as if the model had gone) */
      i.nota = idioma::trf("Renderizado neuronal apagado: {}", {now.reason.empty() ? std::string(idioma::tr("sin motivo dicho")) : now.reason});
      i.ayuda = idioma::tr("Los cuadros siguen pasando tal como llegan. Cambiar la resolución del modelo o apagarlo y encenderlo lo vuelve a intentar.");
    } else if (now.network == "failed" || now.network == "unavailable") {
      i.nota = idioma::tr("La red no está disponible"), i.ayuda = now.reason;
    } else if (now.content != kModuleContent[content]) {
      const int shows = now.content == kModuleContent[0] ? 0 : now.content == kModuleContent[1] ? 1 : 2;
      i.nota = idioma::tr(shows == 0 ? "El visor muestra ahora el escritorio" : shows == 1 ? "El visor muestra ahora un vídeo" : "El visor muestra ahora un juego");
    } else if (!s.enabled) {
      i.nota = idioma::tr("Apagado");
    } else if (now.ran > 0 && !size.empty()) {
      i.nota = std::string(idioma::tr("Actúa en el visor")) + " · " + size + (now.networkMs > 0.0 ? " · " + neuralMsText(now.networkMs) : std::string());
      const int history = now.history == "flow" ? 1 : now.history == "still" ? 2 : 0;
      i.ayuda = idioma::tr(history == 1 ? "Historial: sigue el flujo óptico del visor" : history == 2 ? "Historial: en su sitio (nada se mueve)" : "Sin historial");
    } else {
      i.nota = idioma::tr("La red espera su primer cuadro");
    }
    if (now.found && !now.device.empty()) i.ayuda += (i.ayuda.empty() ? "" : "\n") + now.device;
    /* (3.2) in sight only what stops it (the card cannot, the pass failed while on), as one line; the rest in «Diagnóstico» */
    if (now.found && (!now.capable || (s.enabled && (now.network == "failed" || now.network == "unavailable")))) {
      Hud::ItemPanel n;
      n.tipo = Hud::ItemPanel::Nota, n.rotulo = i.nota;
      pon(n, "");
    }
    more.diag.push_back({i, ""});
  }
  if (withSwitch) pon(viewerNeuralSwitch(content, s.enabled), "efx:nf:nv_enabled" + tail);
  {
    /* (2.7.5) the model of this page: «Oficial», or one of the user's; written to this page's own section. A model trained on one frame
       needs no motion vectors, which the viewer does not have: it goes better here than the official one */
    Hud::ItemPanel i;
    i.tipo = Hud::ItemPanel::Opciones, i.rotulo = idioma::tr("Modelo");
    pon(modelTabs(s.model), "efx:nf:nv_model_tabs" + tail);
    neuralModelRow(i, s.model, nullptr);
    fit(i, true);   /* (3.2) no notes beside the models: one that cannot be used is in grey, and the line below says so if chosen */
    i.ayuda = idioma::tr("El modelo de esta página. Cambia en vivo, en menos de un segundo.");
    more.on = modelTabs(s.model).elegido >= 0 && neuralModelChoices(s.model).size() <= 2;
    pon(i, "efx:nf:nv_model" + tail);
    more.on = false;
    reasonRowOf(pon, neuralModelBlocked(s.model));
  }
  filasPerfilesNeural(pon, fit, "@" + section);
  heading(idioma::tr("ASPECTO"));
  Hud::ItemPanel fz;
  fz.tipo = Hud::ItemPanel::Opciones, fz.rotulo = idioma::tr("Fuerza");
  fz.opciones = {idioma::tr("Ligera"), idioma::tr("Moderada"), idioma::tr("Referencia"), idioma::tr("Intensa"), "Remix"};
  fz.ayuda = idioma::tr("Fija juntas la intensidad, el tono local, la estructura local y la de la piel. Referencia son los valores de NVIDIA.");
  fz.elegido = neuralviewer::presetOf(s);   /* (2.7.5) none marked once one of its four values was moved on its own */
  fit(fz);
  pon(fz, "efx:nf:nv_preset" + tail);
  /* (2.7.5) the network's values the preset sets, as the game's page has them: moved on their own, the preset stays as it was */
  const auto slider2 = [&](const char *label, const char *name, float v, const char *help) {
    Hud::ItemPanel d;
    d.tipo = Hud::ItemPanel::Deslizador, d.rotulo = label;
    d.frac = std::max(0.0f, std::min(1.0f, v / 2.0f)), d.textoFraccion = neuralFraction2, d.valorTexto = neuralFraction2(d.frac);
    d.fracDefecto = 0.5f, d.ayuda = help;
    pon(d, std::string("efx:nf:nv_") + name + tail);
  };
  slider2(idioma::tr("Intensidad"), "intensity", s.intensity, idioma::tr("Cuánto del cambio del modelo llega a la imagen. Por encima de 1 lo exagera."));
  more.on = true;   /* the fine sliders */
  slider2(idioma::tr("Tono local"), "local_tone", s.tone, idioma::tr("Cuánto cambia el modelo la luz y el contraste de cada zona."));
  slider2(idioma::tr("Estructura local"), "local_structure", s.structure, idioma::tr("Cuánto detalle y relieve añade el modelo."));
  more.on = false;
  Hud::ItemPanel sty;
  sty.tipo = Hud::ItemPanel::Opciones, sty.rotulo = idioma::tr("Estilo");
  sty.opciones = {idioma::tr("Predeterminado"), idioma::tr("Natural"), idioma::tr("Cinematográfico")};
  sty.elegido = std::max(0, std::min(2, s.style));
  fit(sty);
  pon(sty, "efx:nf:nv_style" + tail);
  more.on = true;   /* (3.2) the model's size, under «Más» */
  const bool measured = now.found && now.network == "ready" && now.networkMs > 0.0 && now.modelResolution > 0.0;
  Hud::ItemPanel res;
  res.tipo = Hud::ItemPanel::Opciones, res.rotulo = idioma::tr("Resolución del modelo");
  res.opciones = {idioma::tr("Completa"), idioma::tr("Calidad"), idioma::tr("Equilibrada"), idioma::tr("Rendimiento"), idioma::tr("Ultra rendimiento")};
  res.ayuda = idioma::tr("A qué parte del fotograma trabaja la red; su retoque se amplía sobre la imagen entera. En el visor el fotograma ya viene a la resolución de la pantalla: en 4K conviene Rendimiento o menos.");
  res.elegido = neuralown::resolutionOf(s.modelResolution);
  /* (2.7.5) «Completa» on a 4K picture: about four times «Rendimiento» (MEASURED 22 ms on the RTX 5080, ~28 on the 4090), more than a
     60 Hz frame. It works, and says so before it is chosen */
  if (res.elegido == 0) res.ayudas.assign(res.opciones.size(), std::string()), res.ayudas[0] = idioma::tr("La red trabaja sobre el fotograma entero. En 4K cuesta unos 22 ms en una RTX 5080 y unos 28 en una RTX 4090 por cuadro: "
                             "más de lo que dura un cuadro a 60 Hz, así que un vídeo puede ir a saltos.");
  std::vector<std::string> resTags(5);
  if (measured)
    for (int o = 0; o < 5; o++)
      if (o != res.elegido) resTags[(size_t)o] = neuralMsApprox(neuralScaledMs(now.networkMs, now.modelResolution, neuralown::kResolutions[o]));
  if (!measured && res.elegido != 0) resTags[0] = idioma::tr("pesado en 4K");
  fit(res, true, resTags);
  pon(res, "efx:nf:nv_resolution" + tail);
  Hud::ItemPanel reuse;
  reuse.tipo = Hud::ItemPanel::Interruptor;
  reuse.rotulo = idioma::tr("Reutilizar la edición en movimiento");
  reuse.valor = s.reuseEdits;
  reuse.ayuda = idioma::tr("La red procesa un cuadro de cada dos y el visor intenta reutilizar su edición siguiendo el movimiento en el cuadro intermedio. Puede dejar una estela al descubrir el fondo.");
  pon(reuse, "efx:nf:nv_reuse_edits" + tail);
  /* (2.7.7) the passes, as the game's page has them, with each later pass folded on its own line (Rodolfo: «no veo el menú de pasos
     en los vídeos»). Only with a module that runs them (plugin 0.3.1); an older one would show one pass and say nothing */
  const bool passesHere = neuralViewerPasses();
  const int passes = passesHere ? std::max(1, std::min(3, s.passes)) : 1;
  if (!passesHere && !gameSwitch.empty()) gameNeuralSwitch(ponPage, gameSwitch, true, s.enabled);
  if (passesHere) {
    Hud::ItemPanel pa;
    pa.tipo = Hud::ItemPanel::Opciones, pa.rotulo = idioma::tr("Pases del modelo"), pa.opciones = {"1", "2", "3"};
    pa.ayuda = idioma::tr("Cuántas veces seguidas pasa la red por cada fotograma. «Editar» en el pase 2 o el 3 abre su página: sigue al pase 1 o lleva sus propios ajustes.");
    pa.elegido = passes - 1;
    more.on = false;   /* (3.2) the count in sight, and each later pass's line under it while there is more than one */
    if (!gameSwitch.empty()) gameNeuralSwitch(pon, gameSwitch, true, s.enabled);
    pon(pa, "efx:nf:nv_passes" + tail);
    if (s.passes > 1 && neuralviewer::versionAtLeast(neuralviewer::installedModuleVersion(), 0, 5, 23)) {
      auto blend = passFeedbackSlider(s.passFeedback);
      pon(blend, "efx:nf:nv_pass_feedback" + tail);
    }
    const std::vector<std::string> resolutionNames = res.opciones;
    const std::vector<std::string> lookNames = {idioma::tr("Ligera"), idioma::tr("Moderada"), idioma::tr("Referencia"), idioma::tr("Intensa"), "Remix"};
    /* (2.7.23) one line a pass with «Editar». Where each runs only while the area is on for this screen (plugin 0.4.7). (3.1) The
       first's opens under it (only where it runs); a later one's opens its own page (filasPaseAparte) */
    const std::string scope = "sec:" + section;
    const neuralfovea::Settings fv = foveaSettings(scope);
    const bool areaHere = fv.on && neuralViewerPassAreas();
    const neuralown::First first = neuralviewer::firstOf(s);
    const std::string pageScope = "nv:" + section;
    for (int k = 0; k < passes; k++) {
      const std::string n = std::to_string(k + 1);
      const neuralown::Later later = k == 0 ? neuralown::laterOwnFrom(first) : neuralviewer::laterOf(s, k);
      const std::string said = k == 0 ? resolutionNames[(size_t)neuralown::resolutionOf(first.scale)] : dichoDePase(later, first, resolutionNames, lookNames);
      filaPaseAparte(pon, "efx:nf:nv_pass_page" + n + tail, k, areaHere ? std::string(coberturaDe(fv, k)) + " · " + said : said);
      if (g_neuralPassPage == k + 1 && g_neuralPassScope == pageScope) {   /* (3.1) its page, in place of the tab's rows */
        const bool measured = now.found && now.passes > k && now.passEachMs[k] > 0.0 && now.modelResolution > 0.0;
        neuralown::First ran = first;   /* the size it ran at: its own, or the first's as measured */
        ran.scale = (float)now.modelResolution;
        g_buildingPassEditor = true, g_neuralPassShown = true;
        filasPaseAparte(pon, fit, [](Hud::ItemPanel &) {}, k, "efx:nf:nv_", tail, later, first, measured ? now.passEachMs[k] : 0.0,
                        measured ? (double)neuralown::laterScale(later, ran) : 0.0, areaHere ? &fv : nullptr, scope, resolutionNames, lookNames, s.model);
        g_buildingPassEditor = false;
      }
    }
  }
  more.on = false;
  filasFoveado(pon, "sec:" + section, std::string(), 0.0, 0.0, kFoveaSwitch);   /* (3.1.2) the switch in sight */
  /* (3.2) last in sight, right above «Más»: a folded section hides the rows up to the next one */
  /* (2.7.5) TONO Y COLOR, as the game's page has it, folded under a key of its own (the viewer's pages and the game's do not share a fold) */
  {
    const float grades[4] = {s.gradeShadows, s.gradeContrast, s.gradeSaturation, s.gradeWarmth};
    int moved = std::fabs(s.colorStrength - 1.0f) >= 0.005f ? 1 : 0;
    for (float g : grades) moved += std::fabs(g) >= 0.005f ? 1 : 0;
    Hud::ItemPanel sg;
    sg.tipo = Hud::ItemPanel::Seccion, sg.rotulo = idioma::tr("TONO Y COLOR"), sg.plegable = true;
    sg.valor = seccionesAbiertas().count("efx-nv-grade") > 0;
    sg.nota = std::to_string(moved) + " / 5";
    pon(sg, "plegar:efx-nv-grade");
    const auto grade = [&](const char *label, const char *name, float v, const char *help) {
      Hud::ItemPanel g;
      g.tipo = Hud::ItemPanel::Deslizador, g.rotulo = label;
      g.frac = std::max(0.0f, std::min(1.0f, (v + 1.0f) / 2.0f)), g.textoFraccion = neuralFractionSigned, g.valorTexto = neuralFractionSigned(g.frac);
      g.fracDefecto = 0.5f, g.ayuda = help;
      pon(g, std::string("efx:nf:nv_") + name + tail);
    };
    if (sg.valor) {
      grade(idioma::tr("Sombras"), "grade_shadows", s.gradeShadows, idioma::tr("Levanta las sombras o las hunde, sin mover el negro ni las luces."));
      grade(idioma::tr("Contraste"), "grade_contrast", s.gradeContrast, idioma::tr("Más o menos contraste en la imagen que deja el modelo."));
      grade(idioma::tr("Saturación"), "grade_saturation", s.gradeSaturation, idioma::tr("Más o menos color en la imagen que deja el modelo."));
      grade(idioma::tr("Calidez"), "grade_warmth", s.gradeWarmth, idioma::tr("Hacia tonos cálidos o fríos, con la misma luminosidad."));
      Hud::ItemPanel cs;
      cs.tipo = Hud::ItemPanel::Deslizador, cs.rotulo = idioma::tr("Color del modelo");
      cs.frac = std::max(0.0f, std::min(1.0f, s.colorStrength)), cs.textoFraccion = neuralFraction1, cs.valorTexto = neuralFraction1(cs.frac);
      cs.fracDefecto = 1.0f, cs.ayuda = idioma::tr("Cuánto del color que pone el modelo llega a la imagen. En 0 queda el color del juego y solo cambia la luz.");
      pon(cs, "efx:nf:nv_color_strength" + tail);
    }
  }

  more.on = true;
  Hud::ItemPanel far;
  far.tipo = Hud::ItemPanel::Deslizador, far.rotulo = idioma::tr("Fondo intacto");
  far.frac = std::max(0.0f, std::min(1.0f, s.farMask)), far.textoFraccion = neuralFraction1, far.valorTexto = neuralFraction1(far.frac);
  far.fracDefecto = 0.0f;
  far.ayuda = idioma::tr("Con el mapa de profundidad del visor: lo que queda más lejos que este punto (el cielo, el fondo de pantalla) no se retoca. En 0, todo se retoca.");
  pon(far, "efx:nf:nv_far" + tail);
  bool samePage = false;
  if (now.found && s.enabled && now.foveatedFollow == "head") {
    std::string claimText;
    if (neuralown::readFile(neuralviewer::claimPath(now.pid), &claimText)) {
      const auto claim = neuralviewer::parseClaim(claimText);
      const auto base = neuralviewer::baseOf(section);
      samePage = claim.pid == now.pid && claim.content == content &&
                 (content == neuralviewer::Desktop || claim.screen == neuralviewer::screenOf(section)) &&
                 (base.rfind("viewer:", 0) != 0 || base.substr(7) == claim.app);
    }
  }
  filasFoveado(pon, "sec:" + section, samePage ? now.foveated : std::string(), now.networkMs, now.foveatedShare, kFoveaDetails);   /* (2.7.9) */
  /* (3.2) what it costs, measured: «Diagnóstico» */
  const auto diag = [&](Hud::ItemPanel it, const std::string &id) { more.diag.push_back({std::move(it), id}); };
  if (measured && now.content == (content == neuralviewer::Desktop ? "desktop" : content == neuralviewer::Video ? "video" : "game")) {
    Hud::ItemPanel each;
    each.tipo = Hud::ItemPanel::Info, each.rotulo = idioma::tr("La red en la tarjeta");
    each.nota = neuralMsText(now.networkMs);
    diag(each, "");
    if (now.passes > 1) {   /* (2.7.7) what each pass took */
      Hud::ItemPanel per;
      per.tipo = Hud::ItemPanel::Info, per.rotulo = idioma::tr("Tiempo de cada pase en la tarjeta");
      std::string times;
      for (int k = 0; k < now.passes && k < 3; k++) times += (k ? " · " : "") + neuralMs(now.passEachMs[k]);
      per.nota = idioma::trf("{} ms", {times});
      diag(per, "");
    }
    Hud::ItemPanel whole;
    whole.tipo = Hud::ItemPanel::Info, whole.rotulo = idioma::tr("Todo el retoque en la tarjeta");
    whole.nota = neuralMsText(now.passMs);
    whole.ayuda = idioma::tr("La red, las copias de la imagen y el flujo: lo que el visor paga por cada fotograma nuevo.");
    diag(whole, "");
  }
  side(2);
  if (s.enabled && neuralModelChoices(std::string()).size() >= 2)   /* (2.7.11) the preview line's other side, as on a game's page */
    neuralCompareRows([&](Hud::ItemPanel it, const std::string &id) { more.comparison.push_back({std::move(it),id}); }, fit, true, s.model, s.compareModel, s.compareSwap, "efx:nf:nv_compare", tail, false);
  filasPerfilesNeuralMas(pon, "@" + section, true);
  /* (3.2) no «MODELOS» list and no NVIDIA notices here: the page's model is in sight, and only says something when it cannot be used */
  more.on = false;
  side(0);
  ponMas(more, ponPage, side, narrow);
}

/* (2.7.0) what the tab's header says: who renders, where, and whether it is on */
static std::string neuralSaid(const std::string &app, bool specificGame) {
  const nfctl::Saved saved = neuralNfSaved(specificGame ? app : std::string());
  const neuralown::Settings own = neuralown::read(specificGame ? app : std::string());
  const char *const placements[4] = {idioma::tr("Auto"), idioma::tr("Antes de DLSS"), idioma::tr("Después de DLSS"), idioma::tr("Fotograma terminado")};
  if (neuralViewerChosen(specificGame ? app : std::string())) return std::string("SpatialHub · ") + idioma::tr("En el visor");   /* (2.7.5) */
  if (!neuralown::installedLibrary().empty() && own.enabled) {
    const char *const ownPlacements[4] = {placements[0], placements[1], placements[2], idioma::tr("Antes y después de DLSS")};
    return std::string("SpatialHub · ") + ownPlacements[ownPlacementShown(own.placement)];
  }
  if (!forgepresence::available()) return std::string("SpatialHub · ") + idioma::tr("apagado");
  if (nfctl::cli().empty()) return "Neural Forge";
  return std::string("Neural Forge · ") +
         (nfctl::number(saved.value("enabled"), 0.0f) >= 0.5f ? placements[nfctl::placementOf(saved.value("placement"))] : idioma::tr("apagado"));
}
/* `narrow`: in the column over a game. `side(1)` and `side(2)`: the hub's page puts what follows on its left or right half */
/* (3.0) the neural section's «Tarjeta»: a game's own choice (true), or a pointer to Ajustes › Offload (false). After the Offload
   section's code, which it shares */
static bool neuralLocationLabels(Hud::ItemPanel &row, const std::string &app);
static bool neuralCardRow(const std::string &app, Hud::ItemPanel *row, Hud::ItemPanel *figures);
static bool setNeuralCard(const std::string &app, int option, std::string *notice);
static std::pair<optconflict::State, optconflict::State> neuralConflicts(const std::string &app);
/* (3.0.6) why turning `o` on in the neural section is refused (option_conflicts.h); empty: it is not */
static std::string neuralRefusal(const std::string &app, optconflict::Opt o) {
  optconflict::State s = neuralConflicts(app).first;
  if (s[o]) return std::string();   /* already on: nothing new is turned on */
  optconflict::resolve(s);
  return conflictWhy(s, o);
}
template <class Pon, class Side>
static void filasNeuralPagina(const std::string &app, bool specificGame, bool narrow, Pon &&ponPage, Side &&side, NeuralMore &more) {
  /* (3.1.2) the rows put while `more.on` go under «Más», at the foot (filasNeural) */
  const auto pon = [&](Hud::ItemPanel it, const std::string &id) {
    if (more.on && !g_buildingPassEditor) more.rows.push_back({std::move(it), id});
    else ponPage(it, id);
  };
  /* (2.7.1) a permanent compare that 2.7.0 left in the settings would split a game for good, and no row turns it off any more:
     opening the page takes it off, in every section (neural_plugin_ctl.h) */
  if (!neuralown::installedLibrary().empty()) {
    std::string why;
    if (neuralown::settlePermanentCompare(&why))
      std::printf("[neural-plugin] a permanent compare left in the settings is switched off: the preview's line is the only compare\n"), std::fflush(stdout);
    else if (!why.empty())
      std::printf("[neural-plugin] could not switch off a permanent compare: %s\n", why.c_str()), std::fflush(stdout);
  }
  settleNeuralFixed();
  const bool hasForge = forgepresence::available();
  const std::string cli = hasForge ? nfctl::cli() : std::string();
  const nfctl::Saved saved = neuralNfSaved(specificGame ? app : std::string());
  const auto value = [&](const char *name) { return saved.value(name); };
  const auto on = [&](const char *name) { return nfctl::number(value(name), 0.0f) >= 0.5f; };
  const int placement = nfctl::placementOf(value("placement"));
  const char *const placements[4] = {idioma::tr("Auto"), idioma::tr("Antes de DLSS"), idioma::tr("Después de DLSS"),
                                     idioma::tr("Fotograma terminado")};
  /* (2.6.31) SpatialHub's own renderer inside the game (neural_plugin_ctl.h): another place to run, with its own few rows.
     Chosen for a game, Neural Forge stays out of that game's launch (launch_decision.h, ownNeural) */
  const std::string ownLibrary = neuralown::installedLibrary();
  const neuralown::Settings own = neuralown::read(specificGame ? app : std::string());
  const bool shield = specificGame && integ::effectsViewerOnly(integ::cargar(), app);
  const bool viewerRoute = (shield && !own.enabled && own.pausedRoute != "game") ||
                           neuralViewerChosen(specificGame ? app : std::string()) ||
                           (specificGame && !own.enabled && own.pausedRoute == "viewer");
  const bool ours = !ownLibrary.empty() && (!hasForge || own.enabled || (specificGame && own.pausedRoute == "game"));
  /* (3.0.6) what in SpatialHub's neural rendering breaks what, here (option_conflicts.h) */
  const std::pair<optconflict::State, optconflict::State> nconf = neuralConflicts(specificGame ? app : std::string());
  const auto reasonRow = [&](const std::string &why) {
    if (why.empty()) return;
    Hud::ItemPanel n;
    n.tipo = Hud::ItemPanel::Nota, n.rotulo = why;
    pon(n, "");
  };
  const char *const ownPlacements[4] = {placements[0], placements[1], placements[2], idioma::tr("Antes y después de DLSS")};
  const std::string tail = ":" + (specificGame ? app : std::string());
  const auto mine = [&](Hud::ItemPanel &it, const char *name) { it.propio = specificGame && saved.own(name); };
  /* a row of options that does not fit beside its label (in the column, or `always`): a drop-down that says what is chosen,
     with the chosen one's help as the row's. `tags`: a word beside an option of the open list (why it is in grey) */
  const auto fit = [&](Hud::ItemPanel &it, bool always = false, std::vector<std::string> tags = {}) {
    if (!narrow && !always) return;
    it.tipo = Hud::ItemPanel::Desplegable;
    const bool chosen = it.elegido >= 0 && (size_t)it.elegido < it.opciones.size();
    it.valorTexto = it.rotulo + ": " + (chosen ? it.opciones[(size_t)it.elegido] : std::string("…"));
    if (chosen && (size_t)it.elegido < it.ayudas.size()) it.ayuda = it.ayudas[(size_t)it.elegido];
    it.ayudas = std::move(tags);
    it.ayudas.resize(it.opciones.size());
    it.estadosOpc.resize(it.opciones.size(), 0);
  };
  const auto section = [&](const char *name) {
    Hud::ItemPanel s;
    s.tipo = Hud::ItemPanel::Seccion, s.rotulo = name;
    pon(s, "");
  };
  /* what the game that runs is really doing with Neural Forge (nfctl::nowOf) */
  const nfctl::Now doing = cli.empty() ? nfctl::Now() : nfctl::nowOf(neuralNfStatus());
  /* (2.7.3) SpatialHub's plugin in the game under the panel, and whether this page can hand the game over between the two */
  const NeuralGameNow gameNow = !specificGame || app == g_juegoDelPanel ? neuralGameNow() : NeuralGameNow();   /* another game's page says nothing of this one */
  const bool live = hasForge && neuralPageSpeaksForGame(specificGame ? app : std::string()) && gameNow.both();
  /* the A/B row is the game's, on any page over it: a hand-over writes the game's own section, and from then on everybody's page no longer
     speaks for it, but the game still has both loaded */
  const bool forgeBlocked = hasForge && forgeBlockedForGame(specificGame ? app : std::string());
  if (specificGame && integ::effectsViewerOnly(integ::cargar(), app)) {
    reasonRow(idioma::tr("El escudo de la portada deja los efectos en el visor."));
    filasNeuralVisor(neuralViewerSection(app), narrow, false, pon, side, app);
    return;
  }
  const bool alternate = hasForge && !shield && !forgeBlocked && gameNow.both() && !g_juegoDelPanel.empty() && (!specificGame || app == g_juegoDelPanel);
  const bool busy = g_neuralSwitchBusy.load(std::memory_order_acquire);
  side(0);
  {
    Hud::ItemPanel w;
    w.tipo = Hud::ItemPanel::Opciones, w.rotulo = idioma::tr("Dónde corre");
    w.opciones = {idioma::tr("En el juego · Neural Forge"), idioma::tr("En el juego · SpatialHub"), idioma::tr("En el visor")};
    w.ayudas = {idioma::tr("Lo hace Neural Forge dentro del juego, con el modelo de NVIDIA que extrajiste tú. Solo ahí se puede actuar antes o después de DLSS."),
                ownLibrary.empty()
                    ? idioma::tr("Es un complemento aparte y no está instalado. Va por usuario, sin sudo: copia la orden de abajo y pégala en una terminal.")
                    : idioma::tr("Lo hace el complemento de SpatialHub dentro del juego, antes o después de DLSS, con el modelo que extrajiste tú. Si el juego se abrió con los dos cargados, se cambia entre ellos sin cerrarlo."),
                /* (2.7.5) the plugin's viewer module: any game, with or without DLSS, on the finished frame */
                idioma::tr("Lo hace el complemento de SpatialHub en el visor, sobre el fotograma terminado: sirve para cualquier juego, con DLSS o sin él. Cuesta más que dentro del juego, porque trabaja a la resolución de la pantalla. Mientras Neural Forge o el renderizado de SpatialHub actúen dentro del juego, el del visor se aparta: nunca dos sobre la misma imagen.")};
    const std::string viewerCannot = neuralViewerCannot();
    const bool inViewer = shield || viewerRoute;
    if (forgeBlocked) w.ayudas[0] = forgeRouteReason(specificGame ? app : std::string());
    w.estadosOpc = {forgeBlocked ? 2 : 0, ownLibrary.empty() ? 2 : 0, viewerCannot.empty() ? 0 : 2};
    /* (3.0.6) ours inside the game needs our layer there and no anticheat (option_conflicts.h) */
    const std::string oursOff = ownLibrary.empty() ? std::string() : conflictInactive(nconf.first, nconf.second, optconflict::kNeuralOurs);
    const std::string oursWhy = ownLibrary.empty() || ours ? std::string() : conflictWhy(nconf.second, optconflict::kNeuralOurs);
    if (!oursWhy.empty()) w.estadosOpc[1] = 2;
    w.elegido = inViewer ? 2 : ours || !hasForge ? 1 : 0;
    w.propio = specificGame && own.own;
    /* (2.7.3) in a game that has both loaded the row says who acts NOW, not only what is saved, and while the hand-over runs, where it goes */
    if (live && !inViewer) {
      if (busy) w.elegido = g_neuralSwitchTarget.load() == 1 ? 1 : 0, w.nota = idioma::tr("Cambiando…");
      else if (gameNow.acting == neuralswitch::Who::Ours) w.elegido = 1;
      else if (gameNow.acting == neuralswitch::Who::Forge) w.elegido = 0;
    }
    const bool gpuLabels = neuralLocationLabels(w, specificGame ? app : std::string());
    if (shield) {
      w.estadosOpc[0] = w.estadosOpc[1] = 2;
      w.ayudas[0] = w.ayudas[1] = w.nota = idioma::tr("Escudo activo. Solo se usa el visor. Si el juego ya estaba abierto, reinícialo.");
      w.apagado = true;
    }
    std::vector<std::string> tags{forgeBlocked ? forgeRouteReason(specificGame ? app : std::string()) : std::string(),
                                  ownLibrary.empty() ? std::string(idioma::tr("sin instalar")) : std::string(), viewerCannot};
    if (!hasForge) {
      // Keep the three stable profile values. Only the local menu has two indices.
      --w.elegido;
      w.opciones.erase(w.opciones.begin());
      w.ayudas.erase(w.ayudas.begin());
      w.estadosOpc.erase(w.estadosOpc.begin());
      tags.erase(tags.begin());
      if (!ownLibrary.empty() && !gpuLabels) w.ayudas[0] = idioma::tr("SpatialHub procesa el juego antes o después de DLSS.");
      w.ayudas[1] = idioma::tr("SpatialHub procesa el cuadro terminado en el visor, con o sin DLSS.");
    }
    fit(w, gpuLabels, std::move(tags));
    /* a drop-down shows no note under it: while the hand-over runs, the state goes with what is chosen */
    if (w.tipo == Hud::ItemPanel::Desplegable && !w.nota.empty()) w.valorTexto += " · " + w.nota;
    pon(w, (hasForge ? "efx:nf:donde" : "efx:nf:donde_local") + tail);
    reasonRow(shield ? std::string(idioma::tr("Escudo activo. Solo se usa el visor. Si el juego ya estaba abierto, reinícialo.")) : oursOff.empty() ? oursWhy : oursOff);
  }
  /* (2.7.5) in the viewer: its own rows, from its own section of the settings, and nothing of the in-game ones */
  if (forgeBlocked && !viewerRoute && !ours) {
    reasonRow(forgeRouteReason(specificGame ? app : std::string()));
    return;
  }
  if (viewerRoute) {
    filasNeuralVisor(neuralViewerSection(specificGame ? app : std::string()), narrow, false, pon, side, specificGame ? app : std::string());
    return;
  }
  /* (3.0) which card runs ours: a game's own here; everybody's is the monitor's, in Ajustes › Offload (neural_offload.h) */
  more.on = true;   /* which card: set once */
  if (!shield && ours && !ownLibrary.empty()) {
    Hud::ItemPanel t, figures;
    if (neuralCardRow(specificGame ? app : std::string(), &t, &figures)) {
      /* (3.0.6) the round trip carries one pass, one model and no faces (option_conflicts.h) */
      const std::string off = conflictInactive(nconf.first, nconf.second, optconflict::kRoundTrip);
      const std::string why = off.empty() && !nconf.first[optconflict::kRoundTrip] ? conflictWhy(nconf.second, optconflict::kRoundTrip) : std::string();
      if ((!off.empty() || !why.empty()) && t.estadosOpc.size() > 2) t.estadosOpc[2] = 2;
      pon(t, "efx:nf:tarjeta" + tail);
      reasonRow(off.empty() ? why : off);
      if (!figures.nota.empty()) pon(figures, "");
    } else {
      pon(t, "");
    }
  }
  more.on = false;
  if (live && !busy && gameNow.acting == neuralswitch::Who::Nobody) {
    Hud::ItemPanel none;
    none.tipo = Hud::ItemPanel::Info, none.rotulo = idioma::tr("Ninguno de los dos actúa ahora");
    none.ayuda = idioma::tr("Neural Forge no corre su modelo en este juego y el renderizado de SpatialHub tampoco: un cambio a medias, o los dos apagados. Elige uno de los dos.");
    pon(none, "");
  }
  /* (2.7.1) the place chosen here is not loaded in the game that runs under the panel: saved, and it counts when the game is opened
     again. Rodolfo turned Neural Forge on from the column in a game opened with only ours, and nothing said why nothing happened */
  const bool reopen = (hasForge || (ours && own.enabled)) && neuralChoiceNeeds(specificGame ? app : std::string(), ours) == NeuralNeeds::Reopen;
  if (reopen) {
    Hud::ItemPanel i;
    i.tipo = Hud::ItemPanel::Info;
    i.rotulo = idioma::tr(ours ? "Este juego se abrió sin el complemento de SpatialHub" : "Este juego se abrió sin Neural Forge");
    i.nota = idioma::tr("Se aplica al volver a abrir el juego");
    i.ayuda = idioma::tr("Lo que corre dentro de un juego se decide al abrirlo. Lo que elijas se guarda, pero este juego no lo toma hasta que lo cierres y lo abras otra vez.");
    pon(i, "");
  }
  if (ownLibrary.empty()) {
    /* (2.7.0) Rodolfo: «no veo ninguna opción que no sea Neural Forge, no veo nuestro modelo». It is a plugin of its own:
       while it is not installed the place is in grey, and here is how to get it, for this user and without root */
    Hud::ItemPanel i;
    i.tipo = Hud::ItemPanel::Info, i.rotulo = idioma::tr("SpatialHub · complemento sin instalar");
    i.nota = idioma::tr("Va aparte y por usuario, sin sudo. Copia la orden y pégala en una terminal:");
    i.ayuda = idioma::tr("Descarga el complemento ya compilado de github.com/the-cave-dweller/spatialhub-neural, comprueba su suma, lo deja en ~/.local/share/spatialhub/plugins/neural y busca el modelo que extrajiste tú. Al volver a abrir el panel, «En el juego · SpatialHub» ya se puede elegir.");
    pon(i, "");
    Hud::ItemPanel l;
    l.tipo = Hud::ItemPanel::Linea, l.valorTexto = neuralown::kInstallCommand;
    l.valor = monotonicSeconds() < g_neuralCopiedUntil;
    l.nota = idioma::tr(l.valor ? "Copiado" : "Copiar");
    l.ayuda = i.ayuda;
    pon(l, "efx:nf:copy_install" + tail);
    if (!hasForge) return;
  }
  /* (2.7.3) both renderers loaded in the game under the panel, and only one acting: one row to alternate them, to compare them with the
     same picture, by clicking it, with F9 or with X on the controller (panel_ajustes.cpp). Outside the panel: `spatialhub neural switch toggle` */
  if (alternate) {
    Hud::ItemPanel ab;
    ab.tipo = Hud::ItemPanel::Boton, ab.rotulo = idioma::tr("Alternar Neural Forge ↔ SpatialHub");
    ab.nota = idioma::trf("Teclado: {} · Mando: {}", {"F9", "X"});
    ab.valorTexto = idioma::tr(busy ? "Cambiando…" : "Alternar"), ab.valor = !busy, ab.rowAction = true;
    ab.ayuda = idioma::tr("Los dos renderizadores están cargados en este juego y solo actúa uno. Alternar pasa del uno al otro sin cerrar el juego, para comparar con la misma imagen. Fuera del panel: «spatialhub neural switch toggle».");
    pon(ab, "efx:nf:alternar" + tail);
  }
  /* (3.2) «Cambiar en vivo entre los dos» is no longer offered: what was chosen stays (neural_switch.h) */
  side(1);
  const std::string profileScope = specificGame ? app : std::string();
  if (ours) {
    const auto ownMine = [&](Hud::ItemPanel &it) { it.propio = specificGame && own.own; };
    const neuralswitch::Plugin &pg = gameNow.plugin;
    /* (2.7.3) THE NETWORK IS REAL NOW: what it does in the game that runs, from the plugin's own status: where it acts, the size it works
       at and how long it takes on the card; or why it does not. The folder of the plugin goes in the help. (3.2) In «Diagnóstico»; in
       sight only what stops it, as one line under the model */
    std::string stops;
    {
      Hud::ItemPanel i;
      i.tipo = Hud::ItemPanel::Info, i.rotulo = idioma::tr("Ahora");
      std::string size = pg.networkSize;   /* «1920x1080» */
      if (size == "0x0") size.clear();
      else if (const size_t x = size.find('x'); x != std::string::npos) size.replace(x, 1, "×");
      const std::string ms = pg.networkMs > 0.0 ? neuralMsText(pg.networkMs) : std::string();
      if (!gameNow.found) {
        i.nota = idioma::tr("Ningún juego con el complemento abierto: lo que cambies se guarda para el siguiente.");
      } else if (hasForge && gameNow.acting == neuralswitch::Who::Forge && !pg.holding) {
        i.nota = idioma::tr("Ahora actúa Neural Forge");
      } else if (!pg.modelReason.empty()) {   /* (2.7.5) the model chosen cannot run: the frames stay as they are, and this is why */
        i.nota = idioma::trf("El modelo «{}» no puede correr", {pg.model});
        i.ayuda = pg.modelReason;
        stops = idioma::tr("Este modelo no se puede usar · elige otro");
      } else if (pg.network == "loading") {
        i.nota = idioma::tr("La red se está cargando");
      } else if (pg.network == "idle") {
        i.nota = idioma::tr("La red espera su primer cuadro");
      } else if (pg.network == "failed" || pg.network == "unavailable") {
        if (pg.network == "failed") i.nota = idioma::tr("La red falló");
        else i.nota = idioma::tr("La red no está disponible");
        i.ayuda = pg.reason;
        stops = i.nota;
      } else if (!pg.holding) {
        i.nota = idioma::tr("En pausa con el DLSS del juego (un menú o una carga): sigue con su siguiente cuadro");
      } else {
        std::string where = pg.placementNow == "after" ? placements[2] : placements[1];
        if (!pg.placementReason.empty()) where = idioma::tr("Después de DLSS: este modo no permite antes"), i.ayuda = pg.placementReason;
        i.nota = where + (size.empty() ? "" : " · " + size) + (ms.empty() ? "" : " · " + ms);
      }
      i.ayuda += (i.ayuda.empty() ? "" : "\n") + ownLibrary;
      more.diag.push_back({i, ""});
    }
    Hud::ItemPanel pl;
    pl.tipo = Hud::ItemPanel::Opciones, pl.rotulo = idioma::tr("Dónde actúa");
    for (const char *name : ownPlacements) pl.opciones.push_back(name);
    pl.ayudas = {idioma::tr("Antes de DLSS donde el juego lo permite, y después de DLSS por sí solo donde no (por ejemplo con Ray Reconstruction)."),
                 idioma::tr("Sobre la imagen pequeña que entra a DLSS, al tamaño de render: lo más barato."),
                 idioma::tr("Sobre lo que sale de DLSS, antes del HUD, a la resolución de salida: cuesta bastante más."),
                 idioma::tr("Una vez antes de DLSS y otra después.")};
    pl.elegido = ownPlacementShown(own.placement);
    ownMine(pl);
    fit(pl);
    more.on = true;   /* (3.2) set once: under «Más» */
    pon(pl, "efx:nf:own_placement" + tail);
    more.on = false;
    {
      /* (2.7.5) SpatialHub's renderer: the model of this page (the default or the game's own section) */
      Hud::ItemPanel mo;
      /* (3.1.2) one place for the default model: «Todos los juegos» says so («Modelo por defecto», the re-detailer from the factory),
         and a game's own page says what it would be without its own («Modelo (por defecto: X)») */
      mo.tipo = Hud::ItemPanel::Opciones;
      if (!specificGame) mo.rotulo = idioma::tr("Modelo por defecto");
      else mo.rotulo = idioma::trf("Modelo (por defecto: {})", {neuralModelTitle(neuralown::read("").model)});
      pon(modelTabs(own.model), "efx:nf:own_model_tabs" + tail);
      neuralModelRow(mo, own.model, nullptr);
      fit(mo, true);   /* (3.2) no notes beside the models: one that cannot be used is in grey, and the line below says so if chosen */
      mo.ayuda = idioma::tr(specificGame ? "El modelo de este juego. Cambia en vivo, en menos de un segundo."
                                        : "El modelo de todos los juegos que no eligen uno propio: el Neural Re-Detailer de fábrica, o el que elijas. Cambia en vivo, en menos de un segundo.");
      mo.propio = specificGame && own.own;
      more.on = modelTabs(own.model).elegido >= 0 && neuralModelChoices(own.model).size() <= 2;
      pon(mo, "efx:nf:own_model" + tail);
      more.on = false;
      const std::string blocked = neuralModelBlocked(own.model);
      reasonRow(blocked.empty() ? stops : blocked);
    }
    filasPerfilesNeural(pon, fit, profileScope);
    section(idioma::tr("ASPECTO"));
    /* the same names and numbers as Neural Forge's, so that the two can be compared side by side (neural_plugin_ctl.h) */
    Hud::ItemPanel fz;
    fz.tipo = Hud::ItemPanel::Opciones, fz.rotulo = idioma::tr("Fuerza");
    fz.opciones = {idioma::tr("Ligera"), idioma::tr("Moderada"), idioma::tr("Referencia"), idioma::tr("Intensa"), "Remix"};
    fz.ayuda = idioma::tr("Fija juntas la intensidad, el tono local, la estructura local y la de la piel. Referencia son los valores de NVIDIA.");
    fz.elegido = neuralown::presetOf(own);   /* (2.7.5) none marked once one of its four values was moved on its own */
    ownMine(fz);
    fit(fz);
    pon(fz, "efx:nf:own_preset" + tail);
    /* (2.7.5) the network's values the preset sets, as Neural Forge's page has them: moved on their own, the preset stays as it was */
    const auto ownSlider2 = [&](const char *label, const char *name, float v, const char *help) {
      Hud::ItemPanel d;
      d.tipo = Hud::ItemPanel::Deslizador, d.rotulo = label;
      d.frac = std::max(0.0f, std::min(1.0f, v / 2.0f)), d.textoFraccion = neuralFraction2, d.valorTexto = neuralFraction2(d.frac);
      d.fracDefecto = 0.5f, d.ayuda = help;
      ownMine(d);
      pon(d, std::string("efx:nf:own_") + name + tail);
    };
    ownSlider2(idioma::tr("Intensidad"), "intensity", own.intensity, idioma::tr("Cuánto del cambio del modelo llega a la imagen. Por encima de 1 lo exagera."));
    more.on = true;   /* the fine sliders */
    ownSlider2(idioma::tr("Tono local"), "local_tone", own.tone, idioma::tr("Cuánto cambia el modelo la luz y el contraste de cada zona."));
    ownSlider2(idioma::tr("Estructura local"), "local_structure", own.structure, idioma::tr("Cuánto detalle y relieve añade el modelo."));
    more.on = false;
    Hud::ItemPanel sty;
    sty.tipo = Hud::ItemPanel::Opciones, sty.rotulo = idioma::tr("Estilo");
    sty.opciones = {idioma::tr("Predeterminado"), idioma::tr("Natural"), idioma::tr("Cinematográfico")};
    sty.elegido = std::max(0, std::min(2, own.style));
    ownMine(sty);
    fit(sty);
    pon(sty, "efx:nf:own_style" + tail);
    /* (2.7.3) What the network works on and how many times, and what that costs on the card, measured in the game that runs.
       The names are Neural Forge's where they are the same thing (kResolutions are its scales). The time of each pass is what the
       plugin measured; a resolution that is not the one in use says what it would take, marked «≈»: the time goes with the area.
       (3.2) No «COSTE» heading: the passes are in sight under the look, the model's size under «Más», the times in «Diagnóstico» */
    const int passes = std::max(1, std::min(3, own.passes));
    const bool measured = gameNow.found && pg.network == "ready" && pg.passes > 0;
    /* the scale each pass works at now (0 = as the first), and the one the plugin measured the first at */
    const double firstScale = measured && pg.modelResolution > 0.0 ? pg.modelResolution : (double)own.modelResolution;
    const double scales[3] = {firstScale, own.pass2Scale > 0.0f ? (double)own.pass2Scale : firstScale, own.pass3Scale > 0.0f ? (double)own.pass3Scale : firstScale};
    const bool asFirst[3] = {true, own.pass2Scale <= 0.0f, own.pass3Scale <= 0.0f};
    const auto passMs = [&](int k) { return measured && k < pg.passes ? pg.passMs[k] : 0.0; };
    double totalPasses = 0.0;
    for (int k = 0; k < passes; k++) totalPasses += passMs(k);
    const std::vector<std::string> resolutionNames = {idioma::tr("Completa"), idioma::tr("Calidad"), idioma::tr("Equilibrada"), idioma::tr("Rendimiento"),
                                                      idioma::tr("Ultra rendimiento")};
    Hud::ItemPanel res;
    res.tipo = Hud::ItemPanel::Opciones, res.rotulo = idioma::tr("Resolución del modelo"), res.opciones = resolutionNames;
    res.ayuda = idioma::tr("A qué parte del fotograma trabaja el modelo. Antes de DLSS conviene Completa: más pequeña casi no añade detalle. Después de DLSS, bajarla ahorra mucho.");
    res.elegido = neuralown::resolutionOf(own.modelResolution);
    std::vector<std::string> resTags(5);
    if (totalPasses > 0.0)
      for (int o = 0; o < 5; o++) {
        if (o == res.elegido) continue;
        double total = 0.0;
        for (int k = 0; k < passes; k++) total += asFirst[k] ? neuralScaledMs(passMs(k), scales[k], neuralown::kResolutions[o]) : passMs(k);
        resTags[(size_t)o] = neuralMsApprox(total);
      }
    ownMine(res);
    fit(res, true, resTags);   /* five long names: beside its label it does not fit in half the page either */
    more.on = true;
    pon(res, "efx:nf:own_resolution" + tail);
    more.on = false;

    Hud::ItemPanel pa;
    pa.tipo = Hud::ItemPanel::Opciones, pa.rotulo = idioma::tr("Pases del modelo"), pa.opciones = {"1", "2", "3"};
    pa.ayuda = idioma::tr("Cuántas veces seguidas pasa la red por cada fotograma. «Editar» en el pase 2 o el 3 abre su página: sigue al pase 1 o lleva sus propios ajustes.");
    pa.elegido = passes - 1;
    ownMine(pa);
    /* (3.0.6) the round trip carries one pass (option_conflicts.h) */
    const std::string passesWhy = passes > 1 ? std::string() : conflictWhy(nconf.second, optconflict::kExtraPasses);
    if (!passesWhy.empty()) pa.estadosOpc = {0, 2, 2};
    if (specificGame || !hasForge) gameNeuralSwitch(pon, specificGame ? app : std::string(), false, own.enabled);
    pon(pa, "efx:nf:own_passes" + tail);
    if (own.passes > 1 && neuralviewer::versionAtLeast(neuralviewer::installedModuleVersion(), 0, 5, 23)) {
      auto blend = passFeedbackSlider(own.passFeedback);
      pon(blend, "efx:nf:own_pass_feedback" + tail);
    }
    reasonRow(passesWhy);
    /* (2.7.23) one line a pass with «Editar» (filaPase), as the viewer's pages have them; (3.2) in sight, and only with more than one. Where each runs only while the area is on
       for this screen (plugin 0.4.7) */
    const std::string fovScope = specificGame && !app.empty() ? "app:" + app : std::string();
    const neuralfovea::Settings fv = foveaSettings(fovScope);
    const bool areaHere = fv.on && neuralViewerPassAreas();
    const std::vector<std::string> lookNames = {idioma::tr("Ligera"), idioma::tr("Moderada"), idioma::tr("Referencia"), idioma::tr("Intensa"), "Remix"};
    const neuralown::First first = neuralown::firstOf(own);
    const std::string pageScope = "own:" + (specificGame ? app : std::string());
    for (int k = 0; k < passes; k++) {
      const std::string n = std::to_string(k + 1);
      const neuralown::Later later = k == 0 ? neuralown::laterOwnFrom(first) : neuralown::laterOf(own, k);
      const std::string said = k == 0 ? resolutionNames[(size_t)neuralown::resolutionOf(first.scale)] : dichoDePase(later, first, resolutionNames, lookNames);
      filaPaseAparte(pon, "efx:nf:own_pass_page" + n + tail, k, areaHere ? std::string(coberturaDe(fv, k)) + " · " + said : said);
      if (g_neuralPassPage == k + 1 && g_neuralPassScope == pageScope) {
        g_buildingPassEditor = true, g_neuralPassShown = true;
        filasPaseAparte(pon, fit, ownMine, k, "efx:nf:own_", tail, later, first, passMs(k), scales[k], areaHere ? &fv : nullptr, fovScope,
                        resolutionNames, lookNames, own.model);
        g_buildingPassEditor = false;
      }
    }
    filasFoveado(pon, specificGame && !app.empty() ? "app:" + app : std::string(), std::string(), 0.0, 0.0, kFoveaSwitch);   /* (3.1.2) in sight */
    /* (3.2) last in sight, right above «Más»: a folded section hides the rows up to the next one */
    /* (2.7.5) TONO Y COLOR: a grade over the picture the model leaves, four sliders around 0, and how much of the model's colour reaches
       the picture (1 by default): set once, folded until asked for as Neural Forge's masks are, and the header says how many are moved */
    {
      const float grades[4] = {own.gradeShadows, own.gradeContrast, own.gradeSaturation, own.gradeWarmth};
      int moved = std::fabs(own.colorStrength - 1.0f) >= 0.005f ? 1 : 0;
      for (float g : grades) moved += std::fabs(g) >= 0.005f ? 1 : 0;
      Hud::ItemPanel sg;
      sg.tipo = Hud::ItemPanel::Seccion, sg.rotulo = idioma::tr("TONO Y COLOR"), sg.plegable = true;
      sg.valor = seccionesAbiertas().count("efx-own-grade") > 0;
      sg.nota = std::to_string(moved) + " / 5";
      pon(sg, "plegar:efx-own-grade");
      const auto grade = [&](const char *label, const char *name, float v, const char *help) {
        Hud::ItemPanel g;
        g.tipo = Hud::ItemPanel::Deslizador, g.rotulo = label;
        g.frac = std::max(0.0f, std::min(1.0f, (v + 1.0f) / 2.0f)), g.textoFraccion = neuralFractionSigned, g.valorTexto = neuralFractionSigned(g.frac);
        g.fracDefecto = 0.5f, g.ayuda = help;
        ownMine(g);
        pon(g, std::string("efx:nf:own_") + name + tail);
      };
      if (sg.valor) {
        grade(idioma::tr("Sombras"), "grade_shadows", own.gradeShadows, idioma::tr("Levanta las sombras o las hunde, sin mover el negro ni las luces."));
        grade(idioma::tr("Contraste"), "grade_contrast", own.gradeContrast, idioma::tr("Más o menos contraste en la imagen que deja el modelo."));
        grade(idioma::tr("Saturación"), "grade_saturation", own.gradeSaturation, idioma::tr("Más o menos color en la imagen que deja el modelo."));
        grade(idioma::tr("Calidez"), "grade_warmth", own.gradeWarmth, idioma::tr("Hacia tonos cálidos o fríos, con la misma luminosidad."));
        Hud::ItemPanel cs;
        cs.tipo = Hud::ItemPanel::Deslizador, cs.rotulo = idioma::tr("Color del modelo");
        cs.frac = std::max(0.0f, std::min(1.0f, own.colorStrength)), cs.textoFraccion = neuralFraction1, cs.valorTexto = neuralFraction1(cs.frac);
        cs.fracDefecto = 1.0f, cs.ayuda = idioma::tr("Cuánto del color que pone el modelo llega a la imagen. En 0 queda el color del juego y solo cambia la luz.");
        ownMine(cs);
        pon(cs, "efx:nf:own_color_strength" + tail);
      }
    }

    /* (3.2) no «Historial» (always on: neuralown::withSection writes it) and no «La red corre» (every frame) */
    more.on = true;
    filasFoveado(pon, specificGame && !app.empty() ? "app:" + app : std::string(), gameNow.found && pg.network == "ready" && pg.foveatedFollow == "head" ? pg.foveated : std::string(), pg.networkMs,
                 pg.foveatedShare, kFoveaDetails);   /* (2.7.9) a game's own page (and the column over it) keeps its own */
    /* what it costs, measured in the game that runs: «Diagnóstico» */
    if (gameNow.found && pg.network == "ready") {
      Hud::ItemPanel each;
      each.tipo = Hud::ItemPanel::Info, each.rotulo = idioma::tr("Tiempo de cada pase en la tarjeta");
      std::string times;
      for (int k = 0; k < passes && k < 3; k++) times += (k ? " · " : "") + neuralMs(pg.passMs[k]);
      each.nota = idioma::trf("{} ms", {times});
      more.diag.push_back({each, ""});
      Hud::ItemPanel whole;
      whole.tipo = Hud::ItemPanel::Info, whole.rotulo = idioma::tr("Todo el retoque en la tarjeta");
      whole.nota = neuralMsText(pg.holdMs);
      whole.ayuda = idioma::tr("Los pases, las copias de la imagen y el resto de lo que el complemento hace en cada fotograma.");
      more.diag.push_back({whole, ""});
    }
  } else if (cli.empty()) {
    Hud::ItemPanel i;
    i.tipo = Hud::ItemPanel::Info, i.rotulo = "Neural Forge";
    i.nota = idioma::tr("La interfaz de comandos no está disponible.");
    pon(i, "");
  } else {
    /* (2.6.25) where the model acts now, in our words, and then Neural Forge's own sentence, as its Status tab has it (it
       names cards and reasons). A game that closed leaves its values in the channel: they are not «now» */
    const auto acting = [&](nfctl::Acting a) {
      return a == nfctl::Acting::BeforeDlss ? placements[1] : a == nfctl::Acting::AfterDlss ? placements[2]
             : a == nfctl::Acting::BeforeAndAfter ? idioma::tr("Antes y después de DLSS") : placements[3];
    };
    Hud::ItemPanel i;
    i.tipo = Hud::ItemPanel::Info, i.rotulo = idioma::tr("Ahora");
    i.nota = doing.acting == nfctl::Acting::NoGame ? std::string(idioma::tr("Ningún juego con Neural Forge abierto: lo que cambies se guarda para el siguiente."))
             : doing.acting == nfctl::Acting::Off ? std::string(idioma::tr("El modelo está apagado"))
             : doing.acting == nfctl::Acting::Paused ? std::string(idioma::tr("En pausa con el DLSS del juego (un menú o una carga): sigue con su siguiente cuadro"))
             : doing.acting == nfctl::Acting::NoWrapper ? std::string(idioma::tr("Apagado: el juego usa DLSS pero no va con el Proton de Neural Forge"))
                                                        : idioma::trf("El modelo actúa en: {}", {acting(doing.acting)});
    if (!doing.words.empty()) i.nota += " · " + doing.words, i.ayuda = doing.words;
    if (!doing.secondCard.empty()) i.ayuda += (i.ayuda.empty() ? "" : "\n") + doing.secondCard;
    more.diag.push_back({i, ""});   /* (3.2) in «Diagnóstico»; in sight only what stops it, under the switch */

    Hud::ItemPanel sw;
    sw.tipo = Hud::ItemPanel::Interruptor, sw.rotulo = idioma::tr(specificGame ? "Renderizado neuronal" : "Modelo encendido"), sw.valor = on("enabled");
    sw.ayuda = idioma::tr("Enciende y apaga el modelo en vivo, como F11 en Neural Forge.");
    if (neuralForgeNotInRunningGame(specificGame ? app : std::string())) sw.nota = idioma::tr("Se aplica al volver a abrir el juego");   /* saved, not live: there is no Neural Forge in that game */
    mine(sw, "enabled");
    pon(sw, "efx:nf:enabled" + tail);
    if (doing.acting == nfctl::Acting::NoWrapper) reasonRow(idioma::tr("Apagado: el juego usa DLSS pero no va con el Proton de Neural Forge"));
    {
      /* (3.2) the user's own extraction of NVIDIA's model: one line only when it is missing or incomplete */
      const char *home = std::getenv("HOME"), *data = std::getenv("XDG_DATA_HOME"), *named = std::getenv("SPATIALHUB_NEURAL_MODEL");
      const neuralmodel::Model m = neuralmodel::find(neuralmodel::candidates("full", home ? home : "", data ? data : "", named ? named : ""));
      if (!m.whole)
        reasonRow(idioma::tr(m.found ? "Modelo incompleto · vuelve a extraerlo en Neural Forge" : "Falta el modelo · extráelo en Neural Forge"));
    }

    Hud::ItemPanel pl;
    pl.tipo = Hud::ItemPanel::Opciones, pl.rotulo = idioma::tr("Dónde actúa");
    for (const char *name : placements) pl.opciones.push_back(name);
    pl.ayudas = {idioma::tr("Neural Forge elige: antes de DLSS si el juego lo usa, después de DLSS con Ray Reconstruction, y el fotograma terminado si no hay DLSS."),
                 idioma::tr("Sobre la imagen pequeña que entra a DLSS: lo más barato y donde más cambia texturas y detalle. Con Ray Reconstruction pasa al fotograma terminado."),
                 idioma::tr("Sobre lo que sale de DLSS, antes del HUD y del posprocesado, a la resolución de salida: cuesta bastante más."),
                 idioma::tr("Sobre el fotograma ya presentado, HUD incluido. Vale para juegos sin DLSS; es lo más caro.")};
    pl.elegido = placement;
    mine(pl, "placement");
    /* (2.6.25) what is chosen here is what is saved for this page. The game that runs may be doing something else, and the row
       says so: its own Placement, where Auto landed, or Neural Forge acting somewhere else than named (nfctl::against) */
    if (const nfctl::Against vs = nfctl::against(placement, doing); doing.acting != nfctl::Acting::NoGame) {
      std::vector<std::string> said;
      if (vs.otherSettings) said.push_back(idioma::trf("El juego abierto usa «{}», no lo de esta página", {placements[vs.placement]}));
      if (vs.resolved) said.push_back(idioma::trf("Auto eligió: {}", {acting(doing.acting)}));
      if (vs.moved) {
        said.push_back(idioma::trf("Neural Forge no lo corre ahí, sino en: {}", {acting(doing.acting)}));
        if (!doing.words.empty()) said.push_back(doing.words);
      }
      for (const std::string &one : said) pl.nota += (pl.nota.empty() ? "" : " · ") + one;
    }
    fit(pl);
    more.on = true;   /* (3.2) set once: under «Más» */
    pon(pl, "efx:nf:placement" + tail);
    more.on = false;
    filasPerfilesNeural(pon, fit, profileScope);

    more.on = true;   /* the network's size: set once */
    const bool small = neuralmodel::find(neuralmodel::candidates("small", std::getenv("HOME") ? std::getenv("HOME") : "",
                                                                 std::getenv("XDG_DATA_HOME") ? std::getenv("XDG_DATA_HOME") : "", "")).whole;
    Hud::ItemPanel net;
    net.tipo = Hud::ItemPanel::Opciones, net.rotulo = idioma::tr("Red");
    net.opciones = {idioma::tr("Completa"), idioma::tr("Pequeña")};
    net.ayudas = {idioma::tr("La red entera: el efecto de referencia."),
                  small ? idioma::tr("Cuesta más o menos la mitad y cambia menos la imagen.")
                        : idioma::tr("No está extraída: viene en nvngx_dlssnr.dll 310.9.16 o más nuevo; extráela en Neural Forge.")};
    net.elegido = on("network") ? 1 : 0;
    net.estadosOpc = {0, small || net.elegido == 1 ? 0 : 2};
    mine(net, "network");
    pon(net, "efx:nf:network" + tail);
    more.on = false;

    section(idioma::tr("ASPECTO"));
    const float intensity = nfctl::number(value("intensity"), 1.0f), tone = nfctl::number(value("local_tone"), 1.0f),
                structure = nfctl::number(value("local_structure"), 1.0f), skin = nfctl::number(value("skin_structure"), -1.0f);
    Hud::ItemPanel st;
    st.tipo = Hud::ItemPanel::Opciones, st.rotulo = idioma::tr("Fuerza");
    st.opciones = {idioma::tr("Ligera"), idioma::tr("Moderada"), idioma::tr("Referencia"), idioma::tr("Intensa"), "Remix"};
    st.ayuda = idioma::tr("Fija juntas la intensidad, el tono local, la estructura local y la de la piel. Referencia son los valores de NVIDIA.");
    st.elegido = nfctl::strengthOf(intensity, tone, structure, skin);
    fit(st);
    pon(st, "efx:nf:strength" + tail);
    const auto slider2 = [&](const char *label, const char *name, float v, const char *help) {
      Hud::ItemPanel d;
      d.tipo = Hud::ItemPanel::Deslizador, d.rotulo = label;
      d.frac = std::max(0.0f, std::min(1.0f, v / 2.0f)), d.textoFraccion = neuralFraction2, d.valorTexto = neuralFraction2(d.frac);
      d.fracDefecto = 0.5f, d.ayuda = help;
      mine(d, name);
      pon(d, std::string("efx:nf:") + name + tail);
    };
    slider2(idioma::tr("Intensidad"), "intensity", intensity, idioma::tr("Cuánto del cambio del modelo llega a la imagen. NVIDIA lo para en 1; Neural Forge deja pasar de ahí."));
    more.on = true;   /* the fine sliders */
    slider2(idioma::tr("Tono local"), "local_tone", tone, idioma::tr("Cuánto cambia el modelo la luz y el contraste de cada zona."));
    slider2(idioma::tr("Estructura local"), "local_structure", structure, idioma::tr("Cuánto detalle y relieve añade el modelo."));
    more.on = false;

    Hud::ItemPanel sty;
    sty.tipo = Hud::ItemPanel::Opciones, sty.rotulo = idioma::tr("Estilo");
    sty.opciones = {idioma::tr("Predeterminado"), idioma::tr("Natural"), idioma::tr("Cinematográfico")};
    sty.elegido = std::max(0, std::min(2, (int)nfctl::number(value("style"), 0.0f)));
    mine(sty, "style");
    fit(sty);
    pon(sty, "efx:nf:style" + tail);

    more.on = true;   /* the finishing touches and the cost */
    Hud::ItemPanel cas;
    cas.tipo = Hud::ItemPanel::Deslizador, cas.rotulo = idioma::tr("Nitidez");
    cas.frac = std::max(0.0f, std::min(1.0f, nfctl::number(value("sharpen_cas"), 0.0f)));
    cas.textoFraccion = neuralFraction1, cas.valorTexto = neuralFraction1(cas.frac), cas.fracDefecto = 0.0f;
    mine(cas, "sharpen_cas");
    pon(cas, "efx:nf:sharpen_cas" + tail);
    slider2(idioma::tr("Claridad"), "clarity_strength", nfctl::number(value("clarity_strength"), 0.0f), idioma::tr("Contraste de los tonos medios sobre el fotograma terminado."));

    Hud::ItemPanel res;
    res.tipo = Hud::ItemPanel::Opciones, res.rotulo = idioma::tr("Resolución del modelo");
    res.opciones = {idioma::tr("Completa"), idioma::tr("Calidad"), idioma::tr("Equilibrada"), idioma::tr("Rendimiento"), idioma::tr("Ultra rendimiento")};
    res.ayuda = idioma::tr("A qué parte del fotograma trabaja el modelo. Antes de DLSS conviene Completa: más pequeña casi no añade detalle. Después de DLSS, bajarla ahorra mucho.");
    res.elegido = nfctl::scaleOf(nfctl::number(value(placement >= 2 ? "working_scale" : "preupscale_scale"), 1.0f));
    fit(res, true);   /* five long names: beside its label it does not fit in half the page either */
    pon(res, "efx:nf:scale" + tail);   /* (3.2) under «Más» */

    Hud::ItemPanel pa;
    pa.tipo = Hud::ItemPanel::Opciones, pa.rotulo = idioma::tr("Pases del modelo");
    pa.opciones = {"1", "2", "3"};
    pa.ayuda = idioma::tr("Cuántas veces seguidas pasa el modelo por cada fotograma. Cada pase cuesta lo que el primero.");
    pa.elegido = std::max(1, std::min(3, (int)nfctl::number(value("passes"), 1.0f))) - 1;
    mine(pa, "passes");
    more.on = false;   /* the count in sight, under the look */
    pon(pa, "efx:nf:passes" + tail);
    if (pa.elegido > 0) {
      auto blend = passFeedbackSlider(nfctl::number(value("pass_feedback"), 0.15f));
      blend.fracDefecto = 0.15f;
      mine(blend, "pass_feedback");
      pon(blend, "efx:nf:pass_feedback" + tail);
    }
    /* (3.2) no «Modelo cada»: what Neural Forge has saved stays */
  }
  more.on = true;   /* from here on, everything is under «Más» */
  side(2);
  const auto toggle = [&](const char *label, const char *name, const char *help) {
    Hud::ItemPanel t;
    t.tipo = Hud::ItemPanel::Interruptor, t.rotulo = label, t.valor = on(name);
    if (help) t.ayuda = help;
    mine(t, name);
    pon(t, std::string("efx:nf:") + name + tail);
  };
  if (!ours && !cli.empty()) {
    /* (2.7.0) seven switches that are set once: folded until asked for, and the header says how many are on */
    static const char *const kMasks[7] = {"auto_mask", "mask_sky", "mask_dark", "mask_motion", "hud_detect", "ghost_guard", "hold_frame"};
    int lit = 0;
    for (const char *name : kMasks) lit += on(name) ? 1 : 0;
    Hud::ItemPanel sm;
    sm.tipo = Hud::ItemPanel::Seccion, sm.rotulo = idioma::tr("MÁSCARAS Y ESTELAS"), sm.plegable = true;
    sm.valor = seccionesAbiertas().count("efx-nf-masks") > 0;
    sm.nota = std::to_string(lit) + " / 7";
    pon(sm, "plegar:efx-nf-masks");
    if (sm.valor) {
      toggle(idioma::tr("Máscara automática"), "auto_mask", idioma::tr("El modelo decide dónde actuar menos, como en el programa de NVIDIA."));
      toggle(idioma::tr("Conservar el cielo del juego"), "mask_sky", nullptr);
      toggle(idioma::tr("Menos en las zonas oscuras"), "mask_dark", nullptr);
      toggle(idioma::tr("Menos en lo que se mueve rápido"), "mask_motion", nullptr);
      toggle(idioma::tr("Buscar el HUD"), "hud_detect", idioma::tr("En el fotograma terminado, deja sin tocar lo que parece HUD. Puede tomar por HUD un arma en primera persona."));
      toggle(idioma::tr("Guarda contra estelas"), "ghost_guard", idioma::tr("Después de DLSS y en el fotograma terminado: no reutiliza el cambio donde la imagen se movió."));
      toggle(idioma::tr("Retener el fotograma"), "hold_frame", idioma::tr("Después de DLSS: cada fotograma espera su propio cambio. Sin estela, con más latencia."));
    }
  }
  if (ours || !cli.empty()) {
    /* Keep the legacy renderer’s line in diagnostics. SpatialHub exposes comparison above More. */
    const auto diag = [&](Hud::ItemPanel it, const std::string &id) { more.diag.push_back({std::move(it), id}); };
    /* (2.7.0) one line for everything (the headers of neural_plugin_ctl.h and neural_forge_ctl.h). Rodolfo: «revisa que
       funcione y que esté enlazada con los gatillos, para que se aplique junto con nuestros efectos» */
    Hud::ItemPanel ln;
    ln.tipo = Hud::ItemPanel::Interruptor, ln.rotulo = idioma::tr("Comparar modelos"), ln.valor = neuralLineChosen();
    ln.ayuda = idioma::tr("Con el panel sobre el juego, la raya que mueven los gatillos deja a su izquierda la imagen sin modelo ni efectos y a su derecha con todo. Al cerrar el panel se quita sola.");
    if (ours) more.comparison.push_back({ln,"efx:nf:line" + tail});
    else diag(ln, "efx:nf:line" + tail);
    if (ours) {
      /* (2.7.5) the line's other side: the picture as it came, or the edit of another model, on either side (2.7.11); each runs only
         on its side of the line, with the page's look (3.0.32, neural_compare.h) */
      neuralCompareRows([&](Hud::ItemPanel it, const std::string &id) { more.comparison.push_back({std::move(it),id}); }, fit, neuralLineChosen(), own.model, own.compareModel, own.compareSwap, "efx:nf:own_compare", tail, specificGame && own.own,
                        conflictWhy(nconf.second, optconflict::kCompareModel));
    }
    if (!ours) {
      /* (2.7.0) MEASURED in Raji (neural_forge_ctl.h): Neural Forge paints its compare only where it pastes its edit over the
         presented frame. Said here, as the line reaches its channel and nothing is seen in a hold */
      const bool finished = doing.acting == nfctl::Acting::NoGame ? placement == 3 : doing.acting == nfctl::Acting::FinishedFrame;
      const bool paints = doing.acting == nfctl::Acting::NoGame ? finished : nfctl::comparePaints(doing);
      if (!paints) {
        Hud::ItemPanel no;
        no.tipo = Hud::ItemPanel::Info, no.rotulo = idioma::tr("Neural Forge solo compara sobre el fotograma terminado");
        no.nota = finished ? idioma::tr("En este juego ahora no lo está pintando: su imagen sale sin tocar.")
                           : idioma::tr("Antes o después de DLSS escribe dentro de DLSS: no queda imagen sin modelo.");
        no.ayuda = idioma::tr("Medido en Raji: con el modelo antes o después de DLSS, su comparación llega a Neural Forge y la imagen no cambia. Elige «Dónde actúa: Fotograma terminado» para verla, o usa el renderizado de SpatialHub, que sí parte la imagen antes y después de DLSS.");
        diag(no, "");
      }
    }
  }
  /* (2.7.0) named profiles of what this page shows (neural_profiles.h): the drop-down and the field are in sight (filasPerfilesNeural);
     here, under «Más», renaming and deleting them and the plugin's own looks */
  if (ours || !cli.empty()) filasPerfilesNeuralMas(pon, specificGame ? app : std::string(), ours);
  /* (3.2) no «MODELOS» list and no NVIDIA notices: the page's model is in sight (ours) and says something only when it cannot be used;
     Neural Forge's extraction, only when it is missing (under its switch) */
}
/* (3.1.2) a neural page: its rows, and «Más» at its foot */
template <class Pon, class Side> static void filasNeural(const std::string &app, bool specificGame, bool narrow, Pon &&pon, Side &&side) {
  NeuralMore more;
  filasNeuralPagina(app, specificGame, narrow, pon, side, more);
  more.on = false;
  side(0);
  ponMas(more, pon, side, narrow);
}

/* (2.6.22) a click in RENDERIZADO NEURONAL: one change sent to Neural Forge, which checks it. `que` = «name:app» (app empty =
   all the games) */
/* (2.7.0) a named profile put back over a page (neural_profiles.h). Ours: its settings file, which the running game reads
   within a second. Neural Forge's: one change per setting that differs, through its command line, live in the game that
   runs as any other change of the section (nfctl::change) */
static bool loadNeuralProfile(const std::string &game, const std::string &owner, const std::string &name, std::string *aviso) {
  const bool ours = neuralPageIsOurs(game), shipped = owner == neuralprofiles::kBuiltin;
  if (!ours && forgeBlockedForGame(game)) {
    if (aviso) *aviso = forgeRouteReason(game);
    return false;
  }
  neuralprofiles::Values profile;
  bool found = false;
  if (shipped) {   /* (2.7.5) one the plugin comes with, from its own folder: ours only */
    if (ours)
      for (const neuralprofiles::Builtin &b : neuralprofiles::builtins(neuralown::profilesDir()))
        if (b.name == name) {
          profile = b.values, found = true;
          break;
        }
  } else {
    found = neuralprofiles::load(ours ? neuralprofiles::kOurs : neuralprofiles::kForge, owner, name, &profile);
  }
  const std::string shown = shipped ? std::string(idioma::tr(name.c_str())) : name;
  if (!found) {
    if (aviso) *aviso = idioma::trf("no se pudo: {}", {shown});
    return false;
  }
  if (ours) {
    neuralown::Settings s = neuralOwnSettings(game);
    const auto previous = s;
    neuralown::wear(s, profile);
    if (shipped || std::none_of(profile.begin(),profile.end(),[](const auto &kv) { return kv.first == "model"; }))
      s.model = previous.model;
    if (neuralmodel::effectiveName(previous.model) != neuralmodel::effectiveName(s.model) &&
        !neuralslots::remember(false,game,previous,aviso)) return false;
    s.compare = false;   /* (2.7.1) a profile saved with 2.7.0's compare does not bring a permanent split back */
    std::string why;
    if (!neuralown::write(game, s, &why) || !wearNeuralFovea(game, profile, &why)) {
      if (aviso) *aviso = idioma::trf("No se pudo guardar: {}", {why});
      return false;
    }
  } else {
    const nfctl::Saved saved = neuralNfSaved(game);
    /* (2.7.1) a game opened without Neural Forge has none to take it live */
    const bool running = !neuralForgeNotInRunningGame(game) && (game.empty() ? !g_juegoDelPanel.empty() || neuralNfStatus().alive : game == g_juegoDelPanel);
    const bool sinkRoute = forgeRouteForGame(game).sink;
    for (const auto &[k, v] : neuralprofiles::forgeChanges(profile, [&](const std::string &key) { return saved.value(key); })) {
      /* (3.5.6) on the two-GPU route the placement and the second card's present belong to the route, not to a profile */
      if (sinkRoute && (k == "placement" || k == "second_gpu_present")) continue;
      /* its files keep the placement as a number and its command line takes it as a word */
      const std::string value = k == "placement" ? std::string(nfctl::placementWord(nfctl::placementOf(v))) : v;
      const nfctl::Done done = nfctl::change(game, k, value, running);
      std::printf("[neural-forge] profile «%s»: %s=%s %s\n", name.c_str(), k.c_str(), value.c_str(), done.ok ? (done.live ? "saved, and live" : "saved") : ("refused: " + done.why).c_str());
      std::fflush(stdout);
      if (!done.ok) {
        if (aviso) *aviso = idioma::trf("Neural Forge no lo aceptó: {}", {done.why});
        return false;
      }
    }
  }
  if (aviso) *aviso = idioma::trf("perfil «{}» puesto", {shown});
  return true;
}

/* (2.7.3) THE HAND-OVER, ON ITS OWN THREAD (neural_switch.h): `toOurs` or Neural Forge, in the game `plugin` runs in. It blocks for 0.2 to
   0.7 s, and up to 4 s when it fails, so the panel starts it and goes on: the rows say «Cambiando…» (g_neuralSwitchBusy) and, when it ends,
   takeNeuralNotice gives the notice. `allGames`: the page was everybody's (and the game has no section of its own): what it chose is
   written in the default section, so that the next games open as chosen, and not in a section of the game's. Returns true when it
   started (or one was already running) */
static bool neuralHandOver(bool toOurs, const neuralswitch::Plugin &plugin, bool allGames, std::string *aviso) {
  if (!toOurs && forgeBlockedForGame(plugin.app)) {
    if (aviso) *aviso = forgeRouteReason(plugin.app);
    return false;
  }
  /* (3.5.6) Neural Forge reads its two-GPU route once per process: a game opened without it needs to be opened again */
  if (!toOurs && forgeRouteForGame(plugin.app).sink && !neuralswitch::canSwitchLive(plugin, true)) {
    if (aviso) *aviso = idioma::tr("Reinicia el juego para cambiar a Neural Forge con dos GPU.");
    return false;
  }
  if (g_neuralSwitchBusy.exchange(true)) {
    if (aviso) *aviso = idioma::tr("Se está cambiando entre Neural Forge y SpatialHub: espera un momento");
    return true;
  }
  g_neuralSwitchTarget.store(toOurs ? 1 : 0);
  {
    std::lock_guard<std::mutex> lock(g_neuralHandOver.mutex);
    g_neuralHandOver.finished = false;
  }
  std::printf("[neural-switch] to %s in game %s\n", toOurs ? "SpatialHub's renderer" : "Neural Forge", plugin.app.c_str());
  std::fflush(stdout);
  std::thread([toOurs, plugin, allGames] {
    const neuralswitch::Done done = toOurs ? neuralswitch::toOurs(plugin, 4.0, allGames) : neuralswitch::toForge(plugin, 4.0, allGames);
    std::printf("[neural-switch] %s (%.2f s)%s%s\n", done.ok ? "done" : "not done", done.seconds, done.ok ? "" : ": ", done.why.c_str());
    std::fflush(stdout);
    {
      std::lock_guard<std::mutex> lock(g_neuralHandOver.mutex);
      g_neuralHandOver.toOurs = toOurs, g_neuralHandOver.done = done, g_neuralHandOver.finished = true;
    }
    g_neuralSwitchGeneration.fetch_add(1);
    g_neuralSwitchBusy.store(false, std::memory_order_release);
  }).detach();
  if (aviso) *aviso = idioma::tr("Cambiando…");
  return true;
}
/* the other renderer takes over in the game under the panel that has both loaded; false when there is none */
static bool neuralToggleNow(std::string *aviso) {
  if (!forgepresence::available()) return false;
  const NeuralGameNow now = neuralGameNow();
  if (!now.both()) {
    if (aviso) *aviso = idioma::tr("No hay un juego abierto con Neural Forge y SpatialHub cargados los dos");
    return false;
  }
  return neuralHandOver(now.acting != neuralswitch::Who::Ours, now.plugin, false, aviso);
}
bool neuralToggle(std::string *notice) {
  if (!neuralGameNow().both() && !g_neuralSwitchBusy.load()) return false;   /* nothing to alternate here: the key is not ours */
  return neuralToggleNow(notice);
}
bool neuralSwitching() { return g_neuralSwitchBusy.load(std::memory_order_acquire); }
bool takeNeuralNotice(std::string *notice) {
  std::lock_guard<std::mutex> lock(g_neuralHandOver.mutex);
  if (!g_neuralHandOver.finished) return false;
  g_neuralHandOver.finished = false;
  const neuralswitch::Done &d = g_neuralHandOver.done;
  if (!notice) return true;
  if (d.ok) {
    *notice = idioma::tr(g_neuralHandOver.toOurs ? "Ahora corre en SpatialHub" : "Ahora corre en Neural Forge");
  } else {
    /* the fixed outcomes in our words; Neural Forge's own words and the paths as they come */
    const std::string why = d.why == neuralswitch::kWhyNoGame ? std::string(idioma::tr("no hay un juego abierto con el renderizado de SpatialHub"))
                            : d.why == neuralswitch::kWhyForgeStaysOn
                                ? std::string(idioma::tr("Neural Forge no dijo que su modelo está apagado y parado: el de SpatialHub sigue apagado"))
                            : d.why == neuralswitch::kWhyOursStaysOn
                                ? std::string(idioma::tr("el renderizado de SpatialHub no dijo que dejó de actuar: Neural Forge sigue apagado"))
                                : d.why;
    *notice = idioma::trf("No se pudo cambiar: {}", {why});
  }
  return true;
}

static bool aplicarNeural(const std::string &que, int sub, float frac, bool soltado, std::string *aviso) {
  for (const std::string prefix : {"own_", "nv_"}) {
    const std::string tabs = prefix + "model_tabs:";
    if (que.rfind(tabs, 0) != 0) continue;
    if (sub != 0 && sub != 1) return false;
    const std::string scope = que.substr(tabs.size());
    const auto current = prefix == "own_" ? neuralOwnSettings(scope).model : neuralviewer::read(scope).model;
    const auto all = neuralModelChoices(current);
    const int at = neuralModelIndex(all, sub == 0 ? "neural-re-detailer" : "official");
    if (at < 0 || !all[at].usable) {
      if (aviso) *aviso = modelTabs(current).ayudas[sub];
      return false;
    }
    return aplicarNeural(prefix + "model:" + scope, at, frac, soltado, aviso);
  }
  for (const std::string prefix : {"own_", "nv_"})
    if (que.rfind(prefix + "shared_model:", 0) == 0)
      return aplicarNeural(prefix + "model:" + que.substr(prefix.size() + 13), sub, frac, soltado, aviso);
  /* (3.1) a later pass's page opened («…pass_page2», «…pass_page3») or left («…pass_page0»); only the panel changes */
  if (que.rfind("own_pass_page", 0) == 0 || que.rfind("nv_pass_page", 0) == 0) {
    const bool viewer = que[0] == 'n';
    const size_t at = viewer ? 12 : 13;
    if (que.size() < at + 2 || que[at + 1] != ':') return false;
    const int page = que[at] - '0';
    if (page < 0 || page > 3) return false;
    g_neuralPassPage = page;
    g_neuralPassScope = page ? (viewer ? "nv:" : "own:") + que.substr(at + 2) : std::string();
    return true;
  }
  /* (2.7.3) while the hand-over runs, nfctl's state is that thread's: nothing is sent to Neural Forge now (only serve.conf's rows pass) */
  if (g_neuralSwitchBusy.load(std::memory_order_acquire) && que.rfind("copy_install:", 0) != 0 && que.rfind("line:", 0) != 0 &&
      que.rfind("live_switch:", 0) != 0 && que.rfind("alternar:", 0) != 0) {
    if (aviso) *aviso = idioma::tr("Se está cambiando entre Neural Forge y SpatialHub: espera un momento");
    return false;
  }
  if (que.rfind("perfil_elegir|", 0) == 0) {   /* (3.1.2) the picker at the top of the page: option `sub` of neuralPicks, loaded */
    const std::string game = que.substr(14);
    const std::vector<neuralprofiles::Pick> all = visibleNeuralProfiles(game);
    if (sub < 0 || (size_t)sub >= all.size()) return false;
    return aplicarNeural("perfil|" + game + "|" + all[(size_t)sub].owner + "|" + all[(size_t)sub].name, 0, frac, soltado, aviso);
  }
  if (que.rfind("perfil_ren|", 0) == 0) {   /* (3.1.2) «perfil_ren|page|owner|name» under «Más»: rename it (sub 0), or its cross (sub 3) */
    const std::string rest = que.substr(11);
    if (sub == 3) return aplicarNeural("perfil|" + rest, 3, frac, soltado, aviso);
    if (sub != 0) return false;
    const size_t a = rest.find('|'), b = a == std::string::npos ? a : rest.find('|', a + 1);
    if (b == std::string::npos) return false;
    g_perfilBorrar.clear();
    g_edit = Edicion{};
    g_edit.id = "integ:perfil_neural_ren:" + rest, g_edit.texto = rest.substr(b + 1), g_edit.cursor = g_edit.texto.size(), g_edit.todo = true;
    if (aviso) *aviso = idioma::tr("escribe el nombre nuevo y pulsa Intro (Esc lo deja como estaba)");
    return true;
  }
  if (que.rfind("perfil|", 0) == 0) {   /* (2.7.0) «perfil|page's game|owner|name»: load it, or (its cross, twice) delete it */
    const size_t a = que.find('|', 7), b = a == std::string::npos ? a : que.find('|', a + 1);
    if (b == std::string::npos) return false;
    const std::string game = que.substr(7, a - 7), owner = que.substr(a + 1, b - a - 1), n = que.substr(b + 1);
    const bool viewerPage = !game.empty() && game[0] == '@';   /* (2.7.5) a page of the viewer's own pass: «@section» */
    if (sub == 3) {
      if (owner == neuralprofiles::kBuiltin) return false;        /* (2.7.5) the plugin's own are not the panel's to delete */
      if (owner != (viewerPage ? neuralViewerOwner(game.substr(1)) : neuralprofiles::ownerOf(game))) return false;   /* the ones for all games are deleted on their own page */
      const char *backend = viewerPage ? neuralprofiles::kViewer : neuralPageIsOurs(game) ? neuralprofiles::kOurs : neuralprofiles::kForge;
      const std::string mark = std::string("neural|") + backend + "|" + owner + "|" + n;
      const long nowB = (long)std::time(nullptr);
      if (g_perfilBorrar != mark || nowB >= g_perfilBorrarHasta) {
        g_perfilBorrar = mark, g_perfilBorrarHasta = nowB + 12;
        if (aviso) *aviso = idioma::trf("¿Borrar el perfil «{}»? Pica el aspa otra vez", {n});
        return true;
      }
      g_perfilBorrar.clear(), g_perfilBorrarHasta = 0;
      const bool done = neuralprofiles::remove(backend, owner, n);
      if (aviso) *aviso = done ? idioma::trf("perfil «{}» borrado", {n}) : std::string(idioma::tr("no se pudo borrar"));
      return true;
    }
    g_perfilBorrar.clear();
    if (viewerPage) {
      neuralprofiles::Values profile;
      neuralviewer::Settings v = neuralviewer::read(game.substr(1));
      std::string why;
      bool found = false;
      const bool shipped = owner == neuralprofiles::kBuiltin;   /* (2.7.5) the plugin's own look: the page keeps its resolution and history */
      if (shipped) {
        for (const neuralprofiles::Builtin &b : neuralprofiles::builtins(neuralown::profilesDir()))
          if (b.name == n) profile = b.values, found = true;
      } else {
        found = neuralprofiles::load(neuralprofiles::kViewer, owner, n, &profile);
      }
      if (!found) {
        if (aviso) *aviso = idioma::trf("no se pudo: {}", {n});
        return false;
      }
      const auto previous = v;
      neuralviewer::wear(v, profile, shipped);
      if (std::none_of(profile.begin(),profile.end(),[](const auto &kv) { return kv.first == "model"; }))
        v.model = previous.model;
      if (neuralmodel::effectiveName(previous.model) != neuralmodel::effectiveName(v.model) &&
          !neuralslots::remember(true,game.substr(1),previous,aviso)) return false;
      if (!neuralviewer::write(game.substr(1), v, &why) || !wearNeuralFovea(game, profile, &why)) {
        if (aviso) *aviso = idioma::trf("No se pudo guardar: {}", {why});
        return false;
      }
      if (aviso) *aviso = idioma::trf("perfil «{}» puesto", {n});
      return true;
    }
    return loadNeuralProfile(game, owner, n, aviso);
  }
  const size_t colon = que.find(':');
  if (colon == std::string::npos) return false;
  const std::string name = que.substr(0, colon), game = que.substr(colon + 1);
  if (name == "donde_local") {
    if (sub < 0 || sub > 1 || forgepresence::available()) return false;
    return aplicarNeural("donde:" + game, sub + 1, frac, soltado, aviso);
  }
  if ((name == "game_render_ours" || name == "game_render_viewer") &&
      (!game.empty() || (name == "game_render_ours" && !forgepresence::available()))) {
    const bool viewer = name == "game_render_viewer";
    std::string original, err;
    if (!neuralown::readFile(neuralown::configPath(), &original) && errno != ENOENT) {
      if (aviso) *aviso = idioma::trf("No se pudo guardar: {}", {std::strerror(errno)});
      return false;
    }
    auto own = neuralown::parse(original, game);
    std::string text = original;
    bool enabled;
    if (viewer) {
      const std::string section = neuralViewerSection(game);
      auto settings = neuralviewer::parse(original, section);
      enabled = !settings.enabled;
      if (const std::string why = enabled ? neuralViewerCannot() : std::string(); !why.empty()) {
        if (aviso) *aviso = idioma::trf("No se puede encender en el visor: {}", {why});
        return false;
      }
      settings.enabled = enabled;
      text = neuralviewer::withSection(text, section, settings);
    } else {
      enabled = !own.enabled;
      if (enabled && !integ::effectsViewerOnly(integ::cargar(), game)) {
        const std::string why = neuralRefusal(game, optconflict::kNeuralOurs);
        if (!why.empty()) {
          if (aviso) *aviso = why;
          return false;
        }
      }
      own.enabled = enabled;
      if (enabled) own.forge = false;
    }
    own.pausedRoute = enabled ? "" : viewer ? "viewer" : "game";
    const bool ok = neuralown::writeWhole(neuralown::withSection(text, game, own), &err);
    if (aviso) *aviso = ok ? idioma::tr(enabled ? "Renderizado neuronal encendido" : "Renderizado neuronal apagado")
                           : idioma::trf("No se pudo guardar: {}", {err});
    return ok;
  }
  if (name == "copy_install") {   /* (2.7.0) how to install SpatialHub's plugin: copied, never run from here */
    std::string err;
    if (copiarAlPortapapeles(neuralown::kInstallCommand, &err)) {
      g_neuralCopiedUntil = monotonicSeconds() + 2.5;
      if (aviso) *aviso = idioma::tr("copiada: pégala en una terminal y vuelve a abrir el panel");
    } else if (aviso) {
      *aviso = idioma::trf("no se pudo copiar ({}): escríbelo a mano", {err});
    }
    return true;
  }
  if (name == "line") {   /* (2.7.0) the preview's line divides the model too, or only the effects (serve.conf) */
    std::string err;
    const bool now = !neuralLineChosen();
    if (!ajuste::fijarEnServeConf("neural_compare_line", now ? "si" : "no", &err)) {
      if (aviso) *aviso = idioma::trf("no se pudo guardar: {}", {err});
      return false;
    }
    g_neuralLineLooked = -10.0;
    return true;
  }
  if (name == "live_switch") {   /* (2.7.3) both renderers go in a game, one acting at a time (serve.conf; the launcher reads it) */
    std::string err;
    const bool now = !neuralLiveSwitchChosen();
    if (!ajuste::fijarEnServeConf("neural_live_switch", now ? "si" : "no", &err)) {
      if (aviso) *aviso = idioma::trf("no se pudo guardar: {}", {err});
      return false;
    }
    if (aviso) *aviso = idioma::tr("Se aplica al volver a abrir el juego");
    return true;
  }
  if (name == "alternar") return neuralToggleNow(aviso);   /* (2.7.3) the A/B row: the other renderer takes over in the game that runs */
  /* (2.7.5) the plugin's own models (neural_models.h): `game` is what the row names (a path, a model's name, a list entry). One job at a
     time, in a process of its own; its end is told by neuralModelsTick */
  if (name.rfind("model_", 0) == 0) {
    const std::string &subject = game;
    if (name == "model_link") {   /* the page of a model of the list: copied, never opened from here */
      for (const neuralmodels::Entry &e : neuralmodels::state().index)
        if (e.id == subject && !e.page.empty()) {
          std::string err;
          if (copiarAlPortapapeles(e.page, &err)) {
            if (aviso) *aviso = idioma::trf("copiado: {}", {e.page});
          } else if (aviso) {
            *aviso = idioma::trf("no se pudo copiar ({}): escríbelo a mano", {err});
          }
          return true;
        }
      return false;
    }
    if (neuralmodels::busy()) {
      if (aviso) *aviso = idioma::tr("Ya hay un modelo en marcha: espera un momento");
      return false;
    }
    std::vector<std::string> args;
    if (name == "model_import") {
      if (subject.empty() || subject[0] != '/') return false;
      args = {"import", subject};
    } else if (name == "model_download") {
      args = {"download", subject};
      /* (2.7.7) one click: the notice and its author's terms are under the row before it is pressed, and the button says that pressing
         it accepts them («Acepto: descargar»). An installed one is not fetched again: removed, it can be */
      for (const neuralmodels::Entry &e : neuralmodels::state().index) {
        if (e.id != subject) continue;
        for (const neuralmodels::Model &m : neuralmodels::state().models)
          if (m.installed && m.name == e.name) {
            if (aviso) *aviso = idioma::tr("Ya está instalado: elígelo en «Modelo»");
            return false;
          }
        if (e.notice) args.push_back("--accept");
      }
      g_modelOutcome.erase(subject);
    } else if (name == "model_remove") {
      /* two clicks, as a profile's cross: the first arms it for twelve seconds. The official extraction asks harder */
      const std::string mark = "neural|model|" + subject;
      const long nowB = (long)std::time(nullptr);
      if (g_perfilBorrar != mark || nowB >= g_perfilBorrarHasta) {
        g_perfilBorrar = mark, g_perfilBorrarHasta = nowB + 12;
        if (aviso)
          *aviso = subject == "official" ? std::string(idioma::tr("¿Borrar la extracción oficial? La red no tendrá modelo hasta extraerlo otra vez. Pica otra vez"))
                                         : idioma::trf("¿Borrar el modelo «{}»? Pica otra vez", {subject});
        return true;
      }
      g_perfilBorrar.clear(), g_perfilBorrarHasta = 0;
      args = {"remove", subject};
      if (subject == "official") args.push_back("--yes");
    } else {
      return false;
    }
    std::string err;
    if (!neuralmodels::startJob(name.substr(6), subject, args, &err)) {
      if (aviso) *aviso = idioma::trf("no se pudo: {}", {err});
      return false;
    }
    if (aviso) *aviso = name == "model_import" ? idioma::tr("Importando…") : name == "model_download" ? idioma::tr("Descargando…") : idioma::tr("Borrando…");
    return true;
  }
  if (name == "fov_contrast") {
    if (game.rfind("sec:", 0) != 0) return false;
    const std::string section = game.substr(4);
    if (!neuralviewer::viewerSection(section)) return false;
    const neuralviewer::Settings s = neuralviewer::read(section);
    if (!s.contrast) {
      const std::string blocked = neuralContrastBlocked(s, foveaSettings(game));
      if (!blocked.empty()) {
        if (aviso) *aviso = blocked;
        return false;
      }
    }
    std::string why;
    if (neuralviewer::togglePreference(section, neuralviewer::kContrastKey, &why)) return true;
    if (aviso) *aviso = idioma::trf("No se pudo guardar: {}", {why});
    return false;
  }
  /* (2.7.9) «Detalle donde miras»: one choice for every game and the viewer, this monitor's size apart (neural_fovea.h) */
  if (name.rfind("fov_", 0) == 0) {
    const std::string &scope = game;   /* the page's: every game, one game, or a page of the viewer */
    neuralfovea::Settings f = foveaSettings(scope);
    if (name == "fov_on") f.on = !f.on;
    else if (name == "fov_follow3" || name == "fov_follow2") {
      if (sub < neuralfovea::Depth || sub > (name == "fov_follow3" ? neuralfovea::Head : neuralfovea::Middle)) return false;
      f.follow = sub;
    } else if (name == "fov_size") {   /* «Ligero», «Moderado», «Intenso»: the large, medium and small area */
      if (sub < 0 || sub > 2) return false;
      f.size = 2 - sub;
    } else if (name == "fov_scale") {
      if (!soltado) return false;
      f.scale = std::round((0.5f + 1.5f * std::max(0.0f, std::min(1.0f, frac))) * 20.0f) / 20.0f;
    } else if (name == "fov_recommended") f.scale = 1.0f;
    else if (name == "fov_webcam") f.webcam = !f.webcam;
    else if (name == "fov_webcam_name") {   /* (3.0.22) which webcam, on this monitor */
      const std::vector<Camera::Webcam> cams = Camera::webcams();
      if (sub < 0 || sub >= (int)cams.size()) return false;
      f.webcamName = cams[(size_t)sub].name;
    } else if (name == "fov_contour") {
      if (!soltado) return false;
      f.contour = std::round((0.25f + 0.65f * std::max(0.0f, std::min(1.0f, frac))) * 20.0f) / 20.0f;
    } else if (name == "fov_overlay") f.overlay = !f.overlay;
    else if (name.size() == 10 && name.rfind("fov_cover", 0) == 0 && name[9] >= '1' && name[9] <= '3') {   /* (2.7.23) area or whole */
      if (sub < 0 || sub > 1) return false;
      f.passArea[name[9] - '1'] = sub == 0;
    } else return false;
    std::string why;
    /* a viewer's page never written before starts from its own look (as its switch does), off, before these lines go in */
    if (scope.rfind("sec:", 0) == 0) {
      const std::string section = scope.substr(4);
      const neuralviewer::Settings v = neuralviewer::read(section);
      if (!v.own) {
        neuralviewer::Settings start = neuralviewer::screenOf(section).empty()
                                           ? neuralviewer::starting(neuralViewerContentOf(section), v.reuseEdits)
                                           : neuralviewer::startingOn(neuralViewerContentOf(section), g_neuralScreenW, g_neuralScreenH, v.reuseEdits);
        start.enabled = false;
        neuralviewer::write(section, start);
      }
    }
    if (!neuralfovea::writeScope(scope, f, foveaCamera(f), g_foveaScreen, &why, foveaAspect()) ||
        (name == "fov_overlay" && !neuralfovea::overlayEverywhere(f.overlay, &why))) {
      if (aviso) *aviso = idioma::trf("No se pudo guardar: {}", {why});
      return false;
    }
    return true;
  }
  if (name == "nv_reuse_edits") {
    if (!neuralviewer::viewerSection(game)) return false;
    std::string why;
    if (neuralviewer::togglePreference(game, neuralviewer::kReuseEditsKey, &why)) return true;
    if (aviso) *aviso = idioma::trf("No se pudo guardar: {}", {why});
    return false;
  }
  /* (2.7.5) a row of the viewer's own pass: `game` is its section of the plugin's settings ([desktop], [video], [viewer], [viewer:<id>]),
     which the viewer reads within a second. A section switched on for the first time starts from neuralviewer::starting */
  if (name.rfind("nv_", 0) == 0) {
    const std::string &section = game;
    neuralviewer::Settings v = neuralviewer::read(section);
    if (name == "nv_enabled") {
      if (!v.enabled) {
        const std::string cannot = neuralViewerCannot();
        if (!cannot.empty()) {
          if (aviso) *aviso = idioma::trf("No se puede encender en el visor: {}", {cannot});
          return false;
        }
        if (!v.own)
          v = neuralviewer::screenOf(section).empty() ? neuralviewer::starting(neuralViewerContentOf(section), v.reuseEdits)
                                                      : neuralviewer::startingOn(neuralViewerContentOf(section), g_neuralScreenW, g_neuralScreenH, v.reuseEdits);
      }
      v.enabled = !v.enabled;
    } else if (name == "nv_preset") {
      if (sub < 0 || sub > 4) return false;
      const neuralown::Preset &p = neuralown::kPresets[sub];   /* the four values together, as the plugin takes a `preset` line */
      v.preset = sub, v.intensity = p.intensity, v.tone = p.tone, v.structure = p.structure, v.skin = p.skin;
    } else if (name == "nv_style") {
      if (sub < 0 || sub > 2) return false;
      v.style = sub;
    } else if (name == "nv_intensity" || name == "nv_local_tone" || name == "nv_local_structure") {   /* the preset stays as it was */
      if (!soltado) return false;
      (name == "nv_intensity" ? v.intensity : name == "nv_local_tone" ? v.tone : v.structure) =
          std::round(std::max(0.0f, std::min(1.0f, frac)) * 2.0f * 20.0f) / 20.0f;
    } else if (name == "nv_grade_shadows" || name == "nv_grade_contrast" || name == "nv_grade_saturation" || name == "nv_grade_warmth") {
      if (!soltado) return false;   /* TONO Y COLOR, -1..1 around its centre */
      (name == "nv_grade_shadows" ? v.gradeShadows : name == "nv_grade_contrast" ? v.gradeContrast
                                                    : name == "nv_grade_saturation" ? v.gradeSaturation : v.gradeWarmth) = neuralSigned(frac);
    } else if (name == "nv_color_strength") {   /* 0..1, 1 being all of the model's colour */
      if (!soltado) return false;
      v.colorStrength = std::round(std::max(0.0f, std::min(1.0f, frac)) * 20.0f) / 20.0f;
    } else if (name == "nv_resolution") {
      if (sub < 0 || sub > 4) return false;
      v.modelResolution = neuralown::kResolutions[sub];
    } else if (name == "nv_history") {
      if (sub < 0 || sub > 2) return false;
      v.history = sub;
    } else if (name == "nv_compare_with") {   /* (2.7.11) «Comparar con»: «Original» or another model (neural_compare.h) */
      std::string why;
      if (!neuralCompareOf(sub, neuralCompareChoices(v.model), &v.compareModel, &why)) {
        if (aviso && !why.empty()) *aviso = idioma::trf("No se puede usar: {}", {why});
        return false;
      }
    } else if (name == "nv_compare_swap") {
      v.compareSwap = !v.compareSwap;
    } else if (name == "nv_model") {   /* (2.7.5) this page's model, which the viewer takes within a second */
      std::string chosen, why;
      if (!neuralModelOf(sub, v.model, false, &chosen, &why)) {
        if (aviso && !why.empty()) *aviso = idioma::trf("No se puede usar: {}", {why});
        return false;
      }
      const auto initial = neuralviewer::screenOf(section).empty()
          ? neuralviewer::starting(neuralViewerContentOf(section),v.reuseEdits)
          : neuralviewer::startingOn(neuralViewerContentOf(section),g_neuralScreenW,g_neuralScreenH,v.reuseEdits);
      if (!neuralslots::select(true,section,chosen,v,initial,&why)) {
        if (aviso) *aviso = idioma::trf("No se pudo guardar: {}", {why});
        return false;
      }
    } else if (name == "nv_pass_feedback") {
      if (!soltado) return false;
      v.passFeedback = std::clamp(frac, 0.0f, 1.0f);
    } else if (name == "nv_passes") {   /* (2.7.7) 1, 2 or 3 passes */
      if (sub < 0 || sub > 2) return false;
      v.passes = sub + 1;
    } else if (name.size() > 9 && name.compare(0, 7, "nv_pass") == 0 && (name[7] == '2' || name[7] == '3') && name[8] == '_') {
      /* (3.1) a row of a later pass's page (filasPaseAparte) */
      const int k = name[7] - '1';
      neuralown::Later l = neuralviewer::laterOf(v, k);
      if (editarPaseAparte(l, neuralviewer::firstOf(v), name.substr(9), sub, frac, soltado) != 1) return false;
      neuralviewer::setLater(v, k, l);
    } else if (name == "nv_far") {
      if (!soltado) return false;
      v.farMask = std::round(std::max(0.0f, std::min(1.0f, frac)) * 20.0f) / 20.0f;
    } else {
      return false;
    }
    std::string why;
    /* (2.7.7) the other screens keep their switches: which one runs is decided while the viewers run (neural_viewer_host.h) */
    if (neuralviewer::write(section, v, &why)) return true;
    if (aviso) *aviso = idioma::trf("No se pudo guardar: {}", {why});
    return false;
  }
  /* (2.6.31) SpatialHub's own renderer inside the game: its settings file, read by the layer (neural_plugin_ctl.h). Choosing
     where it runs counts at the game's next launch, or at once in a game that has both loaded (2.7.3); the rest reaches a running
     game within a second */
  if (name == "tarjeta") return setNeuralCard(game, sub, aviso);
  if (name == "donde" || name.rfind("own_", 0) == 0) {
    const bool installed = !neuralown::installedLibrary().empty();
    neuralown::Settings own = neuralOwnSettings(game);
    if (name == "donde") {
      if (integ::effectsViewerOnly(integ::cargar(), game)) {
        if (aviso) *aviso = idioma::tr("Escudo activo. Solo se usa el visor. Si el juego ya estaba abierto, reinícialo.");
        return false;
      }
      if (sub == 0 && !forgepresence::available()) return false;
      if (sub == 0 && forgeBlockedForGame(game)) {
        if (aviso) *aviso = forgeRouteReason(game);
        return false;
      }
      const bool wasPaused = !own.pausedRoute.empty();
      own.pausedRoute.clear();
      if (sub < 0 || sub > 2) return false;
      if (const std::string why = sub == 1 && installed ? neuralRefusal(game, optconflict::kNeuralOurs) : std::string(); !why.empty()) {
        if (aviso) *aviso = why;   /* (3.0.6) our layer and the anticheat (option_conflicts.h) */
        return false;
      }
      /* (2.7.5) «En el visor»: this page's games through the viewer's own pass, with its own section; ours inside the game goes off
         for the page, so that the two are never both chosen. One of the places inside the game takes the viewer's off the same way */
      const std::string viewerSection = neuralViewerSection(game);
      neuralviewer::Settings inViewer = neuralviewer::read(viewerSection);
      if (sub == 2) {
        const std::string cannot = neuralViewerCannot();
        if (!cannot.empty()) {
          if (aviso) *aviso = idioma::trf("No se puede encender en el visor: {}", {cannot});
          return false;
        }
        std::string why;
        if (!inViewer.own && !neuralviewer::read(neuralviewer::kSections[neuralviewer::Game]).own)
          inViewer = neuralviewer::starting(neuralviewer::Game, inViewer.reuseEdits);
        inViewer.enabled = true;
        if (!neuralviewer::write(viewerSection, inViewer, &why)) {
          if (aviso) *aviso = idioma::trf("No se pudo guardar: {}", {why});
          return false;
        }
        if (own.enabled || wasPaused) own.enabled = false, neuralown::write(game, own, &why);   /* whether its plugin is installed now or not */
        if (aviso) *aviso = idioma::tr("En el visor: se aparta mientras algo actúe dentro del juego");
        return true;
      }
      if (sub == 1 && !installed) {           /* (2.7.0) in grey until its plugin is installed: the row under it says how */
        if (aviso) *aviso = idioma::tr("Falta el complemento de SpatialHub: instálalo con la orden de abajo");
        return false;
      }
      if (inViewer.enabled && neuralViewerInstalled()) {
        std::string why;
        inViewer.enabled = false;
        neuralviewer::write(viewerSection, inViewer, &why);
      }
      /* (2.7.3) in the game that runs with both loaded the choice is made now: the hand-over writes it (and the page's, for all games) */
      if (installed && forgepresence::available() && neuralPageSpeaksForGame(game)) {
        const NeuralGameNow now = neuralGameNow();
        if (now.both()) {
          if (now.acting == (sub == 1 ? neuralswitch::Who::Ours : neuralswitch::Who::Forge)) return true;   /* it is acting there already */
          return neuralHandOver(sub == 1, now.plugin, game.empty(), aviso);
        }
      }
      if (!installed || (!wasPaused && own.enabled == (sub == 1) && own.forge == (sub == 0))) return true;
      /* the next launch loads both, and the one chosen here starts (launch_decision.h, neural_switch.h) */
      own.enabled = sub == 1, own.forge = sub == 0;
    } else if (name == "own_resolution") {
      if (sub < 0 || sub > 4) return false;
      own.modelResolution = neuralown::kResolutions[sub];
    } else if (name == "own_pass_feedback") {
      if (!soltado) return false;
      own.passFeedback = std::clamp(frac, 0.0f, 1.0f);
    } else if (name == "own_passes") {
      if (sub < 0 || sub > 2) return false;
      if (const std::string why = sub > 0 && own.passes == 1 ? neuralRefusal(game, optconflict::kExtraPasses) : std::string(); !why.empty()) {
        if (aviso) *aviso = why;   /* (3.0.6) the round trip carries one pass */
        return false;
      }
      own.passes = sub + 1;
    } else if (name.size() > 10 && name.compare(0, 8, "own_pass") == 0 && (name[8] == '2' || name[8] == '3') && name[9] == '_') {
      /* (3.1) a row of a later pass's page (filasPaseAparte) */
      const int k = name[8] - '1';
      neuralown::Later l = neuralown::laterOf(own, k);
      if (editarPaseAparte(l, neuralown::firstOf(own), name.substr(10), sub, frac, soltado) != 1) return false;
      neuralown::setLater(own, k, l);
    } else if (name == "own_history") {
      own.history = !own.history;
    } else if (name == "own_compare_with") {   /* (2.7.11) «Comparar con»: «Original» or another model (neural_compare.h) */
      std::string why;
      const std::string modelBefore = own.compareModel;
      if (!neuralCompareOf(sub, neuralCompareChoices(own.model), &own.compareModel, &why)) {
        if (aviso && !why.empty()) *aviso = idioma::trf("No se puede usar: {}", {why});
        return false;
      }
      if (modelBefore.empty() && !own.compareModel.empty() && neuralLineChosen()) {   /* (3.0.6) another model and the round trip */
        if (const std::string refused = neuralRefusal(game, optconflict::kCompareModel); !refused.empty()) {
          if (aviso) *aviso = refused;
          return false;
        }
      }
    } else if (name == "own_compare_swap") {
      own.compareSwap = !own.compareSwap;
    } else if (name == "own_model" || name == "own_compare_model") {   /* (2.7.5) the game's (or the default) model, and the one on the line's other side */
      const bool compare = name == "own_compare_model";
      std::string chosen, why;
      if (!neuralModelOf(sub, compare ? own.compareModel : own.model, compare, &chosen, &why)) {
        if (aviso && !why.empty()) *aviso = idioma::trf("No se puede usar: {}", {why});
        return false;
      }
      if (compare) own.compareModel = chosen;
      else if (!neuralslots::select(false,game,chosen,own,neuralown::Settings{},&why)) {
        if (aviso) *aviso = idioma::trf("No se pudo guardar: {}", {why});
        return false;
      }
    } else if (name == "own_interval") {   /* (2.7.5) the edit cache: 1, 2 or 3 */
      if (sub < 0 || sub > 2) return false;
      own.modelInterval = sub + 1;
    } else if (name == "own_placement") {
      if (sub < 0 || sub > 3) return false;
      own.placement = ownPlacementOfShown(sub);
    } else if (name == "own_preset") {   /* (2.7.5) the four values together, as the plugin takes a `preset` line */
      if (sub < 0 || sub > 4) return false;
      const neuralown::Preset &p = neuralown::kPresets[sub];
      own.preset = sub, own.intensity = p.intensity, own.tone = p.tone, own.structure = p.structure, own.skin = p.skin;
    } else if (name == "own_style") {
      if (sub < 0 || sub > 2) return false;
      own.style = sub;
    } else if (name == "own_intensity" || name == "own_local_tone" || name == "own_local_structure") {   /* (2.7.5) the preset stays as it was */
      if (!soltado) return false;
      (name == "own_intensity" ? own.intensity : name == "own_local_tone" ? own.tone : own.structure) =
          std::round(std::max(0.0f, std::min(1.0f, frac)) * 2.0f * 20.0f) / 20.0f;
    } else if (name == "own_grade_shadows" || name == "own_grade_contrast" || name == "own_grade_saturation" || name == "own_grade_warmth") {
      if (!soltado) return false;   /* (2.7.5) TONO Y COLOR, -1..1 around its centre */
      (name == "own_grade_shadows" ? own.gradeShadows : name == "own_grade_contrast" ? own.gradeContrast
                                                      : name == "own_grade_saturation" ? own.gradeSaturation : own.gradeWarmth) = neuralSigned(frac);
    } else if (name == "own_color_strength") {   /* (2.7.5) 0..1, 1 being all of the model's colour */
      if (!soltado) return false;
      own.colorStrength = std::round(std::max(0.0f, std::min(1.0f, frac)) * 20.0f) / 20.0f;
    } else {
      return false;
    }
    std::string why;
    if (neuralown::write(game, own, &why)) {
      /* (2.7.1) saved, and the game that runs under the panel has not got ours in: it counts when the game is opened again */
      if (aviso && neuralChoiceNeeds(game, own.enabled) == NeuralNeeds::Reopen) *aviso = idioma::tr("Se aplica al volver a abrir el juego");
      return true;
    }
    if (aviso) *aviso = idioma::trf("No se pudo guardar: {}", {why});
    return false;
  }
  if (!forgepresence::available()) return false;
  const nfctl::Saved saved = neuralNfSaved(game);
  std::vector<std::pair<std::string, std::string>> changes;
  const auto flip = [&](const std::string &n) { changes.push_back({n, nfctl::number(saved.value(n), 0.0f) >= 0.5f ? "0" : "1"}); };
  if (name == "placement") {
    if (sub < 0 || sub > 3) return false;
    changes.push_back({"placement", nfctl::placementWord(sub)});
  } else if (name == "network" || name == "style") {
    if (sub < 0 || sub > (name == "network" ? 1 : 2)) return false;
    changes.push_back({name, std::to_string(sub)});
  } else if (name == "passes" || name == "model_interval") {
    if (sub < 0 || sub > (name == "passes" ? 2 : 3)) return false;
    changes.push_back({name, std::to_string(sub + 1)});
  } else if (name == "strength") {
    if (sub < 0 || sub >= (int)nfctl::strengths().size()) return false;
    const nfctl::Strength &s = nfctl::strengths()[sub];
    changes = {{"intensity", nfctl::decimal(s.intensity)}, {"local_tone", nfctl::decimal(s.tone)},
               {"local_structure", nfctl::decimal(s.structure)}, {"skin_structure", nfctl::decimal(s.skin)}};
  } else if (name == "scale") {
    if (sub < 0 || sub >= (int)nfctl::kScales.size()) return false;
    changes = {{"preupscale_scale", nfctl::decimal(nfctl::kScales[sub])}, {"working_scale", nfctl::decimal(nfctl::kScales[sub])}};
  } else if (name == "intensity" || name == "local_tone" || name == "local_structure" || name == "clarity_strength") {
    if (!soltado) return false;
    changes.push_back({name, neuralFraction2(std::max(0.0f, std::min(1.0f, frac)))});
  } else if (name == "sharpen_cas" || name == "pass_feedback") {
    if (!soltado) return false;
    changes.push_back({name, neuralFraction1(std::max(0.0f, std::min(1.0f, frac)))});
  } else if (name == "enabled" || name == "auto_mask" || name == "mask_sky" || name == "mask_dark" || name == "mask_motion" ||
             name == "hud_detect" || name == "ghost_guard" || name == "hold_frame") {
    /* (2.7.3) never both on: where both are loaded and SpatialHub's acts, switching Neural Forge's model on is the hand-over to it */
    if (name == "enabled" && neuralPageSpeaksForGame(game) && nfctl::number(saved.value("enabled"), 0.0f) < 0.5f) {
      const NeuralGameNow now = neuralGameNow();
      if (now.both() && now.acting == neuralswitch::Who::Ours) return neuralHandOver(false, now.plugin, false, aviso);
    }
    flip(name);
  } else {
    return false;
  }
  /* (2.6.31) the game that runs has to take it too (neural_forge_ctl.h, change): in a game's page, when the panel is open
     over that game; in everybody's, when any game runs. And what was sent is logged with its value and whose it is: the
     row's name alone («efx:nf:placement:») read as if nothing had been sent */
  /* (2.7.1) except in a game that was opened without Neural Forge: there is none in it to take it, so it is saved and counts at its
     next opening, and the log does not say «live» */
  if (forgeBlockedForGame(game)) {
    if (aviso) *aviso = forgeRouteReason(game);
    return false;
  }
  /* (3.5.6) on the two-GPU route the finished-frame placement is part of the route: it stays */
  if (forgeRouteForGame(game).sink) {
    for (const auto &[n, v] : changes)
      if (n == "placement" && nfctl::placementOf(v) != 3) {
        if (aviso) *aviso = forgeSinkNote(forgeRouteForGame(game));
        return false;
      }
  }
  const bool notThere = neuralForgeNotInRunningGame(game);
  const bool running = !notThere && (game.empty() ? !g_juegoDelPanel.empty() || neuralNfStatus().alive : game == g_juegoDelPanel);
  bool later = false;
  for (const auto &[n, v] : changes) {
    const nfctl::Done done = nfctl::change(game, n, v, running);
    const std::string whose = game.empty() ? std::string("for all games") : "as game " + game + "'s own";
    std::printf("[neural-forge] %s=%s %s: %s\n", n.c_str(), v.c_str(), whose.c_str(),
                !done.ok ? ("refused: " + done.why).c_str()
                : done.liveOnly ? "saved, and put in the running game's channel alone"
                : done.live ? "saved, and live in the game that runs"
                : running ? "saved, but the running game did not take it" : "saved");
    std::fflush(stdout);
    if (!done.ok) {
      if (aviso) *aviso = idioma::trf("Neural Forge no lo aceptó: {}", {done.why});
      return false;
    }
    later = later || (running && !game.empty() && !done.live);
  }
  if (notThere && aviso) *aviso = idioma::tr("Se aplica al volver a abrir el juego");
  else if (later && aviso) *aviso = idioma::tr("Guardado para este juego. El juego abierto lo toma al volver a abrirlo.");
  return true;
}

/* ---- (2.7.0) one line for everything ---- Rodolfo: «el modo de pantalla dividida con los gatillos sirve bien para los efectos
   del programa, pero para Neural Forge o nuestro modelo no funciona … revisa que funcione y que esté enlazada con los gatillos,
   para que se aplique junto con nuestros efectos». With the panel over a game, the viewer paints the game without effects
   left of the preview's line and with them to its right (efectos::pedirVista). The same line now divides the model inside
   the game, at the same place and with the same sides: SpatialHub's own renderer through the file its layer looks at
   (neural_plugin_ctl.h, writeLine), Neural Forge through its channel alone (neural_forge_ctl.h, line), which shows where
   Neural Forge composes its edit. On unless `neural_compare_line = no` (the tab's «COMPARAR»).
   Who renders in the game under the panel, as far as the line goes: 0 nobody, 1 ours, 2 Neural Forge */
static int neuralLineWho() {
  if (g_juegoDelPanel.empty() || g_sobreVideo) return 0;
  /* (2.7.1) ours: chosen for the game, and in it. For a game opened without the plugin the choice only counts next time, and
     what divides the picture now is Neural Forge, if it runs there */
  if (!neuralown::installedLibrary().empty() && neuralown::read(g_juegoDelPanel).enabled && neuralChoiceNeeds(g_juegoDelPanel, true) == NeuralNeeds::Nothing) return 1;
  return !nfctl::cli().empty() && neuralNfStatus().alive && !forgeBlockedForGame(g_juegoDelPanel) ? 2 : 0;
}
/* the line would divide the model now, and something of it would be seen */
static bool neuralLineActs() {
  const int who = neuralLineWho();
  return who != 0 && neuralLineChosen() && (who == 1 || nfctl::comparePaints(nfctl::nowOf(neuralNfStatus())));
}
/* see preferencias.h */
void neuralPreviewLine(bool shown, float split) {
  static bool chosen = true, ownOn = false;
  static float ownAt = -1.0f;
  static double ownWritten = -10.0, forgeSent = -10.0;
  const double now = monotonicSeconds();
  if (now - g_neuralLineLooked >= 1.0) chosen = neuralLineChosen(), g_neuralLineLooked = now;
  const int who = shown && chosen ? neuralLineWho() : 0;
  /* ours: a small file, written when the line moves and once a second (not written for 2.5 s, it stops counting) */
  if (who == 1) {
    if (split != ownAt || now - ownWritten >= 1.0) neuralown::writeLine(split), ownAt = split, ownWritten = now;
    if (!ownOn) std::printf("[neural-plugin] the preview's line divides the model too, at %.3f\n", (double)split), std::fflush(stdout);
    ownOn = true;
  } else if (ownOn) {
    neuralown::dropLine(), ownOn = false, ownAt = -1.0f;
    std::printf("[neural-plugin] the preview's line is gone: the game's own compare again\n"), std::fflush(stdout);
  }
  /* Neural Forge's: each value is a run of its command line, so not at every pixel the line moves. (2.7.3) Not while the hand-over
     between the two runs: its thread has Neural Forge's channel */
  if (!g_neuralSwitchBusy.load(std::memory_order_acquire) && (who == 2 ? now - forgeSent >= 0.15 : !nfctl::lineSent().empty())) {
    const bool was = !nfctl::lineSent().empty();
    if (nfctl::line(g_juegoDelPanel, who == 2, split)) {
      forgeSent = now;
      if (was != (who == 2))
        std::printf("[neural-forge] the preview's line %s\n", who == 2 ? "divides the model too: its wipe in the running game's channel alone" : "is gone: what is saved is back in the channel"),
            std::fflush(stdout);
    }
  }
}

static constexpr efectos::EffectRoute kEffectRoutes[] = {
    efectos::EffectRoute::Inherit, efectos::EffectRoute::Game, efectos::EffectRoute::Viewer};

struct EffectRouteOptions {
  bool hasLayer = false;
  efectos::EffectRoute inherited = efectos::EffectRoute::Viewer;
  std::map<std::string, std::string> gameFiles;
  std::set<std::string> depthEffects;
};

static EffectRouteOptions effectRouteOptions(const std::string &app, const std::map<std::string, std::string> &files) {
  EffectRouteOptions options;
  auto settings = integ::efectivo(integ::cargar(), app);
  if (settings["efectos_juego"] == "1") options.inherited = efectos::EffectRoute::Game;
  settings["efectos_juego"] = "1";
  options.hasLayer = integ::effectsOf(settings).layer != launchdecision::EffectsLayer::None;
  if (options.hasLayer) options.gameFiles = files;
  for (const auto &[name, file] : files)
    if (efectos::usaProfundidad(file)) options.depthEffects.insert(name);
  return options;
}

static EffectRouteOptions activeEffectRoutes(const std::string &app, const efectos::Ajustes &profile) {
  const auto files = efectos::disponibles();
  std::map<std::string, std::string> activeFiles;
  for (const auto &fx : profile.lista)
    if (fx.activo && files.count(fx.nombre)) activeFiles.emplace(fx.nombre, files.at(fx.nombre));
  return effectRouteOptions(app, activeFiles);
}

static std::string effectRouteReason(const efectos::EffectPartition &plan, const EffectRouteOptions &locations) {
  if (plan.issue == efectos::EffectRouteIssue::GameUnavailable &&
      (plan.effect == efectos::kReescalado || fxmodules::viewerModule(plan.effect)))
    return idioma::tr("solo puede ir con el visor");
  if (plan.issue == efectos::EffectRouteIssue::GameUnavailable && locations.hasLayer)
    return idioma::trf("No se encuentra el archivo {}", {plan.effect + ".fx"});
  switch (plan.issue) {
    case efectos::EffectRouteIssue::None: return {};
    case efectos::EffectRouteIssue::GameUnavailable: return idioma::tr("Hace falta vkDaedalus o vkBasalt instalado.");
    case efectos::EffectRouteIssue::ViewerDepth: return idioma::tr("Este efecto requiere la profundidad del visor.");
    case efectos::EffectRouteIssue::ChainOrder:
      return idioma::tr("Para conservar el orden, coloca primero los efectos que van en la tarjeta de render.");
  }
  return {};
}

static Hud::ItemPanel effectRouteRow(const efectos::Ajustes &a, size_t i, const EffectRouteOptions &locations) {
  Hud::ItemPanel where;
  where.tipo = Hud::ItemPanel::Opciones, where.rotulo = idioma::tr("Dónde corre");
  where.opciones = {idioma::tr("Ajuste general"), idioma::tr("Tarjeta de render"), idioma::tr("En el visor")};
  where.elegido = static_cast<int>(a.lista[i].route);
  where.nota = idioma::tr("Se aplica al volver a abrir el juego");
  for (const efectos::EffectRoute route : kEffectRoutes) {
    auto chain = a.lista;
    chain[i].route = route, chain[i].activo = true;
    const auto plan = efectos::partitionEffects(chain, locations.inherited, locations.gameFiles, locations.depthEffects);
    where.estadosOpc.push_back(plan.valid() ? 0 : 2);
    where.ayudas.push_back(plan.valid() && route == efectos::EffectRoute::Game
      ? idioma::tr("La tarjeta de render aplica el efecto cuando se captura la ventana del juego. Con captura directa, se queda en el visor.")
      : effectRouteReason(plan, locations));
  }
  return where;
}


static void filasEfectos(Hud::State &st, std::vector<std::string> &ids, const std::vector<Juego> &juegos) {
  /* (v1.18) in two halves (Rodolfo: «divide the effect space at the bottom half into two parts, in half», «el menu normal
     se queda asi mitad y mitad»): on the left the list's effects with their settings; on the right, adding and the public
     sources. In the column on the left, everything one under the other. (2.2) The full-screen panel always has it there, with
     the preview in the rest of the screen (panel_ajustes.cpp): the two halves are left for the panel in a window */
  const bool previa = st.vistaEfectos && st.marco;
  int lado = 0;
  /* (v1.25) with ShaderBeam's debug view in sight (`vistaHaz`), the column only carries ShaderBeam's part (and the page
     selector, to leave): the rest of the tab keeps quiet */
  const std::string app = g_efectosDe == "*" ? std::string() : g_efectosDe;   /* empty: everybody's */
  const bool specificGame = isGameEffectTarget(app);
  const bool viewerOnly = specificGame && integ::effectsViewerOnly(integ::cargar(), app);
  /* (2.7.0) the two kinds, each in its tab (g_efectosTab). (2.7.5) The videos and the desktop have neural rendering too where the
     plugin's viewer module is installed: pages of their own, with their own settings and profiles, never a game's */
  const bool viewerPage = (app == efectos::kVideos || app == efectos::kDesktop) && neuralViewerInstalled();
  const bool kinds = app.empty() || specificGame || viewerPage;
  const int tab = kinds && g_efectosTab == 1 ? 1 : 0;
  st.subPage = tab, st.vistaNeural = false, st.desktopPreview = false;
  bool callar = previa && st.vistaHaz && g_efectosPagina == 1 && tab == 0;
  std::vector<std::pair<Hud::ItemPanel, std::string>> editorRows;
  auto pon = [&](Hud::ItemPanel it, const std::string &id) {
    if (callar) return;
    if (g_buildingPassEditor) {
      it.passEditorRow = true;
      editorRows.emplace_back(std::move(it), id);
      return;
    }
    if (st.marco && !previa) it.lado = lado;
    st.items.push_back(std::move(it));
    ids.push_back(id);
  };
  const auto withPassEditor = [&](auto &&rows) {
    g_neuralPassShown = false;
    rows();
    if (!g_neuralPassShown) g_neuralPassPage = 0, g_neuralPassScope.clear();
    st.neuralPassEditor = g_neuralPassShown ? g_neuralPassPage : 0;
    for (auto &[item, id] : editorRows) {
      st.items.push_back(std::move(item));
      ids.push_back(std::move(id));
    }
  };
  /* Each context has its own named library. A game's editor can also load shared game profiles. */
  auto profileRows = [&](const std::string &owner, bool own) {
    const std::vector<std::string> nombres = efectos::perfiles(owner);
    const std::string field = own ? "integ:perfil_juego:" + owner : "integ:perfil";
    Hud::ItemPanel sp;
    sp.tipo = Hud::ItemPanel::Seccion;
    sp.rotulo = idioma::tr(own ? "Perfiles de este juego" : app == efectos::kVideos ? "PERFILES DE VÍDEOS" :
          app == efectos::kDesktop ? "PERFILES DEL ESCRITORIO" :
          specificGame ? "Perfiles generales" : "PERFILES DE JUEGOS");
    sp.plegable = !own;
    sp.talCual = own || specificGame;
    sp.nota = nombres.empty() ? std::string(idioma::tr("ninguno guardado")) : std::to_string(nombres.size());
    sp.valor = own || seccionesAbiertas().count("efx-perfiles") > 0 || g_edit.id == field;
    pon(sp, own ? "" : "plegar:efx-perfiles");
    if (sp.valor) {
      const auto row = [&](const std::string &n, bool nested) {
        Hud::ItemPanel b;
        b.tipo = Hud::ItemPanel::Boton, b.rotulo = n, b.nested = nested;
        b.nota = idioma::tr(nested ? "Descargado" : "Pone aquí sus efectos, con sus valores");
        b.valorTexto = idioma::tr("Cargar"), b.valor = true;
        b.borrable = own || !specificGame;
        if (g_perfilBorrar == owner + ":" + n && (long)std::time(nullptr) < g_perfilBorrarHasta) b.valorTexto = idioma::tr("¿Borrar? Pica el aspa otra vez");
        pon(b, std::string(own ? "efx:perfil_juego:" : "efx:perfil:") + n);
      };
      /* (3.2) Rodolfo: «que en Efectos los perfiles descargados no originales estén ocultos en un dropdown». The ones this panel wrote
         (the user's own) in sight; any other (downloaded, copied in) under one fold of their own, closed until asked for */
      std::vector<std::string> fromElsewhere;
      for (const std::string &n : nombres) {
        if (efectos::perfilDelPanel(owner, n)) row(n, false);
        else fromElsewhere.push_back(n);
      }
      if (!fromElsewhere.empty()) {
        const std::string fold = std::string("efx-perfiles-bajados:") + (own ? owner : "comun");
        Hud::ItemPanel dl;
        dl.tipo = Hud::ItemPanel::Seccion, dl.talCual = true, dl.nested = true, dl.plegable = true;
        dl.rotulo = idioma::trf("Perfiles descargados ({})", {std::to_string(fromElsewhere.size())});
        dl.valor = seccionesAbiertas().count(fold) > 0;
        pon(dl, "plegar:" + fold);
        if (dl.valor)
          for (const std::string &n : fromElsewhere) row(n, true);
      }
      if (specificGame && !own) return;
      Hud::ItemPanel tx;
      tx.tipo = Hud::ItemPanel::Texto, tx.rotulo = idioma::tr("Guardar perfil"), tx.nota = idioma::tr("Nombre del perfil");
      tx.ayuda = idioma::tr("Escribe un nombre y pulsa Intro: guarda la lista de efectos y sus valores tal como están");
      if (g_edit.id == field) tx.valorTexto = g_edit.texto, tx.cursor = (int)g_edit.cursor, tx.seleccion = g_edit.todo;
      pon(tx, field);
    }
  };
  /* (2.7.5) the desktop's page: its neural tab has its own layout; its shader tab is a ReShade list like the videos' (the Full 3D
     viewer runs it on the whole desktop, before the weave), with ShaderBeam in «Otros efectos». Before, that tab was ShaderBeam alone
     and «Escritorio · Volver» led to every game's list, which the desktop never runs (Rodolfo toggled NightVision and ASCII there) */
  const bool desktopPage = app == efectos::kDesktop;
  if (desktopPage) {
    st.desktopPreview = true;
    st.vistaNeural = viewerPage && neuralviewer::read(neuralViewerSection(app)).enabled;
  }
  /* (2.7.11) two models on the line (neural_compare.h): its signs say each side's model by name, and nothing else (3.0.32). The viewer's
     pass on its pages and on a game it shows; ours inside the game under the panel */
  st.vistaIzq.clear(), st.vistaDer.clear();
  if (viewerPage || (specificGame && neuralViewerChosen(app))) {
    const neuralviewer::Settings v = neuralviewer::read(neuralViewerSection(app));
    if (v.enabled) neuralCompareSigns(v.model, v.compareModel, v.compareSwap, &st.vistaIzq, &st.vistaDer);
  } else if (neuralLineChosen() && neuralLineWho() == 1) {
    const neuralown::Settings o = neuralown::read(g_juegoDelPanel);
    neuralCompareSigns(o.model, o.compareModel, o.compareSwap, &st.vistaIzq, &st.vistaDer);
  }
  if (desktopPage && viewerPage && tab == 1) {
    callar = false;
    lado = 1;
    st.efectosPuestos = efectos::cargar(efectos::kDesktop).puestos;
    g_hazALaVista = false;
    g_debugOnlyInColumn = false;
    Hud::ItemPanel tabs;
    tabs.tipo = Hud::ItemPanel::Opciones, tabs.tabs = true;
    tabs.opciones = {idioma::tr("Efectos de shader"), idioma::tr("Renderizado neuronal")};
    tabs.elegido = tab;
    pon(tabs, "efx:tab");
    withPassEditor([&] {
      lado = 1;
      Hud::ItemPanel head;
      head.tipo = Hud::ItemPanel::Seccion, head.rotulo = idioma::tr("RENDERIZADO NEURONAL · ESCRITORIO");
      head.nota = idioma::tr(neuralviewer::read(neuralViewerSection(app)).enabled ? "SpatialHub · En el visor" : "apagado");
      pon(head, "");
      filasNeuralVisor(neuralViewerSection(app), previa || !st.marco, true, pon, [&](int half) { lado = half ? half : 1; });
    });
    return;
  }
  /* (2.7.0) its two tabs, first of all: the controller changes them with LB and RB, as Fondos' (panel_ajustes.cpp looks for this
     row at the top) */
  if (kinds) {
    Hud::ItemPanel tabs;
    tabs.tipo = Hud::ItemPanel::Opciones, tabs.tabs = true;
    tabs.opciones = {idioma::tr("Efectos de shader"), idioma::tr("Renderizado neuronal")};
    tabs.elegido = tab;
    pon(tabs, "efx:tab");
  }
  // The viewer's motion policy belongs to the medium, independent of the effect stack and its owner.
  if (tab == 0 && !callar && !desktopPage && !st.sin3D) {
    const bool video = app == efectos::kVideos;
    const std::string scope = video ? "video" : "game";
    parallaxaxes::Settings settings;
    settings.update(ajuste::leerServeConf());
    const auto &policy = video ? settings.video : settings.game;
    Hud::ItemPanel head;
    head.tipo = Hud::ItemPanel::Seccion;
    head.rotulo = idioma::tr("Rendimiento");
    head.nota = idioma::tr(video ? "Vídeos" : "Todos los juegos");
    pon(head, "");
    Hud::ItemPanel axes;
    axes.tipo = Hud::ItemPanel::Opciones;
    axes.rotulo = idioma::tr("Paralaje");
    axes.opciones = {idioma::tr("Apagado"), idioma::tr("Horizontal"), idioma::tr("Ambos ejes")};
    axes.ayudas = {idioma::tr("Conserva el relieve 3D sin mover la escena con la cabeza."),
                   idioma::tr("Solo de lado a lado. Usa el mapa de profundidad activo."),
                   idioma::tr("Añade movimiento vertical con el mapa de profundidad activo.")};
    axes.elegido = (int)policy.axes;
    pon(axes, "efx:parallax:" + scope);
    if (policy.axes != parallaxaxes::Off) {
      Hud::ItemPanel steady;
      steady.tipo = Hud::ItemPanel::Interruptor;
      steady.pildora = true;
      steady.rotulo = idioma::tr("Estabilizar");
      steady.nota = idioma::tr("Ignora pequeños movimientos de cabeza en reposo.");
      steady.valor = policy.steady;
      pon(steady, "efx:steady:" + scope);
    }
  }
  if (desktopPage && viewerPage && tab == 0) {
    pon(viewerNeuralSwitch(neuralviewer::Desktop, neuralViewerChosen(app)), "efx:nf:nv_enabled:desktop");
  }
  /* with the panel over a game, whether its preview line divides the model too: the signs at the line's foot say so */
  if (!desktopPage) st.vistaNeural = kinds && neuralLineActs();
  if (tab == 1) {
    /* neural rendering: whose it is, the way to the other's, and its rows (filasNeural). Nothing of the shaders' */
    st.efectosPuestos = efectos::cargar(app).puestos;   /* the preview goes on painting them, and says whether they are off */
    g_hazALaVista = false, g_debugOnlyInColumn = false;
    const std::string name = app.empty() ? std::string() : nombreDeJuego(juegos, app);
    const int ladoAntes = lado;
    withPassEditor([&] {
      lado = ladoAntes;
      if (viewerPage) {   /* (2.7.5) the videos' own page (the desktop's is above, with its own layout) */
        Hud::ItemPanel head;
        head.tipo = Hud::ItemPanel::Seccion, head.rotulo = idioma::tr("RENDERIZADO NEURONAL · VÍDEOS");
        if (!g_neuralScreen.empty()) head.rotulo += " · " + g_neuralScreenName;   /* (2.7.5) this screen's own, not the 3D monitor's */
        head.nota = idioma::tr(neuralviewer::read(neuralViewerSection(app)).enabled ? "SpatialHub · En el visor" : "apagado");
        pon(head, "");
        if (!g_sobreVideo) {
          Hud::ItemPanel b;
          b.tipo = Hud::ItemPanel::Boton, b.rotulo = name;
          b.nota = idioma::tr("Los vídeos llevan los suyos, aparte de los juegos");
          b.valorTexto = idioma::tr("Todos los juegos"), b.valor = true;
          pon(b, "efx:volver");
        }
        filasNeuralVisor(neuralViewerSection(app), previa || !st.marco, true, pon, [&](int half) { lado = half; });
        return;
      }
      Hud::ItemPanel head;
      head.tipo = Hud::ItemPanel::Seccion;
      head.rotulo = app.empty() ? std::string(idioma::tr("RENDERIZADO NEURONAL · TODOS LOS JUEGOS")) : idioma::trf("RENDERIZADO NEURONAL · {}", {name});
      head.nota = neuralSaid(app, specificGame);
      pon(head, "");
      if (specificGame) {
        const bool own = !neuralNfSaved(app).game.empty() || neuralown::read(app).own;
        Hud::ItemPanel b;
        b.tipo = Hud::ItemPanel::Boton, b.rotulo = name;
        b.nota = idioma::tr(own ? "Este juego tiene sus propios ajustes" : "Como todos los juegos: lo que cambies aquí será solo de este");
        b.valorTexto = idioma::tr("Todos los juegos"), b.valor = true;
        pon(b, "efx:volver");
      } else {
        Hud::ItemPanel n0;
        n0.tipo = Hud::ItemPanel::Nota, n0.rotulo = idioma::tr("Lo de cada juego que no tenga sus propios ajustes");
        pon(n0, "");
        if (!g_juegoDelPanel.empty()) {   /* over a game: a button to its own */
          const bool own = !neuralNfSaved(g_juegoDelPanel).game.empty() || neuralown::read(g_juegoDelPanel).own;
          Hud::ItemPanel j;
          j.tipo = Hud::ItemPanel::Boton, j.rotulo = idioma::trf("Renderizado neuronal de {}", {nombreDeJuego(juegos, g_juegoDelPanel)});
          j.nota = idioma::tr(own ? "Este juego tiene sus propios ajustes" : "Como todos los juegos");
          j.valorTexto = idioma::tr("Abrir"), j.valor = true;
          pon(j, "efx:abrir:" + g_juegoDelPanel);
        }
      }
      filasNeural(app, specificGame, previa || !st.marco, pon, [&](int half) { lado = half; });
    });
    return;
  }
  /* (2.2) no «Vista previa» checkbox (before v2.2 it took the panel to its column): with the panel over a game's or a video's 3D, the
     viewer paints it with its effects in the rest of the screen; without one, it is said here */
  /* (v1.18) on a screen without 3D they are chosen and adjusted the same, and where they run today is said */
  if (st.sin3D) {
    Hud::ItemPanel n;
    n.tipo = Hud::ItemPanel::Nota;
    n.rotulo = idioma::tr("Esta pantalla no tiene 3D: los pone ShaderHub sobre el juego, sin trama, al ponerlo a pantalla completa aquí.");
    pon(n, "");
  }
  if (previa && !st.vistaEnVivo) {
    Hud::ItemPanel n;
    n.tipo = Hud::ItemPanel::Nota;
    n.rotulo = idioma::tr(desktopPage ? "La vista previa sale con el escritorio Full 3D en esta pantalla; lo que cambies se guarda igual."
                                      : st.sin3D ? "La vista previa sale con un juego o un vídeo abierto; lo que cambies se guarda igual."
                                                 : "La vista previa sale con un juego o un vídeo en 3D abierto; lo que cambies se guarda igual.");
    pon(n, "");
  }
  if (st.marco) {
    /* (v1.18) and, on a screen without 3D, the depth one: there only the effects read the map and there was nowhere to see
       it (Rodolfo: «que en la solapa de efectos en el modo shaderhub haya tambien un previewer de profundidad») */
    if (st.sin3D) {
      Hud::ItemPanel dp;
      dp.tipo = Hud::ItemPanel::Interruptor;
      dp.rotulo = idioma::tr("Vista de profundidad");
      dp.valor = previa && st.vistaProfundidad;
      dp.centrado = !previa;
      dp.apagado = (!st.vistaEnVivo || !shaderhub::kDepthConverter) && !dp.valor;
      dp.ayuda = idioma::tr(!shaderhub::kDepthConverter ? "Esta compilación no incluye el conversor de profundidad."
                            : st.vistaEnVivo ? "El mapa de profundidad que leen los efectos (blanco = cerca)"
                                             : "Hace falta un juego o un vídeo abierto con ShaderHub: enseña su mapa de profundidad.");
      pon(dp, "vista_profundidad");
    }
  }
  const std::string nombre = app.empty() ? std::string() : nombreDeJuego(juegos, app);
  efectos::Ajustes a = efectos::cargar(app);
  if (g_efectosPagina == 1) {
    updateBeamDisplay(st);
    a.haz = a.haz.forOutput(g_beamDisplay.variable());
  }
  st.efectosPuestos = a.puestos;   /* (v1.18) the preview says whether they are off */
  g_hazALaVista = !desktopPage && g_efectosPagina == 1 && a.haz.puesto && a.haz.depura;   /* (v1.25) the desktop has no beam debug view */
  g_debugOnlyInColumn = g_efectosPagina == 1 && st.marco && app == efectos::kVideos;   /* (v1.69) */
  const auto disp = efectos::disponibles();
  const std::string carpeta = efectos::carpeta();
  Hud::ItemPanel s;
  s.tipo = Hud::ItemPanel::Seccion;
  s.rotulo = app.empty() ? std::string(idioma::tr("EFECTOS · TODOS LOS JUEGOS")) : idioma::trf("EFECTOS · {}", {nombre});
  pon(s, "");
  if (!app.empty() && !(g_sobreVideo && app == efectos::kVideos)) {
    Hud::ItemPanel b;
    b.tipo = Hud::ItemPanel::Boton, b.rotulo = nombre;
    if (app == efectos::kVideos) b.nota = idioma::tr("Los vídeos llevan los suyos, aparte de los juegos");
    if (desktopPage) b.nota = idioma::tr("El escritorio lleva los suyos, aparte de los juegos y los vídeos");
    if (specificGame) b.nota = idioma::tr(a.propio ? "Este juego tiene los suyos" : "Como todos los juegos: lo que cambies aquí será solo de este");
    b.valorTexto = idioma::tr("Todos los juegos"), b.valor = true;   /* (v1.86) the same words as in Integraciones */
    pon(b, "efx:volver");
  } else if (app.empty()) {
    Hud::ItemPanel n0;
    n0.tipo = Hud::ItemPanel::Nota, n0.rotulo = idioma::tr("Los de cada juego que no tenga los suyos");
    pon(n0, "");
    /* (v1.18) and the videos', which go apart: always at hand */
    {
      Hud::ItemPanel jv;
      jv.tipo = Hud::ItemPanel::Boton, jv.rotulo = idioma::tr("Efectos de los vídeos");
      jv.nota = idioma::tr("Los vídeos llevan los suyos, aparte de los juegos");
      jv.valorTexto = idioma::tr("Efectos"), jv.valor = true;
      pon(jv, std::string("efx:abrir:") + efectos::kVideos);
    }
    {
      Hud::ItemPanel desktop;
      desktop.tipo = Hud::ItemPanel::Boton, desktop.rotulo = idioma::tr("Escritorio");
      desktop.valorTexto = idioma::tr("Efectos"), desktop.valor = true;
      pon(desktop, std::string("efx:abrir:") + efectos::kDesktop);
    }
    /* over a game: a button to its own */
    if (!g_juegoDelPanel.empty()) {
      const efectos::Ajustes suyos = efectos::cargar(g_juegoDelPanel);
      Hud::ItemPanel j;
      j.tipo = Hud::ItemPanel::Boton, j.rotulo = idioma::trf("Efectos de {}", {nombreDeJuego(juegos, g_juegoDelPanel)});
      j.nota = idioma::tr(suyos.propio ? "Este juego tiene los suyos" : "Como todos los juegos");
      j.valorTexto = idioma::tr("Efectos"), j.valor = true;
      pon(j, "efx:abrir:" + g_juegoDelPanel);
    }
  }
  /* The default for effects that inherit their route: in the viewer or in the game through its ReShade layer. */
  bool effectsInGame = false;
  if (!viewerOnly && (app.empty() || specificGame)) {
    const integ::Estado ie = integ::cargar();
    const integ::Ajustes ia = integ::efectivo(ie, app);
    const bool inGame = !viewerOnly && ia.count("efectos_juego") && ia.at("efectos_juego") == "1";
    integ::Ajustes withGame = ia;
    withGame["efectos_juego"] = "1";
    const launchdecision::EffectsLayer layer = integ::effectsOf(withGame).layer;
    Hud::ItemPanel w;
    w.tipo = Hud::ItemPanel::Opciones, w.rotulo = idioma::tr("Tarjeta por defecto");
    w.opciones = {idioma::tr("En el visor (recomendado)"), idioma::tr("Inyectar en el juego")};
    w.ayudas = {idioma::tr("Sobre cada fotograma capturado, con la profundidad de la red o de DLSS y después de generar fotogramas. No se ven si compartes solo la ventana del juego (Discord)."),
                idioma::trf("Los aplica {} dentro del juego: se ven al compartir su ventana (Discord). Pierden la profundidad de la red y de DLSS (la capa no lee la del juego) y ShaderBeam sigue en el visor. Se aplica al abrir el juego.",
                            {layer == launchdecision::EffectsLayer::VkBasalt ? "vkBasalt" : "vkDaedalus"})};
    w.elegido = inGame ? 1 : 0;
    effectsInGame = inGame && layer != launchdecision::EffectsLayer::None;
    w.estadosOpc = {0, viewerOnly || (layer == launchdecision::EffectsLayer::None && !inGame) ? 2 : 0};
    if (layer == launchdecision::EffectsLayer::None) w.ayudas[1] = idioma::tr("Hace falta vkDaedalus o vkBasalt instalado.");
    if (viewerOnly) w.ayudas[1] = w.nota = idioma::tr("El escudo de la portada deja los efectos en el visor.");
    if (specificGame) {
      const auto own = ie.juegos.find(app);
      w.propio = own != ie.juegos.end() && own->second.propios.count("efectos_juego");
      /* the game running now was launched the other way: the change waits for its next launch */
      static std::string lastApp;
      static double lastLook = -10.0;
      static int running = -1;
      const double now = (double)std::time(nullptr);
      if (app != lastApp || now - lastLook >= 2.0) lastApp = app, lastLook = now, running = integ::runningEffectsInGame(app);
      if (running >= 0 && running != (inGame ? 1 : 0))
        w.nota += (w.nota.empty() ? "" : " ") + std::string(idioma::tr("Se aplica al volver a abrir el juego"));
    }
    pon(w, "efx:donde:" + app);
  }
  if (specificGame && a.propio) {
    Hud::ItemPanel t;
    t.tipo = Hud::ItemPanel::Boton, t.rotulo = idioma::tr("Volver a los de todos los juegos");
    t.nota = idioma::tr("Se borran los de este juego");
    t.valorTexto = idioma::tr("Como todos");
    pon(t, "efx:como_todos");
  }
  /* (2.2) the folded sections go after the list: a folded one hides up to the next section, and the list and «Tipo de efecto», which came after
     the profiles without a header of their own, were not seen with them folded (they still took their place) */
  auto plegadas = [&] {
    /* (v1.86) the games with their own, as in Integraciones: to go to them, or give them back to everybody's with the cross (two clicks) */
    if (app.empty()) {
      std::vector<const Juego *> theirs;
      for (const Juego &j : juegos)
        if (fileExists(efectos::rutaAjustes(j.id))) theirs.push_back(&j);
      if (!theirs.empty()) {
        Hud::ItemPanel sp;
        sp.tipo = Hud::ItemPanel::Seccion, sp.rotulo = idioma::tr("JUEGOS CON LO SUYO"), sp.plegable = true;
        sp.nota = std::to_string(theirs.size()), sp.valor = seccionesAbiertas().count("efx-juegos") > 0;
        pon(sp, "plegar:efx-juegos");
        if (sp.valor)
          for (const Juego *j : theirs) {
            Hud::ItemPanel b;
            b.tipo = Hud::ItemPanel::Boton, b.rotulo = j->nombre, b.valorTexto = idioma::tr("Abrir"), b.valor = true, b.borrable = true;
            if (armedReset("efx:" + j->id)) b.valorTexto = idioma::tr("¿Quitar lo suyo? Pica el aspa otra vez");
            pon(b, "efx:abrir:" + j->id);
          }
      }
    }
    if (specificGame) profileRows(app, true);
    profileRows(sharedEffectProfiles(app), false);
  };
  if (carpeta.empty()) {
    Hud::ItemPanel in;
    in.tipo = Hud::ItemPanel::Info, in.rotulo = idioma::tr("No se encontró la carpeta de los efectos");
    in.nota = idioma::tr("Van en ~/.config/spatialhub/reshade (Shaders/ y Textures/); otra, con efectos_carpeta en serve.conf.");
    pon(in, "");
  }
  /* (v1.18) the two pages */
  callar = false;
  {
    Hud::ItemPanel pg;
    pg.tipo = Hud::ItemPanel::Opciones, pg.rotulo = idioma::tr("Tipo de efecto");
    pg.opciones = {idioma::tr("Shaders de ReShade"), idioma::tr("Otros efectos")};
    pg.elegido = g_efectosPagina == 1 ? 1 : 0;
    pg.ayudas = {idioma::tr("Los .fx de la carpeta: la lista, añadir y las fuentes públicas."),
                 idioma::tr("Efectos del visor como ShaderBeam y el detalle de fondo.")};
    pon(pg, "efx:pagina");
  }
  if (g_efectosPagina == 1) {
    lado = 1;
    /* (v1.69) Rodolfo: «en los videos quita la vista de depuracion de shaderbeam en su menu, solo deja la de la barra lateral»: in the
       videos', only in the column on the left («Vista previa», over the video); the earlier panel has no column */
    filasHaz(a.haz, !desktopPage && (previa || !g_debugOnlyInColumn), pon, beamRepeatWhy());
    if (!(previa && st.vistaHaz)) {   /* with ShaderBeam's debug view in sight, only its part */
      const std::string section = neuralViewerSection(app);
      const std::string scope = "sec:" + section;
      const neuralviewer::Settings settings = neuralviewer::read(section);
      Hud::ItemPanel contrast;
      contrast.tipo = Hud::ItemPanel::Interruptor;
      contrast.rotulo = idioma::tr("Más detalle en el fondo");
      contrast.valor = settings.contrast;
      contrast.ayuda = idioma::tr("Usa el contraste para recuperar textura lejana y detalle en las caras. Puede perder detalle en primer plano y reducir los FPS.");
      contrast.nota = neuralContrastBlocked(settings, foveaSettings(scope));
      contrast.apagado = !settings.contrast && !contrast.nota.empty();
      pon(contrast, "efx:nf:fov_contrast:" + scope);
      plegadas();
    }
    if (previa) return;
    lado = 2;
    Hud::ItemPanel in;
    in.tipo = Hud::ItemPanel::Info, in.rotulo = idioma::tr("Otros efectos");
    in.nota = idioma::tr("Efectos del visor como ShaderBeam y el detalle de fondo.");
    pon(in, "");
    return;
  }
  lado = 1;
  const bool sinProf = st.sin3D && !shaderhub::kDepthConverter;
  const bool canRoute = app.empty() || specificGame;
  const bool hasEffectRoutes = canRoute && std::any_of(a.lista.begin(), a.lista.end(), [](const efectos::Efecto &e) {
    return e.activo && e.route != efectos::EffectRoute::Inherit;
  });
  const EffectRouteOptions locations = canRoute ? effectRouteOptions(app, disp) : EffectRouteOptions{};
  std::set<std::string> deProf;   /* the folder's ones that read the depth (looked at once: it also groups those to add) */
  if (canRoute) {
    deProf = locations.depthEffects;
  } else {
    for (const auto &[n, r] : disp)
      if (efectos::usaProfundidad(r)) deProf.insert(n);
  }
  Hud::ItemPanel m;
  m.tipo = Hud::ItemPanel::Interruptor, m.rotulo = idioma::tr("Efectos"), m.valor = a.puestos;
  m.nota = app == efectos::kVideos ? idioma::tr("Se aplican a cada cuadro del vídeo en el visor")
           : desktopPage ? idioma::tr("Corren en el visor Full 3D sobre todo el escritorio, antes del 3D, con su profundidad")
           : viewerOnly ? idioma::tr("Corren en el visor sobre cada cuadro del juego")
           : hasEffectRoutes ? idioma::tr("Consulta la tarjeta en cada efecto.")
           : effectsInGame ? idioma::tr("Corren dentro del juego, sin profundidad")
           : st.sin3D ? idioma::tr("Corren en el visor sobre cada cuadro del juego")
                    : idioma::tr("Corren en el visor 3D sobre cada cuadro del juego, antes del 3D, con su profundidad");
  m.ayuda = carpeta;
  m.propio = !app.empty() && a.propio;
  m.pildora = true;
  m.sitioAspa = true;   /* (v1.18) aligned with the effects', which carry their cross */
  pon(m, "efx:puestos");
  /* (2.7.5) with the general switch off, the list's lozenges do nothing: said right under it, where it is seen */
  if (!a.puestos && std::any_of(a.lista.begin(), a.lista.end(), [](const efectos::Efecto &e) { return e.activo; })) {
    Hud::ItemPanel off;
    off.tipo = Hud::ItemPanel::Info, off.rotulo = idioma::tr("«Efectos» está apagado: los de la lista no se aplican");
    off.nota = idioma::tr("Enciéndelo arriba o con Meta+Mayús+E");
    pon(off, "");
  }
  if (sinProf && !deProf.empty()) {
    Hud::ItemPanel oc;
    oc.tipo = Hud::ItemPanel::Info, oc.rotulo = idioma::tr("Esta compilación no incluye el conversor de profundidad.");
    pon(oc, "");
  }
  const std::set<std::string> &abiertas = seccionesAbiertas();
  /* (v1.18) the one just removed: its line where it was. (2.7.5) «Deshacer», and no cross there: removing from a list never touches
     its file. Below it, apart and with its own words, sending the file to the bin (two clicks) */
  const bool quitado = hayQuitado(app);
  auto ponQuitado = [&] {
    Hud::ItemPanel q;
    q.tipo = Hud::ItemPanel::Boton, q.rotulo = idioma::trf("{} quitado de la lista", {g_efxQuitado.nombre});
    q.nota = idioma::tr("Su archivo sigue en la carpeta");
    q.valorTexto = idioma::tr("Deshacer"), q.valor = true;
    pon(q, "efx:deshacer:" + g_efxQuitado.nombre);
    if (!fileExists(g_efxQuitado.ruta)) return;
    const bool armado = g_efxQuitado.borrarArmado > 0.0 && relojEfx() - g_efxQuitado.borrarArmado < 12.0;
    Hud::ItemPanel b;
    b.tipo = Hud::ItemPanel::Boton, b.rotulo = idioma::trf("Borrar el archivo de {}", {g_efxQuitado.nombre});
    b.nota = idioma::tr("Lo quita de la carpeta y de todas las listas; queda en la papelera de los efectos, abajo, para recuperarlo");
    b.valorTexto = idioma::tr(armado ? "¿Seguro? Pulsa otra vez" : "Borrar archivo"), b.valor = true, b.peligro = armado;
    pon(b, "efx:borrar:" + g_efxQuitado.nombre);
  };
  for (size_t i = 0; i <= a.lista.size(); i++) {
    if (quitado && i == std::min(g_efxQuitado.puesto, a.lista.size())) ponQuitado();
    if (i == a.lista.size()) break;
    const efectos::Efecto &e = a.lista[i];
    if (sinProf && deProf.count(e.nombre)) continue;
    const auto it = disp.find(e.nombre);
    efectos::Descripcion d;
    if (it != disp.end()) d = efectos::describir(it->second);
    const bool abierta = abiertas.count("efx:" + e.nombre) > 0;
    /* (v1.18) one line per effect: the arrow and its name on the left (they fold), its lozenge on the right */
    Hud::ItemPanel p;
    p.tipo = Hud::ItemPanel::Interruptor, p.rotulo = e.nombre, p.valor = e.activo, p.pildora = true;
    p.plegable = true, p.desplegada = abierta;
    /* (v1.18) the handle to change its place and the cross to remove it (instead of «Subir» and «Quitar» on unfolding it) */
    p.arrastrable = true, p.borrable = true, p.bloque = (int)i;
    if (it == disp.end()) {
      p.apagado = true, p.pastilla = idioma::tr("No está"), p.nota = idioma::tr("No está en la carpeta de ReShade");
    } else if (!d.ok) {
      p.apagado = true, p.pastilla = idioma::tr("No compila"), p.nota = d.error.substr(0, 160);
    } else if (d.computo) {
      p.apagado = true, p.pastilla = idioma::tr("No corre aquí"), p.nota = idioma::tr("Lleva pases de cómputo");
    } else {
      p.nota = it->second.size() > carpeta.size() + 1 && it->second.rfind(carpeta, 0) == 0 ? it->second.substr(carpeta.size() + 1) : it->second;
      if (d.usaProfundidad) p.nota += " · " + std::string(idioma::tr("usa la profundidad del 3D"));
    }
    pon(p, "efx:on:" + e.nombre);
    if (!abierta || !d.ok) continue;
    if (!viewerOnly && canRoute && !d.computo) {
      auto where = effectRouteRow(a, i, locations);
      where.bloque = static_cast<int>(i);
      pon(where, "efx:ruta:" + e.nombre);
    }
    for (const efectos::Control &c : d.controles)
      for (int k = 0; k < c.componentes && k < 4; k++) {
        const std::string clave = efectos::claveDe(c, k);
        const float val = efectos::valorDe(e, c, k);
        std::string rot = c.rotulo;
        if (c.componentes > 1) rot += c.color ? std::string(" ") + "RGBA"[k] : " [" + std::to_string(k) + "]";
        const std::string id = "efx:v:" + e.nombre + ":" + clave;
        Hud::ItemPanel f;
        f.ayuda = c.ayuda;
        f.bloque = (int)i;
        if (c.tipo == efectos::Control::Bool) {
          f.tipo = Hud::ItemPanel::Interruptor, f.rotulo = rot, f.valor = val > 0.5f;
          pon(f, id);
        } else if (c.tipo == efectos::Control::Lista && c.opciones.size() <= 4) {
          f.tipo = Hud::ItemPanel::Opciones, f.rotulo = rot, f.opciones = c.opciones, f.elegido = (int)std::lround(val);
          pon(f, id);
        } else if (c.tipo == efectos::Control::Lista) {
          f.tipo = Hud::ItemPanel::Desplegable, f.rotulo = rot, f.elegido = (int)std::lround(val);
          std::string idl = "lista:efx-" + e.nombre + "-" + clave;
          for (size_t o = 0; o < c.opciones.size(); o++) {
            f.opciones.push_back(c.opciones[o]), f.ayudas.push_back(""), f.estadosOpc.push_back(0);
            idl += '\x1f' + std::string("efx:lista:") + std::to_string(o) + ":" + e.nombre + ":" + clave;
          }
          f.valorTexto = f.elegido >= 0 && (size_t)f.elegido < c.opciones.size() ? c.opciones[(size_t)f.elegido] : std::string();
          pon(f, idl);
        } else {
          const float rango = c.maximo - c.minimo;
          f.tipo = Hud::ItemPanel::Deslizador, f.rotulo = rot;
          f.frac = std::clamp((val - c.minimo) / rango, 0.0f, 1.0f);
          f.valorTexto = numeroEfecto(val, c);
          f.fracDefecto = std::clamp((fabricaDe(e.nombre, c, k) - c.minimo) / rango, 0.0f, 1.0f);
          pon(f, id);
        }
      }
    if (d.controles.empty()) {
      Hud::ItemPanel n;
      n.tipo = Hud::ItemPanel::Nota, n.rotulo = idioma::tr("No tiene ajustes");
      n.bloque = (int)i;
      pon(n, "");
    }
  }
  /* add one from the folder */
  lado = 2;
  Hud::ItemPanel sa;
  sa.tipo = Hud::ItemPanel::Seccion, sa.rotulo = idioma::tr("AÑADIR UN EFECTO");
  pon(sa, "");
  Hud::ItemPanel dsp;
  dsp.tipo = Hud::ItemPanel::Desplegable, dsp.elegido = -1, dsp.valorTexto = idioma::tr("Elige uno…");
  /* (v1.18) in two groups, those that use the depth and those that do not, over the whole card (see ItemPanel::grupos) */
  if (!sinProf) dsp.grupos = {idioma::tr("Usan la profundidad"), idioma::tr("Sin profundidad")};
  std::string idd = "lista:efx-anadir";
  for (const auto &[n, r] : disp) {
    bool ya = false;
    for (const efectos::Efecto &e : a.lista) ya = ya || e.nombre == n;
    if (ya) continue;
    const bool prof = deProf.count(n) > 0;
    if (sinProf && prof) continue;
    dsp.opciones.push_back(n), dsp.ayudas.push_back(""), dsp.estadosOpc.push_back(0);
    dsp.grupoOpc.push_back(sinProf ? 0 : prof ? 0 : 1);
    idd += '\x1f' + std::string("efx:anadir:") + n;
  }
  pon(dsp, idd);
  /* (2.2) in the column too, now that Efectos lives there: before, it carried only what is tried with the game in sight */
  Hud::ItemPanel n;
  n.tipo = Hud::ItemPanel::Nota;
  n.rotulo = carpeta.empty() ? std::string() : idioma::trf("{} efectos en {}", {std::to_string(disp.size()), carpeta});
  if (!n.rotulo.empty()) pon(n, "");
  if (app.empty()) {
    Hud::ItemPanel n2;
    n2.tipo = Hud::ItemPanel::Nota;
    /* (v1.18) without the first sentence, which repeated the switch's note and did not fit the line */
    n2.rotulo = idioma::tr("Cada juego puede tener los suyos: el icono de efectos de su carátula, en Juegos.");
    pon(n2, "");
  }
  /* (2.7.5) the effects' bin: what was deleted from the folder, to get it back with one click */
  if (const std::vector<std::string> bin = efectos::enPapelera(); !bin.empty()) {
    Hud::ItemPanel sp;
    sp.tipo = Hud::ItemPanel::Seccion, sp.rotulo = idioma::tr("PAPELERA DE LOS EFECTOS"), sp.plegable = true;
    sp.nota = std::to_string(bin.size()), sp.valor = seccionesAbiertas().count("efx-papelera") > 0;
    pon(sp, "plegar:efx-papelera");
    if (sp.valor)
      for (const std::string &f : bin) {
        Hud::ItemPanel b;
        b.tipo = Hud::ItemPanel::Boton, b.rotulo = f, b.nota = idioma::tr("Borrado de la carpeta de los efectos");
        b.valorTexto = idioma::tr("Recuperar"), b.valor = true;
        pon(b, "efx:recuperar:" + f);
      }
  }
  plegadas();
  /* (v1.18) the public sources (efectos.h): in the one for all the games, with their button to download only what is
     missing. It looks by itself on opening if the last time was more than 12 hours ago, like the version's */
  if (!app.empty() || carpeta.empty()) return;
  const bool mirando = efectos::comprobando();
  const long hora = efectos::horaComprobacion();
  static bool pedida = false;
  if (g_fuentesSolas && !pedida && !mirando && (long)std::time(nullptr) - hora > 12 * 3600) {
    pedida = true;
    efectos::lanzarOrden({"sources"});
  }
  Hud::ItemPanel sf;
  sf.tipo = Hud::ItemPanel::Seccion, sf.rotulo = idioma::tr("FUENTES PÚBLICAS");
  if (previa) {   /* (2.2) in the column, folded: the list of effects goes first */
    sf.plegable = true, sf.valor = seccionesAbiertas().count("efx-fuentes") > 0 || efectos::leerBajada().enMarcha;
    sf.nota = mirando ? std::string(idioma::tr("Mirando…")) : std::string();
    pon(sf, "plegar:efx-fuentes");
    if (!sf.valor) return;
  } else {
    pon(sf, "");
  }
  Hud::ItemPanel bm;
  bm.tipo = Hud::ItemPanel::Boton, bm.rotulo = idioma::tr("Buscar cambios en GitHub");
  if (mirando) {
    bm.nota = idioma::tr("Mirando lo que falta de cada una…");
  } else if (hora > 0) {
    char cuando[32];
    const time_t t = (time_t)hora;
    std::strftime(cuando, sizeof cuando, "%d/%m %H:%M", std::localtime(&t));
    bm.nota = idioma::trf("Mirado el {}: solo se baja lo que no tienes, comparado por su contenido", {cuando});
  } else {
    bm.nota = idioma::tr("Solo se baja lo que no tienes, comparado por su contenido");
  }
  bm.valorTexto = idioma::tr("Buscar"), bm.valor = !mirando;
  pon(bm, "efx:fuentes");
  const auto estados = efectos::leerFuentes();
  const efectos::Bajada baj = efectos::leerBajada();
  auto tamano = [](long long b) {
    char t[32];
    if (b < 1024 * 1024) std::snprintf(t, sizeof t, "%lld KB", std::max(1LL, (b + 1023) / 1024));
    else std::snprintf(t, sizeof t, "%.1f MB", (double)b / (1024.0 * 1024.0));
    return std::string(t);
  };
  const auto pack = efectos::gamePack();
  if (pack != efectos::GamePack::Unavailable) {
    const bool installed = pack == efectos::GamePack::Installed;
    Hud::ItemPanel item;
    item.tipo = Hud::ItemPanel::Boton;
    item.rotulo = "Clarity + RGB Sharpening";
    item.nota = idioma::tr("Incluido con SpatialHub · solo juegos");
    item.valorTexto = idioma::tr(installed ? "Ya la tienes" : "Restaurar");
    item.valor = !installed && !mirando && !baj.enMarcha;
    item.borrable = installed && !mirando && !baj.enMarcha;
    item.peligro = g_fuenteQuitar == "games" && (long)std::time(nullptr) < g_fuenteQuitarHasta;
    pon(item, "efx:game_pack");
  }
  auto filaFuente = [&](const efectos::Fuente &f) {
    Hud::ItemPanel r;
    r.tipo = Hud::ItemPanel::Boton, r.rotulo = idioma::tr(f.nombre);
    r.nota = std::string(f.repo) + " · " + idioma::tr(f.nota);
    const auto it = estados.find(f.id);
    const bool bajando = baj.enMarcha && baj.id == f.id;
    if (bajando) {
      r.valorTexto = baj.total > 0 ? idioma::trf("Bajando {} de {}", {std::to_string(baj.hecho), std::to_string(baj.total)})
                                   : std::string(idioma::tr("Mirando…"));
      r.valor = false;
    } else if (it == estados.end()) {
      r.valorTexto = idioma::tr("Descargar"), r.valor = !mirando && !baj.enMarcha;
    } else if (it->second.error == "no-encontrada") {
      r.valorTexto = idioma::tr("No está en GitHub"), r.valor = false;
    } else if (!it->second.error.empty()) {
      r.nota += " · " + std::string(it->second.error == "limite" ? idioma::tr("GitHub no respondió por ahora") : it->second.error);
      r.valorTexto = idioma::tr("Reintentar"), r.valor = !mirando && !baj.enMarcha;
    } else if (it->second.nuevos == 0) {
      r.valorTexto = idioma::tr("Ya la tienes"), r.valor = false;   /* in grey: nothing to download (what is there is never stepped on) */
      /* (v1.18) and a cross to remove that source's (Rodolfo: «junto a ya la tienes haya forma de eliminar»): the first
         click arms it (in red, 12 s) and the second one does it */
      if (it->second.total > 0 && !mirando && !baj.enMarcha) {
        r.borrable = true;
        r.peligro = g_fuenteQuitar == f.id && (long)std::time(nullptr) < g_fuenteQuitarHasta;
      }
    } else {
      const int n = it->second.nuevos;
      r.valorTexto = idioma::trf("Descargar · {} · {}", {n == 1 ? std::string(idioma::tr("1 archivo")) : idioma::trf("{} archivos", {std::to_string(n)}),
                                                        tamano(it->second.bytes)});
      r.valor = !mirando && !baj.enMarcha;
      r.nota += " · " + idioma::trf("{} nuevos", {std::to_string(it->second.nuevos)});
    }
    if (it != estados.end() && it->second.conflictos > 0)
      r.nota += " · " + idioma::trf("{} ya los tienes con ese nombre: se quedan los tuyos", {std::to_string(it->second.conflictos)});
    if (!bajando && baj.id == f.id && !baj.error.empty())
      r.nota += " · " + idioma::trf("no se pudo: {}", {baj.error == "cortada" ? std::string(idioma::tr("se cortó a medias")) : baj.error});
    pon(r, std::string("efx:fuente:") + f.id);
  };
  const efectos::Fuente *mako = nullptr;
  for (const efectos::Fuente &f : efectos::fuentesPublicas()) {
    if (std::strcmp(f.id, "mako") == 0) mako = &f;
    else filaFuente(f);
  }
  /* (v1.18) MAKO's, apart and folded (Rodolfo: «que los efectos de mako sean opcionales, boton de descarga bajo un listado
     dropdown para no ser intrusivo»): the section comes out closed and nothing is downloaded by itself. Inside, what they
     are and their button */
  if (mako) {
    Hud::ItemPanel sp;
    sp.tipo = Hud::ItemPanel::Seccion, sp.rotulo = idioma::tr("EFECTOS DE MAKO"), sp.plegable = true;
    const auto em = estados.find(mako->id);
    const bool yaEstan = em != estados.end() && em->second.error.empty() && em->second.total > 0 && em->second.nuevos == 0;
    sp.nota = idioma::tr(yaEstan ? "Ya los tienes" : "Opcionales: no se bajan solos");
    sp.valor = seccionesAbiertas().count("efx-mako") > 0 || (baj.enMarcha && baj.id == mako->id);
    pon(sp, "plegar:efx-mako");
    if (sp.valor) {
      Hud::ItemPanel n1;
      n1.tipo = Hud::ItemPanel::Nota;
      n1.rotulo = idioma::tr("Los de MAKO: Bleach Bypass, Noir, Clarity, Levels Plus y Crop Stretch.");
      pon(n1, "");
      Hud::ItemPanel n2;
      n2.tipo = Hud::ItemPanel::Nota;
      n2.rotulo = idioma::tr("Y sus versiones de los de SweetFX: Vibrance, Curves, Technicolor, DPX, Fake HDR, Film Grain…");
      pon(n2, "");
      Hud::ItemPanel n3;
      n3.tipo = Hud::ItemPanel::Nota;
      n3.rotulo = idioma::tr("Salen en la lista con MAKO_ delante, en su carpeta Shaders/MAKO, sin tocar los tuyos. No hace falta tener MAKO.");
      pon(n3, "");
      filaFuente(*mako);
    }
  }
}

// Both the effect editor and GPU settings validate the same chain. The latter
// always edits the games default, even when the editor still points to a video.
static bool setEffectRoute(efectos::Ajustes &a, const std::string &app, const std::string &name, int sub, std::string *aviso) {
  if ((!app.empty() && !isGameEffectTarget(app)) || sub < 0 || sub > 2) return false;
  efectos::Efecto *effect = a.buscar(name);
  if (!effect) return false;
  const efectos::EffectRoute route = kEffectRoutes[sub];
  const bool viewerOnly = integ::effectsViewerOnly(integ::cargar(), app);
  if (viewerOnly && route == efectos::EffectRoute::Game) {
    if (aviso) *aviso = idioma::tr("El escudo de la portada deja los efectos en el visor.");
    return false;
  }
  if (effect->route == route) return false;
  const bool wasActive = effect->activo;
  effect->route = route;
  effect->activo = true;
  const auto locations = activeEffectRoutes(app, a);
  const auto plan = efectos::partitionEffects(a.lista, locations.inherited, locations.gameFiles, locations.depthEffects);
  effect->activo = wasActive;
  if (!viewerOnly && !plan.valid()) {
    if (aviso) *aviso = effectRouteReason(plan, locations);
    return false;
  }
  return true;
}

static bool aplicarEfectos(const std::string &que, int sub, float frac, std::string *aviso) {
  if (que == "parallax:game" || que == "parallax:video" || que == "steady:game" || que == "steady:video") {
    const bool video = que == "parallax:video" || que == "steady:video";
    const bool steady = que.rfind("steady:", 0) == 0;
    if (g_efectosDe == efectos::kDesktop || video != (g_efectosDe == efectos::kVideos) ||
        sub < 0 || sub > (steady ? 0 : 2)) return false;
    parallaxaxes::Settings settings;
    settings.update(ajuste::leerServeConf());
    const auto values = parallaxaxes::change(video, video ? settings.video : settings.game, steady ? 3 : sub);
    if (values.empty()) return false;
    std::string error;
    if (!ajuste::fijarEnServeConf(values, &error)) {
      if (aviso) *aviso = idioma::trf("no se pudo guardar: {}", {error});
      return false;
    }
    if (!ajuste::escribir({}, {}, values, &error) && aviso) *aviso = idioma::tr("Al volver a abrir el visor");
    return true;
  }
  if (que.rfind("abrir:", 0) == 0) {
    if (sub == 3) {   /* (v1.86) its cross */
      if (!armReset("efx:" + que.substr(6), aviso)) return true;
      efectos::quitarPropios(que.substr(6));
      if (aviso) *aviso = idioma::tr("este juego vuelve a los efectos de todos los juegos");
      return true;
    }
    g_efectosDe = que.substr(6), g_efectosDesdeJuegos = false;
    g_pestanaPedida = 5;
    return true;
  }
  /* (v1.18) the public sources: look for changes, or download what is missing from one (or look at it again if it gave an
     error) */
  if (que == "game_pack") {
    if (efectos::comprobando() || efectos::leerBajada().enMarcha) return false;
    const bool remove = sub == 3;
    const auto current = efectos::gamePack();
    if (current == efectos::GamePack::Unavailable || remove != (current == efectos::GamePack::Installed)) return false;
    const long time = (long)std::time(nullptr);
    if (remove && (g_fuenteQuitar != "games" || time >= g_fuenteQuitarHasta)) {
      g_fuenteQuitar = "games", g_fuenteQuitarHasta = time + 12;
      if (aviso) *aviso = idioma::tr("Pulsa otra vez para quitar el paquete de juegos. Puedes restaurarlo aquí.");
      return true;
    }
    g_fuenteQuitar.clear(), g_fuenteQuitarHasta = 0;
    std::string reason;
    const bool ok = efectos::setGamePack(!remove, &reason);
    if (!ok && aviso) *aviso = idioma::trf("no se pudo: {}", {reason});
    return ok;
  }
  if (que == "fuentes" || que.rfind("fuente:", 0) == 0) {
    if (efectos::comprobando() || efectos::leerBajada().enMarcha) {
      if (aviso) *aviso = idioma::tr("ya hay una en marcha: espera a que acabe");
      return false;
    }
    std::string err;
    if (que == "fuentes") {
      if (!efectos::lanzarOrden({"sources"}, &err)) return false;
      if (aviso) *aviso = idioma::tr("buscando cambios en GitHub…");
      return true;
    }
    const std::string id = que.substr(7);
    const auto est = efectos::leerFuentes();
    const auto it = est.find(id);
    if (sub == 3) {   /* (v1.18) its cross: remove that source's, in two clicks */
      const long ahoraQ = (long)std::time(nullptr);
      if (g_fuenteQuitar != id || ahoraQ >= g_fuenteQuitarHasta) {
        g_fuenteQuitar = id, g_fuenteQuitarHasta = ahoraQ + 12;
        if (aviso) *aviso = idioma::tr("¿Quitar los efectos de esta fuente? Pica otra vez: pasan a la carpeta Quitadas y podrás volver a descargarla");
        return true;
      }
      g_fuenteQuitar.clear(), g_fuenteQuitarHasta = 0;
      if (!efectos::lanzarOrden({"remove", id}, &err)) {
        if (aviso) *aviso = idioma::trf("no se pudo: {}", {err});
        return false;
      }
      if (aviso) *aviso = idioma::tr("quitando los efectos de esa fuente…");
      return true;
    }
    const bool remirar = it != est.end() && !it->second.error.empty();
    if (!efectos::lanzarOrden(remirar ? std::vector<std::string>{"sources", id} : std::vector<std::string>{"download", id}, &err)) {
      if (aviso) *aviso = idioma::trf("no se pudo: {}", {err});
      return false;
    }
    if (aviso) *aviso = idioma::tr(remirar ? "mirándola otra vez…" : "bajando solo lo que falta…");
    return true;
  }
  const bool ownProfile = que.rfind("perfil_juego:", 0) == 0;
  if (ownProfile || que.rfind("perfil:", 0) == 0) {
    const std::string n = que.substr(ownProfile ? 13 : 7);
    const std::string appP = g_efectosDe == "*" ? std::string() : g_efectosDe;
    const bool specific = isGameEffectTarget(appP);
    if ((ownProfile && !specific) || (sub == 3 && specific && !ownProfile)) return false;
    const std::string owner = ownProfile ? appP : sharedEffectProfiles(appP);
    const std::string marca = owner + ":" + n;
    if (sub == 3) {
      const long ahoraB = (long)std::time(nullptr);
      if (g_perfilBorrar != marca || ahoraB >= g_perfilBorrarHasta) {
        g_perfilBorrar = marca, g_perfilBorrarHasta = ahoraB + 12;
        if (aviso) *aviso = idioma::trf("¿Borrar el perfil «{}»? Pica el aspa otra vez", {n});
        return true;
      }
      g_perfilBorrar.clear(), g_perfilBorrarHasta = 0;
      const bool hecho = efectos::borrarPerfil(owner, n);
      if (aviso) *aviso = hecho ? idioma::trf("perfil «{}» borrado", {n}) : std::string(idioma::tr("no se pudo borrar"));
      return true;
    }
    efectos::Ajustes pf;
    std::string err;
    const bool read = efectos::cargarPerfil(owner, n, pf);
    pf.haz.monitor = efectos::cargar(appP).haz.monitor;   /* (v1.71) a permission over the monitor, and not a look: a profile does not change it */
    if (!read || !efectos::guardar(appP, pf, &err)) {
      if (aviso) *aviso = idioma::trf("no se pudo: {}", {err.empty() ? n : err});
      return false;
    }
    g_perfilBorrar.clear();
    if (aviso) *aviso = idioma::trf("perfil «{}» puesto", {n});
    return true;
  }
  if (que == "tab" || que == "tab_step") {   /* (2.7.0) shader effects or neural rendering; the controller's LB and RB go round */
    g_neuralPassPage = 0;   /* (3.1) a later pass's page is left with its tab */
    g_efectosTab = que == "tab" ? (sub == 1 ? 1 : 0) : 1 - (g_efectosTab == 1 ? 1 : 0);
    return true;
  }
  if (que == "pagina") {   /* (v1.18) ReShade shaders or other effects */
    g_efectosPagina = sub == 1 ? 1 : 0;
    return true;
  }
  if (que.rfind("deshacer:", 0) == 0) {   /* (2.7.5) the effect just removed, back in its place with its values */
    const std::string appB = g_efectosDe == "*" ? std::string() : g_efectosDe;
    if (!hayQuitado(appB) || g_efxQuitado.nombre != que.substr(9)) return false;
    efectos::Ajustes a = efectos::cargar(appB);
    if (!a.buscar(g_efxQuitado.nombre)) a.lista.insert(a.lista.begin() + (ptrdiff_t)std::min(g_efxQuitado.puesto, a.lista.size()), g_efxQuitado.efecto);
    std::string err;
    const bool hecho = efectos::guardar(appB, a, &err);
    if (aviso) *aviso = hecho ? idioma::trf("{} vuelve a la lista", {g_efxQuitado.nombre}) : idioma::trf("no se pudo guardar: {}", {err});
    if (hecho) g_efxQuitado = EfxQuitado{};
    return hecho;
  }
  if (que.rfind("recuperar:", 0) == 0) {   /* (2.7.5) a file of the effects' bin, back in the folder */
    std::string donde, err;
    const bool hecho = efectos::sacarDePapelera(que.substr(10), &donde, &err);
    if (aviso) *aviso = hecho ? idioma::trf("{} vuelve a la carpeta: añádelo a la lista para usarlo", {que.substr(10)}) : idioma::trf("no se pudo: {}", {err});
    return hecho;
  }
  if (que.rfind("borrar:", 0) == 0) {
    /* (v1.18) the file of the effect just removed, to the effects' bin. (2.7.5) Only from its own button («Borrar archivo»), never
       the list's cross; the first click arms it for 12 s and the second, not before 0.8 s, does it (a double click deletes nothing) */
    const std::string appB = g_efectosDe == "*" ? std::string() : g_efectosDe;
    if (sub == 3 || !hayQuitado(appB) || g_efxQuitado.nombre != que.substr(7)) return false;
    static const bool sinEspera = std::getenv("ODYSSEYVK_PRUEBA_SIN_ESPERA") != nullptr;
    const double ahora = relojEfx(), armado = g_efxQuitado.borrarArmado;
    if (armado <= 0.0 || ahora - armado >= 12.0) {
      g_efxQuitado.borrarArmado = ahora;
      if (aviso) *aviso = idioma::tr("¿seguro? pica otra vez en los próximos 12 segundos");
      return true;
    }
    if (!sinEspera && ahora - armado < 0.8) return false;
    std::string donde, err;
    const bool hecho = efectos::aLaPapelera(g_efxQuitado.ruta, &donde, &err);
    if (aviso) *aviso = hecho ? idioma::trf("{} a la papelera de los efectos", {donde.substr(donde.rfind('/') + 1)}) : idioma::trf("no se pudo: {}", {err});
    g_efxQuitado = EfxQuitado{};
    return hecho;
  }
  if (que == "volver") {   /* to everybody's, or to Juegos if one came from a cover */
    const bool aJuegos = g_efectosDesdeJuegos;
    g_efectosDe.clear(), g_efectosDesdeJuegos = false;
    g_pestanaPedida = aJuegos ? 1 : 5;
    return true;
  }
  const std::string app = g_efectosDe == "*" ? std::string() : g_efectosDe;
  if (que == "como_todos") {
    if (!isGameEffectTarget(app)) return false;
    efectos::quitarPropios(app);
    if (aviso) *aviso = idioma::tr("este juego vuelve a los efectos de todos los juegos");
    return true;
  }
  efectos::Ajustes a = efectos::cargar(app);
  std::string dicho;
  auto quitar = [&](const std::string &n) {
    a.lista.erase(std::remove_if(a.lista.begin(), a.lista.end(), [&](const efectos::Efecto &e) { return e.nombre == n; }), a.lista.end());
  };
  if (que == "puestos") {
    a.puestos = !a.puestos;
    dicho = idioma::tr(a.puestos ? "efectos encendidos" : "efectos apagados");
  } else if (que.rfind("ruta:", 0) == 0) {
    if (!setEffectRoute(a, app, que.substr(5), sub, aviso)) return false;
    dicho = idioma::tr("Se aplica al volver a abrir el juego");
  } else if (que.rfind("on:", 0) == 0 && sub == 1) {
    /* the arrow or the name: it folds or unfolds (it does not change the settings) */
    std::set<std::string> &ab = seccionesAbiertas();
    const std::string clave = "efx:" + que.substr(3);
    if (!ab.erase(clave)) ab.insert(clave);
    if (FILE *f = std::fopen(rutaAjusteOdyssey("panel-secciones").c_str(), "we")) {
      for (const std::string &c : ab) std::fprintf(f, "%s\n", c.c_str());
      std::fclose(f);
    }
    return true;
  } else if (que.rfind("on:", 0) == 0 && sub >= 200) {
    /* (v1.18) released by its handle: to that place of the list (counted without it, as the panel paints it) */
    const std::string n = que.substr(3);
    const auto it = std::find_if(a.lista.begin(), a.lista.end(), [&](const efectos::Efecto &e) { return e.nombre == n; });
    if (it == a.lista.end()) return false;
    const size_t desde = (size_t)(it - a.lista.begin());
    const size_t hasta = std::min((size_t)(sub - 200), a.lista.size() - 1);
    if (desde == hasta) return false;
    efectos::Efecto e = std::move(*it);
    a.lista.erase(it);
    a.lista.insert(a.lista.begin() + (ptrdiff_t)hasta, std::move(e));
    dicho = idioma::trf("{} pasa al puesto {}", {n, std::to_string(hasta + 1)});
  } else if (que.rfind("on:", 0) == 0 && sub == 3) {
    /* (v1.18) its cross: out of the list. And it is noted: clicking it again deletes its file (g_efxQuitado) */
    if (!a.buscar(que.substr(3))) return false;
    {
      const std::string n = que.substr(3);
      const auto dispQ = efectos::disponibles();
      const auto itQ = dispQ.find(n);
      g_efxQuitado = EfxQuitado{};
      /* (2.7.5) noted also when its file is not in the folder (LUT-RA was not): «Deshacer» still puts it back in the list */
      g_efxQuitado.app = app, g_efxQuitado.nombre = n, g_efxQuitado.cuando = relojEfx();
      if (itQ != dispQ.end()) g_efxQuitado.ruta = itQ->second;
      for (size_t k = 0; k < a.lista.size(); k++)
        if (a.lista[k].nombre == n) g_efxQuitado.puesto = k, g_efxQuitado.efecto = a.lista[k];
    }
    quitar(que.substr(3));
    dicho = idioma::trf("{} quitado de la lista", {que.substr(3)});
  } else if (que.rfind("on:", 0) == 0 && sub == 2) {
    return false;   /* the handle without dragging: nothing */
  } else if (que.rfind("on:", 0) == 0) {
    efectos::Efecto *e = a.buscar(que.substr(3));
    if (!e) return false;
    e->activo = !e->activo;
    dicho = idioma::trf(e->activo ? "{} encendido" : "{} apagado", {e->nombre});
  } else if (que.rfind("quitar:", 0) == 0) {
    quitar(que.substr(7));
    dicho = idioma::trf("{} quitado de la lista", {que.substr(7)});
  } else if (que.rfind("subir:", 0) == 0) {
    for (size_t i = 1; i < a.lista.size(); i++)
      if (a.lista[i].nombre == que.substr(6)) {
        std::swap(a.lista[i], a.lista[i - 1]);
        break;
      }
    dicho = idioma::trf("{} sube en la lista", {que.substr(6)});
  } else if (que.rfind("anadir:", 0) == 0) {
    const std::string n = que.substr(7);
    if (a.buscar(n)) return false;
    g_efxQuitado = EfxQuitado{};   /* (v1.18) deleting the removed one's file no longer holds */
    a.lista.push_back(efectos::Efecto{n, true, {}, {}});
    /* its header, open: its sliders are seen */
    seccionesAbiertas().insert("efx:" + n);
    if (FILE *f = std::fopen(rutaAjusteOdyssey("panel-secciones").c_str(), "we")) {
      for (const std::string &c : seccionesAbiertas()) std::fprintf(f, "%s\n", c.c_str());
      std::fclose(f);
    }
    dicho = idioma::trf("{} añadido", {n});
  } else if (que.rfind("v:", 0) == 0 || que.rfind("lista:", 0) == 0) {
    /* «v:EFFECT:KEY» (slider, switch or options) or «lista:K:EFFECT:KEY» (drop-down) */
    std::string resto = que.substr(que[0] == 'v' ? 2 : 6);
    long elegidaLista = -1;
    if (que[0] == 'l') {
      const size_t dp = resto.find(':');
      if (dp == std::string::npos) return false;
      elegidaLista = std::atol(resto.substr(0, dp).c_str());
      resto = resto.substr(dp + 1);
    }
    const size_t dp = resto.find(':');
    if (dp == std::string::npos) return false;
    const std::string nom = resto.substr(0, dp), clave = resto.substr(dp + 1);
    efectos::Efecto *e = a.buscar(nom);
    const auto disp = efectos::disponibles();
    const auto it = disp.find(nom);
    if (!e || it == disp.end()) return false;
    const efectos::Descripcion d = efectos::describir(it->second);
    for (const efectos::Control &c : d.controles)
      for (int k = 0; k < c.componentes && k < 4; k++) {
        if (efectos::claveDe(c, k) != clave) continue;
        std::string texto;
        if (c.tipo == efectos::Control::Bool) {
          const bool ahora = efectos::valorDe(*e, c, k) <= 0.5f;
          texto = ahora ? "true" : "false";
          dicho = c.rotulo + ": " + idioma::tr(ahora ? "Encendido" : "Apagado");
        } else if (c.tipo == efectos::Control::Lista) {
          const long o = elegidaLista >= 0 ? elegidaLista : sub;
          if (o < 0 || (size_t)o >= c.opciones.size()) return false;
          texto = std::to_string(o);
          dicho = c.rotulo + ": " + c.opciones[(size_t)o];
        } else {
          float v = c.minimo + std::clamp(frac, 0.0f, 1.0f) * (c.maximo - c.minimo);
          if (c.paso > 0.0f) v = c.minimo + std::round((v - c.minimo) / c.paso) * c.paso;
          if (c.tipo == efectos::Control::Entero) v = std::round(v);
          texto = numeroEfecto(v, c);
          dicho = c.rotulo + " " + texto;
        }
        e->fijar(clave, texto);
      }
    if (dicho.empty()) return false;
  } else {
    return false;
  }
  std::string err;
  if (!efectos::guardar(app, a, &err)) {
    if (aviso) *aviso = idioma::trf("no se pudo guardar: {}", {err});
    return false;
  }
  if (aviso) *aviso = dicho;
  return true;
}

void juegoDelPanel(const std::string &appid) { g_juegoDelPanel = appid; }
static std::string depthGameKey() { return !g_juegoDelPanel.empty() ? g_juegoDelPanel : depthmem::keyOf(depthmem::layerPid()); }
void sobreVideo(bool si) { g_sobreVideo = si; }

/* (v1.18) The screens, to the panel (see pantallas.h). The chosen one is the 3D one if there is one (it goes first) until
   another is clicked; with one that does not do 3D, `sin3D`: the 3D tab and its tiles go grey and the panel stays as a
   manager of games, effects and integrations. Knowing of none (the kernel could not be read) nothing is turned off.
   ODYSSEYVK_HUD_PANTALLA=N chooses it for the dumps */
static int g_pantallaElegida = -1;
struct GameDisplayChoice {
  std::string connector;
  std::string identity;
};
static GameDisplayChoice g_gameDisplaySelection;
static GameDisplayChoice g_viewerDisplay;
static bool g_gameDisplayDirty = true;
static std::map<std::string, std::string> g_panelDisplaySettings;
static std::vector<pantallas::Pantalla> g_pantallasVistas;
static std::chrono::steady_clock::time_point g_panelDisplayScan{};
static std::string selectedLaunchOutput() { return conectorDePantalla(g_pantallaElegida); }

static GameDisplayChoice resolveSelectedGameDisplay(const std::vector<pantallas::Pantalla> &displays,
                                                     const std::map<std::string, std::string> &settings) {
  auto setting = [&](const char *key) {
    const auto it = settings.find(key);
    return it == settings.end() ? std::string() : it->second;
  };
  const GameDisplayChoice saved{setting("pantalla_hub"), setting("game_display_identity")};
  const GameDisplayChoice fallback{setting("pantalla"), {}};
  const GameDisplayChoice *choices[] = {&g_gameDisplaySelection, &g_viewerDisplay, &saved, &fallback};
  for (const GameDisplayChoice *choice : choices) {
    if (choice->connector.empty()) continue;
    // Keep the request so the service can resolve the saved identity when the inventory returns.
    if (displays.empty()) return *choice;
    const std::string output = pantallas::resolveGameDisplay(choice->connector, choice->identity, displays);
    if (!output.empty() && std::any_of(displays.begin(), displays.end(), [&](const pantallas::Pantalla &display) {
          return display.conector == output;
        })) return {output, {}};
  }
  return {};
}

static handover::LaunchTarget gameLaunchTarget(const std::string &id, const std::string &connector) {
  const auto displays = pantallas::lista();
  std::string output = connector;
  if (output.empty()) {
    const bool panelSelection = g_pantallaElegida >= 0;
    const auto settings = panelSelection ? g_panelDisplaySettings : ajuste::leerServeConf();
    const GameDisplayChoice selected = resolveSelectedGameDisplay(displays, settings);
    if (displays.empty()) return {selected.connector, id, 0, selected.identity};
    output = selected.connector;
    if (output.empty() && panelSelection && !displays.empty()) output = displays.front().conector;
  }
  return {output, id, 0, pantallas::gameDisplayIdentity(output, displays)};
}

namespace {
static const std::vector<pantallas::Pantalla> &seenScreens() {
  if (g_pantallasVistas.empty() && g_panelDisplayScan == std::chrono::steady_clock::time_point{})
    g_pantallasVistas = pantallas::lista();
  return g_pantallasVistas;
}

/* (3.0.44) the monitor and camera the head is calibrated for here: the first 3D monitor, and the camera the tracker says it uses */
void calTarget(std::string *key, std::string *model, std::string *camera) {
  *key = *model = std::string(), *camera = "monitor";
  for (const pantallas::Pantalla &p : g_pantallasVistas)
    if (p.clase != pantallas::Normal) {
      *key = pantallas::keyOf(p.conector, g_pantallasVistas), *model = p.nombre;
      break;
    }
  headshare::Source src;
  if (headshare::readSource(src) && src.kind != headshare::Source::Monitor) *camera = "webcam";
  /* (3.1.2) the face mesh's angles have a calibration of their own (head_calibration.h, Tracker::cameraKey) */
  headshare::Angles angles;
  if (*camera == "monitor" && headshare::readAngles(angles, 2.0) && angles.mesh) *camera = "monitor-mesh";
}
}  // namespace
std::vector<std::string> allOptions() {
  return {"shaderhub_rendimiento", "hud_plano", "rastreo", "fps_juego", "buscar_actualizacion", "menu_idioma"};
}

void elegirPantalla(int cual) {
  const std::string connector = conectorDePantalla(cual);
  if (connector.empty()) return;
  g_pantallaElegida = cual;
  g_gameDisplaySelection = {connector, pantallas::gameDisplayIdentity(connector, g_pantallasVistas)};
  g_gameDisplayDirty = true;
  std::string error;
  if (ajuste::fijarEnServeConf({{"pantalla_hub", connector}, {"game_display_identity", g_gameDisplaySelection.identity}}, &error)) {
    g_panelDisplaySettings["pantalla_hub"] = connector;
    g_panelDisplaySettings["game_display_identity"] = g_gameDisplaySelection.identity;
  } else {
    std::fprintf(stderr, "[settings] Could not save the selected game display: %s\n", error.c_str());
  }
}
std::string notaDePantalla(int clase, bool ahora) {
  return idioma::tr(clase == 1   ? "Pantalla 3D: todo SpatialHub"
                    : clase == 2 ? "Monitor 3D sin gafas que SpatialHub aún no sabe poner en 3D: va como una pantalla normal"
                                 : "Pantalla sin 3D: juegos, efectos e integraciones; lo del 3D, apagado") +
         std::string(" · ") + idioma::tr(ahora ? "el panel pasa a esta pantalla, y lo que lances desde aquí se abre en ella" : "el hub se abre en ella desde la próxima vez");
}
std::string conectorDePantalla(int cual) {
  return cual >= 0 && (size_t)cual < g_pantallasVistas.size() ? g_pantallasVistas[(size_t)cual].conector : std::string();
}
std::string keyOfScreen(int which) { return pantallas::keyOf(conectorDePantalla(which), g_pantallasVistas); }

/* (2.6.20) what the Offload section shows for a monitor, and what its rows are answered with (offload.h) */
struct OffloadView {
  std::vector<offload::Card> cards;     /* the computer's */
  std::vector<offload::Card> render;    /* «Tarjeta de render», in the row's order: the monitor's first, then the other dedicated ones */
  std::string displayPci, drawingPci;   /* the card this monitor hangs from, and the one the games are drawn on */
  offload::Choice choice;               /* what is kept for this monitor */
  offload::Plan plan;                   /* what comes of it */
  offload::Layout layout;               /* (3.0.28) the cards' roles: output, render and the other one */
  offload::Load load;                   /* (3.0.28) what the figures are worked out for */
  bool second = false;                  /* there is a card opposite to the monitor's */
  bool neuralSplit = false;             /* a known split with the viewer module available for Automatic */
  bool beamApplies = false;             /* ShaderBeam is for this kind of screen */
  int width = 0, height = 0;            /* the monitor's own resolution, for the figures */
  std::string liveWeft, liveViewer;     /* what the viewer on this monitor says it is doing now, if one is open */
  std::string liveCompose;              /* (3.0.28) Weft whole on the other card, as the viewer says it goes */
};
static std::string offloadRouteLabel(const OffloadView &view) {
  if (!view.second) return idioma::tr("Una sola tarjeta");
  if (view.layout.split)
    return idioma::trf("Juego en {} → pantalla en {}", {view.layout.render.name, view.layout.output.name});
  return idioma::trf("Juego y pantalla en {}", {view.layout.output.name});
}

/* (3.0.28) how busy each card is (NVML; amdgpu through monitor::leer), for Automatic: read again every 5 s */
static void offloadBusy(std::vector<offload::Card> &cards) {
  static std::vector<monitor::Tarjeta> seen;
  static std::time_t read = 0;
  if (std::time(nullptr) - read >= 5) read = std::time(nullptr), seen = monitor::leer().tarjetas;
  for (const monitor::Tarjeta &t : seen)
    for (offload::Card &c : cards)
      if (!t.nombre.empty() && !c.name.empty() && (c.name.find(t.nombre) != std::string::npos || t.nombre.find(c.name) != std::string::npos)) c.busy = t.uso;
}
static OffloadView offloadView(const std::string &connector, const std::string &key, const std::string &app = {}) {
  OffloadView o;
  o.cards = integ::offloadCards();
  offloadBusy(o.cards);
  o.displayPci = pciDeConector(connector);
  o.choice = offload::of(key, "");
  for (const pantallas::Pantalla &p : g_pantallasVistas)
    if (p.conector == connector) o.beamApplies = pantallas::digitalFlatPanelForBeam(p), o.width = p.ancho, o.height = p.alto;
  const offload::Card *display = offload::byPci(o.cards, o.displayPci);
  o.second = display && offload::opposite(o.cards, o.displayPci) != nullptr;
  if (display) o.render.push_back(*display);
  for (const offload::Card &c : o.cards)
    if (c.dedicated && c.pci != o.displayPci && display) o.render.push_back(c);
  /* A game can choose another render card, including going back to this monitor's card. */
  static std::filesystem::file_time_type stamp{};
  static integ::Estado saved;
  std::error_code ec;
  if (const auto now = std::filesystem::last_write_time(integ::rutaConf(), ec); ec || now != stamp) {
    stamp = ec ? std::filesystem::file_time_type{} : now;
    saved = integ::cargar();
  }
  const auto drawing = [&](const integ::Ajustes &settings) {
    const auto it = settings.find("tarjeta_render");
    return offload::drawingCard(o.cards, it == settings.end() ? std::string() : strTrim(it->second), o.displayPci);
  };
  o.drawingPci = app.empty() ? drawing(saved.todos) : drawing(integ::efectivo(saved, app));
  if (!app.empty()) {
    const auto game = neuraloffload::nowOf(app);
    o.drawingPci = offload::gameDevice(o.cards, game.gamePci, o.drawingPci, "", o.drawingPci);
  }
  o.layout = offload::layoutOf(o.cards, o.drawingPci, o.displayPci);
  o.neuralSplit = o.layout.split && !neuralviewer::installedModule().empty();
  /* the figures: this screen at its size, the games' frame generation by default on it, 60 real frames and 165 Hz until a
     viewer open on it says its own */
  {
    const fgdefaults::Scope fg = fgdefaults::of(false, key);
    o.load.w = o.width > 0 ? o.width : 3840, o.load.h = o.height > 0 ? o.height : 2160;
    o.load.mult = std::max(2, fg.multiplier), o.load.mailbox = fg.present == 1, o.load.weft = true;
    o.load.beamApplies = o.beamApplies;
    o.load.beam = o.beamApplies && efectos::cargar(std::string()).haz.forOutput(false).puesto;
    o.load.effects = efectos::cargar(std::string()).puestos;
  }
  /* the viewer's own word, if it is open on this monitor and its state is fresh (written every half second) */
  struct stat state {};
  if (::stat(ajuste::rutaEstado().c_str(), &state) == 0 && std::time(nullptr) - state.st_mtime <= 3) {
    const auto told = ajuste::leerEstado();
    const auto out = told.find("viewer_output");
    if (out != told.end() && out->second == connector) {
      if (const auto v = told.find("hz_panel"); v != told.end() && std::atof(v->second.c_str()) > 1.0) o.load.hz = std::atof(v->second.c_str());
      if (const auto v = told.find("real_fps"); v != told.end() && std::atof(v->second.c_str()) > 1.0) o.load.fps = std::atof(v->second.c_str());
      if (const auto v = told.find("offload_compose"); v != told.end()) {
        /* «name · first ms · shown · late» */
        std::vector<std::string> part;
        for (std::string rest = v->second; !rest.empty();) {
          const size_t cut = rest.find(" · ");
          part.push_back(strTrim(rest.substr(0, cut)));
          rest = cut == std::string::npos ? std::string() : rest.substr(cut + std::strlen(" · "));
        }
        if (part.size() == 4)
          o.liveCompose = idioma::trf("Ahora: Weft entero en la {}; la primera imagen vuelve en {} ms · {} mostradas, {} tarde",
                                      {part[0], conDecimal(std::atof(part[1].c_str()), 1), part[2], part[3]});
      }
      if (const auto v = told.find("offload_viewer"); v != told.end()) o.liveViewer = v->second;
      if (const auto f = told.find("offload_weft"); f != told.end()) {
        /* «name · ms · came · measured here» */
        std::vector<std::string> part;
        for (std::string rest = f->second; !rest.empty();) {
          const size_t cut = rest.find(" · ");
          part.push_back(strTrim(rest.substr(0, cut)));
          rest = cut == std::string::npos ? std::string() : rest.substr(cut + std::strlen(" · "));
        }
        if (part.size() == 4)
          o.liveWeft = idioma::trf("Ahora: el flujo vuelve en {} ms · {} de la otra tarjeta, {} medidos aquí", {conDecimal(std::atof(part[1].c_str()), 1), part[2], part[3]});
      }
    }
  }
  o.plan = offload::plan(o.cards, o.drawingPci, o.displayPci, o.choice, o.load);
  return o;
}

/* (3.0.28) Ajustes › Offload, a row per stage (offload.h). Each choice is named by the card's role with the card in brackets, so
   that it means the same whichever card the monitor hangs from */
static std::string offloadRole(const offload::Layout &l, offload::Where w) {
  if (w == offload::kOther)
    return l.split ? idioma::trf("Tarjeta de render ({})", {l.other.name}) : idioma::trf("Otra tarjeta ({})", {l.other.name});
  return l.split || !l.second ? idioma::trf("Tarjeta de salida ({})", {l.output.name}) : idioma::trf("Tarjeta de salida y render ({})", {l.output.name});
}
static std::string offloadReason(offload::Reason r) {
  switch (r) {
    case offload::kChosen: return idioma::tr("elegido aquí");
    case offload::kOneCard: return idioma::tr("una sola tarjeta");
    case offload::kOneWay: return idioma::tr("camino de ida: ningún cuadro vuelve");
    case offload::kPicturePerRefresh: return idioma::tr("en la otra, cada imagen cruzaría en cada refresco");
    case offload::kNarrowLink: return idioma::tr("Enlace PCIe insuficiente o sin mediciones");
    case offload::kLinkFull: return idioma::tr("llenaría el enlace");
    case offload::kRenderIdle: return idioma::tr("la tarjeta que dibuja no va llena");
    case offload::kOtherBusy: return idioma::tr("la otra tarjeta está ocupada");
    case offload::kFits: return idioma::tr("cabe en el enlace y la otra está libre");
    case offload::kWithViewer: return idioma::tr("va con el visor");
    case offload::kNeedsViewer: return idioma::tr("solo puede ir con el visor");
    case offload::kWithCompose: return idioma::tr("va con la composición");
    case offload::kOff: return idioma::tr("está apagado");
    default: return std::string();
  }
}
/* «N cuadros/s a la X, M de vuelta · enlace de la Y (PCIe 4.0 x4): 62 % · con x8: 31 %», the narrower link's share */
static std::string offloadTrafficText(const OffloadView &o, const offload::Traffic &t, bool roundTrip) {
  const offload::Layout &l = o.layout;
  if (!t.any()) return idioma::trf("Nada: todo en la {}", {l.output.name});
  std::string what;
  if (t.framesToOther > 0.0 || t.framesToOutput > 0.0)
    what = idioma::trf("{} cuadros/s a la {} · {} a la {}", {conDecimal(t.framesToOther, 0), l.other.name, conDecimal(t.framesToOutput, 0), l.output.name});
  else
    what = idioma::trf("{} MB/s allí, {} de vuelta", {conDecimal(t.toOther / 1e6, 0), conDecimal(t.toOutput / 1e6, 0)});
  const bool otherWorse = t.otherShare >= t.outputShare;
  const offload::Card &c = otherWorse ? l.other : l.output;
  const double share = otherWorse ? t.otherShare : t.outputShare, share8 = otherWorse ? t.otherShare8 : t.outputShare8;
  std::string text = what + " · " + idioma::trf("enlace de la {} ({}): {} %", {c.name, offload::linkText(c), conDecimal(share * 100.0, 0)});
  if (share8 > 0.0) text += " · " + idioma::trf("con x8: {} %", {conDecimal(share8 * 100.0, 0)});
  if (roundTrip) text = idioma::tr("ida y vuelta, más caro") + std::string(" · ") + text;
  if (offload::narrow(l.other) || offload::narrow(l.output)) text = idioma::tr("enlace x4: no recomendado") + std::string(" · ") + text;
  return text;
}
/* the same, short, for a row whose label already names the other card: «60 cuadros/s allí, 105 de vuelta · enlace … · con x8 …».
   What the row adds to `base` (the one-way crossing that is there anyway when the games are drawn on the other card), and the
   links as they would be with it */
static std::string offloadRowTraffic(const OffloadView &o, const offload::Traffic &t, const offload::Traffic &base) {
  const offload::Layout &l = o.layout;
  const double framesThere = t.framesToOther - base.framesToOther, framesBack = t.framesToOutput - base.framesToOutput;
  std::string text = framesThere > 0.0 || framesBack > 0.0
                         ? idioma::trf("{} cuadros/s allí, {} de vuelta", {conDecimal(framesThere, 0), conDecimal(framesBack, 0)})
                         : idioma::trf("{} MB/s allí, {} de vuelta", {conDecimal((t.toOther - base.toOther) / 1e6, 0), conDecimal((t.toOutput - base.toOutput) / 1e6, 0)});
  const bool otherWorse = t.otherShare >= t.outputShare;
  const offload::Card &c = otherWorse ? l.other : l.output;
  const double share = otherWorse ? t.otherShare : t.outputShare, share8 = otherWorse ? t.otherShare8 : t.outputShare8;
  text += " · " + idioma::trf("enlace de la {} ({}): {} %", {c.name, offload::linkText(c), conDecimal(share * 100.0, 0)});
  if (share8 > 0.0) text += " · " + idioma::trf("con x8: {} %", {conDecimal(share8 * 100.0, 0)});
  return text;
}
/* the stages chosen on the other card, and what they clash with (option_conflicts.h) */
static optconflict::State offloadConflicts(const OffloadView &o) {
  optconflict::State s;
  s.set(optconflict::kSecondCard, o.second);
  s.set(optconflict::kOffViewer, o.choice[offload::kViewer] == offload::kOther);
  s.set(optconflict::kOffAnalysis, o.choice[offload::kAnalysis] == offload::kOther);
  s.set(optconflict::kOffCompose, o.choice[offload::kCompose] == offload::kOther);
  s.set(optconflict::kOffEffects, o.choice[offload::kEffects] == offload::kOther);
  s.set(optconflict::kOffBeam, o.choice[offload::kBeam] == offload::kOther);
  s.set(optconflict::kBeamOutput, o.choice[offload::kBeam] == offload::kOutput);
  /* everybody's ShaderBeam painting a frame over several refreshes (beamRepeats): it asks for each refresh's frame at once */
  s.set(optconflict::kBeamMultiRefresh, o.beamApplies && beamRepeats(efectos::cargar(std::string()).haz.forOutput(false)));
  return s;
}
static optconflict::Opt offloadOpt(offload::Stage stage, offload::Where w) {
  if (w == offload::kOther) {
    static const optconflict::Opt kOff[offload::kStages] = {optconflict::kOffViewer, optconflict::kOffAnalysis, optconflict::kOffCompose,
                                                            optconflict::kOffEffects, optconflict::kOffBeam};
    return kOff[stage];
  }
  if (w == offload::kOutput && stage == offload::kBeam) return optconflict::kBeamOutput;
  return optconflict::kCount;
}
/* why `w` cannot be chosen for `stage` now (empty: it can) */
static std::string offloadRefusal(const OffloadView &o, offload::Stage stage, offload::Where w) {
  const optconflict::Opt opt = offloadOpt(stage, w);
  return opt == optconflict::kCount ? std::string() : conflictWhy(offloadConflicts(o), opt);
}
static void offloadStageRow(const OffloadView &o, offload::Stage stage, const optconflict::State &cs, Hud::ItemPanel &r, Hud::ItemPanel *figures) {
  const offload::Layout &l = o.layout;
  const offload::Decision &d = o.plan.decision;
  r.tipo = Hud::ItemPanel::Opciones;
  r.rotulo = stage == offload::kViewer     ? idioma::tr("Visor completo")
             : stage == offload::kAnalysis ? idioma::tr("Weft: análisis")
             : stage == offload::kCompose  ? idioma::tr("Weft: composición")
                                           : std::string("ShaderBeam");
  if (!o.second) {
    r.tipo = Hud::ItemPanel::Info, r.nota = idioma::tr("Una sola tarjeta: no hay otra a la que llevarlo"), r.apagado = true;
    return;
  }
  const offload::Where now = d[stage];
  r.opciones = {idioma::tr("Automático"), offload::cardLabel(o.cards, l.output), offload::cardLabel(o.cards, l.other)};
  r.elegido = (int)o.choice[stage];
  r.estadosOpc = {0, 0, 0};
  r.ayudas = {idioma::trf("Automático: {}", {offloadRole(l, now)}), offloadRole(l, offload::kOutput), offloadRole(l, offload::kOther)};
  for (int w = 1; w <= 2; w++) {
    const auto opt = offloadOpt(stage, (offload::Where)w);
    if (opt == optconflict::kCount || optconflict::check(cs, opt).allowed) continue;
    r.estadosOpc[(size_t)w] = 2;
    r.ayudas[(size_t)w] = conflictWhy(cs, opt);
  }
  if (stage == offload::kViewer)
    r.ayuda = idioma::tr("El visor entero (la trama, ShaderBeam, los efectos y Weft) en una tarjeta: cada cuadro real cruza a ella y, si no es la de salida, cada imagen terminada cruza de vuelta en cada refresco. Vale desde la siguiente sesión.");
  else if (stage == offload::kAnalysis)
    r.ayuda = idioma::tr("Weft mide el movimiento entre cuadros: va la luminancia del cuadro real (1 MB) y vuelve el flujo (4 MB), una vez por cuadro real. La composición se queda donde esté.");
  else if (stage == offload::kCompose)
    r.ayuda = idioma::tr("Weft entero, análisis y composición: el cuadro real cruza y solo vuelven los cuadros generados que se van a mostrar, como mucho uno por refresco (en Mailbox, el más nuevo; los que Mailbox tiraría no se hacen ni cruzan). Quita a la tarjeta de salida la composición de cada cuadro generado a cambio de subirlo.");
  else
    r.ayuda = idioma::tr("ShaderBeam es el último paso de la trama y va en cada refresco: corre donde trama el visor. En la otra tarjeta, lleva allí el visor entero mientras ShaderBeam está encendido.");
  const bool onRestart = stage == offload::kBeam || stage == offload::kViewer;
  r.nota = idioma::tr(onRestart ? "Al volver a abrir el visor" : "en vivo");
  if (d.why[stage] == offload::kWithViewer && stage != offload::kBeam)
    r.nota = idioma::tr("va con el visor");
  if (d.why[stage] == offload::kWithCompose) r.nota = idioma::tr("va con la composición");
  if (stage == offload::kBeam)
    r.nota = idioma::tr("ShaderBeam comparte tarjeta con el visor.");
  if (stage == offload::kBeam && !o.load.beam)
    r.nota = std::string(idioma::tr("Apagado")) + " · " + r.nota;
  else if (o.choice[stage] == offload::kAuto || o.choice[stage] != now)
    r.nota += " · " + r.opciones[(size_t)now];
  if (!figures) return;
  /* The diagnostics show what each stage would cost on the other card and what Automatic chose. */
  std::string note = offloadRowTraffic(o, offload::rowTraffic(l, stage, o.load), offload::baseTraffic(l, o.load));
  if (stage == offload::kCompose && o.load.weft)
    note += " · " + idioma::trf("aquí se componen {} cuadros/s; allí, solo los {} que se muestran",
                                {conDecimal(offload::composedPerSecond(o.load), 0), conDecimal(offload::generatedBackPerSecond(o.load), 0)});
  note += " · " + std::string(idioma::tr("ida y vuelta, más caro"));
  note += " · " + (d.automatic[stage] ? idioma::trf("Automático: {}", {offloadReason(d.why[stage])}) : offloadReason(d.why[stage]));
  if (stage == offload::kCompose && !o.liveCompose.empty()) note = o.liveCompose + " · " + note;
  if (stage == offload::kAnalysis && !o.liveWeft.empty() && o.liveCompose.empty()) note = o.liveWeft + " · " + note;
  if (stage == offload::kViewer && !o.liveViewer.empty()) note = idioma::trf("Ahora: el visor corre en la {}", {o.liveViewer}) + " · " + note;
  figures->tipo = Hud::ItemPanel::Info, figures->rotulo = r.rotulo + " · " + idioma::trf("En la {}", {l.other.name}), figures->nota = note;
  figures->ayuda = idioma::tr("Lo que elige Automático y por qué, y lo que cruzaría el enlace PCIe con esta fila en la otra tarjeta: cuadros por segundo en cada sentido y la parte del enlace más cargado, ahora y con las dos tarjetas en x8. Con el monitor en la tarjeta de render, todo lo que va a la otra vuelve.");
}

// A game can run compatible ReShade passes on its render device before capture.
// This is the same default that Effects and the game overlay inherit. It is
// independent of the per-monitor Vulkan viewer device and the Weft settings.
static void offloadGameEffects(const OffloadView &o, Hud::State &st, std::vector<std::string> &ids) {
  auto add = [&](Hud::ItemPanel row, const std::string &id) {
    st.items.push_back(std::move(row));
    ids.push_back(id);
  };
  auto settings = integ::efectivo(integ::cargar(), {});
  const bool inGame = settings["efectos_juego"] == "1";
  settings["efectos_juego"] = "1";
  const auto layer = integ::effectsOf(settings).layer;
  const bool usable = layer != launchdecision::EffectsLayer::None;
  const auto &viewer = o.plan.viewerMoves ? o.layout.other : o.layout.output;
  const auto gameName = offload::cardLabel(o.cards, o.layout.render);
  const auto viewerName = offload::cardLabel(o.cards, viewer);
  const std::string game = std::string(idioma::tr("En el juego")) + " · " + gameName;
  const std::string view = std::string(idioma::tr("En el visor")) + " · " + viewerName;
  Hud::ItemPanel row;
  row.tipo = Hud::ItemPanel::Opciones;
  row.rotulo = idioma::tr("Efectos (ReShade)");
  row.opciones = {view, game};
  row.elegido = inGame ? 1 : 0;
  row.estadosOpc = {0, usable ? 0 : 2};
  row.nota = usable ? idioma::tr("Se aplica al volver a abrir el juego") : idioma::tr("Hace falta vkDaedalus o vkBasalt instalado.");
  row.ayuda = idioma::tr("Solo los efectos compatibles pueden pasar al juego. Los que usan la profundidad del visor se quedan aquí.");
  row.ayudas = {idioma::tr("Sobre cada fotograma capturado, con la profundidad de la red o de DLSS y después de generar fotogramas. No se ven si compartes solo la ventana del juego (Discord)."),
                usable ? idioma::tr("La tarjeta de render aplica el efecto cuando se captura la ventana del juego. Con captura directa, se queda en el visor.") : row.nota};
  add(row, "offload_game_effects");

  const auto profile = efectos::cargar({});
  const auto count = std::count_if(profile.lista.begin(), profile.lista.end(), [](const auto &fx) { return fx.activo; });
  if (!count) return;
  const bool open = seccionesAbiertas().count("offload-shaders") != 0;
  Hud::ItemPanel header;
  header.tipo = Hud::ItemPanel::Seccion;
  header.plegable = header.talCual = header.nested = true;
  header.valor = open;
  header.rotulo = idioma::tr("Tarjeta por efecto");
  header.nota = std::to_string(count);
  add(header, "plegar:offload-shaders");
  if (!open) return;

  const auto locations = activeEffectRoutes({}, profile);
  const auto plan = efectos::partitionEffects(profile.lista, locations.inherited, locations.gameFiles, locations.depthEffects);
  std::set<std::string> shown;
  for (size_t i = 0; i < profile.lista.size(); ++i) {
    const auto &fx = profile.lista[i];
    if (!fx.activo || !shown.insert(fx.nombre).second) continue;
    auto one = effectRouteRow(profile, i, locations);
    one.rotulo = fx.nombre;
    one.nested = true;
    const bool gamePass = std::find(plan.game.begin(), plan.game.end(), fx.nombre) != plan.game.end();
    one.opciones = {idioma::tr("Ajuste general"), game, view};
    one.nota = gamePass ? game : view;
    if (one.estadosOpc[1] == 2) one.nota = one.ayudas[1];
    if (!profile.puestos) one.nota += " · " + std::string(idioma::tr("efectos apagados"));
    add(std::move(one), "offload_fx:" + fx.nombre);
  }
}

/* (3.0) «Renderizado neuronal: tarjeta» (neural_offload.h): which card runs our own network, with Neural Forge's four ways and
   their help, the figures of the round trip at the network's size on this screen (now, and with both cards at x8), and what
   the plugin in a running game says it does. In the Offload section for the monitor; on a game's page as its own choice */
static bool neuralLocationLabels(Hud::ItemPanel &row, const std::string &app) {
  const auto connector = conectorDePantalla(g_pantallaElegida);
  const auto key = keyOfScreen(g_pantallaElegida);
  const auto scope = app.empty() && neuralPageSpeaksForGame(app) ? g_juegoDelPanel : app;
  const auto view = offloadView(connector, key, scope);
  if (!view.second || row.opciones.size() != 3) return false;
  const auto choice = neuraloffload::read(scope, key, view.choice.neural, view.neuralSplit);
  const auto live = scope.empty() ? neuraloffload::Now{} : neuraloffload::nowOf(scope);
  const offload::Card *viewer = nullptr;
  bool running = false;
  for (const auto &claim : neuralviewer::claimsNow()) {
    if (claim.output != connector || claim.content != neuralviewer::Game || scope.empty() || claim.app != scope) continue;
    const auto *card = offload::byPci(view.cards, claim.viewerPci);
    if (!card) continue;
    viewer = card;
    const auto now = neuralViewerNow();
    if (neuralviewer::activeGamePass(now.pid == claim.pid ? now : neuralviewer::statusNow(3.0, claim.pid), claim, scope, connector)) {
      running = true;
      break;
    }
  }
  const auto name = [&](const offload::Card &card, bool confirmed) {
    return " · " + offload::cardLabel(view.cards, card) + (confirmed ? std::string() : " (" + std::string(idioma::tr("Perfil")) + ")");
  };
  const auto game = name(view.layout.render, live.gamePci == view.layout.render.pci);
  const auto &screenCard = viewer ? *viewer : view.plan.viewerMoves ? view.layout.other : view.layout.output;
  const auto display = name(screenCard, running);
  row.opciones[0] += game;
  row.opciones[2] += display;
  // The game profile may feed the viewer automatically. Keep the saved option
  // index (editing it would change profiles), label the actual compute route.
  const bool viaViewer = live.now == "second" ||
      (live.now.empty() && ((running && row.elegido == 1) ||
        (view.neuralSplit && !view.plan.viewerMoves &&
         (choice.mode == neuraloffload::Auto || choice.mode == neuraloffload::SecondShows))));
  if (viaViewer && row.estadosOpc[1] != 2) {
    const bool automatic = live.mode.empty() ? choice.mode == neuraloffload::Auto : live.mode == "auto";
    row.opciones[1] = std::string("SpatialHub · ") + (automatic ? std::string(idioma::tr("Auto")) + " → " : "") +
                      idioma::tr("En el visor") + display;
    row.ayudas[1] = idioma::tr("El visor procesa el cuadro con el perfil del juego. La GPU indicada ejecuta el modelo.");
  } else if (live.now == "roundtrip" && offload::byPci(view.cards, live.cardPci)) {
    row.opciones[1] = "SpatialHub · " + idioma::trf("{} · ida y vuelta", {offload::cardLabel(view.cards, *offload::byPci(view.cards, live.cardPci))});
  } else row.opciones[1] += game;
  if (running && (row.elegido == 1 || row.elegido == 2))
    row.rotulo = idioma::tr("Ahora");
  return true;
}

static Hud::ItemPanel neuralOffloadRow(const OffloadView &o, const neuraloffload::Selection &choice, const std::string &app, bool includeFigures = true) {
  Hud::ItemPanel r;
  r.tipo = Hud::ItemPanel::Opciones, r.rotulo = idioma::tr("Renderizado neuronal: tarjeta"), r.propio = choice.own;
  const offload::Card *game = offload::byPci(o.cards, o.drawingPci);
  const offload::Card *other = offload::opposite(o.cards, o.drawingPci);
  const offload::Card *display = offload::byPci(o.cards, o.displayPci);
  const std::string gameName = game ? offload::cardLabel(o.cards, *game) : std::string(idioma::tr("la del juego"));
  const std::string otherName = other ? offload::cardLabel(o.cards, *other) : std::string("—");
  const std::string viewerName = o.layout.split ? offload::cardLabel(o.cards, o.layout.output) : otherName;
  r.opciones = {idioma::tr("Automática"), idioma::trf("La del juego · {}", {gameName}), idioma::trf("{} · ida y vuelta", {otherName}),
                idioma::trf("{} · la muestra ella", {viewerName})};
  r.elegido = choice.mode;
  r.ayudas.push_back(o.neuralSplit ? idioma::trf("Los juegos se dibujan en la {} y la pantalla cuelga de la {}: el cuadro cruza a ella de todos modos, así que el modelo corre allí, en el visor, sobre el cuadro terminado («la muestra ella»).",
                                         {gameName, display->name})
                           : idioma::trf("Empieza en la {}, mide cuánto tarda el modelo y cuánto costaría la ida y vuelta por el enlace PCIe, y la prueba unos segundos si sale a cuenta; se queda con la que dé más cuadros. Cada cambio son un par de segundos sin modelo.",
                                         {gameName}));
  r.ayudas.push_back(idioma::tr("Todo en la tarjeta que dibuja el juego: sin cruces ni retraso. El modelo le quita tiempo de cuadro al juego."));
  r.ayudas.push_back(idioma::trf("El modelo corre en la {}. Solo cruza lo que el modelo necesita, a su resolución (nunca la imagen entera): de ida la imagen reducida y el retoque anterior, de vuelta el retoque nuevo. El retoque llega uno o dos cuadros tarde y se lleva con el movimiento del juego; nada se muestra más tarde y el juego no espera a la otra tarjeta. Pide vectores de movimiento y un solo pase.",
                                 {otherName}));
  r.ayudas.push_back(idioma::trf("La {} corre el modelo en el visor, sobre el cuadro terminado, y lo muestra: el juego no hace nada. Sirve cuando la pantalla cuelga de ella (o con «ShaderBeam: el visor en la otra tarjeta»): el cuadro ya cruza una vez y no vuelve.",
                                 {viewerName}));
  r.estadosOpc = {0, app.empty() && o.neuralSplit ? 2 : 0, other ? 0 : 2, other ? 0 : 2};
  if (!other) {
    r.nota = idioma::tr("Una sola tarjeta: corre en la del juego");
    return r;
  }
  if (!includeFigures) return r;
  /* the figures: the network at DLSS Quality's input on this screen, at the frame rate of its refresh up to 120 */
  const int sw = o.width > 0 ? o.width : 3840, sh = o.height > 0 ? o.height : 2160;
  const int fw = sw * 2 / 3, fh = sh * 2 / 3;
  const neuraloffload::Estimate now = neuraloffload::estimate((double)fw * fh, *game, *other, 0.0, 60.0);
  const neuraloffload::Estimate x8 = neuraloffload::estimate((double)fw * fh, *game, *other, 0.0, 60.0, 8);
  std::string note;
  if (now.known)
    note = idioma::trf("{}x{}: {} + {} MB · {} ms en la del juego · respuesta en {} ms · con x8: {} y {} ms",
                       {std::to_string(fw), std::to_string(fh), conDecimal(now.outMb, 1), conDecimal(now.backMb, 1), conDecimal(now.gameMs, 1),
                        conDecimal(now.latencyMs, 1), conDecimal(x8.gameMs, 1), conDecimal(x8.latencyMs, 1)});
  if (offload::narrow(*other) || offload::narrow(*game)) note = idioma::tr("enlace x4: no recomendado") + std::string(" · ") + note;
  /* what the plugin in a running game says */
  const neuraloffload::Now live = neuraloffload::nowOf(app);
  if (live.found) {
    std::string said;
    if (live.now == "roundtrip")
      said = idioma::trf("ida y vuelta: {} ms en la del juego, modelo {} ms allí, respuesta en {} ms", {conDecimal(live.gameMs + live.sendMs, 1),
                                                                                                        conDecimal(live.netMs, 1), conDecimal(live.latencyMs, 1)});
    else if (live.now == "second") said = idioma::tr("la otra tarjeta lo corre en el visor");
    else if (live.now == "game") said = idioma::tr("en la tarjeta del juego");
    else said = live.now;
    if (!live.reason.empty() && live.now != "roundtrip") said += " (" + live.reason + ")";
    note = idioma::trf("Ahora: {}", {said}) + (note.empty() ? "" : " · " + note);
  }
  r.nota = note;
  return r;
}
/* the row as a drop-down (four long choices do not fit beside its name) and its figures in a row of their own under it */
static void dropDownWithFigures(Hud::ItemPanel &r, Hud::ItemPanel &figures) {
  figures = Hud::ItemPanel{};
  figures.tipo = Hud::ItemPanel::Info, figures.rotulo = idioma::tr("Ida y vuelta, estimado"), figures.nota = r.nota;
  figures.ayuda = idioma::tr("Lo que cruzaría el enlace PCIe con la ida y vuelta, a la resolución a la que corre el modelo con DLSS en Calidad en esta pantalla: de ida la imagen reducida y el retoque anterior (12 bytes por punto), de vuelta el retoque (4). «en la del juego» es lo que le cuesta a la tarjeta del juego cada cuadro; «respuesta», cuándo vuelve el retoque. Con x8: las dos tarjetas en enlaces de ocho carriles. Medido con un juego abierto, sale el tiempo real.");
  const bool chosen = r.elegido >= 0 && (size_t)r.elegido < r.opciones.size();
  r.tipo = Hud::ItemPanel::Desplegable;
  r.valorTexto = r.rotulo + ": " + (chosen ? r.opciones[(size_t)r.elegido] : std::string("…"));
  if (chosen && (size_t)r.elegido < r.ayudas.size()) r.ayuda = r.ayudas[(size_t)r.elegido];
  r.ayudas.assign(r.opciones.size(), std::string());
  r.estadosOpc.resize(r.opciones.size(), 0);
  r.nota.clear();
}
static const char *neuralGameCardHint() {
  return idioma::tr("Con el juego y la pantalla en tarjetas distintas, el monitor usa Automática. Puedes elegir la tarjeta del juego en su página.");
}
static bool setNeuralCard(const std::string &app, int option, std::string *notice) {
  if (option < neuraloffload::Auto || option > neuraloffload::SecondShows) return false;
  if (!app.empty() && integ::effectsViewerOnly(integ::cargar(), app)) {
    if (notice) *notice = idioma::tr("Escudo activo. Solo se usa el visor. Si el juego ya estaba abierto, reinícialo.");
    return false;
  }
  if (option == neuraloffload::RoundTrip) {
    if (const std::string why = neuralRefusal(app, optconflict::kRoundTrip); !why.empty()) {
      if (notice) *notice = why;
      return false;
    }
  }
  const std::string key = keyOfScreen(g_pantallaElegida);
  const OffloadView view = offloadView(conectorDePantalla(g_pantallaElegida), key, app);
  if (app.empty() && view.neuralSplit && option == neuraloffload::GameCard) {
    if (notice) *notice = neuralGameCardHint();
    return false;
  }
  std::string mode = neuraloffload::word(static_cast<neuraloffload::Mode>(option));
  if (!app.empty() && option == neuraloffload::read(app, key, view.choice.neural, view.neuralSplit).inherited) mode.clear();
  std::string error;
  if (!neuraloffload::write(app, key, mode, &error)) {
    if (notice) *notice = idioma::trf("No se pudo guardar: {}", {error});
    return false;
  }
  if (notice) *notice = app.empty() ? idioma::tr("El juego lo toma en un segundo; «la muestra ella» con el juego abierto pasa el modelo al visor")
                                    : idioma::tr("El juego lo toma en un segundo");
  return true;
}
static std::string fgScreenKey() { return keyOfScreen(g_pantallaElegida); }   /* (3.0.12) fg_defaults.h */
static std::string fgScreenName() {
  const std::string c = conectorDePantalla(g_pantallaElegida);
  return c.empty() ? std::string(idioma::tr("la pantalla del 3D")) : c;
}
/* (3.0.6) the pairs of SpatialHub's neural rendering in a game (`app` empty: everybody's) on the screen the hub shows
   (option_conflicts.h): our layer and the anticheat for «En el juego · SpatialHub», and the round trip with what it does not carry.
   As the files say them, and with the inactive side off; the clashes are noted once */
static std::pair<optconflict::State, optconflict::State> neuralConflicts(const std::string &app) {
  optconflict::State s;
  const integ::Estado e = integ::cargar();
  if (!app.empty()) {
    const optconflict::State game = optconflict::gameState(e, app);
    s.set(optconflict::kOwnLayer, game[optconflict::kOwnLayer]).set(optconflict::kAnticheat, game[optconflict::kAnticheat]);
  } else {
    s.set(optconflict::kOwnLayer);   /* everybody's page: each game has its own layer switch, said on its page */
  }
  const neuralown::Settings own = neuralOwnSettings(app);
  s.set(optconflict::kNeuralOurs, !neuralown::installedLibrary().empty() && own.enabled);
  const std::string key = keyOfScreen(g_pantallaElegida);
  const OffloadView view = offloadView(conectorDePantalla(g_pantallaElegida), key, app);
  s.set(optconflict::kRoundTrip, view.second && neuraloffload::read(app, key, view.choice.neural, view.neuralSplit).mode == neuraloffload::RoundTrip);
  s.set(optconflict::kExtraPasses, own.passes > 1);
  s.set(optconflict::kCompareModel, neuralLineChosen() && !own.compareModel.empty());
  const neuralfovea::Settings fv = foveaSettings(app.empty() ? std::string() : "app:" + app);
  s.set(optconflict::kFaces, fv.on);
  optconflict::State now = s;
  const std::vector<optconflict::Clash> clashes = optconflict::resolve(now);
  noteClashes("neural:" + (app.empty() ? std::string("all") : app) + "@" + key, clashes, now);
  return {s, now};
}
static bool neuralCardRow(const std::string &app, Hud::ItemPanel *row, Hud::ItemPanel *figures) {
  const std::string key = keyOfScreen(g_pantallaElegida);
  const OffloadView view = offloadView(conectorDePantalla(g_pantallaElegida), key, app);
  const auto choice = neuraloffload::read(app, key, view.choice.neural, view.neuralSplit);
  if (!app.empty() && view.second) {
    *row = neuralOffloadRow(view, choice, app);
    row->rotulo = idioma::tr("Tarjeta");
    dropDownWithFigures(*row, *figures);
    return true;
  }
  Hud::ItemPanel &t = *row;
  t = Hud::ItemPanel{};
  t.tipo = Hud::ItemPanel::Info, t.rotulo = idioma::tr("Tarjeta");
  static const char *kNames[] = {"Automática", "La del juego", "Ida y vuelta", "La muestra ella"};
  t.nota = view.second ? idioma::trf("{} · se elige en Ajustes › Offload", {idioma::tr(kNames[choice.mode])})
                       : std::string(idioma::tr("Una sola tarjeta: la del juego"));
  t.ayuda = idioma::tr("Qué tarjeta corre el modelo (la del juego, la otra con ida y vuelta, o la otra mostrando el cuadro) se elige por pantalla en Ajustes › Offload, junto a Weft y ShaderBeam; cada juego puede tener la suya en su página.");
  t.apagado = !view.second;
  return false;
}
static bool g_pantallasViejas = false;   /* read them again now (`sin_3d` was changed) */
void pantallaDeAhora(const std::string &conector) {
  if (g_viewerDisplay.connector == conector) return;
  g_viewerDisplay = {conector, {}};
  g_gameDisplayDirty = true;
}
namespace {
static const pantallas::Pantalla *chosenScreen() {
  const std::vector<pantallas::Pantalla> &v = seenScreens();
  return g_pantallaElegida >= 0 && (size_t)g_pantallaElegida < v.size() ? &v[(size_t)g_pantallaElegida] : nullptr;
}
static gsmode::Size chosen43() {
  const pantallas::Pantalla *p = chosenScreen();
  if (!p) return {};
  if (const gsmode::Size now = modeOf(p->conector); now.valid()) return aspect::squarer(now.w, now.h) ? now : gsmode::Size{};   /* (v1.92) as the system has it */
  if (!aspect::squarer(p->ancho, p->alto)) return {};
  const std::vector<std::string> v = sizesOfScreen(*p);
  gsmode::Size s;
  return !v.empty() && sizeOf(v.back(), s.w, s.h) ? s : gsmode::Size{p->ancho, p->alto};
}
}  // namespace
static time_t g_puertoHasta = 0;         /* «Portar el 3D» armed until then */
static void pantallasAlPanel(Hud::State &st) {
  static decltype(st.modes) discoveredModes;
  static bool testSelectionRead = false;
  const auto ahora = std::chrono::steady_clock::now();
  if (g_pantallasViejas || discoveredModes != st.modes || g_panelDisplayScan == std::chrono::steady_clock::time_point{} ||
      ahora - g_panelDisplayScan > std::chrono::seconds(3)) {
    g_pantallasViejas = false;
    discoveredModes = st.modes;
    g_pantallasVistas = pantallas::lista();
    g_panelDisplaySettings = ajuste::leerServeConf();
    g_panelDisplayScan = ahora;
    g_gameDisplayDirty = true;
  }
  const auto &v = g_pantallasVistas;
  if (g_gameDisplayDirty) {
    g_gameDisplayDirty = false;
    if (!testSelectionRead && !v.empty()) {
      testSelectionRead = true;
      if (const char *e = std::getenv("ODYSSEYVK_HUD_PANTALLA")) {
        const std::string output = conectorDePantalla(std::atoi(e));
        if (!output.empty()) g_gameDisplaySelection = {output, pantallas::gameDisplayIdentity(output, v)};
      }
    }
    if (g_viewerDisplay.identity.empty() && !g_viewerDisplay.connector.empty())
      g_viewerDisplay.identity = pantallas::gameDisplayIdentity(g_viewerDisplay.connector, v);
    g_pantallaElegida = pantallas::selectedIndex(v, resolveSelectedGameDisplay(v, g_panelDisplaySettings).connector);
  }
  st.pantallas.clear();
  for (const pantallas::Pantalla &p : v) st.pantallas.push_back({p.rotulo(), (int)p.clase, p.clase != pantallas::Normal || p.forzada});
  st.forced2D = pantallas::forzado2D();
  st.pantalla = g_pantallaElegida;
  /* (v1.18) with an unsupported 3D monitor connected, the button to ask for it to be ported */
  auto canBePorted = [](const pantallas::Pantalla &p) { return p.clase == pantallas::Candidata || p.trial; };
  st.puerto3d = std::any_of(v.begin(), v.end(), canBePorted);
  st.puerto3dArmado = st.puerto3d && g_puertoHasta > ::time(nullptr);
  st.sin3D = !v.empty() && v[(size_t)g_pantallaElegida].clase != pantallas::Con3D;
  /* (3.2.14) ShaderHub's switch in the chosen monitor's drop-down: what was chosen for it (shaderhub_choice.h) */
  st.shaderHubChoice = st.sin3D ? shaderHubChoice(pantallas::keyOf(v[(size_t)g_pantallaElegida].conector, v)) : -1;
  g_neuralScreen = st.sin3D ? pantallas::keyOf(v[(size_t)g_pantallaElegida].conector, v) : std::string();
  g_neuralScreenName = v.empty() ? std::string() : v[(size_t)g_pantallaElegida].rotulo();
  g_neuralScreenW = v.empty() ? 0 : v[(size_t)g_pantallaElegida].ancho, g_neuralScreenH = v.empty() ? 0 : v[(size_t)g_pantallaElegida].alto;
  /* (2.7.9) «Detalle donde miras»: this screen's key, its size in centimetres (its EDID's pitch, or its row's) and whether it is the 3D one */
  g_foveaScreen = v.empty() ? std::string() : pantallas::keyOf(v[(size_t)g_pantallaElegida].conector, v);
  g_foveaScreen3D = !st.sin3D;
  if (!v.empty()) {
    const pantallas::Pantalla &shown = v[(size_t)g_pantallaElegida];
    const double pitch = shown.edidPitch > 0.0 ? shown.edidPitch : shown.row ? shown.row->pxPcm : 0.0;
    g_foveaScreenCm[0] = pitch * shown.ancho, g_foveaScreenCm[1] = pitch * shown.alto;
  }
  /* (2.7.9) the values of before, one for every monitor, to the monitor they were set on (neural_fovea.h, migrate): the one
     whose size the panel kept, else the 3D monitor, else this one. Once a run: after it there is nothing left to move */
  static bool foveaMigrated = false;
  if (!foveaMigrated && !g_foveaScreen.empty()) {
    foveaMigrated = true;
    std::string fallback = g_foveaScreen;
    for (const pantallas::Pantalla &p : v)
      if (p.clase == pantallas::Con3D) {
        fallback = pantallas::keyOf(p.conector, v);
        break;
      }
    if (neuralfovea::migrate(fallback)) std::fprintf(stderr, "[panel] foveation: the settings of every monitor moved to their monitor's own\n");
  }
  g_neural3dName.clear();
  for (const pantallas::Pantalla &p : v)
    if (p.clase == pantallas::Con3D && g_neural3dName.empty()) g_neural3dName = p.rotulo();
  /* (2.0) Full 3D mode: with the 3D monitor chosen, and only where it can be done */
  static const bool canFull3d = [] {
    const char *fake = std::getenv("ODYSSEYVK_ENTORNO_PRUEBA");
    return entorno::full3d(fake ? entorno::deTexto(fake) : entorno::mira());
  }();
  st.full3dCan = canFull3d && !v.empty() && !st.sin3D && !pantallas::ambiguousLens(selectedLaunchOutput(), v);
  st.full3dOn = st.full3dCan && leer().full3d;
  /* without 3D the 3D tab does not open: the default becomes Juegos (or Ajustes, if Juegos is grey) */
  if (st.sin3D && st.pestana == 0) st.pestana = (st.pestanaGris.size() > 1 && st.pestanaGris[1]) ? 3 : 1;
}
/* ---- (v1.96) the wallpapers' tab (wallpaper.h): of the monitor chosen in the top bar ---- */
static std::string connectorChosen(const Hud::State &st) {
  return st.pantalla >= 0 && (size_t)st.pantalla < g_pantallasVistas.size() ? g_pantallasVistas[(size_t)st.pantalla].conector : std::string();
}
enum class BackgroundPage { Wallpaper, Screensaver, LockScreen };
static BackgroundPage backgroundPage = BackgroundPage::Wallpaper;
static std::vector<std::string> libraryFiles;   /* the folder's videos, as the lists in sight have them */
static std::string g_wallConnector;   /* what the rows on sight are of */
static std::string g_wallRecorded;    /* the screen saver that has already been put after being recorded */
static wallpaper::Choice wallpaperHere(const Hud::State &st) {
  const std::string connector = connectorChosen(st);
  return connector.empty() ? wallpaper::Choice{} : wallpaper::of(wallpaper::keysFor(connector, seenScreens()));
}
/* (1.98) out of KDE nothing of this is shown: «exclude the full wallpaper and view part from unsupported desktop environments» */
static bool desktopCan() {
  static const bool can = [] {
    const char *fake = std::getenv("ODYSSEYVK_ENTORNO_PRUEBA");
    const entorno::Visto seen = fake ? entorno::deTexto(fake) : entorno::mira();
    return entorno::desktop(seen);
  }();
  return can && wallpaper::possible();
}
static std::string textoWall(float f) { return std::to_string(screensavers::kLeast + (int)std::lround(f * (float)(screensavers::kMost - screensavers::kLeast))) + " %"; }
static std::string homeShort(const std::string &path) {
  const char *h = std::getenv("HOME");
  return h && *h && path.rfind(std::string(h) + "/", 0) == 0 ? "~" + path.substr(std::strlen(h)) : path;
}
static std::string saverName(const std::string &id) {
  static const std::map<std::string, const char *> k = {{"bubbles", "Burbujas"}, {"snow", "Nieve"}, {"stars", "Estrellas"}, {"lights", "Luces"}, {"ball", "Pelotas"}, {"pipes", "Tuberías"}, {"gnomes", "Gnomos"}, {"penguins", "Pingüinos"},
                                                       {"rodents", "Roedores en fila"}, {"cats", "Gatitos"}, {"skeletons", "Esqueletos bailando"}, {"ships", "Naves espaciales"}, {"toast", "Tostadores voladores"},
                                                       {"retro", "Tostadores retro"}, {"gears", "Engranajes"}, {"superquadrics", "Supercuádricas"}, {"polyhedra", "Poliedros"},
                                                       {"spikyballs", "Bolas de pinchos"}, {"knots", "Nudos"}};
  const auto it = k.find(id);
  return it == k.end() ? id : std::string(idioma::tr(it->second));
}
/* (2.0) the screen saver out to be seen while Fondos is in its column (2.2: always; before, while its «Vista previa» was ticked): under the panel,
   and changing with what is chosen (saver.cpp, --preview). Before, a button brought it over the panel, or covering it until the mouse moved, and it had to be taken away by
   hand: «la vista previa de los fondos no es practica, y se queda dentro del hub, uno tiene que cerrarlo» */
static pid_t g_saverShown = 0;
static std::string g_saverOn;          /* the monitor it is out on */
static double g_saverTried = -10.0;   /* when it was started: one that ended by itself is not started again at once */
static bool saverShown() {
  if (g_saverShown > 0 && ::waitpid(g_saverShown, nullptr, WNOHANG) != 0) g_saverShown = 0;
  return g_saverShown > 0;
}
static void hideSaver() {
  if (saverShown()) ::kill(g_saverShown, SIGTERM);
}
static void showSaver(const std::string &connector) {
  const std::string program = rutaProgramaPrincipal();
  std::vector<std::string> a = {program, "screensaver", "--output", connector, "--preview"};
  std::vector<char *> v;
  for (std::string &s : a) v.push_back(s.data());
  v.push_back(nullptr);
  pid_t p = 0;
  if (posix_spawnp(&p, program.c_str(), nullptr, nullptr, v.data(), environ) == 0) g_saverShown = p, g_saverOn = connector;
}
/* what it needs is there: the scene downloaded, the video chosen (or, for «El vídeo del fondo», a video as wallpaper) */
static bool saverReady(const screensavers::Choice &s, bool wallVideo) {
  const bool isVid = s.mode == screensavers::kVideo, isWall = s.mode == screensavers::kWallpaper;
  if (!s.on) return false;
  if (isVid) return !s.file.empty();
  if (isWall) return wallVideo;
  return screensavers::here(s.mode);
}
static bool saverReadyOn(const std::string &connector) {
  if (connector.empty()) return false;
  const auto keys = wallpaper::keysFor(connector, seenScreens());
  const wallpaper::Choice w = wallpaper::of(keys);
  return saverReady(screensavers::of(keys.exact), w.on && w.mode == wallpaper::kVideo);
}
void saverPreview(bool on) {
  const bool shown = saverShown();
  if (!on || backgroundPage != BackgroundPage::Screensaver || (shown && g_saverOn != g_wallConnector)) {   /* off, or the monitor chosen in the top bar changed */
    hideSaver();
    return;
  }
  const double now = relojEfx();
  if (shown || g_wallConnector.empty() || now - g_saverTried < 3.0 || !saverReadyOn(g_wallConnector)) return;
  g_saverTried = now;
  showSaver(g_wallConnector);
}
static std::string saverVideo(const screensavers::Choice &s, const wallpaper::Choice &w) {
  if (!s.on) return {};
  if (s.mode == screensavers::kVideo) return s.file;
  if (s.mode == screensavers::kWallpaper && w.on && w.mode == wallpaper::kVideo) return w.file;
  return {};
}
/* (2.0) the last screen saver to come out, of the monitors there are, in minutes (0: none): KDE's lock and screen off go after it. The
   monitors' keys are looked at again every two seconds at most: the rows are filled often */
static int lastSaverOn() {
  static std::vector<std::string> keys;
  static auto lookedAt = std::chrono::steady_clock::time_point{};
  const auto now = std::chrono::steady_clock::now();
  if (keys.empty() || now - lookedAt > std::chrono::seconds(2)) {
    lookedAt = now, keys.clear();
    for (const pantallas::Pantalla &p : pantallas::lista()) keys.push_back(pantallas::keyOf(p.conector));
  }
  std::vector<screensavers::Choice> each;
  for (const std::string &k : keys) each.push_back(screensavers::of(k));
  return screensavers::lastOn(each);
}
static std::string minutesLabel(int m) { return m < 60 || m % 60 ? idioma::trf("{} min", {std::to_string(m)}) : idioma::trf("{} h", {std::to_string(m / 60)}); }
/* (2.0) a value with an arrow on each side, ‹ 10 min ›, out of an options row of three: 0 goes down, 2 goes up, and an arrow with nothing that way
   is grey. Rodolfo: «que el usuario pueda escribir o dar click a flechitas de cada lado para los minutos, no tiene sentido usar tanto espacio» */
static Hud::ItemPanel stepper(const std::string &label, const std::string &value, bool down, bool up, const std::string &help) {
  Hud::ItemPanel it;
  it.tipo = Hud::ItemPanel::Opciones, it.rotulo = label;
  it.opciones = {idioma::tr("‹"), value, idioma::tr("›")};   /* in the table, so that the font's atlas has them */
  it.estadosOpc = {down ? 0 : 2, 0, up ? 0 : 2};
  it.elegido = 1, it.ayuda = help;
  return it;
}
static std::vector<int> afterSteps(int now) {   /* «Empieza a los»: its minutes, and one from the file that is not among them */
  std::vector<int> seq = screensavers::minutes();
  if (now > 0 && std::find(seq.begin(), seq.end(), now) == seq.end()) seq.insert(std::upper_bound(seq.begin(), seq.end(), now), now);
  return seq;
}
static std::vector<std::string> lockScenes() {
  std::vector<std::string> scenes;
  for (const auto &entry : screensavers::all())
    if (lockscreen::supportsScreensaver(entry.id)) scenes.emplace_back(entry.id);
  return scenes;
}
/* (2.6.17) what the videos are called in Fondos' lists (wallpaper::title); two files that would be called the same keep their whole names */
static std::vector<std::string> videoTitles(const std::vector<std::string> &files) {
  std::map<std::string, int> times;
  for (const auto &file : files) times[wallpaper::title(file)]++;
  std::vector<std::string> out;
  for (const auto &file : files) {
    const std::string name = wallpaper::title(file);
    out.push_back(times[name] > 1 ? std::filesystem::path(file).filename().string() : name);
  }
  return out;
}
/* (2.6.17) a list of the folder's videos, each one with its thumbnail and its name, and the one in use ticked: it is the library, in each
   place where a video is chosen. Before there was a library apart, whose video was then ticked for each use: the same thing was set in
   two places, and the library opened on «Elige un vídeo» with one already in use */
static Hud::ItemPanel videoPicker(const std::string &current) {
  Hud::ItemPanel list;
  list.tipo = Hud::ItemPanel::Desplegable, list.rotulo = idioma::tr("Vídeo");
  list.previewFiles = libraryFiles, list.opciones = videoTitles(libraryFiles);
  const auto at = std::find(libraryFiles.begin(), libraryFiles.end(), current);
  list.elegido = at == libraryFiles.end() ? -1 : static_cast<int>(at - libraryFiles.begin());
  list.valorTexto = list.elegido >= 0 ? list.opciones[(size_t)list.elegido] : std::string(idioma::tr("Elige un vídeo"));
  return list;
}
using PutRow = std::function<void(Hud::ItemPanel, const std::string &)>;
/* its sound, and its volume while it has one: the three start silent, so the slider comes out with the sound */
static void audioRows(const PutRow &put, bool sound, int volume, const std::string &prefix) {
  Hud::ItemPanel toggle;
  toggle.tipo = Hud::ItemPanel::Interruptor, toggle.pildora = true, toggle.rotulo = idioma::tr("Sonido"), toggle.valor = sound;
  put(toggle, prefix + "sound");
  if (!sound) return;
  Hud::ItemPanel slider;
  slider.tipo = Hud::ItemPanel::Deslizador, slider.rotulo = idioma::tr("Volumen");
  slider.frac = volume / 100.0f, slider.textoFraccion = percentText, slider.valorTexto = percentText(slider.frac);
  put(slider, prefix + "volume");
}
/* (2.6.17) the chosen video, in motion: beside the column (Hud::drawSidePreview) where there is room for it, and where there is not (a
   screen stood on end, the panel in its window), in a row of the list, which the interface leaves out in the first case */
static void chosenPreview(Hud::State &st, const PutRow &put, const std::string &file) {
  const auto at = std::find(libraryFiles.begin(), libraryFiles.end(), file);
  if (at == libraryFiles.end()) return;
  st.sidePreview = file, st.sidePreviewName = videoTitles(libraryFiles)[(size_t)(at - libraryFiles.begin())];
  Hud::ItemPanel preview;
  preview.tipo = Hud::ItemPanel::VideoPreview, preview.previewFile = file;
  preview.rotulo = idioma::tr("Vista previa sin sonido");
  put(std::move(preview), "");
}
/* the folder and YouTube, at the foot of each tab: where the lists' videos come from */
static void libraryActions(const PutRow &put, const std::function<void(const std::string &, const std::string &)> &section) {
  section(idioma::tr("Tus vídeos"), "");
  if (libraryFiles.empty()) {
    Hud::ItemPanel none;
    none.tipo = Hud::ItemPanel::Info, none.rotulo = idioma::tr("Pon tus vídeos en la carpeta Wallpapers de tus vídeos");
    put(none, "");
  }
  Hud::ItemPanel open;
  open.tipo = Hud::ItemPanel::Boton, open.rotulo = idioma::tr("Carpeta de vídeos"), open.nota = homeShort(wallpaper::folder());
  open.valorTexto = idioma::tr("Abrir"), open.valor = true;
  put(open, "folder");
  const wallpaper::Progress p = wallpaper::downloading();
  Hud::ItemPanel yt;
  yt.tipo = Hud::ItemPanel::Boton, yt.rotulo = idioma::tr("Bajar un vídeo de YouTube");
  const bool busy = p.percent >= 0 && !p.ended;
  yt.nota = !wallpaper::canDownload() ? std::string(idioma::tr("Hace falta yt-dlp"))
            : busy                    ? idioma::trf("Bajando… {} %", {std::to_string(p.percent)})
            : p.ended                 ? std::string(idioma::tr(p.good ? "Bajado: ya está en la lista" : "No se pudo bajar"))
                                      : std::string(idioma::tr("Copia su enlace y pulsa el botón"));
  yt.valorTexto = idioma::tr("Pegar y bajar"), yt.valor = wallpaper::canDownload() && !busy;
  yt.ayuda = idioma::tr("Hasta 4K, con audio si el vídeo lo incluye. Baja lo que sea tuyo o tengas permiso de usar.");
  put(yt, "youtube");
}
/* (2.6.27) Rodolfo: «tiene que recordar que el video tiene que tener el relieve en todas las secciones». A video of one image has its
   relief wherever the 3D viewer draws it: as the wallpaper, as the screen saver and behind a screen saver's scene (saver_media.h). Each
   tab's help says so on the monitor of Full 3D mode, and nothing on a screen without it. Plasma draws the lock screen, flat: that is said
   too (lockRelief) */
static std::string videoRelief(const Hud::State &st) {
  return st.full3dCan ? std::string(idioma::tr("En el escritorio 3D (Full 3D mode) un vídeo normal lleva relieve y sigue tu cabeza, de fondo y de salvapantallas, fuera del modo rendimiento. En el bloqueo va plano."))
                      : std::string();
}
static std::string lockRelief(const Hud::State &st) {
  const bool has3D = std::any_of(st.pantallas.begin(), st.pantallas.end(), [](const Hud::State::PantallaVista &p) { return p.clase == 1; });
  return has3D ? std::string(idioma::tr("El bloqueo lo dibuja Plasma, no el visor 3D: ahí el vídeo se ve plano, sin relieve")) : std::string();
}
/* ---- (2.6.17) Fondos' three tabs. Each one says what is seen and, with a video, which one, how it sounds and how it plays: the same order in
   the three, and nothing of one in another's ---- */
static void wallpaperPage(Hud::State &st, const PutRow &put, const wallpaper::Choice &c, bool video) {
  const bool can = wallpaper::canPlay(), any = !libraryFiles.empty();
  Hud::ItemPanel what;
  what.tipo = Hud::ItemPanel::Opciones, what.rotulo = idioma::tr("Qué se ve");
  /* (2.6.27) always the three, in wallpaper::What's order: the screen's own, in relief, a video. Rodolfo: «El de pantalla» on the left, «En
     relieve» in the middle and «Un vídeo» on the right. Relief is of Full 3D mode's monitor and needs the network: where it cannot be, its
     place stays, in grey and saying why, so that the other two do not move from one monitor to the next. The one in use is never grey */
  const bool relief = wallpaper::whatOf(c) == wallpaper::kWhatRelief, noNet = redPuesta(leer()).empty();
  what.opciones = {idioma::tr("El de pantalla"), idioma::tr("En relieve"), idioma::tr("Un vídeo")};
  what.elegido = wallpaper::whatOf(c);
  what.estadosOpc = {0, relief || (st.full3dCan && !noNet) ? 0 : 2, video || (can && any) ? 0 : 2};
  what.ayudas = {idioma::tr("El que tengas puesto en Plasma, tal cual"),
                 idioma::tr(!st.full3dCan ? "Solo en el monitor 3D, con el Full 3D mode"
                            : noNet       ? "Hace falta la red de profundidad (pestaña 3D)"
                                          : "Tu fondo de siempre, con el relieve que le da la red. Solo con el Full 3D mode encendido."),
                 !can ? std::string(idioma::tr("Hace falta QtMultimedia (qt6-multimedia)")) : !any ? std::string(idioma::tr("Pon antes un vídeo en tu carpeta")) : videoRelief(st)};
  what.ayuda = idioma::tr("Tus iconos y widgets quedan encima; cada monitor tiene el suyo");
  put(what, "what");
  if (!video) return;
  Hud::ItemPanel list = videoPicker(c.file);
  list.ayuda = videoRelief(st);
  put(list, "video");
  if (c.file.empty()) return;
  audioRows(put, c.sound, c.volume, "");
  Hud::ItemPanel loop;
  loop.tipo = Hud::ItemPanel::Interruptor, loop.pildora = true, loop.rotulo = idioma::tr("Repetir en bucle"), loop.valor = c.loop;
  loop.ayuda = idioma::tr("Sin él, se ve una vez y se queda en su última imagen");
  put(loop, "loop");
  if (st.full3dCan) {   /* (2.0) two images are only of the 3D monitor */
    Hud::ItemPanel two;
    two.tipo = Hud::ItemPanel::Opciones, two.rotulo = idioma::tr("Vídeo en 3D (SBS)");
    two.opciones = {idioma::tr("Automático"), idioma::tr("No"), idioma::tr("Sí")};
    two.elegido = c.stereo;
    /* (2.6.17) a flat video has its relief by itself in the 3D desktop (f405141), so that has no row of its own: it is said here */
    two.ayuda = idioma::tr("Un vídeo en 3D trae una imagen por ojo. Automático: si su nombre lleva «SBS». Uno normal recibe su relieve en el escritorio 3D, fuera del modo rendimiento.");
    put(two, "stereo");
  }
  chosenPreview(st, put, c.file);
}
/* what each option of the screen saver's «Qué sale» is, as the list was last filled: a scene's id, screensavers::kWallpaper, or a video's path */
static std::vector<std::string> saverChoices;
static void saverPage(Hud::State &st, const PutRow &put, const std::function<void(const std::string &, const std::string &)> &section,
                      const wallpaper::Choice &c, const screensavers::Choice &s, bool video) {
  Hud::ItemPanel on;
  on.tipo = Hud::ItemPanel::Interruptor, on.pildora = true, on.rotulo = idioma::tr("Encendido"), on.valor = s.on;
  on.ayuda = idioma::tr("Sale cuando llevas un rato sin usar el equipo y se va en cuanto vuelves. Con un vídeo o un juego en marcha no sale.");
  put(on, "saver_on");
  if (!s.on) {
    hideSaver();
    return;
  }
  if (st.vistaFondos && !saverReady(s, video)) {   /* (2.2) why the preview is not out */
    Hud::ItemPanel wait;
    wait.tipo = Hud::ItemPanel::Nota, wait.rotulo = idioma::tr("Elige antes qué sale, y descárgalo si hace falta");
    put(wait, "");
  }
  {   /* up, only while it still comes before KDE's lock and screen off */
    const std::vector<int> seq = afterSteps(s.after);
    const int limit = screensavers::saverLimit(screensavers::kdeIdle()), up = screensavers::stepIn(seq, s.after, 1);
    put(stepper(idioma::tr("Empieza a los"), minutesLabel(s.after), screensavers::stepIn(seq, s.after, -1) > 0, up > 0 && (limit == 0 || up < limit),
                limit > 0 ? idioma::trf("Antes que el bloqueo o el apagado de la pantalla: menos de {}", {minutesLabel(limit)}) : std::string()),
        "saver_after");
  }
  /* (2.6.17) «Qué sale», in one list by groups: the scenes (the ones to download say so, and choosing one brings it) and the videos, the
     wallpaper's first. Before, a scene of the others took four rows: what, which, the others' list and its download button */
  const bool isVid = s.mode == screensavers::kVideo, isWall = s.mode == screensavers::kWallpaper, scene = !isVid && !isWall;
  {
    Hud::ItemPanel what;
    what.tipo = Hud::ItemPanel::Desplegable, what.rotulo = idioma::tr("Qué sale"), what.elegido = -1;
    saverChoices.clear();
    auto add = [&](const std::string &choice, const std::string &name, const std::string &file, const std::string &tag, int state, bool current) {
      if (current) what.elegido = static_cast<int>(saverChoices.size());
      saverChoices.push_back(choice);
      what.opciones.push_back(name), what.previewFiles.push_back(file), what.ayudas.push_back(tag), what.estadosOpc.push_back(state);
      what.captions.emplace_back();
    };
    const std::string coming = screensavers::fetching();
    for (const auto &one : screensavers::all()) {
      const bool have = screensavers::here(one.id);
      const std::string tag = one.elegant                         ? std::string()
                              : coming == one.id                  ? std::string(idioma::tr("Descargando…"))
                              : have && screensavers::changed(one.id) ? std::string(idioma::tr("Hay una versión nueva"))
                              : screensavers::stale(one.id)       ? std::string(idioma::tr("Necesita actualizarse"))
                              : have                              ? std::string(idioma::tr("Descargado"))
                                                                  : idioma::trf("Descargar · {} KB", {std::to_string(std::max(10, (screensavers::kbOf(one.id) + 5) / 10 * 10))});
      add(one.id, saverName(one.id), "", tag, have ? 0 : 1, scene && s.mode == one.id);
    }
    what.captions.front() = idioma::tr("Escenas");
    const size_t videos = saverChoices.size();
    /* (2.6.27) the wallpaper, which is a video: named as in «Detrás», where the same video goes behind a scene */
    add(screensavers::kWallpaper, idioma::tr(video ? "Tu fondo (el vídeo)" : "El vídeo del fondo"), video ? c.file : std::string(),
        video ? std::string() : std::string(idioma::tr("Pon antes un vídeo de fondo")), video || isWall ? 0 : 2, isWall);
    const std::vector<std::string> names = videoTitles(libraryFiles);
    for (size_t k = 0; k < libraryFiles.size(); k++) add(libraryFiles[k], names[k], libraryFiles[k], "", 0, isVid && s.file == libraryFiles[k]);
    what.captions[videos] = idioma::tr("Vídeos");
    what.valorTexto = idioma::trf("Qué sale: {}", {what.elegido >= 0 ? what.opciones[(size_t)what.elegido] : std::string(idioma::tr("Elige un vídeo"))});
    if (!scene && st.full3dCan)   /* (2.6.27) a video as the screen saver: its relief, said here */
      what.ayuda = idioma::tr("En el escritorio 3D, un vídeo normal sale con su relieve y sigue tu cabeza, fuera del modo rendimiento. Uno en 3D (SBS) sale con sus dos imágenes.");
    put(what, "saver_pick");
  }
  if (scene) {
    if (const screensavers::One *one = screensavers::find(s.mode); one && !one->elegant) {   /* a downloaded one: its state, and taking it away */
      screensavers::lookForNew();   /* (2.2) at most every six hours, in the background */
      const bool have = screensavers::here(s.mode), coming = screensavers::fetching() == s.mode, newer = have && screensavers::changed(s.mode);
      const bool old = screensavers::stale(s.mode);   /* (2.6.29) downloaded for an older version of the program: not used until it is updated */
      const int folk = screensavers::folkOf(s.mode);   /* 6: XScreenSaver's toasters, whose models are jwz's and Baconmonkey's; 7: our own solids (solids.h) */
      Hud::ItemPanel get;
      get.tipo = Hud::ItemPanel::Boton, get.rotulo = saverName(s.mode);
      get.nota = coming                             ? std::string(idioma::tr("Descargando…"))
                 : newer                            ? idioma::trf("Hay una versión nueva: unos {} KB, del GitHub de SpatialHub", {std::to_string(std::max(10, (screensavers::kbOf(s.mode) + 5) / 10 * 10))})
                 : have                             ? std::string(idioma::tr("Descargado"))
                 : screensavers::failed() == s.mode ? std::string(idioma::tr("No se pudo descargar"))
                 : old && !screensavers::canFetch() ? std::string(idioma::tr("Esta escena necesita actualizarse, y falta `curl`: instálalo y vuelve a intentarlo"))
                 : old                              ? std::string(idioma::tr("Esta escena necesita actualizarse para esta versión del programa; mientras, no sale. Se actualiza sola al haber conexión"))
                 : !screensavers::canFetch()        ? std::string(idioma::tr("falta `curl`: instálalo y vuelve a intentarlo"))
                                                    : idioma::trf(folk == 6   ? "Los de XScreenSaver (Jamie Zawinski, Baconmonkey): unos {} KB, del GitHub de SpatialHub"
                                                                  : folk == 7 ? "Figuras nuestras con la idea de XScreenSaver: unos {} KB, del GitHub de SpatialHub"
                                                                              : "Ocupa unos {} KB; viene del GitHub de SpatialHub",
                                                                  {std::to_string(std::max(10, (screensavers::kbOf(s.mode) + 5) / 10 * 10))});   /* (2.2) its real size */
      get.valorTexto = idioma::tr(newer || old ? "Actualizar" : have ? "Quitar" : "Descargar"), get.valor = !coming && ((have && !newer) || screensavers::canFetch());
      put(get, have && !newer ? "saver_remove" : "saver_fetch");
    }
    const int behind = screensavers::behindOf(s);
    Hud::ItemPanel back;
    back.tipo = Hud::ItemPanel::Opciones, back.rotulo = idioma::tr("Detrás");
    /* (2.6.27) Rodolfo: «en la opción del fondo de pantalla, el fondo de pantalla tiene que ser un video, porque ya elegiste un video de
       fondo»: with a video as wallpaper, that option is that same video, playing behind the scene (saver_media.h), and it says so */
    const bool behindVideo = wallpaper::videoOn(c);
    back.opciones = {idioma::tr("Tus ventanas"), idioma::tr("El suyo"), idioma::tr(behindVideo ? "Tu fondo (el vídeo)" : "El fondo del sistema"), idioma::tr("Negro")};
    /* what the video does there: in Full 3D mode it keeps its relief behind the figures, unless it brings two images */
    back.ayudas = {std::string(), std::string(),
                   !behindVideo        ? std::string()
                   : !st.full3dCan     ? std::string(idioma::tr("El mismo vídeo que tienes de fondo, en marcha detrás de las figuras y sin sonido"))
                   : wallpaper::isStereo(c) ? std::string(idioma::tr("El mismo vídeo que tienes de fondo, en marcha detrás de las figuras y sin sonido. Al ser un vídeo en 3D (SBS), aquí va plano, con su imagen izquierda: su relieve llegaría hasta las figuras."))
                                       : std::string(idioma::tr("El mismo vídeo que tienes de fondo, en marcha detrás de las figuras y sin sonido. En el escritorio 3D conserva su relieve, recogido al fondo: las figuras pasan siempre por delante, sin chocar con él.")),
                   std::string()};
    back.elegido = behind - (int)screensavers::kWindows;
    const int folk = screensavers::folkOf(s.mode);
    const bool solid = screensavers::isSolid(folk), around = screensavers::goesAround(s);
    back.ayuda = idioma::tr(solid && around ? "Tus ventanas se quedan quietas y lo que vuela pasa por un lado; lo que llega encima de una se va detrás de ella"
                            : solid         ? "Tus ventanas se apartan de lo que viene y vuelven a su sitio al terminar; las de verdad no se mueven"
                            : folk == 5     ? "Las tuberías rodean tus ventanas y pasan por detrás de ellas"
                                            : "Con tus ventanas a la vista, lo sólido pasa por delante o por detrás de ellas, y los personajes andan por encima");
    put(back, "saver_behind");
    if (solid && behind == screensavers::kWindows) {   /* (2.2) Rodolfo: «que los elementos asi si den opcion de evadir ventanas o de que las ventanas esquiven» */
      Hud::ItemPanel who;
      who.tipo = Hud::ItemPanel::Opciones, who.rotulo = idioma::tr("Quién esquiva");
      who.opciones = {idioma::tr("Tus ventanas"), idioma::tr("Lo que vuela")};
      who.elegido = around ? 1 : 0;
      put(who, "saver_around");
    }
    auto slider = [&](const char *name, int value, const char *id) {   /* how many there are, and how fast they go */
      Hud::ItemPanel sl;
      sl.tipo = Hud::ItemPanel::Deslizador, sl.rotulo = idioma::tr(name);
      sl.frac = (float)(value - screensavers::kLeast) / (float)(screensavers::kMost - screensavers::kLeast);
      sl.valorTexto = std::to_string(value) + " %", sl.textoFraccion = textoWall;
      sl.fracDefecto = value == 100 ? -1.0f : (float)(100 - screensavers::kLeast) / (float)(screensavers::kMost - screensavers::kLeast);
      put(sl, id);
    };
    slider("Cuántos", s.many, "saver_many");
    slider("Velocidad", s.speed, "saver_speed");
  } else {
    if (!saverVideo(s, c).empty()) audioRows(put, s.sound, s.volume, "saver_");
    if (isVid) {
      Hud::ItemPanel loop;
      loop.tipo = Hud::ItemPanel::Interruptor, loop.pildora = true, loop.rotulo = idioma::tr("Repetir en bucle"), loop.valor = s.loop;
      loop.ayuda = idioma::tr("Sin él, se ve una vez y se queda en su última imagen");
      put(loop, "saver_loop");
    }
  }
  {   /* (2.0) KDE's lock and screen off: the very values of KDE's settings, for the whole session (screensavers.h). (2.6.17) Under a heading of
         their own that says so: they were among the monitor's rows, with nothing telling them apart */
    section(idioma::tr("Toda la sesión (KDE)"), idioma::tr("el mismo valor que en KDE"));
    const screensavers::KdeIdle k = screensavers::kdeIdle();
    const int last = lastSaverOn();
    auto row = [&](const std::string &name, bool on, double minutes, const char *id) {
      const std::vector<int> seq = screensavers::idleSteps(minutes, last);
      const int now = on ? (int)std::lround(minutes) : 0;
      put(stepper(name, now > 0 ? minutesLabel(now) : std::string(idioma::tr("Nunca")), screensavers::stepIn(seq, now, -1) >= 0, screensavers::stepIn(seq, now, 1) >= 0,
                  idioma::tr("El mismo valor que en los ajustes de KDE, para toda la sesión. Antes que el salvapantallas no puede ir")),
          id);
    };
    row(idioma::tr("Bloquear a los"), k.lockOn, k.lock, "saver_lock");
    row(idioma::tr("Apagar la pantalla a los"), k.offOn, k.off, "saver_off");
  }
}
static void lockPage(Hud::State &st, const PutRow &put, const lockscreen::Settings &lock) {
  Hud::ItemPanel all;
  all.tipo = Hud::ItemPanel::Nota, all.rotulo = idioma::tr("Igual en todas las pantallas");
  put(all, "");
  const bool available = lockscreen::available(), can = wallpaper::canPlay(), any = !libraryFiles.empty();
  const bool isVideo = lock.enabled && lock.source == lockscreen::Source::Video, isScene = lock.enabled && !isVideo;
  const std::string plugin = idioma::tr("Hace falta el complemento de bloqueo de SpatialHub para Plasma");
  Hud::ItemPanel what;
  what.tipo = Hud::ItemPanel::Opciones, what.rotulo = idioma::tr("Qué se ve");
  what.opciones = {idioma::tr("El de Plasma"), idioma::tr("Un vídeo"), idioma::tr("Una escena")};
  what.elegido = isVideo ? 1 : isScene ? 2 : 0;
  what.estadosOpc = {0, isVideo || (available && can && any) ? 0 : 2, isScene || available ? 0 : 2};
  what.ayudas = {idioma::tr("El fondo de bloqueo que tengas puesto en Plasma"),
                 !available ? plugin : !can ? std::string(idioma::tr("Hace falta QtMultimedia (qt6-multimedia)")) : !any ? std::string(idioma::tr("Pon antes un vídeo en tu carpeta")) : lockRelief(st),
                 available ? std::string() : plugin};
  put(what, "lock_what");
  if (isVideo) {
    Hud::ItemPanel list = videoPicker(lock.videoPath);
    list.ayuda = lockRelief(st);
    put(list, "lock_video");
    if (lock.videoPath.empty()) return;
    audioRows(put, lock.sound, lock.volume, "lock_");
    chosenPreview(st, put, lock.videoPath);
  } else if (isScene) {
    Hud::ItemPanel scene;
    scene.tipo = Hud::ItemPanel::Desplegable, scene.rotulo = idioma::tr("Escena"), scene.elegido = -1;
    for (const auto &id : lockScenes()) {
      if (lock.screensaver == id) scene.elegido = static_cast<int>(scene.opciones.size());
      scene.opciones.push_back(saverName(id));
    }
    scene.valorTexto = idioma::trf("Escena: {}", {scene.elegido >= 0 ? scene.opciones[(size_t)scene.elegido] : std::string("…")});
    put(scene, "lock_scene");
  }
}
static void wallpaperRows(Hud::State &st, std::vector<std::string> &ids) {
  const PutRow put = [&](Hud::ItemPanel it, const std::string &id) {
    st.items.push_back(std::move(it));
    ids.push_back(id.empty() ? id : "wall:" + id);
  };
  const auto section = [&](const std::string &name, const std::string &note) {
    Hud::ItemPanel s;
    s.tipo = Hud::ItemPanel::Seccion, s.talCual = true, s.rotulo = name, s.nota = note;
    put(s, "");
  };
  g_wallConnector = connectorChosen(st);
  libraryFiles = wallpaper::videos();
  st.subPage = static_cast<int>(backgroundPage), st.sidePreview.clear(), st.sidePreviewName.clear();
  /* (2.6.17) its own tabs, which the controller changes with LB and RB. It was a list without a name at the top, which read as one more setting */
  Hud::ItemPanel page;
  page.tipo = Hud::ItemPanel::Opciones, page.tabs = true;
  page.opciones = {idioma::tr("Fondo"), idioma::tr("Salvapantallas"), idioma::tr("Bloqueo")};
  page.elegido = static_cast<int>(backgroundPage);
  put(page, "page");
  /* (2.2) the column has no top bar: its screens, here. Choosing one does what clicking it there does (the panel goes to that one). (2.6.17)
     As chips, like the top bar's, while they fit (up to three); and not in the lock's tab, which is the same on every screen */
  if (backgroundPage != BackgroundPage::LockScreen && st.vistaFondos && st.pantallas.size() > 1) {
    Hud::ItemPanel mon;
    mon.elegido = st.pantalla, mon.rotulo = idioma::tr("Monitor");
    mon.ayuda = idioma::tr("Cada monitor tiene su fondo y su salvapantallas; el hub pasa al que elijas");
    const bool chips = st.pantallas.size() <= 3;
    mon.tipo = chips ? Hud::ItemPanel::Opciones : Hud::ItemPanel::Desplegable, mon.tabs = chips;
    for (const Hud::State::PantallaVista &pv : st.pantallas) {
      mon.opciones.push_back(pv.rotulo);
      (chips ? mon.badges : mon.ayudas).push_back(pv.clase == 1 ? "3D" : "2D");
      mon.estadosOpc.push_back(0);
    }
    if (!chips && st.pantalla >= 0 && (size_t)st.pantalla < st.pantallas.size())
      mon.valorTexto = idioma::tr("Monitor") + std::string(": ") + st.pantallas[(size_t)st.pantalla].rotulo;
    put(mon, "monitor");
  }
  const wallpaper::Choice c = wallpaperHere(st);
  const bool video = c.on && c.mode == wallpaper::kVideo;
  if (backgroundPage == BackgroundPage::Wallpaper) wallpaperPage(st, put, c, video);
  else if (backgroundPage == BackgroundPage::Screensaver) saverPage(st, put, section, c, screensavers::of(wallpaper::keysFor(g_wallConnector, seenScreens()).exact), video);
  else lockPage(st, put, lockscreen::read());
  libraryActions(put, section);
}
static bool applySaver(const std::string &id, int sub, float frac, bool released, std::string *notice) {
  if (g_wallConnector.empty()) return false;
  const auto displays = pantallas::lista();
  const std::string key = pantallas::keyOf(g_wallConnector, displays);
  screensavers::Choice c = screensavers::of(key);
  std::string err;
  bool bring = false;
  if (id == "saver_fetch") {
    if (!screensavers::fetch(c.mode, &err) && notice) *notice = idioma::tr("No se pudo descargar");
    return true;
  }
  if (id == "saver_remove") {
    hideSaver();
    return screensavers::remove(c.mode);
  }
  if (id == "saver_lock" || id == "saver_off") {   /* (2.0) KDE's own value, for the whole session */
    const bool lock = id == "saver_lock";
    const screensavers::KdeIdle k = screensavers::kdeIdle();
    const int last = lastSaverOn();
    const bool on = lock ? k.lockOn : k.offOn;
    const double kde = lock ? k.lock : k.off;
    const int minutes = sub == 0 || sub == 2 ? screensavers::stepIn(screensavers::idleSteps(kde, last), on ? (int)std::lround(kde) : 0, sub == 0 ? -1 : 1) : -1;
    if (minutes < 0 || (minutes > 0 && minutes <= last)) return false;
    const bool ok = screensavers::setKdeIdle(lock ? "lock" : "off", minutes, last, &err);
    if (notice) *notice = ok ? std::string(idioma::tr("Cambiado también en los ajustes de KDE")) : idioma::trf("No se pudo cambiar en KDE: {}", {err});
    return ok;
  }
  if (id == "saver_sound") c.sound = !c.sound;
  else if (id == "saver_volume") {
    const int value = percentOf(frac);
    if (value == c.volume) return false;
    c.volume = value;
  } else if (id == "saver_on") c.on = !c.on;
  else if (id == "saver_after") {   /* its arrows: 0 down, 2 up */
    const int m = sub == 0 || sub == 2 ? screensavers::stepIn(afterSteps(c.after), c.after, sub == 0 ? -1 : 1) : -1;
    const int limit = screensavers::saverLimit(screensavers::kdeIdle());
    if (m <= 0 || (sub == 2 && limit > 0 && m >= limit)) return false;   /* not up to KDE's lock or screen off */
    c.after = m;
  } else if (id == "saver_pick") {   /* (2.6.17) an option of «Qué sale»: a scene, the wallpaper's video or one of the folder's */
    if (sub < 0 || (size_t)sub >= saverChoices.size()) return false;
    const std::string &pick = saverChoices[(size_t)sub];
    if (pick == screensavers::kWallpaper) {
      const wallpaper::Choice w = wallpaper::of(wallpaper::keysFor(g_wallConnector, displays));
      if (!(w.on && w.mode == wallpaper::kVideo)) return false;   /* in grey */
      c.mode = screensavers::kWallpaper;
    } else if (!pick.empty() && pick[0] == '/') {
      c.mode = screensavers::kVideo, c.file = pick;
    } else if (screensavers::find(pick)) {
      c.mode = pick, bring = !screensavers::here(pick);   /* one still to download comes on choosing it */
    } else {
      return false;
    }
    /* (2.2) what was chosen behind that one before, or your windows */
    c.behind = screensavers::behindKept(c, c.mode);
  } else if (id == "saver_loop") {
    c.loop = !c.loop;
  } else if (id == "saver_behind") {
    if (sub >= 0 && sub < 4) c.behind = (int)screensavers::kWindows + sub;
    else return false;
    c.behinds[c.mode] = c.behind;   /* (2.2) kept for that scene: changing scene and coming back, it is still there */
  } else if (id == "saver_around") {   /* (2.2) who gets out of whose way: your windows (0), or what flies (1) */
    if (sub == 0) c.around.erase(c.mode);
    else if (sub == 1 && screensavers::isSolid(screensavers::folkOf(c.mode))) c.around.insert(c.mode);
    else return false;
  } else if (id == "saver_many" || id == "saver_speed") {
    if (!released) return false;
    (id == "saver_many" ? c.many : c.speed) = screensavers::kLeast + (int)std::lround(std::max(0.0f, std::min(1.0f, frac)) * (float)(screensavers::kMost - screensavers::kLeast));
  } else {
    return false;
  }
  if (!c.on) hideSaver();   /* (2.0) the preview, under the panel, takes the rest as it goes */
  const bool ok = screensavers::choose(key, c, &err);
  if (!ok && notice) *notice = idioma::trf("No se pudo guardar: {}", {err});
  if (ok && bring && screensavers::canFetch() && !screensavers::fetch(c.mode, &err) && notice) *notice = idioma::tr("No se pudo descargar");
  return ok;
}
static bool applyWallpaper(const std::string &id, int sub, float frac, bool released, std::string *notice) {
  if (!released && (id == "volume" || id == "saver_volume" || id == "lock_volume")) return false;
  const int pages = static_cast<int>(BackgroundPage::LockScreen) + 1;
  if (id == "page") {
    if (sub < 0 || sub >= pages) return false;
    backgroundPage = static_cast<BackgroundPage>(sub);
    return true;
  }
  if (id == "page_step") {   /* (2.6.17) the controller's LB (-1) and RB (1): the tab before or after, going round */
    backgroundPage = static_cast<BackgroundPage>((static_cast<int>(backgroundPage) + (sub < 0 ? pages - 1 : 1)) % pages);
    return true;
  }
  /* a video of one of the lists, as the rows in sight have it: it has to be there still */
  auto listed = [&](std::string &into) {
    std::error_code ec;
    if (sub < 0 || static_cast<size_t>(sub) >= libraryFiles.size() || !std::filesystem::is_regular_file(libraryFiles[(size_t)sub], ec)) return false;
    into = libraryFiles[(size_t)sub];
    return true;
  };
  if (id.rfind("lock_", 0) == 0) {
    auto lock = lockscreen::read();
    if (id == "lock_what" && sub == 0) {
      if (!lock.enabled) return false;
      lock.enabled = false;
    } else if (id == "lock_what" && sub == 1) {
      const auto files = wallpaper::videos();
      if (std::find(files.begin(), files.end(), lock.videoPath) == files.end()) {
        if (files.empty()) {
          if (notice) *notice = idioma::tr("Pon tus vídeos en la carpeta Wallpapers de tus vídeos");
          return false;
        }
        /* none chosen yet: the wallpaper's of the screen in sight, if it has one, or the folder's first. The list below shows it */
        const wallpaper::Choice w = g_wallConnector.empty() ? wallpaper::Choice{} : wallpaper::of(wallpaper::keysFor(g_wallConnector, pantallas::lista()));
        const bool usable = w.on && w.mode == wallpaper::kVideo && std::find(files.begin(), files.end(), w.file) != files.end();
        lock.videoPath = usable ? w.file : files.front();
      }
      lock.source = lockscreen::Source::Video, lock.enabled = true;
    } else if (id == "lock_what" && sub == 2) {
      if (!lockscreen::supportsScreensaver(lock.screensaver)) {
        const auto scenes = lockScenes();
        if (scenes.empty()) return false;
        lock.screensaver = scenes.front();
      }
      lock.source = lockscreen::Source::Screensaver, lock.enabled = true;
    } else if (id == "lock_video") {
      if (!listed(lock.videoPath)) return false;
      lock.source = lockscreen::Source::Video, lock.enabled = true;
    } else if (id == "lock_scene") {
      const auto scenes = lockScenes();
      if (sub < 0 || static_cast<size_t>(sub) >= scenes.size()) return false;
      lock.screensaver = scenes[sub];
    } else if (id == "lock_sound") lock.sound = !lock.sound;
    else if (id == "lock_volume") {
      const int value = percentOf(frac);
      if (lock.volume == value) return false;
      lock.volume = value;
    } else return false;
    std::string error;
    const bool ok = lockscreen::apply(lock, &error);
    if (!ok && notice) *notice = idioma::trf("No se pudo guardar: {}", {error});
    return ok;
  }
  if (id.rfind("saver_", 0) == 0) return applySaver(id, sub, frac, released, notice);
  if (id == "folder") return wallpaper::openFolder();
  std::string err;
  if (id == "youtube") {
    const std::string link = wallpaper::youtube(wallpaper::copied());
    const bool ok = !link.empty() && wallpaper::download(link, &err);
    if (notice) *notice = link.empty() ? std::string(idioma::tr("Copia primero el enlace de un vídeo de YouTube")) : ok ? std::string(idioma::tr("Bajando el vídeo…")) : idioma::trf("No se pudo bajar: {}", {err});
    return true;
  }
  if (g_wallConnector.empty()) return false;
  const auto keys = wallpaper::keysFor(g_wallConnector, pantallas::lista());
  wallpaper::Choice c = wallpaper::of(keys);
  if (id == "sound") c.sound = !c.sound;
  else if (id == "volume") {
    const int value = percentOf(frac);
    if (value == c.volume) return false;
    c.volume = value;
  } else if (id == "what") {   /* (2.6.27) its options, in wallpaper::What's order */
    if (sub == wallpaper::kWhatVideo) {
      /* the one it had, if it is still there, or the folder's first: the list below shows which, and changes it */
      const std::vector<std::string> files = wallpaper::videos();
      if (files.empty()) {
        if (notice) *notice = idioma::tr("Pon tus vídeos en la carpeta Wallpapers de tus vídeos");
        return false;
      }
      if (std::find(files.begin(), files.end(), c.file) == files.end()) c.file = files.front();
    }
    if (!wallpaper::pickWhat(c, sub)) return false;
  } else if (id == "video") {   /* (2.6.17) a video of the list: it is the wallpaper at once */
    if (!listed(c.file)) return false;
    c.on = true, c.mode = wallpaper::kVideo;
  } else if (id == "loop") {
    c.loop = !c.loop;
  } else if (id == "stereo") {
    if (sub < 0 || sub > 2) return false;
    c.stereo = sub;
  } else {
    return false;
  }
  const bool ok = wallpaper::choose(g_wallConnector, keys, c, &err);
  if (notice) *notice = !ok ? idioma::trf("No se pudo poner el fondo: {}", {err}) : id == "what" && !c.on ? std::string(idioma::tr("De vuelta el fondo de Plasma que tenías")) : std::string();
  return ok;
}
void fuentesSolas(bool si) { g_fuentesSolas = si; }
void efectosDe(const std::string &que) { g_efectosDe = que; }
bool desktopEffectsPage() { return g_efectosDe == efectos::kDesktop; }
void panelClosed() {
  hideSaver();
  libraryFiles.clear();
}
void backToGames() {
  g_integJuego.clear(), g_integFromGames = false;
  g_efectosDe.clear(), g_efectosDesdeJuegos = false;
}
bool closeNeuralPassPage() {
  if (g_neuralPassPage == 0) return false;
  g_neuralPassPage = 0, g_neuralPassScope.clear();
  return true;
}

/* (3.0.56) Smoke's words for a crash, in the interface's language (crash_report.h keeps stable keys) */
static std::string crashKindText(const std::string &k) {
  if (k == "gpu-fault") return idioma::tr("la tarjeta gráfica dio un fallo");
  if (k == "device-lost") return idioma::tr("se perdió el dispositivo de la tarjeta (Vulkan)");
  if (k == "crash") return idioma::tr("se cayó (fallo del programa)");
  if (k == "hang") return idioma::tr("la imagen se congeló");
  if (k == "abrupt") return idioma::tr("se cerró de golpe justo después de un cambio");
  if (k == "early-exit") return idioma::tr("se cerró nada más arrancar");
  return idioma::tr("se cerró por un fallo");
}
static std::string crashSuspectText(const std::string &k) {
  if (k == "depth-copy") return idioma::tr("la profundidad del juego");
  if (k == "hud-mask") return idioma::tr("la máscara del HUD");
  if (k == "framegen") return idioma::tr("la generación de cuadros (Weft o MAKO)");
  if (k == "neural-forge") return "Neural Forge";
  if (k == "effects") return idioma::tr("los efectos");
  if (k == "offload") return idioma::tr("Distribuidor de carga entre tarjetas");
  if (k == "beam") return "ShaderBeam";
  if (k == "full3d") return "Full 3D";
  if (k == "upscale") return idioma::tr("el reescalado");
  if (k == "launch") return idioma::tr("las opciones de arranque del juego");
  if (k == "depth-source") return idioma::tr("la fuente de profundidad");
  if (k == "hud-flat") return idioma::tr("el HUD plano");
  if (k == "fps-cap") return idioma::tr("el límite de FPS");
  if (k == "session") return idioma::tr("el cambio de modo de la sesión 3D");
  return idioma::tr("un ajuste cambiado en el panel");
}

/* (3.0.56) the crash rows: the newest game Smoke saw die in the last day that was not answered with «No» or already filed. Compact:
   what happened and the likely cause in one row, the action when there is one (no button that does nothing), and the question */
static void filasCaida(Hud::State &st, std::vector<std::string> &ids) {
  crashreport::Record r = g_crash;
  if (r.id.empty() || r.state == "dismissed" || r.state == "filed") {   /* the one on the page is done with: the next one waiting, if any */
    r = crashreport::Record{};
    if (!crashreport::pending(&r)) return;
  }
  const bool draft = g_crashDraft && r.id == g_crash.id;
  auto pon = [&](Hud::ItemPanel it, const std::string &id) {
    st.items.push_back(std::move(it));
    ids.push_back(id);
  };
  Hud::ItemPanel sc;
  sc.tipo = Hud::ItemPanel::Seccion, sc.rotulo = idioma::tr("EL JUEGO SE CERRÓ");
  pon(sc, "");
  Hud::ItemPanel in;
  in.tipo = Hud::ItemPanel::Info;
  in.rotulo = idioma::trf("{}: {}", {r.game.empty() ? r.appid : r.game, crashKindText(r.kind)});
  in.nota = r.suspect.empty() ? std::string(idioma::tr("Smoke (monitor anticrasheo) no ve una función concreta detrás"))
                              : idioma::trf("Smoke (monitor anticrasheo) cree que fue {}", {crashSuspectText(r.suspect)});
  pon(in, "");
  if (r.action == "smoke-off" && !r.appid.empty()) {
    Hud::ItemPanel off;
    off.tipo = Hud::ItemPanel::Boton, off.rotulo = idioma::trf("Apagar {} en este juego", {crashSuspectText(r.suspect)});
    off.nota = idioma::trf("Desde su próximo arranque. «spatialhub smoke on {} {}» la devuelve.", {r.appid, r.suspect});
    off.valorTexto = idioma::tr("Apagar"), off.valor = true;
    pon(off, "informe:crash:off:" + r.id);
  } else if (!r.suspect.empty() && r.suspect != "session" && r.suspect != "setting") {
    Hud::ItemPanel n;
    n.tipo = Hud::ItemPanel::Nota, n.rotulo = idioma::trf("Prueba a abrir el juego sin {}.", {crashSuspectText(r.suspect)});
    pon(n, "");
  }
  if (!draft) {
    Hud::ItemPanel y;
    y.tipo = Hud::ItemPanel::Boton, y.rotulo = idioma::tr("¿Preparar un reporte para GitHub?");
    y.nota = idioma::tr("Con los pasos y el registro de la sesión, sin datos personales. Lo revisas antes de enviarlo.");
    y.valorTexto = idioma::tr("Sí"), y.valor = true;
    pon(y, "informe:crash:yes:" + r.id);
    Hud::ItemPanel no;
    no.tipo = Hud::ItemPanel::Boton, no.rotulo = idioma::tr("No preparar el reporte");
    no.nota = idioma::tr("No se vuelve a preguntar por este cierre");
    no.valorTexto = idioma::tr("No"), no.valor = true;
    pon(no, "informe:crash:no:" + r.id);
    return;
  }
  Hud::ItemPanel ok;
  ok.tipo = Hud::ItemPanel::Info, ok.rotulo = idioma::tr("Reporte preparado: revisa los campos de abajo y ábrelo en GitHub");
  ok.nota = idioma::trf("Arrastra {} al informe: es el registro de la sesión, sin datos personales", {r.id + "-session.log"});
  pon(ok, "");
  /* the last steps, which end with how it died (all of them go in the report) */
  std::vector<std::string> stepLines;
  for (const std::string &l : reportcapture::lines(g_crashDraftData.stepsText))
    if (!l.empty()) stepLines.push_back(l);
  if (stepLines.size() > 6) stepLines.erase(stepLines.begin(), stepLines.end() - 6);
  for (const std::string &l : stepLines) {
    Hud::ItemPanel n;
    n.tipo = Hud::ItemPanel::Nota, n.rotulo = l;
    pon(n, "");
  }
  Hud::ItemPanel v;
  v.tipo = Hud::ItemPanel::Boton, v.rotulo = idioma::tr("Ver el reporte entero");
  v.nota = idioma::tr("Se abre en tu editor de texto, tal como irá a GitHub");
  v.valorTexto = idioma::tr("Ver"), v.valor = true;
  pon(v, "informe:crash:view");
  Hud::ItemPanel fo;
  fo.tipo = Hud::ItemPanel::Boton, fo.rotulo = idioma::tr("Abrir la carpeta del registro");
  fo.valorTexto = idioma::tr("Abrir"), fo.valor = true;
  pon(fo, "informe:crash:folder");
}

/* (v1.18) the bug report's page: the three questions, what is attached (in sight, line by line) and the buttons. Nothing
   leaves the computer until the user sends it on GitHub */
static void filasInforme(Hud::State &st, std::vector<std::string> &ids) {
  auto pon = [&](Hud::ItemPanel it, const std::string &id) {
    st.items.push_back(std::move(it));
    ids.push_back(id);
  };
  Hud::ItemPanel s;
  s.tipo = Hud::ItemPanel::Seccion, s.rotulo = idioma::tr("INFORMAR DE UN ERROR");
  pon(s, "");
  Hud::ItemPanel b;
  b.tipo = Hud::ItemPanel::Boton, b.rotulo = idioma::tr("Se abre GitHub con el informe ya escrito");
  b.nota = idioma::trf("Lo lees y lo envías tú con tu cuenta: {} no manda nada solo", {st.productName()});
  b.valorTexto = idioma::tr("Atrás"), b.valor = true;
  pon(b, "informe:volver");
  filasCaida(st, ids);   /* (3.0.56) a game Smoke saw die: what killed it, what to try, and whether to prepare the report */
  auto campo = [&](const char *clave, const char *rotulo, const char *ejemplo, const std::string &valor) {
    Hud::ItemPanel it;
    it.tipo = Hud::ItemPanel::Texto, it.rotulo = idioma::tr(rotulo), it.nota = idioma::tr(ejemplo);
    const std::string id = std::string("integ:") + clave;
    if (g_edit.id == id) it.valorTexto = g_edit.texto, it.cursor = (int)g_edit.cursor, it.seleccion = g_edit.todo;
    else it.valorTexto = valor;
    pon(it, id);
  };
  campo("bug_que", "Qué pasó", "El juego se cerró al entrar el 3D", g_informeDatos.que);
  campo("bug_esperaba", "Qué esperabas", "Que el 3D se quedara sobre el juego", g_informeDatos.esperaba);
  campo("bug_pasos", "Cómo repetirlo", "Abrir el juego a pantalla completa y esperar al 3D", g_informeDatos.pasos);
  Hud::ItemPanel a;
  a.tipo = Hud::ItemPanel::Boton, a.rotulo = idioma::tr("Abrir el informe en GitHub");
  a.nota = idioma::tr("También lo copia al portapapeles y guarda una copia en ~/.local/state/odysseyvk/informes");
  a.valorTexto = idioma::tr("Abrir"), a.valor = !g_informeDatos.que.empty();
  pon(a, "informe:enviar");
  Hud::ItemPanel c;
  c.tipo = Hud::ItemPanel::Boton, c.rotulo = idioma::tr("Solo copiarlo");
  c.nota = idioma::tr("Para pegarlo donde quieras");
  c.valorTexto = idioma::tr("Copiar"), c.valor = true;
  pon(c, "informe:copiar");
  Hud::ItemPanel diagnostic;
  diagnostic.tipo = Hud::ItemPanel::Boton;
  diagnostic.rotulo = idioma::tr("Guardar diagnóstico");
  diagnostic.nota = idioma::tr("Sistema, GPU, juego, tiempos del visor y fallos recientes. No se envía nada.");
  diagnostic.ayuda = idioma::tr("Las copias automáticas se conservan hasta 7 días, con un máximo de 5 por tipo.");
  diagnostic.valorTexto = idioma::tr("Guardar");
  diagnostic.valor = true;
  pon(diagnostic, "archive:diagnostic");
  /* (3.0.14) the game capture: what the real cases needed (a frozen game's threads, its layer's log, the plugin's status, its launch
     environment, the kernel's GPU lines, nvidia-smi, MAKO, Steam's launches, the plugins). Every section and its size in sight, and
     the file is attached by hand */
  {
    static long seenAt = 0, seenPid = 0;
    static std::string seenName;
    const long now = (long)::time(nullptr);
    if (now - seenAt >= 2) {   /* the processes, every two seconds at most */
      seenAt = now;
      const std::vector<reportcapture::Proc> all = reportcapture::processes();
      seenPid = reportcapture::findGame(all), seenName.clear();
      for (const reportcapture::Proc &p : all)
        if (p.pid == seenPid) seenName = p.name;
    }
    if (!g_captureAsked.empty() && fileExists(g_captureAsked)) g_captureFile = g_captureAsked, g_captureAsked.clear();
    const bool running = !g_captureAsked.empty() && now - g_captureSince < 60;
    Hud::ItemPanel sc;
    sc.tipo = Hud::ItemPanel::Seccion, sc.rotulo = idioma::tr("CAPTURA DEL JUEGO");
    pon(sc, "");
    Hud::ItemPanel cb;
    cb.tipo = Hud::ItemPanel::Boton;
    cb.rotulo = seenPid > 0 ? idioma::trf("Capturar {} (congelado, lento o roto)", {seenName}) : std::string(idioma::tr("Capturar el sistema (no hay ningún juego abierto)"));
    cb.nota = idioma::tr("Hilos, registros de la capa y del complemento, entorno de arranque, fallos de la tarjeta, nvidia-smi, MAKO y Steam. Solo lee: no se manda nada.");
    cb.valorTexto = idioma::tr(running ? "Capturando…" : "Capturar"), cb.valor = !running;
    pon(cb, "informe:capturar");
    std::string file;
    if (!g_captureFile.empty()) readSmallFile(g_captureFile, file);
    if (!file.empty()) {
      const std::string name = g_captureFile.substr(g_captureFile.rfind('/') + 1);
      Hud::ItemPanel in;
      in.tipo = Hud::ItemPanel::Info;
      in.rotulo = idioma::trf("{} · {} KB: arrástralo al informe de GitHub", {name, std::to_string((file.size() + 1023) / 1024)});
      in.nota = idioma::tr("Va sin tu usuario, tu carpeta, el nombre del equipo, IDs de Steam, claves, correos ni títulos de ventanas del navegador. Míralo antes.");
      pon(in, "");
      for (const auto &[section, size] : reportcapture::sectionSizes(file)) {
        Hud::ItemPanel n;
        char kb[32];
        std::snprintf(kb, sizeof kb, "%.1f KB", (double)size / 1024.0);
        n.tipo = Hud::ItemPanel::Nota, n.rotulo = section + " · " + kb;
        pon(n, "");
      }
      Hud::ItemPanel ver;
      ver.tipo = Hud::ItemPanel::Boton, ver.rotulo = idioma::tr("Ver la captura");
      ver.nota = idioma::tr("Se abre en tu editor de texto: es exactamente lo que adjuntarías");
      ver.valorTexto = idioma::tr("Ver"), ver.valor = true;
      pon(ver, "informe:ver-captura");
      Hud::ItemPanel q;
      q.tipo = Hud::ItemPanel::Boton, q.rotulo = idioma::tr("No adjuntar la captura");
      q.valorTexto = idioma::tr("Quitar"), q.valor = true;
      pon(q, "informe:quitar-captura");
    }
  }
  /* (v1.18) if the new version is the one that fails: going back to one of the two kept on installing (versiones.h) */
  {
    const std::vector<versiones::Guardada> gs = versiones::lista();
    Hud::ItemPanel sv;
    sv.tipo = Hud::ItemPanel::Seccion, sv.rotulo = idioma::tr("VOLVER A UNA VERSIÓN ANTERIOR");
    pon(sv, "");
    if (gs.empty()) {
      Hud::ItemPanel n;
      n.tipo = Hud::ItemPanel::Nota, n.rotulo = idioma::tr("Aún no hay ninguna guardada: se guardan las dos últimas al instalar encima.");
      pon(n, "");
    }
    for (size_t k = 0; k < gs.size(); k++) {
      Hud::ItemPanel vb;
      vb.tipo = Hud::ItemPanel::Boton, vb.rotulo = idioma::trf("SpatialHub {} · guardada el {}", {gs[k].version, gs[k].fecha});
      vb.nota = idioma::tr(gs[k].funcionaba ? "Funcionaba: hubo un 3D de un minuto con ella. Pide tu clave."
                                            : "No consta que funcionara: no llegó a usarse un minuto en 3D");
      const bool armado = g_volverCual == (int)k + 1 && g_volverHasta > ::time(nullptr);
      vb.valorTexto = idioma::tr(armado ? "¿Seguro? Pica otra vez" : "Volver");
      vb.valor = gs[k].funcionaba, vb.peligro = true;
      pon(vb, "informe:version:" + std::to_string(k + 1));
    }
  }
  Hud::ItemPanel s2;
  s2.tipo = Hud::ItemPanel::Seccion, s2.rotulo = idioma::tr("LO QUE SE ADJUNTA");
  pon(s2, "");
  Hud::ItemPanel in;
  in.tipo = Hud::ItemPanel::Info, in.rotulo = idioma::tr("Solo esto: la versión, el sistema, las tarjetas, el monitor, los complementos, los fallos de la tarjeta y lo importante del registro");
  in.nota = idioma::tr("Sin tu usuario, tu carpeta ni el nombre del equipo. No van ajustes, líneas de Steam ni capturas.");
  pon(in, "");
  size_t i = 0;
  while (i < g_informeDiag.size()) {
    const size_t f = std::min(g_informeDiag.find('\n', i), g_informeDiag.size());
    Hud::ItemPanel n;
    n.tipo = Hud::ItemPanel::Nota, n.rotulo = g_informeDiag.substr(i, f - i);
    if (!n.rotulo.empty()) pon(n, "");
    i = f + 1;
  }
  Hud::ItemPanel r;
  r.tipo = Hud::ItemPanel::Boton, r.rotulo = idioma::tr("Leer otra vez el registro");
  r.valorTexto = idioma::tr("Volver a leer"), r.valor = true;
  pon(r, "informe:leer");
}

/* (3.0.56) a file or folder in the user's own program (xdg-open), apart; the tests open nothing */
static bool abrirConXdg(const std::string &path) {
  if (std::getenv("ODYSSEYVK_PRUEBA_SIN_NAVEGADOR")) {
    std::printf("[informe] would open %s\n", path.c_str());
    return true;
  }
  const pid_t pid = ::fork();
  if (pid == 0) {
    ::setsid();
    if (::fork() != 0) ::_exit(0);
    const int nulo = ::open("/dev/null", O_RDWR);
    if (nulo >= 0) ::dup2(nulo, 0), ::dup2(nulo, 1), ::dup2(nulo, 2);
    ::execlp("xdg-open", "xdg-open", path.c_str(), (char *)nullptr);
    ::_exit(127);
  }
  if (pid > 0) {
    int stt = 0;
    ::waitpid(pid, &stt, 0);
  }
  return pid > 0;
}

/* (3.0.56) the crash's draft with what the user wrote in the fields */
static crashreport::Draft crashDraftNow() {
  crashreport::Draft d = g_crashDraftData;
  d.happened = g_informeDatos.que, d.expected = g_informeDatos.esperaba, d.userSteps = g_informeDatos.pasos;
  return d;
}
static std::string crashText() {
  const crashreport::Draft d = crashDraftNow();
  return "# " + crashreport::title(d) + "\n\n" + crashreport::body(d, g_crash.id + "-session.log");
}

/* (3.0.56) «informe:crash:…»: a game Smoke saw die. Nothing leaves before the user's yes, and then only to the clipboard and the
   browser when the user opens the report */
static bool aplicarCaida(const std::string &que, std::string *aviso) {
  auto load = [](const std::string &id) {
    crashreport::Record r;
    if (!id.empty() && crashreport::loadRecord(id, &r)) {
      if (r.id != g_crash.id) g_crashDraft = false;
      g_crash = r;
    }
    return !g_crash.id.empty();
  };
  if (que.rfind("show:", 0) == 0) {
    if (!load(que.substr(5))) return false;
    if (g_crash.state == "new") crashreport::setState(g_crash.id, "asked"), g_crash.state = "asked";
    return true;
  }
  if (que.rfind("yes", 0) == 0) {
    if (que.size() > 4 && !load(que.substr(4))) return false;
    if (g_crash.id.empty() && !crashreport::pending(&g_crash)) return false;
    std::string log;
    readSmallFile(crashreport::sessionLogPath(g_crash.id), log);
    g_crashDraftData = crashreport::draftOf(g_crash, log);
    g_crashDraft = true;
    g_informeDatos.que = g_crashDraftData.happened, g_informeDatos.esperaba = g_crashDraftData.expected, g_informeDatos.pasos.clear();
    crashreport::setState(g_crash.id, "accepted"), g_crash.state = "accepted";
    crashreport::writeFile(crashreport::draftPath(g_crash.id), crashText());
    if (aviso) *aviso = idioma::tr("reporte preparado: revísalo y ábrelo en GitHub");
    return true;
  }
  if (que.rfind("no", 0) == 0) {
    if (que.size() > 3) load(que.substr(3));
    if (g_crash.id.empty()) return false;
    crashreport::setState(g_crash.id, "dismissed");
    if (g_crashDraft) g_informeDatos = informe::Datos{};
    g_crash = crashreport::Record{}, g_crashDraft = false;
    if (aviso) *aviso = idioma::tr("no se vuelve a preguntar por este cierre");
    return true;
  }
  if (que.rfind("off:", 0) == 0) {
    if (!load(que.substr(4))) return false;
    if (g_crash.action != "smoke-off" || fguard::featureOf(g_crash.suspect) < 0 || g_crash.appid.empty()) return false;
    fguard::Record r{g_crash.appid, g_crash.suspect, ODYSSEYVK_VERSION, "switched off by the user after the game died (" + g_crash.cause + ")",
                     (long)::time(nullptr)};
    r.level = "off";
    const bool ok = fguard::remember(fguard::storePath(), r);
    if (aviso) *aviso = ok ? std::string(idioma::tr("apagada en este juego desde su próximo arranque")) : std::string(idioma::tr("no se pudo guardar"));
    return ok;
  }
  if (que == "view" && g_crashDraft) {
    crashreport::writeFile(crashreport::draftPath(g_crash.id), crashText());
    return abrirConXdg(crashreport::draftPath(g_crash.id));
  }
  if (que == "folder" && g_crashDraft) return abrirConXdg(crashreport::crashDir());
  return false;
}

static bool aplicarInforme(const std::string &que, std::string *aviso) {
  if (que.rfind("crash:", 0) == 0) return aplicarCaida(que.substr(6), aviso);
  if (que == "abrir") {
    g_informe = true;
    g_informeDiag = informe::diagnostico() + reportcapture::briefLines();   /* (3.0.14) with the plugins and the kernel's GPU failures */
    g_pestanaPedida = 3;
    if (aviso) *aviso = idioma::tr("escribe qué pasó y abre el informe en GitHub");
    return true;
  }
  if (que == "volver") {
    g_informe = false;
    g_pestanaPedida = 3;
    return true;
  }
  if (que == "leer") {
    g_informeDiag = informe::diagnostico() + reportcapture::briefLines();   /* (3.0.14) with the plugins and the kernel's GPU failures */
    return true;
  }
  /* (3.0.14) the game capture, apart: the page shows «Capturando…» until its file is there */
  if (que == "capturar") {
    const std::string dir = rutaEstadoOdyssey("informes");
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    char when[32];
    const time_t now = ::time(nullptr);
    std::strftime(when, sizeof when, "%Y%m%d-%H%M%S", std::localtime(&now));
    g_captureAsked = dir + "/capture-" + when + ".txt", g_captureSince = (long)now, g_captureFile.clear();
    if (std::getenv("ODYSSEYVK_PRUEBA_SIN_NAVEGADOR")) {   /* the tests (ctl hud): at once, here, so the painted page has it */
      g_captureFile = reportcapture::save(reportcapture::collect({}).text, g_captureAsked), g_captureAsked.clear();
      return !g_captureFile.empty();
    }
    const std::string exe = rutaProgramaPrincipal();
    const pid_t pid = ::fork();
    if (pid == 0) {
      ::setsid();
      if (::fork() != 0) ::_exit(0);
      const int nulo = ::open("/dev/null", O_RDWR);
      if (nulo >= 0) ::dup2(nulo, 0), ::dup2(nulo, 1), ::dup2(nulo, 2);
      ::execl(exe.c_str(), exe.c_str(), "report", "capture", "--out", g_captureAsked.c_str(), (char *)nullptr);
      ::_exit(127);
    }
    if (pid > 0) {
      int stt = 0;
      ::waitpid(pid, &stt, 0);
    }
    if (aviso) *aviso = idioma::tr(pid > 0 ? "capturando: unos segundos" : "no se pudo capturar");
    return pid > 0;
  }
  if (que == "ver-captura" && !g_captureFile.empty()) {
    if (std::getenv("ODYSSEYVK_PRUEBA_SIN_NAVEGADOR")) return true;
    const pid_t pid = ::fork();
    if (pid == 0) {
      ::setsid();
      if (::fork() != 0) ::_exit(0);
      const int nulo = ::open("/dev/null", O_RDWR);
      if (nulo >= 0) ::dup2(nulo, 0), ::dup2(nulo, 1), ::dup2(nulo, 2);
      ::execlp("xdg-open", "xdg-open", g_captureFile.c_str(), (char *)nullptr);
      ::_exit(127);
    }
    if (pid > 0) {
      int stt = 0;
      ::waitpid(pid, &stt, 0);
    }
    return pid > 0;
  }
  if (que == "quitar-captura") {
    g_captureFile.clear(), g_captureAsked.clear();
    return true;
  }
  if (que.rfind("version:", 0) == 0) {   /* (v1.18) going back to that kept one: the second click launches `spatialhub rollback N` */
    const int cual = std::atoi(que.c_str() + 8);
    const std::vector<versiones::Guardada> gs = versiones::lista();
    if (cual < 1 || (size_t)cual > gs.size() || !gs[(size_t)cual - 1].funcionaba) return false;
    const long ahora = (long)::time(nullptr);
    if (g_volverCual != cual || g_volverHasta <= ahora) {
      g_volverCual = cual, g_volverHasta = ahora + 12;
      if (aviso) *aviso = idioma::trf("pica otra vez para volver a la {}", {gs[(size_t)cual - 1].version});
      return true;
    }
    g_volverCual = 0, g_volverHasta = 0;
    std::string err;
    const std::string n = std::to_string(cual);
    const bool ok = std::getenv("ODYSSEYVK_PRUEBA_SIN_NAVEGADOR") ? true : lanzarAparte("rollback", &err, n.c_str());
    if (aviso) *aviso = ok ? idioma::trf("volviendo a la {}: se pide tu clave y el servicio se reinicia", {gs[(size_t)cual - 1].version})
                           : idioma::trf("no se pudo: {}", {err});
    return ok;
  }
  /* the tests (ODYSSEYVK_PRUEBA_SIN_NAVEGADOR): they neither open the browser nor touch the clipboard, and write «que paso»
     with a hit, as the keyboard does not reach */
  const bool prueba = std::getenv("ODYSSEYVK_PRUEBA_SIN_NAVEGADOR") != nullptr;
  if (prueba && que.rfind("que:", 0) == 0) {
    g_informeDatos.que = que.substr(4);
    return true;
  }
  if (que != "enviar" && que != "copiar") return false;
  if (que == "enviar" && g_informeDatos.que.empty()) {
    if (aviso) *aviso = idioma::tr("escribe primero qué pasó");
    return false;
  }
  /* (3.0.56) a crash's report: English, with Smoke's steps and the session log to attach */
  if (g_crashDraft && !g_crash.id.empty()) {
    const std::string texto = crashText();
    crashreport::writeFile(crashreport::draftPath(g_crash.id), texto);
    std::string err;
    const bool copiado = prueba || copiarAlPortapapeles(texto, &err);
    if (que == "copiar") {
      if (aviso) *aviso = copiado ? std::string(idioma::tr("informe copiado")) : idioma::trf("no se pudo copiar ({}): escríbelo a mano", {err});
      return copiado;
    }
    bool whole = true;
    const std::string u = crashreport::url(kRepoGitHub, crashDraftNow(), g_crash.id + "-session.log", &whole);
    if (prueba) std::printf("[informe] crash report: %zu letters of address (%s): %.90s...\n", u.size(), whole ? "whole" : "short, the rest on the clipboard", u.c_str());
    const bool abierto = prueba || abrirConXdg(u);
    g_browser = abierto;
    if (abierto) crashreport::setState(g_crash.id, "filed"), g_crash.state = "filed";
    if (aviso)
      *aviso = !abierto ? std::string(idioma::tr("no se pudo abrir el navegador: el informe está en el portapapeles"))
               : whole  ? idioma::trf("abierto en el navegador: arrastra {} al informe, revísalo y pulsa «Submit new issue»", {g_crash.id + "-session.log"})
                        : std::string(idioma::tr("abierto en el navegador: pega el informe (está en el portapapeles), arrastra el registro y pulsa «Submit new issue»"));
    return abierto;
  }
  /* (3.0.14) with a capture: its summary in the text and the file's name, to attach by hand */
  std::string diag = g_informeDiag;
  if (!g_captureFile.empty()) {
    std::string file;
    readSmallFile(g_captureFile, file);
    if (!file.empty())
      diag += "Captura del juego (" + g_captureFile.substr(g_captureFile.rfind('/') + 1) + ", " + std::to_string((file.size() + 1023) / 1024) +
              " KB, para adjuntar):\n" + reportcapture::summaryOf(file);
  }
  const std::string texto = informe::cuerpo(g_informeDatos, diag);
  std::string err;
  const bool copiado = prueba || copiarAlPortapapeles(texto, &err);
  if (que == "copiar") {
    if (aviso) *aviso = copiado ? std::string(idioma::tr("informe copiado")) : idioma::trf("no se pudo copiar ({}): escríbelo a mano", {err});
    return copiado;
  }
  informe::guardar(texto);
  /* ODYSSEYVK_PRUEBA_SIN_NAVEGADOR: the tests, which open nothing (the address stays in the log) */
  const std::string u = informe::url(kRepoGitHub, g_informeDatos, diag);
  if (prueba) {
    std::printf("[informe] %zu letras de direccion: %.90s...\n", u.size(), u.c_str());
    g_browser = true;
    return true;
  }
  const pid_t pid = ::fork();
  if (pid == 0) {
    ::setsid();
    if (::fork() != 0) ::_exit(0);
    const int nulo = ::open("/dev/null", O_RDWR);
    if (nulo >= 0) ::dup2(nulo, 0), ::dup2(nulo, 1), ::dup2(nulo, 2);
    ::execlp("xdg-open", "xdg-open", u.c_str(), (char *)nullptr);
    ::_exit(127);
  }
  if (pid > 0) {
    int stt = 0;
    ::waitpid(pid, &stt, 0);
  }
  g_browser = pid > 0;
  if (aviso && pid > 0 && !g_captureFile.empty())
    *aviso = idioma::trf("abierto en el navegador: arrastra {} al informe, revísalo y pulsa «Submit new issue»", {g_captureFile.substr(g_captureFile.rfind('/') + 1)});
  else if (aviso) *aviso = pid > 0 ? std::string(idioma::tr("abierto en el navegador: revísalo y pulsa «Submit new issue»"))
                              : std::string(idioma::tr("no se pudo abrir el navegador: el informe está en el portapapeles"));
  return pid > 0;
}

/* KEYBOARD SHORTCUTS (v1.09): the switch of the global ones and each shortcut, which is changed by clicking its key and
   pressing the new combination. (v1.86) In Ajustes: they were in the 3D tab, which does not open on a monitor without 3D, and there ShaderHub
   has its shortcuts too */
static void shortcutRows(Hud::State &st, const Valores &v, std::vector<std::string> &ids) {
  auto pon = [&](Hud::ItemPanel it, const std::string &id) {
    st.items.push_back(std::move(it));
    ids.push_back(id);
  };
  /* it folds with an arrow (experimental branch); waiting for a shortcut, it stays open */
  Hud::ItemPanel top;
  top.tipo = Hud::ItemPanel::Seccion, top.rotulo = idioma::tr("ATAJOS DE TECLADO"), top.plegable = true;
  top.valor = !g_capturando.empty() || seccionesAbiertas().count("atajos") > 0;
  pon(top, "plegar:atajos");
  if (!top.valor) return;
  Hud::ItemPanel a;
  a.tipo = Hud::ItemPanel::Interruptor, a.rotulo = idioma::tr("Atajos de teclado en todo el escritorio");
  a.nota = idioma::tr("Los atajos valen aunque el teclado lo tenga el vídeo o el juego"), a.valor = v.atajos;
  pon(a, "atajos_globales");
  const std::map<std::string, std::string> puestos = atajos::combos();
  /* (2.7.5) one short list in one place: nine actions, Meta+Shift and a letter, and frame generation on End and Page Up/Down.
     The groups of 1.38 and 1.80 (depth, games, pill size) are gone with the actions they held */
  for (const atajos::Def &d : atajos::lista()) {
    const std::string &combo = puestos.at(d.nombre);
    const std::string name = d.nombre;
    Hud::ItemPanel at;
    at.tipo = Hud::ItemPanel::Atajo, at.rotulo = idioma::tr(d.texto);
    at.valor = g_capturando == d.nombre;
    at.valorTexto = at.valor ? std::string(idioma::tr("Pulsa las teclas…")) : combo.empty() ? std::string(idioma::tr("Sin tecla")) : combo;
    at.apagado = combo.empty() && !at.valor;
    at.borrable = !combo.empty();   /* (v1.80) its cross leaves it without a key */
    at.quitar = combo != d.defecto;
    /* (v1.80) Rodolfo: «que sea más clara en las opciones, especificar que también se aplica para mostrar y no mostrar el hub en el escritorio» */
    if (name == "raton") at.nota = idioma::tr("En el escritorio lo abre y lo cierra. Con 3D, saca la pastilla y le lleva el ratón.");
    else if (name == "fg" || name == "fg+" || name == "fg-") at.nota = idioma::tr("Solo con 3D sobre un juego o un vídeo");
    else if (name == "efectos") at.nota = idioma::tr("Los de shader de lo que estás viendo: un juego, un vídeo o el escritorio Full 3D");
    pon(at, std::string("atajo:") + d.nombre);
  }
}

/* (1.98) the rows of an account's store (Epic, GOG, Amazon) on top of its library in Juegos: signing in (its page in the browser and
   the code pasted here), or the session, its library and signing out */
static void accountRows(Hud::State &st, std::vector<std::string> &ids, int a, int games) {
  auto pon = [&](Hud::ItemPanel it, const std::string &id) {
    st.items.push_back(std::move(it));
    ids.push_back(id);
  };
  const accounts::Status s = accounts::status(a);
  const std::string store = accounts::name(a), n = std::to_string(a);
  Hud::ItemPanel sec;
  sec.tipo = Hud::ItemPanel::Seccion, sec.rotulo = store, sec.talCual = true;
  pon(sec, "");
  if (!accounts::available(a)) {
    Hud::ItemPanel x;
    x.tipo = Hud::ItemPanel::Nota, x.rotulo = idioma::trf("Para {} hace falta {}: viene con Heroic, o se instala aparte", {store, accounts::tool(a)});
    pon(x, "");
    return;
  }
  if (!s.signedIn) {
    Hud::ItemPanel b;
    b.tipo = Hud::ItemPanel::Boton, b.rotulo = idioma::trf("Inicia sesión en {}", {store});
    b.nota = a == accounts::kEpic ? idioma::tr("Se abre su página en tu navegador. Al entrar sale un texto con «authorizationCode»: cópialo entero y pégalo abajo.")
                                  : idioma::tr("Se abre su página en tu navegador. Al entrar, copia la dirección de la página a la que llegas y pégala abajo.");
    b.valorTexto = idioma::tr("Abrir la página"), b.valor = true;
    pon(b, "account:open:" + n);
    Hud::ItemPanel tx;
    tx.tipo = Hud::ItemPanel::Texto, tx.rotulo = idioma::tr("Pega aquí el código");
    tx.nota = a == accounts::kEpic ? "{\"authorizationCode\":\"…\"}" : "https://…code=…";
    tx.ayuda = idioma::trf("Pégalo y pulsa Intro. La sesión la guarda la herramienta de la tienda, no {}.", {st.productName()});
    const std::string id = "integ:account_code_" + n;
    if (g_edit.id == id) tx.valorTexto = g_edit.texto, tx.cursor = (int)g_edit.cursor, tx.seleccion = g_edit.todo;
    pon(tx, id);
  } else {
    Hud::ItemPanel b;
    b.tipo = Hud::ItemPanel::Boton;
    b.rotulo = s.user.empty() ? idioma::trf("{}: sesión iniciada", {store}) : idioma::trf("{}: {}", {store, s.user});
    b.nota = s.refreshing ? std::string(idioma::tr("Trayendo tu biblioteca y sus carátulas…"))
             : s.updated == 0 ? std::string(idioma::tr("Aún no se ha traído tu biblioteca"))
                              : games == 1 ? std::string(idioma::tr("1 juego en tu biblioteca")) : idioma::trf("{} juegos en tu biblioteca", {std::to_string(games)});
    if (s.updated > 0) b.nota += " · " + idioma::trf("Última sincronización · {}", {storesync::stamp(s.updated)});
    b.valorTexto = s.refreshing ? idioma::tr("Sincronizando…") : idioma::tr("Sincronizar librerías"), b.valor = !s.refreshing;
    pon(b, "account:refresh:" + n);
    Hud::ItemPanel o;
    o.tipo = Hud::ItemPanel::Boton, o.rotulo = idioma::trf("Salir de tu cuenta de {}", {store});
    o.nota = idioma::tr("Tu biblioteca sale de aquí; lo instalado se queda en el disco");
    const bool armed = armedReset("account:signout:" + n);
    o.valorTexto = armed ? idioma::tr("¿Seguro? Pica otra vez") : idioma::tr("Cerrar sesión"), o.valor = true;
    o.peligro = armed;
    pon(o, "account:signout:" + n);
  }
  if (!s.error.empty()) {
    Hud::ItemPanel e;
    e.tipo = Hud::ItemPanel::Nota, e.rotulo = idioma::trf("Lo último que dijo {}: {}", {accounts::tool(a), s.error});
    pon(e, "");
  }
}

static std::string gamepadButtonName(pad::Button button, pad::Family family) {
  if (family != pad::Family::Xbox && button >= pad::View && button <= pad::Guide) return pad::symbol(family, button);
  switch (button) {
    case pad::View: return idioma::tr("Vista");
    case pad::Menu: return idioma::tr("Menú");
    case pad::Up: return "↑";
    case pad::Down: return "↓";
    case pad::Left: return "←";
    case pad::Right: return "→";
    default: return pad::symbol(family, button);
  }
}

static std::string gamepadActionHint(pad::Button button, int profile) {
  const bool game = profile == padprofiles::Game;
  const bool video = profile == padprofiles::Video;
  switch (button) {
    case pad::A: return game ? idioma::tr("Elegir") : idioma::tr("Clic");
    case pad::B: return game ? idioma::tr("Atrás") : idioma::tr("Clic derecho");
    case pad::Menu: return game ? idioma::tr("Ajustes") : idioma::tr("Intro");
    case pad::View: return idioma::tr("Ocultar guía");
    case pad::Y: return game ? idioma::tr("Cuadrícula") : idioma::tr("Teclado");
    case pad::LB: return video ? std::string(idioma::tr("Volumen")) + " −" : idioma::tr("Pestaña");
    case pad::RB: return video ? std::string(idioma::tr("Volumen")) + " +" : idioma::tr("Pestaña");
    case pad::LT: return video ? std::string(idioma::tr("Desplazar")) + " ↑" : std::string();
    case pad::RT: return video ? std::string(idioma::tr("Desplazar")) + " ↓" : std::string();
    default: return {};
  }
}

/* (3.2.28) the Guide owner chosen here differs from what Steam's file has, and Steam is open: the write waits for it to close.
   Only for an explicit owner (the hub's wheel or Steam): with the controller off nobody is waiting for the button */
bool guideWaitsForSteam() {
  if (!integ::steamAbierto()) return false;
  const std::string want = integ::guideWanted();
  return (want == "no" || want == "si") && !integ::steamGuidePending(want).empty();
}

/* (3.6.2) what vm-device-bridge says, for its row: asked at most every 3 s (a local socket that answers at once) */
static std::string vmPadNote(const vmbridge::Settings &config) {
  static double askedAt = -100.0;
  static bool running = false;
  static vmbridge::Status status;
  const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
  if (now - askedAt > 3.0) {
    askedAt = now;
    running = vmbridge::queryStatus(&status, 20);
  }
  if (config.mode == vmbridge::Mode::kOff) return std::string();
  if (!running) return idioma::tr("El puente de mandos no está en marcha");
  if (status.forward == 0) return idioma::trf("A la máquina le falta el reenvío del puerto {}", {std::to_string(config.port)});
  switch (status.notice) {
    case vmbridge::Notice::kNone: return idioma::tr("La máquina virtual está apagada");
    case vmbridge::Notice::kStarting: return idioma::tr("Windows está arrancando");
    case vmbridge::Notice::kReady:
      if (status.state == vmbridge::State::kForwarding) return idioma::tr("Ahora los mandos van a Windows");
      return config.mode == vmbridge::Mode::kAlways ? idioma::tr("Listo: van a Windows mientras esté encendida")
                                                    : idioma::tr("Listo: pasan a Windows cuando su ventana está al frente");
    case vmbridge::Notice::kMissingBridge: return idioma::tr("Falta el puente del mando en Windows");
    case vmbridge::Notice::kGuestError: return idioma::tr("El puente del mando en Windows dio un error");
    case vmbridge::Notice::kPadTaken: return idioma::tr("Otro programa tiene el mando: no pasa a Windows");
    default: return std::string();
  }
}

static void gamepadRows(Hud::State &st, const Valores &v, std::vector<std::string> &ids) {
  auto row = [&](Hud::ItemPanel::Tipo type, std::string title, const char *id) -> Hud::ItemPanel & {
    ids.push_back(id);
    Hud::ItemPanel &item = st.items.emplace_back();
    item.tipo = type;
    item.rotulo = std::move(title);
    return item;
  };
  auto &mode = row(Hud::ItemPanel::Interruptor, idioma::tr("Modo de mando"), "mando");
  mode.valor = v.mando;
  mode.ayuda = idioma::tr("La cruceta navega por el hub y el stick izquierdo mueve el cursor.");
  const bool pendingGuide = guideWaitsForSteam();
  if (st.onDesktop && v.mando && !v.guiaASteam && !pendingGuide)
    mode.nota = idioma::tr("En el escritorio, pulsa Guía para abrir el lanzador o mantén Guía 1,5 s para abrir Consola.");
  auto &guide = row(Hud::ItemPanel::Interruptor, idioma::tr("Abrir Steam Big Picture con Guía"), "guia_a_steam");
  guide.valor = v.guiaASteam;
  guide.ayuda = idioma::tr("Reservar Guía para SpatialHub desactiva los atajos de Guía de Steam. Devolverla a Steam restaura el ajuste de la cuenta. Se aplica con Steam cerrado.");
  /* (3.2.28) the service only writes Steam's Guide settings with Steam closed: while the change waits, the row says so and the
     same «Cerrar y aplicar» as the launch options is offered (Rodolfo: «siempre que haya parámetros pendientes ofrece cerrar y
     aplicar los nuevos») */
  if (pendingGuide) {
    guide.nota = idioma::tr("Steam está abierto: se aplica solo en cuanto lo cierres");
    const bool gameRunning = !closeapply::runningSteamGames().empty();
    auto &apply = row(Hud::ItemPanel::Boton, idioma::tr("Cerrar Steam y aplicar ya"), "guia_a_steam:apply");
    apply.nota = gameRunning ? idioma::tr("Hay un juego abierto: se cierra también y se vuelve a abrir. Lo que no tengas guardado se pierde")
                             : idioma::tr("Steam se cierra, se aplica y se vuelve a abrir");
    apply.valorTexto = idioma::tr("Cerrar y aplicar"), apply.valor = true;
  }
  const auto &device = st.gamepadSnapshot;
  row(Hud::ItemPanel::GamepadTest, !v.mando ? idioma::tr("Apagado") :
      device.name.empty() ? idioma::tr("Sin mando conectado") : device.name, "");
  auto &test = row(Hud::ItemPanel::Boton, idioma::tr("Prueba de botones y ejes"), "gamepad:test");
  test.nota = st.gamepadTesting ? pad::prompt(idioma::tr("Mantén B pulsado para salir"), st.padFamily) : std::string();
  test.valorTexto = st.gamepadTesting ? idioma::tr("Terminar prueba") : idioma::tr("Probar entradas");
  test.valor = v.mando && !device.name.empty();
  auto &rumble = row(Hud::ItemPanel::Boton, idioma::tr("Vibración"), "gamepad:rumble");
  rumble.valor = v.mando && device.rumble;
  rumble.valorTexto = idioma::tr("Probar vibración");
  if (v.mando && !device.name.empty() && !device.rumble) rumble.nota = idioma::tr("Vibración no disponible en este mando");

  auto &confirm = row(Hud::ItemPanel::Opciones, idioma::tr("Botón para elegir"), "mando_confirmar");
  confirm.opciones = {pad::prompt(idioma::tr("A, el de abajo"), st.padFamily), pad::prompt(idioma::tr("B, el de la derecha"), st.padFamily)};
  confirm.elegido = v.mandoDerecha ? 1 : 0;
  confirm.ayuda = idioma::tr("El de la derecha es como en Nintendo; el otro vuelve atrás.");

  row(Hud::ItemPanel::Seccion, idioma::tr("Cursor"), "").talCual = true;
  auto &cursor = row(Hud::ItemPanel::Opciones, idioma::tr("Cursor sobre el hub"), "cursor_3d");
  cursor.opciones = {idioma::tr("Del sistema"), idioma::tr("Del hub"), idioma::tr("Del mando")};
  cursor.cursores = true;
  cursor.elegido = v.cursorEstilo;
  auto &mouse = row(Hud::ItemPanel::Interruptor, idioma::tr("El mando como ratón en el escritorio"), "mando_raton");
  mouse.valor = v.mandoRaton;
  mouse.ayuda = pad::prompt(idioma::tr("El stick izquierdo mueve el cursor, el derecho desplaza la página y la cruceta navega. En vídeos, LT y RT desplazan, LB y RB ajustan el volumen. Pulsa Vista para abrir u ocultar la guía. Durante un juego, el mando es del juego."), st.padFamily);
  if (st.padFamily != pad::Family::Xbox) {
    const std::string view = idioma::tr("Vista");
    const auto index = mouse.ayuda.find(view);
    if (index != std::string::npos && !view.empty()) mouse.ayuda.replace(index, view.size(), pad::symbol(st.padFamily, pad::View));
  }
  if (v.mandoRaton)
    row(Hud::ItemPanel::Interruptor, idioma::tr("Botones del mando en el borde derecho"), "mando_columna").valor = v.mandoColumna;

  if (keyboardCan()) {
    row(Hud::ItemPanel::Seccion, idioma::tr("Teclado"), "").talCual = true;
    auto &keyboard = row(Hud::ItemPanel::Interruptor, idioma::tr("Teclado en pantalla con el mando"), "teclado_mando");
    keyboard.valor = keyboardOn(v);
    keyboard.ayuda = pad::prompt(idioma::tr("Y abre el teclado en el escritorio. En un juego, usa el botón central + Y. Al desactivarlo se recupera el teclado virtual anterior de KDE."), st.padFamily);
    if (keyboard.valor) {
      auto &position = row(Hud::ItemPanel::Opciones, idioma::tr("Posición del teclado"), "teclado_lugar");
      position.opciones = {idioma::tr("Abajo"), idioma::tr("Junto al campo")};
      position.elegido = v.tecladoCampo ? 1 : 0;
    }
  }

  /* (3.6.2) the pads in a Guesthouse Windows VM, only where there is one (or the bridge): vm-device-bridge keeps its own
     settings file (vm_pad), which it reads again by itself when it changes */
  if (vmbridge::relevant()) {
    row(Hud::ItemPanel::Seccion, idioma::tr("Windows en la máquina virtual"), "").talCual = true;
    const vmbridge::Settings bridge = vmbridge::readSettings();
    auto &vm = row(Hud::ItemPanel::Opciones, idioma::tr("Mandos en Windows"), "vm_pad");
    vm.opciones = {idioma::tr("Automático"), idioma::tr("Siempre"), idioma::tr("Apagado")};
    vm.elegido = bridge.mode == vmbridge::Mode::kAlways ? 1 : bridge.mode == vmbridge::Mode::kOff ? 2 : 0;
    vm.ayuda = idioma::tr("Tus mandos siguen en Linux: Windows recibe una copia mientras su ventana está al frente. Guía abre siempre el hub, y el menú del mando tiene el botón Xbox de Windows.");
    vm.nota = vmPadNote(bridge);
  }

  auto &section = row(Hud::ItemPanel::Seccion, idioma::tr("Remapeo de botones"), "");
  section.talCual = true;
  auto &view = row(Hud::ItemPanel::Opciones, idioma::tr("Perfil"), "gamepad:profile");
  view.opciones = {idioma::tr("Escritorio"), idioma::tr("Vídeos"), idioma::tr("Juegos")};
  view.elegido = st.gamepadProfile;
  if (st.gamepadProfile == padprofiles::Game) view.nota = idioma::tr("Este perfil se aplica mientras el hub tiene el mando en un juego");
  const auto &buttons = padprofiles::kRemappable;
  std::vector<std::string> names;
  for (pad::Button button : buttons) names.push_back(gamepadButtonName(button, st.padFamily));
  auto indexOf = [&](int button) { return (int)(std::find(buttons.begin(), buttons.end(), button) - buttons.begin()); };
  auto &action = row(Hud::ItemPanel::Desplegable, idioma::tr("Acción original"), "gamepad:action");
  action.opciones = names;
  action.elegido = indexOf(st.gamepadAction);
  action.valorTexto = action.rotulo + " · " + action.opciones[action.elegido];
  for (pad::Button input : buttons) action.ayudas.push_back(gamepadActionHint(input, st.gamepadProfile));
  auto &button = row(Hud::ItemPanel::Desplegable, idioma::tr("Botón asignado"), "gamepad:binding");
  button.opciones = std::move(names);
  button.elegido = indexOf(st.gamepadBindings.input[st.gamepadAction]);
  button.valorTexto = button.rotulo + " · " + button.opciones[button.elegido];
  auto &restore = row(Hud::ItemPanel::Boton, idioma::tr("Perfil de fábrica"), "gamepad:reset");
  restore.valor = st.gamepadBindings.input != pad::Bindings().input;
  restore.valorTexto = idioma::tr("Restaurar");
}

/* (2.8.0) the pages that were written inside llenarFilas, as functions of their own for the page registry (hub_pages.h) */
/* Ajustes (tab 3) */
/* ---- (2.8.0) AJUSTES › COMPLEMENTOS (plugin_catalog.h) ------------------------------------------------------------------
   Every plugin of the catalogue, ours and other people's, with its state and what can be done with it, after «LO ESENCIAL»: the
   models a new user needs. Rodolfo's rules: nothing forces anything (each essential is skippable); «Descargar» runs apart and never
   blocks the panel; a plugin in the user's folder is removed after a second click, and its settings stay unless asked; a package's
   removal is only shown (it needs root: the command is copied, never run from here); a tool that is not ours is never touched. */
static plugins::Facts pluginFacts(const Hud::State &st);
static std::string g_pluginCopyKey;              /* what was just copied («home:<id>», «cmd:<id>»), until g_pluginCopiedUntil */
static double g_pluginCopiedUntil = 0.0;
static std::string g_pluginRemoveArmed;          /* the plugin whose «Quitar» was clicked once */
static long g_pluginRemoveUntil = 0;
static std::set<std::string> g_pluginSettingsToo;   /* «Borrar también sus ajustes», by plugin: off by default */
static std::set<std::string> g_pluginOpen;          /* (3.0.34) the cards whose «Más» is open */
static std::map<std::string, std::vector<std::string>> g_cardActions;   /* (3.0.34) what each button of a plugin's card does, by button, as last built */
static std::string g_essentialArmed;             /* the essential whose third-party terms were shown by a first click */
static long g_essentialArmedUntil = 0;
/* the user's nvngx_dlssnr.dll in Downloads: looked at once per opening of the panel, away from its thread (the file is read whole) */
static struct DlssWatch {
  std::atomic<int> phase{0};   /* 0 not started · 1 working · 2 done */
  std::mutex lock;
  dlssimport::Result result;
  bool extractedNow = false;
} g_dlss;
static void startDlssWatch() {
  int expected = 0;
  if (!g_dlss.phase.compare_exchange_strong(expected, 1)) return;
  const bool extractToo = plugins::find(plugins::installed(), "neural") != nullptr;   /* as the service does (main.cpp) */
  std::thread([extractToo] {
    dlssimport::Result r = dlssimport::scan();
    bool extracted = false;
    if (extractToo && r.verdict == dlssimport::Verdict::Ok && r.outcome == dlssimport::Outcome::Nothing) {
      r = dlssimport::extract(r);
      extracted = r.outcome == dlssimport::Outcome::Extracted;
    }
    {
      std::lock_guard<std::mutex> g(g_dlss.lock);
      g_dlss.result = r, g_dlss.extractedNow = extracted;
    }
    g_dlss.phase.store(2);
  }).detach();
}
static std::string pluginCategoryName(const std::string &c) {
  if (c == SHP_CATEGORY_NEURAL) return idioma::tr("RENDERIZADO NEURONAL");
  if (c == SHP_CATEGORY_EFFECTS) return idioma::tr("EFECTOS");
  if (c == SHP_CATEGORY_UPSCALING) return idioma::tr("ESCALADO");
  if (c == SHP_CATEGORY_FRAMEGEN) return idioma::tr("GENERACIÓN DE CUADROS");
  if (c == SHP_CATEGORY_BACKGROUNDS) return idioma::tr("FONDOS");
  if (c == SHP_CATEGORY_STORES) return idioma::tr("TIENDAS");
  return idioma::tr("HERRAMIENTAS");
}
static std::string pluginStateName(plugins::State s) {
  switch (s) {
  case plugins::State::Integrated: return idioma::tr("Integrado");
  case plugins::State::InstalledUser: return idioma::tr("Instalado");
  case plugins::State::InstalledSystem: return idioma::tr("Instalado (paquete del sistema)");
  case plugins::State::Detected: return idioma::tr("Detectado");
  case plugins::State::NotInstalled: break;
  }
  return idioma::tr("No instalado");
}
/* (2.8.2) an essential as it is now: its download, when one runs (the depth network's through `descargar`, a neural model's through the
   plugin's program), with its percentage when it is known; Complementos and the first-run picker share it */
struct EssentialLive {
  plugins::EssentialState state = plugins::EssentialState::Missing;
  int percent = -1;
  std::string progress;   /* what a download in progress says, when it says something of its own */
};
static EssentialLive essentialLive(const plugins::Essential &e) {
  using ES = plugins::EssentialState;
  EssentialLive l;
  l.state = e.state;
  if (l.state == ES::Missing && e.id == "depth" && descargaEnMarcha()) l.state = ES::Downloading, l.progress = textoDescarga();
  if ((l.state == ES::Missing || l.state == ES::NeedsPlugin) && neuralmodels::busy() && neuralmodels::state().job.what == "download" &&
      neuralmodels::state().job.subject == e.id) {
    l.state = ES::Downloading;
    struct stat sb {};
    const std::string part = neuralmodels::modelsDir() + "/.downloads/" + e.id + ".safetensors.part";
    if (e.downloadBytes > 0 && ::stat(part.c_str(), &sb) == 0 && sb.st_size > 0)
      l.percent = (int)std::min<unsigned long long>(100, (unsigned long long)sb.st_size * 100 / e.downloadBytes);
  }
  return l;
}
static void fillTrace(const char *what);
/* (3.2) THE NEURAL PLUGIN'S MODELS, in its card's details in Complementos: the one place to import a model from the downloads folder and to
   delete one (the neural pages only choose; Rodolfo kept these when the pages' «MODELOS» list went). Downloading the Re-Detailer and the
   official extraction from the user's own nvngx_dlssnr.dll in Descargas stay the essentials' rows above. The plugin's `neural-models` does
   the work, one job at a time; the list is read while these rows are in sight (g_modelsShown) */
static bool g_modelsShown = false;
template <class Pon> static void filasModelosComplemento(Pon &&pon) {
  const neuralmodels::State &s = neuralmodels::state();
  g_modelsShown = true;
  const auto info = [&](const std::string &label, const std::string &note, const std::string &help = std::string()) {
    Hud::ItemPanel i;
    i.tipo = Hud::ItemPanel::Info, i.rotulo = label, i.nota = note, i.ayuda = help;
    pon(i, "");
  };
  const auto heading = [&](const char *name, const std::string &note) {
    Hud::ItemPanel h;
    h.tipo = Hud::ItemPanel::Seccion, h.talCual = true, h.rotulo = name, h.nota = note;
    pon(h, "");
  };
  if (neuralmodels::program().empty()) {
    info(idioma::tr("Falta el gestor de modelos"), idioma::tr("Actualiza el complemento de SpatialHub: el instalado no lo trae."));
    return;
  }
  const neuralmodels::Runner &job = s.job;
  const bool idle = job.pid <= 0;
  size_t listed = 0;
  for (const neuralmodels::Model &m : s.models) listed += m.installed ? 1 : 0;
  heading(idioma::tr("Modelos instalados"), s.loaded ? std::to_string(listed) : std::string());
  if (!idle) {
    const std::string word = job.what == "import" ? idioma::tr("Importando…") : job.what == "download" ? idioma::tr("Descargando…") : idioma::tr("Borrando…");
    info(word, job.subject.substr(job.subject.rfind('/') == std::string::npos ? 0 : job.subject.rfind('/') + 1));
  }
  if (!s.loaded) info(idioma::tr("Leyendo los modelos…"), std::string());
  /* what is installed: each one with its size and, on hovering, what the plugin says of it; «Borrar» asks twice */
  for (const neuralmodels::Model &m : s.models) {
    const bool official = m.name == "official";
    if (!m.installed) continue;
    std::string help;
    const auto line = [&](const char *label, const std::string &v) {
      if (!v.empty()) help += (help.empty() ? "" : "\n") + std::string(label) + ": " + v;
    };
    line(idioma::tr("Formato"), m.format);
    line(idioma::tr("Origen"), m.source);
    line(idioma::tr("Autor"), m.author);
    line(idioma::tr("Licencia"), m.licence);
    line(idioma::tr("Entrenamiento"), m.training);
    line(idioma::tr("Carpeta"), m.folder);
    if (!m.usable) line(idioma::tr("No se puede usar"), m.refusal);
    const std::string label = official ? std::string(idioma::tr("Oficial")) : m.name;
    const std::string size = neuralMegabytes(m.bytes) + " MB" + (m.usable ? std::string() : " · " + std::string(idioma::tr("no se puede usar")));
    if (!m.removable && official) {
      info(label, size, help);
      continue;
    }
    Hud::ItemPanel b;
    b.tipo = Hud::ItemPanel::Boton, b.rotulo = label, b.nota = size, b.ayuda = help;
    b.valorTexto = idioma::tr("Borrar"), b.valor = idle;
    if (g_perfilBorrar == "neural|model|" + m.name && (long)std::time(nullptr) < g_perfilBorrarHasta) b.valorTexto = idioma::tr("¿Seguro? Pica otra vez");
    pon(b, "efx:nf:model_remove:" + m.name);
  }
  /* importing from the downloads folder: what neuralmodels::candidates finds there */
  const std::string downloads = neuralmodels::downloadsDir();
  heading(idioma::tr("Importar desde Descargas"), std::to_string(s.found.size()));
  if (s.found.empty())
    info(idioma::tr("Nada que importar"), downloads.empty() ? std::string(idioma::tr("No hay carpeta de descargas")) : downloads,
         idioma::tr("Busca archivos .safetensors y carpetas con un manifest.json, un model.safetensors o un adapter.safetensors."));
  for (const neuralmodels::Candidate &c : s.found) {
    if (c.kind == neuralmodels::Candidate::Dll) {
      info(c.name, idioma::tr("Un .dll no se puede leer"),
           idioma::tr("El interior de sus pesos no está documentado. Pídele a su autor el adaptador (.safetensors) o el modelo canónico, y vuelve a pulsar Importar."));
      continue;
    }
    Hud::ItemPanel b;
    b.tipo = Hud::ItemPanel::Boton, b.rotulo = c.name;
    b.nota = c.kind == neuralmodels::Candidate::Folder ? std::string(idioma::tr("Carpeta")) : neuralMegabytes(c.bytes) + " MB";
    b.ayuda = c.path;
    b.valorTexto = idioma::tr("Importar"), b.valor = idle;
    pon(b, "efx:nf:model_import:" + c.path);
  }
}
static void complementosRows(Hud::State &st, std::vector<std::string> &ids) {
  auto pon = [&](Hud::ItemPanel it, const std::string &id) {
    st.items.push_back(std::move(it));
    ids.push_back(id);
  };
  startDlssWatch();
  /* ODYSSEYVK_HUD_CARDS_OPEN=id,id: those cards' «Más» open (`ctl hud`, to look at them) */
  static const bool openedByEnv = [] {
    if (const char *e = std::getenv("ODYSSEYVK_HUD_CARDS_OPEN"))
      for (std::string list = e, id; !list.empty();) {
        const size_t comma = list.find(',');
        id = list.substr(0, comma), list = comma == std::string::npos ? std::string() : list.substr(comma + 1);
        if (!id.empty()) g_pluginOpen.insert(id);
      }
    /* (3.2) `ctl hud` paints once: the neural card's models are read first, as the panel's loop would (filasModelosComplemento) */
    if (g_pluginOpen.count("neural") && !neuralmodels::program().empty())
      for (int i = 0; i < 150 && !(neuralmodels::state().loaded && neuralmodels::state().listing.pid <= 0); i++) {
        neuralmodels::tick(true);
        usleep(20000);
      }
    return true;
  }();
  (void)openedByEnv;
  Hud::ItemPanel sp;
  /* (3.0.30) it does not fold: its section of Ajustes is it */
  sp.tipo = Hud::ItemPanel::Seccion, sp.rotulo = idioma::tr("COMPLEMENTOS");
  pon(sp, "");
  fillTrace("plugins: start");
  {
    using pluginactions::Apart;
    const auto status = pluginactions::apartState(".zip-import");
    Hud::ItemPanel zip;
    zip.tipo = Hud::ItemPanel::Boton;
    zip.rotulo = idioma::tr("Instalar desde ZIP");
    zip.valor = status != Apart::Running;
    zip.valorTexto = idioma::tr(zip.valor ? "Elegir ZIP" : "Instalando…");
    zip.nota = status == Apart::Done ? idioma::tr("Se aplica al volver a abrir el panel")
             : status == Apart::Failed ? idioma::trf("No se pudo: mira {}", {pluginactions::installLog(".zip-import")})
             : idioma::tr("Usa un complemento de SpatialHub de una fuente de confianza.");
    zip.ayuda = "spatialhub plugin install FILE.zip";
    pon(zip, "plugin:zip:local");
  }
  const std::vector<plugins::Installed> inst = plugins::installed();
  const std::vector<plugins::Item> items = plugins::catalogue(inst, pluginFacts(st), plugins::choices());
  const std::string &distro = pluginactions::distroTag();
  const bool neuralOn = !neuralown::installedLibrary().empty();
  const bool copiedNow = monotonicSeconds() < g_pluginCopiedUntil;
  auto note = [&](const std::string &text, const std::string &help = std::string()) {
    Hud::ItemPanel n;
    n.tipo = Hud::ItemPanel::Nota, n.rotulo = text, n.ayuda = help;
    pon(n, "");
  };
  /* a line in a box with a button to copy it */
  auto copyLine = [&](const std::string &text, const std::string &key, const std::string &id) {
    Hud::ItemPanel l;
    l.tipo = Hud::ItemPanel::Linea, l.valorTexto = text;
    l.valor = copiedNow && g_pluginCopyKey == key;
    l.nota = idioma::tr(l.valor ? "Copiado" : "Copiar");
    pon(l, id);
  };
  /* (3.0.2) plugin updates (plugin_updates.h): everyone's setting first; each plugin's rows go under its own */
  const std::map<std::string, plugins::Choice> chosen = plugins::choices();
  {
    Hud::ItemPanel u;
    u.tipo = Hud::ItemPanel::Opciones, u.rotulo = idioma::tr("Actualizaciones");
    u.opciones = {idioma::tr("Aplicar solas"), idioma::tr("Preguntar"), idioma::tr("No buscar")};
    u.elegido = (int)pluginupdates::globalMode(chosen);
    u.ayuda = idioma::tr("Una vez al día y al abrir el panel se mira si hay versión nueva. «Aplicar solas» instala sola la de los complementos de SpatialHub cuando nada la usa (ningún juego ni el visor) y guarda la anterior; «Preguntar» la ofrece con «Actualizar». Lo que no es de SpatialHub (MAKO, gamescope…) solo avisa: se instala al pulsar «Actualizar».");
    pon(u, "plugin:updmode:*");
  }
  const long nowSeconds = (long)::time(nullptr);
  bool linkShown = false;   /* the developer's link went with the update's rows: the removal's does not repeat it */
  auto updateRows = [&](const plugins::Item &it) {
    const pluginupdates::Source src = pluginupdates::sourceOf(it);
    if (src.repo.empty()) return;
    const std::string &id = it.entry.id;
    const pluginupdates::State us = pluginupdates::readState(id);
    const pluginupdates::Mode mode = pluginupdates::modeFor(chosen, id);
    if (!src.installable) {   /* a tool SpatialHub does not install: its newer version, and «Actualizar» the way it came */
      if (toolUpdateRows(it, us, mode, nowSeconds, note, copyLine, pon)) linkShown = true;
      return;
    }
    const pluginactions::Apart run = pluginactions::apartState(id);
    if (mode != pluginupdates::Mode::Off) {
      if (pluginupdates::canUpdate(us) && !us.latest.empty()) {
        /* (3.0.8) Rodolfo: «si lo haces tú mejor pon actualizando». Pressed while only the viewer holds it, the service relaunches the
           viewer and installs it in between; «Aplicar solas» does the same by itself. Either way the row says «Actualizando…» */
        const bool working = run == pluginactions::Apart::Running || pluginUpdateApplying(us, nowSeconds);
        Hud::ItemPanel b;
        b.tipo = Hud::ItemPanel::Boton, b.rotulo = idioma::trf("Versión {} disponible", {us.latest});
        b.nota = working ? std::string(idioma::tr("Si lo usa el visor 3D, se cierra y vuelve en un momento"))
                 : run == pluginactions::Apart::Failed && us.status != "deferred" ? idioma::trf("No se pudo: mira {}", {pluginactions::installLog(id)})
                                                                                  : pluginDeferredNote(us);
        b.valorTexto = idioma::tr(working ? "Actualizando…" : "Actualizar");
        b.valor = !working;
        pon(b, "plugin:update:" + id);
      } else if (us.status == "needs-host" && !us.needs.empty()) {
        note(idioma::trf("La versión {} necesita SpatialHub {}", {us.latest, us.needs}));
      } else if (us.status == "abi") {
        note(idioma::trf("La versión {} es para otra versión de SpatialHub", {us.latest}));
      } else if ((us.status == "failed" || us.status == "bad-checksum") && !us.latest.empty() && it.installed &&
                 versioncmp::newer(us.latest, it.installed->manifest.version)) {
        /* (3.0.8) never a dead row: the reason, and the same button again */
        Hud::ItemPanel b;
        b.tipo = Hud::ItemPanel::Boton, b.rotulo = idioma::trf("No se pudo actualizar a {}", {us.latest});
        b.nota = us.status == "bad-checksum" ? std::string(idioma::tr("La descarga no coincide con su suma SHA-256")) : us.detail;
        b.valorTexto = idioma::tr(run == pluginactions::Apart::Running ? "Actualizando…" : "Reintentar");
        b.valor = run != pluginactions::Apart::Running;
        pon(b, "plugin:update:" + id);
      } else if (us.status == "applied" && nowSeconds - us.appliedAt < 3 * 86400) {
        note(idioma::trf("Actualizado a {}", {us.applied}));
      }
    }
    if (const std::string prev = pluginupdates::previousVersion(id); !prev.empty()) {
      const bool newerKept = it.installed && versioncmp::newer(prev, it.installed->manifest.version);
      Hud::ItemPanel b;
      b.tipo = Hud::ItemPanel::Boton;
      b.rotulo = newerKept ? idioma::trf("Volver a la {}", {prev}) : idioma::trf("Volver a la anterior ({})", {prev});
      b.valorTexto = idioma::tr(run == pluginactions::Apart::Running ? "Actualizando…" : "Volver");
      b.valor = run != pluginactions::Apart::Running;
      pon(b, "plugin:rollback:" + id);
    }
    if (!src.own) {   /* (3.0.20) a third party's plugin: never installed alone, so only «Avisar» or «No buscar» */
      toolModeRow(id, mode, pon);
      return;
    }
    Hud::ItemPanel o;
    o.tipo = Hud::ItemPanel::Opciones, o.rotulo = idioma::tr("Sus actualizaciones");
    o.opciones = {idioma::tr("Como todos"), idioma::tr("Aplicar solas"), idioma::tr("Preguntar"), idioma::tr("No buscar")};
    pluginupdates::Mode own;
    o.elegido = pluginupdates::overrideOf(chosen, id, &own) ? (int)own + 1 : 0;
    pon(o, "plugin:updmode:" + id);
  };
  /* ---- LO ESENCIAL */
  Hud::ItemPanel head;
  head.tipo = Hud::ItemPanel::Seccion, head.rotulo = idioma::tr("LO ESENCIAL");
  pon(head, "");
  dlssimport::Result dlss;
  bool dlssDone = false, dlssExtractedNow = false;
  if (g_dlss.phase.load() == 2) {
    std::lock_guard<std::mutex> g(g_dlss.lock);
    dlss = g_dlss.result, dlssExtractedNow = g_dlss.extractedNow, dlssDone = true;
  }
  for (const plugins::Essential &e : plugins::essentials(neuralOn)) {
    using ES = plugins::EssentialState;
    const EssentialLive live = essentialLive(e);
    const ES state = live.state;
    const int percent = live.percent;
    const std::string &progress = live.progress;
    std::string text;
    switch (state) {
    case ES::Installed: text = idioma::tr("Instalado"); break;
    case ES::Missing: text = idioma::tr("Falta"); break;
    case ES::Downloading:
      text = !progress.empty() ? progress : percent >= 0 ? idioma::trf("Descargando… {} %", {std::to_string(percent)}) : std::string(idioma::tr("Descargando…"));
      break;
    case ES::NeedsPlugin: text = idioma::tr("Necesita el complemento de renderizado neuronal"); break;
    case ES::NeedsOwnFile: text = idioma::tr("Se detecta de tu propio nvngx_dlssnr.dll"); break;
    }
    if (e.recommended && state != ES::Installed) text = std::string(idioma::tr("Recomendado")) + " · " + text;   /* (3.0.12) */
    if (e.downloadBytes > 0) text += " · " + neuralMegabytes(e.downloadBytes) + " MB";
    if (state == ES::Missing) {
      const auto out = g_modelOutcome.find(e.id);
      if (out != g_modelOutcome.end() && !out->second.empty()) text = idioma::trf("No se pudo: {}", {out->second});
    }
    Hud::ItemPanel r;
    r.rotulo = idioma::tr(e.name.c_str()), r.nota = text, r.ayuda = idioma::tr(e.description.c_str());
    const bool canDownload = !e.downloadHow.empty() && (state == ES::Missing || state == ES::Downloading);
    if (canDownload) {
      const bool armed = g_essentialArmed == e.id && g_essentialArmedUntil > (long)::time(nullptr);
      r.tipo = Hud::ItemPanel::Boton;
      r.valorTexto = idioma::tr(state == ES::Downloading ? "Descargando…" : (e.notice && armed ? "Acepto: descargar" : "Descargar"));
      r.valor = state == ES::Missing;
      pon(r, "plugin:essential:" + e.id);
    } else {
      r.tipo = Hud::ItemPanel::Info;
      pon(r, "");
    }
    if (e.notice && state == ES::Missing) {   /* a third party's terms, read before the second click */
      std::string host = e.page;
      if (const size_t p = host.find("://"); p != std::string::npos) host = host.substr(p + 3);
      host = host.substr(0, host.find('/'));
      Hud::ItemPanel n;
      n.tipo = Hud::ItemPanel::Linea;
      n.valorTexto = idioma::trf("Es una red modificada que publica su autor; SpatialHub no trae el modelo propio de NVIDIA. Se descarga de la página de su autor ({}) y la usas bajo sus condiciones.", {host});
      pon(n, "");
      if (!e.licence.empty()) {
        Hud::ItemPanel l;
        l.tipo = Hud::ItemPanel::Linea, l.valorTexto = std::string(idioma::tr("Condiciones de su autor")) + ": " + e.licence;
        pon(l, "");
      }
    }
    if (e.id == "neural-re-detailer" && neuralOn) {   /* (2.8.2) the plugin's index says whether it runs without the official extraction */
      neuralmodels::wantIndex();
      if (neuralmodels::needsOfficial(e.id) == 1 && !dlssimport::extractionThere())
        note(idioma::tr("Con tu versión del complemento neuronal necesita también el modelo oficial: actualízalo para usarlo solo."));
    }
    if (e.id == "neural-official") {
      if (state != ES::Installed) note(idioma::tr("Viene con los juegos que traen el renderizado neuronal de DLSS 5. Copia tu nvngx_dlssnr.dll a tu carpeta de Descargas: al siguiente inicio SpatialHub lo extrae, te avisa y después puedes borrarlo. SpatialHub nunca lo descarga."));
      if (dlssDone && dlss.outcome == dlssimport::Outcome::WrongFile) note(idioma::tr(dlssimport::describe(dlss.verdict)));
      if (dlssDone && dlss.outcome == dlssimport::Outcome::NeedsExtractor) note(idioma::tr("Para extraerlo hace falta el complemento de renderizado neuronal al día (0.4.3 o posterior)"));
      if (dlssDone && dlssExtractedNow)
        note(idioma::tr("Extrajimos el modelo de DLSS de tu carpeta de Descargas; ya puedes borrar el archivo, SpatialHub conserva la extracción."));
    }
  }
  fillTrace("plugins: essentials");
  /* ---- the plugins, by category */
  static const char *const kOrder[] = {SHP_CATEGORY_NEURAL, SHP_CATEGORY_EFFECTS, SHP_CATEGORY_UPSCALING, SHP_CATEGORY_FRAMEGEN,
                                       SHP_CATEGORY_BACKGROUNDS, SHP_CATEGORY_STORES, SHP_CATEGORY_TOOLS};
  std::vector<std::string> categories(std::begin(kOrder), std::end(kOrder));
  for (const plugins::Item &it : items)
    if (std::find(categories.begin(), categories.end(), it.entry.category) == categories.end()) categories.push_back(it.entry.category);
  std::vector<plugins::Item> toWarm;
  for (const std::string &category : categories) {
    bool titled = false;
    for (const plugins::Item &it : items) {
      if (it.entry.category != category) continue;
      if (!titled) {
        Hud::ItemPanel h;
        h.tipo = Hud::ItemPanel::Seccion, h.rotulo = pluginCategoryName(category);
        pon(h, "");
        titled = true;
      }
      const plugins::Entry &en = it.entry;
      const std::string name = idioma::tr(en.name.c_str()), help = idioma::tr(en.description.c_str());
      const bool there = it.state != plugins::State::NotInstalled;
      /* (3.0.34) Rodolfo: «abarca mucho espacio la sección de plugins, hazla más sencilla y compacta». One small card per plugin in a grid
         (Hud::ItemPanel::Tarjeta, panel_layout.h): its name and state, one line, and buttons for what can really be done. The rest («Más») is the
         rows that were here: the full description, its updates, its settings. «No dead buttons» (Rodolfo: «si les vas a decir que no puedes, no lo
         ofrezcas»): each button is there only when SpatialHub can do it */
      std::string stateName = there ? (it.state == plugins::State::InstalledSystem ? std::string(idioma::tr("Instalado")) : pluginStateName(it.state))
                                    : std::string(idioma::tr("No instalado"));
      const pluginupdates::Source src = pluginupdates::sourceOf(it);
      const pluginupdates::State us = pluginupdates::readState(en.id);
      const pluginupdates::Mode umode = pluginupdates::modeFor(chosen, en.id);
      /* (3.0) a tool in PATH (gamescope) says its version next to its state; (3.0.2) a plugin with releases too, and a newer one is its badge */
      if (there && !en.versionOf.empty())
        if (const std::string ver = plugins::programVersion(en.versionOf); !ver.empty()) stateName += " · " + ver;
      if (there && !src.repo.empty() && umode != pluginupdates::Mode::Off) {
        if (it.installed && !it.installed->manifest.version.empty()) stateName += " · " + it.installed->manifest.version;
        else if (en.versionOf.empty() && !us.installed.empty()) stateName += " · " + us.installed;   /* (3.0.34) the version read from its AppImage, Flatpak or package */
        if (pluginUpdateBadge(us)) stateName = idioma::trf("Actualización {}", {us.latest});
      }
      const std::string applies = it.unmet == "gpu:rtx40" ? idioma::tr("Necesita una tarjeta NVIDIA RTX 40 o más nueva") : idioma::tr("No aplica en este equipo");
      const bool open = g_pluginOpen.count(en.id) > 0;
      const bool working = src.installable ? (pluginactions::apartState(en.id) == pluginactions::Apart::Running || pluginUpdateApplying(us, nowSeconds))
                                           : toolJobRunning(en.id, us);
      /* (3.0.56) what the package manager already said; what it has not, asked apart (removalsWarm below), and the list filled again then */
      bool missed = false;
      const plugins::Removal rm = there && !en.fixed ? pluginupdates::removalKept(it, distro, &missed) : plugins::Removal{};
      if (missed) toWarm.push_back(it);
      const bool canRemove = rm.how == plugins::RemoveHow::Folder || rm.how == plugins::RemoveHow::PackageManager || rm.how == plugins::RemoveHow::Command;
      const bool armed = g_pluginRemoveArmed == en.id && g_pluginRemoveUntil > (long)::time(nullptr);
      Hud::ItemPanel card;
      card.tipo = Hud::ItemPanel::Tarjeta, card.rotulo = name, card.nota = help, card.ayuda = help, card.valor = open;
      std::vector<std::string> acts;
      auto button = [&](const std::string &label, int kind, const char *act) {
        card.opciones.push_back(label), card.estadosOpc.push_back(kind), acts.push_back(act);
      };
      if (there && en.fixed) {   /* (3.0) part of the core with no switch here (Weft) */
        card.valorTexto = stateName;
      } else if (there && it.applies()) {
        card.valorTexto = stateName;
        button(idioma::tr(it.enabled ? "Encendido" : "Apagado"), it.enabled ? 1 : 0, "toggle");   /* (3.0.42) a state, said as one */
      } else if (there) {
        card.valorTexto = applies + " · " + stateName;
      } else if (!it.applies()) {
        card.valorTexto = applies;
      } else if (en.install == plugins::Install::DetectOnly) {
        card.valorTexto = idioma::tr("No instalado");   /* (3.0.42) a state; how it is found stays in its description */
      } else if (!en.downloadHow.empty() && (!en.nativeOnly || isNativePackage())) {
        const pluginactions::Apart run = pluginactions::apartState(en.id);
        card.valorTexto = run == pluginactions::Apart::Failed ? std::string(idioma::tr("No se pudo")) : stateName;
        button(idioma::tr(run == pluginactions::Apart::Running ? (en.systemPackage ? "Instalando…" : "Descargando…") : (en.systemPackage ? "Instalar" : "Descargar")),
               run == pluginactions::Apart::Running ? 2 : 1, "install");
      } else {
        card.valorTexto = stateName;
      }
      /* an update the panel can do now: the way it was installed (nothing is offered for a tool that came from somewhere SpatialHub cannot update) */
      if (there && umode != pluginupdates::Mode::Off && it.applies() && !en.fixed) {
        const std::string kind = pluginupdates::toolKind(us);
        const bool ours = src.installable && pluginupdates::canUpdate(us) && !us.latest.empty();
        const bool tool = !src.installable && !src.repo.empty() && us.status == "newer" && !us.latest.empty() && !kind.empty() && kind != "decky" &&
                          !(kind == "repo" && pluginUpdateWaitsForDistro(us)) && !(kind == "aur" && pluginupdates::aurCommand(us.via.substr(8)).empty());
        if (ours || tool) button(idioma::tr(working ? "Actualizando…" : "Actualizar"), working ? 2 : 1, "update");
      }
      if (canRemove) button(idioma::tr(armed ? "¿Seguro?" : "Quitar"), 3, "remove");
      const bool copiedHere = copiedNow && g_pluginCopyKey == "home:" + en.id;
      if (!en.homepage.empty()) button(idioma::tr(copiedHere ? "Copiado" : "Página del autor"), 0, "copyhome");
      button(idioma::tr(open ? "Menos detalles" : "Detalles"), 0, "more");
      if (it.recommended()) card.valorTexto += std::string(" · ") + idioma::tr("recomendado");
      g_cardActions[en.id] = acts;
      pon(card, "plugin:card:" + en.id);
      if (!open) continue;
      /* ---- «Más»: what the rows said before, under its card */
      note(help);
      if (it.installed) {
        const auto &fields = it.installed->manifest.other;
        if (!it.applies()) note(applies + " · " + it.unmet);
        if (fields.count("desktop_target")) note("Desktop adapter · " + fields.at("desktop_target"));
        if (fields.count("depth_observer")) note("Read-only depth observer");
        if (fields.count("optional"))
          for (const auto &part : plugins::words(fields.at("optional")))
            if (part.rfind("tool:", 0) == 0 && !plugins::hasTool(part.substr(5))) note("Optional tool unavailable · " + part.substr(5));
        if (const auto author = fields.find("author"); author != fields.end() && !author->second.empty())
          note(idioma::trf("Autor: {}", {author->second}));
        if (const auto license = fields.find("license"); license != fields.end() && !license->second.empty())
          note(idioma::trf("Licencia: {}", {license->second}));
      }
      if (!there && !it.applies()) note(applies);
      if (!there && en.install != plugins::Install::DetectOnly && (en.downloadHow.empty() || (en.nativeOnly && !isNativePackage())))
        note(std::string(idioma::tr("Se instala con el paquete de tu distribución")) + (en.package.empty() ? std::string() : ": " + en.package));
      if (!there && en.downloadHow.size() && pluginactions::apartState(en.id) == pluginactions::Apart::Failed)
        note(idioma::trf("No se pudo: mira {}", {pluginactions::installLog(en.id)}));
      /* (3.0) a distribution package (gamescope): «Instalar» asks for the password through polkit; the same command, to copy */
      if (!there && en.systemPackage && !en.downloadHow.empty())
        if (const std::string cmd = en.installCommand.empty() ? plugins::packageInstallCommand(distro, en.package) : en.installCommand; !cmd.empty()) {
          note(idioma::tr("Lo instala el gestor de paquetes de tu distribución, que pide tu clave. O cópialo en una terminal:"));
          copyLine(cmd, "install:" + en.id, "plugin:copyinstall:" + en.id);
        }
      linkShown = false;
      if (there) updateRows(it);   /* (3.0.2) */
      if (there && en.id == "neural" && it.applies() && !neuralown::installedLibrary().empty()) filasModelosComplemento(pon);   /* (3.2) */
      if (!there || en.fixed) continue;
      if (rm.how == plugins::RemoveHow::Folder) {
        Hud::ItemPanel both;
        both.tipo = Hud::ItemPanel::Interruptor, both.rotulo = idioma::tr("Borrar también sus ajustes"), both.valor = g_pluginSettingsToo.count(en.id) > 0;
        pon(both, "plugin:settings:" + en.id);
      }
    }
  }
  pluginupdates::removalsWarm(std::move(toWarm), distro);
}
/* (3.0.2) «Actualizaciones» (everyone's, id «*»: Aplicar solas, Preguntar, No buscar) and a plugin's own («Como todos» first) */
static bool aplicarModoActualizacion(const std::string &id, int sub, std::string *aviso) {
  static const char *const kModes[] = {"auto", "ask", "off"};
  const bool all = id == "*";
  if (sub < 0 || sub > (all ? 2 : 3)) return false;
  const std::string mode = all ? kModes[sub] : sub == 0 ? std::string() : kModes[sub - 1];
  if (!pluginupdates::setMode(all ? "updates" : id, mode)) {
    if (aviso) *aviso = idioma::trf("no se pudo guardar: {}", {plugins::choicesPath()});
    return false;
  }
  if (aviso)
    *aviso = mode.empty()     ? idioma::tr("Sigue el ajuste de todos los complementos")
             : mode == "auto" ? idioma::tr("Las versiones nuevas se instalan solas cuando nada las usa")
             : mode == "ask"  ? idioma::tr("Las versiones nuevas se ofrecen con «Actualizar»")
                              : idioma::tr("No se buscan versiones nuevas");
  return true;
}
/* what a click on one of the rows above does («plugin:<action>:<id>», the prefix cut). Returns true when it was handled */
static bool aplicarComplemento(const std::string &what, std::string *aviso) {
  const size_t colon = what.find(':');
  if (colon == std::string::npos) return false;
  const std::string action = what.substr(0, colon), id = what.substr(colon + 1);
  if (action == "zip" && id == "local") {
    std::string error;
    if (pluginactions::runApart(".zip-import", pluginupdates::quote(rutaProgramaPrincipal()) + " plugin install --choose", &error)) return true;
    if (aviso) *aviso = idioma::trf("No se pudo: {}", {error});
    return false;
  }
  const std::vector<plugins::Installed> inst = plugins::installed();
  const std::vector<plugins::Item> items = plugins::catalogue(inst, plugins::Facts{}, plugins::choices());
  const plugins::Item *it = nullptr;
  for (const plugins::Item &x : items)
    if (x.entry.id == id) it = &x;
  const long now = (long)::time(nullptr);
  std::string err;
  if (action == "essential") {
    for (const plugins::Essential &e : plugins::essentials(!neuralown::installedLibrary().empty())) {
      if (e.id != id || e.downloadHow.empty()) continue;
      if (e.id == "depth") {   /* the same download as the network's own button («red_bajar:0») */
        if (descargaEnMarcha()) {
          if (aviso) *aviso = idioma::tr("ya se está bajando una red: espera a que acabe");
          return true;
        }
        if (!descargar(0, &err)) {
          if (aviso) *aviso = err;
          return false;
        }
        if (aviso) *aviso = idioma::tr("bajando la FP16 (50 MB): al acabar queda puesta");
        return true;
      }
      if (neuralmodels::busy()) {
        if (aviso) *aviso = idioma::tr("Ya hay un modelo en marcha: espera un momento");
        return false;
      }
      if (e.notice && !(g_essentialArmed == e.id && g_essentialArmedUntil > now)) {   /* the terms were shown: the second click accepts them */
        g_essentialArmed = e.id, g_essentialArmedUntil = now + 12;
        if (aviso) *aviso = idioma::tr("Lee las condiciones de su autor y pica otra vez en los próximos 12 segundos para aceptarlas y descargar");
        return true;
      }
      g_essentialArmed.clear(), g_modelOutcome.erase(e.id);
      std::vector<std::string> args = {"download", e.id};
      if (e.notice) args.push_back("--accept");
      if (!neuralmodels::startJob("download", e.id, args, &err)) {
        if (aviso) *aviso = idioma::trf("no se pudo: {}", {err});
        return false;
      }
      if (aviso) *aviso = idioma::tr("Descargando…");
      return true;
    }
    return false;
  }
  if (!it) return false;
  const plugins::Entry &en = it->entry;
  if (action == "toggle") {
    plugins::Choice c = plugins::choices()[id];
    c.enabled = it->enabled ? 0 : 1;
    std::string serveErr;   /* (2.8.0) a feature with its old serve.conf switch (Fondos: `fondos`) keeps it */
    if (!it->entry.serveConfKey.empty() ? !ajuste::fijarEnServeConf(it->entry.serveConfKey, c.enabled ? "si" : "no", &serveErr) : !plugins::setChoice(id, c)) {
      if (aviso) *aviso = idioma::trf("no se pudo guardar: {}", {plugins::choicesPath()});
      return false;
    }
    if (aviso) *aviso = idioma::tr("Se aplica al volver a abrir el panel");
    return true;
  }
  if (action == "install") {
    if (en.downloadHow.empty()) return false;
    if (pluginactions::apartState(id) == pluginactions::Apart::Running) {
      if (aviso) *aviso = idioma::tr("ya se está descargando");
      return true;
    }
    if (!pluginactions::runApart(id, en.downloadHow, &err)) {
      if (aviso) *aviso = idioma::trf("no se pudo: {}", {err});
      return false;
    }
    if (aviso) *aviso = idioma::trf("descargando {}: el registro queda en {}", {idioma::tr(en.name.c_str()), pluginactions::installLog(id)});
    return true;
  }
  if (action == "settings") {
    if (!g_pluginSettingsToo.erase(id)) g_pluginSettingsToo.insert(id);
    return true;
  }
  /* (3.0.2) «Actualizar» and «Volver a la anterior»: `spatialhub plugin update|rollback ID` apart, logged with the plugin's installs */
  /* (3.0.20) «Cerrar y aplicar» on a tool whose update waits for a game: the game is closed as Steam's «Stop» does (SIGTERM to its
     reaper, never by force); the waiting update goes on by itself once nothing maps the layer */
  if (action == "closeapply") {
    const pid_t reaper = toolHolderReaper(pluginupdates::readState(id));
    if (reaper <= 0) return false;
    ::kill(reaper, SIGTERM);
    if (aviso) *aviso = idioma::trf("cerrando el juego para actualizar {}", {idioma::tr(en.name.c_str())});
    return true;
  }
  if (action == "update" || action == "rollback") {
    if (pluginactions::apartState(id) == pluginactions::Apart::Running || toolJobRunning(id, pluginupdates::readState(id))) {
      if (aviso) *aviso = idioma::tr("ya está en marcha");
      return true;
    }
    if (!pluginactions::runApart(id, pluginupdates::quote(rutaProgramaPrincipal()) + " plugin " + action + " " + pluginupdates::quote(id), &err)) {
      if (aviso) *aviso = idioma::trf("no se pudo: {}", {err});
      return false;
    }
    if (aviso)
      *aviso = action == "update" ? idioma::trf("Actualizando {}…", {idioma::tr(en.name.c_str())})
                                  : idioma::trf("volviendo a la versión anterior de {}", {idioma::tr(en.name.c_str())});
    return true;
  }
  if (action == "copyhome" || action == "copycmd" || action == "copyinstall" || action == "copyaur" || action == "copyupgrade") {
    /* (3.0.8) the AUR helper's command (or the AUR page) and the package manager's update command */
    const pluginupdates::State us = pluginupdates::readState(id);
    const std::string pkg = us.via.rfind("package:", 0) == 0 ? us.via.substr(8) : std::string();
    const std::string aur = pkg.empty() ? std::string() : pluginupdates::aurCommand(pkg);
    const std::string text = action == "copyaur"       ? (pkg.empty() ? std::string() : aur.empty() ? pluginupdates::aurPage(pkg) : aur)
                             : action == "copyupgrade" ? (pkg.empty() ? std::string() : pluginupdates::packageUpgradeCommand(pluginactions::distroTag(), pkg, true))
                             : action == "copyhome"    ? en.homepage
                             : action == "copyinstall" ? (en.installCommand.empty() ? plugins::packageInstallCommand(pluginactions::distroTag(), en.package)
                                                                                    : en.installCommand)
                                                       : pluginupdates::removalOf(*it, pluginactions::distroTag()).command;
    if (text.empty()) return false;
    if (copiarAlPortapapeles(text, &err)) {
      g_pluginCopyKey = (action == "copyhome" ? "home:" : action == "copyinstall" ? "install:" : action == "copyaur" ? "aur:" : action == "copyupgrade" ? "upgrade:" : "cmd:") + id,
      g_pluginCopiedUntil = monotonicSeconds() + 2.5;
      if (aviso) *aviso = idioma::trf("copiado: {}", {text});
    } else if (aviso) {
      *aviso = idioma::trf("no se pudo copiar ({}): escríbelo a mano", {err});
    }
    return true;
  }
  if (action == "remove") {
    const plugins::Removal rm = pluginupdates::removalOf(*it, pluginactions::distroTag());
    if (rm.how != plugins::RemoveHow::Folder && rm.how != plugins::RemoveHow::PackageManager && rm.how != plugins::RemoveHow::Command) return false;
    if (g_pluginRemoveArmed != id || g_pluginRemoveUntil <= now) {   /* asks first: valid for five seconds */
      g_pluginRemoveArmed = id, g_pluginRemoveUntil = now + 5;
      if (aviso) *aviso = idioma::trf("¿Seguro? Pica otra vez en 5 segundos para quitar {}", {idioma::tr(en.name.c_str())});
      return true;
    }
    g_pluginRemoveArmed.clear(), g_pluginRemoveUntil = 0;
    if (rm.how != plugins::RemoveHow::Folder) {   /* (3.0.34) a package (pkexec asks for the password in its window), a Flatpak or its own uninstaller: `plugin remove` apart */
      if (pluginactions::apartState(id) == pluginactions::Apart::Running) {
        if (aviso) *aviso = idioma::tr("ya está en marcha");
        return true;
      }
      if (!pluginactions::runApart(id, pluginupdates::quote(rutaProgramaPrincipal()) + " plugin remove " + pluginupdates::quote(id), &err)) {
        if (aviso) *aviso = idioma::trf("no se pudo: {}", {err});
        return false;
      }
      if (aviso) *aviso = idioma::trf("Quitando {}…", {idioma::tr(en.name.c_str())});
      return true;
    }
    if (!plugins::removeUserPlugin(rm, g_pluginSettingsToo.count(id) > 0, &err)) {
      if (aviso) *aviso = idioma::trf("no se pudo quitar: {}", {err});
      return false;
    }
    g_pluginSettingsToo.erase(id);
    if (aviso) *aviso = idioma::trf("{} quitado: se aplica al volver a abrir el panel", {idioma::tr(en.name.c_str())});
    return true;
  }
  return false;
}
/* ---- (2.8.2) THE FIRST START'S PLUGIN PICKER ----------------------------------------------------------------------------------------
   Rodolfo: «una ventana en tu primera abierta del programa que te diga elige qué plugins deseas instalar». A card over the hub the first time
   the panel opens on the desktop (no plugins.conf and no `first-run` mark in ~/.config/spatialhub): «Lo esencial» (the depth network, the
   Neural Re-Detailer with its notice, the official DLSS model the user brings), then the catalogue by groups. What can be downloaded gets a
   box to tick (A, or a click); a tool that is only detected gets a link to its author's page (copied); ours say «Integrado». «Descargar lo
   elegido» starts everything the way Complementos does (the same commands, apart from the panel: closing the card or the panel does not
   stop them); «Ahora no» closes it. Everything here stays in Ajustes › Complementos. Its rows are rebuilt from what is on the machine each
   time something changes, so a download's bar and its end show by themselves. */
namespace {
struct PickerRef {
  char kind = 0;   /* 'e' an essential, 'p' a plugin, 0 nothing to do */
  std::string id;
};
struct PickerMemory {
  std::vector<PickerRef> refs;          /* by row of State::picker.rows */
  std::set<std::string> chosen;         /* "e:<id>", "p:<id>" */
  std::set<std::string> started;        /* what «Descargar lo elegido» started (or queued) */
  std::set<std::string> queued;         /* essentials waiting: the Re-Detailer for the neural plugin, or for another model's download */
  std::string armed;                    /* the essential whose notice is open, waiting for the second A that accepts it */
  std::string notice;                   /* a moment's line in place of the foot (copied, could not start) */
  double noticeUntil = 0.0;
  std::string demo;                     /* ctl hud: a state painted without starting anything */
} g_picker;
}  // namespace

std::string pickerMarkPath() { return plugins::configDir() + "/first-run"; }

bool pickerDue() {
  if (const char *f = std::getenv("SPATIALHUB_PLUGIN_PICKER"); f && *f) return f[0] != '0';
  return ::access(plugins::choicesPath().c_str(), F_OK) != 0 && ::access(pickerMarkPath().c_str(), F_OK) != 0;
}

void pickerMarkShown() {
  std::error_code ec;
  std::filesystem::create_directories(plugins::configDir(), ec);
  std::ofstream f(pickerMarkPath(), std::ios::trunc);
  f << "# SpatialHub showed its plugin picker on the first start (preferencias.cpp, pickerStart): it is not shown again.\n"
       "# Everything it offers is in Ajustes > Complementos.\nshown = "
    << (long)::time(nullptr) << "\n";
}

static std::string pickerHost(const std::string &url) {
  std::string host = url;
  if (const size_t p = host.find("://"); p != std::string::npos) host = host.substr(p + 3);
  return host.substr(0, host.find('/'));
}

/* the plugin rows' groups, in Rodolfo's order; ours that are not effects, upscaling or frame generation go in the last one */
static std::string pickerGroupOf(const std::string &category) {
  if (category == SHP_CATEGORY_NEURAL || category == SHP_CATEGORY_EFFECTS || category == SHP_CATEGORY_UPSCALING || category == SHP_CATEGORY_FRAMEGEN)
    return category;
  return "desktop";
}

void pickerFill(Hud::State &st) {
  using Row = Hud::State::PluginPicker::Row;
  using ES = plugins::EssentialState;
  Hud::State::PluginPicker &p = st.picker;
  PickerMemory &m = g_picker;
  p.rows.clear(), m.refs.clear();
  auto add = [&](Row r, PickerRef ref = {}) {
    p.rows.push_back(std::move(r));
    m.refs.push_back(std::move(ref));
  };
  auto heading = [&](const char *name) {
    Row h;
    h.kind = Row::Heading, h.name = idioma::tr(name);
    add(h);
  };
  auto noteRow = [&](const std::string &text) {
    Row n;
    n.kind = Row::Note, n.line = text;
    add(n);
  };
  const bool demo = !m.demo.empty();
  const std::vector<plugins::Installed> inst = plugins::installed();
  const std::vector<plugins::Item> items = plugins::catalogue(inst, pluginFacts(st), plugins::choices());
  const bool neuralOn = !neuralown::installedLibrary().empty();
  const plugins::Item *neural = nullptr;
  for (const plugins::Item &it : items)
    if (it.entry.id == "neural") neural = &it;
  const bool neuralCanCome = neural && neural->applies() && !neural->entry.downloadHow.empty();
  p.title = idioma::tr("Elige qué complementos instalar");
  p.intro = idioma::tr("Marca lo que quieras y pulsa «Descargar lo elegido». Nada es obligatorio.");
  /* (3.0.40) on a normal monitor: what SpatialHub does there, and the 3D left for when a 3D monitor comes */
  if (st.sin3D)
    p.intro = idioma::tr("Con tu monitor puedes usar Weft (generación de cuadros, ya incluida), efectos ReShade, renderizado neuronal (NVIDIA) y una segunda tarjeta. Nada es obligatorio. ¿Tienes un Odyssey 3D? Conéctalo y SpatialHub activará el 3D.");

  /* ---- LO ESENCIAL */
  heading("LO ESENCIAL");
  dlssimport::Result dlss;
  bool dlssDone = false, dlssExtractedNow = false;
  if (g_dlss.phase.load() == 2) {
    std::lock_guard<std::mutex> g(g_dlss.lock);
    dlss = g_dlss.result, dlssExtractedNow = g_dlss.extractedNow, dlssDone = true;
  }
  for (const plugins::Essential &e : plugins::essentials(neuralOn)) {
    EssentialLive live = essentialLive(e);
    const std::string key = "e:" + e.id;
    if (demo && m.started.count(key) && live.state != ES::Installed) {   /* ctl hud: the download as it would be going */
      live.state = ES::Downloading;
      live.percent = e.id == "depth" ? 64 : 23;
    }
    Row r;
    r.name = idioma::tr(e.name.c_str());
    const std::string size = e.downloadBytes > 0 ? neuralMegabytes(e.downloadBytes) + " MB" : std::string();
    if (e.id == "depth")
      r.line = idioma::tr(st.sin3D ? "Opcional en este monitor: profundidad para los efectos que la usan."
                                   : "Convierte en 3D cualquier imagen plana. Hace falta para el 3D de vídeos y escritorio.");
    else if (e.id == "neural-re-detailer") {
      r.line = idioma::tr("Alternativa modificada que publica su autor (bambushu). Se baja de su página tras aceptar su aviso.");
      if (neuralOn) neuralmodels::wantIndex();   /* (2.8.2) an older plugin needs the official extraction to run it */
      if (neuralOn && neuralmodels::needsOfficial(e.id) == 1 && !dlssimport::extractionThere())
        r.line = idioma::tr("Con tu versión del complemento neuronal necesita también el modelo oficial: actualízalo para usarlo solo.");
    }
    else if (e.id == "neural-official")   /* (3.0.12) the recommendation, while it is missing */
      r.name = idioma::tr("DLSS de NVIDIA (modelo oficial)"), r.line = idioma::tr("El modelo para el que está hecho el renderizado neuronal; el Re-Detailer es una alternativa modificada.");
    else r.line = idioma::tr(e.description.c_str());
    const bool downloadable = !e.downloadHow.empty() && (live.state == ES::Missing || (live.state == ES::NeedsPlugin && neuralCanCome));
    const bool failed = live.state == ES::Missing && g_modelOutcome.count(e.id) && !g_modelOutcome[e.id].empty();
    switch (live.state) {
    case ES::Installed: r.badge = idioma::tr("Instalado"), r.ok = true; break;
    case ES::Downloading:
      r.badge = live.percent >= 0 ? idioma::trf("{} %", {std::to_string(live.percent)}) : std::string(idioma::tr("Descargando…"));
      r.percent = live.percent >= 0 ? live.percent : 101;
      break;
    case ES::Missing:
    case ES::NeedsPlugin: r.badge = size; break;
    case ES::NeedsOwnFile: r.badge = idioma::tr("Lo pones tú"); break;
    }
    if (e.recommended && live.state != ES::Installed && live.state != ES::Downloading) r.badge = idioma::tr("Recomendado"), r.warn = true;   /* (3.0.12) */
    if (failed) r.badge = idioma::tr("No se pudo"), r.warn = true;
    if (live.state == ES::NeedsPlugin && !neuralCanCome) r.badge = idioma::tr("Necesita el complemento neuronal");
    if (downloadable && live.state != ES::Downloading) {
      r.mark = Row::Check, r.on = m.chosen.count(key) > 0;
      r.active = !m.started.count(key) || failed;
      r.action = idioma::tr("Descargar");
      if (e.notice && m.armed == e.id) {
        r.action = idioma::tr("Pulsa otra vez: acepto");
        r.notice.push_back(idioma::trf("Es una red modificada que publica su autor; SpatialHub no trae el modelo propio de NVIDIA. Se descarga de la página de su autor ({}) y la usas bajo sus condiciones.",
                                       {pickerHost(e.page)}));
      }
      if (live.state == ES::NeedsPlugin && r.on) r.badge = idioma::tr("Con el complemento neuronal");
    }
    if (m.queued.count(e.id) && live.state != ES::Downloading && live.state != ES::Installed) r.badge = idioma::tr("En cola"), r.percent = -1;
    add(r, {'e', e.id});
    if (e.id == "neural-official" && live.state != ES::Installed) {
      noteRow(idioma::tr("Viene con los juegos que traen el renderizado neuronal de DLSS 5. Copia tu nvngx_dlssnr.dll a tu carpeta de Descargas: al siguiente inicio SpatialHub lo extrae, te avisa y después puedes borrarlo. SpatialHub nunca lo descarga."));
      if (dlssDone && dlss.outcome == dlssimport::Outcome::WrongFile) noteRow(idioma::tr(dlssimport::describe(dlss.verdict)));
      if (dlssDone && dlss.outcome == dlssimport::Outcome::NeedsExtractor) noteRow(idioma::tr("Para extraerlo hace falta el complemento de renderizado neuronal al día (0.4.3 o posterior)"));
    }
    if (e.id == "neural-official" && dlssDone && dlssExtractedNow)
      noteRow(idioma::tr("Extrajimos el modelo de DLSS de tu carpeta de Descargas; ya puedes borrar el archivo, SpatialHub conserva la extracción."));
  }

  /* ---- the plugins, by group */
  struct Group {
    const char *key, *name;
  };
  static const Group kGroups[] = {{SHP_CATEGORY_NEURAL, "RENDERIZADO NEURONAL"},
                                  {SHP_CATEGORY_EFFECTS, "EFECTOS DE SHADER"},
                                  {SHP_CATEGORY_UPSCALING, "ESCALADO (UPSCALING)"},
                                  {SHP_CATEGORY_FRAMEGEN, "GENERACIÓN DE CUADROS"},
                                  {"desktop", "ESCRITORIO Y HERRAMIENTAS"}};
  for (const Group &g : kGroups) {
    bool titled = false;
    for (const plugins::Item &it : items) {
      const plugins::Entry &en = it.entry;
      const bool here = pickerGroupOf(en.category) == g.key || std::find(en.alsoIn.begin(), en.alsoIn.end(), std::string(g.key)) != en.alsoIn.end();
      // Third-party providers stay available in Plugins on request.
      if (!here || it.hidden || en.id == "mako" || en.id == "lsfg" || en.id == "neural-forge") continue;
      if (!titled) heading(g.name), titled = true;
      const std::string key = "p:" + en.id;
      Row r;
      r.name = idioma::tr(en.name.c_str()), r.line = idioma::tr(en.description.c_str());
      PickerRef ref{'p', en.id};
      const pluginactions::Apart run = demo && m.started.count(key) ? pluginactions::Apart::Running : pluginactions::apartState(en.id);
      std::string version;   /* (3.0) a tool in PATH (gamescope) says its version */
      if (it.state != plugins::State::NotInstalled && !en.versionOf.empty())
        if (const std::string ver = plugins::programVersion(en.versionOf); !ver.empty()) version = " · " + ver;
      if (it.state == plugins::State::Integrated) {
        r.badge = it.recommended() ? idioma::tr("Integrado · recomendado") : idioma::tr("Integrado"), r.ok = true;   /* (3.0.12) */
      } else if (it.state != plugins::State::NotInstalled) {
        r.badge = pluginStateName(it.state == plugins::State::InstalledSystem ? plugins::State::InstalledUser : it.state) + version, r.ok = true;
        /* (3.0.2) a newer version found (plugin_updates.h): the badge says it */
        if (!pluginupdates::sourceOf(it).repo.empty() && pluginupdates::modeFor(plugins::choices(), en.id) != pluginupdates::Mode::Off) {
          const pluginupdates::State us = pluginupdates::readState(en.id);
          if (pluginUpdateBadge(us))
            r.badge = idioma::trf("Actualización {}", {us.latest}), r.ok = false, r.warn = true;
        }
      } else if (!it.applies()) {
        /* (3.0.12) the neural plugin on a machine with no RTX 40 or newer: why, in one line */
        r.badge = it.unmet == "gpu:rtx40" ? idioma::tr("Necesita una tarjeta NVIDIA RTX 40 o más nueva") : idioma::tr("No aplica en este equipo");
      } else if (en.install == plugins::Install::DetectOnly) {
        r.mark = Row::Link, r.active = true;
        r.line = idioma::tr("Se detecta solo si está instalado");
        r.action = idioma::tr("Descárgalo del desarrollador");
      } else if (!en.downloadHow.empty() && (!en.nativeOnly || isNativePackage())) {
        if (run == pluginactions::Apart::Running) {
          r.badge = idioma::tr("Descargando…"), r.percent = 101;
        } else {
          r.mark = Row::Check, r.on = m.chosen.count(key) > 0, r.action = idioma::tr(en.systemPackage ? "Instalar" : "Descargar");
          /* (3.0) a distribution package (gamescope): the line says how, the password comes through polkit */
          if (en.systemPackage) r.line = idioma::tr("Con el gestor de paquetes de tu distribución; pide tu clave.");
          r.active = !m.started.count(key) || run == pluginactions::Apart::Failed;
          if (run == pluginactions::Apart::Failed) r.badge = idioma::tr("No se pudo"), r.warn = true;
          else if (run == pluginactions::Apart::Done) r.badge = idioma::tr("Hecho: se aplica al volver a abrir"), r.ok = true;
        }
      } else {
        r.badge = idioma::tr("Con el paquete de tu distribución");
      }
      if (it.recommended() && it.state != plugins::State::Integrated && r.percent < 0)
        r.badge = r.badge.empty() ? idioma::tr("Recomendado") : r.badge + " · " + idioma::tr("recomendado");
      if (!r.active) ref = {};
      add(r, ref);
    }
  }

  /* ---- the buttons and the foot. What was chosen and is no longer offered (it got installed, found or does not apply) is let go */
  std::set<std::string> offered;
  for (size_t i = 0; i < p.rows.size(); i++)
    if (p.rows[i].mark == Row::Check && p.rows[i].active && m.refs[i].kind) offered.insert(std::string(1, m.refs[i].kind) + ":" + m.refs[i].id);
  for (auto it = m.chosen.begin(); it != m.chosen.end();)
    it = offered.count(*it) || m.started.count(*it) ? std::next(it) : m.chosen.erase(it);
  size_t pending = 0;
  for (const std::string &k : m.chosen)
    if (!m.started.count(k)) pending++;
  bool running = false;
  for (const Row &r : p.rows) running = running || r.percent >= 0;
  p.main = pending ? idioma::trf("Descargar lo elegido ({})", {std::to_string(pending)}) : std::string(idioma::tr("Listo"));
  p.skip = m.started.empty() ? idioma::tr("Ahora no") : idioma::tr("Cerrar");
  if (running && !pending) p.main.clear();
  p.foot = !m.notice.empty() && monotonicSeconds() < m.noticeUntil ? m.notice
           : running || !m.queued.empty() ? idioma::tr("Puedes cerrar esto: las descargas siguen y se ven en Ajustes › Complementos.")
                                          : idioma::tr("Todo esto queda en Ajustes › Complementos, para cuando quieras.");
}

void pickerStart(Hud::State &st) {
  g_picker = PickerMemory{};
  startDlssWatch();
  /* the depth network comes ticked for a new user (the 3D of videos and the desktop needs it); nothing else does */
  for (const plugins::Essential &e : plugins::essentials(!neuralown::installedLibrary().empty()))
    if (e.id == "depth" && e.state == plugins::EssentialState::Missing && !descargaEnMarcha() && !st.sin3D) g_picker.chosen.insert("e:depth");   /* (3.0.40) on a 3D monitor */
  st.picker.on = true;
  pickerFill(st);
}

/* starts one essential; false (with `why`) when it cannot now */
static bool pickerStartEssential(const plugins::Essential &e, std::string *why) {
  std::string err;
  if (e.id == "depth") {
    if (!descargaEnMarcha() && !descargar(0, &err)) {
      if (why) *why = err;
      return false;
    }
    return true;
  }
  if (neuralown::installedLibrary().empty() || neuralmodels::busy()) {   /* after the plugin, or after the model being downloaded */
    g_picker.queued.insert(e.id);
    return true;
  }
  std::vector<std::string> args = {"download", e.id};
  if (e.notice) args.push_back("--accept");   /* its notice was accepted in the card */
  g_modelOutcome.erase(e.id);
  if (!neuralmodels::startJob("download", e.id, args, &err)) {
    if (why) *why = err;
    return false;
  }
  g_picker.queued.erase(e.id);
  std::printf("[plugins] picker: downloading the model %s\n", e.id.c_str());
  std::fflush(stdout);
  return true;
}

bool pickerAnswer(Hud::State &st, int hit, int row, std::string *notice) {
  PickerMemory &m = g_picker;
  auto say = [&](const std::string &s) {
    m.notice = s, m.noticeUntil = monotonicSeconds() + 4.0;
    if (notice) *notice = s;
  };
  if (!st.picker.on) return false;
  const bool neuralOn = !neuralown::installedLibrary().empty();
  if (hit == (int)Hud::HitPickerSkip || (hit == (int)Hud::HitPickerMain && st.picker.main == idioma::tr("Listo"))) {
    std::printf("[plugins] picker: %s (everything stays in Ajustes > Complementos)\n", m.started.empty() ? "skipped" : "closed");
    std::fflush(stdout);
    st.picker.on = false;
    return true;
  }
  if (hit == (int)Hud::HitPickerMain) {
    std::vector<std::string> order(m.chosen.begin(), m.chosen.end());
    /* the plugins first: a model that needs the neural plugin waits for it */
    std::stable_sort(order.begin(), order.end(), [](const std::string &a, const std::string &b) { return a[0] == 'p' && b[0] != 'p'; });
    for (const std::string &k : order) {
      if (m.started.count(k)) continue;
      const std::string id = k.substr(2);
      std::string err;
      bool ok = true;
      if (k[0] == 'p') {
        for (const plugins::Entry &en : plugins::builtinEntries())
          if (en.id == id && !en.downloadHow.empty()) {
            if (!m.demo.empty()) break;
            ok = pluginactions::apartState(id) == pluginactions::Apart::Running || pluginactions::runApart(id, en.downloadHow, &err);
            std::printf("[plugins] picker: downloading %s: %s\n", id.c_str(), ok ? "started" : err.c_str());
          }
      } else if (m.demo.empty()) {
        for (const plugins::Essential &e : plugins::essentials(neuralOn))
          if (e.id == id) ok = pickerStartEssential(e, &err);
      }
      if (ok) m.started.insert(k);
      else say(idioma::trf("No se pudo empezar: {}", {err}));
    }
    std::fflush(stdout);
    pickerFill(st);
    return false;
  }
  if (hit != (int)Hud::HitPickerRow || row < 0 || (size_t)row >= m.refs.size() || (size_t)row >= st.picker.rows.size()) return false;
  const PickerRef ref = m.refs[(size_t)row];
  const Hud::State::PluginPicker::Row &r = st.picker.rows[(size_t)row];
  if (!r.active || ref.kind == 0) return false;
  if (r.mark == Hud::State::PluginPicker::Row::Link) {   /* a tool we never download: its author's page, copied */
    for (const plugins::Entry &en : plugins::builtinEntries())
      if (en.id == ref.id) {
        std::string err;
        if (copiarAlPortapapeles(en.homepage, &err)) say(idioma::trf("Enlace copiado: {}", {en.homepage}));
        else say(idioma::trf("Su página: {}", {en.homepage}));
      }
    pickerFill(st);
    return false;
  }
  const std::string key = std::string(1, ref.kind) + ":" + ref.id;
  if (m.chosen.count(key)) {
    m.chosen.erase(key), m.started.erase(key);
    if (key == "p:neural")   /* a model that needs the plugin goes with it */
      for (const plugins::Essential &e : plugins::essentials(neuralOn))
        if (e.state == plugins::EssentialState::NeedsPlugin) m.chosen.erase("e:" + e.id);
  } else {
    bool notice = false, needsPlugin = false;
    for (const plugins::Essential &e : plugins::essentials(neuralOn))
      if (ref.kind == 'e' && e.id == ref.id) notice = e.notice, needsPlugin = e.state == plugins::EssentialState::NeedsPlugin;
    if (notice && m.armed != ref.id) {   /* a third party's notice: the first A shows it, the second accepts it */
      m.armed = ref.id;
      pickerFill(st);
      return false;
    }
    if (notice) m.armed.clear();
    if (needsPlugin) m.chosen.insert("p:neural"), m.started.erase("p:neural");   /* the model comes with the plugin it needs */
    m.started.erase(key);
    m.chosen.insert(key);
  }
  pickerFill(st);
  return false;
}

bool pickerTick(Hud::State &st) {
  if (!st.picker.on && g_picker.queued.empty()) return false;
  /* a model that waited for the neural plugin or for another download */
  if (!g_picker.queued.empty() && !neuralown::installedLibrary().empty() && !neuralmodels::busy()) {
    const std::string id = *g_picker.queued.begin();
    for (const plugins::Essential &e : plugins::essentials(true))
      if (e.id == id) {
        std::string err;
        if (!pickerStartEssential(e, &err)) g_picker.queued.erase(id), g_modelOutcome[id] = err;
      }
  }
  if (!st.picker.on) return false;
  const std::vector<Hud::State::PluginPicker::Row> before = st.picker.rows;
  const std::string foot = st.picker.foot, main = st.picker.main;
  pickerFill(st);
  bool same = before.size() == st.picker.rows.size() && foot == st.picker.foot && main == st.picker.main;
  bool running = false;
  for (size_t i = 0; same && i < before.size(); i++) {
    const auto &a = before[i], &b = st.picker.rows[i];
    same = a.badge == b.badge && a.percent == b.percent && a.on == b.on && a.active == b.active && a.line == b.line && a.kind == b.kind;
  }
  for (const auto &r : st.picker.rows) running = running || r.percent > 100;
  return !same || running;   /* a bar without a known size moves on its own */
}

void pickerDemo(Hud::State &st, const std::string &phase) {
  g_picker = PickerMemory{};
  g_picker.demo = phase;
  st.picker.on = true;
  if (phase == "choose") g_picker.chosen = {"e:depth"};
  if (phase == "chosen" || phase == "notice") g_picker.chosen = {"e:depth", "p:mako", "p:neural"};
  if (phase == "notice") g_picker.armed = "neural-re-detailer";
  if (phase == "working") g_picker.chosen = g_picker.started = {"e:depth", "p:mako", "e:neural-re-detailer", "p:neural"};
  pickerFill(st);
}

/* (3.0.44) SPATIALHUB_FILL_TRACE=1: how long each part of Ajustes takes to fill, on stderr */
static void fillTrace(const char *what) {
  static const bool on = std::getenv("SPATIALHUB_FILL_TRACE") != nullptr;
  if (!on) return;
  static auto last = std::chrono::steady_clock::now();
  const auto now = std::chrono::steady_clock::now();
  std::fprintf(stderr, "[fill] %-22s %7.1f ms\n", what, std::chrono::duration<double, std::milli>(now - last).count());
  last = now;
}
static void threeDRows(Hud::State &st, const Valores &v, const std::vector<Juego> &juegos, std::vector<std::string> &ids);
static bool desktopCategoryPage(const Hud::State &st) {
  return st.marco && st.onDesktop && !st.controllerLayout && !st.dashboardChild && !st.desdePastilla && !st.reportPage;
}
static void settingsRowsAll(Hud::State &st, const Valores &v, const std::vector<Juego> &juegos, std::vector<std::string> &ids) {
  const Actualizacion act = estadoActualizacion();   /* what llenarFilas read: a file, read again */
  auto pon = [&](Hud::ItemPanel it, const std::string &id) {
    st.items.push_back(std::move(it));
    ids.push_back(id);
  };
  /* Ajustes (formerly Programa, v0.95): at the top the performance (the 3D viewer, the network and the cards), then the
     version, the update, others and the uninstaller */
  /* (3.0.44) only the rows of what is in sight: the home of tiles needs none of these (Rodolfo: «settings tab now delays to open»;
     with Complementos built, a fill took 260–340 ms, and Ajustes fills again every second). (3.0.56) Its list carries every section */
  const bool homeOnly = g_settingsSection.empty() && g_onlySection < 0;
  /* (3.1) the old 3D page heads «Pantalla y 3D» (Rodolfo: «integra 3D a la de Pantalla y 3D, pon la última al fondo»): its rows first,
     with «Vista de depuración» at their top, and the section's own after them. One 3D place: its tab («3D») is this section pinned */
  const auto needs = [&](int section) {
    return !st.dashboardChild || section == (g_onlySection >= 0 ? g_onlySection : settingssections::byKey(g_settingsSection));
  };
  // A standalone Program page needs the plugin notification count, but
  // probing installed tools for their version belongs to the Plugins page.
  const bool programOnly = g_onlySection == settingssections::Program ||
      (g_onlySection < 0 && desktopCategoryPage(st) && settingssections::byKey(g_settingsSection) == settingssections::Program);
  const bool showPlugins = !homeOnly && !programOnly && needs(settingssections::Plugins);
  if (!homeOnly && !st.sin3D && needs(settingssections::Display)) {
    markSection(st, settingssections::Display);
    Hud::ItemPanel dbg;
    dbg.tipo = Hud::ItemPanel::Boton, dbg.rotulo = idioma::tr("Vista de depuración"), dbg.valorTexto = idioma::tr("Abrir"), dbg.valor = true;
    dbg.nota = idioma::tr("El mapa de profundidad en vivo, junto a las redes; en el escritorio, su vista de profundidad.");
    pon(dbg, "debug_view");
    threeDRows(st, v, juegos, ids);
  }
  if (!homeOnly && (needs(settingssections::Display) || needs(settingssections::Offload) || needs(settingssections::Plugins)))
    filasRendimiento(st, v, ids);
  fillTrace("cards (nvidia-smi)");
  /* (v1.18) Rodolfo: «quita del modo 2d los ajustes 3d». On a screen without 3D those only valid for the 3D do not come
     out: DLSS's depth and the HUD on the plane, VRR during the 3D, the drag limit, the layer's limit and the head
     tracking (nor, in filasRendimiento, the 3D viewer's part). The FPS box and the viewer's priority stay, as they are
     valid for ShaderHub too */
  const bool con3D = !st.sin3D;
  /* (v1.13) GAMES WITH DLSS: the game's depth, its HUD on the plane and the FPS box («que en los
     settings se puedan desactivar», Rodolfo) */
  {
    markSection(st, settingssections::Display);
    Hud::ItemPanel sd;
    sd.tipo = Hud::ItemPanel::Seccion, sd.rotulo = idioma::tr("EN LOS JUEGOS");
    pon(sd, "");
    Hud::ItemPanel pd;
    pd.tipo = Hud::ItemPanel::Opciones, pd.rotulo = idioma::tr("Modo de profundidad");
    pd.opciones = {idioma::tr("Nativa"), "DLSS", idioma::tr("Neural")};
    pd.elegido = v.depthSource;
    pd.ayuda = idioma::tr("Con ODYSSEYVK=1 en las opciones de lanzamiento del juego, el 3D toma la profundidad exacta del propio juego (su búfer de profundidad) en vez de calcularla con la red. No hace falta DLSS ni una tarjeta NVIDIA. Se aplica al momento.");
    if (con3D) {
      pon(pd, "fuente_profundidad");
      Hud::ItemPanel input;
      input.tipo = Hud::ItemPanel::Interruptor;
      input.rotulo = idioma::tr("Malla 3D de alto rendimiento");
      input.ayuda = idioma::tr("Reduce la resolución interna de la malla 3D a 392 × 392 para mejorar el rendimiento. La diferencia visual puede pasar desapercibida, aunque los bordes finos pueden perder algo de detalle. Se aplica al volver a abrir el visor en juegos compatibles.");
      input.valor = v.reducedGameInput;
      pon(input, "game_depth_input");
    }
    Hud::ItemPanel hp;
    hp.tipo = Hud::ItemPanel::Interruptor, hp.rotulo = idioma::tr("HUD del juego en el plano de la pantalla");
    hp.valor = v.hudPlano;
    hp.ayuda = idioma::tr("El minimapa, la munición, los textos y los menús del juego se quedan quietos en la pantalla, sin relieve.");
    if (con3D) {
      pon(hp, "hud_plano");
      Hud::ItemPanel filter;
      filter.tipo = Hud::ItemPanel::Interruptor;
      filter.rotulo = idioma::tr("Excluir textos e indicadores pequeños");
      filter.ayuda = idioma::tr("Deja los caracteres y los marcadores pequeños a la profundidad de la escena. Se distinguen por el tamaño y la forma de su máscara.");
      filter.valor = v.hudExcludeSmall;
      pon(filter, "hud_exclude_small");
    }
    Hud::ItemPanel fj;
    fj.tipo = Hud::ItemPanel::Interruptor, fj.rotulo = idioma::tr("Cuadro de FPS junto a la pastilla");
    fj.valor = v.fpsJuego;
    fj.ayuda = idioma::tr("Los FPS del juego y, con la profundidad nativa, los de su capa, mientras haya 3D sobre el juego.");
    pon(fj, "fps_juego");
    /* (v1.48) Rodolfo: «y que se pueda activar y quitar la pildora morada desde el menu 3d, osea, la pildora por completo». (3.1) Here, with
       the depth mode, since the 3D page's rows joined this section: one «En los juegos» heading */
    Hud::ItemPanel op;
    op.tipo = Hud::ItemPanel::Interruptor, op.rotulo = idioma::tr("Píldora OEM (modo SAMSUNG)");
    op.ayuda = idioma::tr("La píldora morada junto a Neural | Rendimiento, sobre un juego con ODYSSEYVK=1: pone el modo OEM, que hace lo que el programa de Samsung con los juegos. La primera vez avisa de que puede disparar un antitrampas.");
    op.valor = v.oemPill;
    if (con3D) pon(op, "pildora_oem");
  }
  /* SMOOTHNESS (experimental branch): what came out of Experimental. VRR is only chosen with the network: in Rendimiento
     the 3D leaves the desktop's */
  {
    const bool sinRedPuesto = v.expSinRed == "si" || v.expSinRed == "suelo" || v.expSinRed == "imagen";
    markSection(st, settingssections::Smoothness);
    Hud::ItemPanel fl;
    fl.tipo = Hud::ItemPanel::Seccion, fl.rotulo = idioma::tr("FLUIDEZ");
    pon(fl, "");
    if (!sinRedPuesto && con3D) {
      Hud::ItemPanel vr;
      vr.tipo = Hud::ItemPanel::Interruptor, vr.rotulo = idioma::tr("Frecuencia variable (VRR) durante el 3D");
      vr.valor = v.vrrEn3d;
      vr.ayuda = idioma::tr("De fábrica se apaga: con ella, los juegos por debajo del refresco daban tirones") + std::string(". ") +
                 idioma::tr("Con ella la pantalla sigue el ritmo del juego. En Cyberpunk, por debajo de 100 cuadros daba tirones (25 % de los cuadros tarde); sin ella, 165 Hz fijos.");
      pon(vr, "vrr_en_3d");
    }
    markSection(st, settingssections::Smoothness, true);   /* (3.0.30) the rest of FLUIDEZ, in its «Avanzado» */
    Hud::ItemPanel t;
    t.tipo = Hud::ItemPanel::Interruptor, t.rotulo = idioma::tr("Tope de arrastre");
    t.ayuda = idioma::tr("Donde la imagen se mueve, ningún punto se queda más de 1/16 de la escala por detrás del mapa nuevo: lo que se mueve no deja estela");
    t.valor = v.expTope;
    if (con3D) pon(t, "exp_tope_arrastre");
    /* the viewer's priority on the card (it came out of Experimental in 1.12): with a game filling the card, the 3D frame
       does not wait its turn */
    auto priorityRow = [&](const std::string &label, const std::string &chosen, const char *key) {   /* (v1.68) one over a video, one over a game */
      Hud::ItemPanel pr;
      pr.tipo = Hud::ItemPanel::Opciones, pr.rotulo = label;
      pr.opciones = {idioma::tr("Normal"), idioma::tr("Alta"), idioma::tr("Tiempo real")};
      pr.elegido = chosen == priority::kHigh ? 1 : chosen == priority::kRealTime ? 2 : 0;
      pr.ayuda = idioma::tr("Con la tarjeta llena, el cuadro 3D pasa por delante y no espera su turno; lo que haya debajo pierde un poco.") +
                 std::string(" ") + idioma::tr("La primera vez, vuelve a instalar (spatialhub update): el permiso se da con la clave.");
      pon(pr, key);
    };
    /* (3.0.40) on a 2D screen there is no «visor» to speak of: ShaderHub */
    priorityRow(idioma::tr(con3D ? "Prioridad del visor en los vídeos" : "Prioridad de ShaderHub en los vídeos"), v.priorityVideo, "prioridad_video");
    priorityRow(idioma::tr(con3D ? "Prioridad del visor en los juegos" : "Prioridad de ShaderHub en los juegos"), v.priorityGame, "prioridad_juego");
    /* (2.7.15) NVIDIA's driver grants neither high nor real time without CAP_SYS_NICE, which odysseyvk-priority carries
       (src/linux/priority.cpp). The native packages installed it without it until 2.7.15, so every viewer fell back to
       normal and said so only in its log: one line here says it, and how to give it */
    if (v.priorityVideo != priority::kNormal || v.priorityGame != priority::kNormal) {
      char exe[4096] = "";
      const ssize_t n = ::readlink("/proc/self/exe", exe, sizeof exe - 1);
      std::string helper = n > 0 ? std::string(exe, (size_t)n) : std::string();
      const size_t bar = helper.rfind("/bin/");
      helper = bar == std::string::npos ? std::string() : helper.substr(0, bar) + "/lib/odysseyvk/odysseyvk-priority";
      if (!helper.empty() && ::access(helper.c_str(), X_OK) == 0 && ::getxattr(helper.c_str(), "security.capability", nullptr, 0) <= 0) {
        Hud::ItemPanel n2;
        n2.tipo = Hud::ItemPanel::Nota;
        n2.rotulo = idioma::tr("Sin permiso para esa prioridad: el visor va con la normal. Lo da instalar SpatialHub otra vez (el paquete de tu distribución o spatialhub update), que pide la clave.");
        pon(n2, "");
      }
    }
    /* (v1.14) the DLSS layer's FPS limit (Rodolfo: «en ajustes en fluidez añade una casilla de Layer FPS cap,
       y limitala como te digan»): 0 = no limit, and from 10 to 240 in fives */
    Hud::ItemPanel tc;
    tc.tipo = Hud::ItemPanel::Deslizador, tc.rotulo = idioma::tr("Tope de FPS de la capa");
    tc.ayuda = idioma::tr("Cuántas veces por segundo copia la capa del juego la profundidad y el HUD dentro del juego · 0 = sin tope. El visor hace 6 mapas por segundo de fábrica: con un tope, el juego gasta menos en copias que no se usan. Se aplica al momento.");
    tc.frac = (float)v.capaTope / 240.0f;
    tc.valorTexto = v.capaTope > 0 ? std::to_string(v.capaTope) + " fps" : std::string(idioma::tr("sin tope"));
    tc.textoFraccion = textoTopeCapa;
    if (con3D) pon(tc, "capa_fps_tope");
    /* (3.1.4) Weft over a game: fewer generated frames while the picture moves fast (src/game_motion.h, Guard) */
    Hud::ItemPanel wg;
    wg.tipo = Hud::ItemPanel::Interruptor, wg.rotulo = idioma::tr("Menos cuadros generados en giros rápidos");
    wg.ayuda = std::string(idioma::tr("Adaptativo")) + " · " + idioma::tr("Weft sobre un juego: si la imagen se mueve mucho entre dos cuadros reales (un giro rápido de la cámara), genera menos cuadros en medio y vuelve a los tuyos al calmarse. Con pocos cuadros reales, un giro rápido es donde más se notan los fallos.");
    wg.valor = v.weftMotionGuard;
    pon(wg, "weft_motion_guard");
    /* (3.0.30) and the frame generation's defaults; (3.0.56) with what the FG tab had besides: the videos' FPS monitor and the game's MAKO
       profile */
    markSection(st, settingssections::Smoothness);
    if (!homeOnly && needs(settingssections::Smoothness)) filasFgPorDefecto(st, ids), filasFgVideosYJuego(st, ids);
    if (!homeOnly && !g_juegoDelPanel.empty()) {   /* (3.1) the game under the panel: its own generation is on its page, not again here */
      std::string name = g_juegoDelPanel;
      for (const Juego &j : juegos)
        if (j.id == g_juegoDelPanel) name = j.nombre;
      Hud::ItemPanel gj;
      gj.tipo = Hud::ItemPanel::Boton, gj.rotulo = idioma::trf("La generación de cuadros de {}", {name});
      if (gameGeneratorAvailable()) gj.nota = idioma::tr("La suya propia, y su perfil de MAKO, están en su página");
      gj.valorTexto = idioma::tr("Abrir"), gj.valor = true;
      pon(gj, "ajustes:juego");
    }
    if (!homeOnly && needs(settingssections::Smoothness) && (mako::generadorInstalado() || gameGeneratorAvailable())) {
      markSection(st, settingssections::Smoothness, true);
      filasFgEstado(st, ids);
    }
  }
  /* (2.6.20) OFFLOAD. Rodolfo: «que haya un offload section en ajustes, y esa tenga opciones para el offload de crt beam y
     este [Weft], y que en ambos casos unicamente se corran en la tarjeta opuesta a la que hace el render actual, asi se puede
     tener el juego corriendo a full frame sin cortarlo a la mitad», and «añade un boton de rendering card para el offload».
     What each row moves and what it costs is in offload.h. It goes right under FLUIDEZ, whose rows say who goes first on
     the game's card: these say what leaves it. Only with a second dedicated card (or with something left on from when
     there was one, to turn it off): without one there is nothing to choose */
  if (needs(settingssections::Offload)) {
    markSection(st, settingssections::Offload);
    const OffloadView o = offloadView(conectorDePantalla(st.pantalla), keyOfScreen(st.pantalla));
    const bool left = o.choice.any(offload::kOther);
    const bool diagnosticsOpen = !homeOnly && seccionesAbiertas().count("offload-diagnostics");
    std::vector<Hud::ItemPanel> diagnostics;
    if (diagnosticsOpen) offloadCardFigures(diagnostics);
    if (o.second || left) {
      auto megas = [](double bytes) { return conDecimal(bytes / 1e6, 1); };
      auto ms = [](double v) { return conDecimal(v, 1); };
      const offload::Card *display = offload::byPci(o.cards, o.displayPci);
      const int w = o.width > 0 ? o.width : 3840, h = o.height > 0 ? o.height : 2160;
      const auto *drawing = offload::byPci(o.cards, o.drawingPci);
      const auto traffic = offload::trafficOf(o.layout, o.plan.decision, o.load);
      if (o.second) {
        Hud::ItemPanel route;
        route.tipo = Hud::ItemPanel::Info, route.rotulo = idioma::tr("Ruta del próximo inicio");
        route.nota = idioma::tr("Elige dónde se ejecuta cada tarea. Los perfiles de cada juego tienen prioridad.");
        if (st.dashboardChild) route.nota = offloadRouteLabel(o);
        pon(route, "");
      }
      if (o.plan.decision.roundTrip && traffic.any()) {
        Hud::ItemPanel warning;
        warning.tipo = Hud::ItemPanel::Nota, warning.rotulo = idioma::tr("ida y vuelta, más caro");
        pon(warning, "");
      }
      /* MEASURED on 5 Dec in the separate KWin bench: with the desktop already drawn on the card with the x4 link, a
         3840x2160 frame took 18 to 20 ms to cross it, not the 5 ms of the link's own arithmetic. Said where a link is narrow */
      if (o.second && display && (offload::narrow(*display) || offload::narrow(o.plan.card) || (drawing && offload::narrow(*drawing)))) {
        const auto &slow = offload::narrow(*display) ? *display : drawing && offload::narrow(*drawing) ? *drawing : o.plan.card;
        Hud::ItemPanel busy;
        busy.tipo = Hud::ItemPanel::Nota;
        busy.rotulo = idioma::trf("No recomendado: la {} va por un enlace estrecho ({})", {slow.name, offload::linkText(slow)});
        busy.ayuda = idioma::tr("Tiempos con el enlace libre. Con el escritorio usándolo ya, un cuadro de 3840x2160 tardó de 18 a 20 ms en cruzar un enlace x4 (medido).");
        pon(busy, "");
      }
      if (o.second && display) {
        /* the card the games are drawn on: everybody's `tarjeta_render` (a game's own, in its Integraciones page) */
        Hud::ItemPanel tr;
        tr.tipo = Hud::ItemPanel::Opciones, tr.rotulo = idioma::tr("Tarjeta de render predeterminada"), tr.elegido = 0;
        for (size_t k = 0; k < o.render.size(); k++) {
          const offload::Card &c = o.render[k];
          if (c.pci == o.drawingPci) tr.elegido = (int)k;
          tr.opciones.push_back(offload::cardLabel(o.cards, c));
          tr.ayudas.push_back(k == 0 ? std::string(idioma::tr("Los juegos se dibujan en la tarjeta que los muestra, sin copias entre tarjetas. Lo que elijas debajo decide qué se lleva a la otra."))
                                     : idioma::trf("Los juegos se dibujan en la {} y el visor entero (la trama, ShaderBeam y Weft) corre en la {}, la del monitor: cada cuadro del juego cruza una vez hasta ella y nada vuelve. Es el reparto con menos cruces. Vale desde que se vuelve a abrir cada juego, y al elegir otra vez la del monitor se deshace. Algunos juegos fallan si no los dibuja la tarjeta que los muestra: a ese se le deja la del monitor en su página de Integraciones.",
                                                   {c.name, display->name}));
        }
        tr.nota = idioma::tr("Se aplica al volver a abrir el juego");
        if (diagnosticsOpen && drawing && drawing->pci != display->pci) {
          /* (3.0) MEASURED (the plugin's tests/offload_bench, 6 Dec 2026): two NVIDIA cards share no memory, not even a dma-buf
             of one imported into the other, so the frame goes through the computer's memory. With both cards at x8, for comparison */
          offload::Card d8 = *drawing, s8 = *display;
          d8.width = s8.width = 8;
          Hud::ItemPanel cost;
          cost.tipo = Hud::ItemPanel::Info, cost.rotulo = tr.rotulo;
          cost.nota = idioma::trf("Cada cuadro del juego cruza una vez por la memoria del equipo (dos NVIDIA no comparten imágenes): {} MB, unos {} ms ({} y {}); con x8, unos {} ms. Vale al volver a abrir el juego.",
                                {megas(offload::pictureBytes(w, h)), ms(offload::pictureCrossingMs(w, h, *drawing, *display)), offload::linkText(*drawing),
                                 offload::linkText(*display), ms(offload::pictureCrossingMs(w, h, d8, s8))});
          diagnostics.push_back(std::move(cost));
        }
        pon(tr, "offload_render");
        Hud::ItemPanel perGame;
        perGame.tipo = Hud::ItemPanel::Nota;
        perGame.rotulo = idioma::tr("Puedes elegir otra tarjeta para cada juego en Integraciones.");
        pon(perGame, "");
      }
      /* (3.0.28) the layout, and what crosses with what is chosen now */
      if (diagnosticsOpen && o.second && display) {
        Hud::ItemPanel now;
        now.tipo = Hud::ItemPanel::Info, now.rotulo = idioma::tr("Cruzan ahora");
        now.nota = offloadTrafficText(o, traffic, o.plan.decision.roundTrip);
        now.ayuda = idioma::trf("Con lo elegido en esta pantalla, a {}x{} y {} Hz con {} cuadros reales por segundo y x{}: los cuadros enteros que cruzan cada segundo en cada sentido, y la parte del enlace PCIe de cada tarjeta que se llevan (medida con un banco de copias: el 84 % de lo que da el enlace hacia la tarjeta y el 81 % desde ella). «con x8»: las dos tarjetas en enlaces de ocho carriles.",
                                {std::to_string(o.load.w), std::to_string(o.load.h), conDecimal(o.load.hz, 0), conDecimal(o.load.fps, 0), std::to_string(o.load.mult)});
        diagnostics.push_back(std::move(now));
      }
      markSection(st, settingssections::Offload);
      if (o.second) offloadGameEffects(o, st, ids);
      const optconflict::State cs = offloadConflicts(o);
      for (const auto stage : {offload::kAnalysis, offload::kCompose, offload::kViewer, offload::kBeam}) {
        if (stage == offload::kBeam && !o.beamApplies && o.choice[stage] == offload::kAuto) continue;
        Hud::ItemPanel row, figures;
        offloadStageRow(o, stage, cs, row, diagnosticsOpen ? &figures : nullptr);
        pon(row, std::string("offload_stage_") + offload::stageWord(stage));
        for (size_t i = 0; i < row.estadosOpc.size(); ++i) {
          if (row.estadosOpc[i] != 2 || row.ayudas[i].empty()) continue;
          Hud::ItemPanel warning;
          warning.tipo = Hud::ItemPanel::Nota, warning.rotulo = row.ayudas[i];
          pon(warning, "");
        }
        if (!figures.nota.empty()) diagnostics.push_back(std::move(figures));
      }
      /* (3.0) our own neural rendering, this monitor's choice (a game's own is on its page) */
      if (o.second && !neuralown::installedLibrary().empty()) {
        const auto choice = neuraloffload::read({}, keyOfScreen(st.pantalla), o.choice.neural, o.neuralSplit);
        Hud::ItemPanel nr = neuralOffloadRow(o, choice, {}, diagnosticsOpen), figures;
        if (diagnosticsOpen) {
          auto detail = nr;
          dropDownWithFigures(detail, figures);
        }
        nr.rotulo = idioma::tr("Renderizado neuronal");
        nr.nota = nr.opciones.at(nr.elegido);
        nr.opciones = {idioma::tr("Automática"), idioma::tr("En el juego"), idioma::tr("Ida y vuelta"), idioma::tr("En el visor")};
        if (o.neuralSplit) nr.ayudas[neuraloffload::GameCard] = neuralGameCardHint();
        /* (3.0.6) everybody's round trip and what it does not carry (option_conflicts.h) */
        const std::pair<optconflict::State, optconflict::State> nconf = neuralConflicts(std::string());
        const std::string off = conflictInactive(nconf.first, nconf.second, optconflict::kRoundTrip);
        const std::string why = off.empty() && !nconf.first[optconflict::kRoundTrip] ? conflictWhy(nconf.second, optconflict::kRoundTrip) : std::string();
        if ((!off.empty() || !why.empty()) && nr.estadosOpc.size() > 2) nr.estadosOpc[2] = 2;
        if (!why.empty()) nr.ayudas[neuraloffload::RoundTrip] = why;
        pon(nr, "offload_neural");
        if (!off.empty() || !why.empty()) {
          Hud::ItemPanel n;
          n.tipo = Hud::ItemPanel::Nota, n.rotulo = off.empty() ? why : off;
          pon(n, "");
        }
        if (diagnosticsOpen && !figures.nota.empty()) {
          figures.rotulo = nr.rotulo + " · " + figures.rotulo;
          diagnostics.push_back(std::move(figures));
        }
      }
      /* Neural Forge's own offloading stays where it is: it is a launch parameter of each game, not something of the viewer */
      if (o.second && forgepresence::available() && integ::instalado("neural_forge")) {
        Hud::ItemPanel nf;
        nf.tipo = Hud::ItemPanel::Info;
        nf.rotulo = "Neural Forge";
        nf.nota = o.layout.split ? forgeRouteReason() : idioma::trf("Usa la tarjeta del juego: {}.", {o.layout.render.name});
        nf.ayuda = idioma::tr("Puedes elegir otra tarjeta para cada juego en Integraciones.");
        pon(nf, "");
      }
    }
    if (!homeOnly) {
      Hud::ItemPanel fold;
      fold.tipo = Hud::ItemPanel::Seccion, fold.plegable = true, fold.talCual = true;
      fold.rotulo = idioma::tr("Diagnóstico de Offload"), fold.valor = diagnosticsOpen;
      pon(fold, "plegar:offload-diagnostics");
      for (auto &row : diagnostics) {
        row.nested = true;
        pon(std::move(row), "");
      }
    }
  }
  fillTrace("offload");
  /* HEAD TRACKING (26 Nov, «manda anticipar la cabeza a Ajustes»): it came out of Experimental */
  {
    markSection(st, settingssections::Camera);
    /* (3.0.30) its card: what the tracker sees now, read from what it shares (headshare.h); nothing here opens a camera */
    if (con3D) {
      Hud::ItemPanel card;
      card.tipo = Hud::ItemPanel::Portada, card.icon = settingssections::Camera;
      headshare::Pose pose;
      const bool live = headshare::read(pose, 1.0);
      card.rotulo = idioma::tr(!live ? "La cámara no está abierta" : pose.seen ? "Siguiendo tu cabeza" : "Sin cara a la vista");
      const auto viewer = ajuste::leerEstado();
      const auto note = viewer.find("camara_nota");
      card.nota = note != viewer.end() && note->second != "-" && !note->second.empty() ? idioma::tr(note->second.c_str())
                  : std::string(idioma::tr(v.rastreo ? "Se abre con el 3D de un vídeo o un juego" : "Seguir la cabeza está apagado"));
      if (live) {
        card.opciones = {conDecimal(pose.cm[2], 0) + " cm", conDecimal(std::max(0.0, (headshare::detail::now() - pose.at) * 1000.0), 0) + " ms"};
        card.captions = {idioma::tr("distancia"), idioma::tr("retraso")};
        if (pose.seen) card.dot[0] = (float)std::clamp(0.5 + pose.cm[0] / 60.0, 0.0, 1.0), card.dot[1] = (float)std::clamp(0.5 - pose.cm[1] / 40.0, 0.0, 1.0);
      }
      pon(card, "");
    }
    Hud::ItemPanel sc;
    sc.tipo = Hud::ItemPanel::Seccion, sc.rotulo = idioma::tr("SEGUIMIENTO DE LA CABEZA");
    if (con3D) pon(sc, "");
    Hud::ItemPanel c;
    c.tipo = Hud::ItemPanel::Interruptor, c.rotulo = idioma::tr("Seguir la cabeza con la cámara");
    c.ayuda = idioma::tr("Desde el siguiente vídeo"), c.valor = v.rastreo;
    if (con3D) pon(c, "rastreo");
    /* (3.0.56) Rodolfo: «nunca debe usar la webcam, solo cuando no hay lente en el monitor», «y debe decirlo el panel en esa
       sección». On a monitor with a lens only its own camera follows the head (camhang::choose); when that camera hung, said here
       with what brings it back */
    if (con3D) {
      Hud::ItemPanel only;
      only.tipo = Hud::ItemPanel::Info, only.rotulo = idioma::tr("Cámara");
      only.nota = idioma::tr("Solo la del monitor 3D: la webcam sirve solo para monitores sin lente");
      pon(only, "");
      if (!camhang::hungNow() && headcal::cameraState() == "searching") {
        Hud::ItemPanel look;
        look.tipo = Hud::ItemPanel::Nota;
        look.rotulo = idioma::tr("Buscando la cámara del monitor…");
        pon(look, "");
      }
      if (camhang::hungNow()) {
        Hud::ItemPanel hung;
        hung.tipo = Hud::ItemPanel::Nota;
        hung.rotulo = idioma::tr("La cámara del monitor no responde: apágalo y enciéndelo para recuperarla. Mientras tanto la trama usa la posición de fábrica de los ojos.");
        pon(hung, "");
      }
    }
    /* (3.0.44) the posture and the calibration, here and only here (Rodolfo: «si se mueve lo de postura a esa sección, quítalo del menú
       de 3D»): centre first, then the edges (head_calibration.h). The overlay is the panel's, over the whole screen; it reads the head
       the tracker shares and never opens a camera. On a 2D screen too while a webcam follows the head for «Detalle donde miras» */
    headshare::Source headSource;
    const bool webcamFovea = !con3D && headshare::readSource(headSource) && headSource.kind != headshare::Source::Monitor;
    if (con3D || webcamFovea) {
      Hud::ItemPanel h;
      h.tipo = Hud::ItemPanel::Seccion, h.rotulo = idioma::tr("Postura y calibración"), h.talCual = true;
      pon(h, "");
      /* (3.0.56) one button (Rodolfo: «debe autocentrarse primero, no en 2 pasos»): it centres first, then the edges */
      Hud::ItemPanel ca;
      ca.tipo = Hud::ItemPanel::Boton, ca.rotulo = idioma::tr("Calibrar la cabeza");
      ca.nota = idioma::tr("Primero se centra sola mientras miras el punto del centro; luego los ocho puntos de los bordes y las esquinas, en el orden que quieras");
      ca.valorTexto = idioma::tr("Calibrar"), ca.valor = true;
      pon(ca, "head:calibrate");
      std::string key, model, camera;
      headCalibrationTarget(&key, &model, &camera);
      headcal::From from = headcal::From::None;
      const headcal::Mapping m = headcal::lookup(key, model, camera, &from);
      Hud::ItemPanel in;
      in.tipo = Hud::ItemPanel::Info, in.rotulo = idioma::tr("Calibración");
      in.nota = from == headcal::From::User ? idioma::trf("La tuya · error {} cm", {conDecimal(m.rms, 1)})
                : from == headcal::From::Default ? std::string(idioma::tr("La de fábrica de este monitor"))
                                                 : std::string(idioma::tr("Sin calibrar"));
      in.nota += " · " + std::string((camera == "webcam" ? std::string("webcam") : std::string(idioma::tr("cámara del monitor"))));
      pon(in, "");
      if (from == headcal::From::User) {
        Hud::ItemPanel f;
        f.tipo = Hud::ItemPanel::Boton, f.rotulo = idioma::tr("Volver a la calibración de fábrica");
        f.nota = idioma::tr("Borra la tuya de este monitor y esta cámara");
        f.valorTexto = idioma::tr("Volver"), f.valor = true;
        pon(f, "head:factory");
      }
    }
    markSection(st, settingssections::Camera, true);
    Hud::ItemPanel a;
    a.tipo = Hud::ItemPanel::Deslizador, a.rotulo = idioma::tr("Anticipar la cabeza en vídeos y juegos");
    a.ayuda = idioma::tr("La trama apunta a donde estarán los ojos dentro de estos milisegundos · 0 = apagado") + std::string(". ") + idioma::tr("Al mover la cabeza, la cámara y la trama llegan tarde unos milisegundos; con esto la trama se calcula para donde estarán los ojos, siguiendo su velocidad. Any2Odyssey usa 25 ms; de más, la trama se pasa al frenar.");
    a.frac = (float)v.expAnticipacion / 60.0f;
    a.valorTexto = std::to_string(v.expAnticipacion) + " ms";
    a.textoFraccion = textoAnticipacion;
    a.fracDefecto = (float)desk3d::kHeadLeadDefault / desk3d::kHeadLeadMax;   /* its arrow: to the default (16 ms, as Full 3D); slide to 0 for off */
    if (v.rastreo && con3D) pon(a, "exp_anticipacion");   /* (v1.18) without following the head there is nothing to anticipate */
  }
  Hud::ItemPanel s;
  /* PROGRAM (v1.12): the version and GitHub's in ONE row with its button (before, «Instalada», «En GitHub» and the
     button, three rows), the updates, the language and where SpatialHub is seen (before OTROS); the explanations, in the
     help on hovering */
  /* (v1.65) MONITOR: EdgeSync, the lights under the screen following the picture. The monitor does it; here it is only turned on and off, and
     the service sends it over DDC/CI (ddc.h) */
  markSection(st, settingssections::Display);
  Hud::ItemPanel sm;
  sm.tipo = Hud::ItemPanel::Seccion, sm.rotulo = idioma::tr("MONITOR");
  pon(sm, "");
  if (con3D) {
    Hud::ItemPanel es;
    es.tipo = Hud::ItemPanel::Interruptor, es.rotulo = idioma::tr("EdgeSync: las luces del monitor siguen la imagen");
    es.ayuda = idioma::tr("Las luces de debajo de la pantalla toman los colores de lo que se ve. Lo hace el propio monitor: SpatialHub se lo pide por DDC/CI y lo vuelve a comprobar al arrancar y al salir del 3D. Al apagarlo, las luces vuelven a como estaban.");
    es.valor = v.edgeSync;
    pon(es, "edgesync");
    /* (v1.66) with the screen in HDR the desktop mixes the three channels after the weave: see native_out.frag */
    /* (v1.82) only on the monitors it is for; on a 3D one it is not known of, the test that tells it (hdr_eyes.h) */
    const hdreyes::Mixes mixes = hdreyes::of(conectorDePantalla(st.pantalla), g_pantallasVistas);
    if (mixes == hdreyes::Mixes::Unknown) {
      Hud::ItemPanel q;
      q.tipo = Hud::ItemPanel::Boton, q.rotulo = idioma::tr("¿Se mezclan los ojos con el HDR?");
      q.nota = idioma::tr("Una prueba a ojo, con el HDR de la pantalla encendido y nada en 3D");
      q.ayuda = idioma::tr("Con el HDR encendido, algunos monitores 3D enseñan rojizo lo negro de un ojo donde el otro tiene luz. La prueba dice si a este le pasa y si tiene arreglo; si no, no se ofrece nada.");
      q.valorTexto = idioma::tr("Probar"), q.valor = true;
      pon(q, "hdr_test");
    }
    markSection(st, settingssections::Display, true);   /* (3.0.30) the HDR test and what follows, in «Avanzado» */
    Hud::ItemPanel hm;
    hm.tipo = Hud::ItemPanel::Interruptor, hm.rotulo = idioma::tr("HDR sin mezclar los ojos");
    hm.ayuda = idioma::tr("Con el HDR de la pantalla encendido, el escritorio mezcla los colores después de la trama: lo negro de un ojo se ve rojizo donde el otro tiene luz. Con esto el visor convierte los colores de cada ojo antes. Con el HDR apagado no cambia nada.");
    hm.valor = v.hdrNoMix;
    if (mixes == hdreyes::Mixes::Yes) pon(hm, "hdr_sin_mezcla");
  }
  /* (v1.18) Rodolfo: «also add an unsupported 3d monitor button that fallbacks everything to be Shaderhub 2d in those
     monitors», «that button in settings». `sin_3d = si` in serve.conf: the 3D screen is treated as a normal one
     (pantallas.h) and the service gives it ShaderHub's session instead of the 3D */
  /* (3.0.40) only where there is a 3D monitor (treated as a normal one or not), and named by what it does; while it is on it is the
     way back to 3D, so not folded */
  markSection(st, settingssections::Display, !pantallas::forzado2D() && con3D);
  bool any3D = false;
  for (const pantallas::Pantalla &p : g_pantallasVistas) any3D = any3D || p.clase != pantallas::Normal || p.forzada;
  Hud::ItemPanel s3;
  s3.tipo = Hud::ItemPanel::Interruptor, s3.rotulo = idioma::tr("Usar este monitor 3D como pantalla normal (2D)");
  s3.ayuda = idioma::tr("Si el 3D de tu monitor no funciona o aún no está soportado: todo pasa a ShaderHub (2D), sin lente ni trama");
  s3.valor = pantallas::forzado2D();
  /* (3.1) in the hub's frame it is the switch under the monitor's chip, with Full 3D's (one place): the row only in the floating panel */
  if ((any3D || s3.valor) && !st.marco) pon(s3, "sin_3d");
  /* a candidate of the table (supported_monitors.h): its 3D is only used if the user asks here (`probar_3d = si`). With the
     Odyssey, or with any other display, the row does not come out */
  markSection(st, settingssections::Display, true);
  if (pantallas::candidateOf(g_pantallasVistas)) {
    Hud::ItemPanel trial;
    trial.tipo = Hud::ItemPanel::Interruptor, trial.rotulo = idioma::tr("Probar el 3D de este monitor (sin confirmar)");
    trial.ayuda = idioma::tr("Tu monitor parece de la misma plataforma que el Odyssey 3D, pero nadie ha probado aún su 3D: enciende su lente y la trama parte de los números de otro monitor");
    trial.valor = supported::askedToTry();
    pon(trial, "probar_3d");
  }
  // The same switch as the one in ShaderHub's pill.
  Hud::ItemPanel sr;
  sr.tipo = Hud::ItemPanel::Interruptor, sr.rotulo = idioma::tr("Rendimiento");
  sr.ayuda = idioma::tr(shaderhub::kDepthConverter ? "Calcula la profundidad a partir de la imagen cuando la necesita un efecto o la vista previa."
                                                   : "Esta compilación no incluye el conversor de profundidad.");
  sr.valor = shaderhub::rendimiento();
  markSection(st, settingssections::Display);
  if (st.sin3D) pon(sr, "shaderhub_rendimiento");   /* (v1.86) only where ShaderHub runs: on a screen without 3D */
  markSection(st, settingssections::Program);
  /* (3.0.30) its card: the version large, whether it is up to date, and how it was installed */
  {
    Hud::ItemPanel card;
    card.tipo = Hud::ItemPanel::Portada, card.icon = settingssections::Program;
    card.rotulo = std::string(st.productName()) + " " + ODYSSEYVK_VERSION;
    if (comprobacionEnMarcha()) card.nota = idioma::tr("comprobando…");
    else if (act.pendiente) card.nota = idioma::trf("Hay la {}", {act.remota});
    else if (act.remota.empty()) card.nota = idioma::tr("sin comprobar todavía");
    else card.nota = idioma::tr("al día");
    card.opciones.push_back(idioma::tr(isNativePackage() ? "Paquete" : "Código"));
    card.captions.push_back(idioma::tr("instalado como"));
    if (act.hora > 0) {
      char when[32] = "";
      const time_t t = (time_t)act.hora;
      std::strftime(when, sizeof when, "%H:%M", std::localtime(&t));
      card.opciones.push_back(when), card.captions.push_back(idioma::tr("visto en GitHub"));
    }
    pon(card, "");
  }
  s.tipo = Hud::ItemPanel::Seccion, s.rotulo = idioma::tr("PROGRAMA");
  pon(s, "");
  for (const bool importing : {false, true}) {
    Hud::ItemPanel action;
    action.tipo = Hud::ItemPanel::Boton;
    action.rotulo = idioma::tr(importing ? "Importar configuración" : "Exportar configuración");
    action.nota = idioma::tr(importing ? "Elige una copia de confianza. Se respalda la configuración actual antes de importar." :
                                        "Ajustes, juegos, perfiles, efectos y calibración en un archivo .tar.zst.");
    action.valorTexto = idioma::tr(importing ? "Importar" : "Exportar");
    action.valor = true;
    pon(action, importing ? "archive:import" : "archive:settings");
  }
  const bool nativePackage = isNativePackage();
  std::string enGitHub;
  if (comprobacionEnMarcha()) enGitHub = idioma::tr("comprobando…");
  else if (act.remota.empty()) enGitHub = idioma::tr("sin comprobar todavía");
  else {
    char cuando[64] = {0};
    const time_t t = (time_t)act.hora;
    std::strftime(cuando, sizeof cuando, "%H:%M", std::localtime(&t));
    enGitHub = idioma::trf(act.pendiente ? "{} {} · hay una versión nueva (visto a las {})" : "{} {} · estás al día (visto a las {})", {st.productName(), act.remota, cuando});
  }
  Hud::ItemPanel b;
  b.tipo = Hud::ItemPanel::Boton;
  b.rotulo = act.pendiente ? idioma::trf("Actualizar a {} {}", {st.productName(), act.remota}) : std::string(st.productName()) + " " + ODYSSEYVK_VERSION;
  b.nota = idioma::trf("En GitHub: {}", {enGitHub});
  b.ayuda = act.pendiente ? std::string(idioma::tr("Se baja de GitHub, se compila, se instala (pide tu clave) y el servicio se reinicia; el vídeo o juego en 3D se reabre."))
                          : idioma::trf("Mira el repositorio {}", {std::string(kRepoGitHub).substr(8)});
  if (nativePackage && act.pendiente) b.ayuda = idioma::tr("Se descarga el paquete de tu distribución y se instala con su gestor de paquetes.");
  b.valorTexto = idioma::tr(comprobacionEnMarcha() ? "Comprobando…" : (act.pendiente ? "Actualizar" : "Buscar"));
  b.valor = !comprobacionEnMarcha();
  pon(b, act.pendiente ? "actualizar" : "buscar_actualizacion");
  Hud::ItemPanel a;
  a.tipo = Hud::ItemPanel::Interruptor, a.rotulo = idioma::tr("Avisar cuando haya una versión nueva");
  a.ayuda = idioma::tr("Una tarjeta en la orilla de la pantalla con el botón de actualizar; sin esto, solo el botón junto al aspa");
  a.valor = v.avisarActualizaciones;
  pon(a, "actualizaciones");
  Hud::ItemPanel au;
  au.tipo = Hud::ItemPanel::Interruptor, au.rotulo = idioma::tr("Actualizar automáticamente");
  au.ayuda = idioma::tr("En cuanto haya una versión nueva se instala sola (igual pide tu clave para instalar)");
  au.valor = v.actualizarAuto;
  if (v.avisarActualizaciones) pon(au, "actualizar_auto");
  /* (v1.86) the interface apart: it was all inside PROGRAMA, eleven rows in a row */
  markSection(st, settingssections::Interface);
  s.rotulo = idioma::tr("INTERFAZ");
  pon(s, "");
  /* the language (v1.07); (3.0.30) first in Interfaz */
  Hud::ItemPanel li;
  li.tipo = Hud::ItemPanel::Opciones, li.rotulo = idioma::tr("Idioma");
  for (int k = 0; k < idioma::kLenguas; k++) li.opciones.push_back(idioma::nombre(k));
  li.elegido = idioma::actual();
  pon(li, "idioma");
  Hud::ItemPanel layout;
  layout.tipo = Hud::ItemPanel::Boton;
  layout.rotulo = idioma::tr("Elementos en pantalla");
  layout.nota = idioma::tr("Juegos, vídeos y escritorio");
  layout.ayuda = idioma::tr("Arrastra los elementos a los bordes o esquinas y ajusta su orientación.");
  layout.valorTexto = idioma::tr("Editar");
  layout.valor = true;
  pon(layout, "hud_layout");
  Hud::ItemPanel startup;
  startup.tipo = Hud::ItemPanel::Opciones;
  startup.rotulo = idioma::tr("Arranque");
  startup.opciones = {idioma::tr("Escritorio"), idioma::tr("Consola"), idioma::tr("Recordar último modo")};
  startup.elegido = static_cast<int>(v.startupMode);
  startup.ayudas = {idioma::tr("Al iniciar sesión, deja el escritorio a la vista."),
                    idioma::tr("Al iniciar sesión, abre Consola sobre el escritorio."),
                    idioma::tr("Al iniciar sesión, recupera el último modo que elegiste.")};
  startup.ayuda = idioma::tr("Se aplica al volver a iniciar sesión si el servicio de SpatialHub arranca automáticamente.");
  pon(startup, "startup_mode");
  /* (v1.18) the interface's animations (vkui.h): whoever prefers them still turns them off here */
  Hud::ItemPanel an;
  an.tipo = Hud::ItemPanel::Interruptor, an.rotulo = idioma::tr("Animaciones de la interfaz");
  an.ayuda = idioma::tr("Transiciones suaves al pasar el ratón, cambiar de pestaña o mover un interruptor, y las carátulas que se inclinan hacia el ratón");
  an.valor = v.animaciones;
  pon(an, "animaciones");
  Hud::ItemPanel intro;
  intro.tipo = Hud::ItemPanel::Interruptor;
  intro.rotulo = idioma::tr("Mostrar portada al iniciar un juego");
  intro.ayuda = idioma::tr("La portada y el título aparecen unos segundos abajo a la izquierda, solo en la pantalla del juego. Con las animaciones activas, la portada sigue tu cabeza si el visor ya la detecta.");
  intro.valor = v.gameIntro;
  pon(intro, "game_intro");
  /* (3.0.14) the controller wheel's pulse at the first game starts (wheel_pulse.h): on while it has starts left; turning it on gives it
     its three again */
  Hud::ItemPanel wp;
  wp.tipo = Hud::ItemPanel::Interruptor, wp.rotulo = idioma::tr("Recordar el menú del mando al abrir un juego");
  markSection(st, settingssections::Interface, true);
  wp.ayuda = idioma::tr("Un pulso donde se abre el círculo del mando, las tres primeras veces que abres un juego con un mando conectado");
  wp.valor = wheelpulse::shown() < wheelpulse::kTimes;
  pon(wp, "wheel_pulse");
  /* (v1.72) the panel at rest (attract.h) */
  markSection(st, settingssections::Interface);
  /* (3.1) the wait before the covers come to the front is no longer here: it is at the bottom of Juegos (a number with its arrows) */
  /* (v1.89) Rodolfo: «que en un display ultrawide la pestaña de juegos vaya fija en una de las mitades». Only there */
  if (st.ultrawide && st.onDesktop && st.marco && !st.marcoVentana) {
    const std::string half = gamesHalf(st.monitorKey);
    Hud::ItemPanel gh;
    gh.tipo = Hud::ItemPanel::Opciones, gh.rotulo = idioma::tr("Juegos, en esta pantalla ancha");
    gh.opciones = {idioma::tr("Mitad izquierda"), idioma::tr("Mitad derecha"), idioma::tr("Pestaña")};
    gh.elegido = half == "derecha" ? 1 : half == "pestana" ? 2 : 0;
    gh.ayuda = idioma::tr("Tus juegos, siempre a la vista en una mitad, y las demás pestañas en la otra. Cada monitor recuerda la suya.");
    pon(gh, "juegos_mitad");
  }
  /* (3.1) the tab row is placed by dragging it (pinned_tabs.h); here only the way back to the factory one */
  if (st.marco && (st.splitTabBands || !pinnedTabsSaved().empty() || st.tabsSide != (int)pinnedtabs::kFactorySide)) {
    Hud::ItemPanel tf;
    tf.tipo = Hud::ItemPanel::Boton, tf.rotulo = idioma::tr("Volver a las pestañas de fábrica");
    tf.nota = idioma::tr("3D (con un monitor con lente), Juegos, Integraciones y Ajustes, en la columna derecha");
    tf.valorTexto = idioma::tr("Volver"), tf.valor = true;
    pon(tf, "ajustes:pestanas_fabrica");
  }
  /* Rodolfo: «ofrece el tint with head en shaderhub igual pero con una camara regular, la que haya en el sistema». Off: it turns a camera on */
  markSection(st, settingssections::Camera);   /* (3.0.30) a camera: with the others */
  Hud::ItemPanel cc;
  cc.tipo = Hud::ItemPanel::Interruptor, cc.rotulo = idioma::tr("Las carátulas se inclinan con tu cabeza (cámara)");
  cc.ayuda = idioma::tr("Mientras están al frente enciende la cámara que haya en el equipo y la suelta al volver; la imagen no se guarda ni sale de aquí. En el monitor 3D va con «Seguir la cabeza».");
  cc.valor = v.caratulasCamara;
  if (v.animaciones && v.caratulasReposo > 0 && st.sin3D) pon(cc, "caratulas_camara");
  /* (v1.02) whether the 3D viewer's window comes out in the panel's task bar and in Alt+Tab. (3.2.10) Rodolfo: «esa opcion
     ya no la ocultes en los menus»: the task bar and tray switches are in sight in Interfaz, not folded under Avanzado */
  markSection(st, settingssections::Interface);
  Hud::ItemPanel bt;
  bt.tipo = Hud::ItemPanel::Interruptor, bt.rotulo = idioma::trf("Mostrar {} en la barra de tareas", {st.productName()});
  bt.ayuda = idioma::tr("En el gestor de tareas del panel de abajo: el visor 3D y estos ajustes mientras están abiertos");
  bt.valor = v.enBarraTareas;
  pon(bt, "barra_tareas");
  Hud::ItemPanel sw;
  sw.tipo = Hud::ItemPanel::Interruptor, sw.rotulo = idioma::trf("Mostrar {} en la bandeja del sistema", {st.productName()});
  sw.ayuda = idioma::tr("El icono junto al reloj y las notificaciones: clic abre estos ajustes, clic central los juegos");
  sw.valor = v.enBandeja;
  pon(sw, "bandeja");
  markSection(st, settingssections::Display);   /* (3.0.30) the wallpapers, with the screen */
  if (desktopCan()) {   /* (1.98) */
    Hud::ItemPanel fo;
    fo.tipo = Hud::ItemPanel::Interruptor, fo.rotulo = idioma::tr("Fondos y salvapantallas");
    fo.ayuda = idioma::tr("Activa Fondos, con su botón junto al título de 3D y de Ajustes: un vídeo de fondo y salvapantallas. Apagado, el fondo del sistema y ninguno.");
    fo.valor = v.fondos;
    pon(fo, "fondos");
  }
  markSection(st, settingssections::Interface);
  fillTrace("monitor..interface");
  shortcutRows(st, v, ids);
  markSection(st, settingssections::Program);
  /* uninstalling goes folded, with its arrow (experimental branch): it is not one loose click away */
  Hud::ItemPanel sp;
  /* (3.0.40) a danger zone, last of Programa, with its own name */
  sp.tipo = Hud::ItemPanel::Seccion, sp.rotulo = idioma::tr("Zona de peligro"), sp.plegable = true, sp.talCual = true;
  sp.nota = idioma::tr("desinstalar");
  sp.valor = seccionesAbiertas().count("desinstalar") > 0;
  pon(sp, "plegar:desinstalar");
  if (!sp.valor) {
    markSection(st, settingssections::Plugins);
    if (showPlugins) complementosRows(st, ids);   /* (2.8.0) after everything else: no other row moves */
    return;
  }
  Hud::ItemPanel d;
  d.tipo = Hud::ItemPanel::Boton, d.rotulo = idioma::trf("Desinstalar {}", {st.productName()});
  d.nota = idioma::tr("Quita el programa, el servicio y la red de profundidad (pide tu clave); tu configuración se queda.");
  d.valorTexto = idioma::tr(g_confirmarDesinstalar > ::time(nullptr) ? "¿Seguro? Pica otra vez" : "Desinstalar");
  d.valor = true;
  d.peligro = true;
  appendMakoRemovalButtons(st, ids, mako::instalado(), !mako::leerInstalacion().enMarcha && !mako::hostPropio().empty());
  pon(d, "desinstalar");
  /* (v1.93) Rodolfo: «da un boton aparte que se llame desinstalar todo y quite cualquier complemento instalado por el hub, como mako» */
  Hud::ItemPanel all = d;
  all.rotulo = idioma::tr("Desinstalar todo");
  all.nota = idioma::tr("Además, MAKO y MAKO FG, y los efectos bajados de las fuentes (pide tu clave); tu configuración se queda.");
  all.ayuda = idioma::tr("El programa y todo lo que el hub instaló o maneja. Las opciones de lanzamiento de Steam se limpian: los efectos que pusiste o cambiaste tú no se tocan.");
  all.valorTexto = idioma::tr(g_confirmAll > ::time(nullptr) ? "¿Seguro? Pica otra vez" : "Desinstalar todo");
  pon(all, "desinstalar_todo");
  markSection(st, settingssections::Plugins);
  if (showPlugins) complementosRows(st, ids);
  return;
}

/* 3D (tab 0), the main one */
static void threeDRows(Hud::State &st, const Valores &v, const std::vector<Juego> &juegos, std::vector<std::string> &ids) {
  auto pon = [&](Hud::ItemPanel it, const std::string &id) {
    st.items.push_back(std::move(it));
    ids.push_back(id);
  };
  /* without any depth network there is no normal video to 3D: the first thing seen is how to download it; with any, */
  const bool sinRed = redPuesta(v).empty();   /* (v1.16) it goes after Pantalla */
  /* (2.0) Full 3D mode, on (its switch comes out under the 3D monitor's chip, at the top): a drawing of what it does and, beside it, its
     switch and its three settings. Rodolfo: «3d mode options must not be in a pill, just in the main menu» */
  if (st.full3dCan && st.full3dOn) {
    const desk3d::Options &o = v.full3dOptions;
    Hud::ItemPanel sf;
    sf.tipo = Hud::ItemPanel::Seccion, sf.rotulo = "Full 3D", sf.talCual = true, sf.lado = 1;
    pon(sf, "");
    Hud::ItemPanel picture;
    const auto wallChoice = wallpaperHere(st);
    picture.tipo = Hud::ItemPanel::Escena, picture.lado = 1, picture.frac = (float)o.depth / 100.0f, picture.elegido = o.head, picture.valor = true,
    picture.fondo = desk3d::backdropOf(wallChoice.on, wallChoice.mode) == desk3d::kRelief3d ? 1 : 0;
    pon(picture, "");
    Hud::ItemPanel gap;
    gap.tipo = Hud::ItemPanel::Seccion, gap.lado = 2;
    pon(gap, "");
    Hud::ItemPanel on;
    on.tipo = Hud::ItemPanel::Interruptor, on.lado = 2, on.rotulo = "Full 3D", on.valor = true;
    on.ayuda = idioma::tr("Todo el escritorio en 3D en este monitor: la ventana que usas, en la pantalla; las demás, detrás, y tu cabeza las mueve");
    pon(on, "full3d");
    if (neuralViewerInstalled()) {
      Hud::ItemPanel neural = viewerNeuralSwitch(neuralviewer::Desktop, neuralViewerChosen(efectos::kDesktop));
      neural.lado = 2;
      pon(neural, "efx:nf:nv_enabled:desktop");
    }
    Hud::ItemPanel desktopEffects;
    desktopEffects.tipo = Hud::ItemPanel::Boton, desktopEffects.lado = 2;
    desktopEffects.rotulo = idioma::tr("Escritorio");
    desktopEffects.valorTexto = idioma::tr("Efectos"), desktopEffects.valor = true;
    pon(desktopEffects, std::string("efx:abrir:") + efectos::kDesktop);
    auto percent = [](int p) { return std::to_string(p) + " %"; };
    Hud::ItemPanel dp;
    dp.tipo = Hud::ItemPanel::Deslizador, dp.lado = 2, dp.rotulo = idioma::tr("Profundidad entre ventanas");
    dp.ayuda = idioma::tr("Cuánto se separan las ventanas de atrás y el fondo de la que usas, que se queda en el plano de la pantalla · se nota al momento");
    dp.frac = (float)o.depth / (float)desk3d::kMost, dp.valorTexto = percent(o.depth), dp.textoFraccion = textoFull3d;
    dp.fracDefecto = o.depth == 100 ? -1.0f : 100.0f / (float)desk3d::kMost;
    pon(dp, "full3d_profundidad");
    Hud::ItemPanel hd;
    hd.tipo = Hud::ItemPanel::Opciones, hd.lado = 2;
    hd.rotulo = idioma::tr("Movimiento con la cabeza");
    hd.ayuda = idioma::tr(v.rastreo ? "Al mover la cabeza, las capas se deslizan y puedes asomarte entre ventanas. El ajuste se aplica al momento."
                                    : "Hace falta «Seguir la cabeza» (en Ajustes): sin ella no se sabe dónde estás");
    hd.opciones = {idioma::tr("Apagado"), idioma::tr("Ligero"), idioma::tr("Medio"), idioma::tr("Fuerte")};
    hd.elegido = desk3d::headLevel(o.head);
    /* (3.0.6) it needs the head followed (option_conflicts.h): without it, «Apagado» is what happens, the others in grey with why;
       the level kept comes back when the head is followed again */
    if (const std::string why = conflictWhy(optconflict::State().set(optconflict::kHeadTracking, v.rastreo), optconflict::kHeadMotion); !why.empty())
      hd.estadosOpc = {0, 2, 2, 2}, hd.elegido = 0, hd.nota = why;
    pon(hd, "full3d_cabeza");
    if (!hd.nota.empty()) {   /* the reason in a line of its own, in the same column */
      Hud::ItemPanel n;
      n.tipo = Hud::ItemPanel::Nota, n.lado = hd.lado, n.rotulo = hd.nota;
      pon(n, "");
    }
    if (v.rastreo) {
      Hud::ItemPanel angular;
      angular.tipo = Hud::ItemPanel::Interruptor, angular.lado = 2;
      angular.rotulo = idioma::tr("Mirada e inclinación");
      angular.valor = o.angularMotion;
      angular.ayuda = idioma::tr("Inclina o gira ligeramente la cabeza para mover las capas. La mirada calibrada también aporta movimiento.");
      pon(angular, "full3d_inclinacion");
      if (o.angularMotion && o.head > 0) {   /* (3.0.44) one home per option: the posture lives in Cámara y seguimiento */
        Hud::ItemPanel center;
        center.tipo = Hud::ItemPanel::Boton, center.lado = 2;
        center.rotulo = idioma::tr("Postura y calibración"), center.nota = idioma::tr("En Ajustes › Cámara y seguimiento");
        center.valorTexto = idioma::tr("Abrir"), center.valor = true;
        center.rowAction = true;
        pon(center, "ajustes:abrir:camera");
      }
      Hud::ItemPanel lead;
      lead.tipo = Hud::ItemPanel::Deslizador, lead.lado = 2, lead.rotulo = idioma::tr("Anticipar la cabeza");
      lead.ayuda = idioma::tr("La trama apunta a donde estarán los ojos dentro de estos milisegundos · 0 = apagado");
      lead.frac = (float)o.headLeadMs / desk3d::kHeadLeadMax;
      lead.valorTexto = textoAnticipacion(lead.frac), lead.textoFraccion = textoAnticipacion;
      lead.fracDefecto = (float)desk3d::kHeadLeadDefault / desk3d::kHeadLeadMax;
      pon(lead, "full3d_anticipacion");
    }
    Hud::ItemPanel vd;
    vd.tipo = Hud::ItemPanel::Interruptor, vd.lado = 2, vd.rotulo = idioma::tr("Profundidad en los vídeos");
    vd.valor = o.videos && !sinRed, vd.apagado = sinRed;
    vd.ayuda = idioma::tr(sinRed ? "Hace falta la red de profundidad, aquí abajo" : "Un vídeo dentro de una ventana lleva su propio relieve, con la red de profundidad");
    pon(vd, "full3d_videos");
    Hud::ItemPanel planes;
    planes.tipo = Hud::ItemPanel::Interruptor, planes.lado = 2;
    planes.rotulo = idioma::tr("Ventanas delante y detrás");
    planes.valor = o.bothSides;
    planes.ayuda = idioma::tr("Las ventanas delante y detrás de la pantalla se desplazan en sentidos opuestos cuando mueves la cabeza");
    pon(planes, "full3d_capas_ambos_lados");
  }
  if (st.full3dCan && !st.desktop3DApp.empty() && !imageviewer::matches(st.desktop3DApp)) {
    const bool excluded = excludedFrom3D(v, st.desktop3DApp);
    Hud::ItemPanel app;
    app.tipo = Hud::ItemPanel::Boton, app.lado = st.full3dOn ? 2 : 0;
    app.rotulo = st.desktop3DApp, app.valor = true;
    app.valorTexto = idioma::tr(excluded ? "Restaurar 3D habitual" : "Mantener en 2D");
    pon(app, "full3d_app:" + st.desktop3DApp);
  }
  if (sinRed) depthNetworkRows(st, ids);
  Hud::ItemPanel s;
  s.tipo = Hud::ItemPanel::Seccion, s.rotulo = idioma::tr("VÍDEO");
  pon(s, "");
  /* (v1.12, «reacomoda las opciones que quedan para ser compactas y utiles»): the notice that the kind of video is
     detected by itself no longer takes a row; the second line explanations go to the help that comes out on hovering, and
     the head tracking goes to Ajustes, next to the anticipation */
  Hud::ItemPanel r;
  r.tipo = Hud::ItemPanel::Deslizador, r.rotulo = idioma::tr("Fuerza del relieve");
  r.ayuda = idioma::tr("Para el vídeo normal y el dividido suavizado · desde el siguiente vídeo");
  r.frac = (float)((v.relieve - 0.5) / 1.5), r.valorTexto = conDecimal(v.relieve, 2), r.textoFraccion = textoRelieve;
  pon(r, "relieve");
  Hud::ItemPanel d;
  d.tipo = Hud::ItemPanel::Opciones, d.rotulo = idioma::tr("Suavizar los vídeos divididos");
  d.opciones = {idioma::tr("Siempre"), idioma::tr("Si hace falta"), idioma::tr("Nunca")};
  d.elegido = v.suavizar == 1 ? 0 : (v.suavizar == 2 ? 1 : 2);
  d.ayuda = idioma::tr("Al ponerse a pantalla completa, el visor mira qué vídeo es (normal, lado a lado o arriba y abajo) y sigue mirando por si empieza normal y luego es dividido; en la pastilla se puede cambiar a mano, y entonces deja de mirar.");
  pon(d, "dividido_suavizado");
  youtubeRows(st, ids);

  /* (v1.48) the OEM pill's switch; (3.1) under «Pantalla y 3D»'s one «En los juegos» heading (settingsRowsAll), not a second one here */

  s.rotulo = idioma::tr("PANTALLA");
  pon(s, "");
  Hud::ItemPanel f;
  f.tipo = Hud::ItemPanel::Deslizador, f.rotulo = idioma::tr("Reducir el fantasma");
  f.ayuda = idioma::tr("Cuánta imagen del otro ojo se resta · se nota al momento");
  f.frac = (float)(v.fantasma / 0.10), f.valorTexto = conDecimal(v.fantasma * 100.0, 1) + " %", f.textoFraccion = textoFantasma;
  /* (3.0.6) legacy mode wins while it is on (option_conflicts.h): the weave's two numbers in grey, the reason once under them */
  const std::string legacyWhy = weaveTuningWhy();
  f.apagado = !legacyWhy.empty();
  pon(f, "crosstalk_base");
  /* the slope of the weave's filter (experimental branch, 26 Nov), as the mixed part of the cycle */
  Hud::ItemPanel mz;
  mz.tipo = Hud::ItemPanel::Deslizador, mz.rotulo = idioma::tr("Suavizar entre las vistas");
  mz.frac = (float)((v.mezclaVistas - 0.10) / 0.90);
  mz.valorTexto = std::to_string((int)std::lround(v.mezclaVistas * 100.0)) + " %";
  mz.textoFraccion = textoMezcla;
  mz.ayuda = idioma::tr("La lente reparte los subpíxeles entre tu ojo izquierdo y el derecho. Con el 10 % (lo de Samsung) el paso de una vista a la otra es casi un escalón: si el rastreo va un poco atrasado, una franja de la pantalla salta de golpe a la imagen del otro ojo. Más mezcla hace ese paso gradual; con demasiada, algo del otro ojo se ve aun con la cabeza quieta.");
  mz.apagado = !legacyWhy.empty();
  pon(mz, "filtro");
  if (!legacyWhy.empty()) {
    Hud::ItemPanel n;
    n.tipo = Hud::ItemPanel::Nota, n.rotulo = legacyWhy;
    pon(n, "");
  }

  auto plegable = [&](const char *rotulo, const std::string &clave, bool forzada) {
    Hud::ItemPanel sp;
    sp.tipo = Hud::ItemPanel::Seccion, sp.rotulo = idioma::tr(rotulo), sp.plegable = true;
    sp.valor = forzada || seccionesAbiertas().count(clave) > 0;
    pon(sp, "plegar:" + clave);
    return sp.valor;
  };
  if (plegable("APLICACIONES QUE NO PREGUNTAN", "apps", false)) {
  if (v.recordadas.empty()) {
    Hud::ItemPanel n;
    n.tipo = Hud::ItemPanel::Nota, n.rotulo = idioma::tr("Ninguna: se pregunta siempre (o se sigue lo de arriba).");
    pon(n, "");
  }
  for (const auto &par : v.recordadas) {
    if (par.first.rfind("steam_app_", 0) == 0) continue;   /* games are kept in their tab */
    /* (v1.86) like the rest of the lists: its mode on the button (a click goes to the next one), its cross, and a field to add one. Before
       they only came from the card's checkbox, and to change the mode it had to be removed and asked about again */
    Hud::ItemPanel row;
    row.tipo = Hud::ItemPanel::Boton, row.rotulo = par.first, row.valorTexto = nombreModo(par.second), row.valor = true, row.borrable = true;
    row.ayuda = idioma::tr("Cómo entra sin preguntar: el botón cambia al modo siguiente y el aspa la quita (se vuelve a preguntar)");
    pon(row, "auto:" + par.first);
  }
  Hud::ItemPanel tx;
  tx.tipo = Hud::ItemPanel::Texto, tx.rotulo = idioma::tr("Añadir una aplicación"), tx.nota = "mpv";
  tx.ayuda = idioma::tr("Su nombre de ventana (mpv, firefox, org.kde.haruna…). Escríbelo y pulsa Intro: entra como vídeo normal, y su botón cambia el modo.");
  if (g_edit.id == "integ:app") tx.valorTexto = g_edit.texto, tx.cursor = (int)g_edit.cursor, tx.seleccion = g_edit.todo;
  pon(tx, "integ:app");
  }
}

/* Juegos (tab 1), and what a tab that is not available falls back to */
static void gamesRows(Hud::State &st, const Valores &v, const std::vector<Juego> &juegos, std::vector<std::string> &ids) {
  auto pon = [&](Hud::ItemPanel it, const std::string &id) {
    st.items.push_back(std::move(it));
    ids.push_back(id);
  };
  /* (v1.75) as the Niagara launcher has it: the favourites and the last played at the top, then all of them by letter, and the hidden ones
     folded at the end. Rodolfo: «adquiere el comportamiento de niagara, juegos favoritos y recientemente usados arriba, se añaden con un icono
     de estrellita, asi no hay botones ni text fields» */
  if (st.catalogPending) {
    st.stores.clear();
    Hud::ItemPanel status;
    status.tipo = Hud::ItemPanel::Nota;
    status.rotulo = idioma::tr("Actualizando…");
    pon(std::move(status), "");
    return;
  }
  auto in = [](const std::vector<std::string> &list, const std::string &app) { return std::find(list.begin(), list.end(), app) != list.end(); };
  auto section = [&](const std::string &text, const std::string &mark) {
    Hud::ItemPanel cut;
    cut.tipo = Hud::ItemPanel::Seccion, cut.rotulo = text, cut.letter = mark, cut.talCual = true;
    pon(cut, "");
  };
  /* (1.98) the stores that have games, with their icons next to the title; with one chosen, only its games (and the same icon again,
     all of them mixed) */
  const auto perStore = installedCounts(juegos);
  int placeOf[stores::kCount];
  st.stores.clear();
  for (int t = 0; t < stores::kCount; t++) {
    placeOf[t] = -1;
    if (!perStore[t]) continue;
    Hud::State::Store one = storeFor(t);
    one.games = perStore[t];
    placeOf[t] = (int)st.stores.size();
    st.stores.push_back(one);
  }
  if (g_storeView >= 0 && (g_storeView >= stores::kCount || placeOf[g_storeView] < 0)) {
    g_storeView = -1;
    st.corrida = 0;
    st.library.match = -1;
    st.pie = idioma::tr("todos los juegos, de todas las tiendas");
  }
  st.storeView = g_storeView < 0 ? -1 : placeOf[g_storeView];
  if (st.pestana == 1) st.virtualSurface = g_storeView == stores::kGuesthouse;
  /* the general view, every cover of every store (Rodolfo: «debe haber un lanzador general que muestre todas las portadas»); a store's,
     its own. What is not installed, in grey */
  auto inView = [&](const Juego &j) { return inStore(j, g_storeView); };
  if (g_accountPage >= 0 && st.pestana == 1) {
    auto manage = [&](const std::string &title, const char *label, const std::string &id) {
      Hud::ItemPanel b;
      b.tipo = Hud::ItemPanel::Boton;
      b.rotulo = title;
      b.valorTexto = label;
      b.valor = true;
      pon(b, id);
    };
    manage(idioma::tr("Juegos"), idioma::tr("Atrás"), "stores:back");
    if (g_accountPage == stores::kCount) {
      if (perStore[stores::kSteam] || !integ::raizSteam().empty()) {
        manage(idioma::tr("Tienda de Steam"), idioma::tr("Abrir"), "library:steam");
        manage(idioma::tr("Biblioteca de Steam"), idioma::tr("Abrir"), "library:steam-library");
      }
      for (int t=stores::kHeroic; t<=stores::kFaugus; ++t)
        if (!stores::clientCommand(t).empty())
          manage(stores::info(t).name, idioma::tr("Abrir"), "stores:client:"+std::to_string(t));
    }
    for (int a=0; a<accounts::kCount; ++a) {
      const int t = stores::kEpic+a;
      if (g_accountPage != stores::kCount && g_accountPage != t) continue;
      const int owned = int(std::count_if(juegos.begin(), juegos.end(), [t](const Juego &j) {return j.store==t;}));
      if (g_accountPage == t || accounts::available(a) || owned) accountRows(st,ids,a,owned);
    }
    if (ids.size() == 1) {
      Hud::ItemPanel n;
      n.tipo = Hud::ItemPanel::Nota;
      n.rotulo = idioma::tr("No hay juegos en esta lista");
      pon(n, "");
    }
    return;
  }
  const auto integrations = std::make_shared<const integ::Estado>(integ::cargar());
  // Avoid opening a missing progress file for every owned game on every keystroke.
  const bool hasProgress = !accounts::progressSignature().empty();
  auto cover = [&](const Juego &j, bool hidden) {
    Hud::ItemPanel fila;
    fila.hidden = hidden, fila.favourite = in(v.juegosFavoritos, j.id);
    if (j.installed && j.store != stores::kGuesthouse) {
      fila.viewerEffects = [integrations, app = j.id, on = -1]() mutable {
        if (on < 0) on = integ::effectsViewerOnly(*integrations, app);
        return on != 0;
      };
    }
    /* (1.98) its store's icon on the cover while they go mixed; without the 2D | 3D chip in another store's (its window is not known
       by its name beforehand: it goes like any full-screen game) */
    fila.store = st.stores.size() > 1 && g_storeView < 0 && j.store >= 0 && j.store < stores::kCount ? placeOf[j.store] : -1;
    fila.noChip = j.store != stores::kSteam;
    /* (1.98) not installed: dim, and its cover installs it (two clicks); installing, its progress on the cover */
    fila.notInstalled = !j.installed;
    if (accounts::ofId(j.id) >= 0) {
      const accounts::Install ins = hasProgress ? accounts::installState(j.id) : accounts::Install{};
      if (ins.running) {
        fila.progress = ins.removing ? -1.0f : ins.percent, fila.overlayAlways = true;
        fila.overlay = ins.removing ? std::string(idioma::tr("Desinstalando…"))
                                    : armedReset("cancel:" + j.id) ? std::string(idioma::tr("¿Parar? Pica otra vez"))
                                                                   : idioma::trf("Instalando {} %", {std::to_string((int)ins.percent)});
      } else if (!j.installed) {
        fila.overlay = armedReset("install:" + j.id) ? std::string(idioma::tr("¿Instalar? Pica otra vez"))
                       : ins.failed                  ? std::string(idioma::tr("No se instaló: pica para reintentar"))
                                                     : std::string(idioma::tr("Instalar"));
        fila.overlayAlways = ins.failed || armedReset("install:" + j.id);
      }
    }
    fila.tipo = Hud::ItemPanel::Juego, fila.rotulo = j.nombre;
    fila.img = j.cara, fila.imgW = j.caraW, fila.imgH = j.caraH;
    for (int c = 0; c < 3; c++) fila.glow[c] = j.glow[c];   /* (v1.72) */
    /* 3D unless it is noted as «sin 3D»: its window is called steam_app_<id> */
    fila.valor = juegoEn3D(v, j.id);
    /* (v1.15) the cover's gear (on hovering) opens its integrations: its help */
    fila.ayudas = {j.store == stores::kSteam ? std::string(idioma::tr("Integraciones de este juego: sus opciones de lanzamiento de Steam"))
                                             : idioma::trf("Integraciones de este juego: lo que {} le pone al lanzarlo", {stores::info(j.store).name}),
                   idioma::tr("Efectos de este juego (ReShade)"),   /* (v1.18) its effects' icon */
                   idioma::tr(hidden ? "Devolver este juego a la lista" : "Esconder este juego de la lista"),   /* (v1.74) the eye */
                   hidden ? std::string() : std::string(idioma::tr(fila.favourite ? "Quitar de favoritos" : "Añadir a favoritos"))};   /* (v1.75) the star */
    if (j.store == stores::kGuesthouse) {
      fila.ayudas[0] = idioma::tr("Soporte de Windows");
      fila.ayudas[1].clear();
    }
    pon(fila, "juego:" + j.id);
  };
  /* (1.98) what is not installed goes apart, in every view, with its own search (Rodolfo: «que los no instalados esten por defecto
     separados en cualquier tienda, y que en esa seccion si se pueda buscar») */
  std::vector<const Juego *> shown, hidden, notInstalled;
  for (const Juego &j : juegos)
    if (inView(j)) (in(v.juegosOcultos, j.id) ? hidden : !j.installed ? notInstalled : shown).push_back(&j);
  if (st.pestana == 1) {
    st.pieEsperaOn = v.animaciones;
    st.pieEspera = v.caratulasReposo;
    st.pieEsperaTexto = v.caratulasReposo <= 0 ? std::string(idioma::tr("Nunca")) : std::to_string(v.caratulasReposo) + " s";
    st.pieEsperaAyuda = std::string(idioma::tr("Tiempo sin tocar nada para que las carátulas floten al frente. Solo salen en Juegos. Con las flechas, la rueda del ratón o izquierda y derecha del mando, de 5 en 5 s; en el mínimo, «Nunca».")) ;
  }
  const bool desktop = st.pestana == 1 && st.marco && st.onDesktop && !st.pad && !st.controllerLayout &&
                       !st.dashboardChild && !st.desdePastilla && !st.halves;
  if (juegos.empty() && !desktop) {
    Hud::ItemPanel n;
    n.tipo = Hud::ItemPanel::Nota;
    n.rotulo = idioma::tr("No hay juegos en esta lista");
    pon(n, "");
  }
  auto button = [&](const char *name, const char *id) {
    Hud::ItemPanel row;
    row.tipo = Hud::ItemPanel::Boton;
    row.rowAction = true;
    row.valor = true;
    row.valorTexto = name;
    pon(row, id);
  };
  /* (v1.14) DLSS's depth is asked for game by game, in Steam: the parameter goes in the middle of the panel's footer, in
     sight without scrolling the list (Rodolfo: «On the bottom of games tab let user know to add the steam parameter,
     offer a copy button for it» and «el parametro ahi, por el centro») */
  /* (v1.16) there is no Copiar button any more: a checkbox of ODYSSEYVK=1 for all the games, with its reminder on
     hovering and how many games carry it their own way (Rodolfo: «put a reminder to enable the option either per game or
     globally for DLSS depth, show it only after hovering, place the option there for the global setting but if any game
     has it removed remember the specific exclusions») */
  const auto depthFooter = [&] {
    const auto &ie = *integrations;
    const bool todos = ie.todos.count("odysseyvk") && ie.todos.at("odysseyvk") == "1";
    int distintos = 0;
    for (const Juego &j : juegos)
      if (const auto it = ie.juegos.find(j.id); it != ie.juegos.end())
        if (const auto p = it->second.propios.find("odysseyvk"); p != it->second.propios.end() && (p->second == "1") != todos)
          distintos++;
    st.pieInterruptor = true;
    st.pieValor = todos;
    /* (3.0.40) by what it gives, not by the variable (it stays in its help) */
    /* (3.1) at the left of it, the wait before the covers come to the front (animations off: no covers, no field) */
    st.pieParametro = std::string(idioma::tr(st.sin3D ? "Profundidad del juego para los efectos, en todos" : "Profundidad real del juego, en todos")) +
                      (distintos == 0 ? std::string()
                                      : " · " + idioma::trf(todos ? "{} sin ella" : "{} con ella", {std::to_string(distintos)}));
    st.pieAyuda = std::string(idioma::tr("Para la profundidad nativa, el juego necesita ODYSSEYVK=1 en sus opciones de lanzamiento de Steam.")) +
                  " " + idioma::tr("Aquí se pone o se quita para todos los juegos; uno a uno, con el engranaje de su carátula (Integraciones).") +
                  " " + idioma::tr("Los juegos que la llevan a su manera la siguen llevando así.");
  };
  if (desktop) {
    using namespace desktophome;
    auto &lib = st.library;
    st.unifiedGames = true;
    depthFooter();
    if (g_storeView > stores::kSteam || !perStore[stores::kSteam]) {
      st.pieInterruptor = false;
      st.pieParametro.clear();
    }
    const bool editing = g_edit.id == "integ:library_search";
    const auto &query = editing ? g_edit.texto : g_librarySearch;
    const auto want = strLower(strTrim(query));
    lib.search(editing,!want.empty());
    const bool restoring = lib.scope == List::Hidden;
    const bool installing = lib.scope == List::Available || lib.global();
    if (lib.history && (installing || lib.lists)) {
      std::set<std::string> known(v.juegosOcultos.begin(),v.juegosOcultos.end());
      for (const auto &game : juegos) known.insert(game.id);
      for (const auto &game : *lib.history)
        if (inView(game) && known.insert(game.id).second) notInstalled.push_back(&game);
    }
    std::vector<const Juego *> stars, recent;
    for (const auto *j : shown) {
      if (in(v.juegosFavoritos, j->id)) stars.push_back(j);
      if (j->ultimaVez > 0) recent.push_back(j);
    }
    std::stable_sort(recent.begin(), recent.end(), [](const auto *a, const auto *b) { return a->ultimaVez > b->ultimaVez; });
    auto all = shown;
    all.insert(all.end(),notInstalled.begin(),notInstalled.end());
    const std::vector<const Juego *> *groups[] = {&shown, &stars, &recent, &hidden, &notInstalled, &all};
    const char *names[] = {idioma::tr("Instalados"), idioma::tr("Favoritos"), idioma::tr("Recientes"),
                           idioma::tr("Ocultos"), idioma::tr("No instalados"), idioma::tr("Todos los juegos")};
    static_assert(std::size(groups) == size_t(List::Count) && std::size(names) == std::size(groups));
    auto catalog = *groups[int(lib.scope)];
    catalog.erase(std::remove_if(catalog.begin(), catalog.end(), [&](const auto *j) {
      return !want.empty() && strLower(j->nombre).find(want) == std::string::npos;
    }), catalog.end());
    // Never persist a search result, a hidden game or an installation candidate as the launch selection.
    if (g_storeView < 0 && st.selectedGame.empty() && !shown.empty()) st.selectedGame = libraryfocus::load(shown.front()->ultimaVez);
    const Juego *featured = catalog.empty() ? nullptr : catalog.front();
    for (const auto *j : catalog)
      if (j->id == st.selectedGame) { featured = j; break; }
    if (g_storeView < 0 && featured && lib.scope == List::Installed && want.empty()) st.selectedGame = featured->id;
    // Check each tool once per refresh, even for a library with thousands of owned titles.
    bool canOpen[stores::kCount]{};
    for (int t=stores::kHeroic; t<=stores::kFaugus; ++t)
      if (t==g_storeView || installing || (!lib.game.empty() && !lib.shelfMenu)) canOpen[t] = !stores::clientCommand(t).empty();
    bool canInstall[accounts::kCount]{};
    if (installing)
      for (int a=0; a<accounts::kCount; ++a) canInstall[a] = accounts::available(a);
    auto card = [&](const Juego &j, const char *prefix) {
      cover(j, restoring);
      ids.back() = prefix + j.id;
      auto &it = st.items.back();
      if (j.originalAspect) {
        it.img = j.originalAspect;
        it.imgW = j.originalW;
        it.imgH = j.originalH;
      }
      it.noChip |= st.sin3D || restoring || !j.installed;
      it.nota = stores::info(j.store).name;
      it.pastilla = idioma::tr(restoring ? "Ocultos" : j.installed ? "Instalado" : "No instalado");
      if (restoring) it.valorTexto = idioma::tr("Devolver este juego a la lista");
      else if (!j.installed) {
        const int a = accounts::ofId(j.id);
        if (a >= 0 && canInstall[a]) it.valorTexto = it.overlay;
        if (j.store >= stores::kHeroic && j.store <= stores::kFaugus && canOpen[j.store])
          it.valorTexto = std::string(idioma::tr("Abrir")) + " " + it.nota;
        if (j.store == stores::kSteam && steamstore::Request::install(j.id)) {
          it.pastilla = idioma::tr("Historial");
          it.valorTexto = idioma::tr("Instalar en Steam");
        }
      }
      else it.valorTexto = idioma::tr("Jugar");
      it.propio = &j == featured;
      // Bind the popup to a game, never to a position which a refresh can reassign.
      if (!lib.shelfMenu && lib.game == j.id && lib.row < 0 && !restoring && j.installed) {
        lib.row = int(ids.size()) - 1;
        if (!it.noChip) lib.actions.push_back(Mode);
        if (it.viewerEffects) {
          if (isGameEffectTarget(j.id)) lib.actions.push_back(Effects);
          lib.actions.push_back(Shield);
        }
        lib.actions.push_back(Profile);
        if (j.store == stores::kSteam && steamstore::Request::product(steamstore::Surface::Desktop, j.id))
          lib.actions.push_back(Product);
        else if ((j.store >= stores::kHeroic && j.store <= stores::kFaugus && canOpen[j.store]) ||
                 (j.store >= stores::kEpic && j.store <= stores::kAmazon))
          lib.actions.push_back(OpenProvider);
        lib.actions.push_back(Visibility);
      }
    };
    if (featured) {
      const auto &first = *featured;
      // Reuse one cached local landscape across search and favourite edits.
      // Other stores keep their own artwork, including custom covers.
      static dashboard::Game art;
      if (art.id != first.id || (art.pixels != first.cara && !art.backdrop)) {
        art = {first.id, first.nombre, first.cara, first.caraW, first.caraH};
        const char *home = std::getenv("HOME");
        if (home && first.store == stores::kSteam && !first.id.empty() && first.id.find_first_not_of("0123456789") == std::string::npos) {
          for (const auto *root : {"/.local/share/Steam", "/.steam/steam", "/.var/app/com.valvesoftware.Steam/.local/share/Steam"}) {
            const auto file = featuredFile(std::string(home)+root, first.id);
            if (file.empty()) continue;
            auto pixels = std::make_shared<std::vector<uint8_t>>();
            int w = 0, h = 0;
            if (featuredImage(file, *pixels, w, h) && w > 1 && h > 1) {
              art.backdrop = std::move(pixels);
              art.width = w;
              art.height = h;
            }
            break;
          }
        }
      }
      st.virtualSurface = first.store == stores::kGuesthouse;
      card(first, "juego:");
      auto &hero = st.items.back();
      st.libraryPoster = hero.img;
      st.posterW = hero.imgW;
      st.posterH = hero.imgH;
      if (art.backdrop && art.width > art.height) {
        hero.img = art.backdrop;
        hero.imgW = art.width;
        hero.imgH = art.height;
      }
    } else {
      Hud::ItemPanel empty;
      empty.tipo = Hud::ItemPanel::Juego;
      empty.gris = true;
      empty.rotulo = want.empty() ? idioma::tr("No hay juegos en esta lista") : idioma::trf("Ninguno lleva «{}»", {strTrim(query)});
      st.virtualSurface = false;
      if (installing && !lib.history) empty.rotulo = idioma::tr("Actualizando…");
      if (installing && lib.history && g_storeView == stores::kSteam && want.empty())
        empty.nota = idioma::tr("Para instalar juegos de Steam, abre tu biblioteca de Steam.");
      pon(empty, "");
    }
    Hud::ItemPanel search;
    search.tipo = Hud::ItemPanel::Texto;
    search.rotulo = idioma::tr("Biblioteca");
    search.nota = idioma::tr("Buscar");
    search.valorTexto = query;
    if (editing) search.cursor = int(g_edit.cursor), search.seleccion = g_edit.todo;
    pon(search, "integ:library_search");
    button(names[int(lib.scope)], "library:lists");
    auto &picker = st.items.back();
    for (int i = 0; i < int(List::Count); ++i) {
      picker.opciones.push_back(names[i]);
      picker.ayudas.push_back((i == int(List::Available) || i == int(List::All)) && !lib.history ? "…" : std::to_string(groups[i]->size()));
    }
    if (lib.lists) {
      lib.row = 2;
      for (int i = 0; i < int(List::Count); ++i) lib.actions.push_back(ListBase + i);
    }
    if (g_storeView == stores::kSteam) {
      if (installing) button(idioma::tr("Biblioteca de Steam"), "library:steam-library");
      else button(idioma::tr("Tienda de Steam"), "library:steam");
    } else if (g_storeView >= 0 && (canOpen[g_storeView] ||
               (g_storeView >= stores::kEpic && g_storeView <= stores::kAmazon && accounts::available(g_storeView-stores::kEpic)))) {
      const auto label = std::string(idioma::tr("Abrir")) + " " + stores::info(g_storeView).name;
      button(label.c_str(), "library:provider");
    } else if (g_storeView >= stores::kEpic && g_storeView <= stores::kAmazon &&
               std::any_of(juegos.begin(),juegos.end(), [&](const Juego &j) { return j.installed && heroicSource(j)==g_storeView; }) &&
               !stores::clientCommand(stores::kHeroic).empty()) {
      const auto label = std::string(idioma::tr("Abrir")) + " " + stores::info(stores::kHeroic).name;
      button(label.c_str(), "library:heroic");
    } else button(idioma::tr("Tiendas"), "library:stores");
    const bool alphabet = lib.scope != List::Recent;
    if (alphabet) std::stable_sort(catalog.begin(), catalog.end(), [](const auto *a, const auto *b) {
      return games::before(a->nombre, b->nombre);
    });
    std::string previous;
    for (const auto *j : catalog) {
      card(*j, "pick:");
      if (alphabet) {
        const auto letter = games::letterOf(j->nombre);
        if (previous != letter) st.items.back().letter = previous = letter;
      }
    }
    // The starred games form the first row, in the order they were starred.
    lib.shelf.clear();
    lib.shelfFeatured = -1;
    if (lib.scope == List::Installed && want.empty() && !v.juegosFavoritos.empty()) {
      // A store-qualified ID resolves to the first matching grid row.
      // The IDs remain stable for this entire lookup.
      std::unordered_map<std::string_view, int> rows;
      for (int row = firstCover; row < int(ids.size()); ++row)
        if (!ids[row].compare(0, 5, "pick:")) rows.try_emplace(std::string_view(ids[row]).substr(5), row);
      for (const auto &app : v.juegosFavoritos) {
        const auto it = rows.find(app);
        if (it == rows.end()) continue;
        const int row = it->second;
        if (st.items[size_t(row)].propio) lib.shelfFeatured = int(lib.shelf.size());
        lib.shelf.push_back(row);
        if (lib.shelfMenu && lib.game == app) {
          lib.row = row;
          lib.actions = {RemoveFavourite};
        }
      }
    }
    if (lib.match >= int(catalog.size())) lib.match = -1;
    if (lib.modal() && lib.row < 0) lib.close();
    if (lib.focus >= int(lib.actions.size())) lib.focus = 0;
    return;
  }
  std::vector<const Juego *> stars;
  for (const std::string &app : v.juegosFavoritos)
    for (const Juego *j : shown)
      if (j->id == app) stars.push_back(j);
  if (!stars.empty()) {
    section(idioma::tr("Favoritos"), "*");
    for (const Juego *j : stars) cover(*j, false);
  }
  std::stable_sort(shown.begin(), shown.end(), [](const Juego *a, const Juego *b) { return games::before(a->nombre, b->nombre); });
  std::string letter;
  for (const Juego *j : shown) {
    if (games::letterOf(j->nombre) != letter) letter = games::letterOf(j->nombre), section(letter, letter);
    cover(*j, false);
  }
  if (!notInstalled.empty()) {
    Hud::ItemPanel cut;
    cut.tipo = Hud::ItemPanel::Seccion, cut.rotulo = idioma::trf("No instalados ({})", {std::to_string(notInstalled.size())}), cut.letter = "+";
    cut.talCual = true, cut.plegable = true, cut.valor = g_seeNotInstalled;
    pon(cut, "juegos_no_instalados");
    if (g_seeNotInstalled) {
      const std::string looked = g_edit.id == "integ:games_search" ? g_edit.texto : g_gameSearch;
      Hud::ItemPanel tx;
      tx.tipo = Hud::ItemPanel::Texto, tx.rotulo = idioma::tr("Buscar"), tx.nota = idioma::tr("un nombre");
      tx.ayuda = idioma::tr("Escribe parte del nombre: la lista se queda con los que lo llevan. Pica una carátula para instalarla.");
      tx.valorTexto = looked;
      if (g_edit.id == "integ:games_search") tx.cursor = (int)g_edit.cursor, tx.seleccion = g_edit.todo;
      pon(tx, "integ:games_search");
      const std::string want = strLower(strTrim(looked));
      std::stable_sort(notInstalled.begin(), notInstalled.end(), [](const Juego *a, const Juego *b) { return games::before(a->nombre, b->nombre); });
      int found = 0;
      for (const Juego *j : notInstalled)
        if (want.empty() || strLower(j->nombre).find(want) != std::string::npos) cover(*j, false), found++;
      if (found == 0) {
        Hud::ItemPanel n;
        n.tipo = Hud::ItemPanel::Nota, n.rotulo = idioma::trf("Ninguno lleva «{}»", {strTrim(looked)});
        pon(n, "");
      }
    }
  }
  if (hidden.empty()) g_seeHidden = false;
  else {
    Hud::ItemPanel cut;
    cut.tipo = Hud::ItemPanel::Seccion, cut.rotulo = idioma::trf("Ocultos ({})", {std::to_string(hidden.size())}), cut.letter = "!", cut.talCual = true;
    cut.plegable = true, cut.valor = g_seeHidden;
    pon(cut, "juegos_ver");
    if (g_seeHidden)
      for (const Juego *j : hidden) cover(*j, true);
  }
  Hud::ItemPanel n;
  n.tipo = Hud::ItemPanel::Nota;
  n.rotulo = idioma::tr("3D: el juego entra solo en 3D al ponerse a pantalla completa. 2D: se deja como está.");
  if (!st.sin3D) pon(n, "");   /* (v1.18) in ShaderHub there is no 3D to explain */
  depthFooter();
}

/* (2.8.0) the hub's pages (hub_pages.h): what each tab is called, the note under its name and what fills its rows, in the order and
   with the conditions the chain of `if (st.pestana == N)` had. Plugins' pages are added after these (plugin_panel.h) */
/* ---- (3.0.30) Ajustes by sections ----------------------------------------------------------------------------------------------- */
namespace S = settingssections;

/* Smoke (capa/feature_guard.h): what the layer switched off in a game, each with the way to try it again (`spatialhub smoke on`) */
static void smokeRows(Hud::State &st, const std::vector<Juego> &juegos, std::vector<std::string> &ids) {
  auto pon = [&](Hud::ItemPanel it, const std::string &id) {
    st.items.push_back(std::move(it));
    ids.push_back(id);
  };
  markSection(st, S::Smoke);
  std::vector<fguard::Record> recs = fguard::readStore(fguard::storePath());
  std::sort(recs.begin(), recs.end(), [](const fguard::Record &a, const fguard::Record &b) { return a.when > b.when; });
  /* its card: what it does now, and its figures */
  {
    std::set<std::string> games;
    for (const fguard::Record &r : recs)
      if (r.level != "kept") games.insert(r.app);
    Hud::ItemPanel card;
    card.tipo = Hud::ItemPanel::Portada, card.icon = S::Smoke;
    card.rotulo = idioma::tr("Vigilando");
    card.nota = idioma::tr("Vigila que los juegos no se frenen ni se cuelguen por algo de SpatialHub");
    card.opciones = {std::to_string(games.size()), std::to_string(recs.size())};
    card.captions = {idioma::tr("juegos con algo apagado"), idioma::tr("acciones")};
    if (!recs.empty()) {
      char when[32] = "";
      const time_t t = (time_t)recs.front().when;
      std::strftime(when, sizeof when, "%d/%m", std::localtime(&t));
      card.opciones.push_back(when), card.captions.push_back(idioma::tr("la última"));
    }
    pon(card, "");
  }
  if (!recs.empty()) {
    Hud::ItemPanel head;
    head.tipo = Hud::ItemPanel::Seccion, head.rotulo = idioma::tr("Dónde actuó");
    head.talCual = true;
    pon(head, "");
  }
  if (recs.empty()) {
    Hud::ItemPanel n;
    n.tipo = Hud::ItemPanel::Nota;
    n.rotulo = idioma::tr("Ningún juego tiene nada apagado. Si algo de la capa frena o rompe un juego, Smoke lo apaga solo en ese juego y lo dice aquí.");
    pon(n, "");
    return;
  }
  for (const fguard::Record &r : recs) {
    std::string game = r.app;
    for (const Juego &j : juegos)
      if (j.id == r.app) game = j.nombre;
    std::string what = r.feature;
    if (r.feature == "depth-copy") what = idioma::tr("Copia de la profundidad");
    else if (r.feature == "hud-mask") what = idioma::tr("Máscara del HUD");
    Hud::ItemPanel b;
    b.tipo = Hud::ItemPanel::Boton;
    b.rotulo = game + " · " + what;
    const bool reduced = r.level == "reduced", kept = r.level == "kept";
    const std::string level = idioma::tr(reduced ? "reducida" : kept ? "se deja encendida" : "apagada");
    char when[32] = "";
    const time_t t = (time_t)r.when;
    std::strftime(when, sizeof when, "%d/%m %H:%M", std::localtime(&t));
    /* (3.0.40) the layer's reason, said in the interface's language: «remembered: » goes, the measure is read */
    std::string why = r.why;
    if (why.rfind("remembered: ", 0) == 0) why = why.substr(12);
    double with = 0.0, without = 0.0;
    if (std::sscanf(why.c_str(), "%lf ms per frame with it, %lf ms without it", &with, &without) == 2)
      why = idioma::trf("{} ms por cuadro con ella, {} ms sin ella", {conDecimal(with, 1), conDecimal(without, 1)});
    b.nota = std::string(when) + " · " + (why.empty() ? level : level + " · " + why);
    b.valorTexto = idioma::tr(kept ? "Vigilar otra vez" : "Volver a intentar");
    b.valor = true;
    b.ayuda = idioma::tr("Se vuelve a probar la próxima vez que abras el juego; si vuelve a fallar, Smoke la apaga otra vez.");
    pon(b, "smoke:on:" + r.app + ":" + r.feature);
  }
}

/* how many games have a Steam line still to write; looked at every 15 s at most (it reads Steam's configuration) */
static int steamLinesPending(const std::vector<Juego> &juegos, uint64_t revision) {
  static uint64_t previous = 0;
  static double at = -1e9;
  static int n = 0;
  if (revision == previous && ahoraSeg() - at < 15.0) return n;
  previous = revision;
  at = ahoraSeg();
  n = 0;
  integ::Estado e = integ::cargar();
  std::map<std::string, std::string> steam;
  if (integ::leerSteam(steam, nullptr)) {
    const std::vector<std::string> appids = idsDe(juegos);
    integ::sincronizar(e, appids, steam);
    n = (int)integ::porEscribir(e, appids, steam).size();
  }
  return n;
}

bool offloadAvailable(const std::string &connector) {
  const auto cards = integ::offloadCards();
  const auto display = pciDeConector(connector);
  return offload::byPci(cards, display) && offload::opposite(cards, display);
}

bool neuralHere() { return neuralViewerInstalled() || !neuralown::installedLibrary().empty(); }

/* whether a section's tile is shown here: «solo donde aplica». A page of its own needs rows; the others, what they open */
static bool sectionShown(int s, const bool *hasRows) {
  /* (3.0.40) Complementos always: folded, its page has only its header, and 3.0.36 left it without a tile */
  if (s == S::Offload) return offloadView(conectorDePantalla(g_pantallaElegida), keyOfScreen(g_pantallaElegida)).second;
  if (s == S::Plugins) return true;   /* (3.0.44) their rows are not built for the tiles */
  if (S::ownPage(s)) return hasRows[s];
  if (s == S::Games) return !g_sobreVideo;
  if (s == S::Neural) return plugins::neuralCardHere();
  return true;   /* Efectos: the desktop's, a video's or a game's */
}

struct SettingsNotice {
  std::string text;
  int section = -1;
  bool danger = false;
};
std::vector<SettingsNotice> g_settingsNotices;   /* those on the strip, in its order: a chip's place says which */

// Counts are for presentation only. Avoid scanning game folders just to paint
// a tab badge. Editing, applying integration options and launching never consume them.
static int displayCount(Hud::State &st,const std::vector<Juego> &games,bool pending) {
  if (st.catalogPending) return 0;
  auto count=[&](uint64_t key) {
    return pending ? steamLinesPending(games,key) : int(integ::offersNow(idsDe(games)));
  };
  if (!st.useNoticeCache) return count(0);
  std::string identity;
  for (const auto &game:games)
    identity += game.id+"@"+std::to_string(game.manifestRevision)+"|";
  auto add=[&](const std::string &p) { identity += panelcache::stamp(p)+"|"; };
  add(integ::rutaLocalconfig());
  add(integ::rutaConf());
  add(integ::raizSteam()+"/appcache/appinfo.vdf");
  for (int k=0;k<ownlist::kKinds;++k)
    add(rutaConfigOdyssey(ownlist::about(ownlist::Kind(k)).file));
  const auto revision=panelcache::tag(identity);
  const auto path=panelcache::slot(pending ? "lines.count" : "offers.count");
  const auto prefix=std::to_string(revision)+" ";
  std::string bytes;
  if (st.steamLibraryPending) {
    if (panelcache::read(path,64,bytes,600) && bytes.compare(0,prefix.size(),prefix)==0) {
      const auto value=bytes.substr(prefix.size());
      if (!value.empty() && value.size()<=8 && value.find_first_not_of("0123456789")==std::string::npos)
        return std::atoi(value.c_str());
    }
    st.steamChecksRequested=true;
    return 0;
  }
  const int value=count(revision);
  const std::string next=prefix+std::to_string(value);
  if (!panelcache::read(path,64,bytes,600) || bytes!=next) panelcache::save(path,next);
  return value;
}

static std::vector<SettingsNotice> settingsNotices(Hud::State &st, const std::vector<Juego> &juegos,
                                                   const Actualizacion &act, bool gamesNoticeVisible) {
  std::vector<SettingsNotice> out;
  if (act.pendiente) out.push_back({idioma::trf("Versión nueva: {}", {act.remota}), S::Program, false});
  /* (3.0.40) the Odyssey (or another 3D monitor) used as a normal one: the way back to 3D is in Pantalla y 3D */
  for (const pantallas::Pantalla &p : g_pantallasVistas)
    if (p.forzada) {
      out.push_back({idioma::trf("Tu {} está en modo 2D (ShaderHub)", {p.nombre.empty() ? p.conector : p.nombre}), S::Display, false});
      break;
    }
  if (workshopNoticeDue()) out.push_back({idioma::tr("El Taller ahora es un paquete aparte"), S::Plugins, false});
  if (kwinCardNotice().otherCard) out.push_back({idioma::tr("KWin compone en la otra tarjeta: la captura va más lenta"), S::Offload, false});
  int updates = 0;
  pluginUpdateNoticeRows([&](Hud::ItemPanel, const std::string &) { updates++; });
  if (updates > 0)
    out.push_back({updates == 1 ? std::string(idioma::tr("Complementos: 1 actualización")) : idioma::trf("Complementos: {} actualizaciones", {std::to_string(updates)}),
                   S::Plugins, false});
  if (gamesNoticeVisible && !g_sobreVideo)
    if (const int n = displayCount(st,juegos,true); n > 0)
      out.push_back({n == 1 ? std::string(idioma::tr("1 juego con la línea por escribir")) : idioma::trf("{} juegos con la línea por escribir", {std::to_string(n)}),
                     S::Games, false});
  (void)st;
  return out;
}

/* the one line under a tile's name: what is set there now */
static std::string sectionState(int s, const Hud::State &st, const Valores &v, const std::vector<Juego> &juegos, const Actualizacion &act) {
  switch (s) {
    case S::Display: {
      if (st.sin3D) return "ShaderHub · 2D";
      std::string t = idioma::trf("Relieve x{}", {conDecimal(v.relieve, 2)});
      if (v.edgeSync) t += " · EdgeSync";
      return t;
    }
    case S::Smoothness: {
      auto d = fgdefaults::of(false, fgScreenKey());
      if (!fgdefaults::weftModel(d.model)) d = fgChoices().gameDefaults(d);
      std::string t = fgModelName(fgdefaults::effective(d.model), false) + " x" + (d.on ? std::to_string(d.multiplier) : std::string("0"));
      t += " · ";
      t += d.present == 2 ? std::string(idioma::tr("Justo a tiempo")) : std::string(d.present == 1 ? "Mailbox" : "FIFO");
      return t;
    }
    case S::Effects: return idioma::tr(efectos::cargar(g_sobreVideo ? std::string(efectos::kVideos) : std::string(efectos::kDesktop)).algoQueAplicar() ? "Encendidos" : "Apagados");
    case S::Neural:
      if (!neuralHere()) return idioma::tr("Sin instalar");
      return idioma::tr(neuralviewer::read(neuralViewerSection(efectos::kDesktop)).enabled ? "Encendido en el escritorio" : "Apagado en el escritorio");
    case S::Offload: {
      const OffloadView o = offloadView(conectorDePantalla(st.pantalla), keyOfScreen(st.pantalla));
      return offloadRouteLabel(o);
    }
    case S::Camera:
      if (st.sin3D) return idioma::tr(v.caratulasCamara ? "Las carátulas siguen tu cabeza" : "Apagado");
      if (!v.rastreo) return idioma::tr("Apagado");
      return v.expAnticipacion > 0 ? idioma::trf("Sigue la cabeza · {} ms", {std::to_string(v.expAnticipacion)}) : std::string(idioma::tr("Sigue la cabeza"));
    case S::Games: {
      if (st.catalogPending) return idioma::tr("Actualizando…");
      const integ::Estado ie = integ::cargar();
      int own = 0;
      for (const Juego &j : juegos) {
        const auto it = ie.juegos.find(j.id);
        if (it != ie.juegos.end() && (!it->second.propios.empty() || it->second.propia)) own++;
      }
      const std::string n = juegos.size() == 1 ? std::string(idioma::tr("1 juego")) : idioma::trf("{} juegos", {std::to_string(juegos.size())});
      return n + " · " + (own == 0 ? std::string(idioma::tr("Todos igual")) : idioma::trf("{} con lo suyo", {std::to_string(own)}));
    }
    case S::Plugins: {
      int n = 0;
      for (const plugins::Installed &in : plugins::installed())
        if (in.user) n++;
      return n == 1 ? std::string(idioma::tr("1 instalado")) : idioma::trf("{} instalados", {std::to_string(n)});
    }
    case S::Smoke: {
      std::set<std::string> games;
      for (const fguard::Record &r : fguard::readStore(fguard::storePath()))
        if (r.level != "kept") games.insert(r.app);
      return games.empty() ? std::string(idioma::tr("Vigilando · nada apagado"))
                           : games.size() == 1 ? std::string(idioma::tr("1 juego con algo apagado"))
                                               : idioma::trf("{} juegos con algo apagado", {std::to_string(games.size())});
    }
    case S::Interface: {
      std::string t = idioma::nombre(idioma::actual());
      if (v.animaciones) t += std::string(" · ") + idioma::tr("animaciones");
      return t;
    }
    case S::Program:
      if (comprobacionEnMarcha()) return idioma::tr("comprobando…");
      if (act.pendiente) return idioma::trf("Versión nueva: {}", {act.remota});
      return std::string(ODYSSEYVK_VERSION) + " · " + (act.remota.empty() ? idioma::tr("sin comprobar todavía") : idioma::tr("al día"));
    default:
      return std::string();
  }
}

/* (3.0.40) «Primeros pasos»: where to start, over the tiles, until it is hidden. On a 3D monitor the depth network and the games; on a
   normal one what ShaderHub does there (Weft, effects, neural rendering, a second card). Each step only while it applies */
static std::string firstStepsHiddenPath() { return rutaAjusteOdyssey("primeros-pasos-oculto"); }
static void firstStepsRows(Hud::State &st, const Valores &v, const std::vector<Juego> &juegos, std::vector<std::string> &ids) {
  if (::access(firstStepsHiddenPath().c_str(), F_OK) == 0) return;
  auto pon = [&](Hud::ItemPanel it, const std::string &id) {
    st.items.push_back(std::move(it));
    ids.push_back(id);
  };
  auto step = [&](const std::string &name, const std::string &line, const std::string &button, const std::string &id) {
    Hud::ItemPanel b;
    b.tipo = Hud::ItemPanel::Boton, b.rotulo = name, b.nota = line, b.valorTexto = button, b.valor = !button.empty();
    pon(b, id);
  };
  Hud::ItemPanel head;
  head.tipo = Hud::ItemPanel::Seccion, head.rotulo = idioma::tr("Primeros pasos"), head.talCual = true;
  pon(head, "");
  if (!st.sin3D) {
    if (redPuesta(v).empty())
      step(idioma::tr("Descarga la red de profundidad"), idioma::tr("Hace falta para ver en 3D los vídeos y el escritorio (unos 50 MB)."), idioma::tr("Descargar"), "plugin:essential:depth");
    if (juegos.empty()) step(idioma::tr("Aún no hay juegos"), idioma::tr("Los de Steam y otras tiendas salen solos en Juegos."), idioma::tr("Ir a Juegos"), "ajustes:ir:1");
    step(idioma::tr("Abre un vídeo o un juego a pantalla completa"), idioma::tr("El 3D se enciende solo; el borde derecho de la pantalla abre su menú."), "", "");
  } else {
    const fgdefaults::Scope d = fgdefaults::of(false, fgScreenKey());
    step(idioma::tr("Weft genera cuadros en tus juegos"),
         d.on ? idioma::trf("Encendido en x{}", {std::to_string(d.multiplier)}) : std::string(idioma::tr("Listo en x0: se enciende desde el menú del borde derecho")),
         idioma::tr("Cambiar"), "ajustes:abrir:smoothness");
    step(idioma::tr("Efectos para tus juegos"), idioma::tr("Filtros ReShade sobre la imagen del juego."), idioma::tr("Elegir"), "ajustes:abrir:effects");
    if (plugins::neuralCardHere() && !neuralHere())
      step(idioma::tr("Renderizado neuronal (NVIDIA)"), idioma::tr("Mejora el detalle de la imagen del juego con tu tarjeta RTX."), idioma::tr("Instalar"), "ajustes:abrir:plugins");
    if (offloadView(conectorDePantalla(st.pantalla), keyOfScreen(st.pantalla)).second)
      step(idioma::tr("Usa tu segunda tarjeta"), idioma::tr("Lleva trabajo de ShaderHub a la otra tarjeta y deja la del juego entera."), idioma::tr("Ver"), "ajustes:abrir:offload");
    step(idioma::tr("Abre un juego a pantalla completa"), idioma::tr("Verás el menú en el borde derecho de la pantalla."), "", "");
  }
  step(idioma::tr("¿Ya lo tienes?"), "", idioma::tr("Ocultar primeros pasos"), "ajustes:pasos_ocultar");
}

/* Ajustes: the rows of every section (settingsRowsAll and Smoke), each tagged with its section as it is made; then the home's tiles, or the
   rows of the section open, those marked advanced at its end in an «Avanzado» fold. The rows, their ids and what a click does are those of
   before: only where they are seen changes */
static void settingsRows(Hud::State &st, const Valores &v, const std::vector<Juego> &juegos, std::vector<std::string> &ids) {
  const size_t base = st.items.size();
  g_settingsMarks = SettingsMarks{};
  g_settingsMarks.on = true;
  fillTrace("start");
  settingsRowsAll(st, v, juegos, ids);
  fillTrace("all rows");
  if (!st.dashboardChild || g_settingsSection == "smoke" || g_onlySection == S::Smoke) smokeRows(st, juegos, ids);
  fillTrace("smoke");
  g_settingsMarks.on = false;
  const size_t n = st.items.size();
  std::vector<int> of(n - base, -1);
  {
    int cur = -1;
    size_t m = 0;
    const auto &marks = g_settingsMarks.at;
    for (size_t i = base; i < n; i++) {
      while (m < marks.size() && marks[m].first <= i) cur = marks[m++].second;
      of[i - base] = cur;
    }
  }
  std::vector<Hud::ItemPanel> all(std::make_move_iterator(st.items.begin() + (long)base), std::make_move_iterator(st.items.end()));
  std::vector<std::string> allIds(std::make_move_iterator(ids.begin() + (long)base), std::make_move_iterator(ids.end()));
  st.items.resize(base);
  ids.resize(base);
  bool hasRows[S::kCount] = {};
  for (size_t k = 0; k < all.size(); k++)
    if (of[k] >= 0 && all[k].tipo != Hud::ItemPanel::Seccion) hasRows[of[k] & 0xFF] = true;
  /* (3.0.40) Complementos first: the first start sends people there */
  std::vector<int> shown;
  if (sectionShown(S::Plugins, hasRows)) shown.push_back(S::Plugins);
  for (int sec = 0; sec < S::kCount; sec++)
    if (sec != S::Plugins && sectionShown(sec, hasRows)) shown.push_back(sec);
  g_sectionsShown = 0;
  for (int sec : shown) g_sectionsShown |= 1u << sec;
  int open = g_onlySection >= 0 ? -1 : S::byKey(g_settingsSection);
  if (!st.dashboardChild && open == S::Offload && !(g_sectionsShown & (1u << S::Offload))) open = -1;
  if (open < 0 && g_onlySection < 0) g_settingsSection.clear();
  /* (3.0.56) a section asked for (a tile, a notice, a first step, `SPATIALHUB_HUD_SETTINGS`): the Hud brings it to the top once laid out */
  if (open >= 0 && !g_settingsJump.empty()) st.settingsJump = g_settingsJump;
  g_settingsJump.clear();
  const Actualizacion act = estadoActualizacion();
  fillTrace("sections");
  // The pending-launch-lines notice is only shown on the settings overview.
  g_settingsNotices = settingsNotices(st, juegos, act, open < 0 && g_onlySection < 0);
  fillTrace("notices");
  st.settingsSection = g_onlySection >= 0 ? std::string() : g_settingsSection;
  /* (3.0.40) on a 2D screen «Pantalla y 3D» is only «Pantalla» */
  auto sectionName = [&](int sec) { return std::string(idioma::tr(sec == S::Display && st.sin3D ? "Pantalla" : S::info(sec).name)); };
  // A controller tile opens just its own rows, even when the desktop has
  // pinned other sections. A missing device must not open the desktop grid.
  const int only = st.dashboardChild && g_onlySection < 0 ? open : g_onlySection;
  if (st.dashboardChild && (only < 0 || !(g_sectionsShown & (1u << only)))) {
    Hud::ItemPanel note;
    note.tipo = Hud::ItemPanel::Nota;
    note.rotulo = idioma::tr("No aplica en este monitor");
    st.items.push_back(std::move(note));
    ids.push_back("");
    return;
  }
  if (open < 0 && g_onlySection < 0) {
    /* the home: the notices in one strip, then a tile per section */
    if (!g_settingsNotices.empty()) {
      Hud::ItemPanel strip;
      strip.tipo = Hud::ItemPanel::Avisos;
      strip.rotulo = g_settingsNotices.size() == 1 ? std::string(idioma::tr("1 aviso")) : idioma::trf("{} avisos", {std::to_string(g_settingsNotices.size())});
      for (const SettingsNotice &nt : g_settingsNotices) strip.opciones.push_back(nt.text), strip.estadosOpc.push_back(nt.danger ? 2 : 1);
      if (act.pendiente && !comprobacionEnMarcha()) strip.valorTexto = idioma::trf("Actualizar a {}", {act.remota});
      st.items.push_back(std::move(strip));
      ids.push_back("ajustes:avisos");
    }
    firstStepsRows(st, v, juegos, ids);
    fillTrace("first steps");
    /* (3.1) how the tab row is chosen, said once over the tiles */
    if (!st.controllerLayout) {
      Hud::ItemPanel hint;
      hint.tipo = Hud::ItemPanel::Nota;
      hint.rotulo = idioma::tr("Arrastra una categoría a la barra para fijarla. Lleva una pestaña arriba, abajo o a la izquierda para moverla, o suéltala en el contenido para quitarla. Arrastra el fondo para mover la barra principal.");
      if (st.padTabShown) hint.rotulo += " " + pad::prompt(idioma::tr("Con el mando, mantén A para tomarla, muévela con la cruceta, pulsa A para soltarla o B para cancelar."), st.padFamily, st.padGuideBindings, st.padConfirmEast);
      st.items.push_back(std::move(hint));
      ids.push_back("");
    }
    const std::vector<std::string> homePins = pinnedNow();
    auto pinState = [&](const std::string &key) { return key.empty() ? 0 : pinnedtabs::pinned(homePins, key) ? 2 : pinnedtabs::full(homePins) ? 3 : 1; };
    /* (3.1) the list's categories first; those that open a page of their own (Efectos, neural rendering, Juegos e integraciones, and the hub's
       pages out of the row) in their own group below, under «Páginas propias», each with its corner saying so (Rodolfo: separate them, as
       they do not move the list) */
    // Every desktop tile opens a page, so they share one grid and one look.
    const bool oneGrid = st.marco && st.onDesktop && !st.controllerLayout;
    auto tileOf = [&](int sec) {
      Hud::ItemPanel t;
      t.tipo = Hud::ItemPanel::Mosaico, t.icon = sec, t.ownPage = !oneGrid && !S::ownPage(sec);
      /* (3.2.10) Efectos and neural rendering are dragged to the row too */
      t.pinKey = pinnedtabs::sectionTab(sec) ? std::string("ajustes:") + S::info(sec).key : sec == S::Effects ? std::string("efectos") : sec == S::Games ? std::string("integraciones") : std::string();
      // A category taken to the tab row lives there until it is brought back.
      if (!t.pinKey.empty() && pinnedtabs::pinned(homePins, t.pinKey)) return;
      if (st.controllerLayout || !pinnedtabs::pinnable(t.pinKey)) t.pinKey.clear();
      t.pin = pinState(t.pinKey);
      t.rotulo = sectionName(sec);
      t.nota = sectionState(sec, st, v, juegos, act);
      int count = 0;
      bool danger = false;
      for (const SettingsNotice &nt : g_settingsNotices)
        if (nt.section == sec) count++, danger = danger || nt.danger;
      if (count > 0) {
        t.pastilla = danger ? "!" : std::to_string(count), t.peligro = danger;
        for (const SettingsNotice &nt : g_settingsNotices)
          if (nt.section == sec) {
            t.nota = nt.text;
            break;
          }
      }
      st.items.push_back(std::move(t));
      ids.push_back(std::string("ajustes:abrir:") + S::info(sec).key);
    };
    for (int sec : shown)
      if (S::ownPage(sec)) tileOf(sec);
    if (!oneGrid) {
      Hud::ItemPanel head;
      head.tipo = Hud::ItemPanel::Seccion, head.rotulo = idioma::tr("Páginas propias"), head.talCual = true;
      head.nota = idioma::tr("Abren su propia página, no un sitio de esta lista");
      st.items.push_back(std::move(head));
      ids.push_back("");
    }
    for (int sec : shown)
      if (!S::ownPage(sec) && sec != S::Effects && sec != S::Neural) tileOf(sec);
    /* (3.1) the hub's pages taken out of the row (Juegos, Fondos) are still here, as tiles to drag back onto it */
    auto pageTile = [&](const char *key, int tab, const std::string &name, const std::string &note = {}) {
      if (pinnedtabs::pinned(homePins, key)) return;
      Hud::ItemPanel t;
      t.tipo = Hud::ItemPanel::Mosaico, t.icon = 100 + tab, t.rotulo = name, t.ownPage = !oneGrid;
      if (!st.controllerLayout && pinnedtabs::pinnable(key)) t.pin = pinState(key), t.pinKey = key;
      t.nota = !note.empty() ? note : !t.pinKey.empty() ? std::string(idioma::tr("Fuera de las pestañas")) : std::string();
      st.items.push_back(std::move(t));
      ids.push_back(std::string("ajustes:tab:") + key);
    };
    pageTile("juegos", 1, idioma::tr("Juegos"));
    // The controller's settings are a category like the others: here until its tile is taken to the row.
    pageTile(panellayout::tabName(panellayout::kGamepadTab), panellayout::kGamepadTab, idioma::tr("Mando"), idioma::tr(v.mando ? "Encendido" : "Apagado"));
    fillTrace("tiles");
    return;
  }
  if (g_onlySection >= 0) {   /* (3.1) a section pinned as a tab: it alone */
    if (std::find(shown.begin(), shown.end(), g_onlySection) == shown.end()) {
      Hud::ItemPanel n;
      n.tipo = Hud::ItemPanel::Nota, n.rotulo = idioma::tr("No aplica en este monitor");
      st.items.push_back(std::move(n));
      ids.push_back("");
      return;
    }
  }
  // On the desktop each category is a page with all its rows in sight, also
  // beside the library on an ultrawide display.
  const bool page = desktopCategoryPage(st) && only < 0 &&
                    open >= 0 && S::ownPage(open) && (g_sectionsShown & (1u << open));
  const std::vector<std::string> pins = pinnedNow();
  auto pinOf = [](int sec) {   /* (3.1) the tab a section can be pinned as: its own; Efectos's and Juegos e integraciones' pages */
    return S::ownPage(sec) ? std::string("ajustes:") + S::info(sec).key : sec == S::Effects ? std::string("efectos") : sec == S::Games ? std::string("integraciones") : std::string();
  };
  /* one section: its heading (the index's stop: its icon, name, state and notices), its rows, and those marked advanced folded at its end.
     Efectos, neural rendering and Juegos e integraciones have their own pages: a button to them. (3.1) One pinned as a tab is there:
     the same section, not a copy (Rodolfo: «cualquier sección que tenga cosas duplicadas ya nada más va a aparecer una vez»), so here only
     a button to its tab */
  auto emitSection = [&](int sec, bool asTab) {
    Hud::ItemPanel head;
    head.tipo = Hud::ItemPanel::Seccion, head.talCual = true, head.icon = sec, head.letter = S::info(sec).key;
    head.rotulo = sectionName(sec);
    int count = 0;
    bool danger = false;
    for (const SettingsNotice &nt : g_settingsNotices)
      if (nt.section == sec) count++, danger = danger || nt.danger;
    if (count > 0) {
      head.pastilla = danger ? "!" : std::to_string(count), head.peligro = danger;
      for (const SettingsNotice &nt : g_settingsNotices)
        if (nt.section == sec) {
          head.nota = nt.text;
          break;
        }
    }
    if (page) {
      // A category with its own tab stands alone, and the others offer
      // only those still in Ajustes.
      if (sec != open && (pinnedtabs::pinned(pins, pinOf(sec)) || pinnedtabs::pinned(pins, pinOf(open)))) return;
      st.categoryIndex.push_back({head.letter,0,sec,head.rotulo,count ? (danger ? 2 : 1) : 0});
      if (sec != open) return;
      st.settingsHere = head.letter;
    }
    if (!st.dashboardChild) {
      if (!count) head.nota = sectionState(sec, st, v, juegos, act);
      st.items.push_back(std::move(head));
      ids.push_back(std::string("ajustes:seccion:") + S::info(sec).key);
    } else {
      st.settingsHere = S::info(sec).key;
      if (count > 0) {
        head.tipo = Hud::ItemPanel::Nota;
        head.rotulo = head.nota;
        head.nota.clear();
        head.letter.clear();
        st.items.push_back(std::move(head));
        ids.emplace_back();
      }
    }
    if (!S::ownPage(sec)) {
      Hud::ItemPanel b;
      b.tipo = Hud::ItemPanel::Boton, b.rotulo = idioma::tr("Se ajusta en su propia página"), b.valorTexto = idioma::tr("Abrir"), b.valor = true;
      st.items.push_back(std::move(b));
      ids.push_back(std::string("ajustes:abrir:") + S::info(sec).key);
      return;
    }
    (void)asTab;
    std::vector<size_t> advanced;
    for (size_t k = 0; k < all.size(); k++) {
      if (of[k] < 0 || (of[k] & 0xFF) != sec) continue;
      if (st.dashboardChild && all[k].tipo == Hud::ItemPanel::Seccion && !all[k].plegable &&
          (all[k].rotulo == sectionName(sec) || (sec == S::Interface && all[k].rotulo == idioma::tr("INTERFAZ")))) continue;
      if (of[k] & kAdvanced) {
        advanced.push_back(k);
        continue;
      }
      st.items.push_back(std::move(all[k]));
      ids.push_back(allIds[k]);
    }
    int counted = 0;
    for (size_t k : advanced)
      if (all[k].tipo != Hud::ItemPanel::Nota && all[k].tipo != Hud::ItemPanel::Seccion) counted++;
    if (counted == 0) return;
    const std::string fold = std::string("adv-") + S::info(sec).key;
    Hud::ItemPanel f;
    f.tipo = Hud::ItemPanel::Seccion, f.rotulo = idioma::tr("Avanzado"), f.talCual = true, f.plegable = true;
    f.nota = counted == 1 ? std::string(idioma::tr("1 opción")) : idioma::trf("{} opciones", {std::to_string(counted)});
    f.valor = seccionesAbiertas().count(fold) > 0;
    st.items.push_back(f);
    ids.push_back("plegar:" + fold);
    if (!f.valor) return;
    for (size_t k : advanced) {
      st.items.push_back(std::move(all[k]));
      ids.push_back(allIds[k]);
    }
  };
  if (only >= 0) {
    emitSection(only, true);
    fillTrace("section tab");
    return;
  }
  /* (3.1) only the categories of the list: those with a page of their own are tiles on the home, not stops of the list or its index */
  for (int sec : shown)
    if (S::ownPage(sec)) emitSection(sec, false);
  fillTrace("sections laid");
}

/* a tile, a chip of the strip or an icon of the title's strip: its section. Efectos, neural rendering and Juegos e integraciones open
   their own pages (the way back of Efectos says «Ajustes»); neural rendering not installed opens Complementos, where it is installed */
static bool settingsOpenSection(int sec) {
  if (sec < 0) {
    g_settingsSection.clear();
    return true;
  }
  if (sec == S::Neural && !neuralHere()) sec = S::Plugins;
  if (S::ownPage(sec)) {
    // Pinned as a tab: it opens there, as Ajustes no longer lists it.
    const std::string key = std::string("ajustes:") + S::info(sec).key;
    if (pinnedtabs::pinned(pinnedNow(), key) && pinnedtabs::tabOf(key) >= 0) {
      g_settingsJump.clear();
      g_pestanaPedida = pinnedtabs::tabOf(key);
      return true;
    }
    g_settingsSection = S::info(sec).key;
    g_pestanaPedida = 3;   /* (3.0.44) from another tab too (the 3D one's pointer to the posture) */
    return true;
  }
  if (sec == S::Games) {
    g_pestanaPedida = 2;
    return true;
  }
  efectosDe(g_sobreVideo ? std::string(efectos::kVideos) : !g_juegoDelPanel.empty() ? g_juegoDelPanel : std::string(efectos::kDesktop));
  g_efectosTab = sec == S::Neural ? 1 : 0;
  g_pestanaPedida = 5;
  return true;
}

bool answersCame() {
  bool cards = false;
  {
    NvidiaCards &n = nvidiaCardsState();
    const std::lock_guard<std::mutex> lock(n.m);
    cards = n.came, n.came = false;
  }
  return pluginupdates::removalsWarmed() || cards;
}
void settingsSection(const std::string &key) { g_settingsSection = g_settingsJump = key; }
void efectosSubTab(int which) { g_efectosTab = which == 1 ? 1 : 0; }
const std::string &settingsSection() { return g_settingsSection; }

/* (3.0.56) a section of Ajustes' own asked for: to the top of its list once filled (neural rendering not installed: Complementos) */
static bool settingsOpenAndJump(int sec) {
  const int own = sec == S::Neural && !neuralHere() ? S::Plugins : sec;
  if (S::ownPage(own)) g_settingsJump = S::info(own).key;
  return settingsOpenSection(sec);
}

static std::vector<pinnedtabs::Tab> layoutTabs(const std::vector<std::string> &pins);

static bool editTabs(const std::function<bool(pinnedtabs::Layout &)> &edit, std::string *notice = nullptr) {
  std::string error;
  const bool saved = updateTabLayout(factoryTabPins(), edit, &error);
  if (notice && !error.empty()) *notice = idioma::trf("No se pudo guardar: {}", {error});
  return saved;
}
void unpinTab(int tab, std::string *aviso) {
  const std::string key = pinnedtabs::keyOf(tab);
  if (key.empty()) return;  /* plugin pages and the controller are never pins */
  const bool saved = editTabs([&](pinnedtabs::Layout &layout) {
    auto pins = pinsOf(layout, true);
    if (!pinnedtabs::pinned(pins, key) || !pinnedtabs::toggle(pins, key)) {
      if (aviso) *aviso = idioma::tr("Esa no se puede quitar");
      return false;
    }
    layout.pins = std::move(pins);
    layout.remove(key);
    return true;
  }, aviso);
  if (saved && aviso) *aviso = idioma::tr("Quitada de las pestañas: vuelve a Ajustes");
}
bool pinTabAt(const std::string &keyAsSaved, int beforeTab, std::string *aviso, int band) {
  const std::string key = pinnedtabs::current(keyAsSaved);
  const bool saved = editTabs([&](pinnedtabs::Layout &layout) {
    auto pins = pinsOf(layout, true);
    const auto tabs = layoutTabs(pins);
    const auto before = pinnedtabs::keyFor(tabs, beforeTab);
    const auto at = std::find(pins.begin(), pins.end(), before);
    if (!pinnedtabs::pinAt(pins, key, int(at - pins.begin()))) {
      if (aviso) *aviso = idioma::tr(pinnedtabs::full(pins) ? "No caben más pestañas: quita una antes" : "Esa ya está en las pestañas");
      return false;
    }
    if (layout.split()) {
      const auto primary = pinnedtabs::Side(tabsSide());
      if (band != -1 && !pinnedtabs::acceptsSide(band, primary)) return false;
      layout.include(tabs);
      layout.place(key, band == -1 ? layout.bandOf(before) : pinnedtabs::bandAt(pinnedtabs::Side(band)), before, primary);
    }
    layout.pins = std::move(pins);
    return true;
  }, aviso);
  if (saved && aviso) *aviso = idioma::tr("Fijada como pestaña: sale de Ajustes hasta que la quites");
  return saved;
}
bool moveTabToBand(int tab, int side, int beforeTab) {
  return editTabs([&](pinnedtabs::Layout &layout) {
    return layout.moveTab(layoutTabs(pinsOf(layout)), tab, side, beforeTab, pinnedtabs::Side(tabsSide()));
  });
}
void movePinnedTab(int fromTab, int toTab) {
  editTabs([&](pinnedtabs::Layout &layout) {
    if (layout.split()) return false;
    auto pins = pinsOf(layout);
    const auto f = std::find(pins.begin(), pins.end(), pinnedtabs::keyOf(fromTab)), t = std::find(pins.begin(), pins.end(), pinnedtabs::keyOf(toTab));
    if (f == pins.end() || t == pins.end() || f == t) return false;
    pinnedtabs::move(pins, int(f - pins.begin()), int(t - pins.begin()));
    layout.pins = std::move(pins);
    return true;
  });
}

static bool aplicarAjustes(const std::string &que, int sub, const std::vector<Juego> &juegos, std::string *aviso, bool *cerrar) {
  if (que.rfind("abrir:", 0) == 0) {
    const int sec = S::byKey(que.substr(6));
    return settingsOpenAndJump(sec);   // A pinned section opens in its tab.
  }
  if (que.rfind("tab:", 0) == 0) {   /* (3.1) a page out of the row: to it */
    const std::string key = que.substr(4);
    if (pinnedtabs::tabOf(key) < 0) return false;
    g_pestanaPedida = pinnedtabs::tabOf(key);
    return true;
  }
  if (que == "pestanas_fabrica") {   /* (3.1) */
    if (!editTabs([](pinnedtabs::Layout &layout) { layout = {}; return true; }, aviso)) return false;
    setTabsSide((int)pinnedtabs::kFactorySide);
    if (aviso) *aviso = idioma::tr("Las pestañas vuelven a ser las de fábrica");
    return true;
  }
  if (que == "inicio") return settingsOpenSection(-1);
  if (que.rfind("ir:", 0) == 0) {   /* (3.0.40) a first step: to that tab */
    g_pestanaPedida = std::atoi(que.c_str() + 3);
    return true;
  }
  if (que == "juego") {   /* (3.1) the game under the panel: its page, in Integraciones */
    if (g_juegoDelPanel.empty()) return false;
    integracionesDe(g_juegoDelPanel);
    g_pestanaPedida = 2;
    return true;
  }
  if (que == "pasos_ocultar") {   /* (3.0.40) «Primeros pasos» put away for good */
    if (FILE *f = std::fopen(firstStepsHiddenPath().c_str(), "we")) std::fclose(f);
    return true;
  }
  if (que == "avisos") {
    if (sub == 100) return aplicar("actualizar", 0, 0.0f, true, juegos, aviso, cerrar);
    if (sub >= 0 && (size_t)sub < g_settingsNotices.size()) return settingsOpenAndJump(g_settingsNotices[(size_t)sub].section);
    return false;
  }
  return false;
}

struct HubCtx {
  Hud::State &st;
  const Valores &v;
  const std::vector<Juego> &juegos;
  std::vector<std::string> &ids;
};
static hubpages::Registry<HubCtx> &hubPages() {
  static hubpages::Registry<HubCtx> reg = [] {
    hubpages::Registry<HubCtx> r;
    using P = hubpages::Page<HubCtx>;
    auto title = [](const char *t) { return [t](const HubCtx &) { return std::string(idioma::tr(t)); }; };
    /* 0: the main one, which the logo and the program's name open (no title of its own) */
    /* (3.1) no longer a tab of its own: its rows head Ajustes' «Pantalla y 3D», whose tab says «3D» */
    r.add(P{0, panellayout::tabName(0), [](const HubCtx &) { return std::string(); },
            [](const HubCtx &c) { return idioma::trf("Relieve x{}", {conDecimal(c.v.relieve, 2)}); }, nullptr,
            [](HubCtx &c) { threeDRows(c.st, c.v, c.juegos, c.ids); }, ""});
    r.add(P{1, panellayout::tabName(1), title("Juegos"),
            [](const HubCtx &c) {
              if (c.st.catalogPending) return std::string(idioma::tr("Actualizando…"));
              return c.juegos.size() == 1 ? std::string(idioma::tr("1 juego")) : idioma::trf("{} juegos", {std::to_string(c.juegos.size())});
            },
            nullptr, [](HubCtx &c) { gamesRows(c.st, c.v, c.juegos, c.ids); }, ""});
    /* 2: Integraciones; (v1.18) over a video, in its place, the videos' upscaling (Rodolfo: «en videos se puede mostrar una seccion de
       upscaling en lugar de integraciones?») */
    r.add(P{2, panellayout::tabName(2), [](const HubCtx &) { return std::string(idioma::tr(g_sobreVideo ? "Reescalado" : "Integraciones")); },
            [](const HubCtx &c) {
              if (c.st.catalogPending) return std::string(idioma::tr("Actualizando…"));
              const integ::Estado ie = integ::cargar();
              int conLoSuyo = 0;
              for (const Juego &j : c.juegos) {
                const auto it = ie.juegos.find(j.id);
                if (it != ie.juegos.end() && (!it->second.propios.empty() || it->second.propia)) conLoSuyo++;
              }
              return conLoSuyo == 0 ? std::string(idioma::tr("Todos igual")) : idioma::trf("{} con lo suyo", {std::to_string(conLoSuyo)});
            },
            nullptr,
            [](HubCtx &c) {
              if (g_sobreVideo) {
                filasReescalado(c.st, c.ids);   /* (v1.18) over a video: its upscaling */
                youtubeRows(c.st, c.ids);
              } else {
                filasIntegraciones(c.st, c.juegos, c.ids);   /* (v1.15) Steam's launch options */
              }
            },
            ""});
    r.add(P{3, panellayout::tabName(3), title("Ajustes"),
            [](const HubCtx &c) {
              return c.st.actualizacion.empty() ? std::string(c.st.productName()) + " " + ODYSSEYVK_VERSION : idioma::trf("Hay la {}", {c.st.actualizacion});
            },
            nullptr, [](HubCtx &c) { settingsRows(c.st, c.v, c.juegos, c.ids); }, ""});
    /* 4: FG, gone into Ajustes › Fluidez (3.0.56): never shown; whatever asks for it opens Ajustes' list there (llenar) */
    r.add(P{4, panellayout::tabName(4), [](const HubCtx &) { return std::string(); }, nullptr, [](const HubCtx &) { return false; },
            [](HubCtx &) {}, ""});
    r.add(P{5, panellayout::tabName(5), title("Efectos"),
            [](const HubCtx &) {
              const bool any = efectos::cargar("").algoQueAplicar();
              return std::string(idioma::tr(any ? "Encendidos" : "Apagados"));
            }, nullptr,
            [](HubCtx &c) { filasEfectos(c.st, c.ids, c.juegos); }, ""});
    /* 6: (v1.96) the wallpapers: only on the desktop and where Plasma takes them; (1.98) and once they are turned on in Ajustes. Rodolfo:
       «que la pestaña de wallpapers solo aparezca al activarlos» */
    r.add(P{6, panellayout::tabName(6),
            [](const HubCtx &c) {
              return c.st.onDesktop && !c.st.pantallas.empty() && c.v.fondos && desktopCan() ? std::string(idioma::tr("Fondos")) : std::string();
            },
            [](const HubCtx &c) { return std::string(idioma::tr(wallpaperHere(c.st).on ? "Encendido" : "Apagado")); },
            [](const HubCtx &c) { return c.v.fondos && desktopCan(); }, [](HubCtx &c) { wallpaperRows(c.st, c.ids); }, ""});
    /* 7: Gamepad. One of Ajustes' tiles, and a tab once it is taken to the row; no note */
    r.add(P{panellayout::kGamepadTab, panellayout::tabName(panellayout::kGamepadTab),
            [](const HubCtx &) { return std::string(idioma::tr("Mando")); }, nullptr, nullptr,
            [](HubCtx &c) { gamepadRows(c.st, c.v, c.ids); }, ""});

    /* (3.1) each of Ajustes' own sections, as a tab when it is pinned (pinned_tabs.h): the same rows, alone, not a copy */
    for (int sec = 0; sec < S::kCount; sec++)
      if (S::ownPage(sec))
        r.add(P{pinnedtabs::kSectionTab + sec, std::string("ajustes:") + S::info(sec).key,
                [sec](const HubCtx &c) {
                  return std::string(idioma::tr(sec != S::Display ? S::info(sec).name : c.st.sin3D ? "Pantalla" : "3D"));   /* (3.1) the old 3D tab */
                }, nullptr, nullptr,
                [sec](HubCtx &c) {
                  g_onlySection = sec;
                  settingsRows(c.st, c.v, c.juegos, c.ids);
                  g_onlySection = -1;
                }, ""});
    // The quick button uses the same installation check and target as the old Neural shortcut.
    r.add(P{pinnedtabs::kSectionTab + S::Neural, std::string("ajustes:neural"),
            [](const HubCtx &) { return neuralHere() ? std::string(idioma::tr("Renderizado neuronal")) : std::string(); }, nullptr, nullptr,
            [](HubCtx &c) { filasEfectos(c.st, c.ids, c.juegos); }, ""});
    return r;
  }();
  return reg;
}

/* Use the complete membership for edits, including pins hidden on this monitor. Plugin numbers depend on discovery
   order, so the file identifies a page by its plugin and page ID. */
static std::vector<pinnedtabs::Tab> layoutTabs(const std::vector<std::string> &pins) {
  std::vector<pinnedtabs::Tab> tabs;
  for (const std::string &key : pins) tabs.push_back({pinnedtabs::tabOf(key), key});
  for (const auto &page : hubPages().pages())
    if (!page.plugin.empty()) tabs.push_back({page.tab, "plugin:" + page.key});
  return tabs;
}

/* (2.8.0) what the hub knows of where it is, for plugins: their manifests' `requires` and `display`, and their pages' `applies` */
static plugins::Facts pluginFacts(const Hud::State &st) {
  plugins::Facts f;
  f.monitor3d = !st.sin3D;
  f.desktop = plugins::desktopId();
  f.wayland = std::getenv("WAYLAND_DISPLAY") != nullptr;
  f.layer = plugins::layerWithEnv("ODYSSEYVK");
  f.nvidia = ::access("/proc/driver/nvidia/version", F_OK) == 0;
  f.rtx40 = plugins::neuralCardHere();   /* (3.0.12) the neural plugin's cards */
  return f;
}
/* the installed plugins' pages, into the registry once, after the built-in ones; their tab numbers follow in the order */
static void pluginPages(const Hud::State &st) {
  static bool done = false;
  if (done) return;
  done = true;
  pluginpanel::open(pluginFacts(st));
  for (auto &p : pluginpanel::loaded())
    for (uint32_t k = 0; k < p->module->page_count; k++) {
      pluginpanel::Loaded *mod = p.get();
      const ShpPage page = p->module->pages[k];
      hubpages::Page<HubCtx> pg;
      pg.tab = hubPages().nextTab(panellayout::kTabsThereAre), pg.plugin = p->id;
      pg.key = page.id && *page.id ? p->id + ":" + page.id : p->id + "#" + std::to_string(k);
      pg.title = [mod, k, page](const HubCtx &c) {
        ShpPlace place{};
        place.struct_size = sizeof place, place.monitor_3d = !c.st.sin3D, place.on_desktop = c.st.onDesktop;
        const auto desktop = plugins::desktopId();
        place.over_video = g_sobreVideo, place.over_game = !g_juegoDelPanel.empty(), place.desktop = desktop.c_str(), place.language = "", place.screen_key = "";
        if ((page.flags & SHP_PAGE_DESKTOP_ONLY) && !c.st.onDesktop) return std::string();
        return pluginpanel::applies(*mod, k, place) ? std::string(pluginpanel::hostTr(mod, page.title)) : std::string();
      };
      pg.note = [mod, k](const HubCtx &) { return pluginpanel::note(*mod, k); };
      pg.rows = [mod, k](HubCtx &c) { pluginpanel::rows(*mod, k, c.st.items, c.ids); };
      hubPages().add(std::move(pg));
    }
}

static void llenarFilas(Hud::State &st, const Valores &v, const std::vector<Juego> &juegos, std::vector<std::string> &ids) {
  pluginPages(st);
  /* (3.1) a pinned category of Ajustes' list is a shortcut, not a page apart (Rodolfo: «mete Pantalla y 3D a la lista»): its tab opens the
     one list at that section, which keeps its rows; the tab shows lit while its section is the one in sight (vkui.cpp). The old 3D tab (0),
     asked for by a link, `--tab 0` or the place the panel opens on, is «Pantalla y 3D» there too */
  if (st.pestana == 0) st.pestana = pinnedtabs::kSectionTab + S::Display;
  /* (3.2.10) the neural rendering tab: Efectos (of what is in front) on its neural page */
  if (st.pestana == pinnedtabs::kSectionTab + S::Neural) {
    efectosDe(g_sobreVideo ? std::string(efectos::kVideos) : !g_juegoDelPanel.empty() ? g_juegoDelPanel : std::string(efectos::kDesktop));
    g_efectosTab = 1;
    st.pestana = 5;
  }
  if (st.pestana >= pinnedtabs::kSectionTab && st.pestana < pinnedtabs::kSectionTab + S::kCount) {
    const int sec = st.pestana - pinnedtabs::kSectionTab;
    g_settingsSection = g_settingsJump = S::info(sec).key;
    st.pestana = 3;
  }
  st.reportPage = st.pestana == 3 && g_informe;   /* (3.0.56) the report's page: its own way back, over Ajustes' list */
  st.pieParametro.clear(), st.pieInterruptor = false;   /* (v1.14) the footer's Steam parameter: only in the Juegos tab */
  st.pieEsperaOn = false;   /* (3.1) and the covers' wait */
  st.pieCopiado = false;
  /* experimental branch: the first one (0) is not a lozenge, the logo and the program's name open it; the Rendimiento one
     (2) is no longer shown (its rows go in 3); 3, formerly «Programa», is called «Ajustes». With an empty name the others
     keep their number. */
  /* (v1.15) 2, the Rendimiento one no longer shown, is now Integraciones: it stays between Juegos and Ajustes */
  HubCtx ctx{st, v, juegos, ids};
  st.pestanas = hubPages().titles(ctx);   /* (2.8.0) from the page registry (hubPages) */
  /* (2.2) Efectos and Fondos are pages opened by a button beside a tab's title, not tabs (Hud::State::pageButtons): Efectos from Juegos, and
     over a video, where Juegos is in grey, from 3D and from Reescalado; Fondos, where it can be, from 3D and from Ajustes */
  st.pageButtons.clear();
  if (g_sobreVideo) st.pageButtons.push_back({0, 5}), st.pageButtons.push_back({2, 5});
  else st.pageButtons.push_back({1, 5});
  /* (2.7.5) on the desktop (no game nor video in front) also from 3D, the main tab: it opens the desktop's own (Rodolfo: «el menú de Efectos no
     es accesible en el menú principal, solo en la rueda del gamepad») */
  if (!g_sobreVideo && g_juegoDelPanel.empty()) st.pageButtons.insert(st.pageButtons.begin(), {0, 5});
  if (!st.pestanas[6].empty()) st.pageButtons.push_back({0, 6}), st.pageButtons.push_back({3, 6});
  st.sinRedPanel = v.expSinRed == "si" || v.expSinRed == "suelo" || v.expSinRed == "imagen";
  /* (v1.59) over a game left in the OEM mode, its purple */
  st.oemPanel = !depthGameKey().empty() && depthmem::modeOf(depthGameKey()) == "oem";
  if (std::getenv("ODYSSEYVK_HUD_OEM")) st.oemPanel = true;
  st.neuralPassEditor = false;
  st.steamCheckLabel.clear();
  st.items.clear();
  ids.clear();
  auto pon = [&](Hud::ItemPanel it, const std::string &id) {
    st.items.push_back(std::move(it));
    ids.push_back(id);
  };
  /* the button next to the cross: what is known of the version on GitHub */
  const Actualizacion act = estadoActualizacion();
  st.actualizacion = act.pendiente ? act.remota : std::string();
  st.alDia = act.alDia;
  /* (v1.16) the tiles of the vkDaedalus-style panel: below the large ones (the tabs), what each one has; at the sides, the
     switches touched most, the version and the language */
  {
    st.pestanasNota = hubPages().notes(ctx);   /* (2.8.0) each page's own (hubPages) */
    /* (v1.90) something was changed from Steam: the tab says so without hovering it */
    st.pestanasAviso.assign(st.pestanas.size(), false);
    const size_t n = g_sobreVideo ? 0 : displayCount(st,juegos,false);
    if (n > 0) {
      st.pestanasNota[2] = n == 1 ? std::string(idioma::tr("1 cambio en Steam")) : idioma::trf("{} cambios en Steam", {std::to_string(n)});
      st.pestanasAviso[2] = true;
    }
    /* (2.6.20) KWin composites on the other card: Ajustes says so without opening it (the update keeps its place) */
    if (kwinCardNotice().otherCard && st.actualizacion.empty() && st.pestanasNota.size() > 3) {
      st.pestanasNota[3] = idioma::tr("KWin en la otra tarjeta");
      st.pestanasAviso[3] = true;
    }
    auto onOff = [](bool b) { return std::string(idioma::tr(b ? "Encendido" : "Apagado")); };
    /* (v1.18) over a video, in the place of Integraciones (the games' Steam line: no use there) goes the videos' upscaling.
       Rodolfo: «en videos se puede mostrar una seccion de upscaling en lugar de integraciones?» */
    if (g_sobreVideo && st.pestanas.size() > 2 && st.pestanasNota.size() > 2) {   /* (2.8.0) its title: hubPages */
      st.pestanasNota[2] = onOff(reescala::deServeConf(ajuste::leerServeConf()).puesto);
    }
    st.teselas = {
        /* (v1.79) with their short names, as they go in a row (Rodolfo: «sería como profundidad, HUD, cabeza, versión, idioma y FPS monitor») */
        /* (3.1) no depth button here any more (Rodolfo asked to remove it): its one place is Ajustes › Pantalla y 3D's
           «Modo de profundidad» */
        /* (3.1.2) no HUD button either (Rodolfo: «por defecto y sin botón, el botón va a ajustes»): the flat HUD is on by default and
           its one place is the row of Ajustes (Pantalla y 3D): the flat HUD of the game */
        {"rastreo", idioma::tr("Cabeza"), onOff(v.rastreo), v.rastreo, 3},
        {"fps_juego", idioma::tr("Monitor de FPS"), onOff(v.fpsJuego), v.fpsJuego, 4},
        /* (3.0.44) no «Versión» tile any more (Rodolfo: «the bottom update button should not be necessary»): the version and the
           update live in Ajustes › Programa, and a new one comes up in Ajustes' notice strip */
        {"menu_idioma", idioma::tr("Idioma"), idioma::nombre(idioma::actual()), false, 6}};
    /* (v1.18) on a screen without 3D, the 3D ones do not come out (Rodolfo: «quita del modo 2d los ajustes 3d»; before,
       they went off) and in their place goes ShaderHub's performance mode's (shaderhub.h): four are left, two on each
       side */
    if (st.sin3D) {
      st.teselas.erase(std::remove_if(st.teselas.begin(), st.teselas.end(),
                                      [](const Hud::State::Tesela &t) {
                                        return t.id == "profundidad_dlss" || t.id == "hud_plano" || t.id == "hud_exclude_small" || t.id == "rastreo";
                                      }),
                       st.teselas.end());
      const bool rd = shaderhub::rendimiento();
      st.teselas.insert(st.teselas.begin(),
                        Hud::State::Tesela{"shaderhub_rendimiento", idioma::tr("Rendimiento"),
                                           rd ? idioma::tr(shaderhub::kDepthConverter ? "Profundidad de la imagen" : "Sin profundidad") : onOff(false), rd, 9});
    }
    /* (v1.79) in the order they were dragged to */
    {
      std::vector<std::string> seen;
      for (const Hud::State::Tesela &t : st.teselas) seen.push_back(t.id);
      const std::vector<std::string> order = panellayout::ordered(seen, optionsOrder());
      std::stable_sort(st.teselas.begin(), st.teselas.end(), [&](const Hud::State::Tesela &a, const Hud::State::Tesela &b) {
        return std::find(order.begin(), order.end(), a.id) < std::find(order.begin(), order.end(), b.id);
      });
    }
    for (Hud::State::Tesela &t : st.teselas)
      if (t.id == "fps_juego") {
        t.menu = true;
        if (g_sobreVideo) {
          const auto conf = ajuste::leerServeConf();
          const auto video = conf.find("fps_video");
          t.puesta = video != conf.end() && video->second == "si";
          t.valor = onOff(t.puesta);
        }
        const size_t n = monitorElegido().size();
        if (t.puesta && n > 0) t.valor = idioma::trf("{} · {} más", {t.valor, std::to_string(n)});
      }
  }
  /* (v1.82) the HDR test: its question, in the left column */
  if (st.hdrTest && st.marco) {
    Hud::ItemPanel head;
    head.tipo = Hud::ItemPanel::Seccion, head.rotulo = idioma::tr("Prueba del HDR"), head.talCual = true;
    pon(head, "");
    for (const std::string &line : {std::string(idioma::tr("Cierra un ojo, sin taparlo con la mano.")), std::string(idioma::tr("Verás un renglón azul y otro oscuro.")),
                                    std::string(idioma::tr("Mira el oscuro: ¿qué lado se ve rosado o rojizo?"))}) {
      Hud::ItemPanel n;
      n.tipo = Hud::ItemPanel::Info, n.rotulo = line;
      pon(n, "");
    }
    auto answer = [&](const char *label, const char *button, const char *id) {
      Hud::ItemPanel b;
      b.tipo = Hud::ItemPanel::Boton, b.rotulo = label, b.valorTexto = button, b.valor = true;
      pon(b, id);
    };
    answer(idioma::tr("Solo el lado 1"), idioma::tr("Elegir"), "hdr_test:si");
    answer(idioma::tr("Los dos, o ninguno"), idioma::tr("Elegir"), "hdr_test:no");
    answer(idioma::tr("No lo veo claro"), idioma::tr("Salir"), "hdr_test:salir");
    return;
  }
  /* (v1.16) the debug view: only the two network lists, in the left column (vkui.cpp) */
  if (st.depuracion && st.marco) {
    filasDeLaRed(st, v, ids);
    return;
  }
  if (st.pestana == 3 && g_informe) {   /* (v1.18) the bug report's page, instead of Ajustes */
    filasInforme(st, ids);
    return;
  }
  if (st.pestana != 3 && st.pestana != 6) hideSaver();   /* (1.98) its preview is of that tab (Ajustes never hid it) */
  /* (2.8.0) the rows of the tab in sight, from the page registry; one not available (Fondos switched off) shows Juegos' */
  hubPages().fill(st.pestana, 1, ctx);
}

/* (v1.16) in the vkDaedalus-style panel the side tiles already carry DLSS's depth, the HUD, the head tracking, the FPS box,
   the version and the language: their rows leave the list (Rodolfo: «quita las opciones que ya tengan boton de ajustes, no
   repitas opciones»), and with them the label of a section left with nothing below. In the earlier panel, without tiles,
   they stay */
static void llenarSinArrastre(Hud::State &st, const Valores &v, const std::vector<Juego> &juegos, std::vector<std::string> &ids);

/* (v1.16, from Noa3's PR #1) the list is remade (in Ajustes, every second, because of the performance data) even if a
   slider is being dragged: the one held is kept, by its id (if rows come out or go above, it changes place) and with the
   knob where it is. Before, it went back to the saved one half way through the drag */
/* (2.7.5) once per loop of the panel: the plugin's models program, while a job is running.
   True when what the rows show changed; `notice` then holds the end of a job, if one ended */
bool neuralModelsTick(bool onNeuralTab, std::string *notice) {
  /* (3.2) no «MODELOS» list on the neural pages any more: the list is read once on the neural tab, and while Complementos' neural card
     shows its models; a job that runs is followed */
  /* read once on the neural tab (the «Modelo» row greys what the plugin refuses), and while the neural plugin's card shows its models */
  const bool changed = neuralmodels::tick((onNeuralTab && !neuralmodels::state().loaded) || g_modelsShown);
  neuralmodels::Result r;
  bool told = false;
  while (neuralmodels::takeDone(&r)) {
    const std::string name = !r.imported.empty() ? r.imported : !r.removed.empty() ? r.removed : r.subject.substr(r.subject.rfind('/') == std::string::npos ? 0 : r.subject.rfind('/') + 1);
    if (notice) {
      if (!r.ok) *notice = idioma::trf("no se pudo: {}", {r.error});
      else *notice = r.what == "import" ? idioma::trf("modelo «{}» importado", {name}) : r.what == "download" ? idioma::trf("modelo «{}» descargado", {name})
                                                                                                       : idioma::trf("modelo «{}» borrado", {name});
    }
    if (r.what == "download") g_modelOutcome[r.subject] = r.ok ? std::string() : r.error;   /* (2.7.7) its row says it */
    std::printf("[neural-models] %s %s: %s\n", r.what.c_str(), r.subject.c_str(), r.ok ? "done" : r.error.c_str());
    std::fflush(stdout);
    told = true;
  }
  /* (2.7.7) a download running: its row's percentage, once a second */
  static double progressAt = 0.0;
  bool progress = false;
  if (neuralmodels::busy() && neuralmodels::state().job.what == "download") {
    const double t = monotonicSeconds();
    if (t - progressAt >= 1.0 || t < progressAt) progressAt = t, progress = true;
  }
  return changed || told || progress;
}

void llenar(Hud::State &st, const Valores &v, const std::vector<Juego> &juegos, std::vector<std::string> &ids) {
  st.virtualSurface = false;
  st.unifiedGames = false;
  st.categoryIndex.clear();
  st.requestedCategory.clear();
  st.libraryPoster.reset();
  ++st.library.revision;
  st.library.row = -1;
  st.library.actions.clear();
  if (st.pestanaInicio == panellayout::kDesktopHome) st.pestanaInicio = 1;
  if (st.pestana == panellayout::kDesktopHome)
    st.pestana = st.onDesktop ? 1 : 0;
  g_modelsShown = false;   /* (3.2) the rows of this fill say whether the neural card shows its models */
  if (st.pestana != 6) {
    libraryFiles.clear();
    st.sidePreview.clear(), st.sidePreviewName.clear();
  }
  st.edgeScroll = v.correrBorde;   /* (v1.76) */
  /* (v1.77) */
  if (st.pestana != 1 && !st.halves) g_accountPage = -1;
  if (st.pestana != 2 && st.pestana != 1) g_integFromGames = false;
  pantallasAlPanel(st);   /* (v1.18) before anything: it may change the tab */
  g_lensSeen = std::any_of(st.pantallas.begin(), st.pantallas.end(), [](const auto &p) { return p.lens; });
  const pinnedtabs::Layout layout = savedTabLayout();
  st.splitTabBands = layout.split();
  st.tabsSide = tabsSide();
  /* (3.0.56) the FG tab is Ajustes › Fluidez now: `--tab 4`, a remembered start tab, `ODYSSEYVK_HUD_PANEL=4`, all open its list there */
  if (st.pestana == 4) {
    st.pestana = 3;
    g_settingsSection = g_settingsJump = settingssections::info(settingssections::Smoothness).key;
  }
  /* (v1.89) on a wide screen and with nothing in front, Juegos in its half and out of the tabs (panel_layout.h) */
  g_monitorKey = st.monitorKey;
  g_modes = st.modes;   /* (v1.92) */
  {
    const std::string half = gamesHalf(st.monitorKey);
    st.halves = !st.controllerLayout && !st.pad && !st.padPointer && st.pestana != panellayout::kGamepadTab && st.ultrawide && st.onDesktop && st.marco && !st.marcoVentana && half != "pestana";
    st.gamesRight = half == "derecha";
  }
  if (st.halves && st.pestana == 1)
    for (int i : panellayout::tabOrder(tabsOrder()))
      if (i == 2 || i == 3 || (i == 0 && !st.sin3D)) {
        st.pestana = i;
        break;
      }
  st.backTo = !st.halves && ((st.pestana == 2 && g_integFromGames && !g_integJuego.empty()) || (st.pestana == 5 && g_efectosDesdeJuegos && !g_efectosDe.empty())) ? std::string(idioma::tr("Juegos")) : std::string();
  std::string idArrastre;
  float fracArrastre = 0.0f;
  if (st.arrastrando >= 0 && (size_t)st.arrastrando < ids.size() && (size_t)st.arrastrando < st.items.size())
    idArrastre = ids[(size_t)st.arrastrando], fracArrastre = st.items[(size_t)st.arrastrando].frac;
  st.arrastrando = -1;
  llenarSinArrastre(st, v, juegos, ids);
  if (!st.unifiedGames) st.library.close();
  st.games.clear(), st.gamesIds.clear();
  if (st.halves) {   /* Juegos' rows, as if its tab were open; behind the others, as the footer's checkbox is its own */
    std::vector<Hud::ItemPanel> others;
    others.swap(st.items);
    const int tab = st.pestana;
    st.pestana = 1;
    llenarFilas(st, v, juegos, st.gamesIds);
    st.pestana = tab;
    st.games.swap(st.items);
    st.items.swap(others);
  }
  /* Settings has now updated its section mask and the plugins have registered their pages. Filtering this projection
     leaves hidden sections and unplugged plugins at their saved positions for the next screen or session. */
  auto available = layoutTabs(pinsOf(layout));
  available.erase(std::remove_if(available.begin(), available.end(), [&](const pinnedtabs::Tab &tab) {
    const int section = tab.id - pinnedtabs::kSectionTab;
    if (section >= 0 && section < S::kCount && !(g_sectionsShown & (1u << section))) return true;
    return layout.split() && (size_t(tab.id) >= st.pestanas.size() || st.pestanas[size_t(tab.id)].empty());
  }), available.end());
  layout.project(available, pinnedtabs::Side(st.tabsSide), st.ordenPestanas, st.topTabs, st.bottomTabs, st.leftTabs);
  // A category with its own tab is that tab's page. The others lead back to the tiles.
  st.categoryTab = false;
  if (!st.categoryIndex.empty()) {
    const int tab = pinnedtabs::kSectionTab + settingssections::byKey(st.settingsSection);
    for (const auto *band : {&st.ordenPestanas, &st.topTabs, &st.bottomTabs, &st.leftTabs})
      st.categoryTab |= std::find(band->begin(), band->end(), tab) != band->end();
  }
  if (idArrastre.empty()) return;
  for (size_t k = 0; k < st.items.size() && k < ids.size(); k++)
    if (ids[k] == idArrastre && st.items[k].tipo == Hud::ItemPanel::Deslizador) {
      st.arrastrando = (int)k;
      st.items[k].frac = fracArrastre;
      break;
    }
}

static void llenarSinArrastre(Hud::State &st, const Valores &v, const std::vector<Juego> &juegos, std::vector<std::string> &ids) {
  llenarFilas(st, v, juegos, ids);
  if (!st.marco || st.teselas.empty()) return;
  static const char *kEnTesela[] = {"fps_juego", "rastreo", "idioma"};   /* (3.1) the depth's mode is a row again: no tile */   /* (3.0.44) the update's row is Programa's again */
  std::vector<Hud::ItemPanel> items;
  std::vector<std::string> nids;
  items.reserve(st.items.size());
  nids.reserve(ids.size());
  for (size_t k = 0; k < st.items.size() && k < ids.size(); k++) {
    bool fuera = false;
    for (const char *e : kEnTesela) fuera = fuera || ids[k] == e;
    fuera = fuera || (st.sin3D && ids[k] == "shaderhub_rendimiento");   /* (v1.18) on a 2D monitor it goes in its tile */
    // The dashboard has no desktop toolbar. Keep those controls in their own category.
    if (!fuera || st.dashboardChild) items.push_back(std::move(st.items[k])), nids.push_back(std::move(ids[k]));
  }
  /* the section labels without rows below (except the foldable ones, which folded have none) */
  st.items.clear(), ids.clear();
  for (size_t k = 0; k < items.size(); k++) {
    const bool seccion = items[k].tipo == Hud::ItemPanel::Seccion && !items[k].plegable && items[k].letter.empty();   /* (3.0.56) a heading of Ajustes' list stays */
    const bool vacia = k + 1 >= items.size() || items[k + 1].tipo == Hud::ItemPanel::Seccion;
    if (seccion && vacia) continue;
    st.items.push_back(std::move(items[k])), ids.push_back(std::move(nids[k]));
  }
}

const std::string &capturando() { return g_capturando; }
void cancelarCaptura() { g_capturando.clear(); }

namespace {
const atajos::Def *defDe(const std::string &nombre) {
  for (const atajos::Def &d : atajos::lista())
    if (nombre == d.nombre) return &d;
  return nullptr;
}
}  // namespace

bool teclaCapturada(const std::string &combo0, std::string *aviso) {
  const atajos::Def *d = defDe(g_capturando);
  if (!d) return false;
  if (combo0 == "Escape") {
    g_capturando.clear();
    if (aviso) *aviso = idioma::tr("sin cambios");
    return true;
  }
  const std::string combo = atajos::normaliza(combo0);
  if (combo.empty()) return false;
  /* (v1.12) a single key is valid too (Rodolfo: «allow one key being assigned too»). Up to 1.11 it kept waiting: the
     shortcut is global while there is 3D, so that key no longer reaches the video or the game underneath; now it is
     accepted and the footer warns about it */
  const bool suelta = !atajos::tieneModificador(combo);
  for (const auto &par : atajos::combos())
    if (par.second == combo && par.first != d->nombre) {
      if (aviso) *aviso = idioma::trf("{} ya lo usa «{}»", {combo, idioma::tr(defDe(par.first)->texto)});
      return true;
    }
  std::string e;
  /* the default is saved empty: if the default changes one day, the new one is followed */
  if (!ajuste::fijarEnServeConf(std::string("atajo_") + d->clave, combo == d->defecto ? "" : combo, &e)) {
    if (aviso) *aviso = idioma::trf("no se pudo guardar: {}", {e});
    g_capturando.clear();
    return true;
  }
  g_capturando.clear();
  avisarVisor({}, {{"atajos", "recargar"}});
  if (aviso)
    *aviso = idioma::trf(suelta ? "«{}» ahora va con {}: mientras haya 3D, esa tecla ya no llega al vídeo ni al juego"
                                : "«{}» ahora va con {}",
                         {idioma::tr(d->texto), combo});
  return true;
}

bool conflictNotice(std::string &footer) {
  if (g_conflictNotice.empty()) return false;
  footer = g_conflictNotice;
  g_conflictNotice.clear();
  return true;
}
bool updateRecenterNotice(std::string &footer, double now) {
  auto &r = recenterFeedback;
  if (r.notice.empty()) return false;
  if (footer != r.notice) { r = {}; return false; }  // A newer panel action owns the footer.
  if (now < r.nextCheck) return false;
  if (r.ticket.empty()) {
    footer.clear();
    r = {};
    return true;
  }
  r.nextCheck = now + 0.25;
  const auto state = ajuste::leerEstado();
  const auto done = state.find("full3d_recenter_done");
  if (done != state.end() && done->second == r.ticket)
    footer = idioma::tr("Postura centrada");
  else if (now >= r.until)
    footer = idioma::tr("El visor no confirmó el centrado. Mira al centro y vuelve a intentarlo.");
  else return false;
  r.ticket.clear();
  r.notice = footer;
  r.nextCheck = now + 4.0;
  return true;
}

bool aplicar(const std::string &id, int sub, float frac, bool soltado, const std::vector<Juego> &juegos,
             std::string *aviso, bool *cerrar) {
  std::string e;
  auto fija = [&](const std::string &k, const std::string &val) {
    if (ajuste::fijarEnServeConf(k, val, &e)) return true;
    if (aviso) *aviso = idioma::trf("no se pudo guardar: {}", {e});
    return false;
  };
  if (soltado) crashreport::notePanelChange(id, sub);   /* (3.0.56) into the timeline of each running game (Smoke's steps) */
  if (id.rfind("plg:", 0) == 0) return pluginpanel::apply(id, sub, frac, soltado, aviso);   /* (2.8.0) a plugin's row */
  /* (2.8.0) Ajustes › Complementos; Fondos' switch there is the same as «Fondos y salvapantallas» (it shows the system's wallpaper again) */
  if (id == "plugin:toggle:backgrounds") return aplicar("fondos", sub, frac, soltado, juegos, aviso, cerrar);
  if (id.rfind("plugin:updmode:", 0) == 0) return aplicarModoActualizacion(id.substr(15), sub, aviso);   /* (3.0.2) */
  if (id.rfind("plugin:updmode3:", 0) == 0) return aplicarModoActualizacion(id.substr(16), sub == 0 ? 2 : sub == 1 ? 3 : -1, aviso);   /* (3.0.20) Avisar | No buscar */
  if (id.rfind("plugin:card:", 0) == 0) {   /* (3.0.34) a button of a plugin's card: `sub` is its place, g_cardActions says what it does */
    const std::string who = id.substr(12);
    const auto acts = g_cardActions.find(who);
    if (acts == g_cardActions.end() || sub < 0 || (size_t)sub >= acts->second.size()) return false;
    if (acts->second[(size_t)sub] == "more") {
      if (!g_pluginOpen.erase(who)) {
        g_pluginOpen.insert(who);
        if (who == "neural") neuralmodels::opened();   /* (3.2) its models read again (filasModelosComplemento) */
      }
      return true;
    }
    return aplicarComplemento(acts->second[(size_t)sub] + ":" + who, aviso);
  }
  if (id.rfind("plugin:", 0) == 0) return aplicarComplemento(id.substr(7), aviso);
  if (id == "guesthouse:tabs") {
    if ((sub != 0 && sub != 1) || !stores::installed(stores::kGuesthouse)) return false;
    windowsSupport = sub == 1;
    return true;
  }
  if (id == "guesthouse:setup") {
    if (archiveRunning() || !soltado) return false;
    const std::string wizard = versiones::prefijo() + "/bin/spatialhub-windows.pyz";
    const char *args[] = {"python3", "-I", wizard.c_str(), nullptr};
    pid_t child = -1;
    if (::access(wizard.c_str(), R_OK) || ::posix_spawnp(&child, args[0], nullptr, nullptr, (char *const *)args, environ)) {
      if (aviso) *aviso = idioma::tr("No se pudo abrir el asistente. Comprueba Python 3 y PySide6.");
      return false;
    }
    archivePid = child;
    archiveAction = "guesthouse";
    return true;
  }
  if (id.rfind("archive:", 0) == 0) return startArchive(id.substr(8), aviso);
  if (id.rfind("informe:", 0) == 0) return aplicarInforme(id.substr(8), aviso);   /* (v1.18) the bug report */
  if (id.rfind("ajustes:", 0) == 0) return aplicarAjustes(id.substr(8), sub, juegos, aviso, cerrar);   /* (3.0.30) Ajustes' tiles */
  /* (3.0.44) the posture and the calibration: the panel runs them (takeHeadCalibration) */
  if (id == "head:center" || id == "head:calibrate") {
    g_headCalibrationAsked = 2;   /* (3.0.56) one flow: the centre comes first in it */
    return true;
  }
  if (id == "head:factory") {
    std::string key, model, camera;
    headCalibrationTarget(&key, &model, &camera);
    const bool gone = headcal::forget(key, camera);
    if (aviso) *aviso = idioma::tr(gone ? "vuelve la calibración de fábrica" : "no había una calibración tuya");
    return true;
  }
  if (id.rfind("smoke:on:", 0) == 0) {   /* (3.0.30) Smoke's section: that game's feature, tried again (as `spatialhub smoke on`) */
    const std::string rest = id.substr(9);
    const size_t colon = rest.find(':');
    if (colon == std::string::npos) return false;
    const int gone = fguard::forget(fguard::storePath(), rest.substr(0, colon), rest.substr(colon + 1));
    if (aviso) *aviso = idioma::tr(gone > 0 ? "se vuelve a probar la próxima vez que abras el juego" : "ya no estaba apagada");
    return true;
  }
  /* fold or unfold a section of Ajustes: it is noted and the panel is filled in again */
  if (id.rfind("plegar:", 0) == 0) {
    std::set<std::string> &ab = seccionesAbiertas();
    const std::string clave = id.substr(7);
    if (!ab.erase(clave)) {
      ab.insert(clave);
      if (clave == "efx-models") neuralmodels::opened();   /* (2.7.5) opened: the models are read again at the next tick */
    }
    if (FILE *f = std::fopen(rutaAjusteOdyssey("panel-secciones").c_str(), "we")) {
      for (const std::string &c : ab) std::fprintf(f, "%s\n", c.c_str());
      std::fclose(f);
    }
    return true;
  }
  if (id.rfind("integ:", 0) == 0) return aplicarIntegracion(id.substr(6), sub, juegos, aviso);
  if (id == "workshop_notice:copy") {   /* (3.0) the workshop's install command */
    std::string err;
    if (copiarAlPortapapeles("spatialhub plugin install-workshop", &err)) {
      g_workshopCmdCopiedUntil = monotonicSeconds() + 2.5;
      if (aviso) *aviso = idioma::tr("copiado: pégalo en una terminal");
    } else if (aviso) {
      *aviso = idioma::trf("no se pudo copiar ({}): escríbelo a mano", {err});
    }
    return true;
  }
  if (id == "workshop_notice:dismiss") {   /* (3.0) the notice put aside for good; the workshop stays in Complementos */
    if (FILE *f = std::fopen(rutaAjusteOdyssey("workshop-notice-dismissed").c_str(), "we")) std::fclose(f);
    return true;
  }
  if (id == "kwin_card:copy") {   /* (2.6.20) the KWIN_DRM_DEVICES line: copied, never written by SpatialHub */
    const std::string line = kwinCardNotice().line;
    std::string err;
    if (line.empty()) return false;
    if (copiarAlPortapapeles(line, &err)) {
      g_kwinLineCopiedUntil = monotonicSeconds() + 2.5;
      if (aviso) *aviso = idioma::trf("copiada: pégala en {} y vuelve a entrar en la sesión", {compositorcard::kwinEnvFile()});
    } else if (aviso) {
      *aviso = idioma::trf("no se pudo copiar ({}): escríbelo a mano", {err});
    }
    return true;
  }
  if (id.rfind("fg:", 0) == 0) return aplicarFg(id.substr(3), sub, aviso);   /* (v1.18) the FG tab */
  if (id == "fgdef:videos:limit" && sub == 0) return aplicarFg("video_activo", 0, aviso);
  if (id.rfind("fgdef:", 0) == 0) return aplicarFgPorDefecto(id.substr(6), sub, juegos, aviso);   /* (3.0.12) the defaults */
  if (id.rfind("fgw:", 0) == 0) return aplicarFgJuego(id.substr(4), sub, juegos, aviso);   /* (3.0.12) a game's model and Weft's rows */
  if (id.rfind("fgj:", 0) == 0) {   /* (v1.18) a game's MAKO profile, from its Integraciones: «fgj:what:exe» */
    const size_t dos = id.find(':', 4);
    if (dos == std::string::npos) return false;
    /* (v1.25) with gamescope MAKO's frame generation does work (the upscaling does not): with it on that game's line
       carries ENABLE_MAKO (integ::paraLinea), so it has to be brought up to date */
    if (integ::effectsViewerOnly(integ::cargar(), appidOfExe(id.substr(dos + 1)))) return false;
    const bool hecho = aplicarPerfilMako(id.substr(dos + 1), id.substr(4, dos - 4), sub, aviso);
    if (hecho && (id.substr(4, dos - 4) == "puesta" || id.substr(4, dos - 4) == "multiplicador")) integ::aplicar(idsDe(juegos), true);
    return hecho;
  }
  /* (v1.15) a cover's gear: that game's Integraciones */
  /* (v1.18) a cover's effects icon: that game's effects, in their tab */
  if (id.rfind("account:", 0) == 0) {   /* (1.98) Epic, GOG and Amazon: the session and the library (accounts.h) */
    const size_t c = id.find(':', 8);
    const std::string what = c == std::string::npos ? std::string() : id.substr(8, c - 8);
    const int a = c == std::string::npos ? -1 : std::atoi(id.c_str() + c + 1);
    if (a < 0 || a >= accounts::kCount) return false;
    const std::string store = accounts::name(a);
    std::string err;
    if (what == "open") {
      const std::string url = accounts::loginUrl(a, &err);
      if (url.empty()) {
        if (aviso) *aviso = idioma::trf("no se pudo empezar: {}", {err});
        return false;
      }
      const pid_t pid = ::fork();
      if (pid == 0) {
        ::setsid();
        if (::fork() != 0) ::_exit(0);
        const int devNull = ::open("/dev/null", O_RDWR);
        if (devNull >= 0) ::dup2(devNull, 0), ::dup2(devNull, 1), ::dup2(devNull, 2);
        ::execlp("xdg-open", "xdg-open", url.c_str(), (char *)nullptr);
        ::_exit(127);
      }
      if (pid > 0) {
        int stt = 0;
        ::waitpid(pid, &stt, 0);
      }
      if (aviso) *aviso = idioma::trf("abierta la página de {} en tu navegador", {store});
      return true;
    }
    if (what == "refresh") {
      accounts::startRefresh(a);
      if (aviso) *aviso = idioma::tr("trayendo tu biblioteca…");
      return true;
    }
    if (what == "signout") {
      if (!armReset(id, aviso)) return true;
      const bool ok = accounts::signOut(a, &err);
      if (aviso) *aviso = ok ? idioma::trf("sesión de {} cerrada", {store}) : idioma::trf("no se pudo cerrar: {}", {err});
      return ok;
    }
    return false;
  }
  if (id == "stores:back") {
    g_accountPage = -1;
    return true;
  }
  if (id == "stores:view") {
    const auto counts = installedCounts(juegos);
    std::vector<int> order;
    for (int t=0; t<stores::kCount; ++t)
      if (counts[t]) order.push_back(t);
    if (sub < 0 || sub > int(order.size())) return false;
    const int t = sub == int(order.size()) ? -1 : order[size_t(sub)];
    g_accountPage = -1;
    g_storeView = g_storeView == t ? -1 : t;
    if (aviso) *aviso = g_storeView < 0 ? std::string(idioma::tr("todos los juegos, de todas las tiendas")) : idioma::trf("solo los juegos de {}", {stores::info(t).name});
    return true;
  }
  if (id == "juegos_no_instalados") {   /* (1.98) the not installed ones, unfolded or folded */
    g_seeNotInstalled = !g_seeNotInstalled;
    return true;
  }
  if (id.rfind("uninstall:", 0) == 0) {   /* (1.98) a game of an account, from its page: two clicks */
    const std::string game = id.substr(10);
    if (!armReset("uninstall:" + game, aviso)) return true;
    std::string err, title = game;
    for (const Juego &j : juegos)
      if (j.id == game) title = j.nombre;
    if (!accounts::startInstall(game, title, true, &err)) {
      if (aviso) *aviso = idioma::trf("espera: se está instalando {}", {err});
      return false;
    }
    if (aviso) *aviso = idioma::trf("desinstalando {}…", {title});
    return true;
  }
  if (id == "juegos_ver") {   /* (v1.74) the hidden ones, unfolded or folded */
    g_seeHidden = !g_seeHidden;
    return true;
  }
  if (id.rfind("juego:guesthouse:", 0) == 0 && (sub == 3 || sub == 6)) return false;
  if (id.rfind("juego:", 0) == 0 && sub == 6) {   /* the effects shield */
    const std::string app = id.substr(6);
    if (!isGameEffectTarget(app)) return false;
    if (integ::effectsViewerOnly({}, app)) {
      if (aviso) *aviso = idioma::tr("Escudo activo. Solo se usa el visor. Si el juego ya estaba abierto, reinícialo.");
      return false;
    }
    const bool on = integ::effectsViewerOnly(integ::cargar(), app);
    const std::string before = g_integJuego;
    g_integJuego = app;
    const bool changed = cambiarIntegracion(integ::kEffectsViewerOnlyKey, on ? "0" : "1", juegos, aviso);
    if (changed && !on && aviso) *aviso = idioma::tr("Escudo activo. Solo se usa el visor. Si el juego ya estaba abierto, reinícialo.");
    g_integJuego = before;
    return changed;
  }
  if (id.rfind("juego:", 0) == 0 && sub >= 4) {   /* 4 the eye, 5 the star */
    const bool removeOnly = sub == desktophome::RemoveFavourite;
    if (sub > 5 && !removeOnly) return false;
    const Valores now = leer();
    std::vector<std::string> list = sub == 4 ? now.juegosOcultos : now.juegosFavoritos;
    const std::string app = id.substr(6);
    const auto at = std::find(list.begin(), list.end(), app);
    const bool add = at == list.end();
    if (removeOnly && add) return true;  // Already removed elsewhere. Refresh without toggling it back.
    if (add) list.push_back(app);
    else list.erase(at);
    std::string all, err;
    for (const std::string &one : list) all += (all.empty() ? "" : " ") + one;
    if (!ajuste::fijarEnServeConf(sub == 4 ? "juegos_ocultos" : "juegos_favoritos", all.empty() ? "no" : all, &err)) {
      if (aviso) *aviso = idioma::trf("no se pudo guardar: {}", {err});
      return false;
    }
    if (aviso)
      *aviso = sub == 4 ? idioma::tr(add ? "escondido: está en Ocultos, al final" : "de vuelta en la lista") : idioma::tr(add ? "favorito: está arriba del todo" : "ya no es favorito");
    return true;
  }
  if (id.rfind("juego:", 0) == 0 && sub == 3) {
    g_efectosDe = id.substr(6), g_efectosDesdeJuegos = true;
    g_pestanaPedida = 5;
    return true;
  }
  if (id.rfind("haz:", 0) == 0) return aplicarHaz(id.substr(4), sub, frac, aviso);   /* (v1.18) ShaderBeam */
  const std::vector<std::string> *youtubeValues = nullptr;
  if (id == videoprofile::kStrength) youtubeValues = &youtubeStrengths;
  else if (id == videoprofile::kUpscale) youtubeValues = &youtubeUpscale;
  if (id == videoprofile::kFrames) {   /* (2.7.5) the power button (sub 0), or xN from the second one, which turns it on */
    if (sub >= 4 && fgVideoMasAlto() < 6) {
      if (aviso) *aviso = idioma::tr("MAKO llega a x4: x5 y x6 son de Weft");
      return false;
    }
    const YoutubeFrames now = youtubeFrames(ajuste::leerServeConf());
    const int mult = sub == 0 ? now.mult : std::clamp(sub + 1, 2, fgpacing::kWeftMost);
    const bool on = sub == 0 ? !now.on : true;
    if (!fgmenu::editVideoPower(true, on, mult, &e)) {
      if (aviso) *aviso = idioma::trf("no se pudo guardar: {}", {e});
      return false;
    }
    if (aviso) *aviso = on ? idioma::trf("Generación x{}", {std::to_string(mult)}) : std::string(idioma::tr("Generación apagada"));
    return true;
  }
  if (youtubeValues)
    return sub >= 0 && static_cast<size_t>(sub) < youtubeValues->size() && fija(id, (*youtubeValues)[sub]);
  if (id.rfind("reesc:", 0) == 0) return aplicarReescalado(id.substr(6), sub, frac, aviso);   /* (v1.18) the videos' upscaling */
  if (id.rfind("efx:nf:", 0) == 0) return aplicarNeural(id.substr(7), sub, frac, soltado, aviso);   /* (2.6.22) Neural Forge's settings */
  if (id.rfind("offload_fx:", 0) == 0) {
    auto profile = efectos::cargar({});
    const std::string name = id.substr(std::strlen("offload_fx:"));
    const auto *effect = profile.buscar(name);
    if (!effect || !effect->activo || !setEffectRoute(profile, {}, name, sub, aviso)) return false;
    if (!efectos::guardar({}, profile, &e)) {
      if (aviso) *aviso = idioma::trf("no se pudo guardar: {}", {e});
      return false;
    }
    if (aviso) *aviso = idioma::tr("Se aplica al volver a abrir el juego");
    return true;
  }
  if (id == "offload_game_effects" || id.rfind("efx:donde:", 0) == 0) {
    if (sub != 0 && sub != 1) return false;
    const std::string app = id == "offload_game_effects" ? std::string() : id.substr(10);
    const auto state = integ::cargar();
    if (sub == 1 && integ::effectsViewerOnly(state, app)) {
      if (aviso) *aviso = idioma::tr("El escudo de la portada deja los efectos en el visor.");
      return false;
    }
    auto current = integ::efectivo(state, app);
    if ((current["efectos_juego"] == "1") == (sub == 1)) return false;
    current["efectos_juego"] = "1";
    if (sub == 1 && integ::effectsOf(current).layer == launchdecision::EffectsLayer::None) {
      if (aviso) *aviso = idioma::tr("Hace falta vkDaedalus o vkBasalt instalado.");
      return false;
    }
    const std::string before = g_integJuego;
    g_integJuego = app;
    const bool changed = cambiarIntegracion("efectos_juego", sub == 1 ? "1" : "0", juegos, aviso);
    g_integJuego = before;
    return changed;
  }
  if (id.rfind("efx:", 0) == 0) return aplicarEfectos(id.substr(4), sub, frac, aviso);
  if (id.rfind("juego:", 0) == 0 && sub == 2) {
    g_integJuego = id.substr(6), g_integFromGames = true;
    g_pestanaPedida = 2;
    return true;
  }
  const Valores v = leer();
  if (id == "modo") {
    static const char *kModo[] = {"ask", "conv", "sbs"};
    if (sub < 0 || sub > 2 || !fija("modo", kModo[sub])) return false;
    if (aviso) *aviso = idioma::tr(sub == 0 ? "se preguntará con la tarjeta" : "desde el siguiente vídeo, sin preguntar");
    return true;
  }
  if (id == "dividido_suavizado") {
    static const char *kVal[] = {"si", "auto", "no"};
    static const char *kDice[] = {"los vídeos divididos se suavizan siempre",
                                  "con su propio relieve mientras quepa; suavizado solo si algo sale doble",
                                  "los vídeos divididos se ven siempre con su propio relieve"};
    if (sub < 0 || sub > 2 || !fija(id, kVal[sub])) return false;
    avisarVisor({}, {{"dividido_suavizado", kVal[sub]}});
    if (aviso) *aviso = idioma::tr(kDice[sub]);
    return true;
  }
  if (id == "rastreo" || id == "atajos_globales") {
    const bool ahora = id == "rastreo" ? v.rastreo : v.atajos;
    /* (3.0.56) turning the head tracking off asks for a second click within 4 s. On 2026-12-07 13:40:21 one click on the «Cabeza»
       tile, 2.4 s after the panel opened, wrote `rastreo = no` and restarted Full 3D without a camera: the next calibration only
       said the camera was not open. Turning it on stays one click */
    if (id == "rastreo" && ahora) {
      static double askedAt = -10.0;
      timespec ts{};
      clock_gettime(CLOCK_MONOTONIC, &ts);
      const double now = (double)ts.tv_sec + 1e-9 * (double)ts.tv_nsec;
      if (now - askedAt > 4.0) {
        askedAt = now;
        if (aviso) *aviso = idioma::tr("pulsa otra vez para apagar el seguimiento de la cabeza");
        std::printf("[ajustes] rastreo: turning the head tracking off waits for a second click\n");
        std::fflush(stdout);
        return false;
      }
      askedAt = -10.0;
    }
    if (!fija(id, ahora ? "no" : "si")) return false;
    /* Full 3D mode's viewer is relaunched by the service with the new head setting (serve: g_viewerTracks) */
    const auto hub = ajuste::leerEstadoHub();
    const auto session = hub.find("sesion");
    const bool full3dNow = id == "rastreo" && session != hub.end() && session->second == "full3d";
    if (aviso) *aviso = idioma::tr(full3dNow ? "el modo 3D completo se reinicia para aplicarlo" : "se aplica desde el siguiente vídeo");
    return true;
  }
  if (id == "filtro" || id == "crosstalk_base") {   /* (3.0.6) legacy mode wins over the weave's numbers */
    if (const std::string why = weaveTuningWhy(); !why.empty()) {
      if (aviso) *aviso = why;
      return false;
    }
  }
  if (id == "filtro") {
    const double m = mezclaDe(frac);
    const double pendiente = 1.0 / m;
    avisarVisor({{"filtro", pendiente}}, {});   /* it is seen at once, while dragging too */
    if (!soltado) return false;
    if (!fija(id, conComa(pendiente, 2))) return false;
    if (aviso) *aviso = idioma::trf("el {} % del paso entre las vistas se mezcla", {std::to_string((int)std::lround(m * 100.0))});
    return true;
  }
  if (id == "crosstalk_base") {
    const double val = fantasmaDe(frac);
    avisarVisor({{"crosstalk_base", val}}, {});   /* it is seen at once, while dragging too */
    if (!soltado) return false;
    if (!fija(id, conComa(val, 4))) return false;
    if (aviso) *aviso = idioma::trf("se resta el {} % de la imagen del otro ojo", {conDecimal(val * 100.0, 1)});
    return true;
  }
  if (id == "ver_mezcla") {   /* (v1.18) live: while dragging too */
    const int pct = (int)std::lround(std::max(0.0f, std::min(1.0f, frac)) * 100.0f);
    if (pct == g_verMezcla.value && !soltado) return false;
    g_verMezcla.set(pct);
    if (!ajuste::escribir(std::map<std::string, double>(), std::string(), {{"ver_mezcla", std::to_string(pct)}}, &e)) {
      if (aviso) *aviso = e;
      return false;
    }
    if (aviso && soltado) *aviso = idioma::trf("divisor al {} %", {std::to_string(pct)});
    return true;
  }
  if (id == "depth_blend") {   // live as well: the viewer or the service's flat layer takes it
    const int pct = (int)std::lround(std::clamp(frac, 0.0f, 1.0f) * 100.0f);
    if (pct == g_depthBlend.value && !soltado) return false;
    g_depthBlend.set(pct);
    if (!ajuste::escribir({}, {}, {{"depth_blend", std::to_string(pct)}}, &e)) {
      if (aviso) *aviso = e;
      return false;
    }
    if (aviso && soltado) *aviso = idioma::trf("la imagen sobre el mapa, al {} %", {std::to_string(pct)});
    return true;
  }
  if (id == "relieve") {
    if (!soltado) return false;
    const double val = relieveDe(frac);
    if (!fija(id, conComa(val, 2))) return false;
    if (aviso) *aviso = idioma::trf("fuerza del relieve {} · desde el siguiente vídeo", {conDecimal(val, 2)});
    return true;
  }
  if (id.rfind("atajo:", 0) == 0) {
    const atajos::Def *d = defDe(id.substr(6));
    if (!d) return false;
    if (sub == 1) {   /* the arrow: back to the default */
      g_capturando.clear();
      if (!fija(std::string("atajo_") + d->clave, "")) return false;
      avisarVisor({}, {{"atajos", "recargar"}});
      if (aviso) *aviso = *d->defecto ? idioma::trf("«{}» vuelve a {}", {idioma::tr(d->texto), d->defecto})
                                    : idioma::trf("«{}» se queda sin tecla", {idioma::tr(d->texto)});
      return true;
    }
    if (sub == 3) {   /* (v1.80) the cross: without a key */
      g_capturando.clear();
      if (!fija(std::string("atajo_") + d->clave, "no")) return false;
      avisarVisor({}, {{"atajos", "recargar"}});
      if (aviso) *aviso = idioma::trf("«{}» se queda sin tecla", {idioma::tr(d->texto)});
      return true;
    }
    if (g_capturando == d->nombre) {   /* clicking the same key again: stop waiting */
      g_capturando.clear();
      if (aviso) *aviso = idioma::tr("sin cambios");
      return true;
    }
    g_capturando = d->nombre;
    if (aviso) *aviso = idioma::trf("Pulsa la combinación nueva para «{}» · Esc cancela", {idioma::tr(d->texto)});
    return true;
  }
  if (id == "exp_sin_red") {
    static const char *kVal[] = {"no", "si"};
    if (sub < 0 || sub > 1 || !fija("exp_sin_red", kVal[sub])) return false;
    if (aviso) *aviso = idioma::tr("se aplica desde el siguiente vídeo");
    return true;
  }
  /* (v1.13) the games with DLSS */
  /* (v1.46) the three modes, as in the pill (Rodolfo: «remember to set the 3 depth options there»): the tile goes to the next
     one, the row picks it. (v1.48) In the order native, DLSS, neural; from the OEM mode, to native */
  if (id == "profundidad_dlss" || id == "fuente_profundidad") {
    static const char *kVal[] = {"nativa", "dlss", "neural"};
    const int next = id == "fuente_profundidad" ? sub : v.depthSource >= 2 ? 0 : v.depthSource + 1;
    const std::string key = depthGameKey();
    if (next < 0 || next > 2 || !depthmem::store(key.empty() ? "*" : key, kVal[next])) return false;
    avisarVisor({}, {{"fuente_profundidad", kVal[next]}});   /* at once */
    return true;
  }
  if (id.rfind("wall:", 0) == 0) return applyWallpaper(id.substr(5), sub, frac, soltado, aviso);   /* (v1.96) */
  if (id == "cursor_3d") {   /* (v1.59): the viewer, the service and this panel look at serve.conf; (2.0) and the controller's */
    if (sub < 0 || sub > 2) return false;
    if (!fija(id, sub == 2 ? "mando" : sub == 1 ? "si" : "no")) return false;
    if (aviso) *aviso = sub == 2 ? idioma::tr("Cursor: el del mando") : sub == 1 ? idioma::tr("Cursor: el del hub") : idioma::tr("Cursor: el del escritorio");
    return true;
  }
  if (id == "full3d") {   /* (2.0): the service looks at serve.conf */
    if (!fija(id, v.full3d ? "no" : "si")) return false;
    if (aviso) *aviso = idioma::tr(v.full3d ? "Full 3D mode apagado" : "Full 3D mode encendido: el escritorio pasa a 3D");
    return true;
  }
  if (id.rfind("full3d_app:", 0) == 0) return toggleDesktop3D(id.substr(11), aviso);
  if (id == "full3d_inclinacion") {
    desk3d::Options o = v.full3dOptions;
    o.angularMotion = !o.angularMotion;
    if (!fija(id, o.angularMotion ? "si" : "no")) return false;
    avisarVisor({}, {{"full3d_vista", desk3d::order(o)}});
    return true;
  }
  if (id == "full3d_recenter") {
    if (!soltado) return false;
    const std::string ticket = std::to_string(::getpid()) + "-" +
                               std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    if (!ajuste::escribir({}, {}, {{id, "start"}, {"full3d_recenter_id", ticket}}, &e)) {
      recenterFeedback = {};
      if (aviso) *aviso = idioma::trf("no se pudo guardar: {}", {e});
      return false;
    }
    const double now = ahoraSeg();
    recenterFeedback = {ticket, idioma::tr("Mira al centro del monitor durante un momento"), now + 0.25, now + 8.0};
    if (aviso) *aviso = recenterFeedback.notice;
    return true;
  }
  if (id == "full3d_anticipacion") {
    if (!soltado) return false;
    desk3d::Options o = v.full3dOptions;
    o.headLeadMs = anticipacionDe(frac);
    if (!fija(id, std::to_string(o.headLeadMs))) return false;
    avisarVisor({}, {{"full3d_vista", desk3d::order(o)}});
    return true;
  }
  if (id == "full3d_profundidad" || id == "full3d_cabeza" || id == "full3d_videos" || id == "full3d_capas_ambos_lados") {
    desk3d::Options o = v.full3dOptions;
    if (id == "full3d_cabeza") {
      if (sub < 0 || (size_t)sub >= std::size(desk3d::kHeadLevels)) return false;
      if (const std::string why = sub == 0 ? std::string() : conflictWhy(optconflict::State().set(optconflict::kHeadTracking, v.rastreo), optconflict::kHeadMotion);
          !why.empty()) {
        if (aviso) *aviso = why;   /* (3.0.6) option_conflicts.h */
        return false;
      }
      o.head = desk3d::kHeadLevels[sub];
      if (!fija(id, std::to_string(o.head))) return false;
      avisarVisor({}, {{"full3d_vista", desk3d::order(o)}});
      return true;
    }
    const int value = (int)std::lround(std::clamp(frac, 0.0f, 1.0f) * desk3d::kMost);
    if (id == "full3d_profundidad") o.depth = value;
    else if (id == "full3d_videos") o.videos = !o.videos;
    else o.bothSides = !o.bothSides;
    avisarVisor({}, {{"full3d_vista", desk3d::order(o)}});   /* at once, while dragging too */
    if (id == "full3d_videos") return fija(id, o.videos ? "si" : "no");
    if (id == "full3d_capas_ambos_lados") return fija(id, o.bothSides ? "si" : "no");
    return soltado && fija(id, std::to_string(value));
  }
  if (id == "pildora_oem") {   /* (v1.48) */
    if (!fija(id, v.oemPill ? "no" : "si")) return false;
    avisarVisor({}, {{id, v.oemPill ? "no" : "si"}});   /* at once */
    return true;
  }
  if (id == "game_depth_input") return fija(id, v.reducedGameInput ? "auto" : "392");
  if (id == "hud_plano" || id == "hud_exclude_small") {
    const char *value = (id == "hud_plano" ? v.hudPlano : v.hudExcludeSmall) ? "no" : "si";
    if (!fija(id, value)) return false;
    avisarVisor({}, {{id, value}});
    return true;
  }
  if (id == "capa_fps_tope") {
    if (!soltado) return false;
    const int n = topeCapaDe(frac);
    if (!fija("capa_fps_tope", std::to_string(n))) return false;
    avisarVisor({}, {{"capa_fps_tope", std::to_string(n)}});   /* at once: the viewer passes it to the layer */
    if (aviso)
      *aviso = idioma::trf("tope de la capa: {}", {n > 0 ? std::to_string(n) + " fps" : std::string(idioma::tr("sin tope"))});
    return true;
  }
  if (id == "fps_juego") {
    if (g_sobreVideo) return aplicarFg("fps_video", 0, aviso);
    if (!fija("fps_juego", v.fpsJuego ? "no" : "si")) return false;
    avisarVisor({}, {{"fps_juego", v.fpsJuego ? "no" : "si"}});   /* it is seen at once */
    return true;
  }
  if (id == "edgesync") {
    /* (v1.65) it stays written and the service sends it to the monitor as soon as it sees serve.conf change (a second) */
    if (!fija("edgesync", v.edgeSync ? "no" : "si")) return false;
    if (aviso) *aviso = idioma::tr(v.edgeSync ? "EdgeSync apagado: las luces vuelven a como estaban" : "EdgeSync encendido: las luces siguen la imagen");
    return true;
  }
  if (id == "hdr_sin_mezcla") {
    if (!fija("hdr_sin_mezcla", v.hdrNoMix ? "no" : "si")) return false;
    if (aviso) *aviso = idioma::tr("se aplica desde el siguiente vídeo");
    return true;
  }
  /* (2.6.20) the Offload section (offload.h). The two switches are this monitor's and live in ~/.config/spatialhub/offload;
     the card to draw on is everybody's `tarjeta_render` of integraciones.conf, with the games' other launch settings */
  /* (3.0.28) every stage of the viewer, on the output card or the other one (offload.h); the FG page's switch is Weft's analysis */
  if (id == "offload_weft" || id.rfind("offload_stage_", 0) == 0) {
    const std::string key = keyOfScreen(g_pantallaElegida);
    const OffloadView o = offloadView(conectorDePantalla(g_pantallaElegida), key);
    offload::Stage stage = offload::kAnalysis;
    offload::Where w = o.choice[offload::kAnalysis] == offload::kOther ? offload::kAuto : offload::kOther;
    if (id != "offload_weft") {
      const std::string word = id.substr(std::strlen("offload_stage_"));
      int found = -1;
      for (int k = 0; k < offload::kStages; k++)
        if (word == offload::stageWord(k)) found = k;
      if (found < 0 || found == offload::kEffects || sub < 0 || sub > 2) return false;
      stage = (offload::Stage)found, w = (offload::Where)sub;
    }
    if (!o.second && w == offload::kOther) return false;   /* left from before: only away from it */
    if (const std::string why = offloadRefusal(o, stage, w); !why.empty()) {
      if (aviso) *aviso = why;   /* option_conflicts.h */
      return false;
    }
    offload::Choice c = o.choice;
    c.set(stage, w);
    if (c == o.choice) return false;
    if (!offload::tell(key, c)) {
      if (aviso) *aviso = idioma::trf("no se pudo guardar: {}", {offload::path()});
      return false;
    }
    if (aviso)
      *aviso = stage == offload::kViewer || stage == offload::kBeam ? idioma::tr("Vale desde la siguiente sesión del visor")
               : stage == offload::kEffects                         ? idioma::tr("Los efectos van con el visor")
                                                                    : idioma::tr("Weft cambia de tarjeta en un par de segundos");
    return true;
  }
  if (id == "offload_neural") return setNeuralCard({}, sub, aviso);
  if (id == "offload_render") {
    const OffloadView o = offloadView(conectorDePantalla(g_pantallaElegida), keyOfScreen(g_pantallaElegida));
    if (sub < 0 || (size_t)sub >= o.render.size()) return false;
    const std::string wanted = sub == 0 ? std::string() : o.render[(size_t)sub].pci;
    const std::vector<std::string> ids = idsDe(juegos);
    integ::Estado ie = integ::cargar();
    std::map<std::string, std::string> steam;
    if (integ::leerSteam(steam, nullptr)) integ::sincronizar(ie, ids, steam);   /* what was changed from outside, first */
    if (ie.todos.count("tarjeta_render") && strTrim(ie.todos.at("tarjeta_render")) == wanted) return false;
    integ::fijar(ie, std::string(), "tarjeta_render", wanted);
    std::string err;
    if (!integ::guardar(ie, &err)) {
      if (aviso) *aviso = idioma::trf("no se pudo guardar: {}", {err});
      return true;
    }
    const std::string said = dichoDe(integ::aplicar(ids, true));   /* the games' lines, now or when Steam is closed */
    if (aviso) *aviso = std::string(idioma::tr("Tarjeta de render: vale desde que se vuelve a abrir cada juego")) + (said.empty() ? "" : " · " + said);
    return true;
  }
  if (id == "vrr_en_3d") {
    if (!fija("vrr_en_3d", v.vrrEn3d ? "no" : "si")) return false;
    if (aviso) *aviso = idioma::tr("se aplica desde el siguiente vídeo");
    return true;
  }
  if (id == "prioridad_video" || id == "prioridad_juego") {   /* (v1.68) */
    static const char *kVal[] = {priority::kNormal, priority::kHigh, priority::kRealTime};
    if (sub < 0 || sub > 2 || !fija(id == "prioridad_video" ? "prioridad_video" : "prioridad_juego", kVal[sub])) return false;
    if (aviso) *aviso = idioma::tr("se aplica desde el siguiente vídeo");
    return true;
  }
  if (id == "weft_motion_guard") {   /* (3.1.4) the viewer looks at serve.conf every 2 s */
    if (!fija("weft_motion_guard", v.weftMotionGuard ? "no" : "si")) return false;
    return true;
  }
  if (id == "exp_tope_arrastre") {
    if (!fija("exp_tope_arrastre", v.expTope ? "no" : "si")) return false;
    if (aviso) *aviso = idioma::tr("se aplica desde el siguiente vídeo");
    return true;
  }
  if (id == "exp_anticipacion") {
    if (!soltado) return false;
    const int ms = anticipacionDe(frac);
    if (!fija("exp_anticipacion", std::to_string(ms))) return false;
    if (aviso) *aviso = idioma::trf("anticipación {} ms · desde el siguiente vídeo", {std::to_string(ms)});
    return true;
  }
  if (id == "idioma") {
    /* the interface's language (v1.07): it is saved, set in this process (the panel remakes its letter atlas) and sent to
       the viewer if one is open; the service sees it on its next look */
    if (sub < 0 || sub >= idioma::kLenguas) return false;
    if (sub == idioma::actual()) return false;
    if (!fija("idioma", idioma::codigo(sub))) return false;
    idioma::poner(sub);
    avisarVisor({}, {{"idioma", idioma::codigo(sub)}});
    if (aviso) *aviso = std::string(idioma::tr("Idioma")) + ": " + idioma::nombre(sub) + " · " + idioma::tr("el idioma cambia al momento");
    return true;
  }
  if (id == "startup_mode") {
    if (sub < 0 || sub > static_cast<int>(consolestart::Mode::Remember)) return false;
    const auto save = [&](const char *value) { return fija(id, value); };
    if (!consolestart::setMode(static_cast<consolestart::Mode>(sub), rutaProgramaPrincipal(), save)) {
      if (aviso && e.empty()) *aviso = idioma::tr("No se pudo guardar");
      return false;
    }
    if (aviso) *aviso = idioma::tr("Se aplica al volver a iniciar sesión si el servicio de SpatialHub arranca automáticamente.");
    return true;
  }
  if (id == "actualizaciones") {
    if (!fija("actualizaciones", v.avisarActualizaciones ? "no" : "si")) return false;
    if (aviso) *aviso = idioma::tr(v.avisarActualizaciones ? "no se avisará de versiones nuevas; el botón junto al aspa las sigue marcando"
                                                           : "se avisará con una tarjeta en la orilla de la pantalla");
    return true;
  }
  if (id == "shaderhub_rendimiento") {
    const bool ahora = shaderhub::rendimiento();
    if (!fija("shaderhub_rendimiento", ahora ? "no" : "si")) return false;
    if (aviso) *aviso = idioma::tr(!shaderhub::kDepthConverter ? "Esta compilación no incluye el conversor de profundidad."
                                   : ahora ? "Profundidad disponible para los efectos" : "Profundidad de la imagen");
    return true;
  }
  if (id == "sin_3d") {   /* (v1.18) the 3D monitor, treated as a normal screen */
    const bool ahora = pantallas::forzado2D();
    if (!fija("sin_3d", ahora ? "no" : "si")) return false;
    g_pantallasViejas = true;
    if (aviso) *aviso = idioma::tr(ahora ? "el 3D de tu monitor vuelve: SpatialHub" : "tu monitor pasa a ShaderHub (2D): sin lente ni trama");
    return true;
  }
  if (id == "shaderhub_display") {   /* (3.2.14) ShaderHub on the chosen monitor without 3D, kept per monitor */
    const auto &displays = seenScreens();
    if (g_pantallaElegida < 0 || (size_t)g_pantallaElegida >= displays.size() ||
        displays[(size_t)g_pantallaElegida].clase == pantallas::Con3D)
      return false;
    const std::string key = pantallas::keyOf(displays[(size_t)g_pantallaElegida].conector, displays);
    const bool on = shaderHubChoice(key) != 1;
    setShaderHubChoice(key, on);
    if (aviso) *aviso = idioma::tr(on ? "ShaderHub encendido en este monitor: efectos y generación de cuadros a pantalla completa"
                                      : "ShaderHub apagado en este monitor: lo que se ponga a pantalla completa se queda en 2D");
    return true;
  }
  if (id == "probar_3d") {   /* a candidate's 3D, on trial: supported_monitors.h */
    const bool now = supported::askedToTry();
    if (!fija("probar_3d", now ? "no" : "si")) return false;
    g_pantallasViejas = true;
    if (aviso) *aviso = idioma::tr(now ? "tu monitor vuelve a tratarse como una pantalla normal" : "el 3D de tu monitor queda en pruebas: si se ve mal, quítalo aquí");
    return true;
  }
  if (id == "puerto3d") {   /* (v1.18) asking for a monitor's 3D to be ported: see puerto3d.h */
    const auto &displays = seenScreens();
    const pantallas::Pantalla *p = nullptr;
    auto canBePorted = [](const pantallas::Pantalla &q) { return q.clase == pantallas::Candidata || q.trial; };
    if (g_pantallaElegida >= 0 && (size_t)g_pantallaElegida < displays.size() && canBePorted(displays[(size_t)g_pantallaElegida]))
      p = &displays[(size_t)g_pantallaElegida];
    for (const pantallas::Pantalla &q : displays)
      if (!p && canBePorted(q)) p = &q;
    if (!p) {
      if (aviso) *aviso = idioma::tr("no hay ningún monitor 3D sin soporte conectado");
      return false;
    }
    if (g_puertoHasta <= ::time(nullptr)) {   /* the first click: what is going to happen */
      g_puertoHasta = ::time(nullptr) + 12;
      if (aviso) *aviso = idioma::trf("pica otra vez: se abre GitHub con lo de {} escrito (sin su número de serie) para que lo envíes", {p->rotulo()});
      return true;
    }
    g_puertoHasta = 0;
    std::vector<std::string> modos;
    {
      std::error_code ec;
      for (const auto &c : std::filesystem::directory_iterator("/sys/class/drm", ec)) {
        const std::string n = c.path().filename().string();
        const size_t g = n.find('-');
        if (n.rfind("card", 0) != 0 || g == std::string::npos || n.substr(g + 1) != p->conector) continue;
        std::ifstream f(c.path() / "modes");
        std::string l;
        while (std::getline(f, l))
          if (!l.empty() && std::find(modos.begin(), modos.end(), l) == modos.end()) modos.push_back(l);
      }
    }
    /* of the computer, the basics (the system and the cards): the service's log has no business here */
    std::string equipo = informe::diagnostico();
    if (const size_t r = equipo.find("Registro del servicio"); r != std::string::npos) equipo.erase(r);
    const std::string texto = puerto3d::cuerpo(*p, modos, puerto3d::usbDelMonitor(p->fabricante), equipo);
    if (FILE *f = std::fopen(rutaEstadoOdyssey("portar-3d.md").c_str(), "we")) {
      std::fwrite(texto.data(), 1, texto.size(), f);
      std::fclose(f);
    }
    const std::string u = puerto3d::url(kRepoGitHub, *p, texto);
    if (std::getenv("ODYSSEYVK_PRUEBA_SIN_NAVEGADOR")) {   /* the tests open nothing */
      std::printf("[puerto3d] %zu letras de direccion: %.100s...\n", u.size(), u.c_str());
    } else {
      std::string e2;
      copiarAlPortapapeles(texto, &e2);
      plat::abrirDireccion(u);   /* through the platform's interface (plataforma.h) */
    }
    g_browser = true;
    if (aviso) *aviso = idioma::tr("pedido abierto en GitHub: léelo, añade lo que sepas y envíalo (quedó copiado)");
    return true;
  }
  if (id == "fondos") {   /* (1.98) off: Plasma's wallpaper and no screen saver, keeping what was chosen for when it is turned on again */
    if (!fija(id, v.fondos ? "no" : "si")) return false;
    hideSaver();
    std::thread([on = !v.fondos] { wallpaper::showAll(on); }).detach();
    if (aviso) *aviso = idioma::tr(v.fondos ? "Sin fondos ni salvapantallas: el fondo del sistema" : "Fondos y salvapantallas: su pestaña ya está arriba");
    return true;
  }
  if (id == "barra_tareas" || id == "bandeja") {
    const bool ahora = id == "barra_tareas" ? v.enBarraTareas : v.enBandeja;
    if (!fija(id, ahora ? "no" : "si")) return false;
    if (aviso) *aviso = id == "barra_tareas" ? idioma::tr(ahora ? "Icono oculto en la barra de tareas" : "Icono visible en la barra de tareas")
                                             : idioma::tr(ahora ? "sin icono en la bandeja del sistema" : "con icono en la bandeja del sistema");
    return true;
  }
  if (id == "juegos_mitad") {   /* (v1.89) */
    static const char *const kHalves[] = {"izquierda", "derecha", "pestana"};
    if (sub < 0 || sub > 2 || g_monitorKey.empty()) return false;
    setGamesHalf(g_monitorKey, kHalves[sub]);
    if (aviso) *aviso = idioma::tr(sub == 2 ? "Juegos vuelve a ser una pestaña en esta pantalla" : sub == 1 ? "Juegos, en la mitad derecha de esta pantalla" : "Juegos, en la mitad izquierda de esta pantalla");
    return true;
  }
  if (id == "caratulas_camara") {
    if (!fija("caratulas_camara", v.caratulasCamara ? "no" : "si")) return false;
    if (aviso) *aviso = idioma::tr(v.caratulasCamara ? "las carátulas, sin cámara" : "las carátulas se inclinan con la cabeza, con la cámara");
    return true;
  }
  if (id == "caratulas_reposo") {   /* (3.1) `sub`: 0 = a step down, 1 = a step up (the spinner at the bottom of Juegos) */
    const int now = attract::stepWait(v.caratulasReposo, sub == 1 ? 1 : -1);
    if (now == v.caratulasReposo) return false;
    if (!fija("caratulas_reposo", now <= 0 ? "no" : std::to_string(now))) return false;
    if (aviso) *aviso = now <= 0 ? std::string(idioma::tr("las carátulas no salen al frente")) : idioma::trf("las carátulas salen al frente a los {} s", {std::to_string(now)});
    return true;
  }
  if (id == "mando") {
    if (!fija("mando", v.mando ? "no" : "si")) return false;
    if (aviso) *aviso = idioma::tr(v.mando ? "Apagado" : "Encendido");
    return true;
  }
  if (id == "teclado_mando") {
    const bool on = keyboardOn(v);
    if (!fija("teclado_mando", on ? "no" : "si")) return false;
    if (aviso) *aviso = idioma::tr(on ? "el teclado en pantalla ya no sale con el mando" : "el teclado en pantalla sale con el mando");
    return true;
  }
  if (id == "teclado_lugar") {
    return sub >= 0 && sub <= 1 && fija(id, sub == 1 ? "campo" : "abajo");
  }
  if (id == "mando_columna") {
    if (!fija("mando_columna", v.mandoColumna ? "no" : "si")) return false;
    if (aviso) *aviso = idioma::tr(v.mandoColumna ? "los botones del mando ya no salen en el borde" : "los botones del mando salen en el borde derecho");
    return true;
  }
  if (id == "mando_raton") {
    if (!fija("mando_raton", v.mandoRaton ? "no" : "si")) return false;
    if (aviso) *aviso = idioma::tr(v.mandoRaton ? "el mando ya no mueve el ratón del escritorio" : "el mando es el ratón del escritorio");
    return true;
  }
  if (id == "guia_a_steam") {
    if (!fija("guia_a_steam", v.guiaASteam ? "no" : "si")) return false;
    if (aviso) *aviso = idioma::tr(v.guiaASteam ? "el botón central vuelve a ser del hub (con Steam cerrado)" : "el botón central vuelve a Steam (con Steam cerrado)");
    return true;
  }
  if (id == "guia_a_steam:apply") {   /* (3.2.28) as integ:cerrar_aplicar: apart, and with a game running the first press only asks */
    const bool gameRunning = !closeapply::runningSteamGames().empty();
    if (gameRunning && !armReset(id, aviso)) {
      if (aviso) *aviso = idioma::tr("se cerrará también el juego abierto: pica otra vez en los próximos 12 segundos");
      return true;
    }
    if (aviso)
      *aviso = closeapply::spawnApply(gameRunning) ? std::string(idioma::tr("cerrando Steam para aplicar el botón Guía; se vuelve a abrir solo"))
                                                     : std::string(idioma::tr("no se pudo cerrar Steam: ciérralo tú y se aplica solo"));
    return true;
  }
  if (id == "vm_pad") {   /* (3.6.2) vm-device-bridge's own file: it notices the change within a second */
    if (sub < 0 || sub > 2) return false;
    std::string error;
    if (!vmbridge::writeMode(sub == 1 ? vmbridge::Mode::kAlways : sub == 2 ? vmbridge::Mode::kOff : vmbridge::Mode::kAuto, &error)) {
      std::fprintf(stderr, "[vm-pad] %s\n", error.c_str());
      return false;
    }
    if (aviso)
      *aviso = idioma::tr(sub == 0 ? "los mandos pasan a Windows con su ventana al frente" :
                          sub == 1 ? "los mandos van a Windows siempre que esté lista" : "los mandos ya no pasan a Windows");
    return true;
  }
  if (id == "mando_confirmar") {
    if (sub < 0 || sub > 1 || !fija("mando_confirmar", sub == 1 ? "derecha" : "abajo")) return false;
    if (aviso) *aviso = idioma::tr(sub == 1 ? "B elige y A vuelve atrás" : "A elige y B vuelve atrás");
    return true;
  }
  if (id == "wheel_pulse") {   /* (3.0.14) */
    const bool on = wheelpulse::shown() < wheelpulse::kTimes;
    wheelpulse::setShown(on ? wheelpulse::kTimes : 0);
    if (aviso) *aviso = idioma::tr(on ? "sin el pulso del menú del mando" : "el pulso del menú del mando sale en los tres próximos juegos");
    return true;
  }
  if (id == "game_intro") return fija("game_intro", v.gameIntro ? "no" : "si");
  if (id == "animaciones") {
    if (!fija("animaciones", v.animaciones ? "no" : "si")) return false;
    if (aviso) *aviso = idioma::tr(v.animaciones ? "la interfaz, sin animaciones" : "la interfaz, con animaciones");
    return true;
  }
  if (id == "actualizar_auto") {
    if (!fija("actualizar_auto", v.actualizarAuto ? "no" : "si")) return false;
    if (aviso) *aviso = idioma::tr(v.actualizarAuto ? "las versiones nuevas ya no se instalan solas" : "las versiones nuevas se instalarán solas");
    return true;
  }
  if (id == "buscar_actualizacion") {
    if (!comprobarActualizacion(&e)) {
      if (aviso) *aviso = e;
      return false;
    }
    if (aviso) *aviso = idioma::tr("mirando la versión de GitHub…");
    return true;
  }
  if (id == "actualizar") {
    if (!lanzarActualizacion(&e)) {
      if (aviso) *aviso = e;
      return false;
    }
    if (aviso) *aviso = idioma::tr(isNativePackage() ? "Se descarga el paquete de tu distribución y se instala con su gestor de paquetes."
                                                   : "actualizando: se compila, se pide tu clave para instalar y el servicio se reinicia");
    if (cerrar) *cerrar = true;
    return true;
  }
  if (id == "desinstalar" || id == "desinstalar_todo") {
    const long ahora = (long)::time(nullptr);
    const bool all = id == "desinstalar_todo";   /* (v1.93) */
    long &until = all ? g_confirmAll : g_confirmarDesinstalar;
    /* without the program, the games whose line goes through it do not start: they are cleaned first, with Steam closed */
    if (integ::steamAbierto() && !integ::linesWithoutUs(all).empty()) {
      if (aviso) *aviso = idioma::tr("cierra Steam antes: las opciones de lanzamiento de tus juegos pasan por SpatialHub y hay que limpiarlas");
      return true;
    }
    if (until <= ahora) {
      until = ahora + 12;
      if (aviso) *aviso = idioma::tr("¿seguro? pica otra vez en los próximos 12 segundos para desinstalar");
      return true;
    }
    until = 0;
    if (!lanzarDesinstalacion(&e, all)) {
      if (aviso) *aviso = e;
      return false;
    }
    if (aviso) *aviso = idioma::tr("desinstalando SpatialHub…");
    if (cerrar) *cerrar = true;
    return true;
  }
  /* (v1.16) a network's checkbox: clicking a downloaded one sets it (a single one set; the set one is not removed by
     itself) */
  if (id.rfind("red:", 0) == 0) {
    const std::string ruta = id.substr(4);
    if (ruta == redPuesta(v)) {
      if (aviso) *aviso = idioma::tr("siempre va una puesta: marca otra para cambiar");
      return true;
    }
    return ponerRed(ruta, aviso);
  }
  /* (v1.16) a video network's checkbox: it is set or removed (without any, videos go with the usual one) */
  if (id.rfind("redvid:", 0) == 0) {
    const std::string ruta = id.substr(7);
    return ponerRedVideo(ruta == v.modeloVideo ? std::string() : ruta, aviso);
  }
  if (id.rfind("red_bajar:", 0) == 0) {
    const int cn = std::atoi(id.c_str() + 10), cual = cn == 1 || cn == 2 ? cn : 0;
    if (descargaEnMarcha()) {
      if (aviso) *aviso = idioma::tr("ya se está bajando una red: espera a que acabe");
      return true;
    }
    if (!descargar(cual, &e)) {
      if (aviso) *aviso = e;
      return false;
    }
    if (aviso)
      *aviso = idioma::tr(cual == 2 ? "bajando la red de vídeo (117 MB): al acabar queda puesta para los vídeos"
                                    : (cual == 1 ? "bajando la FP32 (99 MB): al acabar queda puesta" : "bajando la FP16 (50 MB): al acabar queda puesta"));
    return true;
  }
  if (id == "descargar_red") {
    if (!descargar(&e)) {
      if (aviso) *aviso = e;
      return false;
    }
    if (aviso) *aviso = idioma::tr("bajando la red abierta (99 MB)…");
    return true;
  }
  if (id.rfind("auto:", 0) == 0) {
    if (sub != 3) {   /* (v1.86) its button: the next mode */
      static const char *const kModes[] = {"conv", "sbs", "tb", "flat"};
      std::string now;
      for (const auto &r : v.recordadas)
        if (r.first == id.substr(5)) now = r.second == "suave" ? std::string("sbs") : r.second;
      size_t k = 0;
      while (k < 4 && now != kModes[k]) k++;
      const std::string next = kModes[k >= 4 ? 0 : (k + 1) % 4];
      if (!ajuste::fijarAutoEnServeConf(id.substr(5), next, &e)) {
        if (aviso) *aviso = idioma::trf("no se pudo guardar: {}", {e});
        return false;
      }
      if (aviso) *aviso = id.substr(5) + ": " + nombreModo(next);
      return true;
    }
    if (!ajuste::fijarAutoEnServeConf(id.substr(5), std::string(), &e)) {
      if (aviso) *aviso = idioma::trf("no se pudo guardar: {}", {e});
      return false;
    }
    if (aviso) *aviso = idioma::trf("se volverá a preguntar por {}", {id.substr(5)});
    return true;
  }
  if (id.rfind("juego:", 0) == 0) {
    const std::string ap = id.substr(6);
    const bool en3d = juegoEn3D(v, ap);
    if (sub == 1 && stores::isOther(ap)) return false;   /* (1.98) another store's game has no 2D | 3D chip */
    if (sub == 1) {
      /* the little lozenge: that game goes into 3D by itself (converter) or is left in 2D without asking */
      if (!ajuste::fijarAutoEnServeConf("steam_app_" + ap, en3d ? "flat" : "conv", &e)) {
        if (aviso) *aviso = idioma::trf("no se pudo guardar: {}", {e});
        return false;
      }
      if (aviso) *aviso = idioma::tr(en3d ? "ese juego se queda en 2D" : "ese juego entra solo en 3D");
      return true;
    }
    if (sub != 0) return false;   /* (v1.75) only the cover itself starts the game: an icon that is not known here does nothing */
    // A previously opened dashboard or a shortcut may have stale state.
    const auto hub = ajuste::leerEstadoHub();
    if (!g_juegoDelPanel.empty() || libraryfocus::gameRunning(hub)) {
      if (aviso) *aviso = idioma::tr("Volver al juego");
      return false;
    }
    /* (1.98) a game of an account that is not installed: installing it (or stopping it), with two clicks: it can be many gigabytes */
    if (accounts::ofId(ap) >= 0) {
      std::string title = ap;
      bool inst = true;
      for (const Juego &j : juegos)
        if (j.id == ap) title = j.nombre, inst = j.installed;
      const accounts::Install ins = accounts::installState(ap);
      if (ins.running && !ins.removing) {
        if (!armReset("cancel:" + ap, aviso)) return true;
        accounts::cancelInstall(ap);
        if (aviso) *aviso = idioma::trf("parada la instalación de {}", {title});
        return true;
      }
      if (ins.running) return false;
      if (!inst) {
        if (!armReset("install:" + ap, aviso)) {
          if (aviso) *aviso = idioma::trf("¿instalar {} en ~/Games/SpatialHub? pica otra vez", {title});
          return true;
        }
        std::string err;
        if (!accounts::startInstall(ap, title, false, &err)) {
          if (aviso) *aviso = idioma::trf("espera: se está instalando {}", {err});
          return false;
        }
        if (aviso) *aviso = idioma::trf("instalando {} en ~/Games/SpatialHub…", {title});
        return true;
      }
    }
    /* on starting it what its little lozenge says is noted, so that the service does not ask (only Steam's windows are known by name) */
    if (!stores::isOther(ap)) ajuste::fijarAutoEnServeConf("steam_app_" + ap, en3d ? "conv" : "flat", &e);
    std::string nombre = ap;
    for (const Juego &j : juegos)
      if (j.id == ap) nombre = j.nombre;
    if (!lanzarJuego(ap, &e)) {
      if (aviso) *aviso = e;
      return false;
    }
    if (aviso) *aviso = idioma::trf("arrancando {}…", {nombre});
    if (cerrar) *cerrar = true;
    return true;
  }
  return false;
}

/* (v1.14) the Copiar button of the Juegos tab's footer: the Steam parameter to the desktop's clipboard */
bool copiarParametroSteam(std::string *err) { return copiarAlPortapapeles(kParametroSteam, err); }

bool alternarOdysseyTodos(const std::vector<Juego> &juegos, std::string *aviso) {
  std::vector<std::string> ids;
  for (const Juego &j : juegos) ids.push_back(j.id);
  integ::Estado e = integ::cargar();
  std::map<std::string, std::string> steam;
  if (integ::leerSteam(steam, nullptr)) integ::sincronizar(e, ids, steam);   /* what was changed from outside, first */
  const bool ahora = e.todos.count("odysseyvk") && e.todos.at("odysseyvk") == "1";
  /* a game with its own ODYSSEYVK=1 (almost always taken from its Steam line the first time) follows everybody's:
     otherwise, turning it off here would remove it from none. Those that have it removed their own way (=0) are the
     exclusions and stay like that, on or off for all (Rodolfo: «if any game has it removed remember the specific
     exclusions») */
  for (auto &[id, j] : e.juegos)
    if (const auto p = j.propios.find("odysseyvk"); p != j.propios.end() && p->second == "1") j.propios.erase(p);
  integ::fijar(e, "", "odysseyvk", ahora ? "0" : "1");
  std::string err;
  if (!integ::guardar(e, &err)) {
    if (aviso) *aviso = idioma::trf("no se pudo guardar: {}", {err});
    return false;
  }
  if (aviso) *aviso = dichoDe(integ::aplicar(ids, true));
  return true;
}

}  /* namespace prefs */
