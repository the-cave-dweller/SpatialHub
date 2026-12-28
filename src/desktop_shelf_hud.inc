// The starred games beside the feature, laid out as Console's carousel.
// The band is the grid's first row: it scrolls with the covers, under the toolbar.
{
  const auto band = shelfBand(panelCuerpo_.w, panelCuerpo_.h);
  const float header = toolbar(panelCuerpo_.w);
  const Rect area{panelCuerpo_.x + band.x, origin + band.y - corr, band.w, band.h};
  const Rect shown{panelCuerpo_.x, panelCuerpo_.y + header, panelCuerpo_.w, panelCuerpo_.h - header};
  const Rect outer = recorte_;
  recorte_ = {shown.x, shown.y - subeEntra, shown.w, shown.h};
  // A jacket under the pointer grows past the band. While the band sits right
  // under the toolbar, its pictures may rise over that strip.
  const float rise = std::clamp(14.f - (shown.y - area.y), 0.f, 14.f);
  const Rect pictures{shown.x, shown.y + desplazAntes - rise, shown.w, shown.h + rise};
  const auto &rows = st_.library.shelf;
  shelfRevision_ = st_.library.revision;
  const bool held = st_.library.shelfMenu.has_value() && shelfCount_ == int(rows.size());
  const int count = int(rows.size());
  const float caption = 26, front = band.h - caption - 10;
  const int reach = shelfReach(band.w, front);
  // A row longer than what fits turns as a ring, as Console's does. A shorter
  // one keeps its ends. `shelfFocus_` counts turns past either end of a ring.
  const bool ring = shelfRing_ = count > 2 * reach + 1;
  const auto offset = [&](float from, float to) {
    const float d = to - from;
    return ring ? d - float(count) * std::round(d / float(count)) : d;
  };
  // Bring the featured game to the front when it is starred, the short way
  // round. A game picked from the grid below leaves the row where it was.
  const int picked = st_.library.shelfFeatured;
  const bool reachable = dentro && !running && !st_.library.modal();
  const bool within = reachable && area.inside(mx_, my_);
  // The part of the band in sight takes the wheel.
  const float bandTop = std::max(area.y, shown.y), bandEnd = std::min(area.y + area.h, shown.y + shown.h);
  if (reachable && bandEnd > bandTop) shelfArea_ = {area.x, bandTop, area.w, bandEnd - bandTop};
  if (shelfCount_ != count) {
    shelfFocus_ = picked >= 0 ? picked : count / 2;
    shelfPicked_ = shelfAsked_ = picked;
    shelfDrift_ = 0, shelfStill_ = -1e9f;
  } else if (picked != shelfAsked_) {
    // A click on a jacket may be the first of two. The row waits for the
    // second before it turns, so the jacket stays under the pointer.
    shelfAsked_ = picked;
    shelfHeld_ = within && animar_ ? tAnim_ + .40 : tAnim_;
    if (within) shelfStill_ = mx_;
  }
  if (!held && shelfPicked_ != shelfAsked_) {
    if (!animar_ || tAnim_ >= shelfHeld_ || tAnim_ < shelfHeld_ - .40) {
      if (shelfAsked_ >= 0) shelfFocus_ += int(std::lround(offset(float(shelfFocus_), float(shelfAsked_))));
      shelfPicked_ = shelfAsked_;
    } else animando_ = true;
  }
  // Towards either end of the band the pointer carries the row that way, the
  // faster the nearer the end. Over the jacket in front it stays put, and a
  // click holds it until the pointer moves on.
  if (std::abs(mx_ - shelfStill_) > 14) shelfStill_ = -1e9f;
  const float still = front / 3 + 12, lead = mx_ - (area.x + area.w * .5f);
  const bool carried = within && shown.inside(mx_, my_) && animar_ && count > 1 && shelfStill_ < -1e8f &&
                       shelfPicked_ == shelfAsked_ && my_ >= area.y + 24 && my_ < area.y + band.h - caption;
  const float pace = shelfPace(std::abs(lead), still, area.w * .5f);
  if (carried && pace > 0) {
    float to = float(shelfFocus_) + shelfDrift_ + (lead < 0 ? -pace : pace) * dtAnim_;
    if (!ring) to = std::clamp(to, 0.f, float(count - 1));
    shelfFocus_ = int(std::lround(to));
    shelfDrift_ = to - float(shelfFocus_);
    // At the end of a row there is nothing left to draw again.
    if (ring || (lead < 0 ? to > 0 : to < float(count - 1))) animando_ = true;
  } else if (!held) shelfDrift_ = 0;   // It comes to rest on the nearest jacket.
  if (!ring) shelfFocus_ = std::clamp(shelfFocus_, 0, count - 1);
  shelfCount_ = count;
  // Keep the clicked jacket still, even halfway through a turn.
  const float at = shelfPosition_ = anima(clv(432), held ? shelfPosition_ : float(shelfFocus_) + shelfDrift_,
                                          .075f, std::max(1.f, float(count)));
  struct Jacket { int k; Sleeve s; Rect box; };
  std::vector<Jacket> jackets;
  const float cx = area.x + area.w * .5f, cy = area.y + 6 + front * .5f;
  jackets.reserve(std::min(count, 2 * reach + 2));
  shelfCandidates(count, reach, at, [&](int k) {
    const float d = offset(at, float(k));
    if (std::abs(d) > float(reach) + .5f) return;
    const auto s = sleeve(d, front, float(reach));
    if (s.alpha > .004f) jackets.push_back({k, s, {cx + s.x - s.w * .5f, cy + s.y - s.h * .5f, s.w, s.h}});
  });
  // Nearest first: the order of the pointer targets. Painted in reverse.
  std::sort(jackets.begin(), jackets.end(), [&](const Jacket &a, const Jacket &b) {
    return std::abs(offset(at, float(a.k))) < std::abs(offset(at, float(b.k)));
  });
  const bool live = within && shown.inside(mx_, my_);
  int over = -1;
  for (const auto &j : jackets) {
    shelfBoxes_.push_back({rows[size_t(j.k)], j.box});
    if ((live && over < 0 && j.box.inside(mx_, my_)) ||
        (st_.library.shelfMenu && rows[size_t(j.k)] == st_.library.row)) over = j.k;
  }
  const auto savedShelfFont = fuente_;
  if (hayBarlow_) fuente_ = 2;
  icono({area.x + 2, area.y + 1, 14, 14}, icoStar_, dim[0], dim[1], dim[2], 1);
  textoCabe(idioma::tr("Favoritos"), area.x + 21, area.y, 13, std::max(0.f, area.w * .5f - front * .5f - 27), dim[0], dim[1], dim[2], 1);
  // Two arrows facing the heading turn the row a jacket at a time. In a row
  // with ends, the one that leads nowhere is left out.
  if (count > 1) {
    const float wide = 28, tall = 24;
    for (int dir : {-1, 1}) {
      if (!ring && (dir < 0 ? shelfFocus_ <= 0 : shelfFocus_ >= count - 1)) continue;
      const Rect box{area.x + area.w - (dir < 0 ? 2 * wide + 4 : wide), area.y - 3, wide, tall};
      shelfArrows_.push_back({dir, box});
      const float lit = realce(clv(435, uint64_t(dir + 1)), reachable && shown.inside(mx_, my_) && box.inside(mx_, my_));
      desktopField(box, 9, lit);
      icono({box.x + (wide - 14) * .5f, box.y + (tall - 14) * .5f, 14, 14}, dir < 0 ? icoChevronIzq_ : icoChevronDer_,
            mezcla(dim[0], panelLight[0], lit), mezcla(dim[1], panelLight[1], lit), mezcla(dim[2], panelLight[2], lit), 1);
    }
  }
  panelGlow({cx - front * .95f, cy + front * .26f, front * 1.9f, front * .36f}, .22f);
  for (auto j = jackets.rbegin(); j != jackets.rend(); ++j) {
    const auto &item = st_.items[size_t(rows[size_t(j->k)])];
    const bool chosen = j->k == picked;
    const float lit = realce(clv(433, uint64_t(j->k)), over == j->k);
    const float seen = j->s.alpha * mezcla(j->s.light, 1, lit);
    const Rect box = j->box;
    if (item.img && item.imgW > 1 && item.imgH > 1) {
      // The sleeve keeps the cover's own shape.
      const float ratio = float(item.imgW) / float(item.imgH);
      const float w = std::min(box.w, box.h * ratio), h = w / ratio;
      const Rect art{box.x + (box.w - w) * .5f, box.y + (box.h - h) * .5f - (animar_ ? 3 * lit : 0), w, h};
      for (int n = 3; n > 0; --n)
        mask9({art.x - 2 * n, art.y + 4 - n, art.w + 4 * n, art.h + 4 * n}, 1, 9.f + 2 * n, 0, 0, 0, .13f * seen);
      ImagenCpu image{{art.x, art.y + desplazY_, art.w, art.h}, pictures, item.img->data(), item.imgW, item.imgH, 9, v_.size(), alfaGlobal_ * seen, false};
      image.incY = j->s.yaw * (1 - .5f * lit);
      image.escala = 1 + .045f * lit;
      image.filo = chosen ? 2.4f : 1.6f + .8f * lit;
      image.filoAlfa = chosen ? 1.f : .62f + .38f * lit;
      const bool own = !chosen && item.glow[0] + item.glow[1] + item.glow[2] > 0;
      for (int c = 0; c < 3; ++c) image.filoColor[c] = own ? mezcla(panelLight[c], item.glow[c], lit) : panelLight[c];
      image.brilloX = .30f;
      image.brilloY = .22f;
      image.brillo = .05f + .13f * lit;
      // A single sweep as the pointer comes in, as on the covers below.
      const float pass = anima(clv(434, uint64_t(j->k)), over == j->k ? 1.f : 0.f, over == j->k ? .185f : .040f, 1.f, 0.f);
      if (over == j->k && pass > 0 && pass < 1) image.sheen = {-.24f + 1.63f * pass, .40f * lit};
      imagenes_.push_back(image);
    } else {
      const float before = alfaGlobal_;
      alfaGlobal_ *= seen;
      mask9(box, 1, 10, hex(pal_.elevado, 0), hex(pal_.elevado, 1), hex(pal_.elevado, 2), 1);
      panelGlow(box, .29f + .17f * lit);
      const float size = std::min(40.f, box.w * .5f);
      icono({box.x + (box.w - size) * .5f, box.y + (box.h - size) * .5f, size, size}, icoMando_, panelLight[0], panelLight[1], panelLight[2], .84f);
      alfaGlobal_ = before;
    }
  }
  // The name of the one under the pointer, or of the one in front.
  const int named = over >= 0 ? over : jackets.empty() ? std::clamp(shelfFocus_, 0, count - 1) : jackets.front().k;
  const float base = area.y + band.h - caption;
  mask9({cx - 18, base, 36, 3}, 0, 1.5f, panelLight[0], panelLight[1], panelLight[2], 1);
  const auto *nameInk = over >= 0 || named == picked ? panelLight : ink;
  textoCabe(st_.items[size_t(rows[size_t(named)])].rotulo, cx, base + 7, 15, area.w - 12, nameInk[0], nameInk[1], nameInk[2], 1, true);
  fuente_ = savedShelfFont;
  recorte_ = outer;
}
