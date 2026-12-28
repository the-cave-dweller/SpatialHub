# SpatialHub plugin API for Linux

Use a plugin to add a panel page, a command or a background service without rebuilding the host. Start with the [Hello example](../examples/hello/) and the [C header](../include/spatialhub/plugin.h). The module ABI, plugin release and host version are independent.

[Plasma, KWin and independent KDE tools](PLUGIN-PLASMA.md) · [Other desktop adapters](PLUGIN-DESKTOP.md) · [Depth observers](PLUGIN-DEPTH.md)

## Choose the host

| Goal | Package | Where to install |
| --- | --- | --- |
| Add a control to the SpatialHub panel, a viewer module or a Linux command | `plugin.conf`, ABI 1 and the files it names | SpatialHub on Linux |
| React to VM events, request guest access or install a Windows guest component | `plugin.toml`, Guesthouse API 1 and any declared programs | The machine's Plugins tab in the [Guesthouse fork](https://github.com/the-cave-dweller/guesthouse) on Linux |

For a feature spanning both hosts, ship two packages. Install the companion through [Guesthouse’s plugin manager](https://github.com/the-cave-dweller/guesthouse/blob/main/plugins/README.md) and approve its access per machine. The [Guesthouse API](https://github.com/the-cave-dweller/guesthouse/blob/main/docs/plugins.md) handles its VM events and guest permissions independently of SpatialHub.

## Build and try Hello

From the SpatialHub source root, use Python 3.9 or newer and a native Linux C compiler. The [packer](../examples/hello/pack.py) builds the shared object in a temporary directory, selects four files explicitly and fixes the ZIP order, timestamps and modes. The same compiler, flags and compression library should give identical archives. Set `CC` to choose another native compiler. Linux ZIP support uses `libarchive.so.13`.

```sh
python3 -B examples/hello/pack.py
archive="hello-1.0.0-$(uname -m).zip"
(cd build/plugins && sha256sum --check "$archive.sha256")
spatialhub plugin install "build/plugins/$archive"
spatialhub plugin list
spatialhub plugin enable hello
```

Reopen the panel. On the **Hello** page, toggle the switch, close the panel and reopen it. Check that the value survived. Hello creates the preferences directory on first save. If a save fails, it logs the error and leaves the switch unchanged.

Local installation uses the ZIP you name without a confirmation prompt. Review the source, license and publisher before installing. The checksum above verifies that the ZIP matches the build output. Native modules execute inside the host process with your account's access.

For a temporary test without installing, unpack your own ZIP into a fresh directory and put its parent on the search path. The directory passed to `SPATIALHUB_PLUGIN_PATH` contains `hello/`.

```sh
test_root=$(mktemp -d)
python3 -m zipfile -e "build/plugins/$archive" "$test_root"
SPATIALHUB_PLUGIN_PATH="$test_root" spatialhub plugin list
SPATIALHUB_PLUGIN_PATH="$test_root" spatialhub settings
```

Use a disposable profile for independent settings. A test folder with the same ID takes precedence over the installed plugin and uses the same settings by default.

## Write the manifest

[Hello's manifest](../examples/hello/plugin.conf) uses UTF-8, one unquoted `key = value` per line. A `#` starts a comment. Put these keys before any section or under `[default]`. Keep a stable ID when updating. Change the ID, module name and version together when adapting the example for another project.

```ini
id = hello
abi = 1
version = 1.0.0
name = Hello
description = A sample panel page with one switch.
category = tools
display = any
panel = panel.so
author = the-cave-dweller
license = PolyForm-Noncommercial-1.0.0
license_file = LICENSE
```

| Field | Meaning |
| --- | --- |
| `id` | Required. Up to 64 ASCII characters. Start with a letter or digit, then use letters, digits, dots, underscores or hyphens. Avoid consecutive dots. Choose an ID distinct from built-ins, system-managed components and reserved update files. |
| `abi` | Required. Write exactly `1` for this interface. |
| `version` | Required. Use numbers separated by dots, such as `1.0.0`, up to 15 characters. Keep tag prefixes and prerelease labels out of this field. |
| `name`, `description`, `category` | Display text and grouping. Categories include `tools`, `effects`, `neural`, `upscaling`, `framegen`, `backgrounds` and `stores`. |
| `display`, `requires` | Use `any`, `2d` or `3d` for display. Space-separated requirements include `desktop:kde`, `desktop:gnome`, `session:wayland`, `tool:kdialog`, `tool:kreadconfig6`, `viewer`, `layer`, `gpu:nvidia` and `gpu:rtx40`. These filter availability. They grant no access. |
| `optional` | List helpers such as `tool:kwriteconfig6` when part of the plugin still works without them. See the [KDE tools example](../examples/kde-tools/). |
| `enabled` | Initial choice for ordinary plugins. Set `0` to start disabled. A saved user choice takes priority. Desktop adapters and depth observers require explicit user activation. |
| `lang` | Optional path to a tab-separated translation file. Keep the existing Spanish source keys, followed by English, French, German, Chinese, Japanese and Russian. |
| `author`, `homepage` | Optional publisher and project URL. A GitHub homepage can also supply the update repository. |
| `license`, `license_file` | Optional license identifier or name and relative path to the included terms. If specified, the file must exist. Include all required notices and dependencies' licenses. |
| `min_spatialhub` | Optional: the oldest SpatialHub the plugin runs on, such as `4.0`. |
| `update`, `repository`, `tag_prefix` | Optional GitHub release source and tag convention. See [Release updates](#release-updates). |
| `keep` | Space-separated top-level names for existing plugin data carried across versions. The legacy defaults are `models model import`. Keep new user data outside the package. |

## Choose modules

Declare only the files you supply. Paths are relative to the manifest directory. Preserve executable permissions for programs.

| Key | What the host does |
| --- | --- |
| `panel = panel.so` | Opens the shared object once per panel process and calls `shp_panel_entry(host_abi)`. |
| `cli = bin/report` | Runs a foreground command with `spatialhub plugin run ID [ARGS...]`. The plugin must be enabled, compatible with the current environment and ABI, and have an executable command file. |
| `service = bin/service` | Runs a child of `spatialhub serve`. Use `service_when = desktop` by default or `session3d` while a viewer runs. |
| `desktop_adapter = desktop.so` | Set `desktop_target` to a normalized desktop ID such as `gnome`. An explicitly enabled [desktop adapter](PLUGIN-DESKTOP.md) maps the host’s window operations to that desktop’s supported APIs. |
| `depth_observer = depth.so` | An explicitly enabled [depth observer](PLUGIN-DEPTH.md) consumes available processed depth. This is separate from requesting a capture stream. |
| `viewer = viewer.so` | Uses the [frame-stage ABI](../src/neural_viewer.h) with `stage = frame`. The [stage table](../src/viewer_stages.h) also describes stages reserved for the host. |
| `layer = layer.so` | Uses the [Vulkan layer interface](../capa/neural_plugin.h) in a game process. Check that interface separately before building a layer. |

Commands and services receive `SPATIALHUB_PLUGIN_ID`, `SPATIALHUB_PLUGIN_DIR`, `SPATIALHUB_CONFIG` and `SPATIALHUB_STATE`. Resolve bundled resources relative to the plugin directory. Store preferences in the supplied configuration file and runtime data in the state directory.

Use `spatialhub plugin desktop` to inspect the current desktop and `spatialhub plugin doctor ID` to check a plugin's requirements without loading its code. For either opt-in extension, first review its source and permissions, then run `spatialhub plugin enable ID`. Replace `ID` with the actual manifest ID. See the [desktop integration guide](PLUGIN-PLASMA.md) for choosing the smallest set of requirements.

### A panel page

1. Export `shp_panel_entry` with C linkage. Return a persistent `ShpPanelModule` for `SHP_ABI_VERSION` or a null pointer for an incompatible ABI. Initialize `struct_size` and check it before reading later fields.
2. Use `create` to read the host's `config_path`. Keep mutable state per instance. Return a null pointer if initialization fails.
3. In `rows`, use `host->tr` for labels and `host->add_row` for each row. The host handles drawing, pointer input and controller navigation. Use stable row IDs across pages. Sections and information rows can omit IDs. Text fields currently display their value without text entry.
4. Handle the local row ID in `apply`. Return a nonzero value to refresh the page after a change. Avoid blocking the UI on network work. Release owned resources in `destroy`.

See [panel.c](../examples/hello/panel.c) and the [host adapter](../src/plugin_panel.h) for the full call sequence. The example is adapted from [SpatialHub plugins](https://github.com/the-cave-dweller/spatialhub-plugins/tree/main/examples/hello). Its [original terms](../examples/hello/LICENSE) and [MIT notices](../examples/hello/LICENSES/MIT-origins.txt) travel with the ZIP. Authors of independent plugins can choose their own terms under Section 6.1 of the [host license](../LICENSE).

## Package one plugin

Put exactly one `plugin.conf` at the ZIP root or in one enclosing directory. Hello packages `hello/plugin.conf`, `hello/panel.so`, `hello/LICENSE` and `hello/LICENSES/MIT-origins.txt`. Ship ready-to-run binaries for the target system. The reader also supports legacy `plugin/plugin.conf` layouts with sibling `tools/` and `install.sh`, optionally wrapped once. It does not execute the installer.

Use an ordinary single-volume ZIP with Deflate or Store. Keep the ZIP outside its input directory. Use plain files and directories, unique relative paths and forward slashes. Omit links, encryption, drive letters, empty components, `.`, `..`, multipart archives and ZIP64. For Linux, the [ZIP reader](../src/plugin_zip_reader.h) allows up to 4,096 entries including directories, 1 GiB each for the archive and expanded total, 512 MiB per file and 64 KiB for the manifest.

A local ZIP can replace an idle user copy of the same ID. The installer refuses an ID already owned by another search location. It keeps a previous copy on replacement. Close applications using the plugin before retrying.

The loader searches `SPATIALHUB_PLUGIN_PATH` first, then `$XDG_DATA_HOME/spatialhub/plugins/<id>/`, then system locations. Run `spatialhub plugin path` to inspect them. With the default XDG paths, use these locations.

| Purpose | Path |
| --- | --- |
| User installation | `~/.local/share/spatialhub/plugins/<id>/` |
| Per-plugin settings | `~/.config/spatialhub/plugins/<id>.conf` |
| Enabled, hidden and update choices | `~/.config/spatialhub/plugins.conf` |
| Runtime state | `~/.local/state/spatialhub/plugins/<id>/` |
| Cache | `~/.cache/spatialhub/plugins/<id>/` |

## Release updates

Hello has no update source. For a plugin you publish, use `update = owner/repo` or `repository = owner/repo`. The host also understands `update = github:owner/repo` and a GitHub `homepage` fallback. The default `tag_prefix = v` maps tag `v1.1.0` to manifest version `1.1.0`.

1. Keep the installed ID and increase the manifest version. Preserve saved keys and their types. Include the same update source in the new manifest.
2. Attach one matching release asset per target. Use `<id>.zip`, `<id>-<version>.zip` or `<id>-<version>-<arch>.zip`. Native Linux packages can also use `<id>-<version>-linux-<arch>.zip`. Use the architecture from `uname -m`. Prefer architecture-specific names for shared objects. Avoid equally ranked alternatives.
3. Provide the release asset's SHA-256 digest or a matching `.zip.sha256` asset. The updater checks the download, ID, exact release version, ABI and applicable host minima before offering the package. Local installs do not require a sidecar.
4. Test with a disposable profile. Replace `my-plugin` with your plugin's ID. Close programs using the module before replacing or rolling it back. An in-use module can defer an update.

```sh
spatialhub plugin updates --force
spatialhub plugin update my-plugin
spatialhub plugin rollback my-plugin
```

Rollback requires a previous copy. Verify the old version can still read the saved settings. Use `spatialhub plugin disable my-plugin` to switch it off. Removing a user copy keeps preferences by default. Only add `--settings` when you intend to discard them.

## Test a change

From a complete Linux source checkout with a Wayland-enabled Ninja build, run `bash tools/test_plugin_api.sh build`. Pass a different build directory as the first argument if needed. The suite builds Hello twice, loads its real C module, reopens settings, checks a failed save, exercises the catalogue and viewer stages, feeds the provider reader, replaces and restores ZIPs, and tests depth and desktop callbacks. It uses isolated profiles and local release fixtures. C and C++ compilers, Python 3, curl, libarchive, unzip, SHA-256 tools, Wayland and systemd development libraries are needed. The independent KConfig read/write test runs when those tools are available.

A passing suite leaves live compositor access, portal consent, VM streaming and GPU transfer behavior to verify on the target machine. Follow the [desktop checklist](PLUGIN-PLASMA.md#test-session-safety) and the [depth contract](PLUGIN-DEPTH.md) before claiming compatibility.
