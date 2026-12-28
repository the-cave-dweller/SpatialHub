"""Hardware allowlist for a local, one-session experiment. Prefer the normal renderer on uncertainty."""
from pathlib import Path
import os,re

# Match the tested devices by PCI vendor/device, never by a fixed slot.
TESTED_MODEL='0x2c02'
SECONDARY='0x2684'
TUNING=('MESA_LOADER_DRIVER_OVERRIDE','GALLIUM_DRIVER','KWIN_RENDER_NODES','KWIN_DRM_DEVICES','KWIN_COMPOSE',
        'GBM_BACKEND','GBM_ALWAYS_SOFTWARE','DRI_PRIME','VK_DRIVER_FILES','VK_ICD_FILENAMES',
        'LIBGL_ALWAYS_SOFTWARE','__EGL_VENDOR_LIBRARY_FILENAMES','MESA_VK_DEVICE_SELECT',
        'KWIN_RESTART_COUNT','KWIN_FORCE_SW_CURSOR','KWIN_DISABLE_VULKAN','KWIN_WAYLAND_DRM_DEVICE',
        'VK_LOADER_DRIVERS_SELECT','VK_LOADER_DRIVERS_DISABLE','GBM_BACKENDS_PATH',
        'LIBGL_DRIVERS_PATH','MESA_VK_DEVICE_SELECT_FORCE_DEFAULT_DEVICE','__EGL_VENDOR_LIBRARY_DIRS',
        'VK_LOADER_LAYERS_DISABLE','MESA_D3D12_DEFAULT_ADAPTER_NAME','__NV_PRIME_RENDER_OFFLOAD')
def read(p):
    return p.read_text().strip().lower()
def select(sysfs=Path('/sys'), environment=None):
    env=os.environ if environment is None else environment
    for key in TUNING:
        if key in env:return None,'existing user setting: '+key
    try:
        pci=sysfs/'bus/pci/devices'
        present={}
        devices={}
        for dev in pci.iterdir():
            cls=read(dev/'class')
            if not cls.startswith('0x03'):continue
            if read(dev/'vendor')!='0x10de':return None,'non-NVIDIA or mixed display devices'
            model=read(dev/'device')
            if model not in (TESTED_MODEL,SECONDARY) or model in devices:
                return None,'untested display device'
            if (dev/'driver').resolve(strict=True).name!='nvidia':
                return None,'different GPU driver'
            devices[model]=dev.name
            present[dev.name]=dev.resolve(strict=True)
        if TESTED_MODEL not in devices:return None,'tested RTX 5080 absent'
        primary=devices[TESTED_MODEL]
        drm=sysfs/'class/drm'
        cards={}
        for card in drm.glob('card*'):
            if not re.fullmatch(r'card[0-9]+',card.name): continue
            dev=(card/'device').resolve(strict=True)
            if dev not in present.values() or dev.name in cards:return None,'unmatched DRM card'
            if read(dev/'vendor')!='0x10de':return None,'non-NVIDIA DRM card'
            cards[dev.name]=card.name
        if set(cards)!=set(present):return None,'incomplete DRM topology'
        target=cards[primary]
        connected=[]
        for out in drm.glob('card*-*'):
            if read(out/'status')!='connected':continue
            if not out.name.startswith(target+'-'):return None,'display on another card'
            connected.append(out.name)
        if not connected:return None,'no monitor on tested GPU'
        nodes=[p for p in (present[primary]/'drm').glob('renderD*') if re.fullmatch(r'renderD[0-9]+',p.name)]
        if len(nodes)!=1 or (drm/nodes[0].name/'device').resolve(strict=True)!=present[primary]:
            return None,'ambiguous render node'
        return (target,nodes[0].name,tuple(sorted(connected))),'verified NVIDIA output'
    except (OSError,ValueError,RuntimeError,UnicodeError):
        return None,'GPU topology not verifiable'
if __name__=='__main__':
    topo,msg=select()
    print(msg,topo)
