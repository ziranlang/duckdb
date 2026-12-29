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

## Boxed C values

The adapter uses the MIT DuckDB 1.2.2 `src/main/capi/duckdb_value-c.cpp` semantics with the existing portable date and two-limb integer code. It implements the scalar storage and casts in C99 because the upstream `Value` implementation requires the C++ engine. Handles belong to this module and cannot cross into libduckdb.

- Box booleans, signed and unsigned integers through 128 bits, floats, doubles, decimals, dates, times, timestamps, intervals, UUIDs, enums, VARCHAR, BLOB, BIT, VARINT and SQL NULL. Check allocation results and `duckdb_is_null_value` before reading. Destroy each value with `duckdb_destroy_value(&v)`.
- `duckdb_get_value_type(v)` borrows the type until the value is destroyed. Successful numeric casts can replace both the value and its type. For example, reading `2.5` as `int32` leaves an INTEGER containing `2`. Failed integer casts leave the original intact and return the signed minimum or unsigned zero. Those results can also be valid values.
- Destroy separately created types with `duckdb_destroy_logical_type`. Enum values own their dictionary independently. Constructors copy input buffers. Free returned strings, aliases, dictionary labels and the `data` of returned BLOB, BIT and VARINT records with `duckdb_free`, even if the source value has already been destroyed.
- Use valid input layouts, distinct enum labels, representable decimals and finite civil times. Check infinities first. Validity writes require a writable mask of sufficient size. A missing read mask means all rows are valid.

Conversions cover numeric and decimal reads, decimal integer strings, Boolean and UUID text, escaped blobs, bit strings, VARINT magnitudes, and finite timestamp precision and date/time extraction. Use matching getters outside these conversions. This subset excludes engine-dependent casts, general SQL literal parsing, named time zones, nested value construction, catalog registration, SQL execution and result sets.

## Nested logical types

Build LIST, ARRAY, MAP, STRUCT and UNION descriptors from primitive or nested types. Constructors copy names and child types, including aliases and enum dictionaries. A type borrowed from a value can therefore be used during construction and the value destroyed afterward. Every child or member type returned by an accessor is independently owned. Release it with `duckdb_destroy_logical_type` and free returned names with `duckdb_free`.

As in DuckDB 1.2.2 `logical_types-c.cpp`, the list child of a MAP is a STRUCT with `key` and `value` fields. STRUCT access on a UNION includes an unnamed UTINYINT tag at index zero. UNION member access skips the tag.

The six frontend examples call `dateDays`, `timeMicros`, `timestampDays` (safe integer microseconds), `hugeHigh` (signed upper limb as a number) and `rowValid` (one unsigned 32-bit word). Invalid temporal inputs return NaN. Use the C header for full-width values.

From the SDK checkout run `modules/duckdb/tests/reference.sh /absolute/path/to/libduckdb` with the extracted [Linux x86-64 DuckDB 1.2.2 release](https://github.com/duckdb/duckdb/releases/download/v1.2.2/libduckdb-linux-amd64.zip). The test checks the loaded version, executes identical vectors against the reference library, native C99 with undefined-behavior checks and a ZX image, and compares their output.
