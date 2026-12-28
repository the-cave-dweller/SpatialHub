"""Exercise the packaged wrapper with a mock child in a private user home and bus."""
from pathlib import Path
import os,sys,tempfile,time,subprocess as sp
here=Path(__file__).resolve().parent
sys.path.insert(0,str(here))
import profile_gate as g
with tempfile.TemporaryDirectory() as d:
    home=Path(d)
    binpath=home/'bin'
    binpath.mkdir()
    runtime=home/'run'
    runtime.mkdir(mode=0o700)
    env={'HOME':d,'XDG_CONFIG_HOME':d+'/.config','XDG_RUNTIME_DIR':str(runtime),
         'PATH':str(binpath)+':/usr/bin','XDG_SESSION_TYPE':'wayland','LANG':'C.UTF-8'}
    fake=binpath/'kwin_wayland'
    g.write(fake,'''#!/usr/bin/sh
test "$1" = --wayland-fd && test -S "/proc/self/fd/$2" && test "$3" = --socket || exit 13
echo "attempt ${KWIN_RESTART_COUNT-first} ${MESA_LOADER_DRIVER_OVERRIDE-native} ${GBM_BACKEND-default} ${KWIN_RENDER_NODES-auto}" >> "$HOME/results"
if [ -z "${KWIN_RESTART_COUNT+x}" ];then exit 1;fi
exit 0
''',True)
    (binpath/'Xwayland').symlink_to(fake)
    drop=g.config(home)
    drop.parent.mkdir(parents=True)
    key='3'*24
    drop.write_text(g.unit(key))
    result=sp.run(['/usr/bin/systemd-analyze','--user','verify',str(g.UNIT)],env=env,capture_output=True,text=True,timeout=6)
    print('verify',result.returncode,result.stderr[:500])
    assert result.returncode==0
    snap={'node':'renderD135'}
    dest=g.stage(home,runtime,key,dict(snapshot=snap,deadline=time.time()+15),snap,env,binpath)
    env.update(PATH=(dest/'wrapper.env').read_text().strip()[5:], KWIN_COMPOSE='Q')
    # No real X socket or display. Even if the mock is not found only allow the virtual backend.
    sp.run(['/usr/bin/dbus-run-session','--','/usr/bin/kwin_wayland_wrapper','--virtual',
            '--no-lockscreen','--no-global-shortcuts'],env=env,timeout=6,check=True)
    seen=(home/'results').read_text().splitlines()
    print(*seen,sep='\n')
    assert seen==['attempt first zink dri /dev/dri/renderD135','attempt 1 native default auto']
    print('PASS stock wrapper and native fallback with simulated child failure')
