/* supported_monitors.h — the table of the glasses-free 3D monitors: one row each, with everything that identifies it (EDID,
   the USB id of its lens board and of its camera) and what its weave needs (native size, pixel pitch, the lens's numbers).
   It is the only place where those numbers are written; whoever looks for a lens, a camera or a display asks here. The udev
   rules (udev/70-odysseyvk.rules) cannot include it: tools/prueba_pantallas.cpp checks that they name the same devices.

   A row is `confirmed` when its 3D has been seen on a real unit. One that is not is a candidate: it is recognised and said,
   and treated as a normal display until the user asks to try its 3D (`probar_3d = si` in serve.conf, the switch in Settings).
   Until then its lens board gets no order that changes anything: it is only asked who it is (SR+INFO, SR+LENS) when the user
   runs `doctor` or `ctl lens info`, and turned off with `ctl lens off`.

   Where the Acer row comes from: the identifiers are the device list Acer's own installer waits for (checked in its NSIS
   block; nothing of it was run or is used here). Nobody here has the monitor, so what is not an identifier is marked as a
   guess. Its list also has 04d8:eb50, an older lens board: that is a generic id of Microchip's that any gadget may carry, so
   it is NOT a lens for this program (neverALens) and no command is sent to it. */
#pragma once

#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

namespace supported {

inline std::string lower(std::string s) {
  for (char &c : s) c = (char)std::tolower((unsigned char)c);
  return s;
}

struct UsbId {
  uint16_t vid = 0, pid = 0;
  std::string text() const {   /* "354b:0116", as sysfs writes it */
    char b[16];
    std::snprintf(b, sizeof b, "%04x:%04x", vid, pid);
    return b;
  }
};

/* the maker's three letters and the EDID's product code: «ACR0002» */
struct EdidCode {
  const char *maker;
  int product;
};

/* words the EDID's name carries, in lower case, all of them; `maker` nullptr = of any maker */
struct EdidName {
  const char *maker;
  std::vector<const char *> words;
};

/* the analytical model of the lens's field (see LensField in weave.h) */
struct LensNumbers {
  double kx, ky;        /* phase cycles per pixel in x and in y */
  double c00[3];        /* phase at the top left corner, per subpixel */
  double slant;         /* lenticular slope */
  double ezEffRef;      /* effective depth of the stack at the nominal distance */
  double optZ;          /* nominal working distance, cm */
  double fxOverFy;      /* ratio stack height / lens pitch */
};

struct Monitor {
  const char *name;
  bool confirmed;                          /* its 3D was seen working on a real unit */
  std::vector<EdidName> edidNames;
  std::vector<EdidCode> edidCodes;         /* for the models whose name is not known */
  const char *edidText;                    /* as it is written inside the EDID; nullptr = not known */
  std::vector<const char *> outputWords;   /* in the name or the model the compositor announces */
  UsbId lens;
  std::vector<UsbId> cameras;
  int w, h;                                /* native mode */
  double pxPcm;                            /* pixel pitch, cm */
  LensNumbers lensNumbers;
  bool lensMeasured;                       /* false: the numbers are another monitor's, a place to start from */
  bool scaler;                             /* it needs the order to its GCREADER scaler besides the lens's */
  bool correctionMaps;                     /* the 3DStackCorrection maps that come with the program are of this model */
  bool hdrMixesEyes;                       /* (v1.82) seen on one: in HDR the eyes mix and converting before the weave cures it (hdr_eyes.h) */
};

/* The G90XF's lens. Its pitch, slant, height of the stack and index are the factory numbers of the unit the program is made with
   (5.415583495 subpixels, 0.2892290216, 0.2262112749 cm and 1.52), as lensFromNumbers works them out (weave.h); the phase at the
   corner, the pixel and the nominal distance were captured from another G90XF (see README).
   (v1.63) The phase at the corner carries 0.568 of a cycle more than what was captured (0.2305, 0.4150 and 0.5996), and ky 0.00003
   cycles per pixel more than the factory numbers give (0.1602204205). Half a cycle: with the field right and that phase, Rodolfo
   saw the left eye's letter with the right one and the other way round (odysseyvk screentest letters); before, the field's
   error and the ramps tuned by eye had it turned. The rest, on the panel at 62 to 67 cm, one eye at a time: the ladders (`phase`,
   `zones`) put the dark's middle one column further, and with the bars the left eye's ghost went away from the top downwards as
   the phase went up, until it was clean everywhere with 0.04 at the top, 0.06 in the middle and 0.08 at the bottom */
inline constexpr LensNumbers kG90xfLens = {0.5539569287, 0.1602504205, {0.79846875, 0.9830390625, 1.167609375},
                                           0.2892290216, 86.45655881,  65.11129,
                                           5.30512527};

inline const std::vector<Monitor> &all() {
  static const std::vector<Monitor> rows = {
      /* The G90XF is the only Odyssey with a lens; «3D» in a Samsung Odyssey's name is also valid for the one that comes
         next. It goes by its name and not by its code: MEASURED, the same unit gives 7860 or 7861 depending on its mode */
      {"Samsung Odyssey 3D (G90XF)", true,
       {{nullptr, {"g90xf"}}, {"sam", {"odyssey", "3d"}}},
       {},
       "G90XF",
       {"odyssey", "syncmaster", "g90"},
       {0x354b, 0x0116},
       {{0x04e8, 0x20d7}},
       3840, 2160, 0.01554, kG90xfLens, true, true, true, true},
      /* A candidate. Guesses: the pixel pitch (a 27" 4K panel: 14 of the platform's 27" 4K profiles say 0.01554 and 7 say
         0.015525), that a GCREADER scaler is not needed, and that the four ACR codes are all of 27" (a 15.6" one has another
         pitch: see edidPitch in pantallas.h). Unknown: the lens's numbers, so the G90XF's are the place to start from */
      {"Acer SpatialLabs 27", false,
       {{nullptr, {"asv27"}}, {nullptr, {"psv27"}}, {nullptr, {"spatiallabs", "27"}}},
       {{"ACR", 0x0000}, {"ACR", 0x0001}, {"ACR", 0x0002}, {"ACR", 0x0003}, {"ICD", 0x2708}},
       nullptr,
       {"spatiallabs", "asv27", "psv27"},
       {0x354b, 0x0118},
       {{0x04f2, 0xb70c}, {0x04f2, 0xb779}, {0x04f2, 0xb7f4}},
       3840, 2160, 0.01554, kG90xfLens, false, false, false, false},
  };
  return rows;
}

/* the one to go by when it is not known which is connected */
inline const Monitor &standard() { return all().front(); }

/* a serve.conf switch, read without more dependencies: the panel, the service and the command line look at these. `env`, if
   it is set, rules */
inline bool confSwitch(const char *key, const char *env) {
  if (const char *e = std::getenv(env)) return e[0] == '1';
  const char *x = std::getenv("XDG_CONFIG_HOME"), *h = std::getenv("HOME");
  const std::string path = (x && *x ? std::string(x) : std::string(h ? h : "") + "/.config") + "/odysseyvk/serve.conf";
  const std::string k = key;
  std::ifstream f(path);
  std::string l;
  bool on = false;
  while (std::getline(f, l)) {
    const size_t a = l.find_first_not_of(" \t");
    if (a == std::string::npos || l.compare(a, k.size(), k) != 0) continue;
    const size_t eq = l.find('=', a);
    if (eq == std::string::npos) continue;
    std::string v = lower(l.substr(eq + 1));
    v = v.substr(0, v.find('#'));
    on = v.find("si") != std::string::npos || v.find('1') != std::string::npos || v.find("on") != std::string::npos;
  }
  return on;
}

/* the user asked to try the 3D of a monitor that is not confirmed */
inline bool askedToTry() { return confSwitch("probar_3d", "ODYSSEYVK_PROBAR_3D"); }

/* its 3D may be used: the confirmed ones, always; a candidate, if the user asked for it */
inline bool usable(const Monitor &m) { return m.confirmed || askedToTry(); }

/* the row of a display, by its EDID; `product` < 0 = not known. nullptr: it is none of them */
inline const Monitor *byEdid(const std::string &maker, const std::string &name, int product = -1) {
  const std::string mk = lower(maker), n = lower(name);
  for (const Monitor &m : all()) {
    for (const EdidName &e : m.edidNames) {
      bool is = !e.maker || mk == e.maker;
      for (const char *w : e.words) is = is && n.find(w) != std::string::npos;
      if (is) return &m;
    }
    for (const EdidCode &c : m.edidCodes)
      if (product >= 0 && product == c.product && mk == lower(c.maker)) return &m;
  }
  return nullptr;
}

/* the row whose lens board, or whose camera, has that USB id («354b:0116»); nullptr: nobody's */
inline const Monitor *byLens(const std::string &usb) {
  for (const Monitor &m : all())
    if (m.lens.text() == usb) return &m;
  return nullptr;
}
inline const Monitor *byCamera(const std::string &usb) {
  for (const Monitor &m : all())
    for (const UsbId &c : m.cameras)
      if (c.text() == usb) return &m;
  return nullptr;
}

/* generic ids that a lens board may carry but that are anybody's: no lens command is ever sent to them */
inline bool neverALens(const std::string &usb) { return usb == "04d8:eb50"; }

/* the compositor's name or model of an output is that of a monitor whose 3D may be used */
inline bool outputNamed(const std::string &text) {
  const std::string t = lower(text);
  for (const Monitor &m : all())
    for (const char *w : m.outputWords)
      if (t.find(w) != std::string::npos && usable(m)) return true;
  return false;
}

/* it is the native size of a monitor whose 3D may be used */
inline bool nativeSize(int w, int h) {
  for (const Monitor &m : all())
    if (w == m.w && h == m.h && usable(m)) return true;
  return false;
}

/* what is looked for, for the messages: «354b:0116», or «354b:0116, 354b:0118» when trying a candidate */
inline std::string lensIds() {
  std::string t;
  for (const Monitor &m : all())
    if (usable(m)) t += (t.empty() ? "" : ", ") + m.lens.text();
  return t;
}
inline std::string cameraIds() {
  std::string t;
  for (const Monitor &m : all())
    if (usable(m))
      for (const UsbId &c : m.cameras) t += (t.empty() ? "" : ", ") + c.text();
  return t;
}

}  // namespace supported
