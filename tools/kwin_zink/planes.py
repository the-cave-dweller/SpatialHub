"""Read-only queries on a separate DRM descriptor. No modesets or framebuffer changes."""
import os,pathlib,ctypes as c
U,I,Q,P=c.c_uint32,c.c_int,c.c_uint64,c.c_void_p
class Planes(c.Structure):
    _fields_=[('count',U),('ids',c.POINTER(U))]
class Obj(c.Structure):
    _fields_=[('count',U),('ids',c.POINTER(U)),('values',c.POINTER(Q))]
class Property(c.Structure):
    _fields_=[('prop_id',U),('flags',U),('name',c.c_char*32)]
class Iterator(c.Structure):
    _fields_=[('fmt_idx',U),('mod_idx',U),('fmt',U),('mod',Q)]
def drm(name,result,*args):
    fn=getattr(lib,name);fn.argtypes=args;fn.restype=result;return fn
lib=c.CDLL('libdrm.so.2')
open_planes=drm('drmModeGetPlaneResources',c.POINTER(Planes),I)
free_planes=drm('drmModeFreePlaneResources',None,P)
open_props=drm('drmModeObjectGetProperties',c.POINTER(Obj),I,U,U)
free_props=drm('drmModeFreeObjectProperties',None,P)
get_prop=drm('drmModeGetProperty',c.POINTER(Property),I,U)
free_prop=drm('drmModeFreeProperty',None,P)
get_blob=drm('drmModeGetPropertyBlob',P,I,U)
free_blob=drm('drmModeFreePropertyBlob',None,P)
next_pair=drm('drmModeFormatModifierBlobIterNext',c.c_bool,P,c.POINTER(Iterator))
def props(fd,plane):
    handle=open_props(fd,plane,0xeeeeeeee)
    if not handle:raise RuntimeError('DRM plane properties unavailable')
    try:
        obj=handle.contents
        values={}
        for i in range(obj.count):
            x=get_prop(fd,obj.ids[i])
            if not x:raise RuntimeError('incomplete DRM properties')
            try:values[x.contents.name.decode('ascii','replace')]=obj.values[i]
            finally:free_prop(x)
        return values
    finally:free_props(handle)
def formats(fd,key):
    blob=get_blob(fd,key)
    if not blob:raise RuntimeError('missing IN_FORMATS')
    try:
        it=Iterator()
        result={}
        while next_pair(blob,c.byref(it)):
            fmt=it.fmt.to_bytes(4,'little').decode('ascii','replace')
            result.setdefault(fmt,set()).add(it.mod)
        return result
    finally:free_blob(blob)
class Framebuffer(c.Structure):
    _fields_=[('fb_id',U),('width',U),('height',U),('fmt',U),('mod',Q),('flags',U),
              ('handles',U*4),('pitches',U*4),('offsets',U*4)]
def active_format(fd,fb):
    # Only consult format metadata. Do not map the existing framebuffer.
    handle=drm('drmModeGetFB2',c.POINTER(Framebuffer),I,U)(fd,fb)
    if not handle: raise RuntimeError('cannot read framebuffer format')
    try:
        desc=handle.contents
        return (desc.fmt.to_bytes(4,'little').decode('ascii','replace'),desc.width,desc.height)
    finally:drm('drmModeFreeFB2',None,P)(handle)
def common(card,active=None):
    fd=os.open('/dev/dri/'+card,os.O_RDONLY|os.O_CLOEXEC)
    try:
        # Make primary planes visible on this read-only file descriptor.
        if drm('drmSetClientCap',I,I,Q,Q)(fd,2,1)!=0:raise RuntimeError('could not query primary planes')
        atomic=drm('drmSetClientCap',I,I,Q,Q)(fd,3,1)==0
        if active is not None and not atomic:raise RuntimeError('atomic properties unavailable')
        planes=open_planes(fd)
        if not planes:raise RuntimeError('no DRM planes')
        lists=[]
        try:
            for i in range(planes.contents.count):
                data=props(fd,planes.contents.ids[i])
                if data.get('type')==1:
                    allowed=formats(fd,data.get('IN_FORMATS',0))
                    if active is not None and data.get('FB_ID',0):
                        fmt,w,h=active_format(fd,data['FB_ID'])
                        print('ACTIVE',fmt,w,h)
                        active.add((fmt,w,h))
                    lists.append(allowed)
        finally:free_planes(planes)
        if not lists:raise RuntimeError('no primary plane format list')
        return {f:set.intersection(*(x.get(f,set()) for x in lists)) for f in set.union(*(set(d) for d in lists))}
    finally:os.close(fd)
