# DuckDB client values

Use `<duckdb.h>` in a ZX C99 client or include this package directory in a native C99 build with `-lm`. The adapter shares the BSD-3-Clause `ziran/time` Gregorian calendar. DuckDB 1.2.2's MIT [C interface](https://github.com/duckdb/duckdb/blob/v1.2.2/src/include/duckdb.h) and C++ `src/common/types` define the layouts, time-zone packing, infinity sentinels and integer conversions. The header implements those conventions locally without an engine, host clock or C++ runtime.

```c
#include <duckdb.h>
int main(void) {
  duckdb_timestamp instant = {-1};
  duckdb_timestamp_struct parts = duckdb_from_timestamp(instant);
  return parts.date.year != 1969 || parts.time.micros != 999999;
}
```

Use valid civil fields and representable finite times for conversions. Check infinities first. Pair each value constructor with its matching getter and `duckdb_destroy_value`. Check SQL nulls before reading. Handles belong to this module and cannot cross into libduckdb. Validity writes require a writable mask of sufficient size. A missing read mask means all rows are valid. SQL execution, result sets and implicit casts are outside this client subset.

The six frontend examples call `dateDays`, `timeMicros`, `timestampDays` (safe integer microseconds), `hugeHigh` (signed upper limb as a number) and `rowValid` (one unsigned 32-bit word). Invalid temporal inputs return NaN. Use the C header for full-width values.

From the SDK checkout run `modules/duckdb/tests/reference.sh /absolute/path/to/libduckdb` with the extracted [Linux x86-64 DuckDB 1.2.2 release](https://github.com/duckdb/duckdb/releases/download/v1.2.2/libduckdb-linux-amd64.zip). The test checks the loaded version, executes identical vectors against the reference library, native C99 with undefined-behavior checks and a ZX image, and compares their output.
