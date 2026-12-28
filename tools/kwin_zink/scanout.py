"""Check explicit modifiers and exports without changing any live display."""
import sys,os
from pathlib import Path
here=Path(__file__).resolve().parent
sys.path.insert(0,str(here))
import hardware,planes,check_gbm as g
from check_gbm import c,U,I,Q,P
def usable(dpy,fmt):
    query=g.extension('eglQueryDmaBufModifiersEXT',U,P,I,I,P,P,P)
    code=int.from_bytes(fmt.encode(),'little')
    n=I()
    g.required(query(dpy,code,0,None,None,c.byref(n)),'eglQueryDmaBufModifiersEXT')
    if not 0<n.value<4096:return []
    mods=(Q*n.value)()
    external=(U*n.value)()
    g.required(query(dpy,code,n.value,mods,external,c.byref(n)),'eglQueryDmaBufModifiersEXT')
    return [m for m,x in zip(mods[:n.value],external) if not x and m!=0x00ffffffffffffff]
def verify(dev,dpy,name):
    if 'RTX 5080' not in name or ('zink' in name.lower())!=zink:
        raise RuntimeError('unexpected renderer')
    good=set()
    print('KMS primary formats',*sorted(f for f,mods in formats.items() if mods))
    sizes=sorted({(w,h) for _,w,h in active},reverse=True)
    if len(active)!=len(outputs) or not sizes or any(w<64 or h<64 or w>8192 or h>8192 for w,h in sizes):
        raise RuntimeError('ambiguous active display resolution')
    needed={'XR24','AR24'}|{f for f,_,_ in active}
    print('REQUIRED',*sorted(needed))
    for fmt in sorted(needed|{'XR30','AR30','AB30','XB30','AB4H','XB4H'}):
        try:
            mods=usable(dpy,fmt)
            shared=[m for m in mods if m in formats.get(fmt,set())]
            print('FORMAT',fmt,'EGL',len(mods),'KMS',len(formats.get(fmt,set())),'shared',len(shared))
            if not shared:continue
            for width,height in sizes:
                print('SIZE',width,height)
                if not g.test_image(dev,dpy,fmt,width,height,shared,5):break
            else:good.add(fmt)
        except RuntimeError as exc:
            print('FAIL',fmt,exc)
    print('PASSED',*sorted(good))
    return needed<=good
if __name__=='__main__':
    try:
        if sys.argv[1:] not in (['native'],['zink']):sys.exit(2)
        zink=sys.argv[1]=='zink'
        topo,msg=hardware.select()
        print('Hardware',msg,topo)
        if not topo:sys.exit(3)
        card,node,outputs=topo
        if zink:os.environ.update(GBM_BACKEND='dri',MESA_LOADER_DRIVER_OVERRIDE='zink',KWIN_RENDER_NODES='/dev/dri/'+node)
        os.environ['TEST_NODE']='/dev/dri/'+node
        active=set()
        formats=planes.common(card,active)
        sys.exit(g.main(verify))
    except (RuntimeError,OSError,ValueError) as e:
        print('ERROR',e)
        sys.exit(2)
