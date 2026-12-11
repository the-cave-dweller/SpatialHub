/* prueba_pantallas.cpp — the displays and their class (src/pantallas.h), with handmade EDIDs and a fake /sys/class/drm; and the
   table of monitors (src/supported_monitors.h): that the Odyssey is recognised exactly as in 1.63, before there was a table, and
   that nothing of a candidate's is used until it is asked for.
   g++ -std=c++17 -O1 -Isrc tools/prueba_pantallas.cpp src/linux/lens_puerto.cpp src/linux/ircam.cpp src/util.cpp -o /tmp/pantallas
   /tmp/pantallas [TEST_FOLDER]      (without the folder, what needs fake sysfs trees is skipped)
   /tmp/pantallas --here             (what this computer has, as 1.63 found it and as the table does; it only reads /sys) */
#include "pantallas.h"
#include "puerto3d.h"
#include "ircam.h"
#include "lens.h"
#include "util.h"
#include "weave.h"

#include <cstdio>
#include <map>
#include <regex>
#include <set>

static int fallos = 0;
#define MIRA(c, que)                                         \
  do {                                                       \
    const bool bien_ = (c);                                  \
    if (!bien_) ++fallos;                                    \
    std::printf("%s  %s\n", bien_ ? "bien " : "MAL  ", que); \
  } while (0)

/* a 128-byte EDID with that manufacturer, that name and that resolution */
static std::string edid(const char *fab, const char *nombre, int ancho, int alto) {
  std::string e(128, '\0');
  const unsigned m = (unsigned)((fab[0] - 64) << 10 | (fab[1] - 64) << 5 | (fab[2] - 64));
  e[8] = (char)(m >> 8), e[9] = (char)(m & 255);
  unsigned char *d = (unsigned char *)&e[54];   /* the timing descriptor */
  d[0] = 1, d[1] = 1;
  d[2] = (unsigned char)(ancho & 255), d[4] = (unsigned char)((ancho >> 8) << 4);
  d[5] = (unsigned char)(alto & 255), d[7] = (unsigned char)((alto >> 8) << 4);
  unsigned char *n = (unsigned char *)&e[72];   /* the name */
  n[3] = 0xFC;
  std::string t = nombre;
  t += '\n';
  while (t.size() < 13) t += ' ';
  for (int i = 0; i < 13; i++) n[5 + i] = (unsigned char)t[(size_t)i];
  return e;
}

static void gameDisplaySelection() {
  using namespace pantallas;

  std::string odysseyEdid = edid("SAM", "Odyssey G90XF", 3840, 2160);
  odysseyEdid[10] = 0x60;
  odysseyEdid[11] = 0x78;
  odysseyEdid[12] = 5;
  std::string crtEdid = edid("SUN", "X7149A", 1600, 1200);
  crtEdid[12] = 6;

  const Pantalla odyssey = deEdid("DP-4", odysseyEdid);
  const Pantalla crt = deEdid("DP-7", crtEdid);
  const std::vector<Pantalla> original = {odyssey, crt};
  const std::vector<Pantalla> swapped = {deEdid("DP-4", crtEdid), deEdid("DP-7", odysseyEdid)};
  const std::string odysseyIdentity = gameDisplayIdentity("DP-4", original);
  const std::string crtIdentity = gameDisplayIdentity("DP-7", original);
  MIRA(odysseyIdentity == "DP-4|SAM-7860-00000005" && crtIdentity == "DP-7|SUN-0000-00000006",
       "game displays store the original connector and EDID key");
  {
    bool known = true;
    MIRA(is3D("DP-4", original) && !is3D("DP-7", original) && !is3D("HDMI-A-1", original),
         "only the confirmed 3D output answers as 3D");
    is3D("DP-9", original, &known);
    MIRA(!known && !is3D("DP-9", original), "an output the kernel did not list is not assumed to be 3D");
  }
  MIRA(resolveGameDisplay("DP-4", odysseyIdentity, original) == "DP-4" &&
           resolveGameDisplay("DP-4", odysseyIdentity, swapped) == "DP-7" &&
           resolveGameDisplay("DP-7", crtIdentity, swapped) == "DP-4",
       "game display selection follows the Odyssey and CRT when their ports are swapped");
  MIRA(resolveHubDisplay("DP-4", "DP-7", {}, swapped, {"DP-7", "DP-4", "DP-4"}) == "DP-7",
       "the hub opens over Full 3D on the Odyssey after it moves away from the configured connector");
  MIRA(resolveHubDisplay("DP-7", "DP-7", {}, swapped, {"DP-4", "DP-7", "DP-7"}) == "DP-4",
       "the hub also follows a live viewer on the other output instead of using a fixed monitor index");
  MIRA(resolveHubDisplay("DP-4", "DP-4", {}, swapped, {"DP-9", "DP-7", "DP-4"}) == "DP-7" &&
           resolveGameDisplay("DP-4", {}, swapped) == "DP-4",
       "a missing runtime output falls back to the viewer while the saved game destination stays on the CRT");
  MIRA(resolveHubDisplay("DP-4", "DP-4", odysseyIdentity, swapped, {}) == "DP-7",
       "without a viewer, the hub follows the saved display identity");
  MIRA(resolveHubDisplay("DP-4", "DP-9", {}, swapped, {"DP-10"}) == "DP-4" &&
           resolveHubDisplay("DP-4", "", {}, {}, {"DP-7"}) == "DP-7",
       "the hub keeps its fallback on disconnection and can still pass a live hint to Wayland without a DRM inventory");

  std::string alternateEdid = odysseyEdid;
  alternateEdid[10] = 0x61;
  const Pantalla alternate = deEdid("DP-9", alternateEdid);
  alternateEdid[12] = 6;
  const Pantalla otherOdyssey = deEdid("DP-4", alternateEdid);
  const std::string alternateIdentity = gameDisplayIdentity("DP-9", {alternate});
  MIRA(alternateIdentity == "DP-9|SAM-7861-00000005" &&
           resolveGameDisplay("DP-4", odysseyIdentity, {otherOdyssey, alternate}) == "DP-9" &&
           resolveGameDisplay("DP-9", alternateIdentity, {odyssey}) == "DP-4" &&
           keyOf("DP-9", {alternate}) != keyOf("DP-4", {odyssey}),
       "a G90XF game destination follows its serial across either product code and port");
  std::string unrelatedEdid = edid("SAM", "Odyssey G7", 2560, 1440);
  std::copy_n(alternate.edid.begin() + 10, 6, unrelatedEdid.begin() + 10);
  MIRA(resolveGameDisplay("DP-4", odysseyIdentity, {deEdid("DP-4", unrelatedEdid), otherOdyssey}).empty(),
       "a different model with the same serial and a G90XF with a different serial are both excluded");
  const std::vector<Pantalla> alternateCollision = {odyssey, alternate, deEdid("HDMI-A-1", alternate.edid)};
  MIRA(resolveGameDisplay("DP-4", odysseyIdentity, alternateCollision).empty() &&
           resolveGameDisplay("DP-9", alternateIdentity, alternateCollision).empty() &&
           gameDisplayIdentity("DP-4", alternateCollision).empty(),
       "duplicate G90XF serials across product codes leave a portable game identity unresolved");

  MIRA(resolveGameDisplay("DP-4", odysseyIdentity, {swapped.front()}).empty() &&
           resolveGameDisplay("DP-4", odysseyIdentity, {}).empty(),
       "a disconnected game display leaves the saved identity unresolved");
  MIRA(resolveGameDisplay("DP-4", {}, swapped) == "DP-4" && resolveGameDisplay("DP-9", {}, swapped) == "DP-9",
       "older game configurations keep their configured connector");
  MIRA(resolveGameDisplay("HDMI-A-1", odysseyIdentity, swapped) == "HDMI-A-1" &&
           resolveGameDisplay("", odysseyIdentity, swapped).empty(),
       "changing or clearing the configured connector overrides a stale identity");
  for (const char *malformed : {"SAM-7860-00000005", "DP-4|", "DP-4|bad", "DP-4|SAM-7860-0000000z",
                               "DP-4|SAM-7860-00000005|extra", "DP-4|SAM-7860-00000005-DP-7"}) {
    MIRA(resolveGameDisplay("DP-4", malformed, swapped) == "DP-4", "a malformed identity keeps the configured connector");
  }

  const std::vector<Pantalla> duplicateSerial = {odyssey, deEdid("DP-9", odysseyEdid)};
  MIRA(resolveGameDisplay("DP-4", odysseyIdentity, duplicateSerial).empty(),
       "a previously unique serial becomes unresolved when duplicated");
  const std::string boundDuplicate = gameDisplayIdentity("DP-4", duplicateSerial);
  MIRA(boundDuplicate == "DP-4|SAM-7860-00000005-DP-4" &&
           resolveGameDisplay("DP-4", boundDuplicate, duplicateSerial) == "DP-4" &&
           resolveGameDisplay("DP-4", boundDuplicate, {duplicateSerial.back()}).empty(),
       "a duplicated serial can only be saved for its exact connector");
  const std::vector<Pantalla> duplicateConnector = {swapped.back(), crt};
  MIRA(gameDisplayIdentity("DP-7", duplicateConnector).empty() &&
           resolveGameDisplay("DP-4", odysseyIdentity, duplicateConnector).empty(),
       "a connector shared by multiple cards cannot be saved or resolved");

  for (const char serialByte : {char(0), char(1)}) {
    std::fill_n(crtEdid.begin() + 12, 4, serialByte);
    const Pantalla serialless = deEdid("DP-7", crtEdid);
    const std::string bound = gameDisplayIdentity("DP-7", {serialless});
    MIRA(bound == "DP-7|" + keyOf("DP-7", {serialless}) &&
             resolveGameDisplay("DP-7", bound, {serialless}) == "DP-7" &&
             resolveGameDisplay("DP-7", bound, {deEdid("DP-4", crtEdid), swapped.back()}).empty(),
         "zero and placeholder serials stay bound to their original connector and EDID key");
  }

  MIRA(gameDisplayIdentity("DP-9", original).empty() &&
           gameDisplayIdentity("DP-4", {deEdid("DP-4", "")}).empty(),
       "an absent connector or missing EDID yields no game display identity");
  MIRA(resolveGameDisplay("DP-4", odysseyIdentity, {deEdid("DP-4", "")}).empty(),
       "a connector without EDID cannot match a saved identity");
}

static void wallpaperAliases() {
  using namespace pantallas;
  auto display = [](const char *connector, unsigned product, unsigned serial, const char *model = "Odyssey G90XF") {
    std::string bytes = edid("SAM", model, 3840, 2160);
    bytes[10] = char(product & 0xff);
    bytes[11] = char(product >> 8);
    for (int i = 0; i < 4; ++i) bytes[12 + i] = char((serial >> (8 * i)) & 0xff);
    return deEdid(connector, bytes);
  };
  auto aliasFor = [](const std::string &connector, const std::vector<Pantalla> &displays) {
    return wallpaperAliasOf(connector, keyOf(connector, displays), displays);
  };
  const auto first = display("DP-4", 0x7860, 5);
  const auto second = display("DP-9", 0x7861, 5);
  MIRA(aliasFor("DP-4", {first}) == "SAM-7861-00000005" && aliasFor("DP-9", {second}) == "SAM-7860-00000005" &&
           keyOf("DP-4", {first}) == "SAM-7860-00000005",
       "wallpaper recognizes the two G90XF IDs in either direction without changing its exact key");
  MIRA(aliasFor("DP-4", {first, second}).empty() && aliasFor("DP-9", {first, second}).empty() &&
           aliasFor("DP-4", {first, deEdid("DP-8", first.edid)}).empty() &&
           aliasFor("DP-4", {first, deEdid("DP-4", second.edid)}).empty(),
       "simultaneous aliases, duplicated EDIDs and duplicated connector names stay out of alias lookup");
  const auto other = display("DP-9", 0x7861, 5, "Odyssey G7");
  MIRA(aliasFor("DP-9", {other}).empty() && aliasFor("DP-4", {first, other}).empty() &&
           aliasFor("DP-4", {display("DP-4", 0x7060, 5)}).empty() &&
           aliasFor("DP-4", {first, display("DP-9", 0x7861, 6)}) == "SAM-7861-00000005",
       "matching a serial alone cannot alias a different model, product or physical unit");
  for (const unsigned serial : {0u, 0x01010101u}) {
    MIRA(aliasFor("DP-4", {display("DP-4", 0x7860, serial)}).empty(), "an absent or placeholder serial cannot be aliased");
  }
  const std::vector<Pantalla> noEdid{deEdid("DP-4", "")};
  MIRA(keyOf("DP-4", noEdid) == "DP-4" && aliasFor("DP-4", noEdid).empty(), "an output without EDID keeps its connector key");
}

/* ---- as 1.63 did it, without a table: the reference the Odyssey is compared with ---- */
namespace before163 {
namespace fs = std::filesystem;

static pantallas::Clase clasifica(const std::string &fabricante, const std::string &nombre) {
  using namespace pantallas;
  const std::string f = minusculas(fabricante), n = minusculas(nombre);
  auto tiene = [&](const char *t) { return n.find(t) != std::string::npos; };
  if (tiene("g90xf") || (f == "sam" && tiene("odyssey") && tiene("3d"))) return Con3D;
  if (tiene("spatiallabs") || tiene("asv15") || tiene("asv27") || tiene("psv27")) return Candidata;
  if (tiene("elf-sr")) return Candidata;
  return Normal;
}

static bool esPanelOdyssey(const std::string &nombre, const std::string &modelo) {
  const std::string n = pantallas::minusculas(nombre), d = pantallas::minusculas(modelo);
  for (const char *aguja : {"odyssey", "syncmaster", "g90xf", "g90xc", "g90"})
    if (d.find(aguja) != std::string::npos || n.find(aguja) != std::string::npos) return true;
  return false;
}

/* the node of /sys/class/... whose USB device is that one (the loop lens_puerto.cpp and ircam.cpp had) */
static std::vector<std::string> nodesOf(const std::string &root, const char *prefix, const char *vid0, const char *pid0) {
  std::vector<std::string> out, names;
  std::error_code ec;
  for (const auto &e : fs::directory_iterator(root, ec)) names.push_back(e.path().filename().string());
  std::sort(names.begin(), names.end());
  for (const std::string &n : names) {
    if (n.rfind(prefix, 0) != 0) continue;
    std::error_code ec2;
    fs::path dev = fs::canonical(fs::path(root) / n / "device", ec2);
    for (int depth = 0; depth < 8 && dev != fs::path("/"); depth++, dev = dev.parent_path()) {
      std::string vid, pid;
      if (!readSmallFile((dev / "idVendor").string(), vid) || !readSmallFile((dev / "idProduct").string(), pid)) continue;
      if (strLower(strTrim(vid)) == vid0 && strLower(strTrim(pid)) == pid0) {
        out.push_back("/dev/" + n);
        break;
      }
    }
  }
  return out;
}
static std::string lensPort(const std::string &root) {
  const std::vector<std::string> v = nodesOf(root, "ttyACM", "354b", "0116");
  return v.empty() ? std::string() : v.front();
}
static std::vector<std::string> cameras(const std::string &root) { return nodesOf(root, "", "04e8", "20d7"); }
}  // namespace before163

/* a fake /sys/class folder: each node hangs from the interface of a USB device, which hangs from a hub */
struct Node {
  const char *name, *vid, *pid;
};
static std::string fakeSys(const std::string &root, const std::vector<Node> &nodes) {
  namespace fs = std::filesystem;
  fs::remove_all(root);
  fs::create_directories(root + "/class");
  int k = 0;
  for (const Node &n : nodes) {
    const std::string hub = root + "/devices/usb1/1-" + std::to_string(++k), dev = hub + "/1-" + std::to_string(k) + ".4", itf = dev + "/i1.0";
    fs::create_directories(itf);
    std::ofstream(hub + "/idVendor") << "05e3\n", std::ofstream(hub + "/idProduct") << "0610\n";
    std::ofstream(dev + "/idVendor") << n.vid << "\n", std::ofstream(dev + "/idProduct") << n.pid << "\n";
    fs::create_directories(root + "/class/" + n.name);
    fs::create_directory_symlink(fs::absolute(itf), root + "/class/" + n.name + "/device");
  }
  return root + "/class";
}

static void askTrial(bool on) {
  if (on) ::setenv("ODYSSEYVK_PROBAR_3D", "1", 1);
  else ::unsetenv("ODYSSEYVK_PROBAR_3D");
}

/* 1. the Odyssey, as in 1.63 */
static void odysseyAsBefore() {
  using namespace pantallas;
  const char *makers[] = {"SAM", "sam", "ACR", "ICD", "GSM", "SNY", "SUN", ""};
  const char *names[] = {"Odyssey G90XF", "odyssey g90xf", "G90XF", "Odyssey 3D", "3D Odyssey", "Odyssey G7", "Odyssey G90XC", "SyncMaster", "S27DG900",
                           "SpatialLabs View", "SpatialLabs View 27", "ASV15-1B", "ASV27-2P", "PSV27-2", "ELF-SR1", "ELF-SR2", "X7149A", "LG ULTRAGEAR", ""};
  const int products[] = {-1, 0x0000, 0x0001, 0x0002, 0x0003, 0x0004, 0x2708, 0x7860, 0x7861};
  int seen = 0, changed = 0, odyssey = 0, toCandidate = 0, wrong = 0;
  for (const char *f : makers)
    for (const char *n : names)
      for (int p : products) {
        const Clase a = before163::clasifica(f, n), b = clasifica(f, n, p);
        const std::string mk = minusculas(f);
        const bool acerCode = (mk == "acr" && p >= 0 && p <= 3) || (mk == "icd" && p == 0x2708);
        seen++;
        if (a == Con3D) odyssey++;
        if (a == b) continue;
        changed++;
        if (a == Normal && b == Candidata && acerCode) toCandidate++;
        else wrong++;
      }
  std::printf("      %d combinations, %d of Con3D, %d change\n", seen, odyssey, changed);
  MIRA(wrong == 0 && odyssey > 0 && toCandidate == changed && toCandidate > 0, "the only ones that change class are the Acer codes, from normal to candidate");
  MIRA(clasifica("SAM", "Odyssey G90XF", 0x7860) == Con3D && clasifica("SAM", "Odyssey G90XF", 0x7861) == Con3D, "the G90XF, with its two product codes");
  MIRA(clasifica("SAM", "", 0x7861) == Normal, "and its code without the name is not enough, as before");

  bool same = true;
  for (const char *n : {"DP-4", "HDMI-A-1", "eDP-1", "odyssey", ""})
    for (const char *d : {"Odyssey G90XF/ABCD123456", "SyncMaster", "G90XC", "X7149A", "PSV27-2", "SpatialLabs View 27", "ASV27-2P", "LG ULTRAGEAR", ""})
      if (before163::esPanelOdyssey(n, d) != (supported::outputNamed(d) || supported::outputNamed(n))) same = false;
  MIRA(same, "the output the card goes to (overlay.cpp and panel.cpp) is recognised the same");
  MIRA(supported::nativeSize(3840, 2160) && !supported::nativeSize(2560, 1440) && !supported::nativeSize(3840, 1600), "the native mode is still 3840x2160");

  const supported::Monitor &m = supported::standard();
  MIRA(m.confirmed && m.lens.text() == "354b:0116" && m.cameras.size() == 1 && m.cameras[0].text() == "04e8:20d7" && m.scaler && m.correctionMaps &&
           m.w == 3840 && m.h == 2160 && m.edidText && std::string(m.edidText) == "G90XF",
       "the first row: the Odyssey's board, camera, scaler and size");
  const LensField f;
  MIRA(f.kx == 0.5539569287 && f.ky == 0.1602504205 && f.c00[0] == 0.79846875 && f.c00[1] == 0.9830390625 && f.c00[2] == 1.167609375 &&
           f.pxPcm == 0.01554 && f.slant == 0.2892290216 && f.ezEffRef == 86.45655881 && f.optZ == 65.11129 && f.fxOverFy == 5.30512527,
       "the eight numbers of its weave, 1.63's to the bit");
  const LensField g = lensOfThisUnit(), h = lensFieldOf(m);
  MIRA(g.kx == f.kx && g.pxPcm == f.pxPcm && g.fxOverFy == f.fxOverFy && g.ezEffRef == f.ezEffRef && h.ky == f.ky && h.c00[2] == f.c00[2],
       "lensOfThisUnit without `lente`: the same");
  ::setenv("ODYSSEYVK_LENTE", "5,42 0,289 0,226 1,52", 1);
  const LensField l = lensOfThisUnit();
  ::unsetenv("ODYSSEYVK_LENTE");
  MIRA(l.kx == 3.0 / 5.42 && l.ky == l.kx * 0.289 && l.slant == 0.289 && l.fxOverFy == 0.226 / (1.52 * 5.42 / 3.0 * 0.01554) &&
           l.ezEffRef == 65.11129 / std::sqrt(1.0 - 1.0 / (1.52 * 1.52)) && l.c00[1] == f.c00[1],
       "and with `lente = ...`, the same sums");
  MIRA(supported::lensIds() == "354b:0116" && supported::cameraIds() == "04e8:20d7", "without a trial, only the Odyssey's is looked for");
}

/* 2. the candidate: normal until it is asked for */
static void theCandidate() {
  using namespace pantallas;
  const supported::Monitor &acer = supported::all()[1];
  std::set<std::string> cameras;
  for (const supported::UsbId &c : acer.cameras) cameras.insert(c.text());
  MIRA(!acer.confirmed && acer.lens.text() == "354b:0118" && cameras == std::set<std::string>({"04f2:b70c", "04f2:b779", "04f2:b7f4"}) && !acer.scaler &&
           !acer.lensMeasured && !acer.correctionMaps && acer.pxPcm > 0.0,
       "the Acer row: its ids, without scaler, measured lens or maps");
  bool codes = true;
  for (int p = 0; p <= 3; p++) codes = codes && supported::byEdid("ACR", "", p) == &acer && clasifica("ACR", "", p) == Candidata;
  MIRA(codes && supported::byEdid("ICD", "", 0x2708) == &acer, "ACR0000 to ACR0003 and ICD2708: a candidate");
  MIRA(!supported::byEdid("ACR", "", 4) && !supported::byEdid("ACR", "XB273K", 0x0712) && !supported::byEdid("ICD", "", 0x2709) && !supported::byEdid("GSM", "", 1) &&
           !supported::byEdid("ACR", ""),
       "another Acer monitor, another code, or not knowing it: no");
  MIRA(supported::byEdid("ACR", "PSV27-2") == &acer && clasifica("ACR", "ASV15-1B") == Candidata && !supported::byEdid("ACR", "ASV15-1B") &&
           !supported::byEdid("ACR", "SpatialLabs View"),
       "the PSV27-2 has a row; the 15.6\" one (another pixel) is a candidate without a row");
  bool unique = true;
  std::set<std::string> ids;
  for (const supported::Monitor &m : supported::all()) {
    unique = unique && ids.insert(m.lens.text()).second && !supported::neverALens(m.lens.text()) && supported::byLens(m.lens.text()) == &m;
    for (const supported::UsbId &c : m.cameras) unique = unique && ids.insert(c.text()).second && supported::byCamera(c.text()) == &m;
  }
  MIRA(unique, "no id twice, and no generic one among the boards");
  MIRA(supported::neverALens("04d8:eb50") && !supported::byLens("04d8:eb50"), "04d8:eb50 is nobody's lens");

  const char *alone = "DP-1|ACR||3840x2160|0002;HDMI-A-1|GSM|LG ULTRAGEAR|3840x2160";
  ::setenv("ODYSSEYVK_PANTALLAS_PRUEBA", alone, 1);
  {
    const std::vector<Pantalla> v = lista();
    MIRA(v.size() == 2 && v[0].clase == Candidata && !v[0].trial && v[0].row == &acer && !hay3D(v) && candidateOf(v) == &v[0], "without asking: a candidate, without 3D");
    MIRA(monitorOf("DP-1") == &supported::standard() && trialConnector().empty() && !supported::usable(acer) && !supported::outputNamed("PSV27-2"),
         "and nothing of its own is used: neither output, row nor name");
  }
  askTrial(true);
  {
    const std::vector<Pantalla> v = lista();
    MIRA(v[0].clase == Con3D && v[0].trial && v[1].clase == Normal && hay3D(v), "with `probar_3d`: treated as a 3D one, and the other display is not");
    MIRA(monitorOf("DP-1") == &acer && monitorOf("") == &acer && trialConnector() == "DP-1" && supported::outputNamed("PSV27-2"), "and its row is the session's");
    MIRA(lensOfThisUnit(nullptr, acer).pxPcm == acer.pxPcm && lensOfThisUnit(nullptr, acer).kx == LensField{}.kx, "its weave: its pixel and, to start from, the Odyssey's lens");
    MIRA(supported::lensIds() == "354b:0116, 354b:0118", "and its board is looked for too");
  }
  ::setenv("ODYSSEYVK_SIN_3D", "1", 1);
  {
    const std::vector<Pantalla> v = lista();
    MIRA(v[0].clase == Candidata && v[0].forzada && !v[0].trial && !hay3D(v) && trialConnector().empty(), "«Monitor 3D sin soporte» rules over the trial");
  }
  ::unsetenv("ODYSSEYVK_SIN_3D");
  ::setenv("ODYSSEYVK_PANTALLAS_PRUEBA", "DP-1|ACR||3840x2160|0002;DP-4|SAM|Odyssey G90XF|3840x2160", 1);
  MIRA(monitorOf("DP-4") == &supported::standard() && monitorOf("DP-1") == &acer && monitorOf("DP-9") == &supported::standard() && trialConnector().empty(),
       "with both: each output its row, and not knowing which, the confirmed one");
  ::setenv("ODYSSEYVK_PANTALLAS_PRUEBA", "DP-1|SNY|ELF-SR2|3840x2160;DP-2|ACR|ASV15-1B|3840x2160", 1);
  MIRA(!hay3D(lista()) && trialConnector().empty() && !candidateOf(lista()), "the trial does not count for the candidates without a row (Sony, the 15.6\" one)");
  ::unsetenv("ODYSSEYVK_PANTALLAS_PRUEBA");
  askTrial(false);

  std::string e = edid("ACR", "", 3840, 2160);
  auto setWidth = [&](int mm) { e[54 + 12] = (char)(mm & 255), e[54 + 14] = (char)((mm >> 8) << 4); };
  setWidth(597);
  MIRA(deEdid("DP-1", e).row == &acer && !pitchMismatch(deEdid("DP-1", e)), "the EDID's size goes with the row's pixel (27\")");
  setWidth(345);
  MIRA(pitchMismatch(deEdid("DP-1", e)), "a 15.6\" one with the same code: it is said that it does not");
  {
    const Pantalla p = deEdid("DP-1", e);
    const std::string t = puerto3d::cuerpo(p, {}, {}, "");
    MIRA(t.find("Acer SpatialLabs 27, candidato") != std::string::npos && t.find("no cuadran") != std::string::npos, "the report to port the 3D tells it");
    MIRA(puerto3d::cuerpo(deEdid("DP-4", edid("SAM", "Odyssey G90XF", 3840, 2160)), {}, {}, "").find("candidato") == std::string::npos, "and the Odyssey's does not change");
  }
}

/* 3. the devices, in fake sysfs trees */
static void theDevices(const std::string &folder) {
  const std::vector<std::pair<const char *, std::vector<Node>>> cases = {
      {"nothing", {}},
      {"the Odyssey", {{"ttyACM0", "354b", "0116"}, {"video0", "04e8", "20d7"}, {"video1", "04e8", "20d7"}}},
      {"the Odyssey in capitals", {{"ttyACM3", "354B", "0116"}, {"video2", "04E8", "20D7"}}},
      {"another serial device and a webcam", {{"ttyACM0", "2341", "0043"}, {"ttyUSB0", "354b", "0116"}, {"video0", "046d", "0825"}}},
      {"the Acer alone", {{"ttyACM0", "354b", "0118"}, {"video0", "04f2", "b779"}}},
      {"the Acer and the Odyssey", {{"ttyACM0", "354b", "0118"}, {"ttyACM1", "354b", "0116"}, {"video0", "04f2", "b70c"}, {"video1", "04e8", "20d7"}}},
      {"a generic Microchip", {{"ttyACM0", "04d8", "eb50"}}},
  };
  bool same = true;
  for (const auto &c : cases) {
    const std::string cl = fakeSys(folder + "/usb", c.second);
    if (Lens::findPort(cl) != before163::lensPort(cl) || IrCam::findDevices(cl) != before163::cameras(cl)) {
      same = false;
      std::printf("      different with %s\n", c.first);
    }
  }
  MIRA(same, "without asking, the board and the camera found are 1.63's in the seven cases");
  const supported::Monitor &acer = supported::all()[1];
  {
    const std::string cl = fakeSys(folder + "/usb", cases[4].second);
    const supported::Monitor *before = nullptr;
    MIRA(Lens::findPort(cl).empty() && IrCam::findDevices(cl).empty(), "the Acer alone: neither its board nor its camera is used");
    MIRA(Lens::findAnyPort(&before, cl) == "/dev/ttyACM0" && before == &acer, "its board can be looked at (doctor, ctl lens info)");
    askTrial(true);
    MIRA(Lens::findPort(cl) == "/dev/ttyACM0" && IrCam::findDevices(cl) == std::vector<std::string>{"/dev/video0"}, "and with `probar_3d` they are used");
    askTrial(false);
  }
  {
    const std::string cl = fakeSys(folder + "/usb", cases[5].second);
    askTrial(true);
    MIRA(Lens::findPort(cl) == "/dev/ttyACM1" && Lens::findPort(acer, cl) == "/dev/ttyACM0" &&
             IrCam::findDevices(cl) == (std::vector<std::string>{"/dev/video1", "/dev/video0"}),
         "with both and on trial: the Odyssey first, and each one's board by its row");
    askTrial(false);
  }
  {
    const std::string cl = fakeSys(folder + "/usb", cases[6].second);
    askTrial(true);
    MIRA(Lens::findPort(cl).empty() && Lens::findAnyPort(nullptr, cl).empty() && supported::neverALens(Lens::usbOf("/dev/ttyACM0", cl)),
         "the generic Microchip is not a lens, not even on trial");
    askTrial(false);
  }
  {   /* the report names the generic id, and says what it is */
    namespace fs = std::filesystem;
    const std::string r = folder + "/bus";
    fs::remove_all(r);
    fs::create_directories(r + "/1-1"), fs::create_directories(r + "/1-2");
    std::ofstream(r + "/1-1/idVendor") << "04d8\n", std::ofstream(r + "/1-1/idProduct") << "eb50\n";
    std::ofstream(r + "/1-2/idVendor") << "354b\n", std::ofstream(r + "/1-2/idProduct") << "0118\n";
    const std::vector<std::string> v = puerto3d::usbDelMonitor("ACR", r);
    MIRA(v.size() == 2 && v[0].rfind("04d8:eb50", 0) == 0 && v[0].find("genérico") != std::string::npos && v[1].find("placa de lente SR") != std::string::npos,
         "the report names the generic id and says that it is one");
  }
  {   /* the switch, from serve.conf */
    const std::string conf = folder + "/conf/odysseyvk";
    std::filesystem::create_directories(conf);
    const char *x = std::getenv("XDG_CONFIG_HOME");
    const std::string before = x ? x : "";
    ::setenv("XDG_CONFIG_HOME", (folder + "/conf").c_str(), 1);
    auto with = [&](const char *t) {
      std::ofstream(conf + "/serve.conf") << t;
      return supported::askedToTry();
    };
    MIRA(!with("") && with("probar_3d = si\n") && !with("probar_3d = no\n") && !with("# probar_3d = si\n") && with("modo = ask\n  probar_3d = si   # a prueba\n"),
         "`probar_3d` in serve.conf: only with si");
    std::ofstream(conf + "/serve.conf") << "probar_3d = si\nsin_3d = si\n";
    MIRA(supported::askedToTry() && pantallas::forzado2D(), "and it does not get mixed up with `sin_3d`");
    ::setenv("XDG_CONFIG_HOME", before.c_str(), 1);
  }
}

/* 4. the udev rules name the devices of the table, and no other */
static void theRules() {
  std::ifstream f(std::filesystem::path(__FILE__).parent_path() / "../udev/70-odysseyvk.rules");
  std::string l, whole;
  std::map<std::string, std::set<std::string>> bySubsystem;   /* "tty" -> {"354b:0116"} */
  const std::regex re("^SUBSYSTEM==\"([a-z0-9]+)\".*ATTRS?\\{idVendor\\}==\"([0-9a-f]{4})\".*ATTRS?\\{idProduct\\}==\"([0-9a-f]{4})\"");
  while (std::getline(f, l)) {
    whole += l + "\n";
    std::smatch m;
    if (std::regex_search(l, m, re)) bySubsystem[m[1]].insert(m[2].str() + ":" + m[3].str());
  }
  std::set<std::string> lenses, cameras, awake;
  for (const supported::Monitor &m : supported::all()) {
    lenses.insert(m.lens.text()), awake.insert(m.lens.text());
    for (const supported::UsbId &c : m.cameras) {
      cameras.insert(c.text());
      if (m.confirmed) awake.insert(c.text());   /* a candidate's may be a laptop's webcam: its autosuspend is left alone */
    }
  }
  MIRA(bySubsystem["tty"] == lenses && bySubsystem["video4linux"] == cameras && bySubsystem["usb"] == awake, "the udev rules name the table's devices and no other");
  bool verbatim = true;
  for (const char *r : {"SUBSYSTEM==\"tty\", ATTRS{idVendor}==\"354b\", ATTRS{idProduct}==\"0116\", MODE=\"0660\", GROUP=\"uucp\", TAG+=\"uaccess\", TAG+=\"odysseyvk\"\n",
                        "SUBSYSTEM==\"scsi_generic\", SUBSYSTEMS==\"scsi\", ATTRS{vendor}==\"GCREADER*\", MODE=\"0660\", TAG+=\"uaccess\", TAG+=\"odysseyvk\"\n",
                        "SUBSYSTEM==\"bsg\", SUBSYSTEMS==\"scsi\", ATTRS{vendor}==\"GCREADER*\", MODE=\"0660\", TAG+=\"uaccess\"\n",
                        "SUBSYSTEM==\"video4linux\", ATTRS{idVendor}==\"04e8\", ATTRS{idProduct}==\"20d7\", MODE=\"0660\", GROUP=\"video\", TAG+=\"uaccess\"\n",
                        "SUBSYSTEM==\"usb\", ENV{DEVTYPE}==\"usb_device\", ATTR{idVendor}==\"04e8\", ATTR{idProduct}==\"20d7\", ATTR{power/control}=\"on\"\n",
                        "SUBSYSTEM==\"usb\", ENV{DEVTYPE}==\"usb_device\", ATTR{idVendor}==\"354b\", ATTR{idProduct}==\"0116\", ATTR{power/control}=\"on\"\n"})
    verbatim = verbatim && whole.find(r) != std::string::npos;
  MIRA(verbatim, "the Odyssey's six rules, letter by letter 1.63's");
}

/* what this computer has, as 1.63 found it and as the table does. It only reads /sys */
static int here() {
  using namespace pantallas;
  bool same = true;
  auto row = [&](const std::string &what, const std::string &a, const std::string &b) {
    std::printf("%-5s %-22s 1.63: %-28s now: %s\n", a == b ? "same" : "OTHER", what.c_str(), a.empty() ? "-" : a.c_str(), b.empty() ? "-" : b.c_str());
    same = same && a == b;
  };
  auto join = [](const std::vector<std::string> &v) {
    std::string t;
    for (const std::string &s : v) t += (t.empty() ? "" : " ") + s;
    return t;
  };
  row("lens board", before163::lensPort("/sys/class/tty"), Lens::findPort());
  row("cameras", join(before163::cameras("/sys/class/video4linux")), join(IrCam::findDevices()));
  for (const Pantalla &p : lista()) {
    char code[32];
    std::snprintf(code, sizeof code, "%s%04x", p.fabricante.c_str(), p.producto);
    const Clase a = p.forzada && before163::clasifica(p.fabricante, p.nombre) == Con3D ? Candidata : before163::clasifica(p.fabricante, p.nombre);
    row(p.rotulo() + " " + code, std::to_string((int)a), std::to_string((int)p.clase));
  }
  const supported::Monitor *m = monitorOf("");
  std::printf("the session's row: %s · pixel %.5f cm\n", m->name, m->pxPcm);
  return same ? 0 : 1;
}

int main(int argc, char **argv) {
  {
    auto displays = pantallas::deTexto("DP-4|SAM|Odyssey G90XF|3840x2160;DP-7|SUN|X7149A|1920x1440;DP-8|DEL|Display|2560x1440;HDMI-A-1|GSM|Display|1920x1080;HDMI-A-2|DEL|Display|1920x1080");
    const auto selected = pantallas::selectedIndex(displays, "HDMI-A-2");
    MIRA(displays.size() == 5 && selected == 4, "all five displays have a selectable connector");
    std::rotate(displays.begin(), displays.begin() + 4, displays.end());
    MIRA(pantallas::selectedIndex(displays, "HDMI-A-2") == 0, "reordering keeps the selected connector instead of its old index");
    MIRA(!pantallas::ambiguousLens("DP-4", displays), "one Odyssey with four other displays has a unique lens model");
    displays.push_back(pantallas::deEdid("DP-9", edid("SAM", "Odyssey G90XF", 3840, 2160)));
    MIRA(pantallas::ambiguousLens("DP-4", displays) && pantallas::ambiguousLens("DP-9", displays),
         "two identical Odyssey lenses cannot be matched to a connector safely");
    displays.back().conector = "DP-4";
    MIRA(pantallas::ambiguousLens("DP-4", displays), "identical connector names on different cards are still ambiguous");
    MIRA(!pantallas::ambiguousLens("DP-7", displays), "an ordinary output stays available with two Odyssey displays connected");
  }
  using namespace pantallas;
  /* neither this computer's settings nor its variables count */
  ::setenv("XDG_CONFIG_HOME", "/nonexistent", 1);
  for (const char *v : {"ODYSSEYVK_PANTALLAS_PRUEBA", "ODYSSEYVK_SIN_3D", "ODYSSEYVK_PROBAR_3D", "ODYSSEYVK_LENTE"}) ::unsetenv(v);
  if (argc > 1 && std::string(argv[1]) == "--here") return here();
  gameDisplaySelection();
  wallpaperAliases();
  odysseyAsBefore();
  theCandidate();
  theRules();
  if (argc > 1) theDevices(argv[1]);
  {
    const Pantalla p = deEdid("DP-4", edid("SAM", "Odyssey G90XF", 3840, 2160));
    MIRA(p.fabricante == "SAM" && p.nombre == "Odyssey G90XF" && p.ancho == 3840 && p.alto == 2160, "el EDID del Odyssey: fabricante, nombre y resolucion");
    MIRA(p.clase == Con3D && p.rotulo() == "DP-4 · Odyssey G90XF", "y es la de 3D");
  }
  MIRA(deEdid("DP-7", edid("SUN", "X7149A", 1600, 1200)).clase == Normal, "el otro monitor de Rodolfo (SUN X7149A), normal");
  MIRA(clasifica("SAM", "Odyssey G7") == Normal, "un Odyssey sin lente (G7) no es de 3D");
  MIRA(clasifica("SAM", "Odyssey 3D") == Con3D, "un Samsung con «3D» en el nombre, si");
  MIRA(clasifica("ACR", "SpatialLabs View") == Candidata && clasifica("ACR", "ASV27-2P") == Candidata, "Acer SpatialLabs: candidata");
  MIRA(clasifica("SNY", "ELF-SR2") == Candidata, "Sony ELF-SR2: candidata");
  MIRA(deEdid("HDMI-A-1", "corto").nombre.empty() && deEdid("HDMI-A-1", "corto").clase == Normal, "sin EDID entero: normal y sin nombre");
  {
    const std::vector<Pantalla> v = deTexto("HDMI-A-1|GSM|LG ULTRAGEAR|2560x1440;DP-4|SAM|Odyssey G90XF|3840x2160");
    MIRA(v.size() == 2 && !hay3D({v[0]}) && hay3D(v) && v[0].ancho == 2560, "las de la prueba, de su texto");
    MIRA(deTexto("").empty() && !hay3D({}), "ninguna pantalla: sin 3D");
  }
  {   /* (v1.18) how a glasses monitor declares its 3D: the timing descriptor, the HDMI block and DisplayID */
    std::string e = edid("GSM", "LG 3D TV", 1920, 1080);
    MIRA(estereoDeEdid(e).empty() && deEdid("HDMI-A-1", e).clase == Normal, "sin nada de estereo en el EDID: normal");
    std::string f = e;
    f[54 + 17] = (char)0x20;   /* bits 6-5 = 01: field sequential */
    MIRA(estereoDeEdid(f).size() == 1 && deEdid("HDMI-A-1", f).clase == Candidata, "el detalle de tiempos con estereo: candidata");
    std::string h = e + std::string(128, '\0');
    unsigned char *x = (unsigned char *)&h[128];
    x[0] = 0x02, x[1] = 3, x[2] = 4 + 1 + 13;   /* a CTA extension with a 13-byte HDMI block */
    const unsigned char hdmi[14] = {(3 << 5) | 13, 0x03, 0x0C, 0x00, 0x10, 0x00, 0x00, 0x00, 0x20 /* HDMI_Video_present */,
                                    0x80 | 0x20 /* 3D_present, multi = 1 */, 0x00 /* without VIC or 3D_LEN */, 0x01, 0x41 /* half SBS, top and bottom, frame packed */, 0};
    for (int i = 0; i < 14; i++) x[4 + i] = hdmi[i];
    const std::vector<std::string> v = estereoDeEdid(h);
    MIRA(v.size() == 4 && v[0].find("3D_present") != std::string::npos, "el bloque de HDMI: 3D presente y sus tres formatos");
    std::string d = e + std::string(128, '\0');
    unsigned char *y = (unsigned char *)&d[128];
    y[0] = 0x70, y[1] = 0x20, y[2] = 5;
    y[5] = 0x27, y[6] = 0, y[7] = 2, y[8] = 1 /* side by side */;
    MIRA(estereoDeEdid(d).size() == 1 && estereoDeEdid(d)[0].find("lado a lado") != std::string::npos, "DisplayID: la interfaz estereo y su metodo");
    MIRA(deEdid("DP-4", edid("SAM", "Odyssey G90XF", 3840, 2160)).producto == 0, "y el producto sale del EDID");
  }
  {   /* (v1.80) what a monitor's settings are kept by */
    auto with = [](const char *c, unsigned char serial) {
      std::string e = edid("SAM", "Odyssey G90XF", 3840, 2160);
      e[12] = (char)serial, e[13] = (char)(serial ? 7 : 0);
      return deEdid(c, e);
    };
    Pantalla none;
    none.conector = "Virtual-0";
    const std::vector<Pantalla> here = {with("DP-4", 5), with("DP-7", 6), with("HDMI-A-1", 0), none};
    MIRA(keyOf("DP-4", here) == "SAM-0000-00000705" && keyOf("DP-7", here) != keyOf("DP-4", here), "cada monitor, su clave");
    MIRA(keyOf("DP-1", {with("DP-1", 5)}) == keyOf("DP-4", here), "en otro conector, la misma");
    MIRA(keyOf("HDMI-A-1", here) == "SAM-0000-00000000-HDMI-A-1", "sin numero de serie, con su conector");
    MIRA(keyOf("DP-4", {with("DP-4", 5), with("DP-7", 5)}) != keyOf("DP-7", {with("DP-4", 5), with("DP-7", 5)}), "dos iguales a la vez no se mezclan");
    MIRA(keyOf("Virtual-0", here) == "Virtual-0" && keyOf("DP-9", here) == "DP-9", "sin EDID, o sin verlo, el conector");
  }
  if (argc > 1) {   /* a fake /sys/class/drm: two connected and one unplugged */
    namespace fs = std::filesystem;
    const std::string r = argv[1];
    auto pon = [&](const char *c, const char *estado, const std::string &e) {
      fs::create_directories(r + "/" + c);
      std::ofstream(r + "/" + c + "/status") << estado << "\n";
      std::ofstream(r + "/" + c + "/edid", std::ios::binary) << e;
    };
    pon("card0-DP-7", "connected", edid("SUN", "X7149A", 1600, 1200));
    pon("card2-DP-4", "connected", edid("SAM", "Odyssey G90XF", 3840, 2160));
    pon("card2-HDMI-A-1", "disconnected", "");
    fs::create_directories(r + "/card2");
    const std::vector<Pantalla> v = lista(r);
    MIRA(v.size() == 2 && v[0].conector == "DP-4" && v[0].clase == Con3D && v[1].conector == "DP-7", "del nucleo: las dos conectadas, la de 3D primero");
    ::setenv("ODYSSEYVK_SIN_3D", "1", 1);   /* (v1.18) «Monitor 3D sin soporte»: the 3D one is treated as a normal one */
    const std::vector<Pantalla> w = lista(r);
    MIRA(w.size() == 2 && !hay3D(w) && w[0].conector == "DP-4" && w[0].clase == Candidata && w[0].forzada, "forzado a 2D: ninguna hace 3D y la del Odyssey queda marcada");
    ::unsetenv("ODYSSEYVK_SIN_3D");
  }
  std::printf("%s\n", fallos ? "HAY FALLOS" : "todo bien");
  return fallos ? 1 : 0;
}
