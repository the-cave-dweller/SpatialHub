// Standalone A/B, no ONNX model, captures or panel required.
// g++ -I src -O3 -std=c++17 -fopenmp -ffunction-sections -fdata-sections -Wl,--gc-sections tools/test_estimated_depth.cpp -lplacebo -lpng -o /tmp/planes-test
// OMP_NUM_THREADS=4 /tmp/planes-test DEVICE shaders/weave.frag
#define main stereo_test_main
#include "test_stereo_pace.cpp"
#undef main
#include "../src/depth.cpp"  // exercise the actual internal guided filters
#include <chrono>
#include <numeric>

namespace plane_test {
constexpr int n=518, count=n*n;
constexpr float focus=.28f, gain=28.2f, nearLimit=12.67f*1.25f, farLimit=9.98f*1.25f;
float displacement(float d) {
  const float s=(d-focus)*gain;
  const float k=std::max(0.f, s>0 ? 1/nearLimit-1/(gain*(1-focus)) : 1/farLimit-1/(gain*focus));
  return s/(1+std::abs(s)*k);
}

void checkModes() {
  Planos p{true,.1f,.7f,.5f};
  for(float strength : {0.f,.2f,.3f,.35f,.4f,.5f,.6f,.65f,.7f,1.f}) {
    for(int samples : {0,1,2,3}) for(bool estimate : {false,true}) {
      std::vector<float> a(1025);
      for(int i=0;i<=1024;++i) a[i]=i/1024.f;
      auto b=a;
      const float f=aplicarPlanos(a.data(),a.size(),p,strength,samples);
      const float g=estimated_planes::apply(b.data(),b.size(),p,strength,samples,estimate);
      if (!estimate || samples || strength>=.65f || !strength)
        require(a==b && f==g,"changed native, sampled, hard planes or disabled path");
      for(size_t i=1;i<b.size();++i) require(b[i]>=b[i-1]-1e-6f && std::isfinite(b[i]),"non-monotone transfer");
    }
  }
  std::vector<float> a(12,.5f);
  require(estimated_planes::apply(a.data(),12,{},.3f,0,true)==0 && a==std::vector<float>(12,.5f),"changed a single plane");
  std::cout<<"80 transfer configurations, native and opt-out identity, hard and discrete modes, monotonicity and invalid plane OK\n";
}

void bench() {
  std::vector<float> input(count), work(count);
  Planos p{true,.1f,.7f,.5f};
  for(int i=0;i<count;++i) input[i]=((i*77)%997)/996.f;
  std::vector<double> times[2];
  double checksum=0;
  for(int i=-32; i<512; ++i) for(int k=0;k<2;++k) {
    int alt=k ^ (i&1);
    work=input;
    const auto t=std::chrono::steady_clock::now();
    float q=estimated_planes::apply(work.data(),count,p,.3f,0,alt);
    auto dt=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-t).count();
    if (i>=0) times[alt].push_back(dt);
    checksum+=q+work[i+64];
  }
  require(checksum>0,"benchmark unused");
  for(auto &t:times) std::sort(t.begin(),t.end());
  std::printf("518x518 transfer alone, 512 interleaved pairs. CPU median us %.3f to %.3f, p95 %.3f to %.3f\n",
              times[0][255],times[1][255],times[0][486],times[1][486]);
}

struct Sample {
  std::vector<float> depth,guide;
  float inner,edge,span;
};

Sample field(float delta,bool alt) {
  std::vector<float> input(count),guide(count),work(9*count),tmp(count),out(count),prior(count);
  for(int y=0;y<n;++y) for(int x=0;x<n;++x) {
    int i=y*n+x;
    bool object=x>=208 && x<310 && y>=198 && y<320;
    input[i]=object ? .4f+delta*(y>=259?.5f:-.5f) : (x<259?.1f:.7f);
    guide[i]=object ? (y>=259?.82f:.18f) : (x<259?.91f:.10f);
  }
  Planos fixed;
  for(int frame=0;frame<16;++frame) {
    for(int i=0;i<count;++i) tmp[i]=frame ? .65f*input[i]+.35f*prior[i] : input[i];
    filtroGuiado(guide.data(),tmp.data(),out.data(),n,8,.04f,work.data());
    filtroGuiado(out.data(),out.data(),tmp.data(),n,48,.002f,work.data());
    for(int i=0;i<count;++i) out[i]=std::clamp(out[i]+(out[i]-tmp[i]),0.f,1.f);
    const auto p=buscarPlanos(out.data(),count);
    require(p.valido,"two planes missing");
    if(!frame) fixed=p;
    else if(std::abs(fixed.frente-p.frente)>=.004f || std::abs(fixed.fondo-p.fondo)>=.004f) {
      fixed.frente+=.08f*(p.frente-fixed.frente);
      fixed.fondo+=.08f*(p.fondo-fixed.fondo);
    }
    estimated_planes::apply(out.data(),count,fixed,.3f,0,alt);
    for(int i=0;i<count;++i) prior[i]=std::round(255*out[i])/255;
  }
  const auto at=[&](int x,int y){return displacement(prior[y*n+x]);};
  float inner=at(259,259)-at(259,258),edge=at(259,60)-at(258,60),span=at(360,60)-at(180,60);
  return {std::move(prior),std::move(guide),inner,edge,span};
}

// Two 32x64 crops of the same map. Real silhouette on the left and
// erroneous horizontal seam inside the subject on the right. Near-4K scale.
constexpr int w=512,h=256;
std::array<float,2> refine(Fixture &f,const Sample &map,float mode) {
  Image tex{64,64,Bytes(64*64*4)},screen{w,h,Bytes(w*h*4,255)};
  for(int y=0;y<64;++y) for(int x=0;x<64;++x) {
    int i=(x<32?y+28:y+227)*n+(x%32)+243, j=4*(64*y+x);
    tex.rgba[j]=std::lround(255*map.depth[i]);
    for(int c=1;c<4;++c) tex.rgba[j+c]=std::lround(255*map.guide[i]);
  }
  for(int y=0;y<h;++y) for(int x=0;x<w;++x) for(int c=0;c<3;++c)
    screen.rgba[4*(y*w+x)+c]=tex.rgba[4*((y/4)*64+x/8)+1];
  pl_tex_destroy(f.gpu,&f.source);
  pl_tex_destroy(f.gpu,&f.depth);
  f.source=f.texture(f.rgba,w,h,screen.rgba.data());
  f.depth=f.texture(f.rgba,64,64,tex.rgba.data());
  auto u=parameters(w,h);
  u.tun[3]={1,gain/w,focus,3};
  u.tun[4]={0,nearLimit,farLimit,0};
  u.tun[9]={0,1,0,mode};
  f.draw(1,u,f.fine[1]);
  auto result=f.read(f.fine[1]);
  auto at=[&](int x,int y){
    int k=4*(y*w+x);
    return displacement((result[k]+result[k+1]/255.f)/255.f);
  };
  float inner=0,edge=0;
  for(int j=-16;j<16;++j) {
    inner=std::max(inner,std::abs(at(384,128+j)-at(384,127+j)));
    edge=std::max(edge,std::abs(at(128+j,128)-at(127+j,128)));
  }
  return {inner,edge};
}
} // namespace plane_test

int main(int argc,char **argv) try {
  using namespace plane_test;
  require(argc==3,"expected device and shader path");
  checkModes();
  bench();
  Image src{w,h,Bytes(4*w*h,255)}, depth{64,64,Bytes(64*64*4)};
  char *paths[]={argv[2],argv[2]};
  Fixture f(argv[1],paths,src,depth,false);
  for(float d:{.06f,.08f,.1f,.12f,.14f,.16f}) {
    const auto original=field(d,false), candidate=field(d,true);
    std::printf("input %.2f | adjacent map samples (px/eye) internal %.3f to %.3f | real edge %.3f to %.3f | distant %.3f to %.3f\n",
         d,original.inner,candidate.inner,original.edge,candidate.edge,original.span,candidate.span);
    require(candidate.inner<=original.inner+.001f && candidate.edge>original.edge*.90f &&
            std::abs(original.span-candidate.span)<.10f,"internal seam or real contour regression");
    for(float mode : {1.f,1.5f}) {
      auto a=refine(f,original,mode), b=refine(f,candidate,mode);
      std::printf("mode %.1f | max adjacent refined pixels (px/eye) internal %.3f to %.3f | real edge %.3f to %.3f\n",mode,a[0],b[0],a[1],b[1]);
      require(b[0]<=a[0]+.05f && b[1]>.9f*a[1] && a[1]>6.f,"refinement or real contour regression");
    }
  }
  std::puts("OK");
} catch (const std::exception &e) {
  std::cerr<<e.what()<<std::endl;return 1;
}
