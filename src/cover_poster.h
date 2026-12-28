#pragma once
#include "cover_art.h"
#include "vkui.h"

namespace coverart {
// Compose once on the artwork worker. The result uses the same texture path
// as a local portrait in the grid, favourites row and featured card.
inline void poster(std::vector<uint8_t> &rgba,int &w,int &h,const std::string &name) {
  uint32_t seed=2166136261u;
  for (unsigned char c:name) seed=(seed^c)*16777619u;
  backdrop(rgba,w,h,seed);
  if (name.empty()) return;
  size_t endByte=std::min<size_t>(256,name.size());
  while (endByte && endByte<name.size() && (name[endByte]&0xc0)==0x80) --endByte;
  std::string title=name.substr(0,endByte),subtitle;
  for (const char *separator : {": "," - "," – "," — "}) {
    const auto at=title.find(separator);
    if (at!=std::string::npos && at>0) {
      subtitle=title.substr(at+std::string(separator).size());
      title.resize(at);
      break;
    }
  }
  // Use the existing Barlow and localized glyph fallbacks. Centre each line
  // separately, including multi-line titles and edition names.
  auto write=[&](const std::string &s,float size,int lines,int middle,bool emphasis) {
    TextLine line;
    line.text=s; line.bold=emphasis; line.px=size; line.most=lines;
    std::vector<uint8_t> text;
    int tw=0,th=0;
    if (s.empty() || !textImage({line},240,text,&tw,&th)) return;
    const int step=int(std::round(1.16f*size));
    const int count=std::max(1,int(std::round((th-8)/(1.16f*size))));
    for (int n=0;n<count;++n) {
      const int start=n ? 4+n*step : 0,end=n+1==count ? th : 4+(n+1)*step;
      int left=tw,right=-1;
      for (int y=start;y<end;++y) for (int x=0;x<tw;++x) {
        if (text[(size_t(y)*tw+x)*4+3]) { left=std::min(left,x);right=std::max(right,x); }
      }
      if (right<left) continue;
      for (int y=start;y<end;++y) for (int x=left;x<=right;++x) {
        const int u=x+(w-left-right-1)/2,v=y+middle-th/2;
        if (u<0 || u>=w || v<0 || v>=h) continue;
        const auto *src=text.data()+(size_t(y)*tw+x)*4;
        auto *dst=rgba.data()+(size_t(v)*w+u)*4;
        for (int c=0;c<3;++c) dst[c]=uint8_t(std::min(255,(emphasis?255:222)*src[c]/255+dst[c]*(255-src[3])/255));
      }
    }
  };
  write(title,title.size()<=10 ? 40 : title.size()<=16 ? 32 : 28,subtitle.empty()?3:2,subtitle.empty()?321:title.size()<=16 ? 304:294,true);
  if (!subtitle.empty()) write(subtitle,24,2,title.size()<=16 ? 353:361,false);
}

inline void prepare(std::vector<uint8_t> &rgba,int &w,int &h,const std::string &name,bool steam) {
  if (icon(w,h)) poster(rgba,w,h,name);
  else if (w==h) album(rgba,w,h);
  else if (steam) frame(rgba,w,h);
}
} // namespace coverart
