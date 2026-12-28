"""Build the SMB PIE with the SDK flags from the local elf/ IDF project.

prepare: compile module and verify imports against the frozen host ABI.
link: link to stable slot tokens. No firmware ELF or firmware addresses used.
No device is flashed. Compatible firmware rebuilds use this identical ELF.
"""
import argparse
import struct
import json
from pathlib import Path
import re
import subprocess
from elftools.elf.elffile import ELFFile

def validate(path, imported_addresses):
    with path.open('rb') as f:
        elf = ELFFile(f)
        if elf.header['e_type'] != 'ET_DYN' or elf.header['e_machine'] != 'EM_XTENSA':
            raise RuntimeError('Expected Xtensa PIE')
        sections = [s for s in elf.iter_sections() if s['sh_addr'] and s['sh_type'] in ('SHT_PROGBITS', 'SHT_NOBITS')]
        kinds = set()
        for s in sections:
            kind = 'bss' if s['sh_type'] == 'SHT_NOBITS' else 'text' if s['sh_flags'] & 4 else 'data' if s['sh_flags'] & 1 else 'rodata'
            if kind in kinds or s['sh_addr'] != s['sh_offset']:
                raise RuntimeError(f'Legacy loader incompatible section {s.name}')
            kinds.add(kind)
        text = elf.get_section_by_name('.text')
        if not text['sh_addr'] <= elf.header['e_entry'] < text['sh_addr'] + text['sh_size']:
            raise RuntimeError('Entry not in text')
        rel = elf.get_section_by_name('.rela.dyn')
        raw = path.read_bytes()
        import struct
        for r in rel.iter_relocations():
            if r['r_info'] != 5 or r['r_addend'] != 0:
                raise RuntimeError(f'Unsupported relocation {r.entry}')
            at = r['r_offset']
            if not any(s['sh_type'] != 'SHT_NOBITS' and s['sh_addr'] <= at and at + 4 <= s['sh_addr'] + s['sh_size'] for s in sections):
                raise RuntimeError('Relocation outside loaded bytes')
            target, = struct.unpack_from('<I', raw, at)
            if target not in imported_addresses and not any(s['sh_addr'] <= target < s['sh_addr'] + s['sh_size'] for s in sections):
                raise RuntimeError(f'Relocation target outside module: {target:x}')
        print(f'Loader validation passed: TEXT {text["sh_size"]} bytes, {rel.num_relocations()} relative relocations')

ROOT = Path(__file__).resolve().parents[1]

def run(args, **kw):
    return subprocess.check_output(args, text=True, **kw)

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('stage', choices=['prepare', 'link'])
    ap.add_argument('--sdk-build', type=Path, required=True)
    ap.add_argument('--output', type=Path, required=True)
    ap.add_argument('--optimization', choices=('Os','Oz'), default='Os', help='Oz reduces contiguous executable RAM requirements')
    ap.add_argument('--memory-self-test', action='store_true', help='Test owned PSRAM before starting the server; diagnostic builds only')
    ap.add_argument('--io-diagnostics', action='store_true', help='Validate the test pattern in SMBTEST/SUB/BIG.BIN; test builds only')
    ap.add_argument('--profile-vfs', action='store_true', help='Aggregate data-path bridge timings; test builds only')
    ap.add_argument('--timeout-recovery-test', action='store_true', help='Test only: expire harmless CAPACITY requests before serving SMB')
    a = ap.parse_args()
    out = a.output.resolve()
    out.mkdir(parents=True, exist_ok=True)
    db = json.loads((a.sdk_build / 'compile_commands.json').read_text())
    commands = [c for c in db if '/third_party/libsmb2/lib/' in c['file'].replace('\\', '/')
                or Path(c['file']).name in ('vfs_bridge.cpp', 'named_pipe_rpc.cpp')]
    # Keep the original module object order (library, bridge, RPC).
    commands.sort(key=lambda c: (2 if Path(c['file']).name == 'named_pipe_rpc.cpp'
                               else 1 if Path(c['file']).name == 'vfs_bridge.cpp' else 0))
    if len(commands) != 54:
        raise RuntimeError('Expected 52 libsmb2 files and two module files; configure elf/ first')
    compiler = re.match(r'\s*(?:"([^"]+)"|(\S+))', commands[0]['command'])
    if not compiler:
        raise RuntimeError('No compiler in compile_commands.json')
    first = compiler[1] or compiler[2]
    suffix = '.exe' if first.endswith('.exe') else ''
    prefix = re.sub(r'(gcc|g\+\+)(\.exe)?$', '', first)
    gcc = prefix + 'gcc' + suffix
    nm = prefix + 'nm' + suffix
    objcopy = prefix + 'objcopy' + suffix
    strip = prefix + 'strip' + suffix
    if run([gcc, '-dumpfullversion']).strip() != '15.2.0':
        raise RuntimeError('This ABI/build was tested with Xtensa GCC 15.2.0')
    entries = re.findall(r'SMB_SLOT\((\d+),\s*(\w+)\)', (ROOT/'elf/main/smb_host_slots.def').read_text())
    if [int(i) for i,n in entries] != list(range(len(entries))):
        raise RuntimeError('Host ABI slots must be contiguous and append-only')
    slots = {name:int(i) for i,name in entries}
    if a.stage == 'prepare':
        objects = []
        for c in commands:
            old = Path(c['file'])
            # Only the local, freshly configured project is accepted.
            if not old.resolve().is_relative_to((ROOT/'elf').resolve()):
                raise RuntimeError('Compile database refers outside elf/: '+str(old))
            cmd = c['command']
            cmd = re.sub(r' -(?:MD\b|M[TF] (?:"[^"]*"|\S+))', '', cmd)
            obj = out / (old.name + '.o')
            cmd += (' -USMB_LOADABLE_ELF -DSMB_ELF_MODULE=1 -DLOG_LOCAL_LEVEL=0 -fPIC -fno-builtin'
                    ' -include "' + (ROOT / 'elf/main/smb_module_compat.h').as_posix() + '"'
                    ' -fno-asynchronous-unwind-tables -mtext-section-literals -' + a.optimization +
                    ' -o "' + obj.as_posix() + '"')
            if a.io_diagnostics:
                cmd += ' -DSMB_IO_DIAGNOSTICS=1'
            if a.memory_self_test:
                cmd += ' -DSMB_MEMORY_SELF_TEST=1'
            if a.profile_vfs:
                cmd += ' -DSMB_PROFILE_VFS=1'
            if a.timeout_recovery_test:
                cmd += ' -DSMB_TIMEOUT_RECOVERY_TEST=1'
            # CMake supplies a shell-quoted command; no user credentials are used.
            subprocess.run(cmd, cwd=c['directory'], check=True, shell=(suffix == ''))
            run([objcopy, '--rename-section', '.ext_ram.bss=.bss', str(obj)])
            objects.append(str(obj))
        # Partial GC finds only the SDK functions reachable from module entry.
        partial = out / 'smb-partial.o'
        run([gcc, '-nostdlib', '-Wl,-r,--gc-sections,-u,smb_module_entry', *objects, '-o', str(partial)])
        imports = sorted({line.split()[-1] for line in run([nm, '-u', str(partial)]).splitlines() if line.strip()})
        (out / 'imports.json').write_text(json.dumps(imports, indent=2) + '\n')
        unknown = set(imports)-set(slots)
        if unknown:
            raise RuntimeError(f'Imports not in host ABI: {sorted(unknown)}')
        print(f'Prepared {len(objects)} objects, {len(imports)} firmware imports')
    else:
        imports = json.loads((out / 'imports.json').read_text())
        unknown = set(imports)-set(slots)
        if unknown:
            raise RuntimeError(f'Imports not in host ABI: {sorted(unknown)}')
        symbols = {name: 0xf1000000+4*slots[name] for name in imports}
        ld = out / 'imports.ld'
        ld.write_text('\n'.join(f'{name} = 0x{value:08x};' for name,value in symbols.items())+'\n')
        elf = out / 'SMB.ELF'
        run([gcc, '-nostdlib', '-fPIE', '-pie', '-Wl,--gc-sections,-e,smb_module_entry',
             '-Wl,-Map,' + str(out / 'SMB.map'),
             '-Wl,-T,' + str(ROOT / 'tools/smb-module.ld'), '-Wl,' + str(ld), str(out / 'smb-partial.o'), '-o', str(elf)])
        if run([nm, '-u', str(elf)]).strip():
            raise RuntimeError('Unresolved module imports')
        for section in ['.interp', '.hash', '.dynsym', '.dynstr', '.got.loc', '.eh_frame',
                        '.dynamic', '.got', '.comment', '.xtensa.info', '.xt.lit', '.xt.prop']:
            run([strip, '-R', section, str(elf)])
        meta = out / 'smbmeta.bin'
        required_slots = max(slots[n] for n in imports)+1
        minor = 1 if required_slots > 58 else 0
        meta.write_bytes(b'SMBABI02' + struct.pack('<HHII', 1, minor, required_slots, 0))
        run([objcopy, '--add-section', '.smbmeta=' + str(meta), str(elf)])
        validate(elf, {symbols[n] for n in imports})
        print(run([prefix + 'size' + suffix, str(elf)]))
        print(f'Built {elf}; host ABI 1.{minor}; {len(imports)} imports; no firmware binding')

if __name__ == '__main__':
    main()
