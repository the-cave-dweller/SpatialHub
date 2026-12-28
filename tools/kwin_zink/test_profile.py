"""Run only against throwaway directories, simulated service environment and fake programs."""
import os,sys,tempfile,subprocess as sp,json,time,shutil
from pathlib import Path
here=Path(__file__).resolve().parent
sys.path.insert(0,str(here))
import profile_gate as gate
key='a'*24
def fake(path):
    path.write_text("""#!/usr/bin/sh
printf '%s\\n' "$0" "$@" "$PATH" "${GBM_BACKEND:-none}" "${MESA_LOADER_DRIVER_OVERRIDE:-none}" "${KWIN_RENDER_NODES:-none}"
if [ -n "${CHECK_FD:-}" ];then test -e "/proc/self/fd/$CHECK_FD" || exit 19;fi
""")
    path.chmod(0o700)
def run(case,ok=True,**changes):
    with tempfile.TemporaryDirectory() as d:
        home=Path(d)
        run=home/'runtime'
        run.mkdir(mode=0o700)
        bin=home/'bin'
        bin.mkdir()
        for p in ('kwin_wayland','Xwayland'):fake(bin/p)
        env={'HOME':d,'PATH':str(bin)+':/usr/bin','XDG_RUNTIME_DIR':str(run),'XDG_SESSION_TYPE':'wayland'}
        drop=gate.config(home)
        drop.parent.mkdir(parents=True)
        drop.write_text(gate.unit(key))
        snap={'node':'renderD141','verified':'nvidia'}
        wanted={'snapshot':snap,'deadline':time.time()+3600}
        if changes.get('different'):wanted['snapshot']={'node':'renderD122'}
        if changes.get('expired'):wanted['deadline']=time.time()-1
        if changes.get('foreign'):drop.write_text('[Service]\n# other user configuration\n')
        if changes.get('no_marker'):drop.unlink()
        if changes.get('no_path'):env.pop('PATH')
        if changes.get('unsafe_path'):env['PATH']='.:/usr/bin'
        if changes.get('existing'):env['GBM_BACKEND']='native'
        if changes.get('nonwayland'):env['XDG_SESSION_TYPE']='x11'
        actual=None if changes.get('amd') else snap
        dest=gate.stage(home,run,key,wanted,actual,env,bin)
        if changes.get('foreign'):assert 'other user' in drop.read_text()
        else:assert not drop.exists()
        assert bool(dest)==ok,case
        assert not gate.stage(home,run,key,wanted,snap,env,bin)
        if not ok:
            assert not list(run.rglob('wrapper.env'))
            print('PASS',case);return
        old=env['PATH']
        conf=(dest/'wrapper.env').read_text().strip()
        assert conf=='PATH='+str(dest/'bin')+':'+old
        env['PATH']=conf[5:]
        args=['kwin_wayland','--wayland-fd','9','--socket','wayland-2','--xwayland','argument with spaces']
        with open(__file__,'rb') as f:
            env['CHECK_FD']=str(f.fileno())
            proc=lambda args,env:sp.check_output(args,env=env,pass_fds=[f.fileno()],text=True).splitlines()
            if changes.get('retry'):env['KWIN_RESTART_COUNT']='0'
            if changes.get('unexpected'):args[1]='--wayland-display'
            first=proc(args,env)
            assert first[:len(args)]==[str(bin/'kwin_wayland')]+args[1:]
            if changes.get('retry') or changes.get('unexpected'):
                assert first[-4:]==[old,'none','none','none']
            else:
                assert first[-3:]==['dri','zink','/dev/dri/renderD141']
                x=proc(['Xwayland','-displayfd','9'],dict(env,PATH=first[-4],GBM_BACKEND='dri',MESA_LOADER_DRIVER_OVERRIDE='zink',KWIN_RENDER_NODES=first[-1]))
                assert x==[str(bin/'Xwayland'),'-displayfd','9',old,'none','none','none'],x
            assert proc(args,env)[-4:]==[old,'none','none','none']
        print('PASS',case)
run('one shot, stock arguments, file descriptors, native Xwayland and recovery')
run('wrapper restart including count zero',retry=True)
run('wrong launch mode',unexpected=True)
for mode in ('amd','different','foreign','no_marker','expired','no_path','unsafe_path','existing','nonwayland'):
    run('no activation '+mode,False,**{mode:True})
