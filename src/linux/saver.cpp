/* saver.cpp — see saver.h */
#include "saver.h"

#include "bususuario.h"
#include "idle.h"
#include "pantallas.h"
#include "penguins.h"
#include "pipes.h"
#include "saver_media.h"
#include "saver_windows.h"
#include "screen_lock.h"
#include "scene_pass.h"
#include "solids.h"
#include "window_shots.h"
#include "screensavers.h"
#include "util.h"
#include "vkdev.h"
#include "wallpaper.h"
#include "wallvideo.h"

#include "viewporter-client-protocol.h"
#include "wlr-layer-shell-unstable-v1-client-protocol.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>
#include <map>
#include <mutex>
#include <poll.h>
#include <spawn.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <vulkan/vulkan_wayland.h>
#include <wayland-client.h>

extern char **environ;

namespace {
double clockNow() {
  timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (double)t.tv_sec + 1e-9 * (double)t.tv_nsec;
}
std::atomic<bool> g_end{false};
void onTerm(int) { g_end = true; }

// Manual previews remain open when a game suppresses automatic screensavers.
struct GameWatch {
  bool active = false;
  int fd = -1;
#ifdef HAVE_SDBUS
  sd_bus *bus = nullptr;
  GameWatch() {
    if (abrirBusUsuario(&bus) < 0) return;
    const auto changed = [](sd_bus_message *m, void *data, sd_bus_error *) -> int {
      const char *name, *before, *after;
      if (sd_bus_message_read(m, "sss", &name, &before, &after) > 0)
        static_cast<GameWatch *>(data)->active = *after != '\0';
      return 0;
    };
    const std::string match = std::string("type='signal',sender='org.freedesktop.DBus',interface='org.freedesktop.DBus',member='NameOwnerChanged',arg0='") +
                              wallpaper::kGameActivity + "'";
    if (sd_bus_add_match(bus, nullptr, match.c_str(), changed, this) < 0) return;
    sd_bus_message *reply = nullptr;
    int owned = 0;
    if (sd_bus_call_method(bus, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
                           "NameHasOwner", nullptr, &reply, "s", wallpaper::kGameActivity) >= 0 &&
        sd_bus_message_read(reply, "b", &owned) > 0) active = owned;
    sd_bus_message_unref(reply);
    fd = sd_bus_get_fd(bus);
    dispatch();
  }
  ~GameWatch() { sd_bus_flush_close_unref(bus); }
  void dispatch() {
    int result;
    do { result = sd_bus_process(bus, nullptr); } while (result > 0);
    if (result < 0) fd = -1;
  }
#else
  void dispatch() {}
#endif
};

/* ---- the window ---- */
struct Window {
  wl_display *display = nullptr;
  wl_registry *registry = nullptr;
  wl_compositor *compositor = nullptr;
  zwlr_layer_shell_v1 *shell = nullptr;
  wp_viewporter *viewporter = nullptr;
  wl_seat *seat = nullptr;
  wl_pointer *pointer = nullptr;
  struct Output {
    wl_output *obj = nullptr;
    std::string name;
    int w = 0, h = 0, transform = 0;
  };
  std::vector<std::unique_ptr<Output>> outputs;
  wl_surface *surface = nullptr;
  zwlr_layer_surface_v1 *layer = nullptr;
  wp_viewport *viewport = nullptr;
  int w = 0, h = 0;   /* in points of the desktop */
  bool closed = false, due = true, covers = false;

  static void geometry(void *data, wl_output *, int32_t, int32_t, int32_t, int32_t, int32_t, const char *, const char *, int32_t transform) { static_cast<Output *>(data)->transform = transform; }
  static void mode(void *data, wl_output *, uint32_t flags, int32_t w, int32_t h, int32_t) {
    if (flags & WL_OUTPUT_MODE_CURRENT) static_cast<Output *>(data)->w = w, static_cast<Output *>(data)->h = h;
  }
  static void done(void *, wl_output *) {}
  static void scale(void *, wl_output *, int32_t) {}
  static void name(void *data, wl_output *, const char *n) { static_cast<Output *>(data)->name = n; }
  static void description(void *, wl_output *, const char *) {}
  static void global(void *data, wl_registry *r, uint32_t id, const char *iface, uint32_t version) {
    static const wl_output_listener kOutput = {geometry, mode, done, scale, name, description};
    Window *d = static_cast<Window *>(data);
    if (!strcmp(iface, wl_compositor_interface.name)) d->compositor = static_cast<wl_compositor *>(wl_registry_bind(r, id, &wl_compositor_interface, std::min(version, 4u)));
    else if (!strcmp(iface, zwlr_layer_shell_v1_interface.name)) d->shell = static_cast<zwlr_layer_shell_v1 *>(wl_registry_bind(r, id, &zwlr_layer_shell_v1_interface, 1));
    else if (!strcmp(iface, wp_viewporter_interface.name)) d->viewporter = static_cast<wp_viewporter *>(wl_registry_bind(r, id, &wp_viewporter_interface, 1));
    else if (!strcmp(iface, wl_seat_interface.name) && !d->seat) d->seat = static_cast<wl_seat *>(wl_registry_bind(r, id, &wl_seat_interface, 1));
    else if (!strcmp(iface, wl_output_interface.name) && version >= 4) {
      d->outputs.push_back(std::make_unique<Output>());
      d->outputs.back()->obj = static_cast<wl_output *>(wl_registry_bind(r, id, &wl_output_interface, 4));
      wl_output_add_listener(d->outputs.back()->obj, &kOutput, d->outputs.back().get());
    }
  }
  static void gone(void *, wl_registry *, uint32_t) {}
  static void configure(void *data, zwlr_layer_surface_v1 *l, uint32_t serial, uint32_t w, uint32_t h) {
    Window *d = static_cast<Window *>(data);
    zwlr_layer_surface_v1_ack_configure(l, serial);
    d->w = (int)w, d->h = (int)h;
  }
  static void layerClosed(void *data, zwlr_layer_surface_v1 *) { static_cast<Window *>(data)->closed = true; }
  static void frameDone(void *data, wl_callback *c, uint32_t) {
    wl_callback_destroy(c);
    static_cast<Window *>(data)->due = true;
  }
  static void enter(void *, wl_pointer *p, uint32_t serial, wl_surface *, wl_fixed_t, wl_fixed_t) { wl_pointer_set_cursor(p, serial, nullptr, 0, 0); }
  static void leave(void *, wl_pointer *, uint32_t, wl_surface *) {}
  static void motion(void *, wl_pointer *, uint32_t, wl_fixed_t, wl_fixed_t) {}
  static void button(void *, wl_pointer *, uint32_t, uint32_t, uint32_t, uint32_t) {}
  static void axis(void *, wl_pointer *, uint32_t, uint32_t, wl_fixed_t) {}

  /* `under`: (2.0) the panel's preview, under the panel (it is in the overlay layer) and with the mouse of its own part, so that nothing hidden
     under it is clicked by mistake */
  bool open(const std::string &connector, bool covering, std::string *err, bool under = false) {
    static const wl_registry_listener kRegistry = {global, gone};
    static const zwlr_layer_surface_v1_listener kLayer = {configure, layerClosed};
    static const wl_pointer_listener kPointer = {enter, leave, motion, button, axis, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};
    auto fail = [&](const char *why) {
      if (err) *err = why;
      return false;
    };
    display = wl_display_connect(nullptr);
    if (!display) return fail("there is no Wayland session");
    registry = wl_display_get_registry(display);
    wl_registry_add_listener(registry, &kRegistry, this);
    wl_display_roundtrip(display);
    wl_display_roundtrip(display);
    if (!compositor || !shell || !viewporter) return fail("the compositor does not offer layers (wlr-layer-shell)");
    const Output *on = nullptr;
    for (const auto &o : outputs)
      if (o->name == connector) on = o.get();
    if (!on || on->w <= 0) return fail("no screen is called like that");
    covers = covering;
    surface = wl_compositor_create_surface(compositor);
    layer = zwlr_layer_shell_v1_get_layer_surface(shell, surface, on->obj, under ? ZWLR_LAYER_SHELL_V1_LAYER_TOP : ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY, "spatialhub-screensaver");
    zwlr_layer_surface_v1_add_listener(layer, &kLayer, this);
    zwlr_layer_surface_v1_set_anchor(layer, ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP | ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM | ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT | ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT);
    zwlr_layer_surface_v1_set_size(layer, 0, 0);
    zwlr_layer_surface_v1_set_exclusive_zone(layer, -1);
    zwlr_layer_surface_v1_set_keyboard_interactivity(layer, 0);
    if (under) {            /* the whole of it takes the mouse, with the usual cursor */
    } else if (covers && seat) {   /* it covers everything: without the cursor over it */
      pointer = wl_seat_get_pointer(seat);
      if (pointer) wl_pointer_add_listener(pointer, &kPointer, nullptr);
    } else {                /* the mouse is of what there is underneath */
      wl_region *none = wl_compositor_create_region(compositor);
      wl_surface_set_input_region(surface, none);
      wl_region_destroy(none);
    }
    wl_surface_commit(surface);
    for (int i = 0; i < 40 && w <= 0; i++) step(50);
    if (w <= 0 || h <= 0) return fail("the compositor did not place the window");
    viewport = wp_viewporter_get_viewport(viewporter, surface);
    wp_viewport_set_destination(viewport, w, h);
    return true;
  }
  void size(const std::string &connector, int &pw, int &ph) const {
    pw = w, ph = h;
    for (const auto &o : outputs)
      if (o->name == connector) pw = o->transform & 1 ? o->h : o->w, ph = o->transform & 1 ? o->w : o->h;
  }
  void step(int wait, GameWatch *game = nullptr) {
    while (wl_display_prepare_read(display) != 0) wl_display_dispatch_pending(display);
    wl_display_flush(display);
    pollfd p[] = {{wl_display_get_fd(display), POLLIN, 0}, {game ? game->fd : -1, POLLIN, 0}};
    if (::poll(p, 2, wait) > 0 && (p[0].revents & POLLIN)) wl_display_read_events(display);
    else wl_display_cancel_read(display);
    if (p[1].revents) game->dispatch();
    if (wl_display_dispatch_pending(display) < 0) closed = true;
  }
  void askFrame() {
    static const wl_callback_listener kFrame = {frameDone};
    due = false;
    wl_callback_add_listener(wl_surface_frame(surface), &kFrame, this);
  }
  ~Window() {
    if (viewport) wp_viewport_destroy(viewport);
    if (layer) zwlr_layer_surface_v1_destroy(layer);
    if (surface) wl_surface_destroy(surface);
    if (display) wl_display_disconnect(display);
  }
};

/* ---- what is drawn on it ---- */
struct Painter {
  VkDev dev;
  VkSurfaceKHR surface = VK_NULL_HANDLE;
  VkSwapchainKHR chain = VK_NULL_HANDLE;
  VkFormat format = VK_FORMAT_B8G8R8A8_UNORM;
  VkExtent2D ext{0, 0};
  std::vector<VkImage> imgs;
  std::vector<VkImageView> views;
  struct Slot {
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkFence fence = VK_NULL_HANDLE;
    VkSemaphore got = VK_NULL_HANDLE;
  };
  std::vector<Slot> slots;
  std::vector<VkSemaphore> drawn;   /* one per image */
  VkCommandPool pool = VK_NULL_HANDLE;
  ScenePass pass;
  VkImg black, video;
  VkBuffer stage = VK_NULL_HANDLE;
  VkDeviceMemory stageMem = VK_NULL_HANDLE;
  bool videoNew = false;
  size_t turn = 0;

  bool open(Window &win, const std::string &connector, int w, int h, std::string *err) {
    if (!dev.init({VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_WAYLAND_SURFACE_EXTENSION_NAME}, err)) return false;
    VkWaylandSurfaceCreateInfoKHR si{VK_STRUCTURE_TYPE_WAYLAND_SURFACE_CREATE_INFO_KHR};
    si.display = win.display, si.surface = win.surface;
    auto fail = [&](const char *what) {
      if (err) *err = what;
      return false;
    };
    if (vkCreateWaylandSurfaceKHR(dev.instance(), &si, nullptr, &surface) != VK_SUCCESS) return fail("the surface");
    if (!dev.createDevice({VK_KHR_SWAPCHAIN_EXTENSION_NAME}, surface, err, -1, pciDeConector(connector))) return false;   /* the card of that monitor */
    VkSurfaceCapabilitiesKHR caps{};
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(dev.phys(), surface, &caps);
    uint32_t n = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(dev.phys(), surface, &n, nullptr);
    std::vector<VkSurfaceFormatKHR> fmts(n);
    vkGetPhysicalDeviceSurfaceFormatsKHR(dev.phys(), surface, &n, fmts.data());
    bool found = false;
    for (const VkSurfaceFormatKHR &f : fmts)
      if (!found && (f.format == VK_FORMAT_B8G8R8A8_UNORM || f.format == VK_FORMAT_R8G8B8A8_UNORM) && f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) format = f.format, found = true;
    if (!found || !(caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR)) return fail("this card does not give transparent windows");
    ext = {(uint32_t)w, (uint32_t)h};
    VkSwapchainCreateInfoKHR ci{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
    ci.surface = surface, ci.minImageCount = caps.minImageCount + 1, ci.imageFormat = format, ci.imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR, ci.imageExtent = ext;
    if (caps.maxImageCount && ci.minImageCount > caps.maxImageCount) ci.minImageCount = caps.maxImageCount;
    ci.imageArrayLayers = 1, ci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, ci.preTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
    ci.compositeAlpha = VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR, ci.presentMode = VK_PRESENT_MODE_FIFO_KHR, ci.clipped = VK_TRUE;
    /* the pace is of the compositor's frame callbacks: if it does not show the window, nothing waits */
    vkGetPhysicalDeviceSurfacePresentModesKHR(dev.phys(), surface, &n, nullptr);
    std::vector<VkPresentModeKHR> modes(n);
    vkGetPhysicalDeviceSurfacePresentModesKHR(dev.phys(), surface, &n, modes.data());
    for (VkPresentModeKHR m : modes)
      if (m == VK_PRESENT_MODE_MAILBOX_KHR) ci.presentMode = m;
    if (vkCreateSwapchainKHR(dev.device(), &ci, nullptr, &chain) != VK_SUCCESS) return fail("the images");
    vkGetSwapchainImagesKHR(dev.device(), chain, &n, nullptr);
    imgs.resize(n), views.resize(n), drawn.resize(n);
    vkGetSwapchainImagesKHR(dev.device(), chain, &n, imgs.data());
    VkSemaphoreCreateInfo se{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    for (uint32_t i = 0; i < n; i++) {
      VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
      vi.image = imgs[i], vi.viewType = VK_IMAGE_VIEW_TYPE_2D, vi.format = format, vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
      vkCreateImageView(dev.device(), &vi, nullptr, &views[i]);
      vkCreateSemaphore(dev.device(), &se, nullptr, &drawn[i]);
    }
    VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pi.queueFamilyIndex = dev.queueFamily(), pi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    if (vkCreateCommandPool(dev.device(), &pi, nullptr, &pool) != VK_SUCCESS) return fail("the orders");
    slots.resize(2);
    for (Slot &s : slots) {
      VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
      ai.commandPool = pool, ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, ai.commandBufferCount = 1;
      VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
      fi.flags = VK_FENCE_CREATE_SIGNALED_BIT;
      if (vkAllocateCommandBuffers(dev.device(), &ai, &s.cmd) != VK_SUCCESS || vkCreateFence(dev.device(), &fi, nullptr, &s.fence) != VK_SUCCESS || vkCreateSemaphore(dev.device(), &se, nullptr, &s.got) != VK_SUCCESS)
        return fail("the orders");
    }
    if (!pass.init(dev, format, VK_FORMAT_UNDEFINED, (int)slots.size(), err)) return false;
    static const uint8_t kBlack[4] = {0, 0, 0, 255};
    return picture(kBlack, 1, 1, black, err);
  }
  static void barrier(VkCommandBuffer cb, VkImage img, VkImageLayout from, VkImageLayout to) {
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT | VK_ACCESS_MEMORY_READ_BIT, b.dstAccessMask = VK_ACCESS_MEMORY_WRITE_BIT | VK_ACCESS_MEMORY_READ_BIT;
    b.oldLayout = from, b.newLayout = to, b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img, b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
  }
  static void copy(VkCommandBuffer cb, VkBuffer from, const VkImg &to, VkImageLayout was) {
    barrier(cb, to.img, was, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkBufferImageCopy r{};
    r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, r.imageExtent = {(uint32_t)to.w, (uint32_t)to.h, 1};
    vkCmdCopyBufferToImage(cb, from, to.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r);
    barrier(cb, to.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL);
  }
  bool picture(const uint8_t *rgba, int w, int h, VkImg &out, std::string *err) {
    VkBuffer b = VK_NULL_HANDLE;
    VkDeviceMemory m = VK_NULL_HANDLE;
    if (!dev.createImage(w, h, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, out, err)) return false;
    if (!dev.createBuffer((VkDeviceSize)w * h * 4, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, b, m, err)) return false;
    void *p = nullptr;
    if (vkMapMemory(dev.device(), m, 0, VK_WHOLE_SIZE, 0, &p) == VK_SUCCESS) std::memcpy(p, rgba, (size_t)w * h * 4), vkUnmapMemory(dev.device(), m);
    VkCommandBuffer cb = dev.beginOneTime(err);
    const bool ok = cb && (copy(cb, b, out, VK_IMAGE_LAYOUT_UNDEFINED), dev.endOneTime(cb, err));
    vkDestroyBuffer(dev.device(), b, nullptr), vkFreeMemory(dev.device(), m, nullptr);
    return ok;
  }
  void setVideo(const std::vector<uint8_t> &px, int w, int h) {
    std::string e;
    if (video.valid() && video.w == w && video.h == h) {
      for (Slot &s : slots) vkWaitForFences(dev.device(), 1, &s.fence, VK_TRUE, UINT64_MAX);   /* its previous copy */
      void *p = nullptr;
      if (vkMapMemory(dev.device(), stageMem, 0, VK_WHOLE_SIZE, 0, &p) == VK_SUCCESS) std::memcpy(p, px.data(), (size_t)w * h * 4), vkUnmapMemory(dev.device(), stageMem), videoNew = true;
      return;
    }
    vkDeviceWaitIdle(dev.device());
    if (video.valid()) dev.destroyImg(video), vkDestroyBuffer(dev.device(), stage, nullptr), vkFreeMemory(dev.device(), stageMem, nullptr);
    video = VkImg{}, stage = VK_NULL_HANDLE, stageMem = VK_NULL_HANDLE;
    if (!picture(px.data(), w, h, video, &e) ||
        !dev.createBuffer((VkDeviceSize)w * h * 4, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, stage, stageMem, &e))
      std::fprintf(stderr, "[screensaver] the video: %s\n", e.c_str());
  }
  bool paint(Window &win, const SceneBlock &b, const std::vector<meshes::Draw> &solids, const std::vector<ScenePass::Card> &cards) {
    Slot &s = slots[turn % slots.size()];
    vkWaitForFences(dev.device(), 1, &s.fence, VK_TRUE, UINT64_MAX);
    uint32_t i = 0;
    const VkResult r = vkAcquireNextImageKHR(dev.device(), chain, 1000000000ull, s.got, VK_NULL_HANDLE, &i);
    if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) return r == VK_TIMEOUT || r == VK_NOT_READY;
    vkResetFences(dev.device(), 1, &s.fence);
    pass.set((int)(turn % slots.size()), b, black.view, video.valid() ? video.view : black.view);
    vkResetCommandBuffer(s.cmd, 0);
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    vkBeginCommandBuffer(s.cmd, &bi);
    if (videoNew) copy(s.cmd, stage, video, VK_IMAGE_LAYOUT_GENERAL), videoNew = false;
    barrier(s.cmd, imgs[i], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    VkRenderingAttachmentInfo at{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    at.imageView = views[i], at.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, at.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, at.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, ext}, ri.layerCount = 1, ri.colorAttachmentCount = 1, ri.pColorAttachments = &at;
    VkRenderingAttachmentInfo z{};
    if (pass.solid()) pass.beforeSolids(s.cmd, at, z), ri.pDepthAttachment = &z;
    vkCmdBeginRendering(s.cmd, &ri);
    const VkViewport vp{0.0f, 0.0f, (float)ext.width, (float)ext.height, 0.0f, 1.0f};
    const VkRect2D sc{{0, 0}, ext};
    vkCmdSetViewport(s.cmd, 0, 1, &vp), vkCmdSetScissor(s.cmd, 0, 1, &sc);
    pass.draw(s.cmd, (int)(turn % slots.size()), &solids, &cards);
    vkCmdEndRendering(s.cmd);
    barrier(s.cmd, imgs[i], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
    vkEndCommandBuffer(s.cmd);
    const VkPipelineStageFlags at1 = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo su{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    su.waitSemaphoreCount = 1, su.pWaitSemaphores = &s.got, su.pWaitDstStageMask = &at1, su.commandBufferCount = 1, su.pCommandBuffers = &s.cmd, su.signalSemaphoreCount = 1, su.pSignalSemaphores = &drawn[i];
    if (vkQueueSubmit(dev.queue(), 1, &su, s.fence) != VK_SUCCESS) return false;
    win.askFrame();   /* before the commit the presentation does */
    VkPresentInfoKHR pr{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    pr.waitSemaphoreCount = 1, pr.pWaitSemaphores = &drawn[i], pr.swapchainCount = 1, pr.pSwapchains = &chain, pr.pImageIndices = &i;
    const VkResult q = vkQueuePresentKHR(dev.queue(), &pr);
    turn++;
    return q == VK_SUCCESS || q == VK_SUBOPTIMAL_KHR;
  }
  ~Painter() {
    if (!dev.ok()) return;
    const VkDevice d = dev.device();
    vkDeviceWaitIdle(d);
    pass.destroy();
    dev.destroyImg(black);
    if (video.valid()) dev.destroyImg(video);
    if (stage) vkDestroyBuffer(d, stage, nullptr), vkFreeMemory(d, stageMem, nullptr);
    for (Slot &s : slots) vkDestroyFence(d, s.fence, nullptr), vkDestroySemaphore(d, s.got, nullptr);
    for (VkSemaphore s : drawn) vkDestroySemaphore(d, s, nullptr);
    if (pool) vkDestroyCommandPool(d, pool, nullptr);
    for (VkImageView v : views) vkDestroyImageView(d, v, nullptr);
    if (chain) vkDestroySwapchainKHR(d, chain, nullptr);
    if (surface) vkDestroySurfaceKHR(dev.instance(), surface, nullptr);
  }
};

int64_t changed(const std::string &path) {
  struct stat s;
  return ::stat(path.c_str(), &s) == 0 ? int64_t(s.st_mtim.tv_sec) * 1000000000 + s.st_mtim.tv_nsec : 0;
}
}  // namespace

/* Full 3D mode has that screen now: what the hub says of itself */
static bool full3dOn(const std::string &output) {
  std::ifstream f(rutaEstadoOdyssey("hub"));
  std::string l;
  bool on = false;
  while (std::getline(f, l)) on = on || l == "sesion = full3d";
  if (!on) return false;
  for (const pantallas::Pantalla &p : pantallas::lista())
    if (p.conector == output) return p.clase == pantallas::Con3D;
  return false;
}

int cmdSaver(int argc, char **argv) {
  std::string output;
  bool trying = false, preview = false;
  double longest = 0.0;
  for (int i = 0; i < argc; i++) {
    const std::string a = argv[i];
    if (a == "--output" && i + 1 < argc) output = argv[++i];
    else if (a == "--try") trying = true;
    else if (a == "--preview") preview = true;
    else if (a == "--seconds" && i + 1 < argc) longest = std::atof(argv[++i]);
  }
  if (output.empty()) {
    std::fprintf(stderr, "spatialhub screensaver --output MONITOR [--try | --preview]\n");
    return 2;
  }
  if (preview) ::prctl(PR_SET_PDEATHSIG, SIGTERM);
  std::signal(SIGTERM, onTerm), std::signal(SIGINT, onTerm);
  std::string err;
  IdleWatch idle;
  if (trying && idle.open(&err, true)) idle.watch({700});
  else if (trying) std::fprintf(stderr, "[screensaver] %s\n", err.c_str());
  const double began = clockNow();
  bool away = false;
  auto back = [&] {   /* with --try: they stopped, and then moved again */
    if (!trying) return false;
    idle.step(0);
    if (idle.idle(700)) away = true;
    else if (away) return true;
    return false;
  };
  screenlock::Watch sessionLock;
  const auto finished = [&] { return g_end || (longest > 0.0 && clockNow() - began > longest) || back(); };
  const auto waitForUnlock = [&] {
    while (sessionLock.blocksPlayback() && !finished()) ::usleep(50000);
    return !finished();
  };
  if (full3dOn(output)) {   /* it is told to come out while this goes on (screensaver-show) */
    const std::string request = rutaEstadoOdyssey("screensaver-show");
    while (waitForUnlock()) {
      std::ofstream(request, std::ios::trunc) << output << "\n";
      for (int i = 0; i < 10 && !sessionLock.blocksPlayback() && !finished(); i++) ::usleep(50000);
      if (sessionLock.blocksPlayback()) ::unlink(request.c_str());
    }
    ::unlink(request.c_str());
    return 0;
  }
  wallpaper::DisplayWatch wallpaperDisplays(output);
  wallpaper::DisplayKeys wallpaperKeys;
  wallpaperDisplays.update(wallpaperKeys);
  /* what is chosen; with --preview it may change, and the window is made again when it starts covering the rest, or stops */
  while (waitForUnlock()) {
    wallpaperDisplays.update(wallpaperKeys);
    const std::string key = wallpaperKeys.exact;
    auto seen = changed(screensavers::keptFile());
    auto wallpaperSeen = changed(wallpaper::keptFile());
    const screensavers::Choice c = screensavers::of(key);
    /* (2.6.27) the wallpaper's video is also what a scene has behind when the wallpaper is what is behind it (saver_media.h) */
    const wallpaper::Choice w = wallpaper::of(wallpaperKeys);
    const screensavers::Media media = screensavers::mediaOf(c, w);
    const std::string &video = media.own;
    if (c.mode == screensavers::kWallpaper && video.empty()) {
      // An ambiguous display can lose its wallpaper. Keep the saver available for the next valid inventory.
      ::usleep(300000);
      if (back() || (longest > 0.0 && clockNow() - began > longest)) return 0;
      continue;
    }
    /* (1.98) with the solids, «Tus ventanas» are their pictures, which get out of the way and come back (dodge.h): the screen is covered, with the
       wallpaper behind (screensavers::behindShown) */
    const int chosenBehind = screensavers::isVideo(c) ? (int)screensavers::kBlack : screensavers::behindOf(c);
    const bool dodging = chosenBehind == screensavers::kWindows && screensavers::isSolid(screensavers::folkOf(c.mode)) && !screensavers::goesAround(c);
    const bool rounding = chosenBehind == screensavers::kWindows && screensavers::isSolid(screensavers::folkOf(c.mode)) && screensavers::goesAround(c);   /* (2.2) they go around your windows */
    const int behind = screensavers::behindShown(c);
    const bool usesWallpaper = c.mode == screensavers::kWallpaper || behind == screensavers::kSystem;
    const bool covers = behind != screensavers::kWindows;
    const std::string id = screensavers::find(c.mode) ? c.mode : screensavers::kX;
    std::vector<uint32_t> words;
    if (!screensavers::drawing(id, words, &err) || (id == screensavers::kX && video.empty())) {
      std::fprintf(stderr, "[screensaver] %s\n", id == screensavers::kX ? "there is no video to play" : err.c_str());
      return 3;
    }
    Window win;
    if (!win.open(output, covers, &err, preview)) {
      std::fprintf(stderr, "[screensaver] %s\n", err.c_str());
      return 1;
    }
    Painter p;
    int pw = 0, ph = 0;
    win.size(output, pw, ph);
    meshes::File solids;
    const bool isToasters = screensavers::isSolid(screensavers::folkOf(id));   /* (2.2) the toasters, or other solids (solids.h) */
    if (isToasters && !meshes::read(screensavers::solids(id), solids)) {
      std::fprintf(stderr, "[screensaver] %s is not downloaded\n", id.c_str());
      return 3;
    }
    if (!p.open(win, output, pw, ph, &err) || !p.pass.setShader(words.data(), words.size(), &err, isToasters ? &solids : nullptr, true) || !p.pass.ensureDepth(pw, ph, &err)) {
      std::fprintf(stderr, "[screensaver] %s\n", err.c_str());
      return 1;
    }
    pipes::Field tubes;
    solids::AnyFlight flight;
    flight.use(id);
    std::vector<meshes::Draw> parts;
    const bool isPipes = screensavers::folkOf(id) == 5;
    SaverWindows desk;
    const bool watching = !covers || dodging || (screensavers::folkOf(id) && !isPipes && !isToasters);
    bool windowsKnown = watching;
    if (watching && !desk.start(output, &err)) windowsKnown = false, std::fprintf(stderr, "[screensaver] without the windows: %s\n", err.c_str());
    penguins::Troupe alone;   /* (2.6.27) without the windows, the folk still go about the bare screen (the skeletons, at its edges) */
    desk.saver(screensavers::find(c.mode) ? id : std::string(), c.many, c.speed, covers);
    wallpaper::Activity activity(wallpaper::saverActivityName(output));
    GameWatch game;
    WallVideo vid;
    bool presented = false, sound = c.sound;
    int volume = c.volume;
    auto syncAudio = [&] {
      vid.audio(presented && !sessionLock.blocksPlayback() && !game.active && !video.empty() && sound, volume);
    };
    std::vector<uint8_t> px;
    /* its own video; or, behind a scene, the wallpaper: its video if it is one (2.6.27: it was the picture Plasma had before that video), or
       the system's picture */
    const std::string shown = !media.video().empty() ? media.video() : behind == screensavers::kSystem ? wallpaper::systemPicture(output, wallpaperKeys) : std::string();
    if (sessionLock.blocksPlayback()) continue;
    if (!shown.empty() && !vid.open(shown, media.video().empty() || media.loop, &err)) std::fprintf(stderr, "[screensaver] %s: %s\n", shown.c_str(), err.c_str());
    const bool two = !video.empty() && media.stereo;
    if (!media.backdrop.empty()) std::printf("[screensaver] the wallpaper's video behind it: %s\n", media.backdrop.c_str());
    /* the windows' pictures, where they are now */
    std::vector<dodge::Card> cards;
    std::vector<ScenePass::Card> drawn;
    std::vector<WindowShot> shots;
    if (dodging) {
      std::vector<SaverWindows::Box> boxes;
      for (int i = 0; i < 40 && boxes.empty(); i++) ::usleep(25000), boxes = desk.boxes();
      std::vector<std::string> ids;
      for (const SaverWindows::Box &x : boxes)
        if (x.id.rfind("panel ", 0) != 0) ids.push_back(x.id);
      shots = takeShots(ids, 1.5);
      std::vector<ScenePass::Picture> pics;
      for (const SaverWindows::Box &x : boxes)
        for (size_t k = 0; k < shots.size(); k++)
          if (shots[k].id == x.id) {
            dodge::Card d;
            d.home = d.at = d.goal = {x.x * pw, x.y * pw, x.w * pw, x.h * pw};
            cards.push_back(d);
            ScenePass::Card s;
            s.picture = (int)pics.size();
            pics.push_back({shots[k].w, shots[k].h, shots[k].rgba.data()});
            drawn.push_back(s);
          }
      if (!p.pass.setCards(pics, (int)p.slots.size(), &err)) std::fprintf(stderr, "[screensaver] %s\n", err.c_str());
      std::printf("[screensaver] %zu of %zu windows, out of the way\n", pics.size(), ids.size());
    }
    std::printf("[screensaver] %s on %s, %s\n", c.mode.c_str(), output.c_str(), covers ? "covering it" : "over its windows");
    std::fflush(stdout);
    SceneBlock b;
    b.res[0] = (float)pw, b.res[1] = (float)ph, b.res[2] = (float)ph / (float)pw;
    b.mode[1] = behind == screensavers::kWindows ? 0.0f : behind == screensavers::kSystem ? 1.0f : behind == screensavers::kBlack ? 3.0f : 1.0f;
    float amount = 0.0f;
    int many = c.many, speed = c.speed;
    double seconds = 0.0, at = clockNow(), lookedAt = at, shownAt = 0.0;
    bool again = false;
    for (;;) {
      if (sessionLock.blocksPlayback()) {
        presented = false;
        syncAudio();
        vid.pause(true);
        activity.set(false);
        // Drop the saver window and decoder. The preview can reopen after unlock.
        break;
      }
      const double now = clockNow(), dt = std::min(0.1, now - at);
      if (longest > 0.0 && now - began > longest) g_end = true;
      const bool leaving = g_end || again;
      if (leaving && amount <= 0.0f) break;
      static double backAt = 0.0;   /* when they began to go back */
      if (!leaving) backAt = 0.0;
      else if (backAt == 0.0) backAt = now;
      const bool backHome = cards.empty() || dodge::home(cards, 2.0) || now - backAt > 0.9;
      if (win.closed) return 0;
      if (back()) g_end = true;
      if (now - lookedAt > 0.3) {
        lookedAt = now;
        // Reopen with the new keys and discard the old texture as soon as the current wallpaper may belong to another screen.
        if (usesWallpaper && wallpaperDisplays.update(wallpaperKeys)) break;
        const auto t = changed(screensavers::keptFile());
        const auto wt = usesWallpaper ? changed(wallpaper::keptFile()) : wallpaperSeen;
        if (t != seen || wt != wallpaperSeen) {
          seen = t;
          wallpaperSeen = wt;
          const screensavers::Choice n = screensavers::of(key);
          sound = n.sound;
          volume = n.volume;
          syncAudio();
          if (usesWallpaper) {   /* its video, or what a scene has behind */
            const auto next = wallpaper::of(wallpaperKeys);
            if (next.on != w.on || next.file != w.file || next.mode != w.mode || next.stereo != w.stereo ||
                (behind == screensavers::kSystem && next.loop != w.loop))
              again = true;
          }
          if (n.mode != c.mode || n.file != c.file || n.behind != c.behind || n.loop != c.loop || n.around != c.around) again = true;
          many = n.many, speed = n.speed;
          desk.saver(screensavers::find(c.mode) ? id : std::string(), many, speed, covers);
        }
      }
      if (!win.due || now - shownAt < 1.0 / 62.0) {
        const bool wasPlayingGame = game.active;
        win.step(win.due ? 4 : 30, &game);
        if (game.active != wasPlayingGame) syncAudio();
        if (!win.due && now - shownAt > 1.0 && leaving) break;   /* nobody is looking at it */
        continue;
      }
      at = shownAt = now;
      seconds = std::fmod(seconds + dt * speed / 100.0, 3600.0);
      int vw = 0, vh = 0;
      if (vid.take(px, vw, vh)) {
        if (!media.backdrop.empty() && media.stereo) screensavers::leftImage(px, vw, vh);   /* one image fills the screen behind the scene */
        p.setVideo(px, vw, vh);
        if (behind == screensavers::kSystem && video.empty()) b.mode[1] = 2.0f;
      }
      if (isToasters) {
        const float fdt = (float)dt * (float)speed / 100.0f;
        flight.step(fdt, (float)many / 100.0f);
        if (rounding) {
          std::vector<solids::Hole> holes;
          for (const SaverWindows::Box &x : desk.boxes()) holes.push_back({x.x * (float)pw, x.y * (float)pw, x.w * (float)pw, x.h * (float)pw, x.depth});
          flight.around(holes, (float)pw, (float)ph, fdt);
        }
        parts = flight.draws(solids);
      }
      if (!cards.empty()) {   /* the windows: out of the way of what comes; back when it ends */
        static const std::vector<dodge::Threat> kNothing;
        const std::vector<dodge::Threat> th = leaving ? kNothing : flight.threats(45.0f, 1.2f, (float)pw, (float)ph);
        dodge::step(cards, th, pw, ph, dt, now, leaving);
        for (size_t k = 0; k < cards.size(); k++) {
          const dodge::Rect &r = cards[k].at;
          drawn[k].rect[0] = (float)(r.x / pw), drawn[k].rect[1] = (float)(r.y / ph), drawn[k].rect[2] = (float)(r.w / pw), drawn[k].rect[3] = (float)(r.h / ph);
          drawn[k].far = 60.0f - 0.4f * (float)k, drawn[k].amount = 1.0f;   /* the one on top, a little nearer */
        }
      }
      if (isPipes) {
        if (!covers) {   /* (2.2) they go around your windows, which stay (screensavers::goesAround) */
          std::vector<pipes::Hole> holes;
          for (const SaverWindows::Box &x : desk.boxes()) holes.push_back({x.x, x.y, x.w, x.h, x.depth});
          tubes.around(holes, (float)ph / (float)std::max(1, pw), !desk.fullScreen());
        }
        tubes.step(dt * speed / 100.0, 7.0, std::max(1, 4 * many / 100), (size_t)std::max(60, 420 * many / 100));
        tubes.picture(px);
        p.setVideo(px, pipes::kW, pipes::kH * pipes::kPlanes);
      }
      const bool ready = video.empty() || p.video.valid();
      // The first mapped buffer must contain the video. A compositor may
      // withhold frame callbacks for a fully transparent initial surface.
      if (!ready) continue;
      amount = leaving ? (backHome ? std::max(0.0f, amount - (float)dt / 0.18f) : amount) : std::min(1.0f, amount + (float)dt / 0.8f);
      b.res[3] = (float)seconds;
      b.how[0] = id == screensavers::kX ? (two ? 2.0f : 1.0f) : (float)many / 100.0f, b.how[1] = amount;
      b.how[2] = desk.fullScreen() ? 0.0f : 1.0f;
      const int folkKind = screensavers::folkOf(id);
      const std::vector<float> folk = windowsKnown ? desk.folk()
                                      : watching && folkKind >= 1 && folkKind <= 4 ? alone.step(penguins::bareScreen(pw, ph), folkKind, many, speed / 100.0, dt)
                                                                                    : std::vector<float>();
      for (size_t k = 0; k < 24 * 4; k++) b.folk[k] = k < folk.size() ? folk[k] : (k % 4 == 2 ? -1.0f : 0.0f);
      const std::vector<SaverWindows::Box> boxes = watching && !covers ? desk.boxes() : std::vector<SaverWindows::Box>();
      const size_t from = boxes.size() > 32 ? boxes.size() - 32 : 0;   /* the ones on top */
      for (size_t k = from; k < boxes.size(); k++) {
        float *q = &b.box[(k - from) * 4];
        q[0] = boxes[k].x, q[1] = boxes[k].y, q[2] = boxes[k].w, q[3] = boxes[k].h;
        b.near[k - from] = boxes[k].depth;
      }
      b.mode[0] = (float)(boxes.size() - from);
      if (!p.paint(win, b, parts, drawn)) {
        std::fprintf(stderr, "[screensaver] the card lost the window\n");
        return 1;
      }
      if (!presented && p.turn != 0) {
        presented = true;
        activity.set(true);
        syncAudio();
      }
      wl_display_flush(win.display);
    }
  }
  return 0;
}

/* ---- by themselves ---- */
struct SaverKeeper::Impl {
  std::thread thread;
  std::atomic<bool> quit{false};
  std::function<std::vector<Screen>()> screens;
  std::function<bool(const std::string &)> busy;
  IdleWatch idle;
  std::map<std::string, pid_t> out;   /* by connector */

  static int wait(const screensavers::Choice &c) {
    const char *t = std::getenv("ODYSSEYVK_SAVER_SECONDS");   /* tests */
    return t ? std::max(1, std::atoi(t)) * 1000 : c.after * 60000;
  }
  static bool alive(pid_t p) { return p > 0 && ::waitpid(p, nullptr, WNOHANG) == 0; }
  void run();
};
void SaverKeeper::Impl::run() {
  screenlock::Watch sessionLock;
  std::map<std::string, double> tried;
  double lookedAt = -10.0, kdeAt = -100.0;
  int kdeFirst = -1;
  std::map<std::string, screensavers::Choice> chosen;
  while (!quit) {
    idle.step(150);
    const double t = clockNow();
    if (t - lookedAt > 1.0) {
      lookedAt = t;
      const auto outputs = screens();
      chosen.clear();
      std::vector<int> ms;
      if (std::any_of(outputs.begin(), outputs.end(), [](const Screen &s) { return !s.own; })) {
        const auto saved = screensavers::savedChoices();
        for (const Screen &s : outputs) {
          if (s.own) continue;
          const auto choice = saved.find(s.key);
          if (choice == saved.end() || !choice->second.on) continue;
          chosen[s.connector] = choice->second;
          ms.push_back(wait(choice->second));
        }
      }
      std::sort(ms.begin(), ms.end());
      ms.erase(std::unique(ms.begin(), ms.end()), ms.end());
      idle.watch(ms);
      /* (2.0) KDE's lock, dimming and screen off after the screen savers on (screensavers.h): when that changes, and every half minute, in case
         they were changed in KDE's settings. It only writes what has to move */
      std::vector<screensavers::Choice> each;
      for (const auto &[connector, c] : chosen) each.push_back(c);
      const int last = screensavers::lastOn(each);   /* after the last one: none is covered */
      if (last != kdeFirst || t - kdeAt > 30.0) {
        kdeFirst = last, kdeAt = t;
        screensavers::syncKdeIdle(last, nullptr);
      }
    }
    const bool locked = sessionLock.blocksPlayback();
    for (const auto &[connector, c] : chosen) {
      const bool wanted = !locked && idle.idle(wait(c)) && !busy(connector);
      pid_t &p = out[connector];
      if (p > 0 && !alive(p)) p = 0;
      if (!wanted) tried[connector] = 0.0;
      if (wanted && p <= 0 && tried[connector] == 0.0) {   /* once each time: one that cannot come out is not started over and over */
        tried[connector] = t;
        const std::string self = "/proc/self/exe";
        std::vector<std::string> a = {"spatialhub", "screensaver", "--output", connector};
        std::vector<char *> v;
        for (std::string &s : a) v.push_back(s.data());
        v.push_back(nullptr);
        if (posix_spawn(&p, self.c_str(), nullptr, nullptr, v.data(), environ) != 0) p = 0;
        std::printf("[screensaver] out on %s\n", connector.c_str());
        std::fflush(stdout);
      } else if (!wanted && p > 0) {
        ::kill(p, SIGTERM);
        std::printf("[screensaver] in, on %s\n", connector.c_str());
        std::fflush(stdout);
        for (int i = 0; i < 40 && alive(p); i++) ::usleep(50000);
        if (alive(p)) ::kill(p, SIGKILL), ::waitpid(p, nullptr, 0);
        p = 0;
      }
    }
    for (auto &[connector, p] : out)   /* its screen went away, or it was turned off */
      if (p > 0 && !chosen.count(connector)) {
        ::kill(p, SIGTERM);
        ::waitpid(p, nullptr, 0);
        p = 0;
      }
  }
  for (auto &[connector, p] : out)
    if (alive(p)) ::kill(p, SIGTERM), ::waitpid(p, nullptr, 0);
}
SaverKeeper::SaverKeeper() : d(new Impl) {}
SaverKeeper::~SaverKeeper() { stop(); }
bool SaverKeeper::start(std::function<std::vector<Screen>()> screens, std::function<bool(const std::string &)> busy, std::string *err) {
  wallpaper::refreshInstalledPackage();
  if (!d->idle.open(err)) return false;
  wallpaper::forgetXScreenSaver();   /* (2.2) what 2.0 and 2.1 left of XScreenSaver's recordings, once the service starts */
  d->screens = std::move(screens), d->busy = std::move(busy);
  d->thread = std::thread([this] { d->run(); });
  return true;
}
void SaverKeeper::stop() {
  d->quit = true;
  if (d->thread.joinable()) d->thread.join();
}
