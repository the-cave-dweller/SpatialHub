// Games shares the dashboard surface, controller bindings and prompt layer.
const int count = int(d.tiles.size()), initial = d.currentLetter();
const auto &selected = d.games[d.current().game];
const std::string progress = std::to_string(d.position + 1) + " / " + std::to_string(d.order.size());
const int groups = int(d.letters.size());
const float step = games::stripStep(groups, band, 46);
const float first = games::stripY(0, groups, band, 46) + top;
// The wheel handoff runs in the same frame. Its phase must never receive a letter index.
const float marker = first + step * anima(clv(418), float(initial), .048f, std::min(4.f, float(groups)));
for (int i = 0; i < groups; ++i) {
  const float cy = first + i * step;
  const float wave = games::wave((cy - marker) * (30.f / step));
  const float size = std::min(20.f + 10.f * wave, step * (.73f + .17f * wave));
  const float cx = 73 + 23 * wave;
  if (wave > .02f) glow(cx, cy, 96, step * 1.8f, accent, .25f * wave);
  txt(d.letters[i].label, cx, cy - size * .6f, size, 48, mix(ink, light, wave), .64f + .36f * wave, true, true);
  if (d.acceptsPointer()) consoleLetters_.push_back(box(47, cy - step / 2, 78, step));
}
auto shortcut = [&](float y, pad::Button button, Rect icon, const std::string &label, const std::string &detail) {
  const Rect area = box(1182, y, 206, 143);
  if (d.acceptsPointer()) consoleKeys_.push_back({area, button});
  fill(area, 21, edge);
  fill(box(1183.5f, y + 1.5f, 203, 140), 20, mix(card, accent, .06f));
  glow(1247, y + 52, 166, 130, accent, .135f);
  key(button, 1330, y + 33, button == pad::R3 ? 43 : 32);
  glyph(box(1204, y + 17, 43, 43), icon, light);
  lines(label, 1204, y + (detail.empty() ? 96 : 86), 22, 170, white);
  if (!detail.empty()) txt(detail, 1204, y + 110, 16, 161, dim);
};
shortcut(237, pad::X, icoGlobo_, idioma::tr("Tienda de Steam"), "");
shortcut(395, pad::R3, icoCapas_, idioma::tr("Tiendas"), d.filter.empty() ? idioma::tr("Todos los juegos") : d.filter);
shortcut(553, pad::Y, icoMando_, idioma::tr(d.listView ? "Carrusel" : "Vista de lista"), "");

auto jacketArt = [&](const dashboard::Game &game, float cx, float cy, float w, float h, const dashboard::CoverMotion &pose) {
  if (art(game, cx - w / 2, cy - h / 2, w, h, pose)) return;
  const Rect empty = box(cx - w / 2, cy - h / 2, w, h);
  paisaje(empty, 1, .83f, 10 * s, card.data(), accent.data());
  fill(empty, 10, base, .37f);
  glyph(box(cx - w * .15f, cy - h * .24f, w * .30f, w * .28f), icoMando_, ink);
  lines(game.name, cx - w * .42f, cy + h * .14f, std::min(25.f, w * .15f), w * .84f, white, 3);
};
if (d.acceptsPointer()) consoleTiles_.resize(count);
const auto tint = [&] {
  C c = accent;
  if (selected.pixels && selected.width > 1 && selected.height > 1)
    attract::coverGlow(selected.pixels->data(), selected.width, selected.height, c.data());
  return mix(accent, c, .62f);
}();
if (d.listView) {
  glow(310, 465, 640, 660, tint, .34f);
  const auto m = motion.tile(d, d.focus, 1);
  jacketArt(selected, 309 + m.dx, 451 + m.dy, 258, 387, m.cover);
  const auto search = box(163,659,176,52);
  if (d.acceptsPointer()) consoleKeys_.push_back({search,pad::L3});
  fill(search,16,mix(card,accent,.12f));
  key(pad::L3,177,685,38);
  txt(idioma::tr("Buscar"),225,672,21,103,white,1,true);
  txt(progress,402,673,20,114,ink,1,true,true);
  // One continuous list. Only the focused row needs a surface.
  constexpr float stride = 80, rowH = 74;
  for (int i = 0; i < count; ++i) {
    const auto &tile = d.tiles[i];
    const auto &g = d.games[tile.game];
    const float lit = anima(clv(417, tile.game), i == d.focus ? 1.f : 0.f, .046f);
    const auto row = motion.tile(d, i, lit);
    const float at = i + motion.slide, y = top + stride * at;
    const float fade = std::clamp(std::min(at + 1, count - at), 0.f, 1.f);
    const float x = 493 + 18 * lit + row.dx;
    const float before = alfaGlobal_;
    alfaGlobal_ *= fade * row.alpha;
    if (d.acceptsPointer() && fade > .8f) consoleTiles_[i] = box(x, y, 625, rowH);
    if (lit > .003f) {
      fill(box(x, y, 625, rowH), 15, mix(card, accent, .22f), .94f * lit);
      fill(box(x, y + 13, 4, 48), 2, light, lit);
      glyph(box(x + 574, y + 23, 28, 28), icoDerecha_, light, lit);
    }
    if (!art(g, x + 17, y + 8, 38, 57, {}))
      glyph(box(x + 17, y + 18, 38, 36), icoMando_, dim);
    txt(g.name, x + 73, y + 9, 24, 484, mix(ink, white, lit), 1, true);
    txt(g.store, x + 74, y + 41, 18, 480, mix(dim, light, lit));
    alfaGlobal_ = before;
  }
} else {
  glow(644, 435, 1060, 641, tint, .30f);
  glow(644, 594, 886, 124, tint, .19f);
  // Paint the outer sleeves first and the nearest one last as the row turns.
  std::array<int, dashboard::Model::capacity> indices{};
  for (int i = 0; i < count; ++i) indices[i] = i;
  const auto distance = [&](int i) { return float(i - d.focus) + motion.slide; };
  for (int i = 1; i < count; ++i)
    for (int j = i; j > 0 && std::abs(distance(indices[j])) > std::abs(distance(indices[j - 1])); --j)
      std::swap(indices[j], indices[j - 1]);
  for (int k = 0; k < count; ++k) {
    const int i = indices[k];
    const auto &game = d.games[d.tiles[i].game];
    const auto frame = dashboard::jacket(distance(i));
    const auto m = motion.tile(d, i, i == d.focus);
    const float cx = frame.cx + m.dx, cy = frame.cy + m.dy;
    const float before = alfaGlobal_;
    alfaGlobal_ *= m.alpha * frame.alpha;
    auto pose = m.cover;
    pose.tiltY += frame.tilt + motion.turnTilt();
    if (d.acceptsPointer()) {
      if (frame.alpha > .2f)
        consoleTiles_[i] = box(cx - frame.w / 2, cy - frame.h / 2, frame.w, frame.h);
    }
    glow(cx, cy + frame.h * .49f, frame.w * 1.53f, 50, tint, .27f);
    jacketArt(game, cx, cy, frame.w, frame.h, pose);
    alfaGlobal_ = before;
  }
  fill(box(614, 607, 60, 4), 2, light);
  txt(selected.name, 644, 622, 36, 940, white, 1, true, true);
  txt(selected.store + "    ·    " + d.letters[initial].label + "    ·    " + progress, 644, 674, 21, 910, ink, 1, true, true);
}
