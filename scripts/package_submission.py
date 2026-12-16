"""Package the committed Group 4 source tree and evidence, preserving Git bytes."""
import argparse
import hashlib
from pathlib import Path
import subprocess
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED

ROOT = Path(__file__).resolve().parents[1]
PREFIX = 'Group4_SoC/'
SKIP = {'main', 'report/final/SHA256SUMS.txt', 'submission/SHA256SUMS.txt'}
SOURCE = {'.c','.cpp','.h','.v','.vhd','.sv','.s','.ld','.m','.slx','.py','.sh','.ps1',
          '.tcl','.xdc','.sdc','.patch','.xsa','.hwh','.bit'}


def include(path):
    if path in SKIP or path.startswith(('report/defence/', 'report/final/Group_4_')):
        return False
    return not (path.startswith('submission/') and path != 'submission/README.md')


def git(*args):
    return subprocess.check_output(['git', *args], cwd=ROOT)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def package(revision, output):
    commit = git('rev-parse', '--verify', '--end-of-options', revision+'^{commit}').decode().strip()
    entries = {}
    seen = set()
    for entry in git('ls-tree', '-r', '-z', commit).split(b'\0'):
        if not entry:
            continue
        meta, raw_path = entry.split(b'\t', 1)
        mode, kind, oid = meta.split()
        name = raw_path.decode()
        if not include(name):
            if Path(name).suffix.lower() in SOURCE or Path(name).name == 'Makefile':
                raise ValueError(f'Excluded source: {name}')
            continue
        if mode not in [b'100644', b'100755'] or kind != b'blob' or name.casefold() in seen:
            raise ValueError(f'Unexpected mode or duplicate: {name}')
        seen.add(name.casefold())
        entries[name] = (oid, int(mode, 8))
    required = {'Makefile', 'hls/axi_lite/fcs_mpc.cpp', 'arm/motor.c', 'tests/tb_fcs_mpc_axi_lite.cpp',
                'traces/maxon_repeat.csv', 'scripts/verify_submission.py', 'pynq/closed_loop_d8/build.sh',
                'results/pynq_z1/closed_loop_d8/main.c', 'results/pynq_z1/closed_loop_d8/fcs_mpc_axi_lite_D8.xsa',
                'report/final/optimization/02_level3/level3.patch', 'Simulink_model/Maxom_fcs_noncascaded.slx'}
    if required - entries.keys():
        raise ValueError(sorted(required - entries.keys()))
    output.parent.mkdir(parents=True, exist_ok=True)
    digests = {}
    inventory = ['path\tbytes\tsha256\n']
    with ZipFile(output, 'x') as z:
        def emit(name, data, mode=0o100644):
            info = ZipInfo(PREFIX+name)
            info.create_system = 3
            info.external_attr = mode << 16
            z.writestr(info, data, compress_type=ZIP_DEFLATED, compresslevel=6)
            digests[name] = sha(data)

        with subprocess.Popen(['git', 'cat-file', '--batch'], cwd=ROOT, stdin=subprocess.PIPE,
                              stdout=subprocess.PIPE) as proc:
            for name, (oid, mode) in sorted(entries.items()):
                proc.stdin.write(oid+b'\n')
                proc.stdin.flush()
                obj, kind, size = proc.stdout.readline().split()
                data = proc.stdout.read(int(size))
                if obj != oid or kind != b'blob' or len(data) != int(size) or proc.stdout.read(1) != b'\n':
                    raise RuntimeError(f'Invalid Git response for {name}')
                emit(name, data, mode)
                inventory.append(f'{name}\t{len(data)}\t{digests[name]}\n')
            proc.stdin.close()
            if proc.wait():
                raise RuntimeError('git cat-file failed')
        emit('SOURCE_REVISION.txt', (commit+'\n').encode())
        emit('INVENTORY.tsv', ''.join(inventory).encode())
        emit('SHA256SUMS.txt', ''.join(f'{v}  {k}\n' for k,v in sorted(digests.items())).encode())
    with ZipFile(output) as z:
        if len(z.infolist()) != len(digests):
            raise ValueError('Unexpected archive file count')
        for path, digest in digests.items():
            if sha(z.read(PREFIX+path)) != digest:
                raise ValueError(f'Checksum failed for {path}')
    print(f'{commit} / {len(entries)} Git files / {len(digests)} archive members')
    print(f'{sha(output.read_bytes())}  {output.name}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--revision', default='HEAD')
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    package(args.revision, args.output)
