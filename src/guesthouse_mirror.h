#pragma once
/* guesthouse_mirror.h — a Guesthouse machine's screen, from its daemon's mirror socket (src/guesthouse_frames.h).

   WHAT IT COMES FROM. Rodolfo runs his Windows VM in Guesthouse with GPU-PV on the RTX 4090; the Odyssey and the CRT are on
   the RTX 5080. His words: «que se pueda comunicar con el visor». Guesthouse's own window takes the VM's frames from the
   daemon's `frames.sock`, which has one viewer at a time: a second one takes the window's place. The daemon's `mirror.sock`
   (Guesthouse with GUESTHOUSE_MIRROR=1) is a second viewer that shares those frames, or has them alone when the window is
   closed, and only watches.

   WHAT IT DOES. `Source` connects and says hello. On another card than the VM's it asks for the slots in memory (sealed
   memfds the VM's card writes, as Guesthouse's window gets them when its screen is on another card) and maps them; on the
   VM's own card it asks for none (`acceptDmabuf`), and keeps the slots that come as buffers of that card (dmabufs) for the
   card to import, unmapped (`slotRule` says which: the VM's card from Guesthouse's own files, as its screen finds it, and
   GUESTHOUSE_MEMORY_FRAMES to choose by hand, as Guesthouse reads it). Whoever watches may still want
   memory, and then everyone gets memory: both kinds are taken. It keeps the frame it was given in hand until `release`: the
   daemon then sends the newest one. A mirror holds one slot at most and the daemon never waits for it, so a viewer that
   takes its time only misses frames. `pump` never blocks; call it on every turn, or when `fd()` is readable. A frame holds
   its slot's mapping (or descriptor), so a picture still on its way to the card outlives a new ring. A new ring may be the
   same memory under a new generation (the guest's display driver's slots), so the frame in hand stays held through it, and
   goes back by `release` with its own generation: until then the daemon writes its slot for nobody, and sends no frame of
   the new ring.
   src/guesthouse_link.h drives it for the viewer, and src/guesthouse_mirror_vk.h imports the slots into Vulkan on the
   monitor's card (a udmabuf of each slot's memfd, or VK_EXT_external_memory_host), so the card reads each frame where the
   daemon left it, with no CPU copy.

   WHICH MACHINE. Every machine's screen is a `guesthouse-screen MACHINE` process whose window has the app id
   `io.github.xnixy.Guesthouse.Screen`, and the app notes in `run[-N]-notes/run-machine` which machine the daemon of slot N
   runs. `chooseSocket` goes from the window the viewer shows to that machine's mirror.sock.

   No Vulkan here. tools/test_guesthouse_frames.sh walks it against a daemon of its own, and against Guesthouse's stand-in. */
#include <dirent.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/un.h>
#include <sys/vfs.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "guesthouse_frames.h"
#include "json_mini.h"

namespace ghmirror {

constexpr const char *SocketName = "mirror.sock";
constexpr int MachineSlots = 4;   /* Guesthouse's GUESTHOUSE_SLOT, 0 to 3 */
/* no picture is bigger than 16384 x 16384 in four bytes a pixel, plus a slot's rounding: what a ring from the socket may say */
constexpr uint64_t MaxSlotBytes = 16384ull * 16384ull * 4ull + (64u << 10);
constexpr uint64_t MaxCursorBytes = 256u * 256u * 4u;
constexpr int MostMessagesATurn = 64;   /* as the daemon's own reader: the rest are still there next turn */
constexpr long DmaBufMagic = 0x444d4142;

inline uint64_t nowNs() {
  timespec ts{};
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return uint64_t(ts.tv_sec) * 1000000000ull + uint64_t(ts.tv_nsec);
}

/* The run folder of Guesthouse's slot `slot`: $XDG_RUNTIME_DIR/guesthouse/run, or run-1 to run-3 */
inline std::string runFolder(int slot) {
  const char *runtime = std::getenv("XDG_RUNTIME_DIR");
  std::string base = runtime && *runtime ? runtime : "/run/user/" + std::to_string(getuid());
  base += "/guesthouse/run";
  if (slot > 0) base += "-" + std::to_string(slot);
  return base;
}
inline std::string socketPath(int slot) { return runFolder(slot) + "/" + SocketName; }

/* A socket of this user's at `path` */
inline bool isOwnSocket(const std::string &path) {
  struct stat sb {};
  return stat(path.c_str(), &sb) == 0 && S_ISSOCK(sb.st_mode) && sb.st_uid == getuid();
}

/* The mirror sockets there are now, of every slot */
inline std::vector<std::string> findSockets() {
  std::vector<std::string> found;
  for (int slot = 0; slot < MachineSlots; ++slot)
    if (isOwnSocket(socketPath(slot))) found.push_back(socketPath(slot));
  return found;
}

/* What a machine's screen window is (Guesthouse's WINDOW_APP_ID, linux/app-core/src/screen) and the program behind it */
constexpr const char *ScreenAppId = "io.github.xnixy.Guesthouse.Screen";
constexpr const char *ScreenProgram = "guesthouse-screen";
/* Beside each run folder, `run-notes` or `run-N-notes`: this note names the machine the slot's daemon runs (vm_host/local.rs) */
constexpr const char *MachineNote = "run-machine";

/* A command line (`/proc/PID/cmdline`) of one of Guesthouse's windows that shows machine `machine`: its screen
   (`guesthouse-screen MACHINE`) or its app windows (`guesthouse-screen --app-windows MACHINE`). The daemon's viewer is such a
   window, and the guest is told that window's refresh rate rather than the mirror's (core frames/ring.rs shown_on) */
inline bool showsMachine(const std::string &cmdline, const std::string &machine) {
  if (machine.empty() || machine[0] == '-') return false;
  std::vector<std::string> words;
  for (size_t at = 0; at < cmdline.size() && words.size() < 3;) {
    const size_t end = cmdline.find('\0', at);
    words.push_back(cmdline.substr(at, end == std::string::npos ? std::string::npos : end - at));
    if (end == std::string::npos) break;
    at = end + 1;
  }
  if (words.size() < 2) return false;
  const size_t slash = words[0].rfind('/');
  if (words[0].compare(slash == std::string::npos ? 0 : slash + 1, std::string::npos, "guesthouse-screen") != 0) return false;
  return words[1] == machine || (words.size() == 3 && words[1] == "--app-windows" && words[2] == machine);
}

/* One of Guesthouse's windows shows machine `machine` now: a process of this user's whose command line says so. `root` is
   "" but in the tests */
inline bool windowShows(const std::string &machine, const std::string &root = "") {
  if (machine.empty()) return false;
  DIR *dir = opendir((root + "/proc").c_str());
  if (!dir) return false;
  bool found = false;
  while (dirent *e = readdir(dir)) {
    if (found || e->d_name[0] < '1' || e->d_name[0] > '9') continue;
    const std::string folder = root + "/proc/" + e->d_name;
    struct stat sb {};
    if (stat(folder.c_str(), &sb) != 0 || sb.st_uid != getuid()) continue;
    const int fd = ::open((folder + "/cmdline").c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) continue;
    char bytes[4096];
    const ssize_t n = ::read(fd, bytes, sizeof bytes);
    ::close(fd);
    found = n > 0 && showsMachine(std::string(bytes, size_t(n)), machine);
  }
  closedir(dir);
  return found;
}

/* The machine a command line (`/proc/PID/cmdline`, NUL between words) shows the screen of: `guesthouse-screen MACHINE`, as
   Guesthouse starts a machine's screen. "" for anything else, the app windows' viewer (`--app-windows NAME`) among them */
inline std::string machineOfScreenCommand(const std::string &cmdline) {
  std::vector<std::string> words;
  size_t at = 0;
  while (at < cmdline.size() && words.size() < 3) {
    const size_t end = cmdline.find('\0', at);
    words.push_back(cmdline.substr(at, end == std::string::npos ? std::string::npos : end - at));
    if (end == std::string::npos) break;
    at = end + 1;
  }
  if (words.size() < 2) return "";
  const std::string &program = words[0];
  const size_t slash = program.rfind('/');
  if (program.compare(slash == std::string::npos ? 0 : slash + 1, std::string::npos, ScreenProgram) != 0) return "";
  const std::string &machine = words[1];
  if (machine.empty() || machine[0] == '-' || machine.size() > 255 || machine.find('/') != std::string::npos) return "";
  return machine;
}

inline std::string machineOfScreen(long pid) {
  if (pid <= 0) return "";
  const int fd = ::open(("/proc/" + std::to_string(pid) + "/cmdline").c_str(), O_RDONLY | O_CLOEXEC);
  if (fd < 0) return "";
  char bytes[4096];
  const ssize_t n = ::read(fd, bytes, sizeof bytes);
  ::close(fd);
  return n > 0 ? machineOfScreenCommand(std::string(bytes, size_t(n))) : "";
}

/* The machine the note of slot `slot` names, "" without one */
inline std::string machineOfSlot(int slot) {
  const int fd = ::open((runFolder(slot) + "-notes/" + MachineNote).c_str(), O_RDONLY | O_CLOEXEC);
  if (fd < 0) return "";
  char bytes[512];
  const ssize_t n = ::read(fd, bytes, sizeof bytes);
  ::close(fd);
  std::string noted = n > 0 ? std::string(bytes, size_t(n)) : std::string();
  while (!noted.empty() && (noted.back() == '\n' || noted.back() == '\r' || noted.back() == ' ')) noted.pop_back();
  return noted;
}

/* The mirror of machine `machine`: the slot whose note names it, if its daemon serves one now. "" if none does */
inline std::string socketOfMachine(const std::string &machine) {
  if (machine.empty()) return "";
  for (int slot = 0; slot < MachineSlots; ++slot)
    if (machineOfSlot(slot) == machine && isOwnSocket(socketPath(slot))) return socketPath(slot);   /* an old note of a stopped slot has no socket */
  return "";
}

/* The machine a slot's mirror.sock belongs to, for a socket named by hand: "" for a path that is no slot's */
inline std::string machineOfSocket(const std::string &path) {
  for (int slot = 0; slot < MachineSlots; ++slot)
    if (path == socketPath(slot)) return machineOfSlot(slot);
  return "";
}

/* Which mirror the viewer reads. `override` is SPATIALHUB_GUESTHOUSE_MIRROR: "0" none, any other text that socket, whatever the
   window. Without it, the mirror of the machine whose screen window the viewer shows (its `appId` and `pid`; an X11 window may
   have no app id, and its command line decides). `machine` gets that machine's name even when its daemon serves no mirror */
inline std::string chooseSocket(const char *override, const std::string &appId, long pid, std::string *machine) {
  if (machine) machine->clear();
  if (override && *override) return std::strcmp(override, "0") == 0 ? std::string() : std::string(override);
  if (pid <= 0 || (!appId.empty() && appId != ScreenAppId && appId != ScreenProgram)) return "";
  const std::string name = machineOfScreen(pid);
  if (machine) *machine = name;
  return socketOfMachine(name);
}

/* The PCI addresses of the cards a process holds open, from /proc/PID/fd: a render or card node is its
   /sys/class/drm/NODE/device, and NVIDIA's /dev/nvidiaN the card whose /proc/driver/nvidia/gpus/ADDRESS/information says
   "Device Minor: N". `root` is "" but in the tests. MEASURED on 14 Dec 2026: the daemon of w11 holds /dev/nvidia0 (the RTX
   4090, the VM's) and renderD129 (the RTX 5080, the monitors'), so a daemon's cards are not always its VM's one */
inline std::set<std::string> cardsOfProcess(long pid, const std::string &root = "") {
  std::set<std::string> cards;
  const auto base = [](const std::string &path) {
    const size_t slash = path.rfind('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
  };
  const auto link = [](const std::string &path) {
    char target[512];
    const ssize_t n = readlink(path.c_str(), target, sizeof target - 1);
    return n > 0 ? std::string(target, size_t(n)) : std::string();
  };
  const std::string fds = root + "/proc/" + std::to_string(pid) + "/fd";
  DIR *dir = opendir(fds.c_str());
  if (!dir) return cards;
  std::set<std::string> minors;
  while (dirent *e = readdir(dir)) {
    if (e->d_name[0] == '.') continue;
    const std::string node = link(fds + "/" + e->d_name);
    if (node.rfind("/dev/dri/", 0) == 0) {
      const std::string address = base(link(root + "/sys/class/drm/" + base(node) + "/device"));
      if (!address.empty()) cards.insert(address);
    } else if (node.rfind("/dev/nvidia", 0) == 0 && node.size() > 11 &&
               node.find_first_not_of("0123456789", 11) == std::string::npos) {
      minors.insert(node.substr(11));   /* /dev/nvidiaN; not nvidiactl, nvidia-uvm or nvidia-modeset */
    }
  }
  closedir(dir);
  if (minors.empty()) return cards;
  const std::string gpus = root + "/proc/driver/nvidia/gpus";
  if (DIR *all = opendir(gpus.c_str())) {
    while (dirent *e = readdir(all)) {
      if (e->d_name[0] == '.') continue;
      const int fd = ::open((gpus + "/" + e->d_name + "/information").c_str(), O_RDONLY | O_CLOEXEC);
      if (fd < 0) continue;
      char bytes[2048];
      const ssize_t n = ::read(fd, bytes, sizeof bytes - 1);
      ::close(fd);
      const std::string text = n > 0 ? std::string(bytes, size_t(n)) : std::string();
      const size_t at = text.find("Device Minor:");
      if (at == std::string::npos) continue;
      const size_t digits = text.find_first_of("0123456789", at);
      const size_t end = text.find_first_not_of("0123456789", digits);
      if (digits != std::string::npos && minors.count(text.substr(digits, end == std::string::npos ? end : end - digits)))
        cards.insert(e->d_name);
    }
    closedir(all);
  }
  return cards;
}

/* The viewer and the VM share one card: the daemon holds that card open and no other. Any doubt, such as a daemon that also
   holds the monitors' card as Rodolfo's does, is two cards, and the slots come in memory. Only asked when Guesthouse's files do
   not say the VM's card (`vmCard`) */
inline bool oneCard(long daemonPid, const std::string &viewerCard, const std::string &root = "") {
  if (daemonPid <= 0 || viewerCard.empty()) return false;
  const std::set<std::string> cards = cardsOfProcess(daemonPid, root);
  return cards.size() == 1 && *cards.begin() == viewerCard;
}

/* A PCI address as Guesthouse writes it (setup/cards.rs normal_address): lower case, with a four-digit domain, which an
   address without one gets as 0000 */
inline std::string normalPci(std::string text) {
  while (!text.empty() && std::isspace((unsigned char)text.back())) text.pop_back();
  while (!text.empty() && std::isspace((unsigned char)text.front())) text.erase(0, 1);
  for (char &c : text) c = char(std::tolower((unsigned char)c));
  const size_t first = text.find(':');
  if (first == std::string::npos) return text;
  if (text.find(':', first + 1) == std::string::npos) return "0000:" + text;
  const std::string domain = text.substr(0, first);
  if (domain.empty() || domain.size() > 4 || domain.find_first_not_of("0123456789abcdef") != std::string::npos) return text;
  return std::string(4 - domain.size(), '0') + text;
}

inline std::string readSmallFile(const std::string &path, size_t most = 1 << 20) {
  const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
  if (fd < 0) return "";
  std::string text;
  char bytes[4096];
  ssize_t n;
  while (text.size() < most && (n = ::read(fd, bytes, sizeof bytes)) > 0) text.append(bytes, size_t(n));
  ::close(fd);
  return text;
}

/* Guesthouse's data store, as its paths.rs finds it: $GUESTHOUSE_STORE, else the first line of
   $XDG_CONFIG_HOME/guesthouse/store ("~/" being the home folder), else $XDG_DATA_HOME/guesthouse */
inline std::string guesthouseStore() {
  const auto variable = [](const char *name) {
    const char *v = std::getenv(name);
    return std::string(v && *v ? v : "");
  };
  const std::string home = variable("HOME");
  if (!variable("GUESTHOUSE_STORE").empty()) return variable("GUESTHOUSE_STORE");
  const std::string config = variable("XDG_CONFIG_HOME").empty() ? home + "/.config" : variable("XDG_CONFIG_HOME");
  std::string pointer = readSmallFile(config + "/guesthouse/store", 4096);
  pointer = pointer.substr(0, pointer.find('\n'));
  while (!pointer.empty() && std::isspace((unsigned char)pointer.back())) pointer.pop_back();
  while (!pointer.empty() && std::isspace((unsigned char)pointer.front())) pointer.erase(0, 1);
  if (!pointer.empty()) return pointer.rfind("~/", 0) == 0 ? home + pointer.substr(1) : pointer;
  const std::string data = variable("XDG_DATA_HOME").empty() ? home + "/.local/share" : variable("XDG_DATA_HOME");
  return data + "/guesthouse";
}

/* The only NVIDIA display card in this PC (vendor 0x10de, class 0x03...), "" with none or more than one: what Guesthouse's
   setup takes when it wrote down no address. `root` is "" but in the tests */
inline std::string onlyNvidiaCard(const std::string &root = "") {
  const std::string devices = root + "/sys/bus/pci/devices";
  DIR *dir = opendir(devices.c_str());
  if (!dir) return "";
  std::vector<std::string> found;
  while (dirent *e = readdir(dir)) {
    if (e->d_name[0] == '.') continue;
    const std::string folder = devices + "/" + e->d_name;
    std::string vendor = readSmallFile(folder + "/vendor", 64), kind = readSmallFile(folder + "/class", 64);
    if (vendor.rfind("0x10de", 0) == 0 && kind.rfind("0x03", 0) == 0) found.push_back(normalPci(e->d_name));
  }
  closedir(dir);
  return found.size() == 1 ? found[0] : "";
}

/* The card a machine's GPU-PV runs on, as Guesthouse's screen finds it (app-core screen_gpu.rs machine_card): its
   machine.json's amd_gpu, else setup.json's card.pci, else the only NVIDIA card. "" when nothing says; `from` names the source */
inline std::string vmCard(const std::string &machine, std::string *from, const std::string &root = "") {
  if (from) from->clear();
  const std::string store = guesthouseStore();
  const char *machines = std::getenv("GUESTHOUSE_MACHINES");
  const std::string folder = machines && *machines ? std::string(machines) : store + "/machines";
  json::Value doc;
  if (!machine.empty() && machine.find('/') == std::string::npos && machine != "." && machine != ".." &&
      json::parse(readSmallFile(folder + "/" + machine + "/machine.json"), doc) && !doc.text("amd_gpu").empty()) {
    if (from) *from = "machine.json amd_gpu";
    return normalPci(doc.text("amd_gpu"));
  }
  json::Value setup;
  const bool setupRead = json::parse(readSmallFile(store + "/setup/setup.json"), setup);
  const json::Value *card = setupRead ? setup.get("card") : nullptr;
  if (card && card->isObject() && !card->text("pci").empty()) {
    if (from) *from = "setup.json card.pci";
    return normalPci(card->text("pci"));
  }
  const std::string only = onlyNvidiaCard(root);
  if (!only.empty() && from) *from = "the only NVIDIA card";
  return only;
}

/* GUESTHOUSE_MEMORY_FRAMES, as Guesthouse reads it (app-core screen_gpu.rs chosen, trimmed first): "1" frames in memory, "0"
   the VM card's own buffers, whatever the cards are; anything else leaves it to the cards */
enum class Forced { No, Memory, Card };
inline Forced memoryFramesVariable(const char *value) {
  if (!value) return Forced::No;
  std::string text = value;   /* "1 " or "0\n" from an environment file counts, as there */
  while (!text.empty() && std::isspace((unsigned char)text.back())) text.pop_back();
  while (!text.empty() && std::isspace((unsigned char)text.front())) text.erase(0, 1);
  if (text == "1") return Forced::Memory;
  if (text == "0") return Forced::Card;
  return Forced::No;
}

/* What the viewer's hello asks for: slots in memory, or the VM card's own buffers; and why, for the log */
struct SlotChoice {
  bool memory = true;
  std::string why;
};

/* Memory only when the presenting card is not the VM's: Guesthouse's screen asks the same way. `vmCard` "" is not known:
   then `daemonOnViewerCard` (oneCard) decides, and memory when in doubt */
inline SlotChoice chooseSlots(Forced forced, const std::string &viewerCard, const std::string &vm, const std::string &from,
                              bool daemonOnViewerCard) {
  if (forced == Forced::Memory) return {true, "GUESTHOUSE_MEMORY_FRAMES=1 asks for them"};
  if (forced == Forced::Card) return {false, "GUESTHOUSE_MEMORY_FRAMES=0 asks for them"};
  const std::string viewer = normalPci(viewerCard);
  if (viewer.empty()) return {true, "this card does not say its PCI address"};
  if (!vm.empty())
    return normalPci(vm) == viewer ? SlotChoice{false, "the VM runs on this card, " + viewer + " (" + from + ")"}
                                   : SlotChoice{true, "the VM runs on " + normalPci(vm) + " (" + from + ") and the viewer on " + viewer};
  if (daemonOnViewerCard) return {false, "Guesthouse does not say the VM's card, and its daemon holds this card and no other"};
  return {true, "Guesthouse does not say the VM's card (no amd_gpu in machine.json, no card.pci in setup.json)"};
}

/* The rule the viewer follows for machine `machine` (its daemon `daemonPid`), on the card at `viewerCard` */
inline SlotChoice slotRule(const std::string &machine, long daemonPid, const std::string &viewerCard) {
  std::string from;
  const std::string vm = vmCard(machine, &from);
  const Forced forced = memoryFramesVariable(std::getenv("GUESTHOUSE_MEMORY_FRAMES"));
  return chooseSlots(forced, viewerCard, vm, from, forced == Forced::No && vm.empty() && oneCard(daemonPid, viewerCard));
}

/* One slot of a ring. In memory: mapped page-aligned (what VK_EXT_external_memory_host imports), with its sealed file kept
   open (`file`, owned): a udmabuf is made of the file, not of the mapping. `writable`, mapped for writing too, as the daemon's
   own slots allow: this side never writes, but a card may only pin pages it could write. `bytes` is whole pages when the file
   is long enough. A buffer of the VM's card (`dmabuf`, its descriptor, owned): not mapped, for the same card to import
   (src/guesthouse_mirror_vk.h) */
struct SlotMap {
  const uint8_t *base = nullptr;
  uint64_t bytes = 0;
  bool writable = false;
  int dmabuf = -1;
  int file = -1;
  SlotMap(const uint8_t *b, uint64_t n, bool w, int memfd = -1) : base(b), bytes(n), writable(w), file(memfd) {}
  SlotMap(int fd, uint64_t n) : bytes(n), dmabuf(fd) {}
  SlotMap(const SlotMap &) = delete;
  SlotMap &operator=(const SlotMap &) = delete;
  ~SlotMap() {
    if (base) munmap(const_cast<uint8_t *>(base), bytes);
    if (dmabuf >= 0) ::close(dmabuf);
    if (file >= 0) ::close(file);
  }
};

/* The kernel's udmabuf device (include/uapi/linux/udmabuf.h): a dma-buf made of pages of a memfd sealed against shrinking,
   which a card imports as it imports another card's buffer. MEASURED on 14 Dec 2026 (driver 620.85.02): a standalone test at
   04:50 saw NVIDIA refuse every host-pointer import (VK_EXT_external_memory_host) on the RTX 5080 and the RTX 4090, while
   tools/probe_guesthouse_udmabuf.cpp imports the slots that way on the 5080; either way the 5080 imports a udmabuf of a slot's
   memfd as a DMA_BUF buffer, and a 4K copy from it into a device-local image takes 1.15 ms with the card free, so udmabuf is
   tried first. Guesthouse's own screen
   does the same (linux/backend/src/udmabuf.rs there); the request is written here byte by byte, as there */
namespace udmabuf {

constexpr const char *Device = "/dev/udmabuf";
constexpr unsigned long CreateList = 0x40087543;   /* _IOW('u', 0x43, struct udmabuf_create_list): the 8-byte header */
constexpr uint32_t FlagCloexec = 1;
constexpr size_t HeaderBytes = 8, ItemBytes = 24;

/* UDMABUF_CREATE_LIST with one item: flags and count, then the file, four bytes of padding, the offset and the length */
inline std::vector<uint8_t> createListRequest(int memfd, uint64_t offset, uint64_t length) {
  std::vector<uint8_t> request(HeaderBytes + ItemBytes, 0);
  const auto put = [&](size_t at, uint64_t value, int bytes) {
    for (int i = 0; i < bytes; ++i) request[at + size_t(i)] = uint8_t(value >> (8 * i));
  };
  put(0, FlagCloexec, 4), put(4, 1, 4);
  put(HeaderBytes, uint32_t(memfd), 4), put(HeaderBytes + 8, offset, 8), put(HeaderBytes + 16, length, 8);
  return request;
}

/* Why the device cannot be opened, and what lets the user at it */
inline std::string openRefusal(int error) {
  std::string why = std::string(Device) + " cannot be opened (" + std::strerror(error) + ")";
  if (error == EACCES || error == EPERM) why += ", which takes the kvm group or an ACL on it";
  if (error == ENOENT || error == ENODEV) why += ": the udmabuf module is not loaded";
  return why;
}

/* Why the device would not make a dma-buf of `length` bytes */
inline std::string createRefusal(uint64_t length, int error) {
  std::string why = std::string(Device) + " refused " + std::to_string(length) + " bytes (" + std::strerror(error) + ")";
  if (error == E2BIG) why += ", more than its size_limit_mb lets it make";
  if (error == EINVAL) why += ": not whole pages, or the file is not sealed against shrinking";
  return why;
}

/* The device, opened to read and write; -1 with the reason */
inline int open(std::string *why) {
  const int fd = ::open(Device, O_RDWR | O_CLOEXEC);
  if (fd < 0 && why) *why = openRefusal(errno);
  return fd;
}

/* A dma-buf of the first `length` bytes of `memfd` (whole pages), closed on exec; -1 with the reason */
inline int create(int device, int memfd, uint64_t length, std::string *why) {
  std::vector<uint8_t> request = createListRequest(memfd, 0, length);
  int fd;
  do fd = ::ioctl(device, CreateList, request.data());
  while (fd < 0 && errno == EINTR);
  if (fd < 0 && why) *why = createRefusal(length, errno);
  return fd;
}

}  // namespace udmabuf

/* A frame the daemon gave this viewer. Its slot is not written again until it is released */
struct Frame {
  uint32_t generation = 0, slot = 0;
  uint64_t sequence = 0;
  uint32_t width = 0, height = 0, stride = 0, fourcc = 0;
  uint64_t offset = 0;              /* where the picture starts in its slot */
  uint64_t modifier = 0;            /* its layout: rows (0) in memory; a buffer of the card may say otherwise */
  const uint8_t *pixels = nullptr;  /* map->base + offset: BGRX (XR24) or BGRA (AR24) rows, `stride` bytes apart. Null in a dmabuf */
  std::shared_ptr<const SlotMap> map;
  uint64_t arrivedNs = 0;           /* CLOCK_MONOTONIC when it came */
  bool dmabuf() const { return map && map->dmabuf >= 0; }
};

/* The guest's cursor, while Guesthouse's window draws it itself and so leaves it out of the frames */
struct Cursor {
  bool hasShape = false, visible = false;
  std::vector<uint8_t> bgra;   /* straight alpha, `pitch` bytes a row */
  uint32_t width = 0, height = 0, pitch = 0, hotX = 0, hotY = 0, sdrWhiteNits = 0;
  int32_t x = 0, y = 0;        /* the picture's top left corner, in the frame's pixels */
  uint64_t shapes = 0, moves = 0;   /* how many came: a change since the caller looked */
};

/* The part of a `width` x `height` frame the cursor's picture covers, clipped to it. False when none of it is on the frame */
struct Rect {
  uint32_t x = 0, y = 0, w = 0, h = 0;
};
inline bool cursorRect(const Cursor &c, uint32_t width, uint32_t height, Rect *r) {
  if (!c.hasShape || c.width == 0 || c.height == 0 || uint64_t(c.pitch) < uint64_t(c.width) * 4u ||
      c.bgra.size() < uint64_t(c.pitch) * c.height)
    return false;
  const int64_t x0 = std::max<int64_t>(c.x, 0), y0 = std::max<int64_t>(c.y, 0);
  const int64_t x1 = std::min<int64_t>(int64_t(c.x) + c.width, width), y1 = std::min<int64_t>(int64_t(c.y) + c.height, height);
  if (x1 <= x0 || y1 <= y0) return false;
  *r = {uint32_t(x0), uint32_t(y0), uint32_t(x1 - x0), uint32_t(y1 - y0)};
  return true;
}

/* Draws the cursor's picture (straight alpha) over a frame's BGRX or BGRA rows, `stride` bytes apart, where it lies */
inline void drawCursor(const Cursor &c, uint8_t *pixels, uint64_t stride, uint32_t width, uint32_t height) {
  Rect r;
  if (!pixels || !cursorRect(c, width, height, &r)) return;
  for (uint32_t y = 0; y < r.h; ++y) {
    const uint8_t *src = c.bgra.data() + size_t(int64_t(r.y + y) - c.y) * c.pitch + size_t(int64_t(r.x) - c.x) * 4;
    uint8_t *dst = pixels + size_t(r.y + y) * stride + size_t(r.x) * 4;
    for (uint32_t x = 0; x < r.w; ++x, src += 4, dst += 4) {
      const uint32_t a = src[3];
      if (a == 0) continue;
      for (int i = 0; i < 3; ++i) dst[i] = uint8_t((src[i] * a + dst[i] * (255 - a) + 127) / 255);
      dst[3] = uint8_t(a + (dst[3] * (255 - a) + 127) / 255);
    }
  }
}

struct Options {
  bool wantsMemory = true;   /* slots as sealed memfds; without it they may be dmabufs of the VM's card */
  bool acceptDmabuf = false;   /* keep dmabuf slots as they are, for a viewer on the VM's own card; refused otherwise */
  std::vector<uint64_t> modifiers;   /* with acceptDmabuf, the tiled layouts offered for XR24 and AR24 besides rows */
  bool cursor = true;        /* hear of the cursor while the window draws it */
  uint32_t refreshMillihertz = 0, peakNits = 0;   /* reach the guest only while no window is open */
  bool acceptUnsealed = false;   /* the stand-in's pretend buffers are plain memfds: only for tests */
  /* Called once connected, before the hello, with the daemon's process: the place to choose the kind of slots by its card */
  std::function<void(long daemonPid, Options *)> beforeHello;
};

class Source {
 public:
  Source() = default;
  Source(const Source &) = delete;
  Source &operator=(const Source &) = delete;
  ~Source() { close(); }

  /* Connects to `path` and says hello. False, with the reason in `error`, if there is no daemon there or it is someone else's */
  bool open(const std::string &path, const Options &options, std::string *error) {
    close();
    opts_ = options;
    const auto fail = [&](const std::string &why) {
      if (error) *error = why;
      close();
      return false;
    };
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    if (path.size() >= sizeof addr.sun_path) return fail("the socket's path is too long");
    std::memcpy(addr.sun_path, path.c_str(), path.size() + 1);
    fd_ = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    if (fd_ < 0) return fail(std::string("socket: ") + std::strerror(errno));
    if (connect(fd_, (const sockaddr *)&addr, sizeof addr) != 0) return fail(path + ": " + std::strerror(errno));
    ucred peer{};
    socklen_t len = sizeof peer;
    if (getsockopt(fd_, SOL_SOCKET, SO_PEERCRED, &peer, &len) != 0 || peer.uid != getuid())
      return fail("the daemon on " + path + " is not this user's");
    daemonPid_ = peer.pid;
    if (opts_.beforeHello) opts_.beforeHello(long(peer.pid), &opts_);
    ghframes::Hello hello;
    hello.formats = {{ghframes::XR24, ghframes::Linear}, {ghframes::AR24, ghframes::Linear}};
    if (opts_.acceptDmabuf)
      for (uint64_t modifier : opts_.modifiers)
        if (modifier != ghframes::Linear && hello.formats.size() + 2 <= ghframes::MaxFormats)
          hello.formats.insert(hello.formats.end() - 2, {{ghframes::XR24, modifier}, {ghframes::AR24, modifier}});   /* tiled first */
    hello.refreshMillihertz = opts_.refreshMillihertz, hello.peakNits = opts_.peakNits, hello.wantsMemory = opts_.wantsMemory;
    if (!send(ghframes::encodeHello(hello))) return fail(std::string("hello: ") + std::strerror(errno));
    if (opts_.cursor && !send(ghframes::encodeCursorWanted())) return fail(std::string("cursor: ") + std::strerror(errno));
    return true;
  }

  void close() {
    if (fd_ >= 0) ::close(fd_);
    fd_ = -1;
    slots_.clear();
    ring_ = {};
    ringUsable_ = false;
    held_ = false;
    frame_ = {};
    cursor_ = {};
  }
  bool isOpen() const { return fd_ >= 0; }
  int fd() const { return fd_; }
  const Options &options() const { return opts_; }   /* as the hello went, after beforeHello */
  long daemonPid() const { return daemonPid_; }

  /* Reads what has come, without waiting. False once the daemon has gone or broke the protocol (`lastError`): the source is
     closed then, and can be opened again, as a daemon of a machine started again listens on the same path */
  bool pump() {
    for (int i = 0; i < MostMessagesATurn && fd_ >= 0; ++i) {
      const int got = receiveOne();
      if (got < 0) return close(), false;
      if (got == 0) break;
    }
    return fd_ >= 0;
  }

  /* The frame in hand, if there is one */
  bool latest(Frame *out) const {
    if (!held_) return false;
    *out = frame_;
    return true;
  }

  /* Done with this frame: its slot goes back, and the daemon sends the newest frame after it. The same for a frame of an older
     ring, whose slot may be the same memory as one of the new ring's */
  void release(const Frame &f) {
    if (!held_ || f.generation != frame_.generation || f.slot != frame_.slot || f.sequence != frame_.sequence) return;
    held_ = false;
    frame_ = {};
    if (!send(ghframes::encodeRelease({f.generation, f.slot}))) lastError_ = std::string("release: ") + std::strerror(errno);
  }

  const Cursor &cursor() const { return cursor_; }
  /* The ring's slots, mapped: what src/guesthouse_mirror_vk.h imports. Empty while the ring could not be used */
  const std::vector<std::shared_ptr<const SlotMap>> &slots() const { return slots_; }
  bool dmabufRing() const { return !slots_.empty() && slots_[0]->dmabuf >= 0; }   /* the ring's slots are the VM card's buffers */
  uint32_t generation() const { return ring_.generation; }
  uint64_t slotBytes() const { return ring_.size; }

  uint64_t rings() const { return rings_; }
  uint64_t frames() const { return frames_; }
  uint64_t refused() const { return refused_; }   /* frames that were not whole, or of a ring that could not be mapped */
  const std::string &lastError() const { return lastError_; }

 private:
  bool send(const std::vector<uint8_t> &bytes) {
    for (;;) {
      if (::send(fd_, bytes.data(), bytes.size(), MSG_NOSIGNAL | MSG_DONTWAIT) == ssize_t(bytes.size())) return true;
      if (errno != EINTR) return false;
    }
  }

  /* 1 = a message, 0 = nothing more now, -1 = gone */
  int receiveOne() {
    uint8_t bytes[ghframes::MaxPacket];
    alignas(cmsghdr) char control[CMSG_SPACE(sizeof(int) * ghframes::MaxSlots)];
    iovec iov{bytes, sizeof bytes};
    msghdr msg{};
    msg.msg_iov = &iov, msg.msg_iovlen = 1;
    msg.msg_control = control, msg.msg_controllen = sizeof control;
    ssize_t n;
    do n = recvmsg(fd_, &msg, MSG_DONTWAIT | MSG_CMSG_CLOEXEC);
    while (n < 0 && errno == EINTR);
    if (n < 0) {
      if (errno == EAGAIN || errno == EWOULDBLOCK) return 0;
      lastError_ = std::string("recvmsg: ") + std::strerror(errno);
      return -1;
    }
    /* they are ours now, and go with this packet whatever else is wrong with it */
    std::vector<int> fds;
    for (cmsghdr *c = CMSG_FIRSTHDR(&msg); c; c = CMSG_NXTHDR(&msg, c)) {
      if (c->cmsg_level != SOL_SOCKET || c->cmsg_type != SCM_RIGHTS) continue;
      const size_t count = (c->cmsg_len - CMSG_LEN(0)) / sizeof(int);
      for (size_t i = 0; i < count; ++i) {
        int fd;
        std::memcpy(&fd, CMSG_DATA(c) + i * sizeof(int), sizeof fd);
        fds.push_back(fd);
      }
    }
    const int result = handle(bytes, n, msg.msg_flags, fds);
    for (int fd : fds)
      if (fd >= 0) ::close(fd);
    return result;
  }

  int handle(const uint8_t *bytes, ssize_t n, int flags, std::vector<int> &fds) {
    if (n == 0) return lastError_ = "the daemon has gone", -1;
    if (flags & (MSG_TRUNC | MSG_CTRUNC)) return lastError_ = "a message larger than any the protocol has", -1;
    ghframes::Message m;
    const ghframes::Error e = ghframes::decode(bytes, size_t(n), &m);
    if (e == ghframes::Error::OtherVersion) {
      lastError_ = "Guesthouse speaks frame protocol " + std::to_string(m.version) + ", this viewer " + std::to_string(ghframes::Version);
      return -1;
    }
    if (e != ghframes::Error::None) return lastError_ = std::string("the daemon sent ") + ghframes::errorText(e), -1;
    switch (m.kind) {
      case ghframes::KindRing: onRing(m.ring, fds); break;
      case ghframes::KindFrame: onFrame(m.frame); break;
      case ghframes::KindCursorShape: onCursorShape(m.cursorShape, fds); break;
      case ghframes::KindCursorMove: onCursorMove(m.cursorMove); break;
      case ghframes::KindLight: break;   /* only before an HDR frame, which this viewer never asked for */
      default: return lastError_ = "the daemon sent a viewer's message", -1;
    }
    return 1;
  }

  /* A file the ring's buffer can be read from as long as the ring lasts: in memory, and unable to shrink under the mapping.
     `writable`: it can be mapped for writing too (opened so, and not sealed against it), as Guesthouse's slots can */
  bool usable(int fd, uint64_t size, uint64_t *mapBytes, bool *writable) {
    struct stat sb {};
    struct statfs fs {};
    if (fd < 0 || fstat(fd, &sb) != 0 || !S_ISREG(sb.st_mode) || uint64_t(sb.st_size) < size) return false;
    if (fstatfs(fd, &fs) == 0 && long(fs.f_type) == DmaBufMagic) return false;
    const int seals = fcntl(fd, F_GET_SEALS);
    if (!opts_.acceptUnsealed && (seals < 0 || !(seals & F_SEAL_SHRINK))) return false;
    int writeSeals = F_SEAL_WRITE;
#ifdef F_SEAL_FUTURE_WRITE
    writeSeals |= F_SEAL_FUTURE_WRITE;
#endif
    const int mode = fcntl(fd, F_GETFL);
    *writable = mode >= 0 && (mode & O_ACCMODE) == O_RDWR && (seals < 0 || !(seals & writeSeals));
    const uint64_t page = uint64_t(sysconf(_SC_PAGESIZE));
    const uint64_t rounded = (size + page - 1) / page * page;
    *mapBytes = rounded <= uint64_t(sb.st_size) ? rounded : size;
    return true;
  }

  void onRing(const ghframes::Ring &ring, std::vector<int> &fds) {
    /* the frame in hand stays held: its slot may be one of the new ring's too (the guest's display driver keeps its memory), and
       the daemon writes it again only after its release with the old generation */
    slots_.clear();
    ring_ = ring;
    ringUsable_ = false;
    rings_++;
    if (fds.size() != ring.slots || ring.size == 0 || ring.size > MaxSlotBytes) {
      lastError_ = "a ring of " + std::to_string(ring.slots) + " slots came with " + std::to_string(fds.size()) + " buffers";
      return;
    }
    std::vector<std::shared_ptr<const SlotMap>> maps;
    for (int &fd : fds) {
      struct statfs fs {};
      if (fd >= 0 && fstatfs(fd, &fs) == 0 && long(fs.f_type) == DmaBufMagic) {
        const off_t length = lseek(fd, 0, SEEK_END);   /* a dmabuf says its size this way */
        if (!opts_.acceptDmabuf || length < 0 || uint64_t(length) < ring.size) {
          lastError_ = opts_.acceptDmabuf ? "a slot is a buffer of the VM's card shorter than the ring says"
                                          : "a slot is a buffer of the VM's card, which this viewer does not take";
          return;
        }
        maps.push_back(std::make_shared<const SlotMap>(fd, uint64_t(length)));
        fd = -1;   /* the slot owns it now */
        continue;
      }
      uint64_t bytes = 0;
      bool writable = false;
      if (!usable(fd, ring.size, &bytes, &writable)) {
        lastError_ = opts_.wantsMemory ? "a slot is not a sealed file in memory as long as the ring says"
                                       : "a slot is a buffer of the VM's card, which this viewer does not map";
        return;
      }
      void *m = writable ? mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0) : MAP_FAILED;
      if (m == MAP_FAILED) writable = false, m = mmap(nullptr, bytes, PROT_READ, MAP_SHARED, fd, 0);
      if (m == MAP_FAILED) {
        lastError_ = std::string("mmap: ") + std::strerror(errno);
        return;
      }
      maps.push_back(std::make_shared<const SlotMap>((const uint8_t *)m, bytes, writable, fd));
      fd = -1;   /* the slot keeps its file, for a udmabuf of it (src/guesthouse_mirror_vk.h) */
    }
    slots_ = std::move(maps);
    ringUsable_ = true;
  }

  void onFrame(const ghframes::Frame &f) {
    const ghframes::Descriptor &d = f.descriptor;
    if (f.generation != ring_.generation) {   /* sent before the new ring: given back unread, as it may be the new ring's memory */
      send(ghframes::encodeRelease({f.generation, f.slot}));
      return;
    }
    /* rows only in memory; a buffer of the card in any layout its card can import (src/guesthouse_mirror_vk.h decides) */
    const bool whole = ringUsable_ && f.slot < slots_.size() && d.fits(ring_.size) &&
                       (d.format.modifier == ghframes::Linear || slots_[f.slot]->dmabuf >= 0) &&
                       (d.format.fourcc == ghframes::XR24 || d.format.fourcc == ghframes::AR24);
    if (!whole) {
      refused_++;
      send(ghframes::encodeRelease({f.generation, f.slot}));   /* or the daemon would wait for it, and send no other */
      return;
    }
    if (held_) send(ghframes::encodeRelease({frame_.generation, frame_.slot}));   /* the daemon sends one at a time; just in case */
    frame_ = {};
    frame_.generation = f.generation, frame_.slot = f.slot, frame_.sequence = f.sequence;
    frame_.width = d.width, frame_.height = d.height, frame_.stride = d.stride, frame_.fourcc = d.format.fourcc;
    frame_.offset = d.offset, frame_.modifier = d.format.modifier;
    frame_.map = slots_[f.slot];
    frame_.pixels = frame_.map->base ? frame_.map->base + d.offset : nullptr;
    frame_.arrivedNs = nowNs();
    held_ = true;
    frames_++;
  }

  void onCursorShape(const ghframes::CursorShape &s, std::vector<int> &fds) {
    if (fds.size() != 1 || !s.fits() || s.size > MaxCursorBytes) return;
    struct stat sb {};
    const int seals = fcntl(fds[0], F_GET_SEALS);
    if (fstat(fds[0], &sb) != 0 || !S_ISREG(sb.st_mode) || uint64_t(sb.st_size) < s.size) return;
    if (!opts_.acceptUnsealed && (seals < 0 || !(seals & F_SEAL_SHRINK))) return;
    std::vector<uint8_t> pixels(s.size);
    size_t done = 0;
    while (done < pixels.size()) {
      const ssize_t got = pread(fds[0], pixels.data() + done, pixels.size() - done, off_t(done));
      if (got <= 0) return;
      done += size_t(got);
    }
    cursor_.bgra = std::move(pixels);
    cursor_.width = s.width, cursor_.height = s.height, cursor_.pitch = s.pitch, cursor_.hotX = s.hotX, cursor_.hotY = s.hotY;
    cursor_.hasShape = true;
    cursor_.shapes++;
  }

  void onCursorMove(const ghframes::CursorMove &m) {
    cursor_.x = m.x, cursor_.y = m.y, cursor_.visible = m.visible, cursor_.sdrWhiteNits = m.sdrWhiteNits;
    cursor_.moves++;
  }

  int fd_ = -1;
  long daemonPid_ = 0;
  Options opts_;
  ghframes::Ring ring_{};
  std::vector<std::shared_ptr<const SlotMap>> slots_;
  bool ringUsable_ = false;
  bool held_ = false;
  Frame frame_;
  Cursor cursor_;
  uint64_t rings_ = 0, frames_ = 0, refused_ = 0;
  std::string lastError_;
};

}  // namespace ghmirror
