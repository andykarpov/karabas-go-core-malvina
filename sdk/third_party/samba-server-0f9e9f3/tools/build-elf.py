"""Сборка SMB.ELF из исходников elf/ в активированном окружении ESP-IDF 6.1.0."""
import argparse
import hashlib
import os
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, default=ROOT/'build/elf')
    parser.add_argument('--optimization', choices=('Oz', 'Os'), default='Oz',
                        help='Oz соответствует опубликованной сборке и уменьшает расход SRAM')
    args = parser.parse_args()
    idf = Path(os.environ.get('IDF_PATH', ''))/'tools/idf.py'
    # export.ps1/export.sh use the major.minor value ("6.1"), not "6.1.0".
    if not idf.is_file() or not os.environ.get('ESP_IDF_VERSION'):
        parser.error('Требуется активировать ESP-IDF 6.1.0: export.ps1 / export.sh')
    header = idf.parents[1]/'components/esp_common/include/esp_idf_version.h'
    version = dict(re.findall(r'^#define ESP_IDF_VERSION_(MAJOR|MINOR|PATCH)\s+(\d+)',
                             header.read_text(encoding='utf-8'), re.M))
    if tuple(version.get(k) for k in ('MAJOR', 'MINOR', 'PATCH')) != ('6', '1', '0'):
        parser.error('Для этого ABI требуется SDK ESP-IDF 6.1.0')
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    sdk = out/'sdk'
    subprocess.run([sys.executable, str(idf.resolve()), '-B', str(sdk),
        '-DIDF_TARGET=esp32s3', '-DPROJECT_VER=2026.12.07-smb-abi1',
        '-DSDKCONFIG='+str(sdk/'sdkconfig'),
        '-DSDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.release',
        '-DCCACHE_ENABLE=OFF', 'reconfigure'], cwd=ROOT/'elf', check=True)
    for stage in ('prepare', 'link'):
        subprocess.run([sys.executable, str(ROOT/'tools/build-smb-elf.py'), stage,
            '--sdk-build', str(sdk), '--output', str(out),
            '--optimization', args.optimization], check=True)
    elf = out/'SMB.ELF'
    digest = hashlib.sha256(elf.read_bytes()).hexdigest()
    (out/'SHA256SUMS').write_text(digest+'  SMB.ELF\n', encoding='ascii')
    print('SHA256 '+digest)


if __name__ == '__main__':
    main()
