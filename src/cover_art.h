#pragma once

// Local library artwork only. A candidate never creates a game or changes its identity.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace coverart {
namespace fs = std::filesystem;
inline std::string utf8(const fs::path &p) {
  const auto bytes = p.u8string();
  return std::string(bytes.begin(),bytes.end());
}
inline bool appId(const std::string &id) {
  return !id.empty() && id.size()<=10 && id.find_first_not_of("0123456789")==std::string::npos;
}
inline std::string lower(std::string s) {
  for (char &c : s) if (c>='A' && c<='Z') c = char(c-'A'+'a');
  return s;
}
inline bool readable(const fs::path &p) {
  std::error_code ec;
  if (!fs::is_regular_file(p,ec)) return false;
  const auto size=fs::file_size(p,ec);
  return !ec && size>0 && size<=32u*1024*1024;
}

// Deliver candidates in priority order. A broken preferred image must not
// prevent a less preferred, valid image from being used.
template<class Load>
bool steam(const std::string &root, const std::string &id, const std::string &config, Load load) {
  if (root.empty() || !appId(id)) return false;
  if (!config.empty()) {
    const auto grid = fs::u8path(config).parent_path()/"grid";
    for (const char *ext : {"p.png","p.jpg","p.jpeg"}) {
      const auto custom=grid/(id+ext);
      if (readable(custom) && load(utf8(custom))) return true;
    }
  }
  const auto cache=fs::u8path(root)/"appcache"/"librarycache";
  std::vector<std::pair<int,std::string>> choices;
  std::error_code ec;
  for (fs::recursive_directory_iterator it(cache/id,fs::directory_options::skip_permission_denied,ec),end;
       !ec && it!=end; it.increment(ec)) {
    if (it.depth()>=2) it.disable_recursion_pending();
    const auto &file=it->path();
    const auto ext=lower(utf8(file.extension()));
    if (ext!=".jpg" && ext!=".jpeg" && ext!=".png") continue;
    const auto stem=lower(utf8(file.stem()));
    int rank;
    if (stem=="library_600x900") rank=0;
    else if (stem=="library_capsule") rank=1;
    else if (stem=="library_header") rank=5;
    else if (stem=="header") rank=6;
    else if (stem=="library_hero") rank=7;
    else if (stem.size()==40 && stem.find_first_not_of("0123456789abcdef")==std::string::npos) {
      // Steam stores square album art and small client icons under hashes.
      std::error_code err;
      rank=fs::file_size(file,err)>32768 && !err ? 4 : 8;
    } else continue;
    choices.emplace_back(rank,utf8(file));
  }
  std::sort(choices.begin(),choices.end());
  for (const auto &[rank,file]:choices) {
    if (rank>1) break;
    if (readable(fs::u8path(file)) && load(file)) return true;
  }
  for (const char *suffix : {"_library_600x900.jpg","_library_600x900.png","_library_capsule.jpg","_library_capsule.png"}) {
    const auto flat=cache/(id+suffix);
    if (readable(flat) && load(utf8(flat))) return true;
  }
  for (const auto &[rank,file]:choices)
    if (rank>1 && readable(fs::u8path(file)) && load(file)) return true;
  const auto flat=cache/(id+"_header.jpg");
  return readable(flat) && load(utf8(flat));
}

// Last resort for an installed game whose entire artwork directory is absent.
// Look only at the top level of the manifest's own directory, never at arbitrary
// game assets or other titles with similar names.
template<class Load>
bool installIcon(const fs::path &apps, const std::string &folder, Load load) {
  if (folder.empty() || folder=="." || folder==".." || folder.find_first_of("/\\:")!=folder.npos) return false;
  auto normalized=[](std::string s) {
    s=lower(std::move(s));
    s.erase(std::remove_if(s.begin(),s.end(),[](char c) {
      return !(c>='a' && c<='z') && !(c>='0' && c<='9');
    }),s.end());
    return s;
  };
  const auto name=normalized(folder);
  std::error_code ec;
  const auto dir=apps/"common"/fs::u8path(folder);
  if (fs::is_symlink(dir,ec)) return false;
  std::vector<std::pair<int,std::string>> icons;
  for (fs::directory_iterator it(dir,ec),end; !ec && it!=end; it.increment(ec)) {
    const auto &file=it->path();
    if (lower(utf8(file.extension()))!=".png") continue;
    const auto stem=normalized(utf8(file.stem()));
    const bool match=stem.size()>=5 && name.compare(0,stem.size(),stem)==0;
    if (!match && stem!="icon" && stem!="gameicon") continue;
    std::error_code err;
    if (!fs::is_symlink(file,err) && !err && readable(file))
      icons.emplace_back(match ? -int(stem.size()) : 0,utf8(file));
  }
  std::sort(icons.begin(),icons.end());
  for (const auto &item:icons) if (load(item.second)) return true;
  return false;
}

// Only small, icon-shaped images are used as a motif. Keep small authored
// portrait covers, larger square albums and full-size posters intact.
inline bool icon(int w,int h) {
  return w>0 && h>0 && std::max(w,h)<=128 && w*5>=h*4 && h*5>=w*4;
}

// A small mark bleeds into a full poster. Interpolate in premultiplied colour
// so transparent icon margins never acquire black or white fringes.
inline void backdrop(std::vector<uint8_t> &pixels,int &w,int &h,uint32_t seed) {
  constexpr int W=280,H=420;
  constexpr float colors[][3]={{82,151,236},{236,140,82},{133,109,224},{54,185,172},
                               {222,101,135},{86,169,201},{196,124,209}};
  const bool image=icon(w,h) && pixels.size()==size_t(w)*h*4;
  const auto *palette=colors[seed%7];
  float tint[3]={palette[0],palette[1],palette[2]};
  bool cutout=false,matte=false,print=false;
  if (image) {
    // Sample corner patches. A single JPEG corner is often noisy.
    const int r=std::max(1,std::min(w,h)/8);
    int dark=0,clear=0;
    for (int i=0;i<r;++i) for (int j=0;j<r;++j)
      for (int x:{i,w-i-1}) for (int y:{j,h-j-1}) {
        const auto *p=pixels.data()+(size_t(y)*w+x)*4;
        if (p[3]<48) ++clear;
        else if (std::max({p[0],p[1],p[2]})<=36) ++dark;
      }
    matte=dark>2*r*r && !clear;
    cutout=matte || clear>2*r*r;
    double sum[3]{},weight=0;
    int low=255,high=0;
    for (size_t n=0;n<pixels.size();n+=4) {
      const auto *p=&pixels[n];
      low=std::min(low,int(p[1])); high=std::max(high,int(p[1]));
      const int chroma=std::max({p[0],p[1],p[2]})-std::min({p[0],p[1],p[2]});
      const double k=double(p[3])*(1+chroma);
      for (int c=0;c<3;++c) sum[c]+=k*p[c];
      weight+=k;
    }
    print=!cutout && std::max(w,h)<=64 && high-low>64;
    const double peak=std::max({sum[0],sum[1],sum[2]});
    if (peak>weight*12) for (int c=0;c<3;++c) tint[c]=float(218*sum[c]/peak+14);
  }
  auto fade=[](float x) { x=std::clamp(x,0.f,1.f); return x*x*(3-2*x); };
  if (matte) {
    tint[0]=tint[0]*.24f+25; tint[1]=tint[1]*.34f+49; tint[2]=tint[2]*.42f+140;
  }
  const float side=cutout ? 160.f : 304.f;
  const float scale=image ? std::max(w,h)/side : 0;
  uint32_t noise=seed|1;
  auto random=[&] { noise^=noise<<13; noise^=noise>>17; noise^=noise<<5; return float(noise&65535)/65535; };
  std::vector<uint8_t> out(size_t(W)*H*4,255);
  const float sunX=75.f+float((seed>>8)%130),sunY=117.f+float((seed>>16)%38);
  const float phase=float(seed%32);
  for (int x=0;x<W;++x) {
    const float ridge=181+22*std::sin(x*.023f+phase)+11*std::sin(x*.063f)+4*std::sin(x*.14f+phase);
    const float near=223+18*std::sin(x*.029f-phase)+9*std::sin(x*.074f+phase);
    const float sx=std::clamp((x-139.5f)*scale+(w-1)*.5f,0.f,float(std::max(0,w-1)));
    const int x0=int(sx),x1=std::min(w-1,x0+1);
    for (int y=0;y<H;++y) {
      const float dx=(x-140)/165.f,dy=(y-135)/175.f;
      const float glow=std::max(0.f,1-dx*dx-dy*dy);
      const float sky=1-fade((y-125)/162.f);
      float light=.055f+(cutout ? .13f : .34f)*sky+.32f*glow;
      const float grain=(random()-.5f)*5;
      float flare=0,alpha=0,rgb[3]{};
      if (image) {
        const float iy=(y-135.f)*scale+(h-1)*.5f;
        const float ix=(x-139.5f)*scale+(w-1)*.5f;
        const float blend=1-fade((y-213)/62.f);
        if (cutout && random()<.0019f && y<255) flare=160;
        if (blend>0 && (!cutout || (ix>=-.5f && ix<w-.5f && iy>=-.5f && iy<h-.5f))) {
          const float sy=std::clamp(iy,0.f,float(h-1));
          const int y0=int(sy),y1=std::min(h-1,y0+1);
          auto add=[&](int u,int v,float weight) {
            const auto *p=pixels.data()+(size_t(v)*w+u)*4;
            const float a=weight*p[3]/255;
            alpha+=a;
            for (int c=0;c<3;++c) rgb[c]+=p[c]*a;
          };
          const float u=sx-x0,v=sy-y0;
          if (cutout && std::max(w,h)<=32) add(int(sx+.5f),int(sy+.5f),1);
          else {
            add(x0,y0,(1-u)*(1-v)); add(x1,y0,u*(1-v));
            add(x0,y1,(1-u)*v); add(x1,y1,u*v);
          }
          if (print && alpha>.99f) {
            // Give tiny opaque photos a screen-printed finish instead of
            // magnifying each texel into a soft block.
            const float luma=.30f*rgb[0]+.59f*rgb[1]+.11f*rgb[2];
            const float tone=std::clamp((luma-39+grain)/148,0.f,1.f);
            const float shade=std::round(std::sqrt(tone)*7)/7;
            for (int c=0;c<3;++c)
              rgb[c]=std::min(255.f,(11+3*c)*(1-shade)+tint[c]*shade+(.20f*rgb[c]+grain)*shade);
          }
          if (matte && alpha>.99f) {
            // Blend the dark matte of an opaque JPEG into the sky.
            const bool corner=(ix<1 || ix>w-2) && (iy<1 || iy>h-2);
            const float coverage=corner ? 0 : fade((std::max({rgb[0],rgb[1],rgb[2]})-16)/62.f);
            alpha*=coverage;
            for (float &channel:rgb) channel*=coverage;
          }
          alpha*=blend;
          for (float &channel:rgb) channel*=blend;
        }
      } else {
        // The title-only variant has its own palette and horizon per game.
        const float d=std::hypot(x-sunX,y-sunY);
        light+=.35f*std::max(0.f,1-d/150.f);
        flare=150*fade((59-d)/2.f);
        if (y<ridge && d>64 && random()<.0013f) flare=110;
        if (y>ridge) light*=.54f,flare=0;
        if (y>near) light*=.45f;
      }
      auto *p=out.data()+(size_t(y)*W+x)*4;
      for (int c=0;c<3;++c) {
        const float base=7+4*c+light*tint[c]+flare;
        p[c]=uint8_t(std::clamp(std::round(rgb[c]+(base+grain)*(1-alpha)),0.f,255.f));
      }
    }
  }
  pixels.swap(out);
  w=W; h=H;
}

// Keep the entire square album at native resolution. Extend its edges
// into the two empty bands with a progressively softer, darker reflection.
// Bound the extra allocation for unusually large user-supplied files.
inline void album(std::vector<uint8_t> &pixels,int w,int &h) {
  if (w!=h || w<=128 || w>2048 || pixels.size()!=size_t(w)*h*4) return;
  const int height=(3*w+1)/2,top=(height-h)/2;
  std::vector<uint8_t> out(size_t(w)*height*4,255);
  std::copy(pixels.begin(),pixels.end(),out.begin()+size_t(top)*w*4);
  std::vector<int> sums(size_t(w+1)*3);
  for (int edge:{0,1}) {
    const int band=edge ? height-top-h : top;
    for (int row=0;row<band;++row) {
      const float t=float(row)/band;
      const float light=1-.91f*t*(2-t);
      const int radius=std::min(w/3,row*2);
      const auto *src=pixels.data()+size_t(edge?h-1-row:row)*w*4;
      auto *dst=out.data()+size_t(edge?top+h+row:top-1-row)*w*4;
      for (int x=0;x<w;++x) for (int c=0;c<3;++c)
        sums[(x+1)*3+c]=sums[x*3+c]+src[x*4+c]*src[x*4+3];
      for (int x=0;x<w;++x) {
        const int left=std::max(0,x-radius),right=std::min(w,x+radius+1);
        for (int c=0;c<3;++c) {
          const float color=float(sums[right*3+c]-sums[left*3+c])/(255*(right-left));
          dst[4*x+c]=uint8_t(std::round(color*light+(7+4*c)*(1-light)));
        }
      }
    }
  }
  pixels.swap(out);
  h=height;
}

inline void frame(std::vector<uint8_t> &pixels, int &w, int &h) {
  if (w<1 || h<1 || pixels.size()!=size_t(w)*h*4) return;
  if (icon(w,h)) { backdrop(pixels,w,h,0); return; }
  if (int64_t(w)*2<=int64_t(h)*3) return;
  constexpr int W=280,H=420;
  double tint[3]{},weight=0;
  for (size_t n=0;n<pixels.size();n+=4) {
    for (int c=0;c<3;++c) tint[c]+=pixels[n+c]*pixels[n+3];
    weight+=pixels[n+3];
  }
  for (double &channel:tint) channel/=std::max(1.,weight);
  const double scale=std::min(double(W)/w,double(H)/h);
  const int iw=std::max(1,int(std::round(w*scale))),ih=std::max(1,int(std::round(h*scale)));
  const int left=(W-iw)/2,top=(H-ih)/2;
  std::vector<uint8_t> out(size_t(W)*H*4,255);
  for(int y=0;y<H;++y) for(int x=0;x<W;++x) {
    const double nx=double(x-W/2)/W,ny=double(y-H/2)/H;
    const double halo=std::max(0.,1.-2.1*(nx*nx+ny*ny));
    auto *dst=&out[(size_t(y)*W+x)*4];
    for(int c=0;c<3;++c) dst[c]=uint8_t(9+5*c+halo*halo*(9+tint[c]*.42));
    if (x<left || x>=left+iw || y<top || y>=top+ih) continue;
    const auto *src=&pixels[(size_t((y-top)*h/ih)*w+(x-left)*w/iw)*4];
    for(int c=0;c<3;++c) dst[c]=uint8_t((src[c]*src[3]+dst[c]*(255-src[3])+127)/255);
  }
  pixels.swap(out);
  w=W; h=H;
}
} // namespace coverart
