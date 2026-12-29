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

## The engine in a ZX program

On Linux a ZX image can open real databases with the same header. Get the pinned DuckDB 1.2.2 library, then point `pkg-config` at it when the image runs:

```sh
python3 -B modules/duckdb/build-linux.py
export PKG_CONFIG_PATH=$PWD/modules/duckdb/build/linux/lib/pkgconfig
ziran run client.c
```

The provider in `engine.c` calls the library. Values, types, vectors and chunks stay in the program's memory, and each call copies the records that it needs. A program that opens no database needs no library.

| Part | Functions | Test |
| --- | --- | --- |
| Databases, configuration, results of every column type, statements, pending and streamed queries | `duckdb_open…`, `duckdb_query`, `duckdb_prepare…`, `duckdb_bind_…`, `duckdb_pending_…` | `tests/database.c` |
| Appenders, table descriptions, named types and query profiles | `duckdb_append…`, `duckdb_table_description_…`, `duckdb_register_logical_type`, `duckdb_profiling_info_…` | `tests/append.c` |
| Scalar functions, aggregates and casts in C | `duckdb_register_…_function`, `duckdb_register_…_function_set` | `tests/callbacks.c` |
| Table functions, replacement scans and tasks | `duckdb_table_function_…`, `duckdb_bind_…`, `duckdb_init_…`, `duckdb_replacement_scan_…`, `duckdb_execute_tasks…` | `tests/tables.c` |
| Arrow results and views of a program's Arrow data | `duckdb_query_arrow…`, `duckdb_arrow_scan`, `duckdb_arrow_array_scan` | `tests/arrow.c` |

Differences from a native program:

- DuckDB calls back only on the program's thread. Registering a function, cast, table function or Arrow stream sets `threads = 1` for the database.
- A MAP or UNION value cannot be bound, appended or passed as a parameter, because the 1.2.2 C interface has no constructor for it.
- A profiling node is a path from the root. After another query it describes that query's plan.
- A view of an Arrow stream gives the right rows for every query. In a native program DuckDB 1.2.2 ignores filters on such a view and can crash when a query reads only some columns. The provider reads the whole stream through a second view named `ziran_arrow_1`, `ziran_arrow_2` and so on.
- `duckdb_result_arrow_array` needs DuckDB's default Arrow settings.

`python3 -B tests/engine.py` runs each program natively and from a saved image and compares the text.

## Boxed C values

The adapter uses the MIT DuckDB 1.2.2 `src/main/capi/duckdb_value-c.cpp` semantics with the existing portable date and two-limb integer code. It implements the scalar storage and casts in C99 because the upstream `Value` implementation requires the C++ engine. In a native build handles belong to this module and cannot cross into libduckdb.

- Box booleans, signed and unsigned integers through 128 bits, floats, doubles, decimals, dates, times, timestamps, intervals, UUIDs, enums, VARCHAR, BLOB, BIT, VARINT and SQL NULL. Check allocation results and `duckdb_is_null_value` before reading. Destroy each value with `duckdb_destroy_value(&v)`.
- `duckdb_get_value_type(v)` borrows the type until the value is destroyed. Successful numeric casts can replace both the value and its type. For example, reading `2.5` as `int32` leaves an INTEGER containing `2`. Failed integer casts leave the original intact and return the signed minimum or unsigned zero. Those results can also be valid values.
- Destroy separately created types with `duckdb_destroy_logical_type`. Enum values own their dictionary independently. Constructors copy input buffers. Free returned strings, aliases, dictionary labels and the `data` of returned BLOB, BIT and VARINT records with `duckdb_free`, even if the source value has already been destroyed.
- Use valid input layouts, distinct enum labels, representable decimals and finite civil times. Check infinities first. Validity writes require a writable mask of sufficient size. A missing read mask means all rows are valid.

Conversions cover numeric and decimal reads, decimal integer strings, Boolean and UUID text, escaped blobs, bit strings, VARINT magnitudes, and finite timestamp precision and date/time extraction. Use matching getters outside these conversions. This subset excludes engine-dependent casts, general SQL literal parsing, named time zones, catalog registration and SQL execution. The optional query provider below supplies materialized results to native programs.

## Structured values

Pass the element type to `duckdb_create_list_value` or `duckdb_create_array_value`. Pass the complete STRUCT type and one value per field to `duckdb_create_struct_value`. The constructors copy the schema and convert copies of the inputs. Use `duckdb_create_null_value()` for SQL NULL. A null C handle is invalid. SQL NULL children retain their declared type.

Use `duckdb_get_list_size`, `duckdb_get_list_child` and `duckdb_get_struct_child` to inspect values. Each returned child is independently owned and must be released with `duckdb_destroy_value`. The LIST getters do not accept ARRAY. Inspect ARRAY length through its logical type. `duckdb_get_varchar` formats nested values when their scalar children support text conversion.

DuckDB 1.2.2 exposes MAP and UNION construction through typed casts in the C value API. For example, pass a VARCHAR containing `{first=1, second=NULL}` to `duckdb_create_list_value` with a MAP(VARCHAR, INTEGER) element type. Extract the map with `duckdb_get_list_child`. `duckdb_get_map_size` counts entries in input order. `duckdb_get_map_key` and `duckdb_get_map_value` return owned copies or a null handle for an invalid index. An SQL NULL entry returns a typed null value. Keys must be unique after conversion and cannot be SQL NULL.

Collection text accepts brace-delimited key/value pairs, quoted tokens and nested MAP, LIST and fixed-size ARRAY text. UNION casts support matching member types and numeric widening with a unique preferred member. The public 1.2.2 C interface exposes no standalone UNION value constructor or tag getter. `tests/values.c` exercises both types through typed collections.

For nested STRUCT inputs, use matching field names in the same order. Use matching decimal widths and scales. Unsupported conversions and invalid inputs return a null handle. `tests/structured_values.h` exercises these constructors and getters from `tests/values.c`.

## Nested logical types

Build LIST, ARRAY, MAP, STRUCT and UNION descriptors from primitive or nested types. Constructors copy names and child types, including aliases and enum dictionaries. A type borrowed from a value can therefore be used during construction and the value destroyed afterward. Every child or member type returned by an accessor is independently owned. Release it with `duckdb_destroy_logical_type` and free returned names with `duckdb_free`.

As in DuckDB 1.2.2 `logical_types-c.cpp`, the list child of a MAP is a STRUCT with `key` and `value` fields. STRUCT access on a UNION includes an unnamed UTINYINT tag at index zero. UNION member access skips the tag.

## Data chunks and vectors

Use `duckdb_create_data_chunk` with concrete logical types. The chunk copies the schema and owns its flat vectors, nested children, validity masks and string storage. Destroy the input types independently. `duckdb_vector_get_column_type` returns a separate owned type. Release it with `duckdb_destroy_logical_type`.

Write at most `duckdb_vector_size()` rows per chunk and set the cardinality with `duckdb_data_chunk_set_size`. Initialize each cell or mark it null. Call `duckdb_vector_ensure_validity_writable` before obtaining a mask to modify. A null mask reads as all valid. Use the physical storage width for decimals and enums. String and blob assignments copy bytes. Read `duckdb_string_t` by length because the data may contain embedded zero bytes and has no guaranteed terminator.

LIST and MAP use `duckdb_list_entry` offsets and lengths. Reserve child capacity before filling it and set its used size separately. ARRAY children are flattened in row order. STRUCT and UNION fields have their own vectors. Reacquire data and validity pointers after reserve or reset. Reset clears row counts, null masks and string storage. Write fresh rows before reuse. Destroy the chunk with `duckdb_destroy_data_chunk`.

`tests/chunks.h` calls all 23 chunk, vector and string access APIs against DuckDB 1.2.2, native C99 and ZX. It exercises 2,048 rows and grows a LIST of STRUCTs containing ARRAY and VARCHAR fields to 2,081 elements. This interface builds local flat batches. `tests/database.c` fetches the same chunks from the engine.

## Materialized query results

DuckDB 1.2.2 has no `duckdb_result_from_arrow_array`. The native provider uses the MIT DuckDB 1.2.2 C API (`result-c.cpp` and `value-c.cpp`) for real SQL, materialization and SQL casts. The C99 reader reuses this module’s logical types, vector allocation, validity masks and string storage. Compile the provider against the upstream header and the application against this directory. For example, from this directory with `lib` pointing to the extracted release, run

```sh
cc -std=c99 -I"$lib" -c provider.c -o "$TMPDIR/duckdb-provider.o"
cc -std=c99 -DZIRAN_DUCKDB_PROVIDER -I. client.c "$TMPDIR/duckdb-provider.o" \
  -L"$lib" -Wl,-rpath,"$lib" -lduckdb -lm -o "$TMPDIR/client"
```

Use `duckdb_open`, `duckdb_connect` and `duckdb_query`. Inspect `duckdb_result_error` and `duckdb_result_error_type` on failure. Always call `duckdb_destroy_result`, including on query failure, then disconnect and close. Database and connection handles belong to the engine. Only pass results, logical types and chunks from the reader to this module. A statement can have side effects even when an unsupported output column causes the reader to reject the result.

Choose one access mode per result. Use `duckdb_result_get_chunk` for indexed access or `duckdb_fetch_chunk` for sequential reads. Destroy each copied chunk independently. For legacy reads use `duckdb_value_*`, `duckdb_column_data` and `duckdb_nullmask_data`. Names, internal strings, column buffers and masks are borrowed until result destruction. Free owned VARCHAR, string data and blob data with `duckdb_free`. Destroy each `duckdb_column_logical_type` separately. Legacy VARCHAR reads follow 1.2.2’s NUL-terminated convention. Chunk strings preserve embedded zeros.

Supported columns are BOOLEAN, signed and unsigned integers through 128 bits, FLOAT, DOUBLE, DECIMAL, VARCHAR, BLOB, DATE, TIME, TIMESTAMP and INTERVAL. Other schemas return `DUCKDB_ERROR_NOT_IMPLEMENTED`. Streaming, Arrow and prepared statements are outside this native provider.

The default header exposes `ziran_duckdb_adopt_result` for hosts supplying a materialized `zd_query_source` as in `provider.c`. Successful adoption transfers the source and its malloc-allocated schema, including for a query error. Failed adoption leaves ownership with the caller. The provider keeps metadata and legacy arrays alive until `destroy`, supplies flat DuckDB vector buffers until `release`, and provides SQL conversion and text allocation callbacks. The native binding is opt-in.

## Cast callbacks

DuckDB 1.2.2’s MIT `src/main/capi/cast_function-c.cpp` defines the callback contract. The C99 implementation reuses the module’s nested type copies and flat vectors. Set source and target types on a `duckdb_cast_function`, then supply a callback. The descriptor copies both schemas. Its extra data remains caller-owned until `ziran_duckdb_bind_cast` succeeds. Binding snapshots the signature and callback and transfers the extra data to the bound cast, clearing it on the descriptor. Destroy the descriptor with `duckdb_destroy_cast_function` and the binding with `ziran_duckdb_destroy_bound_cast`. Only the binding runs the data destructor.

Pass a matching single-column chunk to `ziran_duckdb_execute_cast(bound, mode, input, &output, &error)`. The callback writes output validity, including input nulls. Returning false in `DUCKDB_CAST_NORMAL` discards the output and returns `DuckDBError`. In `DUCKDB_CAST_TRY`, use `duckdb_cast_function_set_row_error` for each failed row and continue filling the vector. The caller owns both chunks and frees any copied error with `duckdb_free`. The local executor retains the implicit cost as metadata and performs explicit casts only. SQL registration and implicit cast selection require the engine.

## Scalar function callbacks

Create a `duckdb_scalar_function`, set its name, parameter and return types, and supply a C callback with `duckdb_scalar_function_set_function`. Add it to a `duckdb_scalar_function_set`. The set copies the signature and shares the callback and extra data as in DuckDB 1.2.2 `scalar_function-c.cpp`. Destroy the original function and parameter types independently. The extra-data destructor runs when the last owner releases the callback.

The module-specific `ziran_duckdb_execute_scalar(set, input, &output, &error)` invokes a matching callback on a flat chunk. Pass an empty output slot. Destroy the returned single-column chunk with `duckdb_destroy_data_chunk` and release any error message with `duckdb_free`. The input stays caller-owned. The executor requires a unique matching signature, including fixed parameters, varargs or ANY. It performs no implicit SQL argument casts. Missing or ambiguous matches return `DuckDBError`.

Callbacks set output validity for flat input, including rows with null arguments. An explicit SQLNULL column suppresses execution unless special handling is enabled. Volatile zero-argument functions retain individual row results. Local execution has no SQL catalog or optimizer. In `tests/values.c` only the reference build registers the same callbacks in an in-memory DuckDB database and executes SQL to check the portable results.

## Aggregate callbacks

Use `duckdb_create_aggregate_function` to declare a name, parameter types and return type. Supply size, initialization, update, combine and finalize callbacks together with `duckdb_aggregate_function_set_functions`. An overload set copies the signature and shares the callback data. Destroy the original descriptor after adding it. The extra-data destructor runs once when the last owner releases it.

`ziran_duckdb_execute_aggregate(set, chunks, chunk_count, group_ids, group_count, &output, &error)` reduces one or more local chunks. Supply one group ID array per chunk, with one zero-based ID per row. For a global aggregate pass `NULL` and `1`. Use a typed zero-row chunk for empty input. The executor requires a unique matching overload and returns one column with one row per group in ID order, up to `duckdb_vector_size()` groups. It does not perform SQL binding, implicit casts or registration.

State pointers address the storage requested by the size callback. Update receives one pointer per row, so repeated group IDs share state. Each nonempty chunk produces partial states that combine into the final states. Check vector validity in update and set output validity in finalize. As in DuckDB 1.2.2 `aggregate_function-c.cpp`, flat updates receive nullable input. Special handling is signature metadata for the SQL planner.

Use `duckdb_aggregate_function_set_destructor` to release resources inside states. The executor frees the buffers, including on callback failure. An initializer reporting an error must leave its state safe to destroy. The caller retains the input chunks, destroys the output with `duckdb_destroy_data_chunk` and frees any copied callback error with `duckdb_free`. `tests/values.c` compares the same C callbacks with grouped and global queries in the reference library.

## Examples and verification

The six frontend examples call `dateDays`, `timeMicros`, `timestampDays` (safe integer microseconds), `hugeHigh` (signed upper limb as a number) and `rowValid` (one unsigned 32-bit word). Invalid temporal inputs return NaN. Use the C header for full-width values.

From the SDK checkout run `modules/duckdb/tests/reference.sh /absolute/path/to/libduckdb` with the extracted [Linux x86-64 DuckDB 1.2.2 release](https://github.com/duckdb/duckdb/releases/download/v1.2.2/libduckdb-linux-amd64.zip). The test checks the loaded version, executes identical vectors against the reference library, native C99 with undefined-behavior checks and a ZX image, and compares their output.

`tests/query_results.h` runs identical SQL assertions directly against DuckDB and through the native C99 provider. The standalone ZX run covers the engine-free suite and rejection of incomplete provider input.
