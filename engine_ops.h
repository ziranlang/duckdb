#ifndef ZIRAN_DUCKDB_ENGINE_OPS_H
#define ZIRAN_DUCKDB_ENGINE_OPS_H

/* duckdb.engine(operation, address) reads ZD_SLOTS 64-bit slots at ADDRESS in the
 * image's C memory and writes them back with the result in the first one. Handles
 * travel as the address of the ZX value that holds them, and records, text and
 * buffers as addresses. The provider checks every range and handle, and no host
 * pointer enters the image. */
enum { ZD_SLOTS = 12 };

#define ZD_OPERATIONS(X)                                                               \
  X(NEW, new)                                                                          \
  X(CLOSE, close)                                                                      \
  X(OPEN, open)                                                                        \
  X(CONNECT, connect)                                                                  \
  X(CONNECTION, connection)                                                            \
  X(CONFIG, config)                                                                    \
  X(TEXT, text)                                                                        \
  X(QUERY, query)                                                                      \
  X(COLUMN, column)                                                                    \
  X(FETCH, fetch)                                                                      \
  X(CELLS, cells)                                                                      \
  X(CONVERT, convert)                                                                  \
  X(PREPARE, prepare)                                                                  \
  X(STATEMENT, statement)                                                              \
  X(BIND, bind)                                                                        \
  X(PENDING, pending)                                                                  \
  X(APPENDER, appender)                                                                \
  X(APPEND, append)                                                                    \
  X(DESCRIBE, describe)                                                                \
  X(PROFILE, profile)                                                                  \
  X(TASKS, tasks)                                                                      \
  X(REGISTER, register)                                                                \
  X(REGISTER_TYPE, register_type)                                                      \
  X(TABLE_FUNCTION, table_function)                                                    \
  X(REPLACEMENT, replacement)                                                          \
  X(INFO, info)                                                                        \
  X(RECORDS, records)                                                                  \
  X(ARROW_QUERY, arrow_query)                                                          \
  X(ARROW_EXPORT, arrow_export)                                                        \
  X(ARROW_SCAN, arrow_scan)                                                            \
  X(ARROW_PUT, arrow_put)

#define ZD_OPERATION_ID(name, function) ZD_OP_##name,

enum { ZD_OPERATIONS(ZD_OPERATION_ID) ZD_OP_COUNT };

#undef ZD_OPERATION_ID

/* Kinds of handles. */
enum {
  ZD_DATABASE = 1,
  ZD_CONNECTION,
  ZD_CONFIGURATION,
  ZD_CACHE,
  ZD_RESULT,
  ZD_PREPARED,
  ZD_EXTRACTED,
  ZD_PENDING,
  ZD_APPENDER,
  ZD_DESCRIPTION,
  ZD_TASK_STATE,
  ZD_TABLE_FUNCTION,
  ZD_ARROW
};

/* What one operation does with its handle. */
enum { ZD_CONFIG_VERSION, ZD_CONFIG_COUNT, ZD_CONFIG_FLAG, ZD_CONFIG_SET };

enum { ZD_CONNECTION_INTERRUPT, ZD_CONNECTION_PROGRESS, ZD_CONNECTION_FINISHED };

enum { ZD_QUERY_SQL, ZD_QUERY_PREPARED, ZD_QUERY_STREAMING, ZD_QUERY_PENDING };

enum { ZD_PREPARE_SQL, ZD_PREPARE_EXTRACT, ZD_PREPARE_EXTRACTED };

enum {
  ZD_STATEMENT_PARAMETERS,
  ZD_STATEMENT_PARAMETER_TYPE,
  ZD_STATEMENT_PARAMETER_LOGICAL_TYPE,
  ZD_STATEMENT_PARAMETER_INDEX,
  ZD_STATEMENT_TYPE,
  ZD_STATEMENT_CLEAR
};

enum { ZD_PENDING_START, ZD_PENDING_EXECUTE, ZD_PENDING_CHECK, ZD_PENDING_FINISHED };

enum {
  ZD_APPENDER_CREATE,
  ZD_APPENDER_COLUMNS,
  ZD_APPENDER_COLUMN_TYPE,
  ZD_APPENDER_FLUSH,
  ZD_APPENDER_CLOSE,
  ZD_APPENDER_ADD_COLUMN,
  ZD_APPENDER_CLEAR_COLUMNS,
  ZD_APPENDER_BEGIN_ROW,
  ZD_APPENDER_END_ROW,
  ZD_APPENDER_DEFAULT,
  ZD_APPENDER_DEFAULT_TO_CHUNK,
  ZD_APPENDER_CHUNK
};

enum { ZD_DESCRIBE_CREATE, ZD_DESCRIBE_DEFAULT };

enum { ZD_PROFILE_EXISTS, ZD_PROFILE_VALUE, ZD_PROFILE_METRICS, ZD_PROFILE_CHILDREN };

enum {
  ZD_TASKS_DATABASE,
  ZD_TASKS_FOREVER,
  ZD_TASKS_SOME,
  ZD_TASKS_FINISH,
  ZD_TASKS_FINISHED
};

enum { ZD_REGISTER_SCALAR, ZD_REGISTER_AGGREGATE, ZD_REGISTER_CAST };

enum {
  ZD_TABLE_NAME,
  ZD_TABLE_PARAMETER,
  ZD_TABLE_BIND,
  ZD_TABLE_INIT,
  ZD_TABLE_LOCAL_INIT,
  ZD_TABLE_FUNCTION_BODY,
  ZD_TABLE_PUSHDOWN,
  ZD_TABLE_REGISTER
};

enum {
  ZD_INFO_ERROR,
  ZD_INFO_ADD_COLUMN,
  ZD_INFO_PARAMETER_COUNT,
  ZD_INFO_PARAMETER,
  ZD_INFO_NAMED_PARAMETER,
  ZD_INFO_SET_DATA,
  ZD_INFO_BIND_DATA,
  ZD_INFO_INIT_DATA,
  ZD_INFO_LOCAL_DATA,
  ZD_INFO_CARDINALITY,
  ZD_INFO_COLUMN_COUNT,
  ZD_INFO_COLUMN_INDEX,
  ZD_INFO_MAX_THREADS,
  ZD_INFO_FUNCTION_NAME,
  ZD_INFO_ADD_PARAMETER
};

enum {
  ZD_RECORDS_CHUNK,
  ZD_RECORDS_VECTOR,
  ZD_RECORDS_OUTPUT_VECTOR,
  ZD_RECORDS_OUTPUT_CHUNK,
  ZD_RECORDS_STORE_VECTOR,
  ZD_RECORDS_STORE_CHUNK,
  ZD_RECORDS_STATES
};

enum {
  ZD_ARROW_SQL,
  ZD_ARROW_PREPARED,
  ZD_ARROW_ROWS,
  ZD_ARROW_COLUMNS,
  ZD_ARROW_CHANGED
};

enum { ZD_OPEN_PLAIN, ZD_OPEN_CONFIG, ZD_OPEN_CACHED };

enum { ZD_EXPORT_SCHEMA, ZD_EXPORT_PARAMETERS, ZD_EXPORT_ARRAY, ZD_EXPORT_CHUNK };

/* A registration starts with the ZX function that the provider calls. It receives
 * the address of slots: the registration, an event, the number of the call, then
 * arguments that it can replace with results. */
enum {
  ZD_RELEASE,
  ZD_SCALAR,
  ZD_AGGREGATE_INIT,
  ZD_AGGREGATE_UPDATE,
  ZD_AGGREGATE_COMBINE,
  ZD_AGGREGATE_FINALIZE,
  ZD_AGGREGATE_DESTROY,
  ZD_CAST,
  ZD_TABLE_BIND_EVENT,
  ZD_TABLE_INIT_EVENT,
  ZD_TABLE_LOCAL_INIT_EVENT,
  ZD_TABLE_EVENT,
  ZD_REPLACEMENT_EVENT,
  ZD_STREAM_SCHEMA,
  ZD_STREAM_NEXT,
  ZD_STREAM_ERROR
};

/* The types that statements and appenders take without a boxed value. */
#define ZD_BIND_TYPES(X)                                                               \
  X(boolean, bool)                                                                     \
  X(int8, int8_t)                                                                      \
  X(int16, int16_t)                                                                    \
  X(int32, int32_t)                                                                    \
  X(int64, int64_t)                                                                    \
  X(hugeint, duckdb_hugeint)                                                           \
  X(uhugeint, duckdb_uhugeint)                                                         \
  X(decimal, duckdb_decimal)                                                           \
  X(uint8, uint8_t)                                                                    \
  X(uint16, uint16_t)                                                                  \
  X(uint32, uint32_t)                                                                  \
  X(uint64, uint64_t)                                                                  \
  X(float, float)                                                                      \
  X(double, double)                                                                    \
  X(date, duckdb_date)                                                                 \
  X(time, duckdb_time)                                                                 \
  X(timestamp, duckdb_timestamp)                                                       \
  X(timestamp_tz, duckdb_timestamp)                                                    \
  X(interval, duckdb_interval)
#define ZD_APPEND_TYPES(X)                                                             \
  X(bool, bool, BOOLEAN)                                                               \
  X(int8, int8_t, TINYINT)                                                             \
  X(int16, int16_t, SMALLINT)                                                          \
  X(int32, int32_t, INTEGER)                                                           \
  X(int64, int64_t, BIGINT)                                                            \
  X(hugeint, duckdb_hugeint, HUGEINT)                                                  \
  X(uint8, uint8_t, UTINYINT)                                                          \
  X(uint16, uint16_t, USMALLINT)                                                       \
  X(uint32, uint32_t, UINTEGER)                                                        \
  X(uint64, uint64_t, UBIGINT)                                                         \
  X(uhugeint, duckdb_uhugeint, UHUGEINT)                                               \
  X(float, float, FLOAT)                                                               \
  X(double, double, DOUBLE)                                                            \
  X(date, duckdb_date, DATE)                                                           \
  X(time, duckdb_time, TIME)                                                           \
  X(timestamp, duckdb_timestamp, TIMESTAMP)                                            \
  X(interval, duckdb_interval, INTERVAL)
#define ZD_BIND_ID(name, T) ZD_BIND_##name,
#define ZD_APPEND_ID(name, T, tag) ZD_APPEND_##name,

enum {
  ZD_BIND_TYPES(ZD_BIND_ID) ZD_BIND_NULL,
  ZD_BIND_TEXT,
  ZD_BIND_TEXT_LENGTH,
  ZD_BIND_BLOB,
  ZD_BIND_VALUE
};

enum {
  ZD_APPEND_TYPES(ZD_APPEND_ID) ZD_APPEND_NULL,
  ZD_APPEND_TEXT,
  ZD_APPEND_TEXT_LENGTH,
  ZD_APPEND_BLOB,
  ZD_APPEND_VALUE
};

#undef ZD_BIND_ID
#undef ZD_APPEND_ID

/* Records of duckdb.h as an image lays them out. Its pointers take eight bytes, so
 * the layout is that of a 64-bit host. engine.h checks the sizes. */
typedef struct {
  int32_t id;
  uint64_t children, child_count, array_size, alias, names;
  uint32_t count;
  uint8_t width, scale;
} ZdType;

typedef struct {
  ZdType type;
  uint64_t bytes, size;
  bool negative;
  uint64_t items, item_count;
  bool is_null;

  union {
    uint64_t bits[2];
    double real;
  } data;
} ZdValue;

typedef struct {
  uint64_t type, data, validity, strings, children, child_count, capacity, list_size;
} ZdVector;

/* The texts of a vector follow this. */
typedef struct {
  uint64_t next, used, room;
} ZdStrings;

typedef struct {
  uint64_t columns, count, size;
} ZdChunk;

typedef struct {
  uint64_t name, parameters, count, varargs, result;
  bool special, volatile_function, failed;
  uint64_t body;
} ZdFunction;

typedef struct {
  uint64_t source, target;
  int64_t cost;
  uint64_t execute, extra, destroy;
} ZdCast;

/* The Arrow C data interface. */
typedef struct {
  uint64_t format, name, metadata;
  int64_t flags, child_count;
  uint64_t children, dictionary, release, data;
} ZdArrowSchema;

typedef struct {
  int64_t length, null_count, offset, buffer_count, child_count;
  uint64_t buffers, children, dictionary, release, data;
} ZdArrowArray;

#endif
