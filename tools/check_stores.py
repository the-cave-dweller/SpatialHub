"""Run with python3 tools/check_stores.py. Only the store adapter and its
dependencies are compiled. Each fixture gets a fresh HOME and an explicit
environment. The inert commands are inspected, never executed."""
import json
import os
from pathlib import Path
import sqlite3
import subprocess
import sys
import tempfile
import unittest


APPS = {"heroic": "com.heroicgameslauncher.hgl", "lutris": "net.lutris.Lutris",
        "faugus-launcher": "io.github.Faugus.faugus-launcher"}


def put(path, value):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(value if isinstance(value, str) else json.dumps(value))
    return path


def lutris(data, config, game="first", row=42):
    data.mkdir(parents=True, exist_ok=True)
    with sqlite3.connect(data / "pga.db") as db:
        db.execute("""create table if not exists games (id integer primary key, name, slug, runner,
                      configpath, lastplayed integer, installed integer)""")
        db.execute("insert or replace into games values (?, ?, ?, 'wine', ?, 0, 1)",
                   (row, game, game, game))
    return put(config / "games" / (game + ".yml"),
               "game:\n  args: --user\nsystem:\n  prefix_command: user-wrapper\n"
               "  env:\n    USER_VAR: 'untouched' # user comment\n")


class Stores(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.home = Path(directory.name)
        self.bin = self.home / "bin"
        self.config = self.home / ".config"
        self.data = self.home / ".local/share"
        self.env = {"HOME": str(self.home), "PATH": str(self.bin),
                    "XDG_CACHE_HOME": str(self.home / "cache"), "LC_ALL": "C"}
        for name in [*APPS, "flatpak", "xdg-open", "legendary", "gogdl", "nile"]:
            put(self.bin / name, "#!/bin/sh\nexit 91\n").chmod(0o700)

    def call(self, *args, **env):
        output = subprocess.run([str(driver), *args], env={**self.env, **env}, text=True,
                                capture_output=True, check=True, timeout=10).stdout
        return json.loads(next(line[7:] for line in output.splitlines() if line.startswith("RESULT ")))

    def profiles(self, flat):
        def path(program, kind):
            if flat:
                return self.home / ".var/app" / APPS[program] / kind / program
            return (self.config if kind == "config" else self.data) / program
        heroic = path("heroic", "config")
        put(heroic / "legendaryConfig/legendary/installed.json", {"A+B": {"title": "Epic game"}})
        yml = lutris(path("lutris", "data"), path("lutris", "config"))
        faugus = put(path("faugus-launcher", "data") / "games.json",
                     [{"gameid": "demo", "title": "Demo", "runner": "Linux-Native"}])
        return {"heroic:legendary:A+B": ("heroic", heroic / "GamesConfig/A+B.json"),
                "lutris:42": ("lutris", yml), "faugus:demo": ("faugus-launcher", faugus)}

    def test_local_catalogues_and_clients(self):
        for flat in (False, True):
            with self.subTest(flatpak=flat):
                profiles = self.profiles(flat)
                folder = profiles["heroic:legendary:A+B"][1].parents[1]
                for name, key in (("legendary", "library"), ("gog", "games"), ("nile", "library")):
                    put(folder / "store_cache" / (name + "_library.json"), {key: [
                        {"app_name": "new", "title": "Available"}, {"app_name": "new", "title": "Duplicate"},
                        {"app_name": "dlc", "title": "Extra", "is_dlc": True},
                        {"app_name": "A+B" if name == "legendary" else "", "title": "Installed"}]})
                dbfile = (self.home / ".var/app" / APPS["lutris"] / "data" if flat else self.data) / "lutris/pga.db"
                with sqlite3.connect(dbfile) as db:
                    db.execute("insert into games values (56, 'Available', 'new', 'wine', 'new', 0, 0)")
                    db.execute("insert into games values (57, 'Steam', 'steam', 'steam', 'steam', 0, 0)")
                path = profiles["faugus:demo"][1]
                initial = self.call("list")["revision"]
                put(path, [{"gameid": "demo", "title": "Demo", "runner": "Linux-Native"},
                           {"gameid": "gone", "title": "Other", "runner": "Wine", "installed": False}])
                actual = self.call("list")
                self.assertNotEqual(actual["revision"], initial)
                self.assertCountEqual(profiles, [g["id"] for g in actual["games"]])
                self.assertTrue(all(g.get("installed", True) for g in actual["games"]))
                available = self.call("available")["games"]
                self.assertFalse(any(g["installed"] for g in available))
                self.assertCountEqual([g["id"] for g in available],
                    ["heroic:legendary:new", "heroic:gog:new", "heroic:nile:new", "lutris:56", "faugus:gone"])
                for game, (program, _) in profiles.items():
                    self.assertEqual(self.call("client", game)["command"],
                                     ["flatpak", "run", APPS[program]] if flat else [program])
                if not flat:
                    import shutil
                    shutil.rmtree(self.config)
                    shutil.rmtree(self.data)
        self.assertEqual(self.call("client", "epic:unknown")["command"], [])

    def test_flatpak_with_native_commands_and_empty_native_directories(self):
        for folder in [self.config / "heroic", self.data / "lutris", self.data / "faugus-launcher"]:
            folder.mkdir(parents=True)
        profiles = self.profiles(True)
        self.assertCountEqual(profiles, [g["id"] for g in self.call("list")["games"]])
        for game, (program, file) in profiles.items():
            route = self.call("route", game)
            self.assertEqual(route["command"][:2], ["flatpak", "run"])
            self.assertIn(APPS[program], route["command"])
            self.assertEqual(route["file"], str(file))
        self.assertIn("--env=ODYSSEYVK_GAME_ID=faugus:demo", self.call("route", "faugus:demo")["command"])
        self.assertIn("appName=A%2BB&runner=legendary", self.call("route", "heroic:legendary:A+B")["command"][-1])
        (self.bin / "flatpak").unlink()
        for game in profiles:
            self.assertEqual(self.call("route", game)["command"], [])

    def test_native_xdg_and_native_precedence(self):
        self.profiles(True)
        self.config, self.data = self.home / "config-elsewhere", self.home / "data-elsewhere"
        self.env.update(XDG_CONFIG_HOME=str(self.config), XDG_DATA_HOME=str(self.data))
        profiles = self.profiles(False)
        for game, (program, file) in profiles.items():
            route = self.call("route", game)
            self.assertIn(program, route["command"])
            self.assertNotIn("flatpak", route["command"])
            self.assertEqual(route["file"], str(file))
            (self.data / "flatpak/app" / APPS[program]).mkdir(parents=True)
            (self.bin / program).unlink()
            self.assertEqual(self.call("route", game)["command"], [])

    def test_guesthouse_shortcuts_are_read_only_and_rechecked_at_launch(self):
        launcher = put(self.home / ".local/bin/guesthouse", "#!/bin/sh\nexit 91\n")
        launcher.chmod(0o700)
        put(self.bin / "guesthouse", "#!/bin/sh\nexit 92\n").chmod(0o700)
        self.data = self.home / "data elsewhere"
        self.env.update(XDG_DATA_HOME=str(self.data))
        for machine, program, flags in [
                ("Alpha", r"C:\Games\Ice Valley\play.exe", []),
                ("Beta", "Games/Ice Valley", ["--start-menu"])]:
            with self.subTest(machine=machine):
                app = "guesthouse-" + machine.lower() + "-ice-valley"
                game = "guesthouse:" + app
                put(self.data / "guesthouse/machines" / machine / "machine.json", {})
                icon = put(self.data / "icons/hicolor/64x64/apps" / (app + ".png"), "fixture")
                text = ("[Desktop Entry]\nType=Application\nName=Ice Valley\nCategories=Game;\n"
                        "Exec=unexpected --extra %u\nTryExec=unexpected\n"
                        f"StartupWMClass={app}\nIcon={icon}\nX-Guesthouse-Machine={machine}\n"
                        "X-Guesthouse-Program=" + program.replace("\\", "\\\\") + "\n")
                if flags:
                    text += "X-Guesthouse-Start-Menu=true\n"
                shortcut = put(self.data / "applications" / (app + ".desktop"), text)
                self.assertEqual(self.call("list")["games"], [
                    {"id": game, "name": f"Ice Valley ({machine})", "cover": str(icon)}])
                expected = [str(launcher), "--app", machine, *flags, program]
                route = self.call("route", game)
                self.assertEqual(route["command"], expected)
                self.assertEqual(route["file"], "")
                self.assertFalse(self.call("settings", game, "native", "")["ok"])
                result = self.call("prepare", game)
                self.assertTrue(result["ok"])
                self.assertEqual(result["command"], expected)
                self.assertEqual(shortcut.read_text(), text)
                put(shortcut, text + "Hidden=true\n")
                self.assertEqual(self.call("list")["games"], [])
                self.assertFalse(self.call("prepare", game)["ok"])
                shortcut.unlink()
                self.assertEqual(self.call("route", game)["command"], [])

    def test_offline_inventory_and_warm_metadata(self):
        root = self.config / "heroic"
        put(root / "legendaryConfig/legendary/installed.json",
            {"One": {"title": "First"}, "Extra": {"is_dlc": True}})
        put(root / "gog_store/installed.json", {"installed": [{"appName": "72"}, {"appName": "72"}]})
        put(root / "nile_config/nile/installed.json", [{"id": "AZ", "title": "Installed Amazon"}])
        put(root / "store_cache/nile_library.json", "{")
        put(root / "sideload_apps/library.json", {"games": [
            {"app_name": "mine", "is_installed": True}, {"app_name": "gone", "is_installed": False}]})
        cold = self.call("list")["games"]
        self.assertCountEqual([g["id"] for g in cold], [
            "heroic:legendary:One", "heroic:gog:72", "heroic:nile:AZ", "heroic:sideload:mine"])
        self.assertEqual({g["id"]: g["name"] for g in cold}["heroic:gog:72"], "72")
        cover = put(self.home / "cover.png", "fixture")
        put(root / "store_cache/gog_library.json", {"games": [
            {"app_name": "72", "title": "Library title", "art_square": str(cover)},
            {"app_name": "72", "title": "Duplicate"}, {"app_name": "not-installed"}]})
        put(root / "store_cache/legendary_library.json", {"library": [
            {"app_name": "One", "install": {"is_dlc": True}}, {"app_name": "Extra"}]})
        warm = self.call("list")["games"]
        self.assertCountEqual([g["id"] for g in warm], ["heroic:gog:72", "heroic:nile:AZ", "heroic:sideload:mine"])
        self.assertIn({"id": "heroic:gog:72", "name": "Library title", "cover": str(cover)}, warm)

    def test_warm_client_identity(self):
        pair = dict(HEROIC_APP_NAME="A+B", HEROIC_APP_RUNNER="legendary")
        self.assertEqual(self.call("process", **pair)["id"], "heroic:legendary:A+B")
        self.assertEqual(self.call("process", **pair, ODYSSEYVK_GAME_ID="lutris:42")["id"], "lutris:42")
        for partial in [{}, {"HEROIC_APP_NAME": "A"}, {"HEROIC_APP_RUNNER": "gog"},
                        {"LUTRIS_GAME_UUID": "a-session", "GAME_NAME": "ambiguous"}]:
            self.assertEqual(self.call("process", **partial)["id"], "")

    def test_identification_without_effects_or_bulk_writes(self):
        files = self.profiles(False)
        game = "lutris:42"
        yml = files[game][1]
        untouched = lutris(self.data / "lutris", self.config / "lutris", "second", 43)
        original, other = yml.read_text(), untouched.read_bytes()
        self.assertTrue(self.call("settings", game, "off", "")["current"])
        self.assertEqual(yml.read_text(), original)
        self.assertTrue(self.call("prepare", game)["ok"])
        self.assertEqual(yml.read_text(), original + "    ODYSSEYVK_GAME_ID: 'lutris:42'\n")
        self.assertEqual(untouched.read_bytes(), other)
        stamp = yml.stat()
        self.assertTrue(self.call("prepare", game)["ok"])
        self.assertEqual((stamp.st_ino, stamp.st_mtime_ns), (yml.stat().st_ino, yml.stat().st_mtime_ns))
        self.assertEqual(self.call("prepare", "faugus:demo")["command"][:2],
                         ["env", "ODYSSEYVK_GAME_ID=faugus:demo"])
        self.assertFalse(files["heroic:legendary:A+B"][1].exists())

    def test_optional_lutris_annotation_preserves_launch_and_yaml(self):
        game = "lutris:42"
        yml = self.profiles(False)[game][1]
        command = self.call("route", game)["command"]
        def fallback(**environment):
            result = self.call("prepare", game, **environment)
            self.assertTrue(result["ok"])
            self.assertEqual(result["command"], command)
            self.assertIn("routing could not be attached", result["error"])
        for source in ("system:\n  env: {KEEP: first, SECOND: 'two words'}\n",
                       "system: {env: {KEEP: first}}\n", "{system: {env: {KEEP: first}}}\n"):
            put(yml, source)
            stamp = yml.stat()
            fallback()
            self.assertEqual(yml.read_text(), source)
            self.assertEqual(stamp.st_ino, yml.stat().st_ino)
        yml.unlink()
        fallback()
        self.assertFalse(yml.exists())
        source = "system:\n  env: {}\n"
        put(yml, source)
        blocked = put(self.home / "unavailable-state", "fixture")
        fallback(XDG_STATE_HOME=str(blocked))
        self.assertEqual(yml.read_text(), source)
        if os.geteuid() != 0:
            yml.chmod(0o444)
            fallback()
            self.assertEqual(yml.read_text(), source)
            yml.chmod(0o644)
        for conflict in ("system:\n  env:\n    ODYSSEYVK_GAME_ID: 'lutris:99'\n",
                         "system:\n  env: {KEEP: 'a,b', ODYSSEYVK_GAME_ID: 'lutris:99'}\n"):
            put(yml, conflict)
            result = self.call("prepare", game)
            self.assertFalse(result["ok"])
            self.assertIn("conflicting", result["error"])
            self.assertEqual(result["command"], [])
            self.assertFalse(self.call("settings", game, "effects", "")["ok"])
            self.assertEqual(yml.read_text(), conflict)
        matching = "system:\n  env: {KEEP: first, ODYSSEYVK_GAME_ID: 'lutris:42'}\n"
        put(yml, matching)
        result = self.call("prepare", game)
        self.assertTrue(result["ok"])
        self.assertEqual(result["error"], "")
        self.assertEqual(yml.read_text(), matching)

    def test_lutris_managed_record_and_row_reuse(self):
        yml = self.profiles(False)["lutris:42"][1]
        first = self.call("settings", "lutris:42", "native", "")
        self.assertTrue(first["ok"])
        written = json.loads(first["written"])
        content = yml.read_text()
        for text in ["--user", "user-wrapper", "ENABLE_MAKO=1", "NEURAL_FORGE_ENABLE=1",
                     "spatialhub game", "ODYSSEYVK_GAME_ID=lutris:42"]:
            self.assertIn(text, content)
        self.assertNotIn("gamescope_game_res:", content)
        self.assertTrue(self.call("settings", "lutris:42", "native", first["written"])["current"])
        legacy = {k: v for k, v in written.items() if k != "lutrisGame"}
        self.assertTrue(self.call("settings", "lutris:42", "native", json.dumps(legacy))["ok"])
        replacement = lutris(self.data / "lutris", self.config / "lutris", "replacement profile")
        original = replacement.read_bytes()
        for record, known_binding in [(first["written"], True), (json.dumps(legacy), False)]:
            self.assertFalse(self.call("settings", "lutris:42", "effects", record)["ok"])
            put(self.config / "spatialhub/integraciones.conf", "[lutris:42]\n.written = " + record + "\n")
            result = self.call("prepare", "lutris:42")
            self.assertEqual(result["ok"], not known_binding)
            self.assertIn("profile changed" if known_binding else "routing could not be attached", result["error"])
            self.assertEqual(replacement.read_bytes(), original)

    def test_heroic_and_faugus_keep_user_wrappers_in_native_gamescope(self):
        profiles = self.profiles(False)
        hero, faugus = "heroic:legendary:A+B", "faugus:demo"
        heroic_file, faugus_file = profiles[hero][1], profiles[faugus][1]
        user_wrapper = {"exe": "user-wrapper", "args": "--user"}
        put(heroic_file, {"A+B": {"wrapperOptions": [user_wrapper], "launcherArgs": "--original",
                                  "enviromentOptions": [{"key": "USER_ENV", "value": "keep me"}]}})
        put(faugus_file, [{"gameid": "demo", "runner": "Linux-Native", "launch_arguments": "user-wrapper",
                           "game_arguments": "--original"}])
        for game, path in [(hero, heroic_file), (faugus, faugus_file)]:
            written = self.call("settings", game, "native", "")["written"]
            stamp = path.stat()
            self.assertTrue(self.call("settings", game, "native", written)["current"])
            self.assertEqual((stamp.st_ino, stamp.st_mtime_ns), (path.stat().st_ino, path.stat().st_mtime_ns))
        h = json.loads(heroic_file.read_text())["A+B"]
        self.assertTrue(h["gamescope"]["enableUpscaling"])
        self.assertEqual(h["gamescope"]["gameWidth"], "")
        self.assertEqual(h["launcherArgs"], "--original --fixture")
        self.assertEqual(h["enviromentOptions"], [{"key": "USER_ENV", "value": "keep me"}])
        env, wrapper, user = h["wrapperOptions"]
        self.assertEqual(env["exe"], "env")
        self.assertIn("ENABLE_MAKO=1 NEURAL_FORGE_ENABLE=1", env["args"])
        self.assertEqual(wrapper, {"exe": "spatialhub", "args": "game"})
        self.assertEqual(user, user_wrapper)
        f = json.loads(faugus_file.read_text())[0]
        self.assertEqual(f["game_arguments"], "--original --fixture")
        self.assertIn("user-wrapper gamescope -f --force-grab-cursor -r 60 -- env ENABLE_MAKO=1 "
                      "NEURAL_FORGE_ENABLE=1 ODYSSEYVK_GAME_ID=faugus:demo spatialhub game", f["launch_arguments"])

    def test_steam_flatpak_user_install(self):
        base = self.home / "custom-flatpak"
        (base / "app/com.valvesoftware.Steam").mkdir(parents=True)
        self.assertTrue(self.call("steam-flatpak", FLATPAK_USER_DIR=str(base))["installed"])

    def test_direct_account_id_from_offline_cache(self):
        # Keep the identity-only assertion independent of the physical output.
        # A display on another GPU legitimately adds Vulkan and DXVK selectors.
        pci = self.call("default-card").get("pci")
        if pci:
            put(self.config / "spatialhub/integraciones.conf", f"[todos]\ntarjeta_render = {pci}\n")
        for store in ("epic", "gog", "amazon"):
            game = store + ":chosen"
            put(self.home / "cache/spatialhub/stores" / (store + ".json"),
                {"games": [{"id": "chosen", "installed": True, "platform": "linux"}]})
            if store == "gog":
                put(self.config / "spatialhub/stores/gog/installed.json",
                    [{"id": "chosen", "path": str(self.home / "installed-game"), "platform": "linux"}])
            cmd = self.call("route", game)["command"]
            self.assertIn("--wrapper", cmd)
            wrapper = cmd[cmd.index("--wrapper") + 1]
            self.assertIn("ODYSSEYVK_GAME_ID=" + game, wrapper.split())
            self.assertNotIn("NEURAL_FORGE_ENABLE", wrapper)
            self.assertNotIn("ODYSSEYVK=1", wrapper)
            system_layers = [Path(d) / "VkLayer_MAKO_render.json" for d in
                             ["/usr/share/vulkan/implicit_layer.d", "/usr/local/share/vulkan/implicit_layer.d",
                              "/etc/vulkan/implicit_layer.d"]]
            if not any(layer.exists() for layer in system_layers):
                self.assertEqual(wrapper, "env ODYSSEYVK_GAME_ID=" + game)
            self.assertNotIn("heroic", cmd)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="spatialhub-check-stores-") as build:
        if len(sys.argv) >= 3 and sys.argv[1] == "--driver":
            driver = Path(sys.argv[2]).resolve()
            del sys.argv[1:3]
        else:
            root = Path(__file__).resolve().parents[1]
            driver = Path(build) / "check_stores"
            sources = ["stores", "accounts", "json_mini", "integraciones", "anticheat", "mako", "ajuste", "idioma", "util"]
            subprocess.run(["g++", "-std=c++17", "-O1", "-ffunction-sections", "-fdata-sections",
                            "-Wl,--gc-sections", "-Isrc", "tools/check_stores.cpp",
                            *[f"src/{name}.cpp" for name in sources], "-ldl", "-lpthread", "-o", str(driver)],
                           cwd=root, env={"HOME": build, "TMPDIR": build, "PATH": os.defpath}, check=True)
        unittest.main()
