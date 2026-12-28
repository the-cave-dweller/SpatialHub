// Feature and covers share the same viewport and scroll offset.
using namespace desktophome;
const Rect b = z.caja;
const bool hero = i == 0;
const bool selected = !hero && it.propio;
const bool hot = hovFila && !it.gris && !running;
const float lit = realce(clv(425, kf), hot);
const float radius = hero ? 19.f : 12.f;
const float edge = selected ? 2.5f : 1.f + lit;
const bool tilt = !hero && animar_ && !it.gris && it.img && it.imgW > 1 && it.imgH > 1;
const float rimLight = selected ? 1.f : hero ? .32f + .25f*lit : tilt ? 0.f : lit;
auto rim = [&](int c) { return mezcla(hex(pal_.filo, c), panelLight[c], rimLight); };
// An illustrated cover owns its rim. Avoid a second stationary frame
// under the projected artwork as it leaves the plane of the grid.
const bool illustrated = !hero && it.img && it.imgW > 1 && it.imgH > 1;
if (selected || lit > .004f) panelGlow(b, selected ? .28f : .19f*lit);
if (!illustrated) mask9(b,1,radius,rim(0),rim(1),rim(2),1);
const Rect inner{b.x+edge,b.y+edge,b.w-2*edge,b.h-2*edge};
auto bg = [&](int c) { return hex(pal_.elevado,c); };
if (!illustrated) mask9(inner,1,radius-edge,bg(0),bg(1),bg(2),1);
const Rect clip{body.x, body.y + desplazAntes, body.w, body.h};
const auto savedFont = fuente_;
if (hayBarlow_) fuente_ = 2;
const Rect inactive{-1e6f,-1e6f,0,0};
z.agarre = z.pista = inactive;
z.subs.assign(5, inactive);
ImagenCpu surface{};
const auto poster = [&](Rect space, float r, bool shine) {
  const auto &pixels = hero ? st_.libraryPoster : it.img;
  const int w = hero ? st_.posterW : it.imgW, h = hero ? st_.posterH : it.imgH;
  const float ratio = w > 1 && h > 1 ? float(w)/h : 2.f/3;
  const float pw = std::min(space.w, space.h*ratio), ph = pw/ratio;
  const float lift = animar_ && !hero ? 3.f*lit : 0.f;
  const Rect art{space.x+(space.w-pw)*.5f,space.y+(space.h-ph)*.5f-lift,pw,ph};
  surface.caja = art;
  if (pixels && w > 1 && h > 1) {
    ImagenCpu image{{art.x,art.y+desplazY_,pw,ph},clip,pixels->data(),w,h,r,v_.size(),alfaGlobal_,false};
    if (shine) {
      image.filo = 2.6f + 1.1f*lit;
      image.filoAlfa = selected ? 1.f : lit;
      for (int c=0; c<3; ++c) image.filoColor[c] = panelLight[c];
    }
    if (tilt && shine) {
      const auto axis = [&](int key, float position) {
        return anima(clv(key,kf), hot ? std::clamp(2.f*position-1.f,-1.f,1.f) : 0.f,.063f,2.f,0.f);
      };
      const float tx = axis(21,(mx_-art.x)/pw), ty = axis(22,(my_-art.y)/ph);
      image.incY = tx*.32f;
      image.incX = -ty*.218f;
      // Allow the top rim to tilt into the gap below the toolbar, never
      // into the controls. A scrolled-off row stays clipped as before.
      if (b.y >= body.y && b.y < body.y+8) {
        image.recorte.y -= 8;
        image.recorte.h += 8;
      }
      image.escala = 1.f+.072f*lit;
      // Keep the projected edges inside the gap above the caption.
      if (lit > .001f || tx != 0 || ty != 0) {
        const float center = image.caja.y+ph*.5f;
        const float upper = center-(b.y+desplazY_-8);
        const float lower = space.y + space.h + desplazY_ + 5 - center;
        float fit = 1;
        for (float x : {-image.filo, pw+image.filo}) for (float y : {-image.filo, ph+image.filo}) {
          float sy;
          proyecta(image, image.caja.x+x, image.caja.y+y, nullptr, &sy);
          if (sy < center) fit = std::min(fit, upper/(center-sy));
          if (sy > center) fit = std::min(fit, lower/(sy-center));
        }
        image.escala *= fit;
      }
      const bool own = !selected && it.glow[0]+it.glow[1]+it.glow[2] > 0;
      for (int c=0; c<3; ++c)
        image.filoColor[c] = own ? it.glow[c] : panelLight[c];
      // A single sweep on entry. The pointer highlight remains after it passes.
      const float pass = anima(clv(421,kf),hot ? 1.f : 0.f,hot ? .185f : .040f,1.f,0.f);
      if (hot && pass > 0 && pass < 1) image.sheen = {-.24f + 1.63f*pass,.46f*lit};
      image.brilloX = .5f+.5f*tx;
      image.brilloY = .5f+.5f*ty;
      image.brillo = lit*.23f;
    }
    surface = image;
    surface.caja = art; // Hit testing and vector drawing use local panel coordinates.
    imagenes_.push_back(image);
  } else {
    panelGlow(art,.29f+.17f*lit);
    const float d = std::min(46.f, art.w*.52f)*(1+.12f*lit);
    icono({art.x+(pw-d)*.5f,art.y+(ph-d)*.5f,d,d},icoMando_,panelLight[0],panelLight[1],panelLight[2],.84f);
  }
  if (!hero && art.y+ph*.5f > body.y && art.y+ph*.5f < body.y+body.h)
    coverBoxes_.push_back({int(i),art});
};
if (hero && it.gris) {
  const float center = b.x + b.w*.5f, middle = b.y + b.h*.5f;
  panelGlow(inner,.18f);
  icono({center-24,middle-62,48,48},icoMando_,panelLight[0],panelLight[1],panelLight[2],1);
  textoCabe(it.rotulo,center,middle,20,b.w-28,1,1,1,1,true);
  float line = middle+34;
  for (const auto &part : renglones(it.nota,15,b.w-40)) {
    textoCabe(part,center,line,15,b.w-40,dim[0],dim[1],dim[2],1,true);
    line += 19;
  }
} else if (hero) {
  const float scale = std::clamp(std::min(b.w/411.f,b.h/222.f),.68f,1.f);
  const float inset = 17*scale, gapX = 8*scale, size = 43*scale;
  const float label = b.x+inset, space = b.w-2*inset, barY = b.y+b.h-inset-size;
  if (it.img && it.img != st_.libraryPoster) {
    ImagenCpu scene{{inner.x,inner.y+desplazY_,inner.w,inner.h},clip,it.img->data(),
                    it.imgW,it.imgH,radius-edge,v_.size(),alfaGlobal_*.65f,false};
    scene.coverShade = inner.h;
    if (animar_) {
      const float pass = anima(clv(475,kf),hot ? 1.f : 0.f,.22f,1.f,0.f);
      if (hot && pass > 0 && pass < 1) scene.sheen = {-.3f+1.7f*pass,.22f*lit};
    }
    imagenes_.push_back(scene);
  } else panelGlow(inner,.22f);
  const float top = b.y+inset, usable = barY-top-13*scale;
  const float portrait = std::min(space*.38f, usable*2/3);
  poster({label,top,portrait,usable},9*scale,false);
  const float titleX = label+portrait+inset, width = space-portrait-inset, fs = 26*scale;
  const auto lines = renglones(it.rotulo,fs,width);
  const int count = std::clamp(int(lines.size()),1,std::clamp(int((usable/scale-25)/30),1,3));
  float line = top+std::max(0.f,(usable-(count*30+26)*scale)*.55f);
  textoCabe(it.nota+"  ·  "+it.pastilla,titleX,line,15*scale,width,panelLight[0],panelLight[1],panelLight[2],1);
  line += 25*scale;
  for (int n=0; n<count && n<int(lines.size()); ++n) {
    textoCabe(lines[n]+(n==count-1 && int(lines.size())>count ? "…" : ""),titleX,line,fs,width,1,1,1,1);
    line += 30*scale;
  }
  const bool regular = !it.hidden && !it.notInstalled;
  const float mode = it.noChip ? 0.f : 60*scale+gapX;
  const float play = space-mode-(regular ? 2*(size+gapX) : 0);
  if (!it.valorTexto.empty()) {
    const Rect action{label,barY,play,size};
    if (it.hidden) z.subs[Visibility-1] = action;
    else z.pista = action;
    const float hover = realce(clv(427,kf),hot && action.inside(mx_,my_));
    panelGlow({label-6,barY-7,play+12,size+14},.17f+.28f*hover);
    auto fill = [&](int c) { return mezcla(panelLight[c],1,.33f*hover); };
    mask9(action,1,12*scale,fill(0),fill(1),fill(2),1);
    const auto &symbol = it.hidden ? icoEye_ : it.notInstalled ? icoBajar_ : icoDerecha_;
    icono({label+9*scale,barY+11*scale,21*scale,21*scale},symbol,.04f,.08f,.13f,1);
    textoCabe(it.valorTexto,label+play*.5f+9*scale,barY+11*scale,17*scale,play-40*scale,.04f,.08f,.13f,1,true);
  }
  if (it.valorTexto.empty())
    textoCabe(idioma::tr("Esta herramienta no está instalada en el equipo"),label,barY+10*scale,14*scale,
              space,dim[0],dim[1],dim[2],1);
  if (regular) {
    const float x = label+play+gapX;
    if (!it.noChip) {
      const Rect r{x,barY,mode-gapX,size};
      z.subs[Mode-1] = r;
      desktopField(r,12*scale,realce(clv(428,kf),hot && r.inside(mx_,my_)),it.valor);
      textoCabe(it.valor ? "3D" : "2D",x+r.w*.5f,barY+11*scale,17*scale,r.w-6,1,1,1,1,true);
    }
    for (int action : {Profile, Star}) {
      const Rect r{x+mode+(action==Star ? size+gapX : 0),barY,size,size};
      z.subs[action-1] = r;
      const bool over = hot && r.inside(mx_,my_);
      desktopField(r,12*scale,realce(clv(action==Star ? 430 : 429,kf),over),action==Star && it.favourite);
      icono({r.x+size*.24f,r.y+size*.24f,size*.52f,size*.52f},action==Star ? icoStar_ : icoEnchufe_,1,1,1,1);
      if (over) ayudaRaton = action==Star ? idioma::tr(it.favourite ? "Quitar de favoritos" : "Añadir a favoritos") : idioma::tr("Integraciones");
    }
  }
} else {
  const float caption = it.notInstalled && !it.hidden ? 43.f : std::min(26.f,b.h*.18f);
  poster({inner.x,inner.y,inner.w,inner.h-caption},radius-edge,true);
  const auto *labelInk = selected || hot ? panelLight : ink;
  textoCabe(it.rotulo,b.x+3,b.y+b.h-caption+4,15,b.w-6,labelInk[0],labelInk[1],labelInk[2],1);
  if (it.notInstalled && !it.hidden)
    textoCabe(it.nota,b.x+8,b.y+b.h-21,13,b.w-16,panelLight[0],panelLight[1],panelLight[2],1);
  const auto corner = [&](int action, bool left, const Rect &icon, bool always, const char *name) {
    // Project the icon centre through the very same matrix as the cover.
    // Keep its size and hit area stable, even when the pointer tilts a corner away.
    const Rect art = surface.caja;
    const float size = std::min(std::clamp(b.w*.25f,27.f,35.f), (b.w-8)*.5f);
    const float inset = size*.5f + std::clamp(art.w*.052f,4.f,10.f);
    float cx, cy;
    proyecta(surface, left ? art.x+inset : art.x+art.w-inset, art.y+inset, &cx, &cy);
    const Rect r{std::clamp(cx-size*.5f, b.x+(left ? 2 : b.w*.5f+1),
                           b.x+(left ? b.w*.5f-1 : b.w-2)-size),
                 std::clamp(cy-size*.5f,b.y+2,b.y+b.h-size-2),size,size};
    z.subs[action-1] = r;
    const bool over = hot && r.inside(mx_,my_);
    const float opacity = always || over ? 1.f : lit;
    if (opacity < .004f) return;
    if (over) ayudaRaton = name;
    mask9(r,1,size*.5f,over ? accent[0] : .025f,over ? accent[1] : .035f,over ? accent[2] : .06f,.91f*opacity);
    const bool marked = action == Star && it.favourite && !over;
    icono({r.x+size*.2f,r.y+size*.2f,size*.6f,size*.6f},icon,marked ? panelLight[0] : 1,
          marked ? panelLight[1] : 1,marked ? panelLight[2] : 1,opacity);
  };
  if (it.hidden) corner(Visibility,false,icoEye_,true,idioma::tr("Devolver este juego a la lista"));
  else if (!it.notInstalled) {
    corner(Star,true,icoStar_,it.favourite,idioma::tr(it.favourite ? "Quitar de favoritos" : "Añadir a favoritos"));
    corner(Profile,false,icoEngranaje_,false,idioma::tr("Integraciones"));
  }
}
fuente_ = savedFont;
