"""Verify the GBM/EGL path independently of the Wayland compositor."""
import ctypes as c
import os, sys

P,I,U,Q,F = c.c_void_p,c.c_int,c.c_uint,c.c_uint64,c.c_float
B = c.c_char_p
egl,gl,gbm = map(c.CDLL,('libEGL.so.1','libGLESv2.so.2','libgbm.so.1'))
def api(lib, name, result,*args):
    fn=getattr(lib,name)
    fn.argtypes=args
    fn.restype=result
    return fn
def attrs(*v): return (I*(len(v)+1))(*v,0x3038)
def required(res,name):
    if not res: raise RuntimeError('%s error 0x%x'%(name,egl.eglGetError()))
    return res
def extension(sym,ret,*args):
    addr=api(egl,'eglGetProcAddress',P,B)(sym.encode())
    return c.CFUNCTYPE(ret,*args)(required(addr,sym))
def test_image(dev,dpy,fmt,width=128,height=96,modifiers=None,flags=4):
    fmt_id=int.from_bytes(fmt.encode(),'little')
    if modifiers is None:
        bo=api(gbm,'gbm_bo_create',P,P,U,U,U,U)(dev,width,height,fmt_id,flags)
    else:
        if not modifiers: raise RuntimeError('no explicit common modifiers')
        mods=(Q*len(modifiers))(*modifiers)
        bo=api(gbm,'gbm_bo_create_with_modifiers2',P,P,U,U,U,P,U,U)(dev,width,height,fmt_id,mods,len(modifiers),flags)
    if not bo:
        print('BO',fmt,'allocation failed')
        return False
    img=None
    fd=-1
    try:
        planes=api(gbm,'gbm_bo_get_plane_count',I,P)(bo)
        if planes!=1:
            print('BO',fmt,'skip, planes',planes)
            return False
        fd=api(gbm,'gbm_bo_get_fd_for_plane',I,P,I)(bo,0) if modifiers is not None else api(gbm,'gbm_bo_get_fd',I,P)(bo)
        if fd<0: raise RuntimeError('failed to export DMA-BUF')
        stride=api(gbm,'gbm_bo_get_stride_for_plane',U,P,I)(bo,0) if modifiers is not None else api(gbm,'gbm_bo_get_stride',U,P)(bo)
        if stride<width*4: raise RuntimeError('invalid stride')
        modifier=api(gbm,'gbm_bo_get_modifier',Q,P)(bo)
        if modifiers is not None and modifier not in modifiers: raise RuntimeError('unexpected modifier '+hex(modifier))
        offset=api(gbm,'gbm_bo_get_offset',U,P,I)(bo,0)
        params=[0x3057,width,0x3056,height,0x3271,int.from_bytes(fmt.encode(),'little'),0x3272,fd,0x3273,offset,0x3274,stride]
        if modifier!=0x00ffffffffffffff: params.extend([0x3443,modifier&0xffffffff,0x3444,modifier>>32])
        img=extension('eglCreateImageKHR',P,P,P,U,P,P)(dpy,None,0x3270,None,attrs(*params))
        required(img,'eglCreateImageKHR')
        tex=U();fbo=U()
        gl.glGenTextures(1,c.byref(tex));gl.glBindTexture(0xde1,tex)
        extension('glEGLImageTargetTexture2DOES',None,U,P)(0xde1,img)
        gl.glGenFramebuffers(1,c.byref(fbo));gl.glBindFramebuffer(0x8D40,fbo)
        gl.glFramebufferTexture2D(0x8D40,0x8CE0,0xde1,tex,0)
        status=gl.glCheckFramebufferStatus(0x8D40)
        if status!=0x8CD5: raise RuntimeError('framebuffer incomplete '+hex(status))
        gl.glViewport(0,0,width,height)
        floating=fmt.endswith('4H')
        px=(F*4)() if floating else (c.c_ubyte*4)()
        for expected in ((19,47,223),(97,179,120)):
            gl.glClearColor(*[F(x/255.) for x in (*expected,255)])
            gl.glClear(0x4000)
            gl.glReadPixels(45,50,1,1,0x1908,0x1406 if floating else 0x1401,c.byref(px))
            err=gl.glGetError()
            observed=[round(v*255) for v in px[:3]] if floating else px[:3]
            if err or max(abs(v-w) for v,w in zip(observed,expected))>1:
                raise RuntimeError('color readback failed '+str(list(px))+' GL '+hex(err))
        gl.glBindFramebuffer(0x8D40,0)
        gl.glDeleteFramebuffers(1,c.byref(fbo));gl.glDeleteTextures(1,c.byref(tex))
        print('DMA-BUF',fmt,'modifier',hex(modifier),'readback OK')
        return True
    finally:
        if img: extension('eglDestroyImageKHR',U,P,P)(dpy,img)
        if fd>=0:os.close(fd)
        api(gbm,'gbm_bo_destroy',None,P)(bo)
def main(verify=None):
    soft=sys.argv[1:]==['--software-test']
    dev=None
    if not soft:
        node=os.environ['TEST_NODE']
        fd=os.open(node,os.O_RDWR|os.O_CLOEXEC)
        dev=required(api(gbm,'gbm_create_device',P,I)(fd),'gbm_create_device')
        print('GBM',node,api(gbm,'gbm_device_get_backend_name',B,P)(dev).decode())
    dpy=required(extension('eglGetPlatformDisplayEXT',P,U,P,P)(0x31DD if soft else 0x31D7,dev,None),'platform')
    required(api(egl,'eglInitialize',U,P,P,P)(dpy,None,None),'eglInitialize')
    print('EGL',api(egl,'eglQueryString',B,P,I)(dpy,0x3053).decode())
    required(egl.eglBindAPI(0x30A0),'bind')
    ctx=required(api(egl,'eglCreateContext',P,P,P,P,P)(dpy,None,None,attrs(0x3098,2)),'context')
    current=api(egl,'eglMakeCurrent',U,P,P,P,P)
    required(current(dpy,None,None,ctx),'current')
    name=api(gl,'glGetString',B,U)(0x1F01).decode()
    print('RENDERER',name)
    count=0
    if verify is not None:
        count=verify(dev,dpy,name)
    elif dev:
        for fmt in ['XR24','AR24']:
            try: count+=int(test_image(dev,dpy,fmt))
            except RuntimeError as exc: print('BO',fmt,exc)
    current(dpy,None,None,None)
    api(egl,'eglDestroyContext',U,P,P)(dpy,ctx)
    api(egl,'eglTerminate',U,P)(dpy)
    if dev:
        api(gbm,'gbm_device_destroy',None,P)(dev)
        os.close(fd)
    return 0 if soft or count else 1
if __name__=='__main__':
    try: sys.exit(main())
    except (OSError,RuntimeError) as e:
        print('ERROR',e)
        sys.exit(2)
