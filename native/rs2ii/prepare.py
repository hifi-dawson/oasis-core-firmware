"""Copy verified dependencies; never write into the Sonix checkout."""
from pathlib import Path
import hashlib, json, shutil, subprocess, os
ROOT = Path(__file__).resolve().parent
SOURCE = Path(os.environ.get('OASIS_SONIX_SOURCE', ROOT.parents[2] / 'sonix-rs2ii'))
def digest(p): return hashlib.sha256(p.read_bytes()).hexdigest()
def baseline():
    paths = subprocess.check_output(['git','ls-files','-co','--exclude-standard','-z'],cwd=SOURCE).decode().split('\0')
    return {n:digest(SOURCE/n) for n in sorted(set(paths)) if n and (SOURCE/n).is_file()}
if __name__ == '__main__':
    assert not (ROOT/'provenance/dependencies.json').exists(), 'Already prepared; do not replace the snapshot'
    (ROOT/'provenance').mkdir(exist_ok=True)
    (ROOT/'provenance/source-baseline.json').write_text(json.dumps(baseline(),indent=2))
    inputs=json.loads((SOURCE/'.work/player-build/inputs.json').read_text())
    for n,h in inputs.items():
        if '/lvgl/' in n or n.endswith('/lv_conf.h'):
            assert digest(SOURCE/n)==h, 'Stale LVGL build: '+n
    vendor=ROOT/'vendor'; vendor.mkdir(exist_ok=True)
    for n in ['include','src']:
        shutil.copytree(SOURCE/'sonix-player/lvgl'/n,vendor/'lvgl'/n,dirs_exist_ok=True)
    for n in ['lvgl.h','lvgl_private.h','lv_version.h','LICENCE.txt','COPYRIGHTS.md']:
        shutil.copy2(SOURCE/'sonix-player/lvgl'/n,vendor/'lvgl'/n)
    shutil.copy2(SOURCE/'sonix-player/lv_conf.h',vendor/'lv_conf.h')
    for name,src in {'lvgl.a':'.work/ui-live/lvgl.a','freetype.a':'.work/player-build/freetype/libfreetype.a'}.items():
        shutil.copy2(SOURCE/src,vendor/name)
    (ROOT/'src').mkdir(exist_ok=True)
    for n in ['display_lease.c','display_lease.h']:
        shutil.copy2(SOURCE/'tools/rs2ii'/n,ROOT/'src'/n)
    (ROOT/'package/fonts').mkdir(parents=True)
    for n in ['default.otf','bold.otf']:
        shutil.copy2(SOURCE/'sonix-player/assets/fonts'/n,ROOT/'package/fonts'/n)
    (ROOT/'tools').mkdir(exist_ok=True)
    # These utilities are source snapshots, not imports from the original repo.
    for n in ['build_player.py','prepare_sources.py','capture.py','harmonic_state.py']:
        shutil.copy2(SOURCE/'tools/rs2ii'/n,ROOT/'tools'/n)
    shutil.copytree(SOURCE/'.work/python/elftools',ROOT/'tools/elftools',ignore=shutil.ignore_patterns('__pycache__'))
    (ROOT/'provenance/dependencies.json').write_text(json.dumps({str(p.relative_to(ROOT)):digest(p) for p in vendor.rglob('*') if p.is_file()},indent=2))
    print('Independent dependency snapshot prepared. Original repo is read-only input.')
