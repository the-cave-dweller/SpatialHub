/* neural_hook.h — the layer's side of the optional neural rendering plugin (capa/neural_plugin.h). Included by
   spatialhub_layer.cpp inside its namespace, after Dispositivo.

   Rodolfo: «No veo por qué no podrías tener un modo before DLSS … si obtienes la profundidad DLSS directamente del juego».
   The layer already records its depth copy into the game's command buffer right before DLSS's kernels. The same point
   takes the plugin's work: at the first kernel of an evaluate that reads the colour input the plugin records into that
   command buffer and writes the colour input back in place, so DLSS upscales what the plugin left; after the kernel
   that writes DLSS's output, the same on the output.

   (2.7.5) The launcher arms every game with it (launch_decision.h, ownNeural) and its model stays off until the game's settings
   say `enabled = 1`: the hooks below then only note binds and launches. MEASURED in Raji, with nothing above the spread between
   runs (the numbers are in launch_decision.h).

   Off unless the game's environment carries SPATIALHUB_NEURAL=1 AND the plugin is installed (its folder, with its
   manifest: see neural_plugin.h) and speaks this interface's version: without both, none of this file's hooks is handed to the game and CmdCuLaunchKernelNVX pays one
   null check. Never in a game with an anticheat (the layer is inert there) and never with Neural Forge in the same game.

   Three things happen here:
     1. THE GAME'S COMPUTE STATE. What the plugin records binds a compute pipeline and descriptor sets, and neither DXVK
        nor vkd3d-proton bind theirs again after a kernel launch (a launch touches no bound state, so they have no
        reason to). Each command buffer's binds on the compute bind point are kept, in the order the game made them
        (descriptor sets, descriptor-buffer offsets, embedded samplers, push descriptors, and the pipeline), and
        replayed in that same order after the plugin: a later bind disturbs an earlier one exactly as it did the first
        time. What cannot be replayed (a push descriptor with a pNext chain, a push through a template made for the
        compute bind point, shader objects, more sets than fit) marks that command buffer and the plugin is not called
        in it. Graphics state is never
        touched, and the plugin may not push constants (they are shared with the graphics stages).
     2. WHICH IMAGES. The kernels' parameters name the image views DLSS registered (vkGetImageViewHandleNVX): read as
        a texture or bound as a surface. Every launch of a command buffer is noted with the images it names. When the
        command buffer ends, its launches say what the evaluate works on: the COLOUR INPUT is a colour image read as a
        texture that DLSS never registered as a surface (the game's own: DLSS's internal images are surfaces) AND that
        comes with a depth of its own size, also read as a texture (which tells Super Resolution, as DLAA too, from
        Frame Generation, whose colour is the output's size); the OUTPUT is the colour surface at least as large that
        the evaluate writes before it reads it (its own history is read first and written at the end), and the plugin
        goes after the evaluate's last launch. A command buffer that says the same as an earlier one is an identification; up to four are kept, as
        an evaluate comes in variants (MEASURED in Raji: 17 launches, or 22 with five that measure the exposure in
        front), told apart by what their first launch names, and Frame Generation has its own. From then on the first
        launch naming a colour input of an identified shape is where the plugin goes before the upscaler, and, where
        the variant is known, its last launch, after it. Nothing is held on the command
        buffers that identify, and a held one that ends differently from its variant takes that identification back. These
        are inferences (SHN_FRAME_INFERRED): the game's own words (NGX's parameters: jitter, motion vector units,
        reset) are not visible from here.
     3. THE CALL. Outside a render pass, in a primary command buffer of a queue family that can compute, with the
        frame's depth as the layer chooses it for the viewer. One image is not edited twice within a millisecond (Frame
        Generation reads Super Resolution's input again right after it; presents cannot tell them apart, as a game may
        record the next frame before the previous one is presented; MEASURED in Raji's menu, at about 350 frames a second,
        4 ms left every other frame unedited).

   Log lines: «[neural-plugin] …», in the layer's log. A summary every ten seconds with what was held and refused. */

#include "neural_motion.h"   /* (3.1.2) which image is the motion vectors */

struct NeuralBind {
  enum Kind : uint8_t { Sets, Offsets, Embedded, Push } kind = Sets;
  uint32_t mask = 0;              /* the set numbers of this bind nothing later has replaced */
  VkPipelineLayout layout = VK_NULL_HANDLE;
  uint32_t first = 0, count = 0, dynCount = 0;
  VkDescriptorSet sets[8]{};
  uint32_t dyn[32]{};
  uint32_t bufferIndex[8]{};
  VkDeviceSize offset[8]{};
  /* a push descriptor's writes, with their arrays copied (indices into the three lists) */
  std::vector<VkWriteDescriptorSet> writes;
  std::vector<VkDescriptorImageInfo> images;
  std::vector<VkDescriptorBufferInfo> buffers;
  std::vector<VkBufferView> views;
};

/* an image a launch names, and how */
struct NeuralNamed {
  VkImage img = VK_NULL_HANDLE;
  Imagen im{};
  bool texture = false, surface = false;       /* by this launch's handles */
  bool everSurface = false, everTexture = false;   /* by any handle DLSS asked for */
};
struct NeuralSeen {
  NeuralNamed n;
  int first = 0, last = 0, firstSurface = -1, lastSurface = -1;
};
struct NeuralIdent {
  int agreed = 0;                 /* runs that said this */
  long seenAt = 0;                /* the last of them */
  VkFormat colorFormat = VK_FORMAT_UNDEFINED, outFormat = VK_FORMAT_UNDEFINED;
  VkExtent2D colorExtent{}, outExtent{};
  int outAt = -1, launches = 0;   /* the run's launch the output is last named in, and how many it had */
  /* what the launch that first reads the colour input names besides it (formats, sizes, texture or surface): an evaluate
     has variants (MEASURED in Raji: 17 launches, or 22 when five that measure the exposure come first), and this tells
     them apart at their first launch, when the plugin has to know after which one the output is written */
  uint64_t firstNames = 0;
  /* colour images of the input's size the evaluate reads besides it (never as surfaces): guides. Super Resolution reads at
     most a mask or two; Ray Reconstruction reads albedos, normals and more, and its colour input is the noisy frame.
     NOT MEASURED in a game with Ray Reconstruction: the count is the rule, three or more (SHN_FRAME_GUIDED) */
  int guides = 0;
  NeuralNamed motion, exposure, depth;   /* as the last such run named them */
  bool sameColor(const NeuralIdent &o) const {
    return colorFormat == o.colorFormat && colorExtent.width == o.colorExtent.width && colorExtent.height == o.colorExtent.height;
  }
  bool same(const NeuralIdent &o) const {
    return sameColor(o) && outFormat == o.outFormat && outExtent.width == o.outExtent.width && outExtent.height == o.outExtent.height &&
           outAt == o.outAt && launches == o.launches && firstNames == o.firstNames;
  }
};

struct NeuralCb {
  Dispositivo *d = nullptr;
  uint32_t family = UINT32_MAX;
  bool secondary = false, inPass = false, buffersBound = false;
  /* the game's compute state in this recording */
  VkPipeline pipeline = VK_NULL_HANDLE;
  std::vector<NeuralBind> binds;
  const char *broken = nullptr;   /* why it cannot be put back */
  /* the launches of this recording */
  int launches = 0;
  std::vector<NeuralSeen> seen;   /* what they named, with the first and last launch of each */
  bool matches = false, afterDone = false;
  bool exact = false;             /* with `matches`: held as a variant known by its first launch, not only by the colour's shape */
  int runStart = -1;              /* with `matches`: the launch the plugin went in front of */
  NeuralIdent held;               /* and the identification it was held with */
  uint64_t firstNames = 0;        /* what the first launch that reads a candidate colour names (see NeuralIdent) */
  VkImage firstColor = VK_NULL_HANDLE;
};

struct NeuralLaunch {
  bool wanted = false;
  std::vector<NeuralNamed> named;
  VkImage depth = VK_NULL_HANDLE;   /* the layer's choice for the viewer */
  Imagen depthIm{};
  long presents = 0;
  bool readable = false;            /* the parameters could be read */
};

struct NeuralDevice {
  Dispositivo *d = nullptr;
  const ShnPlugin *api = nullptr;
  void *self = nullptr;             /* nullptr: the plugin stays out of this device */
  ShnHost host{};
  std::mutex mx;                    /* one call into the plugin at a time, and what follows */
  /* the next layer's, for what only this file hooks */
  PFN_vkCmdBindPipeline bindPipeline = nullptr;
  PFN_vkCmdBindDescriptorSets bindSets = nullptr;
  PFN_vkCmdPushDescriptorSetKHR pushSet = nullptr;
  PFN_vkCmdPushDescriptorSetWithTemplateKHR pushTemplate = nullptr;
  PFN_vkCmdBindDescriptorBuffersEXT bindBuffers = nullptr;
  PFN_vkCmdSetDescriptorBufferOffsetsEXT setOffsets = nullptr;
  PFN_vkCmdBindDescriptorBufferEmbeddedSamplersEXT bindEmbedded = nullptr;
#ifdef VK_KHR_maintenance6
  PFN_vkCmdBindDescriptorSets2KHR bindSets2 = nullptr;
  PFN_vkCmdPushDescriptorSet2KHR pushSet2 = nullptr;
  PFN_vkCmdPushDescriptorSetWithTemplate2KHR pushTemplate2 = nullptr;
  PFN_vkCmdSetDescriptorBufferOffsets2EXT setOffsets2 = nullptr;
  PFN_vkCmdBindDescriptorBufferEmbeddedSamplers2EXT bindEmbedded2 = nullptr;
#endif
  PFN_vkCmdBindShadersEXT bindShaders = nullptr;
  PFN_vkCmdExecuteCommands execute = nullptr;
  PFN_vkFreeCommandBuffers freeCbs = nullptr;
  PFN_vkCmdEndRenderPass2 endPass2 = nullptr, endPass2KHR = nullptr;
  PFN_vkCreateDescriptorUpdateTemplate createTemplate = nullptr;
  PFN_vkDestroyDescriptorUpdateTemplate destroyTemplate = nullptr;
  std::unordered_map<VkCommandPool, uint32_t> poolFamily;
  std::vector<VkQueueFamilyProperties> families;
  /* DLSS's handles: 1 = read as a texture, 2 = bound as a surface (with g_mx). `handleBits` says quickly that a word of a
     launch's parameters is none of them: most are not */
  std::unordered_map<uint64_t, uint8_t> handleKind;
  uint64_t handleBits[64] = {};
  std::unordered_map<VkImage, uint8_t> imageKinds;
  /* the game's settings file */
  std::string configPath, appId, exe, deviceName, stateDir;
  std::vector<std::string> extensionNames;
  std::vector<const char *> extensionPointers;
  long long configStamp = -2;       /* its mtime in ns; -1 = there is none */
  long long monitorStamp = -2;      /* the monitor preferences in the separate offload file */
  bool splitOffload = false;
  double configLooked = -10.0;
  /* (2.7.0) the lines the game's settings give, and the ones the panel's preview line puts over them while it is in sight */
  std::string configLines, lineLines, defaultModel;
  double lineLooked = -10.0;
  /* (2.7.2) Neural Forge is in the game too: the plugin is called only while the switch file says so (neuralSwitchSaysOurs) */
  bool guarded = false, switchOurs = false;
  long yielded = 0;
  bool enabled = false;   /* (2.7.5) off until the settings say `enabled = 1`: the launcher arms every game with it (launch_decision.h) */
  uint32_t stages = SHN_STAGE_BEFORE_UPSCALER;
  /* with mx */
  std::vector<NeuralIdent> idents;   /* at most four, in the order they were first seen */
  std::unordered_map<VkImage, double> heldAt[2];   /* per stage: when each image was last edited */
  uint64_t evaluates = 0;
  long runs = 0, heldBefore = 0, heldAfter = 0, nothing = 0, refusedPass = 0, refusedSecondary = 0, refusedState = 0,
       refusedQueue = 0, unread = 0, toldRuns = 0, toldIdents = 0;
  double recordSum = 0.0, recordMax = 0.0, lastSummary = 0.0;
  long recordN = 0;
};

std::mutex g_neuralMx;   /* the command buffers' list; never held while calling anything */
/* the push-descriptor templates made for the compute bind point: a push through one of them cannot be replayed (its data
   is the template's own layout). The others, graphics', are none of this file's business */
std::shared_mutex g_neuralTemplatesMx;
std::unordered_set<VkDescriptorUpdateTemplate> g_neuralComputeTemplates;
std::unordered_map<VkCommandBuffer, NeuralCb> g_neuralCbs;
std::atomic<uint64_t> g_neuralGen{1};

/* ---------- the library ---------- */
struct NeuralLibrary {
  const ShnPlugin *api = nullptr;
  std::string path;
};
std::string neuralHome(const char *xdg, const char *under) {
  const char *x = std::getenv(xdg);
  if (x && x[0] == '/') return x;
  const char *h = std::getenv("HOME");
  return std::string(h ? h : "") + under;
}
std::string neuralTrim(const std::string &s) {
  size_t a = 0, b = s.size();
  while (a < b && std::isspace((unsigned char)s[a])) a++;
  while (b > a && std::isspace((unsigned char)s[b - 1])) b--;
  return s.substr(a, b - a);
}
bool neuralReadFile(const std::string &path, std::string *out, size_t most = neuraloffload::kConfigLimit) {
  return neuralown::readFile(path, out, most);
}
const std::string &neuralScreen() {
  static const std::string screen = [] {
    const char *e = std::getenv("SPATIALHUB_SCREEN");
    return std::string(e ? e : "");
  }();
  return screen;
}
/* Settings are applied in order: defaults, monitor, game, game on this monitor. */
std::vector<std::pair<std::string, std::string>> neuralLines(const std::string &text, const std::string &section) {
  const std::string &screen = neuralScreen();
  std::vector<std::pair<std::string, std::string>> common, commonHere, own, ownHere;
  std::string in = "default";
  size_t at = 0;
  while (at < text.size()) {
    size_t end = text.find('\n', at);
    if (end == std::string::npos) end = text.size();
    const std::string line = neuralTrim(text.substr(at, end - at));
    at = end + 1;
    if (line.empty() || line[0] == '#') continue;
    if (line[0] == '[' && line.back() == ']') {
      in = neuralTrim(line.substr(1, line.size() - 2));
      continue;
    }
    const size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    const std::pair<std::string, std::string> kv{neuralTrim(line.substr(0, eq)), neuralTrim(line.substr(eq + 1))};
    if (in == "default") common.push_back(kv);
    else if (!screen.empty() && in == "default@" + screen) commonHere.push_back(kv);
    else if (!section.empty() && in == section) own.push_back(kv);
    else if (!section.empty() && !screen.empty() && in == section + "@" + screen) ownHere.push_back(kv);
  }
  common.insert(common.end(), commonHere.begin(), commonHere.end());
  common.insert(common.end(), own.begin(), own.end());
  common.insert(common.end(), ownHere.begin(), ownHere.end());
  return common;
}
/* the plugin's module: SPATIALHUB_NEURAL_PLUGIN names it outright; else the first plugin folder whose manifest says it is
   ours and of this interface's version (neural_plugin.h) */
const NeuralLibrary &neuralLibrary() {
  static const NeuralLibrary lib = [] {
    NeuralLibrary l;
    std::vector<std::string> modules;
    if (const char *e = std::getenv("SPATIALHUB_NEURAL_PLUGIN"); e && e[0]) modules.push_back(e);
    std::vector<std::string> roots = {neuralHome("XDG_DATA_HOME", "/.local/share") + "/spatialhub/plugins/" SHN_PLUGIN_ID};
    /* Steam's container shows the system's /usr under /run/host */
    for (const char *p : {"/usr/lib", "/usr/local/lib", "/run/host/usr/lib", "/run/host/usr/local/lib"})
      roots.push_back(std::string(p) + "/spatialhub/plugins/" SHN_PLUGIN_ID);
    for (const std::string &root : roots) {
      std::string text;
      if (!neuralReadFile(root + "/" SHN_MANIFEST_NAME, &text)) continue;
      std::string id, abi, module = SHN_DEFAULT_MODULE;
      for (const auto &[k, v] : neuralLines(text, "")) {
        if (k == "id") id = v;
        else if (k == "abi") abi = v;
        else if (k == "layer") module = v;
      }
      if (id != SHN_PLUGIN_ID || abi != std::to_string(SHN_ABI_VERSION) || module.empty() || module.find('/') != std::string::npos) {
        anota("[neural-plugin] %s/" SHN_MANIFEST_NAME " is not a «" SHN_PLUGIN_ID "» plugin of interface %u (id «%s», abi «%s», layer «%s»): left out", root.c_str(),
              SHN_ABI_VERSION, id.c_str(), abi.c_str(), module.c_str());
        continue;
      }
      modules.push_back(root + "/" + module);
    }
    for (const std::string &p : modules) {
      if (::access(p.c_str(), R_OK) != 0) continue;
      void *h = ::dlopen(p.c_str(), RTLD_NOW | RTLD_LOCAL);
      if (!h) {
        anota("[neural-plugin] %s does not load: %s", p.c_str(), ::dlerror());
        continue;
      }
      ShnEntry entry = (ShnEntry)::dlsym(h, SHN_ENTRY_SYMBOL);
      const ShnPlugin *api = entry ? entry(SHN_ABI_VERSION) : nullptr;
      if (!api || api->abi_version != SHN_ABI_VERSION || api->struct_size < sizeof(ShnPlugin) || !api->create || !api->destroy ||
          !api->record) {
        anota("[neural-plugin] %s is not a plugin for this interface (version %u): left out", p.c_str(), SHN_ABI_VERSION);
        ::dlclose(h);
        continue;
      }
      l.api = api, l.path = p;
      anota("[neural-plugin] %s %s loaded from %s (interface %u)", api->name ? api->name : "plugin", api->version ? api->version : "?",
            p.c_str(), SHN_ABI_VERSION);
      return l;
    }
    anota("[neural-plugin] SPATIALHUB_NEURAL=1 but no «" SHN_PLUGIN_ID "» plugin is installed (%s): the game runs as without it", roots[0].c_str());
    return l;
  }();
  return lib;
}
/* (2.7.2) BOTH RENDERERS IN ONE GAME, ONE ACTING. Rodolfo: «sería genial si se pudiera cambiar entre los 2 activamente».
   MEASURED on 6 Dec 2026 in Raji, with a layer of the plugin's tests below both that writes down what reaches the driver:
   with Neural Forge's model switched off in its channel (`shmctl set enabled 0`), nothing of Neural Forge's is left in
   DLSS's command buffer from the next frames on (390 of 390 evaluates in five seconds, against its copies, dispatches and
   224 network launches in every one while on), and its status says «not holding». And the loader puts this layer nearer
   the game than Neural Forge's (its manifest's name sorts first), so what Neural Forge records never comes through our
   hooks, and what the plugin records goes down through Neural Forge's as if the game had recorded it.
   So both may be loaded when exactly one acts. SPATIALHUB_NEURAL_SWITCH=1 next to NEURAL_FORGE_ENABLE=1 says so (the
   launcher sets it, launch_decision.h); then the plugin is called ONLY while the switch file names this process as the one
   where ours acts. Neural Forge's channel is its own format and is not read from here: whoever switches (the panel,
   src/neural_switch.h) first has Neural Forge's own command line say its model is off and it is not holding, and only
   then writes the file; to go back it takes the file away, waits for the plugin's status to say it holds nothing, and
   only then switches Neural Forge's model on. A switcher that dies in between leaves both off, never both on. A file of
   another process (an earlier run of the game) counts for nothing: ours starts every game standing aside. */
bool neuralForgeToo() {
  const char *nf = std::getenv("NEURAL_FORGE_ENABLE"), *nfOff = std::getenv("NEURAL_FORGE_DISABLE");
  return nf && nf[0] == '1' && !(nfOff && nfOff[0] == '1');
}
bool neuralSwitching() {
  const char *e = std::getenv("SPATIALHUB_NEURAL_SWITCH");
  return e && e[0] == '1';
}
/* decided once per process: the hooks are handed out, or not, when the game asks for its functions */
bool neuralWanted() {
  static const bool w = [] {
    const char *e = std::getenv("SPATIALHUB_NEURAL");
    if (!(e && e[0] == '1') || inerte() || bridgeOnly()) return false;   /* (4.0) nor in a layer that is in for the frames alone */
    if (neuralForgeToo() && !neuralSwitching()) {
      anota("[neural-plugin] Neural Forge is on in this game (NEURAL_FORGE_ENABLE=1): SpatialHub's own renderer stays out, never both");
      return false;
    }
    if (neuralForgeToo())
      anota("[neural-plugin] Neural Forge is in this game too, for switching between the two while it runs (SPATIALHUB_NEURAL_SWITCH=1): ours acts only "
            "while the switch file names this process, and stands aside otherwise");
    return neuralLibrary().api != nullptr;
  }();
  return w;
}

void neuralLog(void *, const char *line) { anota("[neural-plugin] %s", line ? line : ""); }
PFN_vkVoidFunction neuralDeviceProc(void *context, const char *name) {
  Dispositivo *d = (Dispositivo *)context;
  return d && d->dev != VK_NULL_HANDLE && name ? d->gdpa(d->dev, name) : nullptr;
}
PFN_vkVoidFunction neuralInstanceProc(void *context, const char *name) {
  Dispositivo *d = (Dispositivo *)context;
  return d && d->inst && name ? d->inst->gipa(d->inst->inst, name) : nullptr;
}

/* ---------- the settings file ---------- */
/* (2.7.0) the panel's preview line (src/neural_plugin_ctl.h, linePath). Rodolfo: «el modo de pantalla dividida con los
   gatillos sirve bien para los efectos del programa, pero para … nuestro modelo no funciona». While the panel over the game
   shows its line it writes where it is, when it moves and once a second, in this layer's own folder under /tmp (Steam's
   container shares it; the desktop's runtime folder it does not). The plugin then gets a compare at that place with the
   edit on the RIGHT, over the game's own settings: the picture without the model left of the line, where the viewer shows
   it without effects. A file not written again for 2.5 s (the panel closed, or died) no longer counts. The lines to add,
   or none */
std::string neuralLine(const NeuralDevice *n) {
  const std::string path = n->stateDir + "/neural-line";
  struct stat st {};
  if (::stat(path.c_str(), &st) != 0) return {};
  struct timespec now {};
  clock_gettime(CLOCK_REALTIME, &now);
  const double age = (double)(now.tv_sec - st.st_mtim.tv_sec) + (double)(now.tv_nsec - st.st_mtim.tv_nsec) * 1e-9;
  if (age > 2.5 || age < -2.5) return {};
  std::string text;
  if (!neuralReadFile(path, &text, 64)) return {};
  char *end = nullptr;
  const float split = std::strtof(text.c_str(), &end);
  if (end == text.c_str() || !(split >= 0.0f && split <= 1.0f)) return {};
  char lines[96];
  std::snprintf(lines, sizeof lines, "compare = split\ncompare_split = %.4f\ncompare_side = right\n", (double)split);
  return lines;
}
/* (2.7.2) with Neural Forge in the game too: does the switch file say ours acts in THIS process? `pid = N` and
   `active = ours`, written whole and renamed into place by whoever switches (src/neural_switch.h) */
bool neuralSwitchSaysOurs(const NeuralDevice *n) {
  std::string text;
  if (!neuralReadFile(n->stateDir + "/neural-switch", &text, 256)) return false;
  long pid = -1;
  bool ours = false;
  for (const auto &[k, v] : neuralLines(text, "")) {
    if (k == "pid") pid = std::atol(v.c_str());
    else if (k == "active") ours = v == "ours";
  }
  return ours && pid == (long)::getpid();
}
/* with n->mx. The file is looked at once a second (its time says whether to read it), and the panel's line ten times a
   second, as it is dragged. The plugin is told again when either changes: the game's lines first, the line's after them */
void neuralSettings(NeuralDevice *n, double t) {
  bool tell = false;
  if (t - n->lineLooked >= 0.1) {
    n->lineLooked = t;
    if (n->guarded) {
      const bool ours = neuralSwitchSaysOurs(n);
      if (ours != n->switchOurs) {
        anota("[neural-plugin] switch: %s", ours ? "ours acts now" : "ours stands aside (Neural Forge's turn, or nobody's)");
        n->configLooked = -10.0;   /* whoever switched has just written the settings too: read now, not in a second */
      }
      n->switchOurs = ours;
    }
    std::string line = neuralLine(n);
    if (line != n->lineLines) {
      if (line.empty() != n->lineLines.empty()) anota("[neural-plugin] the panel's preview line %s", line.empty() ? "is gone: the game's own compare again" : "divides the model too");
      n->lineLines = std::move(line), tell = n->configStamp != -2;
    }
  }
  if (t - n->configLooked >= 1.0) {
    n->configLooked = t;
    const auto modified = [](const std::string &path) -> long long {
      struct stat st {};
      return ::stat(path.c_str(), &st) == 0 ? st.st_mtim.tv_sec * 1000000000LL + st.st_mtim.tv_nsec : -1;
    };
    const std::string &screen = neuralScreen();
    const long long stamp = modified(n->configPath);
    const long long monitorStamp = screen.empty() ? -1 : modified(offload::path());
    const std::string defaultModel = neuralmodel::automaticName();
    if (stamp != n->configStamp || monitorStamp != n->monitorStamp || defaultModel != n->defaultModel) {
      n->defaultModel = defaultModel;
      n->configStamp = stamp;
      n->monitorStamp = monitorStamp;
      std::string text, mine;
      if (stamp >= 0) neuralReadFile(n->configPath, &text);
      const std::string stored = monitorStamp < 0 ? std::string() : offload::of(screen, "").neural;
      const auto choice = neuraloffload::resolve(text, n->appId, screen, stored, n->splitOffload);
      /* what holds for this game: the default lines and then its own, which the plugin gets as they are. (2.7.5) Off unless a
         line turns it on: every game is opened with the plugin armed (launch_decision.h, ownNeural), and a game nobody chose it
         for, or a home without the file, must not run the model. The plugin is told so first, as it reads its lines in order */
      bool enabled = false, automatic = false;
      mine = "enabled = 0\nmodel = " + defaultModel + "\n";
      uint32_t stages = SHN_STAGE_BEFORE_UPSCALER;
      const char *wide = std::getenv("SPATIALHUB_WIDE_FOVEA");
      for (const auto &[k, v] : neuralfovea::screenDefaults(wide ? int(neuralfovea::parseFollow(wide)) : -1)) mine += k + " = " + v + "\n";
      for (const auto &[k, v] : neuralLines(text, n->appId)) {
        if (k == "offload") continue;   /* its scope matters; send the resolved choice once below */
        /* (3.0.32) the look 2.7.11 could put on the compare's other side is not passed on: both sides wear the game's (src/neural_compare.h) */
        if (k == "compare_look" || k.rfind("vs.", 0) == 0) continue;
        mine += k + " = " + (k == "model" ? neuralmodel::effectiveName(v) : v) + "\n";
        if (k == "enabled") enabled = !(v == "0" || v == "no" || v == "off");
        else if (k == "placement") {
          /* `auto`: both stages are offered and the plugin does its work at one of them (before the upscaler where it can) */
          automatic = v == "auto";
          stages = v == "after" ? SHN_STAGE_AFTER_UPSCALER : v == "both" || automatic ? (SHN_STAGE_BEFORE_UPSCALER | SHN_STAGE_AFTER_UPSCALER) : SHN_STAGE_BEFORE_UPSCALER;
        }
      }
      mine += std::string("offload = ") + neuraloffload::word(choice.mode) + "\n";
      if (enabled != n->enabled || stages != n->stages || stamp == -1)
        anota("[neural-plugin] settings (%s): %s, %s the upscaler", stamp >= 0 ? n->configPath.c_str() : "no file, the defaults", enabled ? "on" : "off",
              automatic ? "before (after it where that cannot be:" : stages == 3 ? "before and after" : stages == SHN_STAGE_AFTER_UPSCALER ? "after" : "before");
      n->enabled = enabled, n->stages = stages;
      n->configLines = std::move(mine), tell = true;
    }
  }
  if (tell && n->self && n->api->configure) n->api->configure(n->self, (n->configLines + n->lineLines).c_str());
}

/* ---------- the device ---------- */
/* before the game's device is created: what the plugin wants turned on in it. `keep` holds the names while it is created */
void neuralRequest(Instancia *inst, VkPhysicalDevice fisico, const std::vector<VkExtensionProperties> &has, std::vector<const char *> &exts,
                   VkDeviceCreateInfo &c, bool *featuresAdded) {
  *featuresAdded = false;
  const ShnPlugin *api = neuralLibrary().api;
  if (!api || !api->query_device) return;
  ShnHost host{sizeof(ShnHost), SHN_ABI_VERSION, nullptr, neuralLog, neuralDeviceProc, neuralInstanceProc};
  Dispositivo before;   /* no device yet: only the instance's functions answer */
  before.inst = inst;
  host.context = &before;
  ShnDeviceRequest req{sizeof(ShnDeviceRequest), 0, nullptr, nullptr};
  api->query_device(&host, fisico, &req);
  for (uint32_t i = 0; i < req.extension_count; i++) {
    const char *want = req.extensions[i];
    bool there = false, asked = false;
    for (const VkExtensionProperties &e : has) there = there || !std::strcmp(e.extensionName, want);
    for (const char *e : exts) asked = asked || !std::strcmp(e, want);
    if (there && !asked) exts.push_back(want);
    else if (!there) anota("[neural-plugin] the card lacks %s, which the plugin asks for", want);
  }
  if (req.features && neuralForgeToo()) {
    /* (2.7.2) with Neural Forge in the game too, the device is set up for the network by Neural Forge's layer, below this
       one: it turns on the same kernel launches and matrix features for its own network. MEASURED in Raji: with the plugin's
       structs linked in front of the game's chain, Neural Forge's layer refused to run its network on that device («the
       device create info chains a structure the network sets (sType 49) after one this build does not know»), and switching
       to it showed the picture untouched. So the plugin's feature structs stay out here; its extensions' names still go in */
    anota("[neural-plugin] Neural Forge is in the game too and turns the network's features on in the device itself: the plugin's feature structs are left out");
  } else if (req.features) {
    /* (2.7.2) struct by struct: one the game already passes stays the game's, and the others still go in. (2.7.0 left the
       whole chain out over one clash: MEASURED in Raji, where DXVK passes one of the four the network's plugin asks for and
       the kernel-launch feature went missing with it.) The plugin's structs are linked in front of the game's chain: its
       own links are rewritten, so it makes its chain again at every request */
    int added = 0, left = 0;
    for (VkBaseOutStructure *p = (VkBaseOutStructure *)req.features, *next = nullptr; p; p = next) {
      next = p->pNext;
      bool clash = false;
      for (const VkBaseInStructure *q = (const VkBaseInStructure *)c.pNext; q; q = q->pNext) clash = clash || p->sType == q->sType;
      if (clash) {
        left++;
        continue;
      }
      p->pNext = (VkBaseOutStructure *)c.pNext;
      c.pNext = p;
      added++;
    }
    if (left) anota("[neural-plugin] the game already passes %d of the %d feature structs the plugin asks for: those stay the game's", left, added + left);
    *featuresAdded = left == 0;
  }
}

void neuralCreate(Dispositivo *d, const VkDeviceCreateInfo &made, bool featuresAdded, const char *deviceName, uint32_t vendor, uint32_t deviceId, bool splitOffload) {
  NeuralDevice *n = new NeuralDevice;
  n->d = d;
  n->api = neuralLibrary().api;
#define NCARGA(campo, nombre) n->campo = (decltype(n->campo))d->gdpa(d->dev, nombre)
#define NCARGA2(campo, uno, otro) \
  do { \
    NCARGA(campo, uno); \
    if (!n->campo) NCARGA(campo, otro); \
  } while (0)
  NCARGA(bindPipeline, "vkCmdBindPipeline");
  NCARGA(bindSets, "vkCmdBindDescriptorSets");
  NCARGA2(pushSet, "vkCmdPushDescriptorSetKHR", "vkCmdPushDescriptorSet");
  NCARGA2(pushTemplate, "vkCmdPushDescriptorSetWithTemplateKHR", "vkCmdPushDescriptorSetWithTemplate");
  NCARGA(bindBuffers, "vkCmdBindDescriptorBuffersEXT");
  NCARGA(setOffsets, "vkCmdSetDescriptorBufferOffsetsEXT");
  NCARGA(bindEmbedded, "vkCmdBindDescriptorBufferEmbeddedSamplersEXT");
#ifdef VK_KHR_maintenance6
  NCARGA2(bindSets2, "vkCmdBindDescriptorSets2KHR", "vkCmdBindDescriptorSets2");
  NCARGA2(pushSet2, "vkCmdPushDescriptorSet2KHR", "vkCmdPushDescriptorSet2");
  NCARGA2(pushTemplate2, "vkCmdPushDescriptorSetWithTemplate2KHR", "vkCmdPushDescriptorSetWithTemplate2");
  NCARGA(setOffsets2, "vkCmdSetDescriptorBufferOffsets2EXT");
  NCARGA(bindEmbedded2, "vkCmdBindDescriptorBufferEmbeddedSamplers2EXT");
#endif
  NCARGA(bindShaders, "vkCmdBindShadersEXT");
  NCARGA(execute, "vkCmdExecuteCommands");
  NCARGA(freeCbs, "vkFreeCommandBuffers");
  NCARGA(endPass2, "vkCmdEndRenderPass2");
  NCARGA(endPass2KHR, "vkCmdEndRenderPass2KHR");
  NCARGA2(createTemplate, "vkCreateDescriptorUpdateTemplate", "vkCreateDescriptorUpdateTemplateKHR");
  NCARGA2(destroyTemplate, "vkDestroyDescriptorUpdateTemplate", "vkDestroyDescriptorUpdateTemplateKHR");
#undef NCARGA2
#undef NCARGA
  if (auto famProps = (PFN_vkGetPhysicalDeviceQueueFamilyProperties)d->inst->gipa(d->inst->inst, "vkGetPhysicalDeviceQueueFamilyProperties")) {
    uint32_t k = 0;
    famProps(d->fisico, &k, nullptr);
    n->families.resize(k);
    famProps(d->fisico, &k, n->families.data());
  }
  const char *app = std::getenv("SteamAppId");
  if (!(app && app[0])) app = std::getenv("SteamGameId");
  n->appId = app ? app : "";
  if (const char *e = std::getenv("SPATIALHUB_NEURAL_CONFIG"); e && e[0]) n->configPath = e;   /* another file, for tests */
  else n->configPath = neuralHome("XDG_CONFIG_HOME", "/.config") + "/spatialhub/plugins/" SHN_PLUGIN_ID ".conf";
  {
    char exe[512] = {};
    const ssize_t k = ::readlink("/proc/self/exe", exe, sizeof exe - 1);
    n->exe = k > 0 ? std::string(exe, (size_t)k) : std::string();
    if (FILE *f = std::fopen("/proc/self/comm", "r")) {   /* Wine names the process after the game */
      char comm[64] = {};
      if (std::fgets(comm, sizeof comm, f)) n->exe = neuralTrim(comm);
      std::fclose(f);
    }
  }
  n->deviceName = deviceName ? deviceName : "";
  n->stateDir = carpeta();
  n->guarded = neuralForgeToo() && neuralSwitching();
  for (uint32_t i = 0; i < made.enabledExtensionCount; i++) n->extensionNames.push_back(made.ppEnabledExtensionNames[i]);
  for (const std::string &s : n->extensionNames) n->extensionPointers.push_back(s.c_str());
  n->host = {sizeof(ShnHost), SHN_ABI_VERSION, d, neuralLog, neuralDeviceProc, neuralInstanceProc};
  d->neural = n;
  /* only where DLSS runs as kernels: an NVIDIA card with the launch function */
  if (vendor != 0x10DE || !d->cuLaunch) return;
  ShnDeviceInfo info{};
  info.struct_size = sizeof info;
  info.instance = d->inst->inst, info.physical_device = d->fisico, info.device = d->dev;
  info.vendor_id = vendor, info.device_id = deviceId, info.device_name = n->deviceName.c_str();
  info.extension_count = (uint32_t)n->extensionPointers.size(), info.extensions = n->extensionPointers.data();
  info.features_added = featuresAdded ? 1 : 0;
  info.app_id = n->appId.c_str(), info.executable = n->exe.c_str(), info.config_path = n->configPath.c_str(), info.state_dir = n->stateDir.c_str();
  n->self = n->api->create(&n->host, &info);
  anota("[neural-plugin] %s: %s (game %s, settings %s)", n->deviceName.c_str(), n->self ? "the plugin is in" : "the plugin stays out of this device",
        n->appId.empty() ? "without a Steam id" : n->appId.c_str(), n->configPath.c_str());
  if (n->self) {
    n->splitOffload = splitOffload;
    std::lock_guard<std::mutex> g(n->mx);
    neuralSettings(n, ahora());
  }
}

/* outside g_mx, with the device already out of the list */
void neuralDestroy(Dispositivo *d) {
  NeuralDevice *n = d->neural;
  if (!n) return;
  {
    std::lock_guard<std::mutex> g(g_neuralMx);
    for (auto it = g_neuralCbs.begin(); it != g_neuralCbs.end();) it = it->second.d == d ? g_neuralCbs.erase(it) : std::next(it);
    g_neuralGen.fetch_add(1);
  }
  if (n->self) {
    d->devWaitIdle(d->dev);   /* what the plugin recorded may still be running */
    anota("[neural-plugin] device closed · held before the upscaler %ld, after %ld · evaluates seen %ld", n->heldBefore, n->heldAfter, n->runs);
    n->api->destroy(n->self);
  }
  d->neural = nullptr;
  delete n;
}

/* ---------- each command buffer ---------- */
struct NeuralTls {
  void *key = nullptr;
  Dispositivo *d = nullptr;
  uint64_t gen = 0;
  VkCommandBuffer cb = VK_NULL_HANDLE;
  NeuralCb *c = nullptr;
  uint64_t cbGen = 0;
};
thread_local NeuralTls tl_neural;

inline Dispositivo *neuralDispositivo(const void *h) {
  NeuralTls &t = tl_neural;
  const uint64_t gen = g_generacion.load(std::memory_order_relaxed);
  if (t.d && t.key == llave(h) && t.gen == gen) return t.d;
  std::lock_guard<std::mutex> g(g_mx);
  t.key = llave(h), t.d = dispositivo(h), t.gen = gen;
  return t.d;
}
inline NeuralCb *neuralCb(VkCommandBuffer cb) {
  NeuralTls &t = tl_neural;
  const uint64_t gen = g_neuralGen.load(std::memory_order_relaxed);
  if (t.c && t.cb == cb && t.cbGen == gen) return t.c;
  Dispositivo *d = neuralDispositivo(cb);
  std::lock_guard<std::mutex> g(g_neuralMx);
  NeuralCb &c = g_neuralCbs[cb];
  c.d = d;
  t.cb = cb, t.c = &c, t.cbGen = g_neuralGen.load(std::memory_order_relaxed);
  return &c;
}
/* a render pass begins or ends in it (called from the layer's own hooks too) */
inline void neuralPass(VkCommandBuffer cb, bool in) {
  if (neuralWanted()) neuralCb(cb)->inPass = in;
}

/* a bind on the compute bind point: it replaces, set by set, what earlier binds left */
NeuralBind *neuralBindAdd(NeuralCb *c, NeuralBind::Kind kind, VkPipelineLayout layout, uint32_t first, uint32_t count) {
  if (c->broken) return nullptr;
  if (count == 0) return nullptr;
  if (first + count > 32 || count > 8 || layout == VK_NULL_HANDLE) {
    c->broken = first + count > 32 || count > 8 ? "more descriptor sets in one bind than are kept" : "a bind without a pipeline layout";
    return nullptr;
  }
  const uint32_t mask = (uint32_t)(((uint64_t)1 << count) - 1) << first;
  for (size_t i = 0; i < c->binds.size();) {
    c->binds[i].mask &= ~mask;
    if (c->binds[i].mask == 0) c->binds.erase(c->binds.begin() + (long)i);
    else i++;
  }
  c->binds.emplace_back();
  NeuralBind &b = c->binds.back();
  b.kind = kind, b.mask = mask, b.layout = layout, b.first = first, b.count = count;
  return &b;
}
void neuralPushAdd(NeuralCb *c, VkPipelineLayout layout, uint32_t set, uint32_t n, const VkWriteDescriptorSet *w) {
  NeuralBind *b = neuralBindAdd(c, NeuralBind::Push, layout, set, 1);
  if (!b) return;
  for (uint32_t i = 0; i < n; i++) {
    VkWriteDescriptorSet x = w[i];
    if (x.pNext) {
      c->broken = "a push descriptor with a pNext chain";
      return;
    }
    switch (x.descriptorType) {
      case VK_DESCRIPTOR_TYPE_SAMPLER:
      case VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:
      case VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE:
      case VK_DESCRIPTOR_TYPE_STORAGE_IMAGE:
      case VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT:
        x.pBufferInfo = nullptr, x.pTexelBufferView = nullptr;
        x.pImageInfo = (const VkDescriptorImageInfo *)(uintptr_t)b->images.size();
        b->images.insert(b->images.end(), w[i].pImageInfo, w[i].pImageInfo + x.descriptorCount);
        break;
      case VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER:
      case VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:
      case VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC:
      case VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC:
        x.pImageInfo = nullptr, x.pTexelBufferView = nullptr;
        x.pBufferInfo = (const VkDescriptorBufferInfo *)(uintptr_t)b->buffers.size();
        b->buffers.insert(b->buffers.end(), w[i].pBufferInfo, w[i].pBufferInfo + x.descriptorCount);
        break;
      case VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER:
      case VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER:
        x.pImageInfo = nullptr, x.pBufferInfo = nullptr;
        x.pTexelBufferView = (const VkBufferView *)(uintptr_t)b->views.size();
        b->views.insert(b->views.end(), w[i].pTexelBufferView, w[i].pTexelBufferView + x.descriptorCount);
        break;
      default:
        c->broken = "a push descriptor of a type that is not kept";
        return;
    }
    b->writes.push_back(x);
  }
}

/* the game's compute state, bound again in the order the game bound it */
void neuralRestore(NeuralDevice *n, NeuralCb *c, VkCommandBuffer cb) {
  for (const NeuralBind &b : c->binds) switch (b.kind) {
      case NeuralBind::Sets:
        n->bindSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, b.layout, b.first, b.count, b.sets, b.dynCount, b.dynCount ? b.dyn : nullptr);
        break;
      case NeuralBind::Offsets:
        if (n->setOffsets) n->setOffsets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, b.layout, b.first, b.count, b.bufferIndex, b.offset);
        break;
      case NeuralBind::Embedded:
        if (n->bindEmbedded) n->bindEmbedded(cb, VK_PIPELINE_BIND_POINT_COMPUTE, b.layout, b.first);
        break;
      case NeuralBind::Push: {
        std::vector<VkWriteDescriptorSet> w = b.writes;
        for (VkWriteDescriptorSet &x : w) {
          if (!b.images.empty() && x.pBufferInfo == nullptr && x.pTexelBufferView == nullptr &&
              (x.descriptorType <= VK_DESCRIPTOR_TYPE_STORAGE_IMAGE || x.descriptorType == VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT))
            x.pImageInfo = b.images.data() + (uintptr_t)x.pImageInfo;
          else if (x.descriptorType == VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER || x.descriptorType == VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER)
            x.pTexelBufferView = b.views.data() + (uintptr_t)x.pTexelBufferView;
          else x.pBufferInfo = b.buffers.data() + (uintptr_t)x.pBufferInfo;
        }
        if (n->pushSet) n->pushSet(cb, VK_PIPELINE_BIND_POINT_COMPUTE, b.layout, b.first, (uint32_t)w.size(), w.data());
        break;
      }
    }
  if (c->pipeline != VK_NULL_HANDLE) n->bindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, c->pipeline);
}

/* ---------- the hooks only this file needs ---------- */
VKAPI_ATTR void VKAPI_CALL NeuralCmdBindPipeline(VkCommandBuffer cb, VkPipelineBindPoint bp, VkPipeline p) {
  if (bp == VK_PIPELINE_BIND_POINT_COMPUTE) {
    NeuralCb *c = neuralCb(cb);
    c->pipeline = p;
    c->d->neural->bindPipeline(cb, bp, p);
    return;
  }
  neuralDispositivo(cb)->neural->bindPipeline(cb, bp, p);
}
VKAPI_ATTR void VKAPI_CALL NeuralCmdBindDescriptorSets(VkCommandBuffer cb, VkPipelineBindPoint bp, VkPipelineLayout layout, uint32_t first, uint32_t count,
                                                       const VkDescriptorSet *sets, uint32_t dynCount, const uint32_t *dyn) {
  if (bp == VK_PIPELINE_BIND_POINT_COMPUTE) {
    NeuralCb *c = neuralCb(cb);
    if (dynCount > 32) c->broken = "more dynamic offsets in one bind than are kept";
    else if (NeuralBind *b = neuralBindAdd(c, NeuralBind::Sets, layout, first, count)) {
      std::memcpy(b->sets, sets, count * sizeof(VkDescriptorSet));
      b->dynCount = dynCount;
      if (dynCount) std::memcpy(b->dyn, dyn, dynCount * sizeof(uint32_t));
    }
    c->d->neural->bindSets(cb, bp, layout, first, count, sets, dynCount, dyn);
    return;
  }
  neuralDispositivo(cb)->neural->bindSets(cb, bp, layout, first, count, sets, dynCount, dyn);
}
VKAPI_ATTR void VKAPI_CALL NeuralCmdPushDescriptorSet(VkCommandBuffer cb, VkPipelineBindPoint bp, VkPipelineLayout layout, uint32_t set, uint32_t n,
                                                      const VkWriteDescriptorSet *w) {
  if (bp == VK_PIPELINE_BIND_POINT_COMPUTE) neuralPushAdd(neuralCb(cb), layout, set, n, w);
  neuralDispositivo(cb)->neural->pushSet(cb, bp, layout, set, n, w);
}
/* through a template the bind point is the template's (noted when it is made): a compute one leaves the compute state unknown */
inline bool neuralComputeTemplate(VkDescriptorUpdateTemplate t) {
  std::shared_lock<std::shared_mutex> g(g_neuralTemplatesMx);
  return g_neuralComputeTemplates.count(t) > 0;
}
VKAPI_ATTR VkResult VKAPI_CALL NeuralCreateDescriptorUpdateTemplate(VkDevice device, const VkDescriptorUpdateTemplateCreateInfo *ci,
                                                                    const VkAllocationCallbacks *a, VkDescriptorUpdateTemplate *t) {
  Dispositivo *d = neuralDispositivo(device);
  const VkResult r = d->neural->createTemplate(device, ci, a, t);
  if (r == VK_SUCCESS && ci->templateType == VK_DESCRIPTOR_UPDATE_TEMPLATE_TYPE_PUSH_DESCRIPTORS_KHR && ci->pipelineBindPoint == VK_PIPELINE_BIND_POINT_COMPUTE) {
    std::unique_lock<std::shared_mutex> g(g_neuralTemplatesMx);
    g_neuralComputeTemplates.insert(*t);
  }
  return r;
}
VKAPI_ATTR void VKAPI_CALL NeuralDestroyDescriptorUpdateTemplate(VkDevice device, VkDescriptorUpdateTemplate t, const VkAllocationCallbacks *a) {
  Dispositivo *d = neuralDispositivo(device);
  {
    std::unique_lock<std::shared_mutex> g(g_neuralTemplatesMx);
    g_neuralComputeTemplates.erase(t);
  }
  d->neural->destroyTemplate(device, t, a);
}
VKAPI_ATTR void VKAPI_CALL NeuralCmdPushDescriptorSetWithTemplate(VkCommandBuffer cb, VkDescriptorUpdateTemplate t, VkPipelineLayout layout, uint32_t set,
                                                                  const void *data) {
  if (neuralComputeTemplate(t)) {
    NeuralCb *c = neuralCb(cb);
    if (!c->broken) c->broken = "a push descriptor through a template, on the compute bind point";
  }
  neuralDispositivo(cb)->neural->pushTemplate(cb, t, layout, set, data);
}
VKAPI_ATTR void VKAPI_CALL NeuralCmdBindDescriptorBuffersEXT(VkCommandBuffer cb, uint32_t n, const VkDescriptorBufferBindingInfoEXT *b) {
  NeuralCb *c = neuralCb(cb);
  c->buffersBound = true;
  c->d->neural->bindBuffers(cb, n, b);
}
VKAPI_ATTR void VKAPI_CALL NeuralCmdSetDescriptorBufferOffsetsEXT(VkCommandBuffer cb, VkPipelineBindPoint bp, VkPipelineLayout layout, uint32_t first,
                                                                  uint32_t count, const uint32_t *indices, const VkDeviceSize *offsets) {
  if (bp == VK_PIPELINE_BIND_POINT_COMPUTE) {
    NeuralCb *c = neuralCb(cb);
    if (NeuralBind *b = neuralBindAdd(c, NeuralBind::Offsets, layout, first, count)) {
      std::memcpy(b->bufferIndex, indices, count * sizeof(uint32_t));
      std::memcpy(b->offset, offsets, count * sizeof(VkDeviceSize));
    }
  }
  neuralDispositivo(cb)->neural->setOffsets(cb, bp, layout, first, count, indices, offsets);
}
VKAPI_ATTR void VKAPI_CALL NeuralCmdBindDescriptorBufferEmbeddedSamplersEXT(VkCommandBuffer cb, VkPipelineBindPoint bp, VkPipelineLayout layout,
                                                                            uint32_t set) {
  if (bp == VK_PIPELINE_BIND_POINT_COMPUTE) neuralBindAdd(neuralCb(cb), NeuralBind::Embedded, layout, set, 1);
  neuralDispositivo(cb)->neural->bindEmbedded(cb, bp, layout, set);
}
#ifdef VK_KHR_maintenance6
VKAPI_ATTR void VKAPI_CALL NeuralCmdBindDescriptorSets2(VkCommandBuffer cb, const VkBindDescriptorSetsInfoKHR *i) {
  if (i->stageFlags & VK_SHADER_STAGE_COMPUTE_BIT) {
    NeuralCb *c = neuralCb(cb);
    if (i->dynamicOffsetCount > 32) c->broken = "more dynamic offsets in one bind than are kept";
    else if (NeuralBind *b = neuralBindAdd(c, NeuralBind::Sets, i->layout, i->firstSet, i->descriptorSetCount)) {
      std::memcpy(b->sets, i->pDescriptorSets, i->descriptorSetCount * sizeof(VkDescriptorSet));
      b->dynCount = i->dynamicOffsetCount;
      if (b->dynCount) std::memcpy(b->dyn, i->pDynamicOffsets, b->dynCount * sizeof(uint32_t));
    }
  }
  neuralDispositivo(cb)->neural->bindSets2(cb, i);
}
VKAPI_ATTR void VKAPI_CALL NeuralCmdPushDescriptorSet2(VkCommandBuffer cb, const VkPushDescriptorSetInfoKHR *i) {
  if (i->stageFlags & VK_SHADER_STAGE_COMPUTE_BIT) neuralPushAdd(neuralCb(cb), i->layout, i->set, i->descriptorWriteCount, i->pDescriptorWrites);
  neuralDispositivo(cb)->neural->pushSet2(cb, i);
}
VKAPI_ATTR void VKAPI_CALL NeuralCmdPushDescriptorSetWithTemplate2(VkCommandBuffer cb, const VkPushDescriptorSetWithTemplateInfoKHR *i) {
  if (neuralComputeTemplate(i->descriptorUpdateTemplate)) {
    NeuralCb *c = neuralCb(cb);
    if (!c->broken) c->broken = "a push descriptor through a template, on the compute bind point";
  }
  neuralDispositivo(cb)->neural->pushTemplate2(cb, i);
}
VKAPI_ATTR void VKAPI_CALL NeuralCmdSetDescriptorBufferOffsets2EXT(VkCommandBuffer cb, const VkSetDescriptorBufferOffsetsInfoEXT *i) {
  if (i->stageFlags & VK_SHADER_STAGE_COMPUTE_BIT) {
    NeuralCb *c = neuralCb(cb);
    if (NeuralBind *b = neuralBindAdd(c, NeuralBind::Offsets, i->layout, i->firstSet, i->setCount)) {
      std::memcpy(b->bufferIndex, i->pBufferIndices, i->setCount * sizeof(uint32_t));
      std::memcpy(b->offset, i->pOffsets, i->setCount * sizeof(VkDeviceSize));
    }
  }
  neuralDispositivo(cb)->neural->setOffsets2(cb, i);
}
VKAPI_ATTR void VKAPI_CALL NeuralCmdBindDescriptorBufferEmbeddedSamplers2EXT(VkCommandBuffer cb, const VkBindDescriptorBufferEmbeddedSamplersInfoEXT *i) {
  if (i->stageFlags & VK_SHADER_STAGE_COMPUTE_BIT) neuralBindAdd(neuralCb(cb), NeuralBind::Embedded, i->layout, i->set, 1);
  neuralDispositivo(cb)->neural->bindEmbedded2(cb, i);
}
#endif
VKAPI_ATTR void VKAPI_CALL NeuralCmdBindShadersEXT(VkCommandBuffer cb, uint32_t n, const VkShaderStageFlagBits *stages, const VkShaderEXT *shaders) {
  NeuralCb *c = neuralCb(cb);
  for (uint32_t i = 0; i < n; i++)
    if (stages[i] == VK_SHADER_STAGE_COMPUTE_BIT && !c->broken) c->broken = "a compute shader object";
  c->d->neural->bindShaders(cb, n, stages, shaders);
}
/* after secondary command buffers run, the primary's state is undefined: the game binds everything again */
VKAPI_ATTR void VKAPI_CALL NeuralCmdExecuteCommands(VkCommandBuffer cb, uint32_t n, const VkCommandBuffer *cbs) {
  NeuralCb *c = neuralCb(cb);
  c->pipeline = VK_NULL_HANDLE, c->binds.clear(), c->broken = nullptr;
  c->d->neural->execute(cb, n, cbs);
}
void neuralRunEnd(NeuralCb *c);
VKAPI_ATTR VkResult VKAPI_CALL BeginCommandBuffer(VkCommandBuffer cb, const VkCommandBufferBeginInfo *bi);
VKAPI_ATTR VkResult VKAPI_CALL NeuralBeginCommandBuffer(VkCommandBuffer cb, const VkCommandBufferBeginInfo *bi) {
  NeuralCb *c = neuralCb(cb);
  if (c->launches > 0) neuralRunEnd(c);   /* recorded again without ending */
  c->inPass = false, c->buffersBound = false, c->pipeline = VK_NULL_HANDLE, c->broken = nullptr;
  c->binds.clear();
  if (sonda()) return BeginCommandBuffer(cb, bi);   /* the probe's own hook */
  return c->d->beginCb(cb, bi);
}
VKAPI_ATTR VkResult VKAPI_CALL NeuralEndCommandBuffer(VkCommandBuffer cb) {
  NeuralCb *c = neuralCb(cb);
  if (c->launches > 0) neuralRunEnd(c);
  return c->d->endCb(cb);
}
VKAPI_ATTR VkResult VKAPI_CALL NeuralCreateCommandPool(VkDevice device, const VkCommandPoolCreateInfo *ci, const VkAllocationCallbacks *a,
                                                       VkCommandPool *pool) {
  Dispositivo *d = neuralDispositivo(device);
  const VkResult r = d->createPool(device, ci, a, pool);
  if (r == VK_SUCCESS) {
    std::lock_guard<std::mutex> g(g_neuralMx);
    d->neural->poolFamily[*pool] = ci->queueFamilyIndex;
  }
  return r;
}
VKAPI_ATTR void VKAPI_CALL NeuralDestroyCommandPool(VkDevice device, VkCommandPool pool, const VkAllocationCallbacks *a) {
  Dispositivo *d = neuralDispositivo(device);
  {
    std::lock_guard<std::mutex> g(g_neuralMx);
    d->neural->poolFamily.erase(pool);
  }
  d->destroyPool(device, pool, a);
}
VKAPI_ATTR VkResult VKAPI_CALL NeuralAllocateCommandBuffers(VkDevice device, const VkCommandBufferAllocateInfo *ai, VkCommandBuffer *cbs) {
  Dispositivo *d = neuralDispositivo(device);
  const VkResult r = d->allocCb(device, ai, cbs);
  if (r == VK_SUCCESS) {
    std::lock_guard<std::mutex> g(g_neuralMx);
    const auto f = d->neural->poolFamily.find(ai->commandPool);
    for (uint32_t i = 0; i < ai->commandBufferCount; i++) {
      NeuralCb &c = g_neuralCbs[cbs[i]];
      c = NeuralCb{};
      c.d = d;
      c.family = f != d->neural->poolFamily.end() ? f->second : UINT32_MAX;
      c.secondary = ai->level != VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    }
    g_neuralGen.fetch_add(1);   /* a handle may come back: whoever remembered it looks again */
  }
  return r;
}
VKAPI_ATTR void VKAPI_CALL NeuralFreeCommandBuffers(VkDevice device, VkCommandPool pool, uint32_t n, const VkCommandBuffer *cbs) {
  Dispositivo *d = neuralDispositivo(device);
  {
    std::lock_guard<std::mutex> g(g_neuralMx);
    for (uint32_t i = 0; cbs && i < n; i++) g_neuralCbs.erase(cbs[i]);
    g_neuralGen.fetch_add(1);
  }
  d->neural->freeCbs(device, pool, n, cbs);
}
VKAPI_ATTR void VKAPI_CALL CmdBeginRenderPass(VkCommandBuffer cb, const VkRenderPassBeginInfo *bi, VkSubpassContents c);
VKAPI_ATTR void VKAPI_CALL CmdBeginRenderPass2(VkCommandBuffer cb, const VkRenderPassBeginInfo *bi, const VkSubpassBeginInfo *si);
VKAPI_ATTR void VKAPI_CALL CmdBeginRenderPass2KHR(VkCommandBuffer cb, const VkRenderPassBeginInfo *bi, const VkSubpassBeginInfo *si);
VKAPI_ATTR void VKAPI_CALL CmdEndRenderPass(VkCommandBuffer cb);
bool modoPrueba();
VKAPI_ATTR void VKAPI_CALL NeuralCmdBeginRenderPass(VkCommandBuffer cb, const VkRenderPassBeginInfo *bi, VkSubpassContents sc) {
  NeuralCb *c = neuralCb(cb);
  c->inPass = true;
  if (sonda()) return CmdBeginRenderPass(cb, bi, sc);
  c->d->beginRenderPass(cb, bi, sc);
}
VKAPI_ATTR void VKAPI_CALL NeuralCmdBeginRenderPass2(VkCommandBuffer cb, const VkRenderPassBeginInfo *bi, const VkSubpassBeginInfo *si) {
  NeuralCb *c = neuralCb(cb);
  c->inPass = true;
  if (sonda()) return CmdBeginRenderPass2(cb, bi, si);
  c->d->beginRenderPass2(cb, bi, si);
}
VKAPI_ATTR void VKAPI_CALL NeuralCmdBeginRenderPass2KHR(VkCommandBuffer cb, const VkRenderPassBeginInfo *bi, const VkSubpassBeginInfo *si) {
  NeuralCb *c = neuralCb(cb);
  c->inPass = true;
  if (sonda()) return CmdBeginRenderPass2KHR(cb, bi, si);
  c->d->beginRenderPass2KHR(cb, bi, si);
}
VKAPI_ATTR void VKAPI_CALL NeuralCmdEndRenderPass(VkCommandBuffer cb) {
  NeuralCb *c = neuralCb(cb);
  c->inPass = false;
  if (modoPrueba()) return CmdEndRenderPass(cb);
  c->d->endRenderPass(cb);
}
VKAPI_ATTR void VKAPI_CALL NeuralCmdEndRenderPass2(VkCommandBuffer cb, const VkSubpassEndInfo *e) {
  NeuralCb *c = neuralCb(cb);
  c->inPass = false;
  c->d->neural->endPass2(cb, e);
}
VKAPI_ATTR void VKAPI_CALL NeuralCmdEndRenderPass2KHR(VkCommandBuffer cb, const VkSubpassEndInfo *e) {
  NeuralCb *c = neuralCb(cb);
  c->inPass = false;
  c->d->neural->endPass2KHR(cb, e);
}

PFN_vkVoidFunction neuralHook(const char *n) {
#define NG(nombre, fn) if (!std::strcmp(n, nombre)) return (PFN_vkVoidFunction)&fn
  if (n[0] != 'v' || n[1] != 'k') return nullptr;
  NG("vkCmdBindPipeline", NeuralCmdBindPipeline);
  NG("vkCmdBindDescriptorSets", NeuralCmdBindDescriptorSets);
  NG("vkCmdPushDescriptorSetKHR", NeuralCmdPushDescriptorSet);
  NG("vkCmdPushDescriptorSet", NeuralCmdPushDescriptorSet);
  NG("vkCmdPushDescriptorSetWithTemplateKHR", NeuralCmdPushDescriptorSetWithTemplate);
  NG("vkCmdPushDescriptorSetWithTemplate", NeuralCmdPushDescriptorSetWithTemplate);
  NG("vkCreateDescriptorUpdateTemplate", NeuralCreateDescriptorUpdateTemplate);
  NG("vkCreateDescriptorUpdateTemplateKHR", NeuralCreateDescriptorUpdateTemplate);
  NG("vkDestroyDescriptorUpdateTemplate", NeuralDestroyDescriptorUpdateTemplate);
  NG("vkDestroyDescriptorUpdateTemplateKHR", NeuralDestroyDescriptorUpdateTemplate);
  NG("vkCmdBindDescriptorBuffersEXT", NeuralCmdBindDescriptorBuffersEXT);
  NG("vkCmdSetDescriptorBufferOffsetsEXT", NeuralCmdSetDescriptorBufferOffsetsEXT);
  NG("vkCmdBindDescriptorBufferEmbeddedSamplersEXT", NeuralCmdBindDescriptorBufferEmbeddedSamplersEXT);
#ifdef VK_KHR_maintenance6
  NG("vkCmdBindDescriptorSets2KHR", NeuralCmdBindDescriptorSets2);
  NG("vkCmdBindDescriptorSets2", NeuralCmdBindDescriptorSets2);
  NG("vkCmdPushDescriptorSet2KHR", NeuralCmdPushDescriptorSet2);
  NG("vkCmdPushDescriptorSet2", NeuralCmdPushDescriptorSet2);
  NG("vkCmdPushDescriptorSetWithTemplate2KHR", NeuralCmdPushDescriptorSetWithTemplate2);
  NG("vkCmdPushDescriptorSetWithTemplate2", NeuralCmdPushDescriptorSetWithTemplate2);
  NG("vkCmdSetDescriptorBufferOffsets2EXT", NeuralCmdSetDescriptorBufferOffsets2EXT);
  NG("vkCmdBindDescriptorBufferEmbeddedSamplers2EXT", NeuralCmdBindDescriptorBufferEmbeddedSamplers2EXT);
#endif
  NG("vkCmdBindShadersEXT", NeuralCmdBindShadersEXT);
  NG("vkCmdExecuteCommands", NeuralCmdExecuteCommands);
  NG("vkBeginCommandBuffer", NeuralBeginCommandBuffer);
  NG("vkEndCommandBuffer", NeuralEndCommandBuffer);
  NG("vkCreateCommandPool", NeuralCreateCommandPool);
  NG("vkDestroyCommandPool", NeuralDestroyCommandPool);
  NG("vkAllocateCommandBuffers", NeuralAllocateCommandBuffers);
  NG("vkFreeCommandBuffers", NeuralFreeCommandBuffers);
  NG("vkCmdBeginRenderPass", NeuralCmdBeginRenderPass);
  NG("vkCmdBeginRenderPass2", NeuralCmdBeginRenderPass2);
  NG("vkCmdBeginRenderPass2KHR", NeuralCmdBeginRenderPass2KHR);
  NG("vkCmdEndRenderPass", NeuralCmdEndRenderPass);
  NG("vkCmdEndRenderPass2", NeuralCmdEndRenderPass2);
  NG("vkCmdEndRenderPass2KHR", NeuralCmdEndRenderPass2KHR);
#undef NG
  return nullptr;
}

/* ---------- DLSS's images ---------- */
inline uint32_t neuralHandleBit(uint64_t handle) { return (uint32_t)((handle ^ (handle >> 32)) * 2654435761u) >> 20; }   /* 0..4095 */
/* with g_mx, from apuntarNumero: how DLSS will use the view it asks a handle for */
void neuralNoteHandle(Dispositivo *d, const VkImageViewHandleInfoNVX *info, uint64_t handle) {
  NeuralDevice *n = d->neural;
  if (!n || !n->self) return;
  const uint8_t kind = info->descriptorType == VK_DESCRIPTOR_TYPE_STORAGE_IMAGE ? 2 : 1;
  n->handleKind[handle] = kind;
  const uint32_t bit = neuralHandleBit(handle);
  n->handleBits[bit >> 6] |= (uint64_t)1 << (bit & 63);
  const auto v = d->vistas.find(info->imageView);
  if (v != d->vistas.end()) n->imageKinds[v->second.img] |= kind;
}
bool neuralColorFormat(VkFormat f) { return neuralmotion::colourLike(f); }
bool neuralDepthLike(VkFormat f) {
  return esProfundidad(f) || f == VK_FORMAT_R32_SFLOAT || f == VK_FORMAT_R32_UINT || f == VK_FORMAT_R16_UNORM;
}
bool neuralSameSize(const Imagen &a, const Imagen &b) { return a.w == b.w && a.h == b.h; }

/* with g_mx, in the launch: the images its parameters name. Read, never written: at most 4 KiB of CUDA's parameter
   buffer (the «extras» list {1, buffer, 2, &size, 0}, which DXVK and vkd3d-proton pass with extraCount = 1) and the
   first four bytes of each separate parameter. A handle from vkGetImageViewHandleNVX is a 32-bit number, wherever four
   bytes fit (MEASURED in Raji: the depth's and the vectors' are not at multiples of eight; the colour's is), and one
   from vkGetImageViewHandle64NVX takes eight */
void neuralGather(Dispositivo *d, const VkCuLaunchInfoNVX *li, VkImage depth, const Imagen &depthIm, NeuralLaunch *out) {
  NeuralDevice *n = d->neural;
  if (!n || !n->self || !li) return;
  out->wanted = true;
  out->depth = depth, out->depthIm = depthIm, out->presents = d->presentes;
  const auto name = [&](uint64_t word) {
    if (word == 0) return;
    const uint32_t bit = neuralHandleBit(word);
    if (!(n->handleBits[bit >> 6] & ((uint64_t)1 << (bit & 63)))) return;
    const auto h = n->handleKind.find(word);
    if (h == n->handleKind.end()) return;
    const auto nv = d->numeros.find(word);
    if (nv == d->numeros.end()) return;
    const auto v = d->vistas.find(nv->second);
    if (v == d->vistas.end()) return;
    const auto im = d->imagenes.find(v->second.img);
    if (im == d->imagenes.end()) return;
    NeuralNamed *e = nullptr;
    for (NeuralNamed &x : out->named)
      if (x.img == v->second.img) e = &x;
    if (!e) {
      out->named.emplace_back();
      e = &out->named.back();
      e->img = v->second.img, e->im = im->second;
      const auto kinds = n->imageKinds.find(e->img);
      const uint8_t all = kinds != n->imageKinds.end() ? kinds->second : 0;
      e->everTexture = all & 1, e->everSurface = all & 2;
    }
    (h->second == 2 ? e->surface : e->texture) = true;
  };
  if (li->pExtras && li->extraCount >= 1 && (uintptr_t)li->pExtras[0] == 1) {
    const void *buf = nullptr;
    size_t size = 0;
    for (size_t i = 0; i + 1 < 8; i += 2) {
      const uintptr_t key = (uintptr_t)li->pExtras[i];
      if (key == 0) break;
      if (key == 1) buf = li->pExtras[i + 1];
      else if (key == 2 && li->pExtras[i + 1]) size = *(const size_t *)li->pExtras[i + 1];
      else if (key > 2) break;
    }
    if (size > (1u << 20)) size &= 0xffffffffu;   /* a 32-bit size in an 8-byte read */
    if (buf && size >= 4 && size <= (1u << 20)) {
      out->readable = true;
      const size_t bytes = std::min<size_t>(size, 4096);
      const uint8_t *p = (const uint8_t *)buf;
      for (size_t o = 0; o + 4 <= bytes; o += 4) {
        uint32_t v32;
        std::memcpy(&v32, p + o, 4);
        name(v32);
        if ((o & 7) == 0 && o + 8 <= bytes) {
          uint64_t v64;
          std::memcpy(&v64, p + o, 8);
          if (v64 > 0xffffffffull) name(v64);
        }
      }
    }
  }
  for (size_t i = 0; li->pParams && i < li->paramCount && i < 64; i++)
    if (li->pParams[i]) {
      uint32_t v = 0;
      std::memcpy(&v, li->pParams[i], 4);
      name(v);
      out->readable = true;
    }
}

std::string neuralDescribe(const NeuralNamed &x) {
  char tmp[160];
  std::snprintf(tmp, sizeof tmp, " %ux%u %s %s%s", x.im.w, x.im.h, formato(x.im.formato).c_str(), x.texture ? "t" : "", x.surface ? "s" : "");
  return tmp;
}

/* a colour surface at least as large as the colour input that this recording wrote before reading it: the upscaler's
   output, or a working image of its own; never its history */
bool neuralOutputLike(const NeuralSeen &s, const Imagen &color, int from) {
  return neuralColorFormat(s.n.im.formato) && s.n.surface && s.n.im.w >= color.w && s.n.im.h >= color.h && s.lastSurface >= from &&
         s.firstSurface == s.first;
}

/* with n->mx: the launches of the command buffer that ended say what the evaluate works on */
void neuralLearn(NeuralDevice *n, NeuralCb *c) {
  n->runs++;
  /* the colour input: the game's own colour (a texture DLSS never binds as a surface) that comes with a depth of its size */
  const NeuralSeen *color = nullptr, *depth = nullptr;
  for (const NeuralSeen &s : c->seen) {
    const Imagen &im = s.n.im;
    if (!(s.n.texture && !s.n.everSurface && neuralColorFormat(im.formato) && im.w >= 64 && im.h >= 64)) continue;
    if (color && (uint64_t)im.w * im.h >= (uint64_t)color->n.im.w * color->n.im.h) continue;
    for (const NeuralSeen &z : c->seen)
      if (neuralDepthLike(z.n.im.formato) && neuralSameSize(z.n.im, im) && z.n.texture && !z.n.everSurface) {
        color = &s, depth = &z;
        break;
      }
  }
  /* the output: a colour surface at least as large that this evaluate writes BEFORE it reads it. DLSS's own history is
     the other way round: read first, as a texture, and written at the end (MEASURED in Raji: the last launch reads the
     output and writes the history, so «what the last launch writes» is the history, and editing that never reaches the
     screen). Among several, the one written latest; two that cannot be told apart leave it unknown. The plugin goes
     after the evaluate's LAST launch, whichever launch wrote the output */
  const NeuralSeen *out = nullptr, *motion = nullptr, *exposure = nullptr;
  int outs = 0;
  if (color)
    for (const NeuralSeen &s : c->seen) {
      const Imagen &im = s.n.im;
      if (&s == color) continue;
      if (im.w == 1 && im.h == 1 && (im.formato == VK_FORMAT_R16_SFLOAT || im.formato == VK_FORMAT_R32_SFLOAT) && s.n.texture && !s.n.everSurface) exposure = &s;
      if (!neuralOutputLike(s, color->n.im, color->first)) continue;
      outs++;
      if (!out || s.lastSurface > out->lastSurface) out = &s;
      else if (s.lastSurface == out->lastSurface) outs = 100;   /* two that cannot be told apart */
    }
  if (outs >= 100) out = nullptr;
  /* (3.1.2) the motion vectors: two channels, or the one four-channel float image of the input's size (neural_motion.h) */
  int guides = 0;
  if (color) {
    std::vector<neuralmotion::Candidate> list;
    list.reserve(c->seen.size());
    for (const NeuralSeen &s : c->seen)
      list.push_back({s.n.im.formato, s.n.im.w, s.n.im.h, s.n.texture, s.n.everSurface, &s == color});
    const int at = neuralmotion::pick(list, color->n.im.w, color->n.im.h);
    if (at >= 0) motion = &c->seen[(size_t)at];
    guides = neuralmotion::guides(list, color->n.im.w, color->n.im.h, at);
  }
  NeuralIdent now;
  if (color) {
    now.colorFormat = color->n.im.formato, now.colorExtent = {color->n.im.w, color->n.im.h};
    if (out) now.outFormat = out->n.im.formato, now.outExtent = {out->n.im.w, out->n.im.h}, now.outAt = c->launches - 1 - color->first;
    now.launches = c->launches - color->first;
    now.firstNames = c->firstColor == color->n.img ? c->firstNames : 0;
    if (motion) now.motion = motion->n;
    if (exposure) now.exposure = exposure->n;
    now.depth = depth->n;
    now.guides = guides;
  }
  /* held as a known variant, and it ends differently: what it was held with is no longer believed */
  const bool broke = c->matches && c->exact && !(color && c->held.same(now));
  NeuralIdent *known = nullptr;
  for (NeuralIdent &id : n->idents) {
    if (broke && id.same(c->held)) id.agreed = 0;
    if (color && id.same(now)) known = &id;
  }
  /* (3.1.2) the list is said again for an evaluate about to be identified for the first time (its second agreeing run): Ray
     Reconstruction's came after the first ten in Cyberpunk and was never listed. The game's own images of the input's
     size carry their handle, to be matched with Neural Forge's journal, which names the colour, depth and vectors by it */
  bool newShape = false;
  if (color && n->toldIdents < 8)
    for (const NeuralIdent &id : n->idents)
      if (id.same(now) && id.agreed == 1) newShape = true;
  if (n->toldRuns < 10 || broke || newShape) {
    if (newShape) n->toldIdents++;
    else n->toldRuns++;
    std::string list;
    for (const NeuralSeen &s : c->seen) {
      char tmp[96];
      if (s.lastSurface >= 0) std::snprintf(tmp, sizeof tmp, " [%d-%d, written %d-%d, usage 0x%x]", s.first, s.last, s.firstSurface, s.lastSurface, (unsigned)s.n.im.uso);
      else if (color && !s.n.everSurface && neuralSameSize(s.n.im, color->n.im))
        std::snprintf(tmp, sizeof tmp, " [%d-%d, %p]", s.first, s.last, (void *)s.n.img);
      else std::snprintf(tmp, sizeof tmp, " [%d-%d]", s.first, s.last);
      list += neuralDescribe(s.n) + (s.n.everSurface ? "" : "*") + (s.n.everTexture ? "" : "^") + tmp;
    }
    const std::string what =
        !color ? std::string("no colour input with a depth of its size (not Super Resolution's)")
               : "colour input " + std::to_string(color->n.im.w) + "x" + std::to_string(color->n.im.h) + " " + formato(color->n.im.formato) + " first read in launch " +
                     std::to_string(color->first) + " · output " +
                     (out ? std::to_string(out->n.im.w) + "x" + std::to_string(out->n.im.h) + " " + formato(out->n.im.formato) + ", last written in launch " +
                                std::to_string(out->lastSurface)
                          : std::string("not found")) +
                     (outs > 1 ? " (among several written before read)" : "");
    anota("[neural-plugin] command buffer %ld with %d launches%s: %s · named (t texture, s surface, * never a surface, ^ never a texture, [first-last "
          "launch]):%s",
          n->runs, c->launches, broke ? ", which ENDED DIFFERENTLY from what it was held as" : "", what.c_str(), list.c_str());
  }
  if (!color) return;
  if (known) {
    known->seenAt = n->runs;
    known->motion = now.motion, known->exposure = now.exposure, known->depth = now.depth;
    if (++known->agreed == 2)
      anota("[neural-plugin] identified: colour input %ux%u %s, output %s, %d launches, motion vectors %s, %d guides (%s); the plugin goes in from the next evaluate",
            now.colorExtent.width, now.colorExtent.height, formato(now.colorFormat).c_str(),
            out ? (std::to_string(now.outExtent.width) + "x" + std::to_string(now.outExtent.height) + " " + formato(now.outFormat) + ", edited after launch " +
                   std::to_string(now.outAt))
                      .c_str()
                : "not found",
            now.launches, now.motion.img != VK_NULL_HANDLE ? formato(now.motion.im.formato).c_str() : "none", now.guides,
            neuralmotion::rayReconstruction(now.guides) ? "Ray Reconstruction: its input is the noisy frame, handed over as guided" : "Super Resolution or DLAA");
    if (known->agreed > 1000000) known->agreed = 1000000;
    return;
  }
  if (n->idents.size() >= 4) {
    size_t oldest = 0;
    for (size_t i = 1; i < n->idents.size(); i++)
      if (n->idents[i].seenAt < n->idents[oldest].seenAt) oldest = i;
    n->idents.erase(n->idents.begin() + (long)oldest);
  }
  now.agreed = 1, now.seenAt = n->runs;
  n->idents.push_back(now);
}
void neuralRunEnd(NeuralCb *c) {
  NeuralDevice *n = c->d->neural;
  if (n && n->self) {
    std::lock_guard<std::mutex> g(n->mx);
    neuralLearn(n, c);
  }
  c->launches = 0, c->runStart = -1, c->matches = false, c->exact = false, c->afterDone = false, c->seen.clear();
  c->firstNames = 0, c->firstColor = VK_NULL_HANDLE;
}

ShnImage neuralImage(VkImage img, const Imagen &im) {
  ShnImage s{};
  if (img == VK_NULL_HANDLE) return s;
  s.image = img, s.format = im.formato, s.extent = {im.w, im.h}, s.usage = im.uso, s.layout = VK_IMAGE_LAYOUT_UNDEFINED, s.samples = im.muestras;
  return s;
}

/* with n->mx. Calls the plugin for one stage and puts the game's compute state back. true: something was recorded */
bool neuralHold(NeuralDevice *n, NeuralCb *c, VkCommandBuffer cb, uint32_t stage, const NeuralNamed &color, const NeuralLaunch &l) {
  Dispositivo *d = n->d;
  if (!n->enabled || !(n->stages & stage)) return false;
  if (n->guarded && !n->switchOurs) {
    n->yielded++;
    return false;
  }
  const double t0 = ahora();
  auto &heldAt = n->heldAt[stage == SHN_STAGE_AFTER_UPSCALER];
  const auto was = heldAt.find(color.img);
  if (was != heldAt.end() && t0 - was->second < 0.001) return false;   /* Frame Generation reading the same input right after */
  if (c->inPass) {
    if (n->refusedPass++ == 0) anota("[neural-plugin] refused: the launch is inside a render pass");
    return false;
  }
  if (c->secondary) {
    if (n->refusedSecondary++ == 0) anota("[neural-plugin] refused: the launch is in a secondary command buffer");
    return false;
  }
  if (c->broken) {
    if (n->refusedState++ == 0) anota("[neural-plugin] refused: the game's compute state cannot be put back (%s)", c->broken);
    return false;
  }
  const VkQueueFlags flags = c->family < n->families.size() ? n->families[c->family].queueFlags : 0;
  if (flags && !(flags & VK_QUEUE_COMPUTE_BIT)) {
    if (n->refusedQueue++ == 0) anota("[neural-plugin] refused: the command buffer's queue family %u cannot compute", c->family);
    return false;
  }
  const NeuralIdent &id = c->held;
  ShnFrame f{};
  f.struct_size = sizeof f;
  f.stage = stage;
  f.frame = (uint64_t)l.presents, f.evaluate = n->evaluates;
  f.command_buffer = cb, f.queue_family = c->family, f.queue_flags = flags;
  f.color = neuralImage(color.img, color.im);
  f.depth = l.depth != VK_NULL_HANDLE && l.depthIm.w == id.colorExtent.width && l.depthIm.h == id.colorExtent.height ? neuralImage(l.depth, l.depthIm)
                                                                                                                        : neuralImage(id.depth.img, id.depth.im);
  f.motion = neuralImage(id.motion.img, id.motion.im);
  f.exposure = neuralImage(id.exposure.img, id.exposure.im);
  f.render_extent = id.colorExtent, f.output_extent = id.outExtent;
  f.flags = SHN_FRAME_INFERRED | (neuralmotion::rayReconstruction(id.guides) ? SHN_FRAME_GUIDED : 0u);
  {
    /* what the last run named may be gone by now; and what the card reads for us is not released right away (kAplazar) */
    std::lock_guard<std::mutex> g(g_mx);
    for (ShnImage *s : {&f.depth, &f.motion, &f.exposure})
      if (s->image != VK_NULL_HANDLE && !d->imagenes.count(s->image)) *s = ShnImage{};
    for (const ShnImage *s : {&f.color, &f.depth, &f.motion, &f.exposure})
      if (s->image != VK_NULL_HANDLE) marcarLectura(d, s->image);
  }
  const uint32_t r = n->api->record(n->self, &f);
  if (r & SHN_RECORD_COMPUTE_STATE) neuralRestore(n, c, cb);
  const double dt = ahora() - t0;
  if (!(r & SHN_RECORD_DONE)) {
    n->nothing++;
    return false;
  }
  if (heldAt.size() > 64) heldAt.clear();
  heldAt[color.img] = t0;
  n->recordSum += dt, n->recordN++, n->recordMax = std::max(n->recordMax, dt);
  long &held = stage == SHN_STAGE_AFTER_UPSCALER ? n->heldAfter : n->heldBefore;
  if (held++ == 0)
    anota("[neural-plugin] first hold %s the upscaler: %ux%u %s, usage 0x%x · depth %s · motion vectors %s · exposure %s · compute state put back: %s, "
          "%zu binds%s · recorded in %.3f ms",
          stage == SHN_STAGE_AFTER_UPSCALER ? "after" : "before", color.im.w, color.im.h, formato(color.im.formato).c_str(), (unsigned)color.im.uso,
          f.depth.image ? formato(f.depth.format).c_str() : "none", f.motion.image ? formato(f.motion.format).c_str() : "none",
          f.exposure.image ? "yes" : "none", r & SHN_RECORD_COMPUTE_STATE ? (c->pipeline ? "pipeline" : "no pipeline was bound") : "not needed",
          c->binds.size(), c->buffersBound ? ", descriptor buffers" : "", dt * 1e3);
  return true;
}

/* before the launch goes down (no lock held) */
void neuralBeforeLaunch(Dispositivo *d, VkCommandBuffer cb, const NeuralLaunch &l) {
  NeuralDevice *n = d->neural;
  NeuralCb *c = neuralCb(cb);
  const int at = c->launches++;
  if (!l.readable) {
    std::lock_guard<std::mutex> g(n->mx);
    if (n->unread++ == 0) anota("[neural-plugin] a launch whose parameters cannot be read: it is matched to nothing");
    return;
  }
  for (const NeuralNamed &x : l.named) {
    NeuralSeen *s = nullptr;
    for (NeuralSeen &y : c->seen)
      if (y.n.img == x.img) s = &y;
    if (!s) {
      if (c->seen.size() >= 64) continue;
      c->seen.emplace_back();
      s = &c->seen.back();
      s->n = x, s->first = at;
    }
    s->n.texture = s->n.texture || x.texture, s->n.surface = s->n.surface || x.surface;
    s->n.everTexture = x.everTexture, s->n.everSurface = x.everSurface;
    s->last = at;
    if (x.surface) {
      if (s->firstSurface < 0) s->firstSurface = at;
      s->lastSurface = at;
    }
  }
  if (c->matches) return;
  /* the first launch of this recording that reads what may be the game's colour: what else it names tells the evaluate's
     variants apart (in any order: a sum of each image's own number) */
  const NeuralNamed *candidate = nullptr;
  for (const NeuralNamed &x : l.named)
    if (x.texture && !x.everSurface && neuralColorFormat(x.im.formato) && x.im.w >= 64 && x.im.h >= 64 &&
        (!candidate || (uint64_t)x.im.w * x.im.h < (uint64_t)candidate->im.w * candidate->im.h))
      candidate = &x;
  if (!candidate) return;
  if (c->firstColor == VK_NULL_HANDLE) {
    c->firstColor = candidate->img;
    uint64_t sum = 0;
    for (const NeuralNamed &x : l.named) {
      if (x.img == candidate->img) continue;
      uint64_t h = 1469598103934665603ull;
      for (uint64_t v : {(uint64_t)x.im.formato, (uint64_t)x.im.w, (uint64_t)x.im.h, (uint64_t)x.texture, (uint64_t)x.surface}) h = (h ^ v) * 1099511628211ull;
      sum += h;
    }
    c->firstNames = sum ? sum : 1;
  }
  /* the plugin goes in front of it if a colour input of that shape is identified. The variant, for where the output is
     written: the one this first launch looks like; without one, any of that shape, and nothing is done after the upscaler */
  std::lock_guard<std::mutex> g(n->mx);
  if (at == 0) neuralSettings(n, ahora());
  const NeuralIdent *held = nullptr;
  bool exact = false;
  for (const NeuralIdent &id : n->idents) {
    if (id.agreed < 2 || id.colorFormat != candidate->im.formato || id.colorExtent.width != candidate->im.w || id.colorExtent.height != candidate->im.h) continue;
    if (id.firstNames == c->firstNames && c->firstColor == candidate->img) {
      held = &id, exact = true;
      break;
    }
    /* (3.1.2) without an exact variant, the shape seen last: with Ray Reconstruction switched on or off at the same render
       size both evaluates are identified (Cyberpunk, 1280x720), and the first one kept would hand RR's frames the vectors
       and the history path of Super Resolution's (or the other way round) */
    if (!exact && (!held || id.seenAt > held->seenAt)) held = &id;
  }
  if (!held) return;
  c->matches = true, c->exact = exact, c->held = *held, c->runStart = at, c->afterDone = false;
  n->evaluates++;
  neuralHold(n, c, cb, SHN_STAGE_BEFORE_UPSCALER, *candidate, l);
}

/* after it went down: the output is written */
void neuralAfterLaunch(Dispositivo *d, VkCommandBuffer cb, const NeuralLaunch &l) {
  NeuralDevice *n = d->neural;
  NeuralCb *c = neuralCb(cb);
  if (!c->matches || !c->exact || c->afterDone) return;
  const NeuralIdent &id = c->held;
  if (id.outAt < 0 || c->launches - 1 - c->runStart != id.outAt) return;
  /* the evaluate's last launch has gone down: the output is what this recording wrote before reading, of the shape it
     was identified with (the same rule as when it was identified) */
  Imagen colorIm{};
  colorIm.w = id.colorExtent.width, colorIm.h = id.colorExtent.height;
  const NeuralSeen *found = nullptr;
  bool tie = false;
  for (const NeuralSeen &s : c->seen) {
    if (!(s.n.im.formato == id.outFormat && s.n.im.w == id.outExtent.width && s.n.im.h == id.outExtent.height) || !neuralOutputLike(s, colorIm, c->runStart)) continue;
    if (!found || s.lastSurface > found->lastSurface) found = &s, tie = false;
    else if (s.lastSurface == found->lastSurface) tie = true;
  }
  if (!found || tie) return;
  const NeuralNamed outNamed = found->n;
  const NeuralNamed *out = &outNamed;
  c->afterDone = true;
  std::lock_guard<std::mutex> g(n->mx);
  neuralHold(n, c, cb, SHN_STAGE_AFTER_UPSCALER, *out, l);
}

/* once per present of the device, outside g_mx */
void neuralPresent(Dispositivo *d, long presents) {
  NeuralDevice *n = d->neural;
  if (!n || !n->self) return;
  std::lock_guard<std::mutex> g(n->mx);
  const double t = ahora();
  neuralSettings(n, t);
  if (n->api->present) n->api->present(n->self, (uint64_t)presents);
  if (t - n->lastSummary < 10.0) return;
  if (n->lastSummary <= 0.0) {
    n->lastSummary = t;
    return;
  }
  n->lastSummary = t;
  char status[900] = {};
  if (n->api->status) n->api->status(n->self, status, sizeof status);
  char aside[96] = "";
  if (n->guarded) std::snprintf(aside, sizeof aside, " · with Neural Forge in the game: %s, stood aside %ld times", n->switchOurs ? "ours acts" : "ours stands aside", n->yielded);
  anota("[neural-plugin] summary: evaluates %ld · held before the upscaler %ld, after %ld · the plugin recorded nothing %ld · refused: render pass %ld, "
        "secondary %ld, compute state %ld, queue %ld · unread launches %ld · record on the CPU mean %.3f ms, max %.3f ms%s · %s",
        n->runs, n->heldBefore, n->heldAfter, n->nothing, n->refusedPass, n->refusedSecondary, n->refusedState, n->refusedQueue, n->unread,
        n->recordN ? n->recordSum / (double)n->recordN * 1e3 : 0.0, n->recordMax * 1e3, aside, status);
  n->recordSum = 0.0, n->recordN = 0, n->recordMax = 0.0;
}

/* with g_mx: the game destroys an image */
void neuralForget(Dispositivo *d, VkImage img) {
  if (d->neural) d->neural->imageKinds.erase(img);
}
