"""One-login guard. Failures leave the packaged Plasma service command in place."""
import hashlib,json,os,re,shlex,shutil,sys,time
from pathlib import Path
here=Path(__file__).resolve().parent
sys.path.insert(0,str(here))
import hardware
SERVICE='plasma-kwin_wayland.service'
UNIT=Path('/usr/lib/systemd/user')/SERVICE
UNIT_HASH='7b9e88ff3ef0649e503f74fc984c126f7ede0929283d224e9b5e547b798d5458'
BASE=Path('.config/spatialhub/kwin-trial')
BIN=Path('/usr/bin')
def config(home):
    return home/'.config/systemd/user'/(SERVICE+'.d')/'90-spatialhub-zink-once.conf'
def unit(key):
    if not re.fullmatch('[a-f0-9]{24}',key):raise ValueError('invalid activation ID')
    return f"""# SpatialHub KWin trial {key}
[Service]
ExecStartPre=-/usr/bin/timeout -k 1 6 /usr/bin/python3 -ISB "%h/{BASE}/{key}/profile_gate.py"
EnvironmentFile=-%t/spatialhub-kwin-{key}/wrapper.env
ExecStartPost=-/usr/bin/rm -f -- %t/spatialhub-kwin-{key}/wrapper.env
ExecStopPost=-/usr/bin/rm -f -- %t/spatialhub-kwin-{key}/wrapper.env
"""
def digest(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()
def snapshot(env):
    topo,_=hardware.select(environment=env)
    if not topo or not UNIT.is_file() or digest(UNIT)!=UNIT_HASH:return None
    card,node,outputs=topo
    drm=Path('/sys/class/drm')
    monitors={}
    for o in outputs:
        edid=(drm/o/'edid').read_bytes()
        if len(edid)<128:return None
        monitors[o]=hashlib.sha256(edid).hexdigest()
    driver=Path('/sys/module/nvidia/version').read_text().strip()
    if driver!='620.85.02':return None
    # Require the same software stack as the physical probe. No probing other vendors.
    paths=[BIN/'kwin_wayland',BIN/'kwin_wayland_wrapper',Path('/usr/lib/libkwin.so.6'),
           Path('/usr/lib/libgbm.so.1'),Path('/usr/lib/libEGL_mesa.so.0'),
           Path('/usr/lib/libgallium-26.3.2-arch3.3.so')]
    if not all(p.is_file() for p in paths):return None
    stack={str(p):digest(p) for p in paths}
    if stack[str(paths[0])]!='f0867ab7969817d04281ed4ff9991b90ce1e16bc4ac84bcfe657c473dbd0e825':return None
    if stack[str(paths[1])]!='1a06286a12727327dd3d05bc26112457e1810ff54fc107f79b7da2a1fd78729f':return None
    settings=Path.home()/'.config/kwinoutputconfig.json'
    return dict(driver=driver,stack=stack,monitors=monitors,node=node,card=card,
                output_settings=digest(settings) if settings.is_file() else None)
def write(path,text,executable=False):
    with path.open('x') as fp:fp.write(text)
    path.chmod(0o700 if executable else 0o600)
def stage(home,runtime,key,expected,actual,env,binpath=BIN):
    drop=config(home)
    if drop.is_symlink() or not drop.is_file() or drop.read_text()!=unit(key):return
    # Consume the request before allowing anything to reach the compositor.
    drop.unlink()
    if callable(actual):actual=actual()
    if not actual or actual!=expected['snapshot'] or not 0<expected['deadline']-time.time()<=86400:return
    if any(k in env for k in hardware.TUNING) or env.get('XDG_SESSION_TYPE')!='wayland':return
    path=env.get('PATH','')
    if not re.fullmatch(r'/[-_./a-zA-Z0-9+]+(:/[-_./a-zA-Z0-9+]+)*',path):return
    if not re.fullmatch(r'/[-_./a-zA-Z0-9]+',str(runtime)):return
    if runtime.is_symlink() or runtime.stat().st_uid!=os.getuid() or runtime.stat().st_mode&0o077:return
    for exe in ('kwin_wayland','Xwayland'):
        match=shutil.which(exe,path=path)
        if not match or not Path(match).samefile(binpath/exe):return
    node=actual['node']
    if not re.fullmatch('renderD[0-9]+',node):return
    dest=runtime/('spatialhub-kwin-'+key)
    dest.mkdir(mode=0o700)
    kwin=dest/'bin'
    xwl=dest/'xwl'
    for directory in (kwin,xwl,kwin/'once'):directory.mkdir(mode=0o700)
    # KWinWrapper passes inherited descriptors. Do not replace the wrapper or
    # open another socket. A retry after a failed attempt always runs native.
    write(kwin/'kwin_wayland',f'''#!/usr/bin/sh
prefix=${{PATH%%:*}}
PATH=${{PATH#*:}}
export PATH
if [ "${{KWIN_RESTART_COUNT+x}}" != x ] && [ "$1" = --wayland-fd ] &&
   [ -n "$2" ] && [ "$3" = --socket ] && /usr/bin/rmdir -- "$prefix/once" 2>/dev/null; then
    PATH={shlex.quote(str(xwl))}:$PATH
    export PATH GBM_BACKEND=dri MESA_LOADER_DRIVER_OVERRIDE=zink KWIN_RENDER_NODES=/dev/dri/{node}
fi
exec {shlex.quote(str(binpath/'kwin_wayland'))} "$@"
''',True)
    write(xwl/'Xwayland',f'''#!/usr/bin/sh
PATH=${{PATH#*:}}
export PATH
unset GBM_BACKEND MESA_LOADER_DRIVER_OVERRIDE KWIN_RENDER_NODES
exec {shlex.quote(str(binpath/'Xwayland'))} "$@"
''',True)
    if not all(os.access(f,os.X_OK) for f in (kwin/'kwin_wayland',xwl/'Xwayland')):return
    write(dest/'pending','PATH='+str(kwin)+':'+path+'\n')
    (dest/'pending').rename(dest/'wrapper.env')
    return dest
def main():
    os.umask(0o077)
    home=Path.home()
    key=here.name
    if os.getuid()==0 or here!=home/BASE/key or not re.fullmatch('[a-f0-9]{24}',key):return
    expected=json.loads((here/'request.json').read_text())
    runtime=Path(os.environ['XDG_RUNTIME_DIR'])
    active=stage(home,runtime,key,expected,lambda: snapshot(os.environ),os.environ)
    print('SpatialHub KWin trial:', 'armed for one launch' if active else 'using original service')
    if not config(home).exists():
        for name in ('request.json','hardware.py','profile_gate.py'):
            (here/name).unlink(missing_ok=True)
        here.rmdir()
if __name__=='__main__':
    try:main()
    except Exception as e:
        print('SpatialHub KWin trial skipped:',e,file=sys.stderr)
