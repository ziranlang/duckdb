"""Place Ziran's Linux DuckDB dependency under this module's build directory."""
from hashlib import sha256
import os
from pathlib import Path
import platform
import shlex
import sys
from tempfile import TemporaryDirectory
from urllib.request import urlopen
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parent
PREFIX = ROOT / 'build/linux'
VERSION = '1.2.2'
URL = f'https://github.com/duckdb/duckdb/releases/download/v{VERSION}/libduckdb-linux-amd64.zip'
DIGEST = '91b06f8d4bca471bab4f46c676ae2a58c9ca18987d0ec3d25fd95aabaf9eef3e'
FILES = {'duckdb.h': 'include/duckdb.h', 'libduckdb.so': 'lib/libduckdb.so'}
PKG_CONFIG = f'''prefix=${{pcfiledir}}/../..
Name: DuckDB
Description: DuckDB for Ziran on Linux
Version: {VERSION}
Cflags: -I${{prefix}}/include
Libs: -L${{prefix}}/lib -Wl,-rpath,${{prefix}}/lib -lduckdb
'''


def publish(name, data):
    dest = PREFIX / name
    dest.parent.mkdir(parents=True, exist_ok=True)
    partial = dest.with_name(dest.name + '.' + str(os.getpid()))
    try:
        partial.write_bytes(data)
        partial.replace(dest)
    finally:
        partial.unlink(missing_ok=True)


def build(package=None):
    if sys.platform != 'linux' or platform.machine() != 'x86_64':
        raise SystemExit('DuckDB publishes this library for Linux on x86-64')
    with TemporaryDirectory(prefix='duckdb-linux-') as tmp:
        if package is None:
            package = Path(tmp) / 'libduckdb.zip'
            with urlopen(URL, timeout=45) as response, package.open('wb') as out:
                for chunk in iter(lambda: response.read(1024 * 1024), b''):
                    if out.tell() + len(chunk) > 64 * 1024 * 1024:
                        raise SystemExit('DuckDB archive too large')
                    out.write(chunk)
        if sha256(package.read_bytes()).hexdigest() != DIGEST:
            raise SystemExit('Unexpected DuckDB archive digest')
        with ZipFile(package) as archive:
            for name, dest in FILES.items():
                publish(dest, archive.read(name))
        publish('lib/pkgconfig/duckdb.pc', PKG_CONFIG.encode())
    print('PKG_CONFIG_PATH=' + shlex.quote(str(PREFIX / 'lib/pkgconfig')))


if __name__ == '__main__':
    build(Path(sys.argv[1]) if len(sys.argv) > 1 else None)
