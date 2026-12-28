# Contributing

Before changing the interface or the runtime, read the [runtime and UI guidelines](docs/RUNTIME-UI.md) (visual system,
interaction, content rules, settings, runtime safety, release process) and the
[performance rules](docs/RUNTIME-PERFORMANCE.md#rules).

## Language

Code is written in **English**; the interface's source strings stay in **Spanish**. ([#6](https://github.com/the-cave-dweller/SpatialHub/issues/6))

| What | Language |
|---|---|
| Identifiers, comments, log messages (`printf`, `fprintf`), commit messages | English, in new code and in the block you are already changing |
| User-facing strings (`idioma::tr`, `idioma::trf`) | Spanish source text, translated in `tools/traducciones.py` and `tools/traducciones_ru.py` |
| `CAMBIOS.md` | English for new releases. Preserve historical notes in their original language. |
| Docs that exist in both languages (`README`, `REFERENCE`/`REFERENCIA`, `MANUAL`/`GUIA`) | Both, using the same command syntax |
| The rest of the docs | English |

- **Do not translate existing Spanish comments wholesale.** Translate a comment when you change the code it describes,
  so that diffs stay readable.
- **Translating a file on its own** is welcome if the commit changes nothing but comments: `tools/same_code.py FILE...`
  must say "same" for every file. Leave files that open pull requests are changing for later.
- **Do not rename existing identifiers, setting keys or environment variables** just to translate them:
  `serve.conf`, scripts and users depend on them. Commands and their options are the exception: they are English only
  (2.6.29), with no Spanish aliases.
- **Log lines:** keep the leading tag (`[fps]`, `[fg]`, `[red]`…) when you reword one, and search the repository
  (`src/`, `tools/`, `systemd/`) for code that reads it before changing the rest.
- **Quotes** from a request may stay in the language they were written in.

Check what you are adding before you commit:

```bash
python3 tools/check_english.py            # working tree and index against HEAD
python3 tools/check_english.py main..HEAD # commits: their diff and their messages
python3 tools/same_code.py src/motas.h   # comment-only changes: the code is identical
python3 tools/traducciones.py revisar     # every interface string is translated
```

`check_english.py` is a heuristic: it lists added comments, log messages and commit messages that look Spanish.

## Public commands and compatibility

Use **SpatialHub** for the Linux runtime and **ShaderHub** for its regular-display interface. The command names are `spatialhub` for the main ELF, `spatialhub-panel` for the hub, and `spatialhub-workshop` for the optional Qt 6 workshop. Commands, subcommands and options are English only, in code, scripts, generated files and examples in either language: do not add Spanish aliases, and do not emit `odysseyvk`. Setting keys and values in configuration files keep their spelling.

- Since 2.6.29 the `odysseyvk-panel` and `odysseyvk-ajustes` aliases are not installed. One hidden `odysseyvk` link remains for one transition version: launch options and user units written by 2.6.27 and earlier call it. Through it, `odysseyvk juego` runs `spatialhub game`, logs a deprecation line and asks the service to rewrite the launch options. It is not in the help or the docs, and nothing generates it. The service rewrites what earlier versions wrote (`[migrate]` in its log). 3.0 keeps the link, so users who update straight from 2.6.x still start their games; remove it only once 2.6.x installs are no longer expected. Tools that also support earlier builds should still accept the `odysseyvk` process name.
- Existing Steam launch options and Vulkan loaders use `ODYSSEYVK=1` and the `VK_LAYER_odysseyvk_*` layer IDs. Keep those spellings, the existing `ODYSSEYVK_*` variables, and the accepted aliases of existing commands. The layer built from `capa/spatialhub_layer.cpp` is installed as `VkLayer_odysseyvk_capa.so` with the `VkLayer_odysseyvk_capa.json` manifest. `ODYSSEYVK_BIN` is the executable override used by the screen test.
- `spatialhub game` is the game wrapper in generated Steam launch options and store launchers. The line parser still reads `odysseyvk juego` and rewrites it.
- `spatialhub service` is the public service command. The systemd unit is `odysseyvk-serve.service`. State and user data use the `odysseyvk` directory under their XDG roots (`~/.local/state` and `~/.local/share` by default). User settings and per-unit calibration use `~/.config/spatialhub` and its `calib` subdirectory. Older configurations can still use `~/.config/odysseyvk` as a compatibility path.

Keep desktop integration IDs, saved profiles, calibration lookups and file formats compatible across a rename. In particular, editing public examples does not require renaming any of those on disk.

## Settings ownership

- Put durable defaults and supported mode overrides in the configuration directory. Update `serve.conf`
  through `ajuste::fijarEnServeConf` so saves from the viewer and the settings hub are serialized.
- Keep video and desktop effects separate from game defaults. A game can inherit those defaults or have
  its own settings, and named presets belong to the library of the section that saved them.
- Keep controller mappings separate for desktop, video and game. For a setting that should follow a
  physical display, use `pantallas::keyOf`. For game placement, resolve the saved display identity to
  its current connector when available. Older connector-only selections are also supported.
- Keep temporary UI state that crosses processes in the runtime directory, scoped to the desktop
  session or the relevant window and mode. Keep live commands, snapshots and logs in the state directory.

## Local game smoke check before a release

A change to the layer (`capa/`), the launcher (`spatialhub game`) or the viewer's game path can
slow or break a game that no unit test covers. Before tagging such a release, run the smoke
check on the developer's own machine, with no 3D session or game the user is using:

```sh
python3 tools/smoke_games.py --list          # the installed games it would try
python3 tools/smoke_games.py --all            # or the app IDs to check
```

It launches each game through Steam the way a player does and checks that one copy started,
the window came up, the FPS counted by SpatialHub's layer stays above `--floor` (30), the frame
count never stood still for longer than `--stall` seconds (2), and Smoke
(`capa/feature_guard.h`) reduced or switched nothing off. It closes each game by the PIDs it started and
waits for SpatialHub's session to return to its previous state. It never clicks covers or
launcher buttons, never edits Steam's launch options, and holds
`/var/tmp/spatialhub-bench.lock` only while a game runs. The results go to
`/var/tmp/spatialhub-smoke-<time>/` (`results.json` and one log per game).

Smoke's decisions (Smoke is the layer's crash monitor) are kept in `~/.config/spatialhub/smoke`;
`spatialhub smoke list` shows them, `spatialhub smoke on APPID [FEATURE]` hands a feature back
and `spatialhub smoke keep APPID [FEATURE]` keeps it whole in that game. Its unit test is
`tools/test_feature_guard.cpp`. To watch it act live, `SPATIALHUB_SMOKE_SLOW=depth-copy:20` in a
game's launch options, or the same text in `/tmp/odysseyvk-capa-$UID/smoke-slow` before the game
starts (delete it afterwards), adds a synthetic 20 ms to each frame in which the depth is copied.

When a game dies, Smoke classifies the end in `spatialhub game` (`src/crash_report.h`, from the
session's timeline in `capa/crash_timeline.h`), stores it in `~/.local/state/odysseyvk/crashes`
and the service asks before anything else happens; `spatialhub crash list|show|report|dismiss`
works from a terminal. Its tests are `tools/test_crash_report.cpp` (classification, steps and
the anonymiser on sample logs) and `tools/test_crash_report_panel.sh BUILD` (the report page,
with a Ninja build folder). Test it with stand-in scripts that write the timeline and kill
themselves, never with a real game.

## Prebuilt packages

The distribution workflow builds on pushes to `main`. It uploads the source installer's
archives to the `paquetes` pre-release and keeps the seven native CI artifacts for seven
days. The retention change applies to new artifacts. A release maintainer can reuse an
existing successful run while its artifacts are available.

### Prepare native release assets

From a checkout containing the chosen commit, supply the distribution workflow run ID,
its full commit SHA, and a new local directory. The download requires GitHub CLI with
Actions read access. Both forms print the verified JSON manifest to standard output.

```sh
python3 tools/verify-native-release.py --run-id "$RUN_ID" --sha "$COMMIT" --download ./native-run
python3 tools/verify-native-release.py --run-id "$RUN_ID" --sha "$COMMIT" ./native-run
```

The second command works offline with the saved REST run metadata (`run.json`) and the
original `native-0` through `native-6` directories. Keep these together as one trusted
download. The expected version comes from `VERSION` at the full commit. Each artifact
must contain the x86-64 `spatialhub` package and, since 3.0, the `spatialhub-workshop`
package built with it, each with its matching checksum. The Fedora rolling slot uses
the version in its filename and must be distinct from Fedora 44. The manifest lists the
tag, intended release URL, artifact directories, package names and SHA-256 digests.

For an approved release candidate, use the draft for the manifest's tag, creating it
explicitly if necessary. Confirm the repository's tag points to the manifest commit.
Attach every listed package (fourteen with the workshop) and its checksum to that draft. To compare GitHub's uploaded asset digests
with the local files, use a checkout containing the repository tag and save the draft's
REST metadata by its numeric release ID (requires read access to the draft).

```sh
gh api "repos/the-cave-dweller/SpatialHub/releases/$RELEASE_ID" > draft.json
python3 tools/verify-native-release.py --run-id "$RUN_ID" --sha "$COMMIT" --draft-json draft.json ./native-run
```

Run the draft check again with fresh metadata after any asset change. Publication as
the stable latest release is a separate maintainer approval. Native installations use
the assets of that versioned release with the distribution's package manager.

Run the offline fixtures with `python3 tools/tests/test_native_release.py -v`.

## License and commits

From 4.0, the author's work in SpatialHub is covered by the
[SpatialHub Personal Use License 1.0](LICENSE). Its section 3 welcomes contributions.
Earlier versions and other contributors' work keep their [existing licenses](LICENSES/README).

The people who publish a change sign it. The author and committer of each commit, and any
`Signed-off-by` or `Co-authored-by` trailer, name the people who publish that change and
answer for it. Before you push, check the author, committer, trailers, source headers, pull
request text and release files, and turn off credits that a tool adds by itself. Preserve
existing credits, mandatory disclosures and third-party notices.

Describe how you tested the change and identify the permissions you can grant. You retain
your copyright. The maintainer must obtain permission for the intended uses before including
a submission. Keep all applicable notices and licenses intact.

## Independent plugins

You can distribute a separate plugin under your own license. Keep its notices with the module. See [section 6.1](LICENSE). Changes submitted to the host still follow the contribution rules above.

## Linux releases

Every push to `main` builds the runtime and Workshop on seven distribution images.
The publication job first checks every package, launcher manifest and archive.
Only successful builds refresh the rolling `paquetes` channel, including the old Arch filename.

For a stable release, update `VERSION` and `CAMBIOS.md` and add the English release body
in `docs/releases/v<VERSION>.md` in the same push. Start it with the existing donation
button and use versioned links. Leave the tag to the workflow. It only promotes a newer
version from the current tip of `main`, after checking all 28 uploaded files in the draft.
A push without matching notes updates only the rolling channel. Existing stable tags stay
in place. A retry can reuse a matching draft for the same commit. Review any conflicting
draft or tag before proceeding.
