#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
lib=${1:?Pass the absolute directory containing DuckDB 1.2.2 duckdb.h and libduckdb.so}
work=$(mktemp -d "${TMPDIR:-/tmp}/duckdb-reference.XXXXXXXX")
trap 'rm -rf "$work"' EXIT
cc -std=c99 -DREFERENCE -I"$lib" tests/values.c -L"$lib" -Wl,-rpath,"$lib" -lduckdb -o "$work/reference"
cc -std=c99 -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover -I"$lib" -c provider.c -o "$work/provider.o"
cc -std=c99 -Wall -Wextra -Werror -Wno-missing-field-initializers -fsanitize=undefined -fno-sanitize-recover -DZIRAN_DUCKDB_PROVIDER -I. tests/values.c "$work/provider.o" -L"$lib" -Wl,-rpath,"$lib" -lduckdb -lm -o "$work/client"
"$work/reference" > "$work/expected"
"$work/client" > "$work/actual"
diff -u "$work/expected" "$work/actual"
cd ../..
ZIRAN_ROOT=$PWD build/ziran-compile build modules/duckdb/tests/values.c --target zx -o "$work/values.zx"
build/ziran-run "$work/values.zx" > "$work/zx"
diff -u "$work/expected" "$work/zx"
