/* spatialhub/plugin.h — SpatialHub's plugin interface family: the manifest every plugin carries and the C ABI of the modules
   the hub, the viewer and the service open. Plugins include this file (and, per module kind, the header named below) and
   never link SpatialHub; SpatialHub never links a plugin.

   This generalises capa/neural_plugin.h, the first of the family: C only, one version constant per module kind,
   `struct_size` first in every struct that may grow (a reader checks it before touching a later field), and a table of
   host functions instead of symbols to link.

   ---- WHERE A PLUGIN LIVES ----
       ~/.local/share/spatialhub/plugins/<id>/      the user's own (no root needed; what «Descargar» installs)
       /usr/lib/spatialhub/plugins/<id>/            a distro package's (also /usr/local/lib/…, and under /run/host inside
                                                    Steam's container)
   The user's folder is looked at first: the same id there hides the system's. SPATIALHUB_PLUGIN_PATH=dir1:dir2 puts
   folders of plugin folders in front of both (tests).

   ---- ITS SETTINGS ----
       ~/.config/spatialhub/plugins/<id>.conf       the plugin's own settings, `key = value` lines, sections allowed
       ~/.config/spatialhub/plugins.conf            what the user chose about plugins: `[<id>]` with `enabled = 0|1`,
                                                    `hidden = 0|1` (the catalogue, the first-run picker and «Complementos»)
   SETTINGS THAT DEPEND ON THE SCREEN (an area's size, levels, a follow mode…) are kept per monitor, never shared between an
   ultrawide, the Odyssey and a 16:9 one: in the plugin's file, under `[@<screen key>]` for every game on that monitor and
   `[<game>@<screen key>]` for one game on it, which rule over `[default]` and `[<game>]` (the neural plugin's viewer sections
   already work this way). The screen key is SpatialHub's per-monitor key (from the EDID: pantallas.h), handed to modules in
   ShpPlace::screen_key; a value never written there starts from the screen's size and aspect (ShpPlace), and an option that does
   not apply to that monitor is not shown on it.
   Runtime state goes to ~/.local/state/spatialhub/plugins/<id>/ and caches to ~/.cache/spatialhub/plugins/<id>/, never
   to the plugin's folder. A feature that moves into a plugin keeps reading the files and keys it had before.

   ---- THE MANIFEST: <folder>/plugin.conf ----
   `key = value` lines; `#` starts a comment. Keys:
       id = backgrounds                must equal the folder's name
       abi = 1                         SHP_ABI_VERSION: a plugin of another one is listed but not loaded
       version = 1.0.0                 the plugin's own
       name = Fondos                   the hub's name for it, in Spanish (the hub translates through lang.tsv, below)
       description = …                 one sentence, Spanish
       category = backgrounds          one SHP_CATEGORY_* name (neural, effects, upscaling, framegen, backgrounds,
                                       stores, tools)
       display = any                   where it applies: 3d (a 3D monitor is connected), 2d, any
       requires = desktop:kde          what it needs of the machine, space-separated: desktop:kde, session:wayland,
                                       layer (SpatialHub's Vulkan layer installed), viewer (the Vulkan viewer), gpu:nvidia,
                                       gpu:rtx40 — a requirement not met hides the plugin's sections (it stays listed)
       requires = tool:kdialog         example of a required standalone utility (combine requirements on one line)
       optional = tool:kreadconfig6    diagnostic only, never prevents loading
       enabled = 1                     the default when the user has not chosen (plugins.conf rules)
       desktop_adapter = desktop.so    optional non-KWin window bridge, see spatialhub/desktop.h
       desktop_target = example        normalized XDG desktop ID for the bridge, e.g. gnome
       depth_observer = depth.so       optional processed-depth consumer, see spatialhub/depth.h
       panel = panel.so                a hub module: pages and rows (SHP_PANEL_*, below)
       viewer = viewer.so              a viewer module (stage = …, below)
       stage = frame                   the viewer module's stage: source, scene, frame, generate
       layer = layer.so                a module of the game's Vulkan layer (capa/neural_plugin.h, abi 1)
       service = bin/service           a process `spatialhub serve` keeps running (below)
       service_when = desktop          always, desktop (a graphical session), session3d (a 3D session is on)
       cli = bin/cli                   `spatialhub plugin run <id> …` runs it with the rest of the arguments
       command = screensaver           (repeatable, space-separated) older `spatialhub <command> …` names it answers
       lang = lang.tsv                 the plugin's translations: Spanish TAB English TAB French TAB German TAB Chinese
                                       TAB Japanese TAB Russian per line
       author = Example Studio         optional publisher, independent of the repository owner
       license = MIT                   optional SPDX expression or custom license name, never an installation filter
       license_file = LICENSE          optional relative path to the terms inside the plugin
       min_spatialhub = 4.0            optional: the oldest SpatialHub it runs on
       homepage = https://…            where it comes from
       repository = owner/repo         (3.0.2) its GitHub repository: SpatialHub looks at its latest release for updates
                                       (also `update = github:owner/repo`, or a github.com `homepage`). The release carries
                                       a matching ZIP or legacy `<name>-<arch>.tar.zst` with a SHA-256 digest or sidecar
                                       holding the plugin's folder, or `plugin/` with install.sh and tools/ beside it
       tag_prefix = v                  (3.0.2) what its release tags start with before the version
       min_spatialhub = 3.0.2          (3.0.2) the oldest SpatialHub it runs on: an update that needs a newer one is not
                                       installed (a package's install.sh `min_host=` line counts too)
       keep = models                   (3.0.2) the user's data the plugin keeps in its own folder, carried from one version to
                                       the next (default: models model import)
   A key the host does not know is ignored, so manifests may carry more.

   ---- THE MODULE KINDS ----
       layer    in the game's process: capa/neural_plugin.h (SHN_ABI_VERSION 1). The layer's own discovery.
       viewer   in the viewer: stage `frame` is src/neural_viewer.h's ABI (SHV_ABI_VERSION 1, one call per source frame,
                before effects, generation and the weave). The other stages are declared here so manifests can say what
                they are; the viewer loads only stages it implements (src/viewer_stages.h in SpatialHub's tree lists them).
       panel    in the hub (spatialhub-panel and the viewer's own hub): this file, SHP_PANEL_*.
       service  a separate executable. `spatialhub serve` starts it with SPATIALHUB_PLUGIN_ID, SPATIALHUB_PLUGIN_DIR,
                SPATIALHUB_CONFIG (the settings file) and SPATIALHUB_STATE (its state folder) in the environment; stops
                it with SIGTERM (SIGKILL two seconds later); starts it again after a crash with a growing wait (1, 2, 4…
                60 s) and gives up after five crashes in a minute. No systemd needed: serve itself is the supervisor
                (and under `spatialhub service run` where there is no systemd).
       cli      a separate executable, run in the foreground.

   Version 1 (2026-12-06). */
#ifndef SPATIALHUB_PLUGIN_H
#define SPATIALHUB_PLUGIN_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SHP_ABI_VERSION 1u
#define SHP_MANIFEST_NAME "plugin.conf"

/* the categories, by their manifest names */
#define SHP_CATEGORY_NEURAL "neural"            /* neural rendering */
#define SHP_CATEGORY_EFFECTS "effects"          /* shader effects */
#define SHP_CATEGORY_UPSCALING "upscaling"
#define SHP_CATEGORY_FRAMEGEN "framegen"        /* frame generation */
#define SHP_CATEGORY_BACKGROUNDS "backgrounds"  /* wallpapers, screen savers, lock screen */
#define SHP_CATEGORY_STORES "stores"            /* game stores and accounts */
#define SHP_CATEGORY_TOOLS "tools"

/* ======================================== panel modules ======================================== */
/* A hub module adds pages. A page is a list of rows the hub draws exactly like its own: the module says what rows there
   are (`rows`, called whenever the hub fills the page) and the hub hands back what the user did to one (`apply`). The
   module never draws. Row ids are the module's; the hub prefixes them with "<plugin id>:" on its side and takes it off
   before `apply`. */

#define SHP_PANEL_ENTRY_SYMBOL "shp_panel_entry"

/* row kinds: the hub's own (Hud::ItemPanel) */
#define SHP_ROW_SECTION 0u    /* a heading */
#define SHP_ROW_INFO 1u       /* text */
#define SHP_ROW_SWITCH 2u     /* on/off: `value` */
#define SHP_ROW_SLIDER 3u     /* `number` in min..max by step */
#define SHP_ROW_CHOICE 4u     /* one of `options`, `chosen` */
#define SHP_ROW_BUTTON 5u     /* `value_text` on the button; `value` 0 greys it */
#define SHP_ROW_TEXT 6u       /* a text field: `value_text` */

typedef struct ShpRow {
  uint32_t struct_size;
  uint32_t kind;                  /* SHP_ROW_* */
  const char *id;                 /* the module's; NULL or "" for rows that do nothing */
  const char *label;              /* already translated (host->tr) */
  const char *value_text;
  const char *help;               /* the hover help; may be NULL */
  const char *note;               /* the grey text beside the label; may be NULL */
  int32_t value;
  float number, min, max, step;
  uint32_t option_count;
  const char *const *options;
  int32_t chosen;
  uint32_t flags;                 /* SHP_ROW_GREY: shown but not usable */
  uint32_t reserved[8];
} ShpRow;
#define SHP_ROW_GREY 1u

/* what the user did to a row */
typedef struct ShpAction {
  uint32_t struct_size;
  const char *id;                 /* the module's row id */
  int32_t sub;                    /* the option chosen, the button pressed (0), or -1 */
  float fraction;                 /* a slider's position, 0..1 */
  uint32_t released;              /* 1: the slider was let go (write settings now); 0: it is being dragged */
  const char *text;               /* a text field's content, on Enter */
  uint32_t reserved[8];
} ShpAction;

/* what the hub knows of where it runs, for `applies` */
typedef struct ShpPlace {
  uint32_t struct_size;
  uint32_t monitor_3d;            /* a 3D monitor is connected and is the panel's */
  uint32_t on_desktop;            /* the panel is over the desktop (no game nor video in front) */
  uint32_t over_game, over_video;
  const char *desktop;            /* "kde", "gnome", … ("" unknown) */
  const char *language;           /* "es", "en", … */
  const char *screen_key;         /* the panel's monitor, SpatialHub's per-monitor key (EDID); "" unknown */
  uint32_t screen_width, screen_height;   /* its mode, pixels */
  uint32_t screen_mm_width, screen_mm_height;   /* its size, millimetres (0 unknown) */
  uint32_t reserved[8];
} ShpPlace;

typedef struct ShpPanelHost {
  uint32_t struct_size;
  uint32_t abi_version;
  void *context;
  void (*log)(void *context, const char *line);                 /* the hub's log, with «[<id>] » in front */
  const char *(*tr)(void *context, const char *spanish);        /* the hub's translation, then the plugin's lang.tsv */
  void (*add_row)(void *context, const ShpRow *row);            /* only inside `rows` */
  void (*notice)(void *context, const char *text);              /* a toast */
  void (*refill)(void *context);                                /* ask for `rows` again (after background work) */
  const char *plugin_dir, *config_path, *state_dir, *config_dir;   /* config_dir: ~/.config/spatialhub */
} ShpPanelHost;

typedef struct ShpPage {
  const char *id;                 /* the module's, unique within it */
  const char *title;              /* Spanish; translated by the host */
  const char *icon;               /* a name of the hub's icon set, or NULL */
  const char *after;              /* the tab it goes after ("games", "integrations", "settings", "fg", "effects",
                                     "backgrounds", "gamepad"), or NULL: at the end */
  uint32_t flags;                 /* SHP_PAGE_* */
} ShpPage;
#define SHP_PAGE_DESKTOP_ONLY 1u  /* only over the desktop */
#define SHP_PAGE_BUTTON 2u        /* opened by a button beside another tab's title (as Efectos), not a tab */

typedef struct ShpPanelModule {
  uint32_t struct_size;
  uint32_t abi_version;
  const char *name;
  const char *version;
  uint32_t page_count;
  const ShpPage *pages;
  void *(*create)(const ShpPanelHost *host);
  void (*destroy)(void *self);
  /* whether a page shows here and now (beyond the manifest's `display`/`requires`); NULL: always */
  int (*applies)(void *self, uint32_t page, const ShpPlace *place);
  /* the short text under the tab's name ("Encendido"); returns its length; NULL: none */
  int (*note)(void *self, uint32_t page, char *out, size_t size);
  void (*rows)(void *self, uint32_t page);
  /* returns 1 when something changed (the hub fills the page again) */
  int (*apply)(void *self, uint32_t page, const ShpAction *action);
  /* about ten times a second while a page of it is in sight (`page`), or UINT32_MAX once when none is any more */
  void (*tick)(void *self, uint32_t page);
} ShpPanelModule;

/* the panel module's only export. NULL back: it does not speak `host_abi` */
typedef const ShpPanelModule *(*ShpPanelEntry)(uint32_t host_abi);

#ifdef __cplusplus
}
#endif
#endif
