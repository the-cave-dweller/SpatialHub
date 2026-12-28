/* neural_stage.cpp — see neural_stage.h. */
#include "neural_stage.h"
#include "weft_neural.h"
#include "neural_model.h"
#include "neural_offload.h"
#include "neural_switch.h"

#include <dlfcn.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace {
void imageBarrier(VkCommandBuffer cb, VkImage image, VkImageLayout from, VkImageLayout to) {
  VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  b.oldLayout = from, b.newLayout = to;
  b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, b.image = image;
  b.srcAccessMask = from == VK_IMAGE_LAYOUT_UNDEFINED ? 0 : VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
  b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
  b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
}
ShvImage imageOf(VkImage image, VkFormat format, int w, int h, VkImageUsageFlags usage) {
  ShvImage im{};
  im.image = image, im.format = format, im.extent = {(uint32_t)w, (uint32_t)h}, im.usage = usage, im.layout = VK_IMAGE_LAYOUT_GENERAL;
  return im;
}
}  // namespace

void NeuralStage::logLine(void *, const char *line) {
  std::printf("[neural-viewer] %s\n", line);
  std::fflush(stdout);
}
PFN_vkVoidFunction NeuralStage::deviceProc(void *context, const char *name) {
  const NeuralStage *s = (const NeuralStage *)context;
  return s->dev_ && s->dev_->device() ? vkGetDeviceProcAddr(s->dev_->device(), name) : nullptr;
}
PFN_vkVoidFunction NeuralStage::instanceProc(void *context, const char *name) {
  const NeuralStage *s = (const NeuralStage *)context;
  return s->dev_ && s->dev_->instance() ? vkGetInstanceProcAddr(s->dev_->instance(), name) : nullptr;
}

bool NeuralStage::attach(VkDev &dev) {
  if (plugin_) return true;
  if (std::getenv("SPATIALHUB_NEURAL_VIEWER_OFF")) return false;   /* this viewer without the pass, whatever is installed */
  modulePath_ = neuralviewer::installedModule();
  if (modulePath_.empty()) return false;
  library_ = dlopen(modulePath_.c_str(), RTLD_NOW | RTLD_LOCAL);
  if (!library_) {
    std::printf("[neural-viewer] the plugin's viewer module could not be opened: %s\n", dlerror());
    return false;
  }
  const ShvEntry entry = (ShvEntry)dlsym(library_, SHV_ENTRY_SYMBOL);
  const ShvPlugin *plugin = entry ? entry(SHV_ABI_VERSION) : nullptr;
  if (!plugin || plugin->abi_version != SHV_ABI_VERSION || plugin->struct_size < sizeof(ShvPlugin) || !plugin->query_device || !plugin->create ||
      !plugin->destroy || !plugin->configure || !plugin->record || !plugin->tick) {
    std::printf("[neural-viewer] %s does not speak the viewer's interface, version %u: left out\n", modulePath_.c_str(), SHV_ABI_VERSION);
    dlclose(library_), library_ = nullptr;
    return false;
  }
  plugin_ = plugin, dev_ = &dev;
  host_ = {sizeof(ShvHost), SHV_ABI_VERSION, this, logLine, deviceProc, instanceProc};
  dev.askBeforeDevice([this](VkInstance, VkPhysicalDevice physical, VkDev::Wish &wish) {
    request_ = {};
    request_.struct_size = sizeof request_;
    plugin_->query_device(&host_, physical, &request_);
    asked_ = true;
    if (request_.refusal || !request_.extension_count) return;   /* the card cannot: the device is made as always */
    for (uint32_t i = 0; i < request_.extension_count; i++) wish.extensions.push_back(request_.extensions[i]);
    wish.features = request_.features;
  });
  std::printf("[neural-viewer] %s %s loaded from %s\n", plugin_->name ? plugin_->name : "?", plugin_->version ? plugin_->version : "?", modulePath_.c_str());
  std::fflush(stdout);
  return true;
}

bool NeuralStage::start(VkDev &dev) {
  if (!plugin_ || self_) return self_ != nullptr;
  dev_ = &dev;
  VkPhysicalDeviceProperties pp{};
  vkGetPhysicalDeviceProperties(dev.phys(), &pp);
  std::vector<const char *> extensions;
  for (const std::string &e : dev.deviceExtensions()) extensions.push_back(e.c_str());
  const std::string config = neuralown::configPath(), state = neuralswitch::stateDir();
  ::mkdir(state.c_str(), 0700);
  ShvDeviceInfo info{};
  info.struct_size = sizeof info;
  info.instance = dev.instance(), info.physical_device = dev.phys(), info.device = dev.device(), info.queue_family = dev.queueFamily();
  info.vendor_id = pp.vendorID, info.device_id = pp.deviceID, info.device_name = pp.deviceName;
  info.extension_count = (uint32_t)extensions.size(), info.extensions = extensions.data();
  info.request_granted = asked_ && !request_.refusal && dev.wishGranted() ? 1 : 0;
  info.config_path = config.c_str(), info.state_dir = state.c_str();
  self_ = plugin_->create(&host_, &info);
  if (!self_) {
    std::printf("[neural-viewer] the module stayed out of this viewer's device\n");
    return false;
  }
  VkCommandPoolCreateInfo cpi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  cpi.queueFamilyIndex = dev.queueFamily(), cpi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
  VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, cai.commandBufferCount = (uint32_t)cbs_.size();
  VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
  bool ok = vkCreateCommandPool(dev.device(), &cpi, nullptr, &pool_) == VK_SUCCESS;
  cai.commandPool = pool_;
  ok = ok && vkAllocateCommandBuffers(dev.device(), &cai, cbs_.data()) == VK_SUCCESS;
  for (VkFence &f : fences_) ok = ok && vkCreateFence(dev.device(), &fci, nullptr, &f) == VK_SUCCESS;
  if (!ok) {
    std::printf("[neural-viewer] no command buffers for the pass: it stays off\n");
    stop();
    return false;
  }
  return true;
}

void NeuralStage::dropFlow() {
  if (!dev_ || !dev_->device()) return;
  weft_.destroy();
  dev_->destroyImg(pair_[0]), dev_->destroyImg(pair_[1]);
  pairW_ = pairH_ = srcW_ = srcH_ = 0, pairFresh_ = true, havePrevious_ = false;
}

void NeuralStage::stop() {
  temporal_.invalidate();
  if (claimContent_ != -2) neuralviewer::dropClaim((long)::getpid()), claimContent_ = -2;   /* (2.7.7) the pass goes back to whoever is next */
  if (!dev_ || !dev_->device()) {
    self_ = nullptr;
    return;
  }
  vkDeviceWaitIdle(dev_->device());
  if (self_) plugin_->destroy(self_);
  self_ = nullptr;
  dropFlow();
  for (VkFence &f : fences_)
    if (f) vkDestroyFence(dev_->device(), f, nullptr), f = VK_NULL_HANDLE;
  if (pool_) vkDestroyCommandPool(dev_->device(), pool_, nullptr), pool_ = VK_NULL_HANDLE;
  cbs_.fill(VK_NULL_HANDLE);
}

void NeuralStage::look(int content, const std::string &gameKey, long gamePid, double now) {
  if (!running()) return;
  bool changed = !configured_ || gameKey != gameKey_;
  if (now - lookedAt_ >= 1.0 || now < lookedAt_ || changed || (content == neuralviewer::Game) != (claimContent_ == neuralviewer::Game)) {
    lookedAt_ = now;
    const std::string defaultModel = neuralmodel::automaticName();
    if (defaultModel != defaultModel_) { defaultModel_ = defaultModel; changed = true; }
    struct stat st {};
    const long stamp = ::stat(neuralown::configPath().c_str(), &st) == 0 ? (long)(st.st_mtim.tv_sec * 1000000007L + st.st_mtim.tv_nsec + st.st_size) : 0;
    if (stamp != configStamp_) {
      configStamp_ = stamp, changed = true;
      configText_.clear();
      neuralown::readFile(neuralown::configPath(), &configText_);
    }
    /* (3.0) the plugin in the game under this viewer says it stands aside for this card («la muestra ella», chosen or
       Automatic with the game drawn on the other card): its network runs here, with the game's own look */
    bool handed = false;
    using Handoff = neuraloffload::ViewerHandoff;
    Handoff route = Handoff::None;
    sourceFps_ = 0.0;
    long sourcePid = 0;
    gamePci_.clear();
    if (content == neuralviewer::Game && viewerOnly_) {
      // Reuse the game's model and passes without waiting for an in-game plugin.
      handed = neuralown::parse(configText_, gameKey).enabled;
    } else if (content == neuralviewer::Game) {
      const auto choice = neuraloffload::resolve(configText_, gameKey, monitorKey_, offload::of(monitorKey_, "").neural, false);
      const auto p = gameKey.empty() ? neuralswitch::Plugin{} : neuralswitch::pluginOf(gameKey, 3.0);
      const auto live = p.found ? neuraloffload::parseNow(p.raw) : neuraloffload::Now{};
      gamePci_ = live.gamePci;
      route = neuraloffload::viewerHandoff(live, choice.mode == neuraloffload::SecondShows, dev_->pci(), outputPci_);
      handed = route == Handoff::Automatic || (route == Handoff::Explicit && p.enabled);
      if (route != Handoff::None) sourcePid = p.pid;
      if (route == Handoff::Explicit) sourceFps_ = live.sourceFps;
    }
    if (handed != handed_ || route != handoff_ || sourcePid != handedSourcePid_) {
      handed_ = handed, handoff_ = route, handedSourcePid_ = sourcePid, changed = true;
      std::printf("[neural-viewer] app %s pid %ld: %s\n", gameKey.c_str(), sourcePid,
                  route == Handoff::Explicit ? "explicit display handoff, source-paced" :
                  route == Handoff::Automatic ? "automatic display handoff, source-paced" :
                  route == Handoff::Waiting ? "waiting for the handoff on a separate display device" : "display handoff ended");
      std::fflush(stdout);
    }
  }
  /* who acts inside a game, at every frame offered (it looks at most ten times a second by itself): a pass of our own in the
     game, or Neural Forge's, and this one stands aside. On the desktop the game is one more window of the picture. Asked only
     while some content has the pass on: with all of it off nothing is looked at */
  if (changed) {   /* what is on, as the file says now (the module is told below) */
    for (int c = 0; c < 3; c++)
      enabled_[c] = neuralviewer::parse(configText_, neuralviewer::sectionOf(c, c == neuralviewer::Game ? gameKey : std::string(),
                                                                          c == neuralviewer::Desktop ? std::string() : screen_)).enabled;
    if (handed_) enabled_[neuralviewer::Game] = true;
  }
  const bool any = enabled_[0] || enabled_[1] || enabled_[2];
  /* (2.7.7) one screen at a time: once a second (and when what it shows or its switch changes) this viewer says what it shows
     and whether its user wants the pass on it, and reads what the others say. Not the holder: it stands aside */
  {
    const bool wants = content >= 0 && content < 3 && enabled_[content] && handoff_ != neuraloffload::ViewerHandoff::Waiting;
    const std::string app = content == neuralviewer::Game ? gameKey : std::string();
    if (content != claimContent_) claimContent_ = content, claimSince_ = neuralviewer::wallSeconds();
    if (now - claimedAt_ >= 1.0 || now < claimedAt_ || wants != claimWants_ || app != claimApp_ || changed) {
      claimedAt_ = now, claimWants_ = wants, claimApp_ = app;
      neuralviewer::Claim mine;
      mine.pid = (long)::getpid(), mine.screen = screen_, mine.output = output_, mine.name = outputName_, mine.app = app;
      mine.content = content, mine.wants = wants, mine.since = claimSince_;
      mine.viewerPci = dev_->pci();
      neuralviewer::writeClaim(mine);
      const std::vector<neuralviewer::Claim> claims = neuralviewer::claimsNow();
      const long holder = neuralviewer::holderOf(claims);
      const neuralviewer::Claim *other = holder > 0 && holder != mine.pid ? neuralviewer::claimOf(claims, holder) : nullptr;
      const std::string elsewhere = wants && other ? neuralviewer::elsewhereFor(*other) : std::string();
      if (elsewhere != elsewhere_) {
        if (!elsewhere.empty()) std::printf("[neural-viewer] one screen at a time: the pass is on %s (pid %ld, its %s), this one waits\n",
                                            other->output.c_str(), holder, other->content >= 0 ? neuralviewer::kSections[other->content] : "?");
        else std::printf("[neural-viewer] one screen at a time: the pass is back here\n");
        std::fflush(stdout);
        elsewhere_ = elsewhere;
      }
    }
  }
  std::string aside = any ? neuralviewer::inGame(content == neuralviewer::Game ? gameKey : std::string(), gamePid) : std::string();
  if (aside.empty()) aside = elsewhere_;
  if (aside.empty() && handoff_ == neuraloffload::ViewerHandoff::Waiting) aside = "waiting for a separate display device and game handoff";
  changed = changed || aside != aside_;
  if (!changed) return;
  if (aside != aside_ && aside.rfind(neuralviewer::kElsewhere, 0) != 0 && aside_.rfind(neuralviewer::kElsewhere, 0) != 0) {
    if (!aside.empty()) std::printf("[neural-viewer] standing aside: a renderer inside the game acts on this picture (%s)\n", aside.c_str());
    else std::printf("[neural-viewer] nobody acts inside a game any more: the viewer's pass is back\n");
    std::fflush(stdout);
  }
  if (gameKey != gameKey_ || aside != aside_) temporal_.invalidate();
  configured_ = true, aside_ = aside, gameKey_ = gameKey, settingsSerial_++;
  const bool contrastSupported = plugin_->version && neuralviewer::supportsContrast(plugin_->version);
  for (int c = 0; c < 3; c++) {
    const std::string section = neuralviewer::sectionOf(c, c == neuralviewer::Game ? gameKey : std::string(), c == neuralviewer::Desktop ? std::string() : screen_);
    const neuralviewer::Settings s = neuralviewer::parse(configText_, section);
    enabled_[c] = s.enabled, history_[c] = s.history != 0;
    bool needsDepth = false;
    std::string lines;
    if (c == neuralviewer::Game && handed_ && !s.enabled) {
      lines = neuralviewer::handoffModuleLines(configText_, gameKey, monitorKey_, s, aside, contrastSupported, &needsDepth, wideFollow_);
      enabled_[c] = true, history_[c] = true;
    } else {
      const float limit = c == neuralviewer::Video ? videoLimit_ : 1.0f;
      lines = neuralviewer::moduleLines(configText_, section, aside, contrastSupported, &needsDepth, wideFollow_, limit);
      if (limit < s.modelResolution && s.enabled)
        std::printf("[neural-viewer] high-refresh Weft video: %.1f %% model, native output (profile %.1f %%)\n",
                    100.0 * limit, 100.0 * s.modelResolution);
    }
    if (c == neuralviewer::Game && enabled_[c] && weftneural::applyModelScale(lines, gameScale_))
      std::printf("[neural-viewer] Weft automatic game model scale %.2f %%, native output\n", 100.0 * gameScale_);
    const auto config = neuralown::sections(lines);
    const auto &settings = config.front().lines;
    areaFaces_[c] = neuralviewer::needsFaceDetection(settings);
    bool areaOn = false;
    for (const auto &[key, value] : settings)
      if (key == "foveated") areaOn = value == "1";
    const bool wideHead = neuralviewer::configureWideFocus(lines, plugin_->version ? plugin_->version : "", wideFollow_,
                                                           needsDepth, areaFaces_[c]);
    headFoveation_[c] = wideHead || (areaOn && neuralfovea::sectionFollow(settings, neuralfovea::Depth) == neuralfovea::Head);
    depthFoveation_[c] = needsDepth && plugin_->version && neuralviewer::versionAtLeast(plugin_->version, 0, 5, 19);
    std::string model = defaultModel_;
    for (const auto &[key, value] : settings)
      if (key == "model") model = neuralmodel::effectiveName(value);
    lines += "\nmodel = " + model + "\n";
    temporal_.configure(c, lines);
    plugin_->configure(self_, (uint32_t)c, lines.c_str());
  }
}

bool NeuralStage::finished(uint64_t run) const {
  if (run > serial_) return false;
  if (run == 0 || run + kRing <= serial_ || !dev_) return true;   /* its fence has come round again since: it was waited for */
  return vkGetFenceStatus(dev_->device(), fences_[run % kRing]) == VK_SUCCESS;
}

bool NeuralStage::prepareFlow(int w, int h) {
  if (flowBroken_ || !dev_->storageExtendedFormats()) return false;
  if (weft_.ready() && srcW_ == w && srcH_ == h) return true;
  if (!finished(serial_)) vkDeviceWaitIdle(dev_->device());   /* only outstanding neural runs use the old flow pair */
  dropFlow();
  /* about 540 rows, a whole part of the frame: what Weft's own analysis works at whatever the frame's size (weft.h) */
  const int factor = std::max(1, (h + 270) / 540);
  const int pw = std::max(64, w / factor), ph = std::max(64, h / factor);
  std::string err;
  bool ok = dev_->createImage(pw, ph, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT, pair_[0], &err) &&
            dev_->createImage(pw, ph, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT, pair_[1], &err);
  if (ok) {
    const VkImageView views[2] = {pair_[0].view, pair_[1].view};
    Weft::Options options;
    ok = weft_.init(dev_->phys(), dev_->device(), pw, ph, views, 1, options, &err);
  }
  if (!ok) {
    std::printf("[neural-viewer] no flow for the network's history (%s): it runs without one\n", err.c_str());
    std::fflush(stdout);
    dropFlow();
    flowBroken_ = true;
    return false;
  }
  pairW_ = pw, pairH_ = ph, srcW_ = w, srcH_ = h, pairFresh_ = true, havePrevious_ = false, newest_ = 0;
  return true;
}

bool NeuralStage::run(const VkImg &src, VkFormat srcFormat, const VkImg &out, bool outFresh, int content, float split, bool cut, const Depth &depth, Timer timer) {
  if (cut) temporal_.invalidate();
  if (!wants(content) || !src.valid() || !out.valid() || src.w != out.w || src.h != out.h) return false;
  const size_t slot = (size_t)((serial_ + 1) % kRing);
  if (vkGetFenceStatus(dev_->device(), fences_[slot]) != VK_SUCCESS) return false;   /* four runs on the card already: this frame goes as it came */
  const bool flow = history_[content] && prepareFlow(src.w, src.h);
  const VkCommandBuffer cbFlow = cbs_[slot * 2], cbPass = cbs_[slot * 2 + 1];
  VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  if (vkResetCommandBuffer(cbPass, 0) != VK_SUCCESS || vkBeginCommandBuffer(cbPass, &begin) != VK_SUCCESS) return false;

  const VkImageUsageFlags read = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
  cut = temporal_.begin(content, src.w, src.h, static_cast<int>(srcFormat), split >= 0.0f);
  ShvFrame frame{};
  frame.struct_size = sizeof frame, frame.content = (uint32_t)content, frame.frame = ++frames_, frame.command_buffer = cbPass;
  frame.color = imageOf(src.img, srcFormat, src.w, src.h, read);
  frame.out = imageOf(out.img, srcFormat, out.w, out.h, read | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
  if (flow) {
    /* Weft's flow: its last two channels say where each texel of the newest frame came from, in its own texels */
    frame.flow = imageOf(weft_.flowImage(), VK_FORMAT_R16G16B16A16_SFLOAT, weft_.flowWidth(), weft_.flowHeight(), read);
    frame.flow_scale[0] = 1.0f / (float)std::max(1, weft_.flowWidth()), frame.flow_scale[1] = 1.0f / (float)std::max(1, weft_.flowHeight());
    frame.flow_lanes = 1;
    if (havePrevious_ && !cut) frame.flags |= SHV_FRAME_FLOW;
  }
  if (depth.image && depth.w > 1 && depth.h > 1) frame.depth = imageOf(depth.image, depth.format, depth.w, depth.h, read);
  if (cut) frame.flags |= SHV_FRAME_RESET;
  frame.compare_split = split;
  if (plugin_->record(self_, &frame) != SHV_RECORD_DONE) {
    vkEndCommandBuffer(cbPass);   /* not submitted: reset at its next turn */
    havePrevious_ = false;
    return false;
  }
  if (timer.pool) vkCmdWriteTimestamp(cbPass, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, timer.pool, timer.first + 1);
  if (vkEndCommandBuffer(cbPass) != VK_SUCCESS) return false;

  /* ahead of the module's commands, in the same submit: `out` given its layout the first time, and the flow */
  if (vkResetCommandBuffer(cbFlow, 0) != VK_SUCCESS || vkBeginCommandBuffer(cbFlow, &begin) != VK_SUCCESS) return false;
  if (timer.pool) {
    vkCmdResetQueryPool(cbFlow, timer.pool, timer.first, 2);
    vkCmdWriteTimestamp(cbFlow, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, timer.pool, timer.first);
  }
  if (outFresh) imageBarrier(cbFlow, out.img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
  const int k = pairFresh_ ? 0 : 1 - newest_;
  if (flow) {
    /* the frame, small, into the older of the two copies (the first time into both: there is no frame before it) */
    for (int t = 0; t < 2; t++) {
      if (t != k && !pairFresh_) continue;
      imageBarrier(cbFlow, pair_[t].img, pairFresh_ ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
      VkImageBlit r{};
      r.srcSubresource = r.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
      r.srcOffsets[1] = {src.w, src.h, 1}, r.dstOffsets[1] = {pairW_, pairH_, 1};
      vkCmdBlitImage(cbFlow, src.img, VK_IMAGE_LAYOUT_GENERAL, pair_[t].img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r, VK_FILTER_LINEAR);
      imageBarrier(cbFlow, pair_[t].img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL);
    }
    weft_.recordAnalysis(cbFlow, k);
  }
  if (vkEndCommandBuffer(cbFlow) != VK_SUCCESS) return false;
  const VkCommandBuffer both[2] = {cbFlow, cbPass};
  VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  submit.commandBufferCount = 2, submit.pCommandBuffers = both;
  /* rendering and frame generation use this same queue: whatever they record from now on reads `out` after this */
  if (vkResetFences(dev_->device(), 1, &fences_[slot]) != VK_SUCCESS || vkQueueSubmit(dev_->queue(), 1, &submit, fences_[slot]) != VK_SUCCESS) {
    std::printf("[neural-viewer] the pass could not be submitted: off for this session\n");
    std::fflush(stdout);
    for (bool &e : enabled_) e = false;
    return false;
  }
  serial_++;
  if (flow) newest_ = k, pairFresh_ = false;
  havePrevious_ = flow;
  temporal_.submitted();
  return true;
}

void NeuralStage::tick(uint64_t presented) {
  if (running()) plugin_->tick(self_, presented);
}

std::string NeuralStage::statusLine() {
  char line[1800] = "";
  if (running() && plugin_->status) plugin_->status(self_, line, sizeof line);
  return line;
}
