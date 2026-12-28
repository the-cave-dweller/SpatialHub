"""User-operated KWin trial. No change to Plasma until an explicit "once" action."""
import fcntl,json,os,re,secrets,shutil,subprocess as sp,sys,tempfile,time
from pathlib import Path
here=Path(__file__).resolve().parent
sys.path.insert(0,str(here))
import profile_gate as gate
import hardware
HOME=Path.home()
systemctl=['/usr/bin/systemctl','--user']
def reload_manager():
    sp.run(systemctl+['daemon-reload'],timeout=9,check=True)
def pending(home):
    p=gate.config(home)
    if p.is_symlink():raise RuntimeError('Hay un enlace ajeno en la ruta de prueba.')
    if not p.exists():return None
    data=p.read_text()
    m=re.match(r'# SpatialHub KWin trial ([a-f0-9]{24})\n',data)
    if not m or data!=gate.unit(m[1]):raise RuntimeError('Hay otra configuración en la ruta de prueba. Se conserva.')
    return m[1]
def cleanup(home,key):
    folder=home/gate.BASE/key
    if not folder.exists() or folder.is_symlink():return
    for f in ['hardware.py','profile_gate.py','request.json']:
        (folder/f).unlink(missing_ok=True)
    try:folder.rmdir()
    except OSError:pass
def disarm(home,reload=reload_manager):
    key=pending(home)
    if not key:return False
    gate.config(home).unlink()
    cleanup(home,key)
    reload()
    return True
def arm(home,snap,reload=reload_manager):
    if not snap or pending(home):raise RuntimeError('No se puede programar otra prueba.')
    drop=gate.config(home)
    key=secrets.token_hex(12)
    folder=home/gate.BASE/key
    folder.mkdir(mode=0o700,exist_ok=False,parents=True)
    try:
        for f in ('hardware.py','profile_gate.py'):gate.write(folder/f,(here/f).read_text())
        gate.write(folder/'request.json',json.dumps(dict(snapshot=snap,deadline=time.time()+86400)))
        drop.parent.mkdir(mode=0o700,exist_ok=True,parents=True)
        temp=folder/'trial.conf'
        gate.write(temp,gate.unit(key))
        # A hard link will not clobber files created by another tool.
        os.link(temp,drop)
        temp.unlink()
        reload()
    except BaseException:
        if not drop.is_symlink() and drop.is_file() and drop.read_text()==gate.unit(key):
            drop.unlink()
        (folder/'trial.conf').unlink(missing_ok=True)
        cleanup(home,key)
        raise
def compatible(a,b):
    def active(s):
        return sorted(re.findall(r'^ACTIVE ([A-Z0-9]{4}) (\d+) (\d+)$',s,re.M))
    def passed(s):
        return set(next((x.split()[1:] for x in s.splitlines() if x.startswith('PASSED ')),[]))
    current=active(a)
    return bool(current and current==active(b) and
                ({'XR24','AR24'}|{x[0] for x in current}) <= (passed(a)&passed(b)))
def support():
    if os.getenv('XDG_SESSION_TYPE')!='wayland' or not os.getenv('WAYLAND_DISPLAY'):
        return 'Abre el selector en Plasma Wayland.'
    if Path(os.getenv('XDG_CONFIG_HOME') or HOME/'.config')!=HOME/'.config':
        return 'La ubicación de configuración es personalizada.'
    topo,_=hardware.select()
    if not topo:return 'GPU fuera de la prueba, equipo mixto o ajustes gráficos personalizados.'
    if not gate.snapshot(os.environ):return 'Esta versión de KWin, Mesa o NVIDIA queda fuera de la prueba.'
    return None
def command(args):
    return sp.check_output(args,text=True,timeout=7,stderr=sp.DEVNULL).strip()
def check_service():
    info=command(['/usr/bin/qdbus6','org.kde.KWin','/KWin','supportInformation'])
    if not all(s in info for s in ('KWin version: 6.8.4','Name: DRM','Compositing is active',
                                   'OpenGL renderer string: NVIDIA GeForce RTX 5080/')):
        raise RuntimeError('Se necesita KWin nativo 6.8.4 en la RTX 5080.')
    def prop(name):
        return command(systemctl+['show',gate.SERVICE,'--value','--property='+name])
    if (prop('FragmentPath')!=str(gate.UNIT) or prop('DropInPaths') or prop('ActiveState')!='active'
        or prop('NeedDaemonReload')!='no'):
        raise RuntimeError('KWin usa un servicio distinto o tiene cambios pendientes.')
def probe():
    lock=Path('/var/tmp/spatialhub-bench.lock')
    if not lock.exists():return probe_displays()
    fd=os.open(lock,os.O_RDONLY|os.O_CLOEXEC|os.O_NOFOLLOW|os.O_NONBLOCK)
    try:
        try:fcntl.flock(fd,fcntl.LOCK_EX|fcntl.LOCK_NB)
        except BlockingIOError:raise RuntimeError('Hay otra prueba gráfica en curso.')
        return probe_displays()
    finally:os.close(fd)
def probe_displays():
    snap=gate.snapshot(os.environ)
    if not snap:raise RuntimeError('No se confirmó la configuración de la GPU.')
    logs=[]
    with tempfile.TemporaryDirectory(prefix='spatialhub-gbm-') as tmp:
        for mode in ('native','zink'):
            d=Path(tmp)/mode
            d.mkdir(mode=0o700)
            (d/'home').mkdir()
            env=dict(HOME=str(d/'home'),XDG_RUNTIME_DIR=str(d),LANG='C.UTF-8',PATH='/usr/bin:/bin')
            p=sp.run(['/usr/bin/timeout','-k','2','16','/usr/bin/python3','-IBu',str(here/'scanout.py'),mode],
                     env=env,capture_output=True,text=True,errors='replace',timeout=23)
            print(mode,flush=True)
            print('\n'.join(s for s in p.stdout.splitlines() if s.startswith(('ACTIVE ','PASSED ','ERROR ','FAIL '))))
            if p.returncode:raise RuntimeError('Falló la comprobación de los formatos activos. Se mantiene KWin nativo.')
            logs.append(p.stdout)
    if not compatible(*logs) or snap!=gate.snapshot(os.environ):
        raise RuntimeError('Cambió una pantalla o su formato. Se mantiene KWin nativo.')
    return snap
def effects():
    local=here.parents[3]/'SpatialHub/bin/spatialhub-panel'
    exe=str(local) if local.is_file() else shutil.which('spatialhub-panel')
    if not exe:raise RuntimeError('No se encontró el panel de SpatialHub.')
    os.execv(exe,[exe,'--desktop-effects'])
def status():
    if pending(HOME):return 'Hay una prueba pendiente para el próximo inicio de Plasma.'
    reason=support()
    if reason:return 'No hay una prueba pendiente. '+reason
    info=command(['/usr/bin/qdbus6','org.kde.KWin','/KWin','supportInformation'])
    renderer=next((s.partition(': ')[2] for s in info.splitlines() if s.startswith('OpenGL renderer string:')),'sin datos')
    return 'KWin actual · '+renderer+'\nNo hay una prueba pendiente.'
def choose():
    entries=['effects','Full 3D · abrir efectos de SpatialHub sin cambiar KWin']
    if pending(HOME):entries+=['cancel','Conservar KWin nativo en el próximo inicio']
    elif not support():
        entries+=['check','Comprobar las pantallas sin modificar Plasma',
                  'once','Zink en Plasma · probar en el próximo inicio de sesión']
    p=sp.run(['/usr/bin/kdialog','--title','SpatialHub · Composición','--menu',status(),*entries],
             text=True,capture_output=True)
    return p.stdout.strip() if p.returncode==0 else ''
def action(mode):
    if not mode:return ''
    if mode=='effects':effects()
    if mode=='status':return status()
    if mode=='cancel':
        return ('Prueba cancelada.' if disarm(HOME) else 'No hay una prueba pendiente.')+' La sesión actual sigue igual.'
    if mode not in ('check','once'):raise RuntimeError('Opciones disponibles · menu, effects, check, once, cancel, status.')
    reason=support()
    if reason:raise RuntimeError('Se conserva el controlador actual. '+reason)
    if mode=='once':check_service()
    snap=probe()
    if mode=='check':return 'Los formatos activos pasaron la comprobación. La sesión actual sigue igual.'
    check_service()
    arm(HOME,snap)
    return ('Zink se probará una vez en el próximo inicio de Plasma, dentro de 24 horas. '
            'Guarda tu trabajo antes de cerrar sesión. El inicio posterior vuelve al controlador habitual.')
if __name__=='__main__':
    if os.getuid()==0:sys.exit('Usa tu cuenta de Plasma sin sudo.')
    if len(sys.argv)>2:sys.exit(2)
    mode=sys.argv[1] if len(sys.argv)==2 else 'menu'
    gui=mode=='menu' and Path('/usr/bin/kdialog').is_file() and bool(os.getenv('WAYLAND_DISPLAY'))
    rc=0
    try:
        if mode=='menu':mode=choose() if gui else 'status'
        if mode=='once' and gui:
            confirm=sp.run(['/usr/bin/kdialog','--title','Prueba experimental de KWin','--menu',
                        'Se aplicará solo a tu cuenta durante un inicio de Plasma. Puede fallar la imagen o el HDR. '
                        'La prueba anterior falló con XB30 y funcionó con AB4H. '
                        'Si KWin se bloquea antes de poder entrar, reinicia para volver al modo habitual. '
                        'La sesión actual seguirá abierta.',
                        'back','Conservar KWin nativo','accept','Preparar Zink para un inicio de sesión'],
                        capture_output=True,text=True)
            if confirm.returncode or confirm.stdout.strip()!='accept':sys.exit(0)
        msg=action(mode)
    except (OSError,ValueError,RuntimeError,sp.SubprocessError) as exc:
        msg='No se completó la operación. '+str(exc)
        rc=1
    if msg:
        print(msg)
        if gui:sp.call(['/usr/bin/kdialog','--title','SpatialHub · Composición','--error' if rc else '--msgbox',msg])
    sys.exit(rc)
