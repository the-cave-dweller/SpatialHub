import os,sys,tempfile,pathlib
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
from hardware import select,TUNING
TARGET='0000:03:00.0'
def write(p,s):
    p.parent.mkdir(exist_ok=True,parents=True)
    p.write_text(s+'\n')
def display(root,bus,num,vendor='0x10de',chip='0x2c02',driver='nvidia',connected=True):
    dev=root/'bus/pci/devices'/bus
    for name,s in [('class','0x030000'),('vendor',vendor),('device',chip)]:write(dev/name,s)
    drv=root/'drivers'/driver
    drv.mkdir(exist_ok=True,parents=True)
    (dev/'driver').symlink_to(drv)
    drm=root/'class/drm'
    for n in [f'card{num}',f'renderD{127+num}']:
        node=dev/'drm'/n;node.mkdir(exist_ok=True,parents=True)
        (node/'device').symlink_to(dev)
        drm.mkdir(exist_ok=True,parents=True)
        (drm/n).symlink_to(node)
    write(drm/f'card{num}-DP-1/status','connected' if connected else 'disconnected')
    return dev
def check(what,expected,env={}):
    before=env.copy()
    choice,msg=select(root,env)
    assert bool(choice)==expected and env==before,(what,msg,choice)
    print('PASS',what,msg)
with tempfile.TemporaryDirectory() as t:
    root=Path(t)
    check('missing sysfs',False)
    amd=display(root,TARGET,2,'0x1002','0x744c','amdgpu')
    check('AMD alone at target PCI address',False)
    display(root,'0000:01:00.0',1,chip='0x2684',connected=False)
    check('AMD output and NVIDIA idle',False)
with tempfile.TemporaryDirectory() as t:
    root=Path(t)
    target=display(root,TARGET,2)
    check('5080 alone',True)
    display(root,'0000:01:00.0',1,chip='0x2684',connected=False)
    check('5080 with idle 4090',True)
    for key in TUNING:check('preserve '+key,False,{key:'user-choice'})
    write(root/'class/drm/card1-DP-1/status','connected')
    check('outputs on multiple GPUs',False)
    write(root/'class/drm/card1-DP-1/status','disconnected')
    display(root,'0000:05:00.0',3,'0x1002','0x164e','amdgpu',False)
    check('NVIDIA with idle AMD',False)
    write(root/'class/drm/card3-DP-1/status','connected')
    check('NVIDIA output and AMD output',False)
with tempfile.TemporaryDirectory() as t:
    root=Path(t)
    d=display(root,TARGET,4)
    check('node renumbered',True)
    assert select(root,{})[0][1]=='renderD131'
    (d/'driver').unlink();check('driver absent',False)
    (d/'driver').symlink_to(root/'drivers/nvidia')
    write(d/'vendor','0x1002');check('AMD substituted',False)
    write(d/'vendor','0x10de')
    write(root/'class/drm/card4-DP-1/status','disconnected')
    check('unplugged',False)
    write(root/'class/drm/card4-DP-1/status','connected')
    write(d/'device','0x1234');check('GPU swapped',False)

with tempfile.TemporaryDirectory() as t:
    root=Path(t)
    display(root,'0000:0b:00.0',7)
    check('5080 in different PCI slot',True)
    display(root,TARGET,5,connected=False)
    check('another 5080 is ambiguous',False)
with tempfile.TemporaryDirectory() as t:
    root=Path(t)
    display(root,'0000:04:00.0',0,'0x8086','0x56a0','i915')
    check('Intel',False)
with tempfile.TemporaryDirectory() as t:
    root=Path(t)
    display(root,'0000:07:00.0',8,'0x10de','0x2684')
    check('untested 4090 primary',False)
with tempfile.TemporaryDirectory() as t:
    root=Path(t)
    display(root,'0000:01:00.0',1,'0x1002','0x7550','amdgpu')
    display(root,TARGET,2)
    check('AMD primary NVIDIA secondary',False)
