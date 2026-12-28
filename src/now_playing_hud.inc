// Keep the game intro's glass, jacket proportions and sampled colours. Only
// the central game is an action. No hit regions exist on the rear covers.
const auto m = motion.tile(d, 0, 1.f);
const float old = alfaGlobal_;
alfaGlobal_ *= m.alpha;
const float cx = 720 + m.dx, cy = 457 + m.dy;
for (int i = std::min(4, int(d.games.size())-1); i >= 1; --i) {
  const float side = i % 2 ? -1.f : 1.f;
  const bool far = i > 2;
  const float h = far ? 261 : 311, w = h * (2.f/3);
  dashboard::CoverMotion pose;
  pose.tiltY = -side * (far ? .52f : .32f);
  pose.alpha = far ? .57f : .82f;
  art(d.games[i], cx + side*(far ? 568 : 458) - w*.5f, cy - h*.5f, w, h, pose, true);
}
const auto *game = d.games.empty() ? nullptr : &d.games.front();
glow(cx, cy, 895, 435, accent, .15f);
if (game && game->panel) {
  const auto &p = *game->panel;
  const float scale = 880.f/p.w;
  const float left = cx - p.center*scale, y = cy - .5f*p.h*scale;
  const auto mat = box(left, y, p.w*scale, p.h*scale);
  imagenes_.push_back({mat, askPanel_, p.rgba.data(), p.w, p.h, 1.f, v_.size(), alfaGlobal_, false});
  if (p.coverW > 0)
    art(*game, left+p.coverX*scale, y+p.coverY*scale, p.coverW*scale, p.coverH*scale, m.cover);
} else {
  txt(idioma::tr("Jugando ahora"), cx, cy-62, 25, 536, light, 1, true, true);
  txt(game ? game->name : idioma::tr("Juego"), cx, cy-14, 38, 536, white, 1, true, true);
}
alfaGlobal_ = old;
