"""Cross-build the separate Oasis native UI test. No device operations."""
from pathlib import Path
import hashlib,json,os,subprocess,sys,shutil
ROOT=Path(__file__).resolve().parent
sys.path.insert(0,str(ROOT/'tools'))
from build_player import inspect_binary,device_copy
from elftools.elf.elffile import ELFFile
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
if __name__=='__main__':
    out=ROOT/'build';out.mkdir(exist_ok=True)
    for n,h in json.loads((ROOT/'provenance/dependencies.json').read_text()).items():
        if sha(ROOT/n)!=h:raise ValueError('Dependency changed: '+n)
    zig=os.environ.get('OASIS_ZIG') or shutil.which('zig')
    if not zig: raise SystemExit('Zig 0.15.2 required: put zig on PATH or set OASIS_ZIG to its executable.')
    env=os.environ.copy();env.update(ZIG_GLOBAL_CACHE_DIR=str(out/'zig-global'),ZIG_LOCAL_CACHE_DIR=str(out/'zig-local'))
    debug=out/'oasis-ui.debug'
    args=[zig,'cc','-target','mipsel-linux-gnueabihf.2.22','-mcpu=mips32r2','-mfp32','-mnan=legacy','-O2','-g','-UNDEBUG','-Wall','-Wextra','-Werror=implicit-function-declaration','-ffunction-sections','-fdata-sections','-D_FILE_OFFSET_BITS=64','-DLV_CONF_INCLUDE_SIMPLE=1','-DRS2II_DISPLAY_LEASE_LIBRARY=1','-I',ROOT/'vendor','-I',ROOT/'vendor/lvgl',ROOT/'src/main.c',ROOT/'src/ui.c',ROOT/'src/model.c',ROOT/'src/settings_map.c',ROOT/'src/settings_words.c',ROOT/'src/settings_find.c',ROOT/'src/menu_art.c',ROOT/'src/files.c',ROOT/'src/card_layout.c',ROOT/'src/clock_zone.c',ROOT/'src/lib_demo.c',ROOT/'src/flow.c',ROOT/'src/prefs.c',ROOT/'src/display_lease.c',ROOT/'src/device.c',ROOT/'src/touch_pressure.c',ROOT/'src/wireless_demo.c',ROOT/'src/wifi_rest.c',ROOT/'src/loudness.c',ROOT/'src/lib_tools.c',ROOT/'src/same_song.c',ROOT/'src/picks.c',ROOT/'src/last_sync.c',ROOT/'src/ws_json.c',ROOT/'vendor/src/system/input/kana.c',ROOT/'vendor/lvgl.a',ROOT/'vendor/freetype.a','-lpthread','-lm','-Wl,--gc-sections','-o',debug]
    p=subprocess.run(list(map(str,args)),capture_output=True,env=env)
    (out/'build.log').write_bytes(p.stdout+p.stderr)
    if p.returncode:print((p.stdout+p.stderr).decode(errors='replace')[-12000:]);sys.exit(p.returncode)
    report=inspect_binary(debug)
    with debug.open('rb') as f:
        elf=ELFFile(f);symbols={s.name for s in elf.get_section_by_name('.symtab').iter_symbols()}
    prohibited={'system','execve','reboot','audio_init','config_init','rs2ii_pcm_open','lv_linux_fbdev_create'}
    assert not symbols&prohibited and not any(s.startswith('snd_') for s in symbols),'Unexpected audio or firmware linkage'
    target=ROOT/'package/oasis-ui';target.write_bytes(device_copy(debug.read_bytes()))
    report.update(sha256=sha(target),bytes=target.stat().st_size,audio_writes=False,firmware_image=False,persistent_settings=False,scope='Native Oasis UI test with demonstration library and simulated playback',sources={str(p.relative_to(ROOT)):sha(p) for p in (ROOT/'src').glob('*') if p.is_file()},assets={str(p.relative_to(ROOT/'package')):sha(p) for p in (ROOT/'package').rglob('*') if p.is_file() and p!=target})
    (out/'build.json').write_text(json.dumps(report,indent=2)+'\n')
    print(f'Built {target}: {target.stat().st_size:,} bytes; MIPS32r2 / glibc <= 2.22; audio imports absent.')
