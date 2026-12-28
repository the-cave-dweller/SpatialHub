#!/usr/bin/env python3
"""Compile a C observer and exercise the real C++ loader on synthetic data only.

Run with python3 tools/test_plugin_depth.py. No viewer, device or network needed.
"""
import os
from pathlib import Path
import subprocess
import tempfile

REPO = Path(__file__).resolve().parents[1]
OBSERVER = r"""
#include <spatialhub/depth.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static const ShpDepthHost *context;
static uint64_t last_time, sequence;
static int mode(const char *s) { return strcmp(getenv("TEST_MODE"), s) == 0; }
static void event(const char *what) { puts(what); }

static void *start(const ShpDepthHost *host) {
  assert(host && host->struct_size >= sizeof(*host) && host->abi_version == SHP_DEPTH_ABI_VERSION);
  assert(!strcmp(host->plugin_id, "inert") && !strcmp(host->desktop, "kde"));
  assert(strstr(host->plugin_dir, "/plugins/inert"));
  assert(strstr(host->config_path, "/plugins/inert.conf"));
  assert(strstr(host->state_dir, "/plugins/inert"));
  event("open");
  if (mode("decline")) return NULL;
  context = host;
  return &sequence;
}
static void observe(void *self, const ShpDepthFrame *f) {
  assert(self == &sequence && f && f->struct_size >= sizeof(*f) && f->abi_version == SHP_DEPTH_ABI_VERSION);
  assert(f->sequence == ++sequence && f->monotonic_ns >= last_time);
  last_time = f->monotonic_ns;
  assert(f->width == 2 && f->height == 2);
  const uint32_t stride = f->source == SHP_DEPTH_DESKTOP ? 2 : 1;
  assert(f->pixel_stride == stride && f->row_stride == 2 * stride);
  const uint8_t expected[] = {0, 1, 128, 255};
  for (uint32_t y = 0; y < f->height; ++y)
    for (uint32_t x = 0; x < f->width; ++x)
      assert(f->samples[y * f->row_stride + x * stride] == expected[y * 2 + x]);
  switch (f->source) {
  case SHP_DEPTH_DESKTOP: event("desktop"); break;
  case SHP_DEPTH_FIXED: event("fixed"); break;
  case SHP_DEPTH_GAME: event("game"); break;
  case SHP_DEPTH_CONVERTER: event("converter"); break;
  default: assert(0);
  }
}
static void stop(void *self) {
  assert(self == &sequence && sequence == 4);
  assert(!strcmp(context->plugin_id, "inert"));
  event("close");
}
const ShpDepthObserver *shp_depth_entry(uint32_t abi) {
  static ShpDepthObserver api = {sizeof(api), SHP_DEPTH_ABI_VERSION, start, observe, stop};
  assert(abi == SHP_DEPTH_ABI_VERSION);
  event("entry");
  if (mode("incompatible")) api.abi_version++;
  if (mode("short")) api.struct_size = 4;
  if (mode("missing")) api.frame = NULL;
  if (mode("null")) return NULL;
  return &api;
}
"""

HOST = r"""
#include "plugin_depth.h"
#include <cassert>
int main() {
  const std::vector<uint8_t> map{0, 1, 128, 255};
  const std::vector<uint8_t> desk{0, 32, 1, 88, 128, 24, 255, 4};
  const std::vector<uint8_t> guide(16, 9);
  plugindepth::Observers observers;
  observers.submit(SHP_DEPTH_FIXED, map, 2, 2);
  observers.open(true);
  assert(observers.active() == (std::string(std::getenv("TEST_MODE")) == "enabled"));
  observers.submit(SHP_DEPTH_DESKTOP, desk, 2, 2, true);
  observers.submit(SHP_DEPTH_FIXED, map, 2, 2, true);
  observers.submit(SHP_DEPTH_CONVERTER, guide, 2, 2);
  observers.submit(SHP_DEPTH_GAME, {}, 2, 2);
  observers.submit(SHP_DEPTH_FIXED, map, 0, 2);
  observers.submit(SHP_DEPTH_FIXED, map, -2, 2);
  observers.submit(SHP_DEPTH_DESKTOP, map, 2, 2);
  observers.submit(SHP_DEPTH_DESKTOP, desk, 2, 2);
  observers.submit(SHP_DEPTH_FIXED, map, 2, 2);
  observers.submit(SHP_DEPTH_GAME, map, 2, 2);
  observers.submit(SHP_DEPTH_CONVERTER, map, 2, 2);
}
"""

with tempfile.TemporaryDirectory(prefix="spatialhub-depth-test-") as temp:
    root = Path(temp)
    plugin = root/"data"/"spatialhub"/"plugins"/"inert"
    plugin.mkdir(parents=True)
    choices = root/"config"/"spatialhub"/"plugins.conf"
    choices.parent.mkdir(parents=True)
    env = dict(HOME=root, XDG_DATA_HOME=root/"data", XDG_CONFIG_HOME=root/"config",
               XDG_STATE_HOME=root/"state", XDG_CURRENT_DESKTOP="vendor:KDE")
    flags = ["-Wall", "-Wextra", "-Werror", "-pedantic"]
    subprocess.run([os.environ.get("CC", "cc"), "-std=c11", *flags, "-Iinclude", "-shared", "-fPIC",
                    "-x", "c", "-", "-o", plugin/"depth.so"], cwd=REPO, input=OBSERVER, text=True, check=True)
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", *flags, "-Isrc", '-DODYSSEYVK_VERSION="4.0"',
                    "-x", "c++", "-", "-ldl", "-o", root/"host"], cwd=REPO, input=HOST, text=True, check=True)

    def check(mode, expected="", choice="enabled=1", abi=1, requirement="viewer", module="depth.so", **extra_env):
        choices.write_text(f"[inert]\n{choice}\n")
        (plugin/"plugin.conf").write_text(
            f"id=inert\nversion=1.0.0\nabi={abi}\nrequires={requirement}\n"
            f"enabled=1\ndepth_observer={module}\n")
        result = subprocess.run([root/"host"], cwd=root, env=dict(env, TEST_MODE=mode, **extra_env),
                                text=True, capture_output=True, timeout=10)
        assert result.returncode == 0 and result.stdout.splitlines() == expected.split(), (mode, result)

    check("disabled", choice="")
    check("disabled", choice="enabled=0")
    check("disabled", SPATIALHUB_PLUGINS="0")
    check("disabled", requirement="desktop:gnome")
    check("disabled", requirement="viewer\nmin_spatialhub=4.1")
    check("disabled", requirement="viewer\nmin_neo=4.1")
    check("disabled", abi=9)
    check("disabled", module="missing.so")
    check("disabled", module="../inert/depth.so")
    (plugin/"link.so").symlink_to(plugin/"depth.so")
    check("disabled", module="link.so")
    print("PASS opt-in, master switch, desktop, version, manifest ABI and unsafe module paths")
    for kind in ("short", "incompatible", "missing", "null"):
        check(kind, "entry")
    check("decline", "entry open")
    print("PASS descriptor size, observer ABI, missing callback, null descriptor and declined startup")
    check("enabled", "entry open desktop fixed game converter close", requirement="desktop:kde viewer")
    print("PASS C ABI lifetime, source, range, strides, sequence, timestamps, lock and invalid input suppression")
