// Draw on the same surface as Settings. Only the draft changes until Save.
void Hud::drawLayoutEditor(Rect area) {
  using namespace hudlayout;
  auto &edit = layoutEditor;
  auto &current = edit.draft[edit.selected];
  edit.buttons = {};
  const int font = fuente_;
  auto surface = [&](Rect r, uint32_t color, float radius = 6.f, float alpha = 1.f, int mask = 1) {
    mask9(r, mask, radius, canal(color,0), canal(color,1), canal(color,2), alpha);
  };
  auto label = [&](Rect r, const std::string &name, float size, float opacity = 1.f, bool bold = false, bool center = false) {
    fuente_ = hayBarlow_ ? (bold ? 2 : 1) : 0;
    const float x = center ? std::max(0.f, (r.w-textWidth(name,size))*0.5f) : 0;
    textoCabe(name, r.x+x, r.y+(r.h-size)*.5f-1, size, r.w-x, .95f,.97f,1.f,opacity);
  };
  auto button = [&](int id, Rect r, const std::string &name, bool selected = false, bool primary = false) {
    edit.buttons[id] = r;
    const bool hot = r.inside(mx_, my_);
    surface(r, primary ? (hot ? pal_.fuerteHov : pal_.fuerte) : (hot ? pal_.controlHov : pal_.control));
    if (selected || hot) surface(r, pal_.acento, 6, selected ? .95f : .54f, 2);
    label(r, name, 14, 1, primary || selected, true);
  };
  surface(area, pal_.ventana, 0);
  const float width = std::min(area.w - 36, 1500.f), height = std::min(area.h - 32, 900.f);
  const float x = area.x + (area.w-width)/2, y = area.y + (area.h-height)/2;
  const float end = x+width, bottom = y+height;
  const float rail = std::clamp(width*.25f, 254.f, 330.f);
  const float split = end - rail, left = split - x - 18;
  const bool compact = height < 590;
  const float header = compact ? 54 : 70, top = y+header;
  const float footer = compact ? 35 : 45;
  const float h = bottom-top-footer;
  icono({x, y+6, 27, 27}, icoCapas_,canal(pal_.acento,0),canal(pal_.acento,1),canal(pal_.acento,2),1);
  label({x+39,y,end-x-396,36}, idioma::tr("Elementos en pantalla"), 23, 1, true);
  if (!compact) label({x+39,y+32,left-42,25}, idioma::tr("Juegos, vídeos y escritorio"), 14, .75f);
  button(ResetAll,{end-357,y,134,36},idioma::tr("Restablecer todo"));
  button(Cancel,{end-213,y,103,36},idioma::tr("Cancelar"));
  button(Save,{end-100,y,100,36},idioma::tr("Guardar"),false,true);

  const char *names[] = {idioma::tr("Barra de controles"),"FPS",idioma::tr("Generación de cuadros"),
                         "GPU",idioma::tr("Avisos"),idioma::tr("Guía de controles"),idioma::tr("Diagnóstico")};
  const Rect icons[] = {icoDeslizadores_,icoBarras_,icoFg_,icoChip_,icoGlobo_,icoMando_,icoBug_};
  const float pad = 13, inset = split + pad, col = rail - 2*pad;
  const float lower = compact ? 154 : 183;
  const float step = (h - lower - pad*2 - 6)/Count;
  surface({split,top,rail,h},pal_.tarjeta,10);
  for (int k = 0; k < Count; ++k) {
    const Rect row{inset,top+pad+step*k,col,step-4};
    edit.buttons[k] = row;
    const bool active = edit.selected == k;
    if (active || row.inside(mx_,my_)) surface(row, active ? pal_.suave : pal_.controlHov);
    if (active) surface(row, pal_.acento,6,.8f,2);
    const float s = std::min(20.f,row.h-6);
    icono({row.x+11,row.y+(row.h-s)/2,s,s},icons[k],.94f,.96f,1,active ? 1.f : .73f);
    label({row.x+39,row.y,row.w-53,row.h},names[k],15,active ? 1.f : .82f,active);
    if (edit.draft[k].custom) surface({row.x+row.w-13,row.y+row.h/2-3,6,6},pal_.acento,3);
  }
  const float iy = top+h-pad-lower;
  surface({inset,iy-5,col,1},pal_.filo,0);
  const float cell = compact ? 25 : 30;
  label({inset,iy,col,31},idioma::tr("Posición"),14,.8f);
  const float ax = inset+3*cell+12, aw = col-3*cell-12;
  label({ax,iy,aw,31},idioma::tr("Ángulo"),14,.8f);
  for (int k = 0; k < 9; ++k) {
    const Rect b{inset+(k%3)*cell,iy+32+(k/3)*cell,cell-3,cell-3};
    const bool active = current.x == k%3*500 && current.y == k/3*500;
    button(Anchor+k,b,"",active);
    surface({b.x+b.w/2-3,b.y+b.h/2-3,6,6},active ? pal_.acento : pal_.filoCasillaHov,3);
  }
  const float cy = iy+32, bh = (3*cell-8)*.5f;
  button(Minus,{ax,cy,bh,bh},"−");
  button(Plus,{ax+aw-bh,cy,bh,bh},"+");
  label({ax+bh,cy,aw-2*bh,bh},std::to_string(current.degrees)+"°",16,1,true,true);
  const float half = (aw-6)/2;
  button(Horizontal,{ax,cy+bh+5,half,bh},"0°",current.degrees == 0);
  button(Vertical,{ax+half+6,cy+bh+5,half,bh},"90°",current.degrees == 90);
  button(Reset,{inset,top+h-pad-32,col,32},idioma::tr("Restablecer elemento"));

  surface({x,top,left,h},pal_.tarjeta,10);
  const float strip = compact ? 42 : 54;
  const float ratio = edit.aspect == 1 ? 9.f/16 : edit.aspect == 2 ? 21.f/9 : 16.f/9;
  const float w = std::min(left-32,(h-2*strip-12)*ratio), ch = w/ratio;
  const Rect canvas{x+(left-w)*.5f,top+(h-ch)*.5f,w,ch};
  edit.canvas = canvas;
  label({x+16,top,left-303,strip},names[edit.selected],17,1,true);
  button(Snap,{x+left-254,top+(strip-30)/2,149,30},idioma::tr("Ajuste magnético"),edit.snap);
  button(Aspect,{x+left-96,top+(strip-30)/2,80,30},edit.aspect == 1 ? "9:16" : edit.aspect == 2 ? "21:9" : "16:9");
  float ink[3], tint[3];
  for (int k = 0; k < 3; ++k) {
    ink[k] = canal(pal_.tarjeta,k);
    tint[k] = mezcla(canal(pal_.acento,k),.65f,.43f);
  }
  paisaje(canvas,1,.86f,5,ink,tint);
  for (int k = 1; k < 6; ++k) {
    const float alpha = k == 3 ? .26f : .09f;
    solid(canvas.x+w*k/6,canvas.y,1,ch,1,1,1,alpha);
    solid(canvas.x,canvas.y+ch*k/6,w,1,1,1,1,alpha);
  }
  if (edit.dragging && edit.snap) {
    if (current.x % 500 == 0) surface({canvas.x+(w-2)*current.x/1000,canvas.y,2,ch},pal_.acento,0);
    if (current.y % 500 == 0) surface({canvas.x,canvas.y+(ch-2)*current.y/1000,w,2},pal_.acento,0);
  }
  // Use short, icon-based handles in portrait so narrow previews remain easy to drag.
  const bool portrait = w < ch;
  const float unit = std::min({1.3f,w/(portrait ? 274.f : 536.f),ch/315});
  const float widths[] = {156,69,74,74,132,150,89};
  const float narrow[] = {64,69,74,74,64,53,75};
  const float heights[] = {36,34,95,74,50,34,49};
  // These are handles for variable-size widgets. Draw the selected one last so stacked items can be separated.
  for (int j = 0; j <= Count; ++j) {
    if (j == edit.selected) continue;
    const int k = j == Count ? edit.selected : j;
    const bool active = k == edit.selected;
    auto pos = edit.draft[k];
    pos.custom = true;
    const Rect r{0,0,(portrait ? narrow[k] : widths[k])*unit,heights[k]*unit};
    auto &map = edit.transforms[k];
    edit.sources[k] = r;
    map = fit(pos,r,canvas);
    const auto pointer = map.local(mx_,my_);
    const bool hot = r.inside(pointer.x,pointer.y);
    const size_t start = v_.size();
    surface(r,pal_.barra,7,.98f);
    surface(r,active || hot ? pal_.acento : pal_.filoCasillaHov,7,active ? 1.f : .65f,2);
    if (active) surface(r,pal_.acento,7,.17f);
    const float u = unit;
    const float line = (k == Frames || k == Gpu || k == Notices || k == Diagnostics ? 30*u : r.h);
    const auto glyph = [&](Rect icon,float off) {
      icono({off*u,line/2-9*u,18*u,18*u},icon,.96f,.98f,1,1);
    };
    if (k == Controls) {
      glyph(icoEncender_,10);
      if (!portrait) {
        label({34*u,0,51*u,line},st_.sin3D ? "FX" : "3D",14*u,1,true,true);
        glyph(icoEfectos_,92);
      }
      glyph(icoEngranaje_,portrait ? 36 : 125);
    } else if (k == Fps) {
      label({0,0,r.w,line},"60 FPS",14*u,1,true,true);
    } else {
      const bool iconOnly = portrait && (k == Guide || k == Notices);
      glyph(icons[k],iconOnly ? narrow[k]/2-9 : 8);
      if (!iconOnly)
        label({31*u,0,r.w-36*u,line},k == Frames ? "FG" : k == Diagnostics ? "ms" : names[k],12*u,1,true);
      if (k == Diagnostics) {
        for (int n=0;n<(portrait ? 10 : 13);++n) {
          const float bar = (4+(n*7)%13)*u;
          surface({(8+6*n)*u,r.h-6*u-bar,3*u,bar},pal_.acento,1);
        }
      } else if (k != Guide) {
        const int rows = k == Frames ? 3 : k == Gpu ? 2 : 1;
        for (int i=0;i<rows;++i) {
          const float lineY = line+(i*20+4)*u;
          surface({9*u,lineY,r.w-18*u,6*u},pal_.controlHov,3);
          surface({9*u,lineY,(r.w-18*u)*(i == 1 ? .4f : .72f),6*u},pal_.acento,3,.85f);
        }
      }
    }
    mapVertices(start,map);
  }
  // Keep all three reveal edges visible while dragging. Use a steady peak for the selection.
  const float accent[] = {canal(pal_.acento,0),canal(pal_.acento,1),canal(pal_.acento,2)};
  const float preview = std::min(w/640.f,ch/420.f) * .4f;
  for (Part part : {Controls, Frames, Gpu}) {
    const auto target = hudlayout::strip(edit.draft,part,w/preview,ch/preview,6,edgemenu::kTop,edgemenu::kBottom);
    const Rect marked{canvas.x+target.x*preview,canvas.y+target.y*preview,target.w*preview,target.h*preview};
    const bool selected = edit.selected == part;
    edgeGlow(marked,edit.draft[part].edge(part),accent,selected ? 1.f : .5f,selected ? 1.f : 0.f,preview);
  }
  const float base = top+h-strip;
  label({x+16,base,left-174,strip},idioma::tr("Arrastra los elementos a los bordes o esquinas y ajusta su orientación."),14,.82f);
  const std::string coords = std::to_string((current.x+5)/10)+"%   ·   "+std::to_string((current.y+5)/10)+"%";
  label({x+left-141,base,125,strip},coords,14,.96f,true,true);
  const std::string keys = st_.pad ? idioma::tr("LB/RB  Elegir     Cruceta  Mover     X/Y  Girar     A  Guardar     B  Cancelar")
                                   : idioma::tr("Tab  Elegir     Flechas  Mover     Q/E  Girar     Enter  Guardar     Esc  Cancelar");
  label({x,top+h,width,footer},edit.error.empty() ? keys : edit.error,14,.85f,false,true);
  fuente_ = font;
}
