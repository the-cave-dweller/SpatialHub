"""Run with dbus-run-session -- python3 -B tools/test_spectacle_recording.py"""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

import dbus
import dbus.service
import dbus.mainloop.glib
from gi.repository import GLib

dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
bus = dbus.SessionBus()
watcher = dbus.service.BusName("org.kde.StatusNotifierWatcher",bus,do_not_queue=True)
item_name = bus.get_unique_name() + "/StatusNotifierItem"
state = {}


class Indicator(dbus.service.Object):
    @dbus.service.method("org.freedesktop.DBus.Properties",in_signature="ss",out_signature="v")
    def Get(self,interface,name):
        if interface=="org.kde.StatusNotifierWatcher" and name=="RegisteredStatusNotifierItems":
            return dbus.Array(state["items"],signature="s")
        assert interface=="org.kde.StatusNotifierItem"
        return dbus.String(state[name])


watch = Indicator(bus, "/StatusNotifierWatcher")
item = Indicator(bus, "/StatusNotifierItem")
with tempfile.TemporaryDirectory() as folder:
    probe = Path(folder)/"probe"
    subprocess.run(["c++","-std=c++17","-DHAVE_SDBUS","-Isrc","-x","c++","-","-lsystemd","-o",probe],
                   input=r"""
#include "linux/spectacle_recording.h"
#include <cstdio>
int main(int argc, char **argv) {
  sd_bus *bus = nullptr;
  if (sd_bus_open_user(&bus)<0) return 2;
  std::puts(uipresentation::trayRecording(bus,argv[1]) ? "yes" : "no");
  sd_bus_flush_close_unref(bus);
}
""", text=True, check=True)
    ctx = GLib.MainContext.default()
    for items, category, status, binary, expected in [
        ([], "SystemServices", "Active", sys.executable, "no"),
        ([item_name], "SystemServices", "Passive", sys.executable, "no"),
        ([item_name], "ApplicationStatus", "Active", sys.executable, "no"),
        ([item_name], "SystemServices", "Active", "/usr/bin/false", "no"),
        ([item_name], "SystemServices", "Active", sys.executable, "yes"),
        ([], "SystemServices", "Active", sys.executable, "no"),
    ]:
        state.update(items=items, Category=category, Status=status)
        proc = subprocess.Popen([probe,binary], stdout=subprocess.PIPE,text=True)
        while proc.poll() is None:
            ctx.iteration(False)
        assert proc.returncode==0 and proc.stdout.read().strip()==expected, expected
    print("Verified idle, passive, unrelated, wrong binary, recording and completion on private bus")
