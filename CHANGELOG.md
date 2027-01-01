# Unreleased

- Append rows, read texts and single values, and call SQL functions faster on ZX. Appended rows wait in the program until DuckDB gets many at once.
- Use the shared SQL core. Real numbers have the same text as in DuckDB, also where two short texts are equally close.
- Open DuckDB databases from ZX programs on Linux and run queries, prepared statements and streams with every column type.
- Append rows, register functions, casts and tables, read query profiles and exchange Arrow data from ZX programs.
- Read materialized DuckDB 1.2.2 queries as chunks or typed cells with column metadata and error details.
- Run aggregate callbacks across local chunks with grouped state, overloads and cleanup on failure.
- Define scalar function overloads and run C callbacks on local chunks with error and ownership handling.
- Cast typed collections to MAP and UNION values and read independently owned map keys and values.
- Construct boxed LIST, ARRAY and STRUCT values and extract independent children with typed SQL nulls.
- Fill and reuse DuckDB data chunks with flat and nested vectors, strings and null masks.
- Build and inspect nested LIST, ARRAY, MAP, STRUCT and UNION logical types.
- Box scalar values, inspect logical types and convert numeric, text and binary data in C99 and ZX.
- Convert DuckDB temporal and HUGEINT values and work with SQL nulls in portable C99.
