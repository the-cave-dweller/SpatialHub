#!/usr/bin/env python3
"""Compile and execute the local effect with only a CPU Vulkan driver."""
from concurrent.futures import ThreadPoolExecutor
import argparse
import hashlib
import io
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile
import tempfile

REV = 'd15e793bd811e757c0dc7e7a13d3388ded36547e'
HERE = Path(__file__).resolve().parent


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('repo', type=Path)
    parser.add_argument('shaders', type=Path, help='Local directory with Depth3D.fx and both headers')
    parser.add_argument('lavapipe', type=Path, help='Path to libvulkan_lvp.so')
    parser.add_argument('--checker', type=Path, default=HERE.parent / 'check_sbs.py')
    parser.add_argument('--profile', type=Path, default=HERE.parent / 'Half SBS.conf.example')
    args = parser.parse_args()
    driver = args.lavapipe.resolve(strict=True)
    if 'libvulkan_lvp.so' not in driver.name:
        parser.error('This test is restricted to Lavapipe')
    files = ['Depth3D.fx', 'ReShade.fxh', 'ReShadeUI.fxh']
    paths = ['src', 'third_party/reshadefx', 'shaders/fs.vert', 'shaders/efx_prof.frag', 'cmake/embed.cmake']
    with tempfile.TemporaryDirectory(prefix='sbs-probe-') as temp:
        root = Path(temp)
        for directory in ['home', 'obj', 'images', 'tree', 'tmp', 'runtime']:
            (root / directory).mkdir(mode=0o700)
        shaders = root / 'home/.config/spatialhub/reshade/Shaders'
        shaders.mkdir(parents=True)
        for name in files:
            local = shutil.copyfile(args.shaders / name, shaders / name)
            print(name, hashlib.sha256(local.read_bytes()).hexdigest(), flush=True)
        effects = root / 'home/.config/spatialhub/effects'
        effects.mkdir()
        config = shutil.copyfile(args.profile, effects / 'sbs-probe.conf')
        print('Profile', hashlib.sha256(config.read_bytes()).hexdigest(), flush=True)
        for code in ['probe.cpp', 'render.cpp', 'measure.py']:
            shutil.copyfile(HERE / code, root / code)
        shutil.copyfile(args.checker, root / 'check_sbs.py')
        manifest = root / 'cpu.json'
        manifest.write_text(json.dumps({'file_format_version': '1.0.0',
            'ICD': {'library_path': str(driver), 'api_version': '1.4.0'}}))
        env = dict(os.environ)
        for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'DBUS_SESSION_BUS_ADDRESS', 'VK_ADD_DRIVER_FILES',
                    'VK_INSTANCE_LAYERS', 'VK_LAYER_PATH', 'VK_ADD_LAYER_PATH'):
            env.pop(key, None)
        env.update(HOME=str(root / 'home'), TMPDIR=str(root / 'tmp'), XDG_RUNTIME_DIR=str(root / 'runtime'),
                   XDG_CONFIG_HOME=str(root / 'home/.config'), XDG_CACHE_HOME=str(root / 'home/.cache'),
                   XDG_DATA_HOME=str(root / 'home/.local/share'), XDG_STATE_HOME=str(root / 'home/.local/state'),
                   VK_DRIVER_FILES=str(manifest), VK_ICD_FILENAMES=str(manifest), LP_NUM_THREADS='3',
                   VK_LOADER_LAYERS_DISABLE='~implicit~', LIBGL_ALWAYS_SOFTWARE='1',
                   OPENBLAS_NUM_THREADS='1', PYTHONDONTWRITEBYTECODE='1')

        def run(*cmd, capture=False):
            return subprocess.run(cmd, cwd=root, env=env, check=True, timeout=180,
                                  stdout=subprocess.PIPE if capture else None).stdout

        print('SpatialHub', REV, flush=True)
        source = run('git', '-C', args.repo.resolve(), 'archive', REV, '--', *paths, capture=True)
        with tarfile.open(fileobj=io.BytesIO(source)) as archive:
            archive.extractall(root / 'tree', filter='data')
        for shader, symbol in [('fs.vert', 'fsVertSpv'), ('efx_prof.frag', 'efxProfFragSpv')]:
            spv = root / 'obj' / f'{shader}.spv'
            header = root / 'obj' / (shader.replace('.', '_') + '_sp.h')
            run('glslangValidator', '-V', f'tree/shaders/{shader}', '-o', spv)
            run('spirv-val', '--target-env', 'vulkan1.3', spv)
            run('cmake', f'-DSRC={spv}', f'-DNAME={symbol}', f'-DDST={header}', '-P', 'tree/cmake/embed.cmake')

        def compile_one(src):
            obj = root / 'obj' / (src.stem + '.o')
            run('g++', '-std=c++20', '-O1', '-ffunction-sections', '-fdata-sections',
                '-I/usr/include/spirv/unified1', '-Iobj', '-Itree/src', '-Itree/third_party/reshadefx',
                '-c', src, '-o', obj)
            return obj

        sources = sorted((root / 'tree/third_party/reshadefx').glob('*.cpp'))
        sources += [root / 'tree/src' / f'{s}.cpp' for s in ('efectos', 'ajuste', 'util', 'efectos_vk', 'vkdev')]
        sources += [root / 'probe.cpp', root / 'render.cpp']
        with ThreadPoolExecutor(max_workers=3) as pool:
            objects = list(pool.map(compile_one, sources))
        for exe, index in [('probe', -2), ('render', -1)]:
            run('g++', '-Wl,--gc-sections', *objects[:-2], objects[index], '-lvulkan', '-pthread', '-o', exe)

        run('./probe', shaders / 'Depth3D.fx', 'modules')
        modules = sorted((root / 'modules').glob('*.spv'))
        if len(modules) != 10:
            raise RuntimeError(f'Expected 10 SPIR-V modules, received {len(modules)}')
        for module in modules:
            run('spirv-val', '--target-env', 'vulkan1.3', module)
        print('All ten effect modules validated', flush=True)
        for width in ('1920', '3840'):
            run('./render', width, 'images')
        images = sorted((root / 'images').glob('*.rgba'))
        if len(images) != 32:
            raise RuntimeError(f'Expected 32 readbacks, received {len(images)}')
        run(sys.executable, 'measure.py', *images)
        raw = run(sys.executable, 'measure.py', '--check', *[p for p in images if p.stem.endswith('-3')], capture=True)
        print(raw.decode(), end='')
        rows = {row['name']: row for row in map(json.loads, raw.splitlines())}
        for width in ('1920', '3840'):
            reverse, swap, flat = [rows[f'{width}-{mode}-3'] for mode in ('reverse','swap','flat')]
            shifts = [v[0] for v in reverse['shift_pixels_and_peak']]
            inverted = [v[0] for v in swap['shift_pixels_and_peak']]
            if not (reverse['geometry']['verdict'] == 'stereo-like' and
                    flat['geometry']['verdict'] == 'flat-or-uniform-shift' and
                    all(x < y for x, y in zip(shifts, shifts[1:])) and
                    all(abs(x + y) < .25 for x, y in zip(shifts, inverted))):
                raise RuntimeError(f'Unexpected geometry at width {width}')


if __name__ == '__main__':
    main()
