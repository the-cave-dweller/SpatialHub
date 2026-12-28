// Part of vkui.cpp. All measurements here are at a reference size. The entire
// dashboard, including the glyphs, scales together for a TV or a handheld.
void Hud::drawDashboard(int vw, int vh) {
  using A = dashboard::A;
  auto &d = st_.dashboard;
  const auto &context = st_.padLauncher;
  if (d.tiles.empty())
    d.compose(context);
  auto &motion = st_.dashboardMotion;
  if (motion.update(d, tAnim_, animar_))
    animando_ = true;
  const bool compact = d.playing;
  consoleTiles_.clear();
  consoleLetters_.clear();
  consoleKeys_.clear();
  constexpr float width = 1440, height = 820;
  const float fit = std::min(vw / width, vh / height);
  const float s = fit * (compact ? .747f : d.console ? .978f : .925f);
  const float enter = anima(clv(410), context.closing ? 0.f : 1.f, context.closing ? (compact ? .031f : .021f) : (compact ? .068f : .039f), 1.f, 0.f);
  const float margin = 22 * s;
  const float travelW = std::max(0.f, vw - width * s - 2 * margin), travelH = std::max(0.f, vh - height * s - 2 * margin);
  padLauncherTravel_[0] = compact ? travelW : 0;
  padLauncherTravel_[1] = compact ? travelH : 0;
  const float x0 = compact ? margin + travelW * anima(clv(411), context.posX, .048f) : (vw - width * s) / 2;
  const float y0 = (compact ? margin + travelH * anima(clv(412), context.posY, .048f) : (vh - height * s) / 2) + (1 - enter) * (compact ? 16.f : 24.f) * s;
  askPanel_ = {x0, y0, width * s, height * s};
  padLauncherArea_[0] = (x0 + width * s / 2) / vw;
  padLauncherArea_[1] = (y0 + height * s / 2) / vh;
  padLauncherArea_[2] = std::min(2.f, std::hypot(width, height) * s * .5f / vh);
  const float oldAlpha = alfaGlobal_;
  alfaGlobal_ *= context.closing ? enter : .18f + .82f * enter;
  const auto oldFont = fuente_;
  using C = std::array<float, 3>;
  C accent{};
  pillAccent(accent.data());
  const auto color = [](uint32_t rgb) -> C { return {canal(rgb, 0), canal(rgb, 1), canal(rgb, 2)}; };
  const auto mix = [](C a, C b, float t) -> C {
    for (int k = 0; k < 3; ++k)
      a[k] += (b[k] - a[k]) * t;
    return a;
  };
  const C white{.97f, .98f, 1}, black{}, base = color(pal_.ventana), card = color(pal_.elevado), edge = color(pal_.filo);
  const C ink = mix(accent, white, .84f), dim = mix(card, ink, .75f), light = mix(accent, white, .26f);
  const auto box = [&](float x, float y, float w, float h) -> Rect { return {x0 + x * s, y0 + y * s, w * s, h * s}; };
  const auto fill = [&](Rect b, float radius, C c, float a = 1.f) { mask9(b, 1, radius * s, c[0], c[1], c[2], a); };
  const auto glyph = [&](Rect b, Rect icon, C c, float a = 1.f) { icono(b, icon, c[0], c[1], c[2], a); };
  const auto glow = [&](float x, float y, float w, float h, C c, float a) { glyph(box(x - w / 2, y - h / 2, w, h), icoGlowLying_, c, a); };
  const auto txt = [&](const std::string &str, float x, float y, float sz, float maxW, C c, float a = 1, bool bold = false, bool center = false) {
    fuente_ = hayBarlow_ ? (bold ? 2 : 1) : 0;
    textoCabe(str, x0 + x * s, y0 + y * s, sz * s, maxW * s, c[0], c[1], c[2], a, center);
  };
  auto key = [&](pad::Button k, float x, float y, float w) {
    std::string name = padGuideButton(k);
    if (name == "menu")
      name = "≡";
    const float h = w > 40 ? 28 : 32;
    fill(box(x, y - h / 2, w, h), w > 40 ? 8 : 16, light, .26f);
    fill(box(x + 1.3f, y - h / 2 + 1.3f, w - 2.6f, h - 2.6f), w > 40 ? 7 : 15, card);
    const int shape = pad::shape(name);
    if (shape >= 0) drawPadShape(shape, x0 + (x+w*.5f)*s, y0 + y*s, h*.7f*s);
    else txt(name, x + w * .5f, y - 10, 18, w - 4, ink, 1, true, true);
  };
  auto title = [&](A a) -> std::string {
    switch (a) {
    case A::Console: return idioma::tr("Consola");
    case A::ExitConsole: return idioma::tr("Volver al escritorio");
    case A::SteamStore: return idioma::tr("Tienda de Steam");
    case A::SteamFriends: return idioma::tr("Amigos de Steam");
    case A::BigPicture: return "Steam Big Picture";
    case A::Resume:
      return idioma::tr(context.game ? "Volver al juego" : "Volver al vídeo");
    case A::Play:
      return idioma::tr("Jugar");
    case A::Library:
      return idioma::tr("Biblioteca");
    case A::Stores:
      return idioma::tr("Tiendas");
    case A::Accounts:
      return idioma::tr("Cuentas y descargas");
    case A::Hub:
      return idioma::tr("Ajustes del juego");
    case A::Upscaling:
      return idioma::tr("Reescalado");
    case A::Pill:
      return idioma::tr("Pastilla");
    case A::Effects:
      return idioma::tr("Efectos");
    case A::FrameGen:
      return idioma::tr("Generación de cuadros");
    case A::Fps:
      return idioma::tr(context.fpsOn ? "Ocultar FPS" : "Mostrar FPS");
    case A::Desktop:
      return idioma::tr("Volver al escritorio");
    case A::Debug:
      return idioma::tr("Depuración");
    case A::Steam:
      return idioma::tr("Superposición de Steam");
    case A::VmGuide:
      return idioma::tr("Botón Xbox en Windows");
    case A::VideoFormat:
      return idioma::tr("Conversión 3D / SBS");
    case A::WindowPlacement:
      return idioma::tr("Ajustar ventana");
    case A::Overview:
      return idioma::tr("Vista general de las ventanas");
    case A::Screenshot:
      return idioma::tr("Captura de esta pantalla");
    case A::RecenterFace:
      return idioma::tr("Recentrar cara");
    case A::PlayPause:
      return idioma::tr("Reproducir o pausar");
    case A::Exclude3D:
      return idioma::tr(context.excluded ? "Incluir en 3D" : "Excluir del 3D");
    case A::Settings:
      return idioma::tr("Ajustes");
    case A::Controller:
      return idioma::tr("Mando");
    case A::Background:
      return idioma::tr("Fondos");
    case A::Integrations:
      return idioma::tr("Integraciones");
    case A::Display:
      return idioma::tr(d.depth ? "Pantalla y 3D" : "Pantalla");
    case A::Plugins:
      return idioma::tr("Complementos");
    case A::Smooth:
      return idioma::tr("Fluidez (FG)");
    case A::Offload:
      return idioma::tr("Distribuidor de carga entre tarjetas");
    case A::Neural:
      return idioma::tr("Renderizado neuronal");
    case A::Camera:
      return idioma::tr("Cámara y seguimiento");
    case A::Interface:
      return idioma::tr("Interfaz");
    case A::Program:
      return idioma::tr("Programa");
    case A::Smoke:
      return "Smoke";
    default:
      return {};
    }
  };
  auto symbol = [&](A a) -> Rect {
    switch (a) {
    case A::Library:
    case A::Hub:
    case A::Play:
      return icoMando_;
    case A::Account:
    case A::Accounts: return icoCabeza_;
    case A::Filter:
    case A::Stores:
    case A::SteamStore: return icoGlobo_;
    case A::BigPicture: return icoMando_;
    case A::SteamFriends: return icoCabeza_;
    case A::ExitConsole: return icoAtras_;
    case A::Console:
    case A::Controller:
      return icoGamepadTab_;
    case A::Settings:
      return icoEngranaje_;
    case A::Pill:
      return icoDeslizadores_;
    case A::Effects:
      return icoEfectos_;
    case A::Upscaling:
      return icoCapas_;
    case A::Smooth:
    case A::FrameGen:
      return icoFg_;
    case A::Fps:
    case A::Debug:
      return icoBarras_;
    case A::Desktop:
      return icoBack_;
    case A::Steam:
    case A::VmGuide:
    case A::WindowPlacement:
      return icoCapas_;
    case A::VideoFormat:
    case A::Display:
      return icoCubo_;
    case A::RecenterFace:
      return icoEye_;
    case A::PlayPause:
    case A::Resume:
      return icoDerecha_;
    case A::Exclude3D:
      return context.excluded ? icoEye_ : icoEyeShut_;
    case A::Integrations:
      return icoEnchufe_;
    case A::Background:
      return icoFondos_;
    case A::Plugins:
      return settingsIcons_[7];
    case A::Overview:
      return icoCapas_;
    case A::Screenshot:
      return settingsIcons_[5];
    case A::Camera:
      return icoCabeza_;
    case A::Neural:
      return icoChip_;
    case A::Offload:
      return settingsIcons_[4];
    case A::Interface:
      return settingsIcons_[9];
    case A::Smoke:
      return settingsIcons_[8];
    case A::Program:
      return settingsIcons_[10];
    default:
      return icoLogo_;
    }
  };
  // Edge lighting uses the mode accent of the actual output. No system blur
  // is needed on top of a game or a stereo video.
  if (!compact)
    solid(0, 0, vw, vh, base[0], base[1], base[2], d.console ? 1.f : .80f);
  if (d.console) {
    glow(76, 215, 1050, 850, accent, .15f);
    glow(1364, 622, 1200, 950, accent, .12f);
  }
  for (int i = d.console ? 0 : 4; i > 0; --i)
    fill(box(-4 * i, 3 - 3 * i, width + 8 * i, height + 9 * i), 36 + 3 * i, black, .11f);
  if (!d.console) {
    fill(askPanel_, 36, mix(base, accent, .4f), .92f);
    fill(box(1, 1, width - 2, height - 2), 35, base, .994f);
  }
  glow(374, 300, 740, 590, accent, .105f);
  glow(1118, 462, 630, 710, accent, .09f);
  logoMarca(box(50, 40, 56, 56));
  const bool shader = st_.controllerAccent ? marca::palette(*st_.controllerAccent) == marca::Palette::ShaderHub : st_.sin3D;
  txt(shader ? "ShaderHub" : "SpatialHub", 124, 44, 40, 335, white, 1, true);
  if (d.console) {
    fill(box(478, 47, 167, 43), 21, accent, .20f);
    txt(idioma::tr("Consola"), 561, 54, 24, 140, ink, 1, true, true);
  }
  if (d.acceptsPointer()) {
    consoleKeys_.push_back({box(40, 126, 76, 66), pad::LB});
    consoleKeys_.push_back({box(width - 116, 126, 76, 66), pad::RB});
  }
  const std::string status = context.game ? idioma::tr("Juego") : context.media ? idioma::tr("Vídeo") : d.full ? "Full 3D" : idioma::tr("Escritorio");
  const bool screenShortcut = !d.playing && !d.confirming && !d.outputs.empty();
  if (screenShortcut) {
    key(pad::View, 664, 68, 80);
    txt(idioma::tr("Mover el Hub"), 756, 55, 21, 167, ink, 1, true);
    if (d.acceptsPointer()) consoleKeys_.push_back({box(652, 33, 276, 67), pad::View});
  }
  std::string details = d.output;
  for (const auto *value : {&d.rate, &d.fps})
    if (!value->empty())
      details += (details.empty() ? "" : "   ·   ") + *value;
  txt(details, screenShortcut ? 1036 : 942, 56, 21, screenShortcut ? 202 : 338, dim, 1, false, true);
  if (!d.clock.empty()) {
    fill(box(1147, 51, 1.4f, 32), .5f, edge);
    txt(d.clock, 1226, 48, 30, 125, white, 1, true, true);
  }
  glyph(box(1322, 44, 56, 46), icoMando_, light);
  const char *tabs[] = {idioma::tr("Inicio"), idioma::tr("Juegos"), idioma::tr("Imagen"), idioma::tr("Herramientas"), idioma::tr("Ajustes")};
  const float span = 1192.f / d.pages();
  key(pad::LB, 52, 158, 55);
  key(pad::RB, width - 107, 158, 55);
  fill(box(52, 198, 1336, 1.6f), .75f, edge, .93f);
  for (int i = 0; i < d.pages(); ++i) {
    if (d.acceptsPointer()) consolePages_[i] = box(124 + i * span, 119, span, 79);
    const float on = anima(clv(413, i), i == d.page ? 1.f : 0.f, .075f);
    txt(tabs[d.section(i)], 124 + (i + .5f) * span, 139, 30, span - 12, mix(dim, white, on), .94f, true, true);
  }
  const float line = 124 + (anima(clv(414), float(d.page), .068f, 4.f) + .5f) * span;
  glow(line, 197, span * .95f, 37, accent, .16f);
  fill(box(line - 70, 195, 140, 5), 2.5f, light);
  const float top = 229, band = 477, gap = 16, cell = (1336 + gap) / 12, rh = (band + gap) / 6;
  auto art = [&](const dashboard::Game &game, float x, float y, float w, float h, const dashboard::CoverMotion &pose, bool muted = false) {
    y += pose.dy;
    if (!game.pixels || game.width < 2 || game.height < 2)
      return false;
    if (pose.alpha <= 0)
      return true;
    for (int j = 3; j > 0; --j)
      fill(box(x - j * 3, y + 5 - j * 2, w + 6 * j, h + 6 * j), 11 + j * 2, black, .16f * pose.alpha);
    ImagenCpu picture{box(x, y, w, h), askPanel_, game.pixels->data(), game.width, game.height, 10 * s, v_.size(), alfaGlobal_ * pose.alpha, muted};
    picture.incY = pose.tiltY;
    picture.incX = pose.tiltX;
    picture.escala = pose.scale;
    picture.filo = 1.6f * s;
    picture.filoAlfa = .62f;
    for (int k = 0; k < 3; ++k)
      picture.filoColor[k] = muted ? .5f : light[k];
    picture.brilloX = pose.glintX;
    picture.brilloY = .22f;
    picture.brillo = pose.glint;
    picture.sheen = pose.sheen;
    imagenes_.push_back(picture);
    return true;
  };
  auto lines = [&](const std::string &label, float x, float cy, float size, float maxW, C c, int count = 2) {
    fuente_ = hayBarlow_ ? 2 : 0;
    const auto rows = helpLines(label, size * s, maxW * s, count);
    float y = cy - .57f * size * rows.size();
    for (const auto &str : rows) {
      txt(str, x, y, size, maxW, c, 1, true);
      y += size * 1.14f;
    }
  };
  // Mask the landscape against the panel, then restore the thin accent rim.
  auto scene = [&](Rect inside, float radius, C rim, float border, float intensity) {
    paisaje(inside, 1, intensity, radius * s, base.data(), accent.data());
    const float r = radius * s;
    const float edge = border * s;
    for (int k = 0; k < 4; ++k) {
      const float fx = (k & 1) ? .5f : 0.f, fy = (k & 2) ? .5f : 0.f;
      auto corner = [&](float w, C c) {
        const float x = inside.x + ((k & 1) ? inside.w - r : r - w), y = inside.y + ((k & 2) ? inside.h - r : r - w);
        icono({x, y, w, w}, hueco_, c[0], c[1], c[2], 1, fx, fy, fx + .5f, fy + .5f);
      };
      corner(r, rim);
      corner(r + edge, base);
    }
  };
  if (d.nowPlaying()) {
#include "now_playing_hud.inc"
  } else if (d.browsing()) {
#include "pad_library_hud.inc"
  } else for (int i = 0; i < (int)d.tiles.size(); ++i) {
    const auto &tile = d.tiles[i];
    const auto a = tile.action;
    const uint64_t focusKey = (a == A::Filter || a == A::Account) ? 1000 + i : tile.game >= 0 ? uint64_t(A::Count) + uint64_t(tile.game) : uint64_t(a);
    const float lit = anima(clv(415, d.section(), focusKey), i == d.focus ? 1.f : 0.f, .058f);
    const auto m = motion.tile(d, i, lit);
    const float beforeTile = alfaGlobal_;
    alfaGlobal_ *= m.alpha;
    const float lift = 4 * lit + m.lift;
    const float x = 52 + tile.x * cell - lift + m.dx, y = top + tile.y * rh - lift + m.dy, w = tile.w * cell - gap + 2 * lift,
                h = tile.h * rh - gap + 2 * lift;
    if (d.acceptsPointer()) consoleTiles_.push_back(box(x, y, w, h));
    const bool hero = d.section() == dashboard::Home && !i;
    const auto *game = tile.game >= 0 && tile.game < (int)d.games.size() ? &d.games[tile.game] : nullptr;
    C tint = accent;
    if (game && game->pixels && !game->pixels->empty()) {
      const auto &px = *game->pixels;
      C sum{};
      int n = 0;
      for (size_t t = 0; t + 3 < px.size(); t += 4 * 1949) {
        for (int k = 0; k < 3; ++k)
          sum[k] += px[t + k];
        ++n;
      }
      for (int k = 0; k < 3; ++k)
        sum[k] /= std::max(1, n) * 255.f;
      tint = mix(accent, sum, .66f);
    }
    if (lit > .006f) {
      for (int j = 3; j >= 1; --j)
        fill(box(x - j * 3, y - j * 3, w + j * 6, h + j * 6), 23 + j * 3, accent, .09f * lit);
    }
    fill(box(x, y, w, h), 22, mix(edge, light, lit));
    const float border = 1.25f + 2.6f * lit;
    const C surface = mix(card, tint, (hero ? .18f : .015f) + .105f * lit);
    const Rect inside = box(x + border, y + border, w - 2 * border, h - 2 * border);
    fill(inside, 22 - border, surface);
    if (hero) {
      const bool hasCover = game != nullptr;
      if (game && game->backdrop) {
        ImagenCpu bg{inside, askPanel_, game->backdrop->data(), 512, 256, (22 - border) * s, v_.size(), alfaGlobal_ * .88f * m.cover.alpha, false};
        imagenes_.push_back(bg);
      }
      if (!hasCover) {
        scene(inside, 22 - border, mix(edge, light, lit), border, .82f);
        fill(inside, 22 - border, base, .53f);
      }
      glow(x + w * .27f, y + h * .5f, w * .51f, h * .96f, tint, hasCover ? .12f : .07f);
      if (hasCover) {
        if (!art(*game, x + 40, y + 25, (h - 50) * .667f, h - 50, m.cover))
          glyph(box(x + 86, y + h / 2 - 46, 92, 92), icoMando_, ink, .8f);
      } else if (context.media && !context.game) {
        fill(box(x + 40, y + h / 2 - 47, 120, 88), 15, ink, .92f);
        fill(box(x + 47, y + h / 2 - 40, 106, 74), 9, base, .95f);
        glyph(box(x + 76, y + h / 2 - 27, 48, 48), icoDerecha_, light);
        fill(box(x + 75, y + h / 2 + 50, 50, 6), 3, ink);
      } else
        glyph(box(x + 44, y + h / 2 - 57, 114, 114), icoMando_, white, .95f);
      const float ix = x + (hasCover ? 250 : 187), tw = x + w - ix - 24;
      const std::string heading = game ? game->name
                                       : (!d.mediaTitle.empty() ? d.mediaTitle
                                          : d.playing           ? (context.game ? idioma::tr("Juego") : idioma::tr("Reproducción"))
                                                                : title(a));
      const std::string eyebrow = d.playing ? (d.mediaTitle.empty() && !game ? d.output : status)
                                            : (game && game->recent ? idioma::tr("Última partida") : idioma::tr("Juegos"));
      glyph(box(ix, y + 44, 29, 26), context.media && !context.game ? icoFondos_ : icoMando_, ink);
      txt(eyebrow, ix + 40, y + 43, 22, tw - 40, ink, 1, true);
      lines(heading, ix, y + h * .49f, heading.size() > 34 ? 32 : 39, tw, white, 3);
      const std::string prompt = a == A::Library ? idioma::tr("Abrir") : title(a);
      glyph(box(ix, y + h - 67, 26, 26), a == A::Resume ? icoAtras_ : icoDerecha_, white);
      txt(prompt, ix + 40, y + h - 70, 24, tw - 40, white, 1, true);
    } else {
      const bool large = h > 192;
      const float icon = large ? 66 : 56;
      if (a == A::Background) {
        scene(inside, 22 - border, mix(edge, light, lit), border, .76f);
        fill(inside, 22 - border, base, .39f);
      } else {
        const float lightX = large ? x + w * .30f : x + w * .25f;
        glow(lightX, y + (large ? h * .30f : h * .50f), w * (large ? .60f : .48f), h * (large ? .58f : .96f), tint, .061f + .06f * lit);
      }
      const float ix = x + 24, iy = y + (large ? 29 : (h - icon) / 2);
      glyph(box(ix, iy, icon, icon), symbol(a), a == A::Background ? white : light);
      std::string sub;
      if (a == A::Console)
        sub = idioma::tr("Pantalla completa");
      if (a == A::Display)
        sub = status;
      if (a == A::Exclude3D)
        sub = st_.desktop3DApp;
      if (a == A::Fps)
        sub = d.fps;
      if (a == A::FrameGen || a == A::Smooth)
        sub = d.generator;
      if (a == A::Library && !d.games.empty())
        sub = d.games.size() == 1 ? idioma::tr("1 juego") : idioma::trf("{} juegos", {std::to_string(d.games.size())});
      std::string label = title(a);
      if (a == A::Account) {
        label = d.accounts[tile.source].second;
        sub = idioma::tr("Cuentas y descargas");
      }
      if (a == A::Filter) {
        label = tile.source < 0 ? idioma::tr("Todos los juegos") : d.sources[tile.source].name;
        const int n = tile.source < 0 ? int(d.games.size()) : d.sources[tile.source].count;
        sub = n == 1 ? idioma::tr("1 juego") : idioma::trf("{} juegos", {std::to_string(n)});
      }
      if (a == A::Stores && d.games.empty()) sub = idioma::tr("Sin juegos instalados");
      const float tx = large ? ix : ix + icon + 20, room = x + w - tx - 18;
      const float cy = large ? y + h - 59 : y + h * .5f;
      lines(label, tx, cy - (sub.empty() ? 0 : 15), large ? 29 : (sub.empty() ? 25 : 23), room, white);
      if (!sub.empty())
        txt(sub, tx, cy + 16, 19, room, dim);
    }
    alfaGlobal_ = beforeTile;
  }
  if (motion.confirm > 0) {
    const float beforePrompt = alfaGlobal_;
    alfaGlobal_ *= motion.confirm;
    const float shift = motion.confirmY;
    fill(askPanel_, 36, base, .71f);
    fill(box(334, 265 + shift, 772, 290), 24, accent);
    fill(box(337, 268 + shift, 766, 284), 21, card);
    if (motion.confirmGame >= 0 && motion.confirmGame < (int)d.games.size()) {
      const auto &g = d.games[motion.confirmGame];
      if (!art(g, 375, 304 + shift, 141, 211, motion.confirmCover))
        glyph(box(392, 345 + shift, 106, 106), icoMando_, light);
      if (d.acceptsPointer() && d.confirming)
        consoleKeys_.push_back({box(334, 265 + shift, 772, 290), pad::A});
      txt(idioma::tr("Jugar"), 562, 315 + shift, 27, 490, light, 1, true);
      lines(g.name, 562, 421 + shift, 40, 504, white, 3);
    }
    alfaGlobal_ = beforePrompt;
  }
  if (d.picking()) {
    consoleKeys_.clear();
    fill(askPanel_, 36, base, .84f);
    fill(box(317, 255, 806, 325), 30, light);
    fill(box(320, 258, 800, 319), 27, card);
    glow(720, 382, 710, 411, accent, .18f);
    const auto &choice = d.outputs[d.screen];
    txt(idioma::tr("Mover el Hub"), 720, 290, 31, 590, ink, 1, true, true);
    txt(choice.first, 720, 365, 54, 530, white, 1, true, true);
    txt(choice.second, 720, 443, 23, 535, ink, 1, false, true);
    txt(std::to_string(d.screen + 1) + " / " + std::to_string(d.outputs.size()), 720, 511, 23, 300, dim, 1, true, true);
    if (d.outputs.size() > 1) {
      key(pad::LT, 381, 410, 65);
      key(pad::RT, 994, 410, 65);
      if (d.acceptsPointer()) {
        consoleKeys_.push_back({box(346, 337, 125, 154), pad::LT});
        consoleKeys_.push_back({box(969, 337, 125, 154), pad::RT});
      }
    }
    if (d.acceptsPointer()) consoleKeys_.push_back({box(481, 344, 478, 140), pad::A});
  }
  fill(box(52, 736, 1336, 1.5f), .6f, edge);
  const bool east = st_.padConfirmEast;
  auto hint = [&](pad::Button button, float x, const std::string &label, float maxW) {
    if (d.acceptsPointer()) {
      const auto logical = east && (button == pad::A || button == pad::B) ? (button == pad::A ? pad::B : pad::A) : button;
      consoleKeys_.push_back({box(x - 5, 747, maxW + 49, 56), logical});
    }
    key(button, x, 776, 32);
    txt(label, x + 44, 762, 22, maxW, ink, 1, true);
  };
  hint(east ? pad::B : pad::A, 52, d.nowPlaying() ? idioma::tr("Volver al juego") : (d.confirming || d.browsing()) ? idioma::tr("Jugar") : idioma::tr("Seleccionar"), 180);
  hint(east ? pad::A : pad::B, 299, (d.confirming || d.picking()) ? idioma::tr("Cancelar") : d.console && !d.nested() ? idioma::tr("Escritorio") : idioma::tr("Atrás"), 145);
  if (!d.confirming && !d.picking()) {
    const auto selected = d.current().action;
    if (d.browsing()) {
      hint(pad::X, 509, idioma::tr("Tienda de Steam"), 197);
      hint(pad::Y, 778, idioma::tr(d.listView ? "Carrusel" : "Vista de lista"), 221);
      if (d.letters.size() > 1) {
        if (d.acceptsPointer()) {
          consoleKeys_.push_back({box(1109, 745, 86, 61), pad::LT});
          consoleKeys_.push_back({box(1320, 745, 86, 61), pad::RT});
        }
        key(pad::LT, 1124, 776, 53);
        key(pad::RT, 1335, 776, 53);
        txt("A – Z", 1255, 762, 23, 140, ink, 1, true, true);
      }
    } else {
      if (d.settingsHint()) hint(pad::Y, 510, idioma::tr("Ajustes"), 164);
      const bool application = selected == A::Exclude3D && d.notice.empty();
      const std::string info = d.storeView ? idioma::tr("Tiendas") : status;
      txt(application ? st_.desktop3DApp : d.notice.empty() ? info : d.notice, 1080, 762, 22, 610, application ? light : dim, 1, true, true);
    }
  }
  alfaGlobal_ = oldAlpha;
  fuente_ = oldFont;
}
