// Modal targets use the same sub-actions as a cover. The surrounding layer
// consumes clicks so dismissal cannot select a game or start a download.
libraryButtons_.clear();
libraryBox_ = {};
if (st_.unifiedGames && st_.library.modal() && !st_.picker.on && !st_.makoOffer.on &&
    st_.library.row >= 0 && size_t(st_.library.row) < st_.items.size()) {
  using namespace desktophome;
  const auto &menu = st_.library;
  const auto &entry = st_.items[menu.row];
  const auto &area = panelCuerpo_;
  const bool lists = menu.lists;
  const bool shelf = menu.shelfMenu.has_value();
  const float preferred = shelf ? std::clamp(textWidth(entry.rotulo,16.f)+68.f,268.f,326.f) : lists ? 278.f : 402.f;
  const float width = std::min(preferred,area.w-12);
  const float heading = shelf ? 44.f : lists ? 46.f : 74.f;
  const float step = std::min(46.f,(area.h-15-heading)/std::max(1,int(menu.actions.size())));
  const float height = heading + 9 + menu.actions.size()*step;
  float x = area.x+(lists ? area.w-width-12 : (area.w-width)*.5f);
  float y = area.y+(lists ? std::min(area.h-height-3,toolbar(area.w)-2) : (area.h-height)*.5f);
  if (shelf) {
    // Keep the first click clear of the action and fit the popup inside the library.
    const auto point = *menu.shelfMenu;
    const auto place = [](float start,float extent,float mouse,float size) {
      const float end = start + extent - size - 6;
      return std::clamp(mouse + 6 <= end ? mouse + 6 : mouse - size - 6,start + 6,std::max(start + 6,end));
    };
    x = place(area.x,area.w,point.x,width);
    y = place(area.y,area.h,point.y,height);
  }
  const Rect box{x,y,width,height};
  libraryBox_ = box;
  const auto oldFont = fuente_;
  auto surface = [&](Rect r,float rounding,uint32_t color,float alpha) {
    mask9(r,1,rounding,hex(color,0),hex(color,1),hex(color,2),alpha);
  };
  mask9(panelCaja_,1,18,0,0,0,shelf ? .16f : lists ? .38f : .61f);
  panelGlow({x-40,y-35,width+80,height+70},.24f);
  surface(box,18,pal_.filo,1);
  surface({x+1,y+1,width-2,height-2},17,pal_.ventana,1);
  if (hayBarlow_) fuente_ = 2;
  const Rect close{x+width-43,y+(heading-32)*.5f,32,32};
  libraryButtons_.push_back({Dismiss,close});
  if (close.inside(mx_,my_)) surface(close,11,pal_.controlHov,1);
  icono({close.x+9,close.y+9,14,14},icoCerrar_,ink[0],ink[1],ink[2],1);
  if (shelf) textoCabe(entry.rotulo,x+16,y+12,16,width-62,ink[0],ink[1],ink[2],1);
  else if (lists) textoCabe(idioma::tr("Biblioteca"),x+18,y+12,18,width-64,1,1,1,1);
  else {
    const bool feature = menu.row == 0;
    const auto &img = feature ? st_.libraryPoster : entry.img;
    const int w = feature ? st_.posterW : entry.imgW, h = feature ? st_.posterH : entry.imgH;
    if (img && w>1 && h>1)
      imagenes_.push_back({{x+15,y+10+desplazY_,36,54}, {x,y+desplazY_,width,height},img->data(),w,h,6,v_.size(),alfaGlobal_,false});
    else icono({x+16,y+20,34,34},icoMando_,panelLight[0],panelLight[1],panelLight[2],1);
    textoCabe(std::string(idioma::tr("Integraciones"))+"  ·  "+entry.nota,x+64,y+13,14,width-116,
              panelLight[0],panelLight[1],panelLight[2],1);
    textoCabe(entry.rotulo,x+64,y+33,20,width-116,1,1,1,1);
  }
  const Rect *listIcons[] = {&icoMando_,&icoStar_,&icoTemporizador_,&icoEyeShut_,&icoBajar_,&icoCapas_};
  const bool pointing = mx_ >= x+9 && mx_ <= x+width-9 && my_ >= y+heading && my_ < y+height-9;
  for (int j=0; j<int(menu.actions.size()); ++j) {
    const int action = menu.actions[j];
    const Rect r{x+9,y+heading+step*j,width-18,step-3};
    libraryButtons_.push_back({action,r});
    const bool hover = pointing ? r.inside(mx_,my_) : menu.focus == j;
    const Rect *icon = &icoEnchufe_;
    std::string name, value;
    bool on = false;
    if (lists) {
      const int key = action - ListBase;
      icon = listIcons[key];
      name = entry.opciones[key];
      value = entry.ayudas[key];
      on = key == int(menu.scope);
    } else if (action == RemoveFavourite) {
      icon = &icoStar_;
      name = idioma::tr("Quitar de favoritos");
    } else if (action == Mode) {
      icon = &icoCubo_;
      name = idioma::tr("Pantalla");
      value = entry.valor ? "3D" : "2D";
    } else if (action == Shield) {
      icon = &settingsIcons_[settingssections::Smoke];
      on = entry.viewerEffects && entry.viewerEffects();
      name = idioma::tr(on ? "Escudo anticheat · Solo visor" : "Escudo anticheat · Desactivado");
    } else if (action == Effects) {
      icon = &icoEfectos_;
      name = idioma::tr("Efectos de este juego (ReShade)");
    } else if (action == Visibility) {
      icon = &icoEyeShut_;
      name = idioma::tr("Esconder este juego de la lista");
    } else if (action == Profile) {
      name = idioma::tr(entry.viewerEffects ? "Avanzado" : "Soporte de Windows");
    } else if (action == OpenProvider) {
      icon = &icoGlobo_;
      name = std::string(idioma::tr("Abrir")) + " " + entry.nota;
    } else if (action == Product) {
      icon = &icoGlobo_;
      name = idioma::tr("Tienda de Steam");
    }
    const float focus = realce(clv(464,action),hover);
    desktopField(r,10,focus,on);
    const float d = std::min(20.f,r.h-5), cy = r.y+r.h*.5f;
    icono({r.x+21-d*.5f,cy-d*.5f,d,d},*icon,panelLight[0],panelLight[1],panelLight[2],1);
    textoCabe(name,r.x+42,cy-10,std::min(16.f,r.h-5),r.w-(shelf ? 54 : 95),ink[0],ink[1],ink[2],1);
    if (!value.empty()) textoCabe(value,r.x+r.w-27,cy-9,15,47,panelLight[0],panelLight[1],panelLight[2],1,true);
    else if (action == Shield) {
      mask9({r.x+r.w-36,cy-8,28,16},0,8,accent[0],accent[1],accent[2],on ? 1 : .35f);
      mask9({r.x+r.w-(on ? 22 : 34),cy-6,12,12},0,6,1,1,1,.97f);
    } else if (!shelf) icono({r.x+r.w-29,cy-8,16,16},icoDerecha_,dim[0],dim[1],dim[2],1);
  }
  fuente_ = oldFont;
}
