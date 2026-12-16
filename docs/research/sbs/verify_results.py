"""Validate the recorded effect-chain measurements and local references."""
import json, hashlib, re
from pathlib import Path
from urllib.parse import unquote
def require(ok, purpose):
    if not ok:
        raise RuntimeError(purpose)
def load(path):
    return [json.loads(line) for line in Path(path).read_text().splitlines()]
def shifts(row):
    return [v[0] for v in row['shift_pixels_and_peak']]
for manual in Path('.').rglob('*.md'):
    for path in re.findall(r'\]\(([^)]+)\)',manual.read_text()):
        if not path.startswith('https://'):
            filename, _, anchor = path.partition('#')
            target = manual.parent / unquote(filename) if filename else manual
            require(target.is_file(), path)
            if anchor:
                titles = re.findall(r'^#+ (.+)$', target.read_text(), re.M)
                require(anchor in [t.lower().replace(' ', '-') for t in titles], path)
require(hashlib.sha256(Path('Half SBS.conf.example').read_bytes()).hexdigest() in Path('Compiler/compiler.txt').read_text(),'profile checksum')
outputs={}
for host,widths in (('Compiler',[1920,3840]),('Windows',[1920])):
    frames=load(host+'/frames.jsonl')
    samples={row['name']:row for row in frames}
    require(len(samples)==len(frames)==len(widths)*16,host+' frames')
    table={row['name']:row for row in load(host+'/geometry.jsonl')}
    for w in widths:
        result={}
        for mode in ('default','reverse','flat','swap'):
            names=[f'{w}-{mode}-{f}' for f in range(4)]
            last=table[names[-1]]
            require(all(shifts(samples[n])==shifts(last) for n in names[1:]),names)
            result[mode]=shifts(last)
            if mode=='reverse':
                g=last['geometry']
                require(g['aligned']==g['matched'] and g['horizontal_spread']==18 and g['verdict']=='stereo-like',g)
            if mode=='flat':
                require(last['geometry']['verdict']=='flat-or-uniform-shift',mode)
        a=result['reverse']
        require(a==sorted(a) and a[3]-a[0]>17,host)
        require(max(x for x in result['flat'])-min(result['flat'])<0.01,host)
        require(all(abs(x+y)<0.03 for x,y in zip(a,result['swap'])),host)
        require(result['default'][0]>result['default'][-1],host)
        outputs[(host,w)]=a
        print(host,w,a)
d=max(abs(x-y) for x,y in zip(outputs['Compiler',1920],outputs['Windows',1920]))
print('maximum difference',round(d,3))
require(d<.015,'difference')
print('Verified 48 readbacks, depth direction, swaps, flat control, links and effect profile.')
