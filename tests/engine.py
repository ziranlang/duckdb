"""Run each program natively and from a saved ZX image. Both must print the same text."""
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import subprocess
import tempfile

MODULE = Path(__file__).resolve().parents[1]
SDK = MODULE.parents[1]
HOME = Path(os.environ.get('DUCKDB_HOME', MODULE / 'build/linux'))
PROGRAMS = ['database', 'append', 'rows', 'callbacks', 'tables', 'arrow']


def environment(directory):
    packages = [str(HOME / 'lib/pkgconfig'), *filter(None, [os.environ.get('PKG_CONFIG_PATH')])]
    return dict(os.environ, ZIRAN_ROOT=str(SDK), DUCKDB_TEST_DIR=str(directory),
                PKG_CONFIG_PATH=os.pathsep.join(packages))


def compare(name):
    with tempfile.TemporaryDirectory(prefix='duckdb-c-') as tmp:
        work = Path(tmp).resolve()
        source, native, image = MODULE / 'tests' / (name + '.c'), work / 'native', work / 'program.zx'
        subprocess.run(['cc', '-std=c99', '-D_GNU_SOURCE', '-Wall', '-Wextra', '-Werror', source,
                        '-I', HOME / 'include', '-L', HOME / 'lib', f'-Wl,-rpath,{HOME / "lib"}',
                        '-lduckdb', '-lm', '-o', native], check=True, timeout=60)
        subprocess.run([SDK / 'build/ziran-compile', 'build', source, '--target', 'zx', '-o', image],
                       cwd=SDK, env=environment(work), check=True, stdout=subprocess.DEVNULL, timeout=60)
        texts = []
        for command in ([native], [SDK / 'ziran', 'run', image]):
            directory = work / f'files{len(texts)}'
            directory.mkdir()
            texts.append(subprocess.run(command, cwd=SDK, env=environment(directory), check=True,
                                        capture_output=True, timeout=60).stdout)
        if texts[0] != texts[1]:
            raise SystemExit(f'{name}.c printed different text natively and on ZX')
        return f'PASS {name}.c prints the same {len(texts[0].splitlines())} lines natively and on ZX'


if __name__ == '__main__':
    if not (HOME / 'lib/libduckdb.so').is_file():
        raise SystemExit('Get DuckDB 1.2.2 with python3 -B build-linux.py or set DUCKDB_HOME')
    with ThreadPoolExecutor(3) as pool:
        for line in pool.map(compare, PROGRAMS):
            print(line)
