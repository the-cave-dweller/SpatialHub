// Integration test with VK_EXT_headless_surface. Link with the viewer objects except
// main and -Wl,--wrap=vkQueuePresentKHR,--wrap=vkCreateSwapchainKHR,--wrap=vkCmdCopyBufferToImage. This test reads
// only the synthetic swapchain created below. Run with SPATIALHUB_DESKTOP_REUSE=1
// and =0, with SPATIALHUB_GAME_REUSE set likewise. Compare both files byte-for-byte.
#include "vkweave.h"
#include "desk_see_through.h"
#include "desk_reveal.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <chrono>
#include <thread>

namespace {
VkDev gpu;
std::string err;
constexpr uint32_t w = 1280, h = 720, bytes = w*h*4;
std::vector<VkImage> buffers;
VkDeviceMemory memory;
VkBuffer readback;
FILE *file;
int submitted = 0, sides = 0;
void require(bool ok, const char *label) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s (%s) on frame %d\n",label,err.c_str(),submitted);
    std::fflush(nullptr); std::_Exit(1);
  }
}
void transition(VkCommandBuffer cb,VkImage image,bool start) {
  VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  b.srcAccessMask=start ? VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT : VK_ACCESS_TRANSFER_READ_BIT;
  b.dstAccessMask=start ? VK_ACCESS_TRANSFER_READ_BIT : 0;
  b.oldLayout=start ? VK_IMAGE_LAYOUT_PRESENT_SRC_KHR : VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
  b.newLayout=start ? VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL : VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
  b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
  b.image=image;
  b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
  vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,nullptr,0,nullptr,1,&b);
}
}
extern "C" VkResult __real_vkCreateSwapchainKHR(VkDevice,const VkSwapchainCreateInfoKHR*,const VkAllocationCallbacks*,VkSwapchainKHR*);
extern "C" VkResult __real_vkQueuePresentKHR(VkQueue,const VkPresentInfoKHR*);
extern "C" VkResult __wrap_vkCreateSwapchainKHR(VkDevice dev,const VkSwapchainCreateInfoKHR *info,const VkAllocationCallbacks *alloc,VkSwapchainKHR *swap) {
  auto test=*info;
  std::fprintf(stderr, "headless %ux%u\n", info->imageExtent.width,info->imageExtent.height);
  require(info->imageExtent.width==w && info->imageExtent.height==h,"swapchain dimensions");
  test.imageUsage|=VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
  auto r=__real_vkCreateSwapchainKHR(dev,&test,alloc,swap);
  if(r==VK_SUCCESS) {
    uint32_t n=0;
    require(vkGetSwapchainImagesKHR(dev,*swap,&n,nullptr)==VK_SUCCESS,"image count");
    buffers.resize(n);
    require(vkGetSwapchainImagesKHR(dev,*swap,&n,buffers.data())==VK_SUCCESS,"swapchain images");
  }
  return r;
}
extern "C" VkResult __wrap_vkQueuePresentKHR(VkQueue queue,const VkPresentInfoKHR *pi) {
  if (file) {
    auto img=buffers.at(pi->pImageIndices[0]);
    auto cb=gpu.beginOneTime(&err);
    require(cb,"begin");
    transition(cb,img,true);
    VkBufferImageCopy cp{};
    cp.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
    cp.imageExtent={w,h,1};
    vkCmdCopyImageToBuffer(cb,img,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,readback,1,&cp);
    transition(cb,img,false);
    require(gpu.endOneTime(cb,&err),"readback");
    void *data=nullptr;
    require(vkMapMemory(gpu.device(),memory,0,bytes,0,&data)==VK_SUCCESS,"map");
    require(std::fwrite(data,1,bytes,file)==bytes,"write result");
    vkUnmapMemory(gpu.device(),memory);
  }
  ++submitted;
  return __real_vkQueuePresentKHR(queue,pi);
}
// Count the exact lateral regions submitted by the production renderer.
extern "C" void __real_vkCmdCopyBufferToImage(VkCommandBuffer,VkBuffer,VkImage,VkImageLayout,uint32_t,const VkBufferImageCopy*);
extern "C" void __wrap_vkCmdCopyBufferToImage(VkCommandBuffer cb,VkBuffer buf,VkImage img,VkImageLayout layout,
                                               uint32_t n,const VkBufferImageCopy *regions) {
  for(uint32_t i=0;i<n;++i) {
    const auto &c=regions[i];
    if(c.imageExtent.width==h && c.imageExtent.height==desk3d::kRevealInside+desk3d::kShadowReach)
      sides|=1<<(c.imageOffset.y/desk3d::kRevealStripHeight);
  }
  __real_vkCmdCopyBufferToImage(cb,buf,img,layout,n,regions);
}
int main(int argc,char **argv) {
  require(argc==2,"output file or - for asynchronous test");
  const bool enabled=!std::getenv("SPATIALHUB_DESKTOP_REUSE") || std::getenv("SPATIALHUB_DESKTOP_REUSE")[0]!='0';
  setenv("ODYSSEYVK_HDR10","2",1); // native output pass over a test surface
  require(gpu.init({VK_KHR_SURFACE_EXTENSION_NAME,VK_EXT_HEADLESS_SURFACE_EXTENSION_NAME},&err),"instance");
  auto create=(PFN_vkCreateHeadlessSurfaceEXT)vkGetInstanceProcAddr(gpu.instance(),"vkCreateHeadlessSurfaceEXT");
  VkSurfaceKHR surface{};
  VkHeadlessSurfaceCreateInfoEXT ci{VK_STRUCTURE_TYPE_HEADLESS_SURFACE_CREATE_INFO_EXT};
  require(create && create(gpu.instance(),&ci,nullptr,&surface)==VK_SUCCESS,"headless surface");
  require(gpu.createDevice({VK_KHR_SWAPCHAIN_EXTENSION_NAME},surface,&err),"device");
  VkWeave v;
  v.withScenes(true,true);
  v.drawDesktop(true);
  v.setPanelPixels(w,h);
  require(v.init(gpu,surface,w,h,&err),"viewer");
  require(gpu.createBuffer(bytes,VK_BUFFER_USAGE_TRANSFER_DST_BIT,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                     VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,readback,memory,&err),"readback");
  if(std::strcmp(argv[1],"-")) require((file=std::fopen(argv[1],"wb")),"open result");
  std::vector<uint8_t> px(bytes,255),map(w*h*2,0);
  for(unsigned i=0;i<w*h;++i) {
    px[4*i]=uint8_t(i*13); px[4*i+1]=uint8_t(i/w*5); px[4*i+2]=uint8_t(i/5);
    map[2*i]=uint8_t((i%w>w/3 && i%w<3*w/4) ? 200 : 40);
  }
  auto upload=[&]{require(v.sourceFromRgba(px.data(),w,h,true,&err),"source");};
  auto depth=[&]{require(v.setDepthMapRG(map.data(),w,h,&err),"depth");};
  auto setup=[&] {
    v.setExactDepth(5);
    v.setCantosFinos(true);
    v.setConverter(.5f,.78f,true);
    v.tuning().weave=true;
    upload();
    depth();
  };
  setup();
  const bool gameEnabled=!std::getenv("SPATIALHUB_GAME_REUSE") || std::getenv("SPATIALHUB_GAME_REUSE")[0]!='0';
  long hits=0;
  long partials=0;
  uint64_t pixelsDrawn=0;
  auto draw=[&](const char *name, bool hit, bool patch=false){
    require(v.frame(&err),"frame");
    auto t=v.tomaTiempos();
    std::printf("%3d %-23s %ld reused, %llu patch pixels\n",submitted,name,t.desktopReused,
                (unsigned long long)t.desktopPatchPixels);
    require(t.desktopReused==int(enabled && hit),name);
    require(t.desktopPatched==int(enabled && patch),name);
    require(t.desktopPatchPixels<=w*h/4 && bool(t.desktopPatchPixels)==bool(t.desktopPatched),"bounded patch");
    hits+=t.desktopReused;
    partials+=t.desktopPatched;
    pixelsDrawn+=t.desktopPatchPixels;
  };
  draw("first",false);
  for(int i=0;i<7;i++) draw("idle",true);
  v.setParalaje(.22f); draw("horizontal",false); draw("still",true);
  v.setParalajeV(-.3f); draw("vertical",false); draw("still",true);
  v.setEye({2,8,65}); draw("pose",false); draw("still",true);
  v.setGazeTilt(.06f,-.02f); draw("tilt",false); draw("still",true);
  long made=0, saved=0;
  auto checkDepth=[&](const char *name, bool refresh) {
    long before=made;
    draw(name,false);
    v.cuentaAfinado(&made,&saved);
    require(made==before+int(refresh),name);
  };
  v.cuentaAfinado(&made,&saved);
  for (int i=0;i<4;++i) {
    px[4*(w*128+60+i)]^=255; upload();
    checkDepth("new capture",!enabled);
  }
  draw("still",true);
  map[0]^=127; depth(); checkDepth("new depth",true); draw("still",true);
  v.setGazeFront({.1f,.2f,.5f,.5f});
  checkDepth("owner map active",true);
  v.setGazeFront({});
  checkDepth("owner map removed",true);
  // One immutable capture, several head positions. Then change a single
  // strip and drop a publication between two successful renders.
  {
    const int left=w/3+1, right=3*w/4;
    auto pair=desk3d::revealPair({"rear",0,0,w,h},{"front",left,0,right-left,h,true},
                                 {"test",true,0,0,w,h},40./255.,1.);
    require(bool(pair),"rear window");
    desk3d::RevealPublisher stream(*pair);
    auto pixels=px;
    auto capture=[&]{return stream.update(pixels.data(),w,h,4*w,0x34324241u);};
    auto render=[&](const char *name, bool changed, bool reuse, int mask) {
      require(v.setDesktopReveal(stream.frame())==changed,"publish");
      sides=0;
      draw(name,reuse);
      require(mask==sides,"uploaded sides");
    };
    require(capture(),"initial strips");
    render("first strips",true,false,3);
    require(!capture(),"identical strips");
    render("duplicate strips",false,true,0);
    v.setParalajeV(.34f);
    render("same strips, Y up",false,false,0);
    v.setParalajeV(-.22f);
    render("same strips, Y down",false,false,0);
    render("stationary strips",false,true,0);
    pixels[4*(w*32+left)]^=1;
    require(capture(),"single change");
    render("only left strip",true,false,1);
    pixels[4*(w*48+right)]^=1;
    require(capture(),"skipped capture");
    pixels[4*(w*64+left)]^=1;
    require(capture(),"both pending");
    render("both strips pending",true,false,3);
    require(stream.update(nullptr,w,h,4*w,0x34324241u),"invalidated");
    render("clear strips",true,false,0);
    require(capture(),"restore");
    render("restore strips",true,false,3);
    v.setDesktopReveal({});
    draw("remove strips",false);
    draw("after strips",true);
  }
  const float rgb[3]={.2f,.9f,.8f};
  v.setCursor(30,30,18,rgb,1,-1); draw("cursor",false,true); draw("still",true);
  v.setCursor(45,30,18,rgb,1,-1); draw("cursor move",false,true); draw("still",true);
  v.setCursor(45,30,18,rgb,1,.4f); draw("pulse",false,true);
  v.noCursor(); draw("hide cursor",false,true); draw("still",true);
  std::vector<HudVertex> hud{{4,4,0,0,1,0,0,.5f},{90,8,0,0,1,0,0,.5f},{4,55,0,0,1,0,0,.5f}};
  v.setHud(hud); draw("translucent HUD",false,true);
  v.setHud(hud); draw("same HUD",true); draw("identical HUD",true);
  hud[1].x=80; v.setHud(hud); draw("HUD move",false,true);
  v.setCursor(16,17,25,rgb,2,.4f); draw("overlap HUD",false,true);
  hud[2].a=.8f; v.setHud(hud); draw("under stationary cursor",false,true);
  v.setCursor(w-1,h-1,34,rgb,1,-1); draw("long jump",false);
  hud[1].g=.9f; v.setHud(hud); draw("distant cursor",false,true);
  v.setCursor(w-1,h-3,29,rgb,1,.05f); draw("clipped pulse",false,true);
  v.noCursor(); draw("clip cleared",false,true);
  v.setCursor(2,1,28,rgb,2,.8f); draw("top left clip",false,true);
  v.setHud({}); hud[2].x=15; v.setHud(hud);
  v.setCursor(55,22,20,rgb,1,-1); draw("coalesced changes",false,true);
  v.setParalajeV(.19f); v.noCursor(); draw("pose beats UI",false);
  hud.push_back({float(w),float(h),0,0,1,0,0,.8f});
  hud.push_back({0,float(h),0,0,0,1,0,.8f});
  hud.push_back({float(w),0,0,0,0,1,1,.8f});
  v.setHud(hud); draw("large overlay",false);
  hud[1].g=.12f; v.setHud(hud); draw("small HUD change",false,true);
  hud.resize(3); v.setHud(hud); draw("large overlay hide",false);
  v.setAtlas({96},1,1); draw("atlas",false); draw("still",true);
  v.setHud({}); draw("HUD hide",false,true); draw("still",true);
  uint8_t a=64; v.setCorrections(&a,1,1,nullptr,0,0); draw("lens",false); draw("still",true);
  v.drawDesktop(false); v.setExactDepth(1.f);
  draw("other viewer",false); draw("not desktop",false);
  v.cuentaAfinado(&made,&saved);
  px[4*(w*120+80)]^=255; upload(); checkDepth("video source changed",true);
  // Real game frames. Keep presenting while waiting for the next picture,
  // but never lose a depth change, a new camera pose or an individual HUD update.
  long gameHits=0, gameCount=0, gamePatches=0;
  uint64_t gameArea=0;
  auto game=[&](const char *name, bool hit, bool patch=false) {
    const auto before=submitted;
    require(v.frame(&err),"game frame");
    const auto t=v.tomaTiempos();
    require(submitted==before+1 && t.n==1 && !t.desktopFrames && t.gameFrames==1,"one game present");
    require(t.gameReused==int(gameEnabled && hit) && t.gamePatched==int(gameEnabled && patch),name);
    require(t.gamePatchPixels<=w*h/4 && bool(t.gamePatchPixels)==bool(t.gamePatched),"bounded game patch");
    gameCount++; gameHits+=t.gameReused; gamePatches+=t.gamePatched; gameArea+=t.gamePatchPixels;
    std::printf("%3d game %-22s %ld reused, %llu patch pixels\n",submitted,name,t.gameReused,
                (unsigned long long)t.gamePatchPixels);
  };
  v.drawOriginalGame(true);
  // The game depth mode is carried by a four-channel guide. A desktop
  // owner map has only two channels and ignores all game depth modes.
  auto guide=px;
  for (size_t i=0;i<map.size()/2;++i) guide[4*i]=map[2*i];
  auto uploadGuide=[&]{require(v.setDepthMapGuia(guide.data(),w,h,&err),"game guide");};
  uploadGuide();
  v.setExactDepth(4.f);
  game("native depth",false);
  for(int i=0;i<3;++i) game("same capture",true);
  hud[0].a=.25f; v.setHud(hud); game("HUD",false,true);
  hud[0].x=32; v.setHud(hud); game("HUD move",false,true);
  v.setHud({}); game("HUD closed",false,true);
  v.setEye({1,-4,65}); game("new pose",false); game("stable pose",true);
  guide[4*(w*130+31)]^=180; uploadGuide(); game("new map",false); game("same map",true);
  for(int i=0;i<3;++i) {
    px[4*(w*32+i+180)]^=255; upload(); game("fresh capture",false);
    game("between captures",true);
  }
  v.setExactDepth(1.5f); game("inferred depth",false); game("inferred repeat",true);
  v.drawOriginalGame(false); draw("leave game",false); draw("video repeat",false);
  v.drawOriginalGame(true); game("return to game",false);
  v.tuning().weave=false; game("2D",false); game("2D repeat",true);
  v.tuning().weave=true; game("3D again",false);
  haz::Ajustes gameBeam;
  gameBeam.puesto=true;
  v.ponerHaz(gameBeam,165,2); game("scan",false); game("scan again",false);
  gameBeam.modo=haz::BfiSimple;
  v.ponerHaz(gameBeam,165,2); game("BFI",false); game("BFI again",false);
  v.ponerHaz({},165,1);
  v.drawOriginalGame(false);
  depth();
  v.setExactDepth(5.f);
  v.drawDesktop(true); draw("desktop again",false); draw("still",true);
  haz::Ajustes beam;
  beam.puesto=true;
  v.ponerHaz(beam,165,1);
  draw("fixed gain",false);
  const auto mark=v.hazCuenta();
  for(int i=0;i<4;++i) draw("gain repeat",true);
  require(v.hazCuenta()==mark+4,"beam clock advances on reused frames");
  beam.ganancia=.7f; v.ponerHaz(beam,165,1);
  draw("brightness change",false); draw("steady brightness",true);
  beam.depura=true; v.ponerHaz(beam,165,1);
  draw("debug",false); draw("debug progress",false);
  beam.depura=false; v.ponerHaz(beam,165,2);
  draw("scan",false); draw("scan progress",false);
  beam.modo=haz::BfiSimple;
  v.ponerHaz(beam,165,2);
  for(int i=0;i<4;++i) draw("BFI",false);
  v.ponerHaz({},165);
  draw("beam off",false); draw("steady off",true);

  auto bg=std::make_shared<desk3d::SeeBackdrop>();
  bg->serial=1; bg->to=h;
  bg->picture={int(w),int(h),px};
  auto frame=std::make_shared<desk3d::SeeThroughFrame>();
  frame->w=w; frame->h=h; frame->backdrop=bg; frame->mapSerial=1;
  frame->rg.resize(w*h*2);
  for(unsigned i=0;i<w*h;++i) {
    frame->rg[2*i]=desk3d::seeCoverage(96,false);
    frame->rg[2*i+1]=i%w<w/2 ? 0:128;
  }
  frame->tintCount=w*h;
  frame->soft=desk3d::glassSample(bg->picture);
  v.setDesktopSeeThrough(frame);
  draw("glass first",false);
  std::this_thread::sleep_for(std::chrono::milliseconds(280));
  draw("glass fade",false); draw("glass steady",true);
  v.cuentaAfinado(&made,&saved);
  px[4*(w*8+120)]^=255; upload(); checkDepth("new colors under glass",!enabled);
  v.setScene(0,0,true); checkDepth("video wallpaper",true);
  v.setScene(0,0,false); checkDepth("static wallpaper",true);
  std::array<float,8> moved{32,16,160,64,42,16,170,64};
  v.setDesktopSeeThrough(frame,moved); checkDepth("mask shifted",true);
  v.setDesktopSeeThrough(frame); checkDepth("mask restored",true);
  auto second=std::make_shared<desk3d::SeeThroughFrame>(*frame);
  second->rg[0]=0; second->mapSerial=2;
  v.setDesktopSeeThrough(second);
  checkDepth("new alpha map",true); draw("glass steady",true);
  auto news=std::make_shared<desk3d::SeeBackdrop>(*bg);
  news->serial=2; news->previous=1;
  news->picture.px.assign(bytes,128);
  frame=std::make_shared<desk3d::SeeThroughFrame>(*second);
  frame->backdrop=news;
  v.setDesktopSeeThrough(frame);
  draw("new backdrop",false); draw("still backdrop",true);
  frame->video=std::make_shared<desk3d::SeeVideo>();
  for(int i=0;i<2;++i) {
    auto live=std::make_shared<desk3d::SeeVideoPicture>();
    live->image={160,90,std::vector<uint8_t>(160*90*4,uint8_t(i*150+20))};
    live->at=std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    frame->video->latest=live;
    v.setDesktopSeeThrough(frame);
    draw("video frame",false); draw("same video frame",true);
  }
  v.setDesktopSeeThrough({});
  draw("transparency removed",false); draw("still",true);
  v.acquireDesktopImage();
  draw("early acquire",true);
  require(v.resize(w,h),"resize");
  setup();
  draw("new swapchain",false); draw("new target steady",true);
  setenv("ODYSSEYVK_HDR10","0",1);
  require(v.resize(w,h),"switch to SDR");
  setup();
  draw("SDR",false); draw("SDR unchanged",false);
  v.drawDesktop(false); v.setExactDepth(4.0f); v.drawOriginalGame(true);
  game("SDR",false); game("SDR unchanged",false);
  std::printf("Game without FG: %ld presents, %ld reused, %ld patches, %llu stereo pixels in patches\n",
              gameCount,gameHits,gamePatches,(unsigned long long)gameArea);
  v.waitIdle();
  if(file) std::fclose(file);
  std::printf("patches %ld, %llu stereo pixels of %llu\n",partials,(unsigned long long)pixelsDrawn,
              (unsigned long long)partials*w*h);
  std::printf("PASS %d frames, %ld reused\n",submitted,hits);
  vkDestroyBuffer(gpu.device(),readback,nullptr);
  vkFreeMemory(gpu.device(),memory,nullptr);
  v.destroy();
  vkDestroySurfaceKHR(gpu.instance(),surface,nullptr);
  gpu.destroy();
}
