#!/bin/sh
# (2.7.15) Run by the native packages after installing or upgrading (Arch's .INSTALL, the deb's postinst, the rpm's %post).
# NVIDIA's driver gives the viewer's queue high or real time priority on the card only to a process with CAP_SYS_NICE.
# odysseyvk-priority carries it and hands it to the viewer as an ambient capability, which the viewer drops once it has
# its queue (src/linux/priority.cpp says why not the main binary: a file capability puts it in secure-exec mode, without
# LD_PRELOAD, LD_LIBRARY_PATH or core dumps). install.sh has always set it; the packages did not, so every viewer
# installed from one ran at normal priority. A package manager replaces the file on each upgrade, which drops the
# capability, so it is set again every time. Nothing here may make the install fail.
helper=/usr/lib/odysseyvk/odysseyvk-priority
[ -x "$helper" ] || exit 0
for tool in setcap /usr/sbin/setcap /sbin/setcap /usr/bin/setcap; do
  if command -v "$tool" >/dev/null 2>&1; then
    "$tool" cap_sys_nice=p "$helper" 2>/dev/null && exit 0
    echo "spatialhub: setcap failed on $helper; the viewer runs at normal priority on the card" >&2
    exit 0
  fi
done
echo "spatialhub: setcap not found (libcap); the viewer runs at normal priority on the card" >&2
exit 0
