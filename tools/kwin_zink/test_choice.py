"""Account and rollback tests. Never access a real service or home."""
import tempfile,sys,os,subprocess as sp
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
import choice as app
import profile_gate as g
def reload_mock():
    calls.append('reload')
def fail():
    raise RuntimeError('test failure')
with tempfile.TemporaryDirectory() as d:
    home=Path(d)/'one'
    other=Path(d)/'two'
    calls=[]
    assert not app.disarm(home,reload_mock)
    assert not calls
    app.arm(home,{'node':'renderD132'},reload_mock)
    drop=g.config(home)
    assert app.pending(home) and not app.pending(other)
    assert calls==['reload'] and not g.config(other).exists()
    assert 'ExecStart=' not in drop.read_text()
    assert 'Environment=' not in drop.read_text() and 'zink' not in str(other)
    try:app.arm(home,{},reload_mock)
    except (RuntimeError,FileExistsError):pass
    else:raise AssertionError('duplicate arming allowed')
    assert app.disarm(home,reload_mock) and not drop.exists() and calls==['reload','reload']
    print('PASS single account, duplicate blocked, no command replacement, cancellation')
    try:app.arm(home,{'node':'renderD129'},fail)
    except RuntimeError:pass
    else:raise AssertionError('service manager failure not detected')
    assert not drop.exists() and not list((home/g.BASE).glob('*'))
    print('PASS rollback after failed reload')
    drop.write_text('[Service]\n# foreign config\n')
    try:app.disarm(home,reload_mock)
    except RuntimeError:pass
    else:raise AssertionError('foreign configuration accepted')
    assert 'foreign' in drop.read_text()
    print('PASS unrelated configuration preserved')
    drop.unlink()
    s='ACTIVE AB4H 3840 2160\nACTIVE AB4H 1600 1200\nPASSED AB4H AR24 XR24 AB30\n'
    assert app.compatible(s,s)
    assert not app.compatible(s,s.replace('PASSED AB4H','PASSED'))
    assert not app.compatible(s.replace('ACTIVE AB4H','ACTIVE XB30'),s)
    assert not app.compatible(s,s.replace('1600','1920'))
    assert not app.compatible('','')
    print('PASS format and mode changes blocked')
