/* panel.h — sets the panel to the geometric mode the 3D weave needs (1:1, no scaling, no rotation) and restores it on
   leaving. Uses kscreen-doctor (KDE). */
#ifndef ODYSSEY_PANEL_H
#define ODYSSEY_PANEL_H

#include <chrono>
#include <future>
#include <string>
#include <vector>

/* Rotation values as kscreen-doctor prints them (KScreen's enum, which uses bit flags; it is NOT Wayland's transform,
   where 1 = 90 degrees). Verified empirically with this version of kscreen-doctor:
     rotation.none -> 1   rotation.left -> 2   rotation.inverted -> 4   rotation.right -> 8 */
enum PanelRotation {
  RotUnknown = 0,
  RotNone = 1,
  RotLeft = 2,
  RotInverted = 4,
  RotRight = 8
};

enum class BeamRefreshPolicy { Unknown, Fixed, Variable };
enum class RestoreGeometry { Saved, All, ModeOnly, Unchanged };

inline BeamRefreshPolicy beamRefreshPolicy(const std::string &vrr) {
  if (vrr == "Never" || vrr == "incapable") return BeamRefreshPolicy::Fixed;
  if (vrr == "Always" || vrr == "Automatic") return BeamRefreshPolicy::Variable;
  return BeamRefreshPolicy::Unknown;
}

struct PanelState {
  std::string name;
  int modeIndex = 0;              /* index of the active mode in kscreen-doctor's list */
  std::string modeRes;            /* e.g. "3840x2160@164.98" */
  std::vector<std::pair<int, std::string>> modes; /* index -> "3840x2160@60.00" */
  double scale = 1.0;
  bool scaleReported = false;
  int rotation = RotUnknown;      /* see PanelRotation */
  int priority = 0;              /* KScreen: 1 is the primary output */
  std::string vrr;                /* "Always" | "Automatic" | "Never" | "incapable" | "" */
  bool hdr = false;
  bool hdrReported = false;
  bool enabled = false;
  bool connected = false;
  /* The monitor's EDID key (maker, product, serial) saved with the snapshot: connector names can change between boots. */
  std::string identity;
  RestoreGeometry restoreGeometry = RestoreGeometry::All;
  /* Logical positions on the desktop (the ones `kscreen-doctor -o` prints under `Geometry:`). They matter because when the
     panel goes to scale 1 its logical area grows 1.5 times and gets on top of the monitor next to it: that shared strip is
     the one that looks duplicated. */
  int x = 0, y = 0, w = 0, h = 0;
  bool geom = false;              /* false = kscreen did not give us the position, do not guess */
};

/* Position of an output, in logical points, for `output.NAME.position.X,Y`. */
struct Placement {
  std::string name;
  int x = 0, y = 0;
};

struct PanelBackup {
  const PanelState &state;
  const std::vector<Placement> *positions = nullptr;
  bool reuse = false;
};

class Panel {
public:
  static bool available();
  static std::vector<std::string> outputs(std::string *err = nullptr);
  /* Reads the current state of an output (a name like "DP-4"). */
  static bool query(const std::string &out, PanelState &st, std::string *err = nullptr);
  /* All connected outputs, with their logical position. Used to know where the monitor next to it is before enlarging the
     panel. */
  static bool allOutputs(std::vector<PanelState> &todos, std::string *err = nullptr);
  /* Logical width/height `st` will have with mode `modeIndex` and scale `scale`. */
  static bool modeSize(const PanelState &st, int modeIndex, double scale, int &w, int &h);
  /* Positions for the OTHER outputs so that they do not overlap the panel when it measures panelW x panelH logical points.
     Returns only those that have to move (empty if they are already clear). */
  static std::vector<Placement> despejar(const std::vector<PanelState> &todos, const std::string &panel,
                                         int panelW, int panelH);
  /* Chooses the index of the mode whose rate is nearest to preferHz (without exceeding it). (3.2.20) preferHz 0: the monitor's
     own, which is the mode it is in when that is of the native size. */
  static int pickMode(const PanelState &st, double preferHz);
  /* Readable name of a mode by its kscreen index ("3840x2160@119.88"). */
  static std::string modeName(const PanelState &st, int modeIndex);
  /* Applies mode+scale+rotation (and optionally turns HDR off). `dryRun` only shows the command.
     With rotation == RotUnknown the rotation is not touched. `movidas` goes in the SAME atomic order: resizing the panel
     and moving the other monitor must happen together, otherwise KWin is left for an instant with both areas overlapping. */
  static bool apply(const std::string &out, int modeIndex, double scale, int rotation, bool disableHdr,
                    const PanelBackup &backup, std::string *err = nullptr, bool dryRun = false,
                    const std::vector<Placement> *movidas = nullptr, bool sinGeometria = false);
  /* (v1.18) Only that output's mode (the Hz): neither scale, position, HDR nor sync. "Movie Mode" sets the monitor to
     119.88 Hz this way and restores it */
  static bool soloModo(const std::string &out, int modeIndex, std::string *err = nullptr);
  // Confirm the saved settings by reading them back before removing the snapshot. Resolve the saved mode by name when available.
  // Restore HDR and adaptive sync alongside the display geometry the viewer changed.
  static bool restore(const PanelState &st, std::string *err = nullptr,
                      const std::vector<Placement> *otras = nullptr, RestoreGeometry geometry = RestoreGeometry::Saved);
  /* The word kscreen-doctor accepts; nullptr if the value is not recognised. */
  static const char *rotationWord(int r);
  static bool isLandscape(int r) { return r == RotNone; }
  /* Saves / recovers the state in ~/.local/state/odysseyvk/panel.state, so that the change can be undone even if the
     program dies before restoring. `otras` are the original positions of the other outputs, to return them to their place. */
  static bool saveSnapshot(const PanelState &st, std::string *path = nullptr, std::string *err = nullptr,
                           const std::vector<Placement> *otras = nullptr);
  static bool loadSnapshot(PanelState &st, std::string *path = nullptr, std::string *err = nullptr,
                           std::vector<Placement> *otras = nullptr);
  /* (v1.71) the rate ShaderBeam has put on that output, noted before putting it and deleted when the monitor has its own back: who finds the
     monitor like that afterwards knows it is not the user's choice */
  static void noteRate(const std::string &out, const std::string &mode);
  static bool notedRate(const std::string &out, const std::string &mode);
  static void clearRate();
  /* kscreen's number of the mode with that name, -1 if it is not there */
  static int modeNumber(const PanelState &st, const std::string &name);
  /* Name of the output that has a 3840x2160 mode (the G90XF panel). Empty if there is none. */
  static std::string resolveOutput(const std::string &want, const std::vector<PanelState> *snapshot = nullptr);
};

struct BeamDisplay {
  double hz = 0.0;
  bool digital = false;
  bool primary = false;
  BeamRefreshPolicy refresh = BeamRefreshPolicy::Unknown;
  bool defaultOn() const { return digital && refresh == BeamRefreshPolicy::Fixed; }
  bool variable() const { return refresh == BeamRefreshPolicy::Variable; }
};

// The KScreen query can block. Poll its result without holding up the viewer or the panel.
class BeamDisplayWatch {
public:
  BeamDisplay poll(const std::string &connector);

private:
  std::string connector_, requested_;
  BeamDisplay current_;
  std::chrono::steady_clock::time_point next_;
  std::future<BeamDisplay> probe_;
};

#endif
