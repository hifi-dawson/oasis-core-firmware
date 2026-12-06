"""Cross-build the complete guarded player; never deploy or create firmware.

Uses prepared, pinned source trees under .work/build-sources and LVGL 9.6.0.
The generated build, dependencies, logs and proprietary ALSA library stay local.
"""
import argparse
import fnmatch
import hashlib
import io
import json
import os
from pathlib import Path
import re
import subprocess
import struct
import sys

ROOT = Path(__file__).resolve().parents[2]
APP = ROOT / 'sonix-player'
sys.path.insert(0, str(ROOT / '.work/python'))
from elftools.elf.elffile import ELFFile
from prepare_sources import verify_sources

STOCK_ALSA_SHA256 = '0bdef71700da1be2c3e7525ab45df90cdb8265cb41e1354a0a3e5e6cc61f08b4'


def sha256(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def player_sources():
    # One source of truth for both the upstream Makefile and this build.
    text = (APP / 'music-only.mk').read_text()
    text = re.sub(r'#[^\n]*', '', text).replace('\\\n', ' ')
    match = re.fullmatch(r'\s*EXCLUDED_APP_SRCS\s*=\s*(.*?)\s*', text, re.S)
    if not match:
        raise ValueError('Unrecognized music-only.mk; refusing an unfiltered build.')
    patterns = [p.replace('%', '*') for p in match[1].split()]
    sources = [p for p in (APP / 'src').rglob('*.c') if not any(
        fnmatch.fnmatchcase(p.relative_to(APP).as_posix(), pattern) for pattern in patterns)]
    sources.extend((APP / 'lvgl/src').rglob('*.c'))
    return sorted(sources), patterns


def inspect_binary(path):
    with Path(path).open('rb') as f:
        elf = ELFFile(f)
        if elf.header.e_machine != 'EM_MIPS' or elf.elfclass != 32 or not elf.little_endian:
            raise ValueError('Incorrect player architecture')
        abi = struct.unpack('<H6B4I', elf.get_section_by_name('.MIPS.abiflags').data())
        if abi[:8] != (0, 32, 2, 1, 1, 0, 1, 0) or elf.header.e_flags & 0x400:
            raise ValueError('Expected MIPS32r2, 32-bit registers, hard-float double ABI, legacy NaN')
        needed = [t.needed for t in elf.get_section_by_name('.dynamic').iter_tags()
                  if t.entry.d_tag == 'DT_NEEDED']
        if any(t.entry.d_tag in ('DT_RPATH', 'DT_RUNPATH')
               for t in elf.get_section_by_name('.dynamic').iter_tags()):
            raise ValueError('Device binary must not embed host library search paths')
        allowed = {'libasound.so.2', 'libc.so.6', 'libm.so.6', 'libdl.so.2',
                   'libpthread.so.0', 'librt.so.1', 'ld.so.1'}
        if set(needed) - allowed:
            raise ValueError('Unexpected runtime libraries: ' + str(needed))
        versions = sorted({aux.name for _, auxes in elf.get_section_by_name('.gnu.version_r').iter_versions()
                           for aux in auxes})
        for version in versions:
            if version.startswith('GLIBC_') and tuple(map(int, version[6:].split('.'))) > (2, 22):
                raise ValueError('Requires newer glibc: ' + version)
        symbols = elf.get_section_by_name('.symtab')
        forbidden = [s.name for s in symbols.iter_symbols() if any(tag in s.name.lower()
                     for tag in ('gearboy', 'gbdb_', 'flappybird', 'flappy_bird', 'metronome'))]
        if forbidden:
            raise ValueError('Excluded feature symbols: ' + str(forbidden))
        loads = [{'file_bytes': s['p_filesz'], 'memory_bytes': s['p_memsz'], 'flags': s['p_flags']}
                 for s in elf.iter_segments() if s['p_type'] == 'PT_LOAD']
        return {'machine': elf.header.e_machine, 'flags': hex(elf.header.e_flags),
                'mips_abi_flags': list(abi),
                'interpreter': elf.get_section_by_name('.interp').data().rstrip(b'\0').decode(),
                'needed': needed, 'symbol_versions': versions, 'load_segments': loads,
                'excluded_feature_symbols': 'absent'}


def device_copy(data):
    """Remove non-runtime ELF metadata without relinking or changing code.

    Only handles ELF32 little-endian MIPS executables. The Linux loader uses
    program headers, which are preserved byte-for-byte. Retain the complete
    file range covered by every program header, then remove the section table
    reference. The exact original stays beside it for symbols and DWARF.
    """
    elf = ELFFile(io.BytesIO(data))
    if (elf.elfclass != 32 or not elf.little_endian or
            elf.header.e_machine != 'EM_MIPS' or elf.header.e_type != 'ET_EXEC'):
        raise ValueError('Device copy requires an ELF32 little-endian MIPS executable')
    segments = list(elf.iter_segments())
    if not any(s['p_type'] == 'PT_LOAD' for s in segments):
        raise ValueError('No loadable program segments')
    end = max(s['p_offset'] + s['p_filesz'] for s in segments if s['p_filesz'])
    ph_end = elf.header.e_phoff + elf.header.e_phnum * elf.header.e_phentsize
    if not 52 <= ph_end <= end <= len(data):
        raise ValueError('Invalid program header/file bounds')
    for s in elf.iter_sections():
        if s['sh_flags'] & 2 and s['sh_type'] != 'SHT_NOBITS' and s['sh_offset'] + s['sh_size'] > end:
            raise ValueError('Allocated section is outside retained file range')
    result = bytearray(data[:end])
    struct.pack_into('<I', result, 32, 0)  # e_shoff
    struct.pack_into('<HHH', result, 46, 0, 0, 0)  # e_shentsize/e_shnum/e_shstrndx
    # The only modified bytes are the section-table fields in the ELF header.
    if result[:32] != data[:32] or result[36:46] != data[36:46] or result[52:] != data[52:end]:
        raise ValueError('Unexpected change to the executable image')
    return bytes(result)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--zig', type=Path, default=ROOT / '.work/python/ziglang/zig.exe')
    parser.add_argument('--cmake', type=Path, default=ROOT / '.work/python/cmake/data/bin/cmake.exe')
    parser.add_argument('--ninja', type=Path, default=ROOT / '.work/build-host-tools/bin/ninja.exe')
    parser.add_argument('--alsa-include', type=Path, default=ROOT / '.work/include')
    parser.add_argument('--stock-alsa', type=Path, required=True)
    parser.add_argument('--jobs', type=int, default=3)
    args = parser.parse_args()
    if not 1 <= args.jobs <= 16:
        parser.error('--jobs must be between 1 and 16')
    lib = args.stock_alsa.resolve()
    if sha256(lib) != STOCK_ALSA_SHA256:
        raise ValueError('Not the stock RS2 II 1.2 ALSA library')
    dependencies = verify_sources()
    out = ROOT / '.work/player-build'
    out.mkdir(parents=True, exist_ok=True)
    sources, exclusions = player_sources()
    (out / 'sources.cmake').write_text('set(PLAYER_SOURCES\n' + ''.join(
        '  "' + p.as_posix() + '"\n' for p in sources) + ')\n')
    generated = out / 'generated/build_gen'
    generated.mkdir(parents=True, exist_ok=True)
    (generated / 'streamkeys_key.h').write_text('// Development build contains no streaming key.\n#define STREAMKEYS_KEY_LEN 0\n')
    zig = args.zig.resolve().as_posix()
    toolchain = out / 'zig-mips.cmake'
    toolchain.write_text(f'''set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR mipsel)
set(CMAKE_C_COMPILER "{zig}")
set(CMAKE_C_COMPILER_ARG1 cc)
set(CMAKE_C_FLAGS_INIT "-target mipsel-linux-gnueabihf.2.22 -mcpu=mips32r2 -mfp32 -mnan=legacy")
set(CMAKE_CXX_COMPILER "{zig}")
set(CMAKE_CXX_COMPILER_ARG1 c++)
set(CMAKE_CXX_FLAGS_INIT "-target mipsel-linux-gnueabihf.2.22 -mcpu=mips32r2 -mfp32 -mnan=legacy -nostdlib++")
set(CMAKE_AR "{zig}")
set(CMAKE_RANLIB "{zig}")
set(CMAKE_C_ARCHIVE_CREATE "<CMAKE_AR> ar qc <TARGET> <LINK_FLAGS> <OBJECTS>")
set(CMAKE_C_ARCHIVE_FINISH "<CMAKE_RANLIB> ranlib <TARGET>")
set(CMAKE_ASM_COMPILER NOTFOUND)
set(CMAKE_ASM-ATT_COMPILER NOTFOUND)
''')
    env = os.environ.copy()
    env.update(ZIG_GLOBAL_CACHE_DIR=str(ROOT / '.work/zig-cache'),
               ZIG_LOCAL_CACHE_DIR=str(ROOT / '.work/zig-local'))

    def run(command, log_name):
        log = out / log_name
        with log.open('w', encoding='utf-8') as file:
            result = subprocess.run([str(x) for x in command], env=env, cwd=ROOT,
                                    stdout=file, stderr=subprocess.STDOUT)
        if result.returncode:
            print(log.read_text(encoding='utf-8', errors='replace')[-14000:])
            raise RuntimeError(f'Build failed; see {log}')

    run([args.cmake.resolve(), '-S', ROOT / 'tools/rs2ii/player', '-B', out, '-G', 'Ninja',
         f'-DCMAKE_MAKE_PROGRAM={args.ninja.resolve().as_posix()}',
         f'-DCMAKE_TOOLCHAIN_FILE={toolchain.as_posix()}', '-DCMAKE_BUILD_TYPE=Release',
         f'-DAPP={APP.as_posix()}', f'-DDEPS={(ROOT / ".work/build-sources").as_posix()}',
         f'-DALSA_INCLUDE={args.alsa_include.resolve().as_posix()}', f'-DSTOCK_ALSA={lib.as_posix()}'],
        'configure.log')
    print(f'Building {len(sources)} player/LVGL C units plus static dependencies.', flush=True)
    run([args.cmake.resolve(), '--build', out, '--target', 'sonix_player_debug', '-j', args.jobs], 'build.log')
    debug = out / 'sonix_player_debug'
    report = inspect_binary(debug)
    binary = out / 'sonix_player'
    binary.write_bytes(device_copy(debug.read_bytes()))
    inputs = sorted(set(sources + list((APP / 'src').rglob('*.h')) + [
        APP / 'lv_conf.h', APP / 'music-only.mk',
        ROOT / 'tools/rs2ii/player/CMakeLists.txt',
        Path(__file__).resolve(), ROOT / 'tools/rs2ii/build-sources.json']))
    input_record = {p.relative_to(ROOT).as_posix(): sha256(p) for p in inputs}
    input_path = out / 'inputs.json'
    input_path.write_text(json.dumps(input_record, indent=2) + '\n')
    zig_version = subprocess.check_output([str(args.zig.resolve()), 'version'], text=True).strip()
    report.update(binary=binary.name, sha256=sha256(binary), bytes=binary.stat().st_size,
                  debug_sha256=sha256(debug), stock_alsa_sha256=sha256(lib),
                  device_copy='Program-header image; code/data identical to debug file, section table omitted',
                  source_units=len(sources), excluded_source_patterns=exclusions,
                  dependencies=dependencies,
                  input_manifest_sha256=sha256(input_path), zig_version=zig_version,
                  target='mipsel-linux-gnueabihf.2.22 / mips32r2 / fp32 / legacy NaN',
                  full_player_link=True, abi_check_entry=True, playback_enabled=False, firmware_image=False,
                  runtime_validation='not performed by this build tool')
    (out / 'build.json').write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report, indent=2))


if __name__ == '__main__':
    main()
