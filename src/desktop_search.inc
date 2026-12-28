// The search drawer previews a result. Only the separate feature button can act on it.
searchResults_.clear();
searchBox_ = {};
if (st_.unifiedGames && st_.library.editing && !st_.library.modal() &&
    !st_.picker.on && !st_.makoOffer.on && zonas_.size() > 1 && zonas_[1].caja.w > 0) {
  using namespace desktophome;
  const Rect field = zonas_[1].caja;
  const float x = field.x, y = field.y + field.h;
  const float w = std::min(std::max(field.w,250.f), panelCuerpo_.x + panelCuerpo_.w - x - 4);
  const float room = panelCuerpo_.y + panelCuerpo_.h - y - 4;
  const int total = std::max(0,int(st_.items.size())-firstCover);
  const int limit = std::clamp(int((room-41)/47),0,6);
  const int count = std::min(limit,total);
  const int active = st_.library.match;
  const int begin = std::clamp(active-count+1,0,total-count);
  if (room >= 41 && w > 100) {
    searchBox_ = {x,y,w,41+47.f*count};
    const auto font = fuente_;
    if (hayBarlow_) fuente_ = 2;
    const float h = searchBox_.h;
    mask9({x-3,y+2,w+6,h+5},1,16,0,0,0,.44f);
    mask9(searchBox_,1,14,panelLight[0],panelLight[1],panelLight[2],.85f);
    mask9({x+1,y+1,w-2,h-2},1,13,hex(pal_.ventana,0),hex(pal_.ventana,1),hex(pal_.ventana,2),1);
    const std::string name = total ? st_.items[2].valorTexto : st_.items[0].rotulo;
    textoCabe(name,x+15,y+9,15,w-86,panelLight[0],panelLight[1],panelLight[2],1);
    const auto number = std::to_string(total) + (st_.library.needsHistory() && !st_.library.history ? "…" : "");
    textoCabe(number,x+w-38,y+9,15,64,ink[0],ink[1],ink[2],1,true);
    if (total > count && count > 0) {
      const float track = 47.f*count-6, thumb = std::max(12.f,track*count/total);
      const float offset = (track-thumb)*begin/(total-count);
      mask9({x+w-5,y+37+offset,2,thumb},0,1,panelLight[0],panelLight[1],panelLight[2],.73f);
    }
    for (int j = 0; j < count; ++j) {
      const int index = firstCover+begin+j;
      const auto &row = st_.items[index];
      const Rect r{x+6,y+34+47.f*j,w-12,45};
      searchResults_.push_back({index,r});
      const bool over = r.inside(mx_,my_);
      const float glow = realce(clv(473,index),over || (!searchBox_.inside(mx_,my_) && begin+j == active));
      if (glow > .001f) desktopField(r,9,glow,true);
      else if (j) solid(r.x+10,r.y-1,r.w-20,1,ink[0],ink[1],ink[2],.08f);
      const Rect thumbnail{r.x+9,r.y+4+desplazY_,25,37};
      if (row.img && row.imgW>1 && row.imgH>1)
        imagenes_.push_back({thumbnail,{x,y+desplazY_,w,h},row.img->data(),row.imgW,row.imgH,4,v_.size(),alfaGlobal_,false});
      else icono({r.x+10,r.y+11,22,22},icoMando_,dim[0],dim[1],dim[2],1);
      textoCabe(row.rotulo,r.x+44,r.y+3,15,r.w-78,ink[0],ink[1],ink[2],1);
      std::string status = row.nota + "  ·  " + (row.notInstalled ? idioma::tr("No instalado") : row.pastilla);
      if (row.notInstalled && row.pastilla == idioma::tr("Historial")) status += "  ·  " + row.pastilla;
      textoCabe(status,r.x+44,r.y+24,13,r.w-78,dim[0],dim[1],dim[2],1);
      const auto &symbol = row.hidden ? icoEyeShut_ : row.notInstalled ? icoBajar_ : icoPalomita_;
      icono({r.x+r.w-27,r.y+14,16,16},symbol,panelLight[0],panelLight[1],panelLight[2],1);
    }
    fuente_ = font;
  }
}
