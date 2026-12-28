#include "desk_reveal.h"
#include <chrono>
#include <cassert>
using namespace desk3d;
// Exercise captured frames with padding and discarded alpha. The publisher
// compares only pixels that can be sampled, never arbitrary bytes of a row.
static void verifyPublisher() {
  constexpr int w=640,h=360,stride=4*w+32;
  const auto target=revealPair({"rear",0,0,w,h},{"front",160,90,320,180,true},{"test",true,0,0,w,h},.48,1.);
  assert(target);
  RevealPublisher stream(*target);
  std::vector<uint8_t> pixels(stride*h,24);
  auto send=[&](uint32_t format=0x34325258u) {return stream.update(pixels.data(),w,h,stride,format);};
  assert(send());
  auto first=stream.frame();
  assert(!send());
  pixels[180*stride+4*w+5]^=1;
  pixels[180*stride+4*160+3]^=1;
  pixels[172*stride+4*350]^=1;
  assert(!send() && stream.frame()==first);
  pixels[180*stride+4*160]^=1;
  assert(send());
  auto second=stream.frame();
  assert(first->rgba!=second->rgba);
  for (int i=0;i<4;++i) assert((first->strips[i].version!=second->strips[i].version)==(i==0));
  assert(!send());
  assert(send(0x34325241u));
  assert(!send(0x34325241u));
  assert(stream.update(pixels.data(),w,h,stride,0));
  assert(!stream.frame() && !stream.update(nullptr,w,h,stride,0));
  assert(send());
  for(int i=0;i<4;++i) assert(stream.frame()->strips[i].version!=second->strips[i].version);
  auto moved=*target;
  moved.front.x+=1;
  RevealPublisher newStream(moved);
  assert(newStream.update(pixels.data(),w,h,stride,0x34325258u));
  assert(newStream.frame()->front!=stream.frame()->front);
  for(int i=0;i<4;++i) assert(newStream.frame()->strips[i].version!=stream.frame()->strips[i].version);
  assert(stream.update(pixels.data(),w+1,h,stride,0x34325258u));
  assert(stream.update(pixels.data(),w,h,4*w-1,0x34325258u) && !stream.frame());
  puts("PASS: padding, alpha, unrelated pixels, single byte, format, geometry, restart, invalid capture");
}

static void repeats(const RevealTarget &plan,const std::vector<uint8_t> &pixels,int w,int h) {
  constexpr uint32_t format=0x34325241u;
  RevealPublisher stream(plan);
  assert(stream.update(pixels.data(),w,h,4*w,format));
  auto first=stream.frame();
  const size_t bytes=first->rgba.size();
  std::vector<uint8_t> stage(bytes);
  std::vector<double> ms[2];
  // CPU work only. Include allocation, capture conversion and host staging
  // for a new publication. Vulkan and viewer wakeups are measured separately.
  for(int i=0;i<56;++i) for(int j=0;j<2;++j) {
    const int path=(i+j)%2;
    auto t=std::chrono::steady_clock::now();
    if (!path) {
      auto fresh=std::make_shared<RevealFrame>();
      assert(copyReveal(plan,pixels.data(),w,h,4*w,format,*fresh));
      assert(fresh->rgba.size()==bytes);
      std::memcpy(stage.data(),fresh->rgba.data(),bytes);
    } else {
      assert(!stream.update(pixels.data(),w,h,4*w,format) && stream.frame()==first);
    }
    auto end=std::chrono::steady_clock::now();
    if(i>=8)ms[path].push_back(std::chrono::duration<double,std::milli>(end-t).count());
  }
  assert(first->rgba==stage);
  for(auto &v:ms)std::sort(v.begin(),v.end());
  printf("unchanged capture, CPU median (48 per path), publish + stage %.3f ms, compare %.3f ms, staged bytes %zu -> 0\n",
         ms[0][23],ms[1][23],bytes);
}
int main(){
  verifyPublisher();
  const int w=3840,h=2160;
  const Display disp{"DP",true,0,0,2560,1440};
  auto plan=revealPair({"rear",0,0,2560,1440},{"front",245,201,1970,1009,true},disp,.48,1.5);
  assert(plan);
  std::vector<uint8_t> px(size_t(w)*h*4);
  for(int signal:{0,1,2}) {
    for(int y=0;y<h;++y)for(int x=0;x<w;++x){
      auto p=px.data()+4*(size_t(y)*w+x);
      for(int k=0;k<3;++k) p[k]=uint8_t(120+60*std::sin((x+2*k)*.012)+32*std::cos(y*.03)
                           +(signal==1 ? 12*std::sin(y*.6+x*.35) : signal==2 && x%13<3 ? 40 : 0));
      p[3]=255;
    }
    repeats(*plan,px,w,h);
    RevealFrame frames[4];
    std::vector<double> times[4];
    for (int k=0;k<52;++k) for(int i=0;i<4;++i){
      int id=(i+k)%4;
      auto t=std::chrono::steady_clock::now();
      assert(copyReveal(*plan,px.data(),w,h,w*4,0x34325241u,frames[id],StripScale(id)));
      auto end=std::chrono::steady_clock::now();
      if(k>=4)times[id].push_back(std::chrono::duration<double,std::milli>(end-t).count());
    }
    for(int id=0;id<4;++id){
      auto &ms=times[id];std::sort(ms.begin(),ms.end());
      int worst=0;double sum2=0;size_t n=0;
      for(int i=0;i<4;++i){
        auto &orig=frames[0].strips[i],&s=frames[id].strips[i];
        assert(orig.rect==s.rect && s.width && s.height);
        for(int y=0;y<orig.height;++y)for(int x=0;x<orig.width;++x)for(int c=0;c<3;++c) {
          const auto get=[&](int a,int b){return frames[id].rgba[s.offset+4*(std::clamp(b,0,s.height-1)*s.width+std::clamp(a,0,s.width-1))+c];};
          double sx=(x+.5)*s.width/orig.width-.5,sy=(y+.5)*s.height/orig.height-.5;
          int a=int(std::floor(sx)),b=int(std::floor(sy));double u=sx-a,v=sy-b;
          double value=(1-v)*((1-u)*get(a,b)+u*get(a+1,b))+v*((1-u)*get(a,b+1)+u*get(a+1,b+1));
          double err=value-frames[0].rgba[orig.offset+4*(y*orig.width+x)+c];
          worst=std::max(worst,int(std::lround(std::abs(err))));sum2+=err*err;++n;
        }
      }
      printf("pattern %d, %s: %.3f ms median, %.3f p95, %zu bytes, RGB rms %.3f, peak %d/255\n",
              signal,id==0?"native":id==1?"1440p":id==2?"1080p":"auto",ms[23],ms[45],frames[id].rgba.size(),std::sqrt(sum2/n),worst);
      if(id==3)assert(signal!=2 || frames[id].rgba==frames[0].rgba);
    }
  }
}
