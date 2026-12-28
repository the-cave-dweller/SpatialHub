"""Run the full one-shot pre-start in a temporary home, never launch the compositor."""
import os,sys,tempfile,subprocess as sp
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
import choice,profile_gate as g
def simulate(real,mode):
    with tempfile.TemporaryDirectory() as d:
        home=Path(d)
        runtime=home/'run'
        runtime.mkdir(mode=0o700)
        env={'HOME':d,'XDG_RUNTIME_DIR':str(runtime),'PATH':'/usr/bin:/bin','XDG_SESSION_TYPE':'wayland'}
        old=os.environ['HOME']
        try:
            os.environ['HOME']=d
            snap=g.snapshot(env)
        finally:os.environ['HOME']=old
        if real and not snap:
            print('SKIP host stack unavailable');return
        choice.arm(home,snap or {'node':'renderD141'},lambda:None)
        key=choice.pending(home)
        folder=home/g.BASE/key
        if mode=='settings':(home/'.config/kwinoutputconfig.json').write_text('[]')
        if mode=='override':env['GBM_BACKEND']='user'
        if mode=='amd':(folder/'hardware.py').write_text("TUNING=()\ndef select(environment=None):return None,'AMD'\n")
        p=sp.run(['/usr/bin/python3','-ISB',str(folder/'profile_gate.py')],env=env,text=True,capture_output=True)
        assert p.returncode==0 and not p.stderr,(p.stdout,p.stderr)
        assert not g.config(home).exists() and not folder.exists()
        result=list(runtime.glob('*/wrapper.env'))
        if mode=='supported':
            assert len(result)==1 and result[0].read_text().startswith('PATH=')
        else:assert not result
        print('PASS isolated pre-start',mode)
simulate(True,'supported')
simulate(True,'settings')
simulate(False,'override')
simulate(False,'amd')
