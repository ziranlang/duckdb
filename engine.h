#ifndef ZIRAN_DUCKDB_ENGINE_H
#define ZIRAN_DUCKDB_ENGINE_H

/* Databases, statements, appenders, profiles and tasks of the real engine. Included
 * by duckdb.h in a ZX image, after the values and the result reader. */
#include "../sql/call.h"
#include "engine_ops.h"

/* The provider reads and writes these records in place. */
#define ZD_LAYOUT(name, record, own)                                                   \
  typedef char zd_layout_##name[sizeof(record) == sizeof(own) ? 1 : -1];
ZD_LAYOUT(type, struct _duckdb_logical_type, ZdType)
ZD_LAYOUT(value, struct _duckdb_value, ZdValue)
ZD_LAYOUT(vector, struct _duckdb_vector, ZdVector)
ZD_LAYOUT(chunk, struct _duckdb_data_chunk, ZdChunk)
ZD_LAYOUT(function, struct _duckdb_scalar_function, ZdFunction)
ZD_LAYOUT(cast, struct _duckdb_cast_function, ZdCast)
#undef ZD_LAYOUT

/* AT has ZD_SLOTS slots. The first one returns the result. */
static inline int64_t zd_engine(int op, int64_t *at) {
  return zsql_native(zxv_native("duckdb.engine"), op, at);
}

static inline duckdb_state zd_state(int op, int64_t *at) {
  return zd_engine(op, at) ? DuckDBError : DuckDBSuccess;
}

/* What every handle starts with. TEXT is the last text that it returned. */
typedef struct {
  zx_value handle;
  char *text;
} zd_object;

typedef struct _duckdb_database {
  zd_object object;
} *duckdb_database;

typedef struct _duckdb_connection {
  zd_object object;
  struct _duckdb_profiling_info *profile;
} *duckdb_connection;

typedef struct _duckdb_config {
  zd_object object;
} *duckdb_config;

typedef struct _duckdb_instance_cache {
  zd_object object;
} *duckdb_instance_cache;

typedef struct _duckdb_prepared_statement {
  zd_object object;
} *duckdb_prepared_statement;

typedef struct _duckdb_extracted_statements {
  zd_object object;
} *duckdb_extracted_statements;

typedef struct _duckdb_pending_result {
  zd_object object;
} *duckdb_pending_result;

typedef struct _duckdb_appender {
  zd_object object;
} *duckdb_appender;

typedef struct _duckdb_table_description {
  zd_object object;
} *duckdb_table_description;

typedef void *duckdb_task_state;

typedef struct _duckdb_create_type_info {
  void *internal_ptr;
} *duckdb_create_type_info;

typedef enum duckdb_pending_state {
  DUCKDB_PENDING_RESULT_READY = 0,
  DUCKDB_PENDING_RESULT_NOT_READY = 1,
  DUCKDB_PENDING_ERROR = 2,
  DUCKDB_PENDING_NO_TASKS_AVAILABLE = 3
} duckdb_pending_state;

typedef struct {
  double percentage;
  uint64_t rows_processed;
  uint64_t total_rows_to_process;
} duckdb_query_progress_type;

/* Run an operation that fills a new handle of SIZE bytes for the pointer at OUT. */
static inline int64_t zd_create(int op, int64_t *at, size_t size, void *out) {
  zd_object *o = out ? calloc(1, size) : NULL;
  if (!o) {
    return DuckDBError;
  }
  at[0] = ZSQL_ADDRESS(o);
  zd_engine(op, at);
  if (at[1]) {
    *(zd_object **)out = o;
  } else {
    free(o);
  }
  return at[0];
}

/* End the handle in the pointer at SLOT and clear the pointer. */
static inline duckdb_state zd_close(void *slot, int kind) {
  zd_object *o = slot ? *(zd_object **)slot : NULL;
  if (!o) {
    return DuckDBError;
  }
  int64_t at[ZD_SLOTS] = {ZSQL_ADDRESS(o), kind};
  duckdb_state state = zd_state(ZD_OP_CLOSE, at);
  free(o->text);
  free(o);
  *(zd_object **)slot = NULL;
  return state;
}

/* Text that lasts until the next call for the same handle. */
static inline const char *zd_error(void *handle, int kind) {
  zd_object *o = handle;
  if (!o) {
    return NULL;
  }
  int64_t at[ZD_SLOTS] = {ZSQL_ADDRESS(o), kind};
  zd_engine(ZD_OP_TEXT, at);
  free(o->text);
  o->text = ZSQL_POINTER(char *, at[0]);
  return o->text;
}

/* Text that the caller frees. */
static inline char *zd_name(void *handle, int kind, int64_t index) {
  int64_t at[ZD_SLOTS] = {ZSQL_ADDRESS(handle), kind, index};
  zd_engine(ZD_OP_TEXT, at);
  return ZSQL_POINTER(char *, at[0]);
}

/* ---- databases and connections ---- */

static inline duckdb_state zd_open(int how, const char *path, duckdb_config config,
                                   duckdb_instance_cache cache, duckdb_database *out,
                                   char **error) {
  int64_t at[ZD_SLOTS] = {0, how, ZSQL_ADDRESS(path), ZSQL_ADDRESS(config),
                          ZSQL_ADDRESS(cache)};
  int64_t state = zd_create(ZD_OP_OPEN, at, sizeof(struct _duckdb_database), out);
  char *text = out ? ZSQL_POINTER(char *, at[2]) : NULL;
  if (error && text) {
    *error = text;
  } else {
    free(text);
  }
  return state ? DuckDBError : DuckDBSuccess;
}

static inline duckdb_state duckdb_open(const char *path, duckdb_database *out) {
  return zd_open(ZD_OPEN_PLAIN, path, NULL, NULL, out, NULL);
}

static inline duckdb_state duckdb_open_ext(const char *path, duckdb_database *out,
                                           duckdb_config config, char **error) {
  return zd_open(ZD_OPEN_CONFIG, path, config, NULL, out, error);
}

static inline duckdb_state duckdb_get_or_create_from_cache(duckdb_instance_cache cache,
                                                           const char *path,
                                                           duckdb_database *out,
                                                           duckdb_config config,
                                                           char **error) {
  return zd_open(ZD_OPEN_CACHED, path, config, cache, out, error);
}

static inline void duckdb_close(duckdb_database *db) {
  zd_close(db, ZD_DATABASE);
}

static inline duckdb_instance_cache duckdb_create_instance_cache(void) {
  duckdb_instance_cache cache = NULL;
  int64_t at[ZD_SLOTS] = {0, ZD_CACHE};
  zd_create(ZD_OP_NEW, at, sizeof(struct _duckdb_instance_cache), &cache);
  return cache;
}

static inline void duckdb_destroy_instance_cache(duckdb_instance_cache *cache) {
  zd_close(cache, ZD_CACHE);
}

static inline duckdb_state duckdb_connect(duckdb_database db, duckdb_connection *out) {
  int64_t at[ZD_SLOTS] = {0, ZSQL_ADDRESS(db)};
  return zd_create(ZD_OP_CONNECT, at, sizeof(struct _duckdb_connection), out)
             ? DuckDBError
             : DuckDBSuccess;
}

static inline void duckdb_interrupt(duckdb_connection con) {
  int64_t at[ZD_SLOTS] = {ZSQL_ADDRESS(con), ZD_CONNECTION_INTERRUPT};
  zd_engine(ZD_OP_CONNECTION, at);
}

static inline duckdb_query_progress_type duckdb_query_progress(duckdb_connection con) {
  int64_t at[ZD_SLOTS] = {ZSQL_ADDRESS(con), ZD_CONNECTION_PROGRESS};
  duckdb_query_progress_type p;
  zd_engine(ZD_OP_CONNECTION, at);
  memcpy(&p.percentage, &at[0], sizeof p.percentage);
  p.rows_processed = (uint64_t)at[1];
  p.total_rows_to_process = (uint64_t)at[2];
  return p;
}

static inline bool duckdb_execution_is_finished(duckdb_connection con) {
  int64_t at[ZD_SLOTS] = {ZSQL_ADDRESS(con), ZD_CONNECTION_FINISHED};
  return zd_engine(ZD_OP_CONNECTION, at) != 0;
}

/* ---- configuration ---- */

/* The library's own text, which lasts as long as the program. */
static inline const char *duckdb_library_version(void) {
  static char *version;
  if (!version) {
    int64_t at[ZD_SLOTS] = {0, ZD_CONFIG_VERSION};
    zd_engine(ZD_OP_CONFIG, at);
    version = ZSQL_POINTER(char *, at[0]);
  }
  return version;
}

static inline duckdb_state duckdb_create_config(duckdb_config *out) {
  int64_t at[ZD_SLOTS] = {0, ZD_CONFIGURATION};
  return zd_create(ZD_OP_NEW, at, sizeof(struct _duckdb_config), out) ? DuckDBError
                                                                      : DuckDBSuccess;
}

static inline size_t duckdb_config_count(void) {
  int64_t at[ZD_SLOTS] = {0, ZD_CONFIG_COUNT};
  return (size_t)zd_engine(ZD_OP_CONFIG, at);
}

static inline duckdb_state duckdb_get_config_flag(size_t index, const char **name,
                                                  const char **description) {
  static char **known;
  static size_t count;
  if (!known) {
    count = duckdb_config_count();
    known = calloc(count, 2 * sizeof(char *));
  }
  if (known && index < count && !known[2 * index]) {
    int64_t at[ZD_SLOTS] = {0, ZD_CONFIG_FLAG, (int64_t)index};
    if (zd_engine(ZD_OP_CONFIG, at)) {
      return DuckDBError;
    }
    known[2 * index] = ZSQL_POINTER(char *, at[1]);
    known[2 * index + 1] = ZSQL_POINTER(char *, at[2]);
  }
  if (!known || index >= count) {
    return DuckDBError;
  }
  if (name) {
    *name = known[2 * index];
  }
  if (description) {
    *description = known[2 * index + 1];
  }
  return DuckDBSuccess;
}

static inline duckdb_state duckdb_set_config(duckdb_config config, const char *name,
                                             const char *option) {
  int64_t at[ZD_SLOTS] = {ZSQL_ADDRESS(config), ZD_CONFIG_SET, ZSQL_ADDRESS(name),
                          ZSQL_ADDRESS(option)};
  return zd_state(ZD_OP_CONFIG, at);
}

static inline void duckdb_destroy_config(duckdb_config *config) {
  zd_close(config, ZD_CONFIGURATION);
}

/* ---- results ---- */

typedef struct {
  void *data;
  bool *mask;
  bool read;
} zd_cell_array;

/* A result of the engine behind the reader in results.h. */
typedef struct {
  zd_object object;
  idx_t columns;
  zd_source_column *schema;
  zd_cell_array *cells;
} zd_engine_result;

static void zd_result_destroy(void *handle) {
  zd_engine_result *r = handle;
  for (idx_t i = 0; i < r->columns; i++) {
    free((void *)r->schema[i].name);
    duckdb_destroy_logical_type(&r->schema[i].logical);
    free(r->cells[i].data);
    free(r->cells[i].mask);
  }
  free(r->cells);
  zd_close(&r, ZD_RESULT);
}

static void *zd_result_fetch(void *handle, uint64_t index, int how) {
  int64_t at[ZD_SLOTS] = {ZSQL_ADDRESS(handle), how, (int64_t)index};
  return ZSQL_POINTER(void *, zd_engine(ZD_OP_FETCH, at));
}

static void *zd_result_cells(void *handle, uint64_t col, bool **mask) {
  zd_engine_result *r = handle;
  zd_cell_array *c = &r->cells[col];
  if (!c->read) {
    int64_t at[ZD_SLOTS] = {ZSQL_ADDRESS(r), (int64_t)col};
    zd_engine(ZD_OP_CELLS, at);
    c->data = ZSQL_POINTER(void *, at[0]);
    c->mask = ZSQL_POINTER(bool *, at[1]);
    c->read = true;
  }
  *mask = c->mask;
  return c->data;
}

static void zd_result_convert(void *handle, uint64_t col, uint64_t row, int type,
                              void *out) {
  int64_t at[ZD_SLOTS] = {ZSQL_ADDRESS(handle), (int64_t)col, (int64_t)row, type,
                          ZSQL_ADDRESS(out)};
  zd_engine(ZD_OP_CONVERT, at);
}

static char *zd_result_text(void *handle, uint64_t col, uint64_t row,
                            uint64_t *length) {
  int64_t at[ZD_SLOTS] = {ZSQL_ADDRESS(handle), (int64_t)col, (int64_t)row};
  zd_engine(ZD_OP_CONVERT, at);
  *length = at[0] ? (uint64_t)at[1] : 0;
  return ZSQL_POINTER(char *, at[0]);
}

static void zd_result_free(void *text) {
  free(text);
}

/* Run a query and give its result to the reader. */
static inline duckdb_state zd_query(int what, void *source, const char *sql,
                                    duckdb_result *out) {
  zd_engine_result *r = out ? calloc(1, sizeof(zd_engine_result)) : NULL;
  if (out && !r) {
    return DuckDBError;
  }
  int64_t at[ZD_SLOTS] = {ZSQL_ADDRESS(r), what, ZSQL_ADDRESS(source),
                          ZSQL_ADDRESS(sql)};
  duckdb_state state = zd_state(ZD_OP_QUERY, at);
  if (!at[1]) {
    free(r);
    return state;
  }
  zd_query_source s = {0};
  s.handle = r;
  s.destroy = zd_result_destroy;
  s.error = r->object.text = ZSQL_POINTER(char *, at[8]);
  s.error_type = (int)at[7];
  s.rows = (uint64_t)at[3];
  s.changed = (uint64_t)at[4];
  s.statement = (int)at[5];
  s.return_type = (int)at[6];
  s.streaming = at[9] != 0;
  s.chunks = (uint64_t)at[10];
  s.fetch = zd_result_fetch;
  s.legacy = zd_result_cells;
  s.convert = zd_result_convert;
  s.text = zd_result_text;
  s.free_text = zd_result_free;
  idx_t columns = (idx_t)at[2];
  s.schema = calloc(columns + 1, sizeof(zd_source_column));
  r->cells = calloc(columns + 1, sizeof(zd_cell_array));
  for (idx_t i = 0; s.schema && r->cells && i < columns; i++) {
    int64_t of[ZD_SLOTS] = {ZSQL_ADDRESS(r), (int64_t)i};
    zd_engine(ZD_OP_COLUMN, of);
    s.schema[i].name = ZSQL_POINTER(const char *, of[0]);
    s.schema[i].logical = ZSQL_POINTER(duckdb_logical_type, of[1]);
    s.schema[i].type = (int)of[2];
    s.schema[i].width = (uint8_t)of[3];
    s.schema[i].scale = (uint8_t)of[4];
    s.columns = r->columns = i + 1;
  }
  r->schema = s.schema;
  if (s.columns != columns || ziran_duckdb_adopt_result(&s, out) != DuckDBSuccess) {
    zd_release_source(&s);
    return DuckDBError;
  }
  return state;
}

static inline duckdb_state duckdb_query(duckdb_connection con, const char *sql,
                                        duckdb_result *out) {
  return zd_query(ZD_QUERY_SQL, con, sql, out);
}

static inline duckdb_data_chunk duckdb_stream_fetch_chunk(duckdb_result out) {
  return duckdb_result_is_streaming(out) ? zd_fetch(out, 0, ZD_FETCH_STREAM) : NULL;
}

/* ---- prepared statements ---- */

static inline duckdb_state duckdb_prepare(duckdb_connection con, const char *sql,
                                          duckdb_prepared_statement *out) {
  int64_t at[ZD_SLOTS] = {0, ZD_PREPARE_SQL, ZSQL_ADDRESS(con), ZSQL_ADDRESS(sql)};
  return zd_create(ZD_OP_PREPARE, at, sizeof(struct _duckdb_prepared_statement), out)
             ? DuckDBError
             : DuckDBSuccess;
}

static inline void duckdb_destroy_prepare(duckdb_prepared_statement *s) {
  zd_close(s, ZD_PREPARED);
}

static inline const char *duckdb_prepare_error(duckdb_prepared_statement s) {
  return zd_error(s, ZD_PREPARED);
}

static inline int64_t zd_statement(duckdb_prepared_statement s, int what,
                                   int64_t index) {
  int64_t at[ZD_SLOTS] = {ZSQL_ADDRESS(s), what, index};
  return zd_engine(ZD_OP_STATEMENT, at);
}

static inline idx_t duckdb_nparams(duckdb_prepared_statement s) {
  return (idx_t)zd_statement(s, ZD_STATEMENT_PARAMETERS, 0);
}

/* The caller frees the name. */
static inline const char *duckdb_parameter_name(duckdb_prepared_statement s,
                                                idx_t index) {
  return index ? zd_name(s, ZD_PREPARED, (int64_t)index) : NULL;
}

static inline duckdb_type duckdb_param_type(duckdb_prepared_statement s, idx_t index) {
  return (duckdb_type)zd_statement(s, ZD_STATEMENT_PARAMETER_TYPE, (int64_t)index);
}

static inline duckdb_logical_type duckdb_param_logical_type(duckdb_prepared_statement s,
                                                            idx_t index) {
  return ZSQL_POINTER(
      duckdb_logical_type,
      zd_statement(s, ZD_STATEMENT_PARAMETER_LOGICAL_TYPE, (int64_t)index));
}

static inline duckdb_state duckdb_clear_bindings(duckdb_prepared_statement s) {
  return zd_statement(s, ZD_STATEMENT_CLEAR, 0) ? DuckDBError : DuckDBSuccess;
}

static inline duckdb_statement_type
duckdb_prepared_statement_type(duckdb_prepared_statement s) {
  return (duckdb_statement_type)zd_statement(s, ZD_STATEMENT_TYPE, 0);
}

static inline duckdb_state duckdb_bind_parameter_index(duckdb_prepared_statement s,
                                                       idx_t *index, const char *name) {
  int64_t at[ZD_SLOTS] = {ZSQL_ADDRESS(s), ZD_STATEMENT_PARAMETER_INDEX,
                          ZSQL_ADDRESS(name)};
  duckdb_state state = zd_state(ZD_OP_STATEMENT, at);
  if (state == DuckDBSuccess && index) {
    *index = (idx_t)at[1];
  }
  return state;
}

static inline duckdb_state zd_bind(duckdb_prepared_statement s, int type, idx_t index,
                                   const void *data, idx_t length) {
  int64_t at[ZD_SLOTS] = {ZSQL_ADDRESS(s), type, (int64_t)index, ZSQL_ADDRESS(data),
                          (int64_t)length};
  return zd_state(ZD_OP_BIND, at);
}

#define ZD_BIND(name, T)                                                               \
  static inline duckdb_state duckdb_bind_##name(duckdb_prepared_statement s,           \
                                                idx_t index, T value) {                \
    return zd_bind(s, ZD_BIND_##name, index, &value, 0);                               \
  }
ZD_BIND_TYPES(ZD_BIND)
#undef ZD_BIND

static inline duckdb_state duckdb_bind_null(duckdb_prepared_statement s, idx_t index) {
  return zd_bind(s, ZD_BIND_NULL, index, NULL, 0);
}

static inline duckdb_state duckdb_bind_varchar(duckdb_prepared_statement s, idx_t index,
                                               const char *text) {
  return zd_bind(s, ZD_BIND_TEXT, index, text, 0);
}

static inline duckdb_state duckdb_bind_varchar_length(duckdb_prepared_statement s,
                                                      idx_t index, const char *text,
                                                      idx_t length) {
  return zd_bind(s, ZD_BIND_TEXT_LENGTH, index, text, length);
}

static inline duckdb_state duckdb_bind_blob(duckdb_prepared_statement s, idx_t index,
                                            const void *data, idx_t length) {
  return zd_bind(s, ZD_BIND_BLOB, index, data, length);
}

static inline duckdb_state duckdb_bind_value(duckdb_prepared_statement s, idx_t index,
                                             duckdb_value value) {
  return zd_bind(s, ZD_BIND_VALUE, index, value, 0);
}

static inline duckdb_state duckdb_execute_prepared(duckdb_prepared_statement s,
                                                   duckdb_result *out) {
  return zd_query(ZD_QUERY_PREPARED, s, NULL, out);
}

static inline duckdb_state
duckdb_execute_prepared_streaming(duckdb_prepared_statement s, duckdb_result *out) {
  return zd_query(ZD_QUERY_STREAMING, s, NULL, out);
}

static inline idx_t duckdb_extract_statements(duckdb_connection con, const char *sql,
                                              duckdb_extracted_statements *out) {
  int64_t at[ZD_SLOTS] = {0, ZD_PREPARE_EXTRACT, ZSQL_ADDRESS(con), ZSQL_ADDRESS(sql)};
  int64_t count =
      zd_create(ZD_OP_PREPARE, at, sizeof(struct _duckdb_extracted_statements), out);
  return out ? (idx_t)count : 0;
}

static inline duckdb_state
duckdb_prepare_extracted_statement(duckdb_connection con, duckdb_extracted_statements e,
                                   idx_t index, duckdb_prepared_statement *out) {
  int64_t at[ZD_SLOTS] = {0, ZD_PREPARE_EXTRACTED, ZSQL_ADDRESS(con), ZSQL_ADDRESS(e),
                          (int64_t)index};
  return zd_create(ZD_OP_PREPARE, at, sizeof(struct _duckdb_prepared_statement), out)
             ? DuckDBError
             : DuckDBSuccess;
}

static inline const char *
duckdb_extract_statements_error(duckdb_extracted_statements e) {
  return zd_error(e, ZD_EXTRACTED);
}

static inline void duckdb_destroy_extracted(duckdb_extracted_statements *e) {
  zd_close(e, ZD_EXTRACTED);
}

/* ---- pending results ---- */

static inline duckdb_state zd_pending(duckdb_prepared_statement s, bool streaming,
                                      duckdb_pending_result *out) {
  int64_t at[ZD_SLOTS] = {0, ZD_PENDING_START, ZSQL_ADDRESS(s), streaming};
  return zd_create(ZD_OP_PENDING, at, sizeof(struct _duckdb_pending_result), out)
             ? DuckDBError
             : DuckDBSuccess;
}

static inline duckdb_state duckdb_pending_prepared(duckdb_prepared_statement s,
                                                   duckdb_pending_result *out) {
  return zd_pending(s, false, out);
}

static inline duckdb_state
duckdb_pending_prepared_streaming(duckdb_prepared_statement s,
                                  duckdb_pending_result *out) {
  return zd_pending(s, true, out);
}

static inline void duckdb_destroy_pending(duckdb_pending_result *p) {
  zd_close(p, ZD_PENDING);
}

static inline const char *duckdb_pending_error(duckdb_pending_result p) {
  return zd_error(p, ZD_PENDING);
}

static inline duckdb_pending_state
duckdb_pending_execute_task(duckdb_pending_result p) {
  int64_t at[ZD_SLOTS] = {ZSQL_ADDRESS(p), ZD_PENDING_EXECUTE};
  return (duckdb_pending_state)zd_engine(ZD_OP_PENDING, at);
}

static inline duckdb_pending_state
duckdb_pending_execute_check_state(duckdb_pending_result p) {
  int64_t at[ZD_SLOTS] = {ZSQL_ADDRESS(p), ZD_PENDING_CHECK};
  return (duckdb_pending_state)zd_engine(ZD_OP_PENDING, at);
}

static inline bool duckdb_pending_execution_is_finished(duckdb_pending_state state) {
  int64_t at[ZD_SLOTS] = {state, ZD_PENDING_FINISHED};
  return zd_engine(ZD_OP_PENDING, at) != 0;
}

static inline duckdb_state duckdb_execute_pending(duckdb_pending_result p,
                                                  duckdb_result *out) {
  if (!p || !out) {
    return DuckDBError;
  }
  memset(out, 0, sizeof(*out));
  return zd_query(ZD_QUERY_PENDING, p, NULL, out);
}

/* ---- appenders ---- */

static inline duckdb_state duckdb_appender_create(duckdb_connection con,
                                                  const char *schema, const char *table,
                                                  duckdb_appender *out) {
  int64_t at[ZD_SLOTS] = {0, ZD_APPENDER_CREATE,   ZSQL_ADDRESS(con),
                          0, ZSQL_ADDRESS(schema), ZSQL_ADDRESS(table)};
  return zd_create(ZD_OP_APPENDER, at, sizeof(struct _duckdb_appender), out)
             ? DuckDBError
             : DuckDBSuccess;
}

static inline duckdb_state duckdb_appender_create_ext(duckdb_connection con,
                                                      const char *catalog,
                                                      const char *schema,
                                                      const char *table,
                                                      duckdb_appender *out) {
  int64_t at[ZD_SLOTS] = {0,
                          ZD_APPENDER_CREATE,
                          ZSQL_ADDRESS(con),
                          ZSQL_ADDRESS(catalog),
                          ZSQL_ADDRESS(schema),
                          ZSQL_ADDRESS(table),
                          1};
  return zd_create(ZD_OP_APPENDER, at, sizeof(struct _duckdb_appender), out)
             ? DuckDBError
             : DuckDBSuccess;
}

static inline int64_t zd_appender(duckdb_appender a, int what, int64_t argument) {
  int64_t at[ZD_SLOTS] = {ZSQL_ADDRESS(a), what, argument};
  return zd_engine(ZD_OP_APPENDER, at);
}

static inline duckdb_state zd_append_state(duckdb_appender a, int what,
                                           int64_t argument) {
  return zd_appender(a, what, argument) ? DuckDBError : DuckDBSuccess;
}

static inline idx_t duckdb_appender_column_count(duckdb_appender a) {
  return (idx_t)zd_appender(a, ZD_APPENDER_COLUMNS, 0);
}

static inline duckdb_logical_type duckdb_appender_column_type(duckdb_appender a,
                                                              idx_t col) {
  return ZSQL_POINTER(duckdb_logical_type,
                      zd_appender(a, ZD_APPENDER_COLUMN_TYPE, (int64_t)col));
}

static inline const char *duckdb_appender_error(duckdb_appender a) {
  return zd_error(a, ZD_APPENDER);
}

static inline duckdb_state duckdb_appender_flush(duckdb_appender a) {
  return zd_append_state(a, ZD_APPENDER_FLUSH, 0);
}

static inline duckdb_state duckdb_appender_close(duckdb_appender a) {
  return zd_append_state(a, ZD_APPENDER_CLOSE, 0);
}

static inline duckdb_state duckdb_appender_destroy(duckdb_appender *a) {
  return zd_close(a, ZD_APPENDER);
}

static inline duckdb_state duckdb_appender_add_column(duckdb_appender a,
                                                      const char *name) {
  return zd_append_state(a, ZD_APPENDER_ADD_COLUMN, ZSQL_ADDRESS(name));
}

static inline duckdb_state duckdb_appender_clear_columns(duckdb_appender a) {
  return zd_append_state(a, ZD_APPENDER_CLEAR_COLUMNS, 0);
}

static inline duckdb_state duckdb_appender_begin_row(duckdb_appender a) {
  return zd_append_state(a, ZD_APPENDER_BEGIN_ROW, 0);
}

static inline duckdb_state duckdb_appender_end_row(duckdb_appender a) {
  return zd_append_state(a, ZD_APPENDER_END_ROW, 0);
}

static inline duckdb_state duckdb_append_default(duckdb_appender a) {
  return zd_append_state(a, ZD_APPENDER_DEFAULT, 0);
}

static inline duckdb_state duckdb_append_default_to_chunk(duckdb_appender a,
                                                          duckdb_data_chunk chunk,
                                                          idx_t col, idx_t row) {
  int64_t at[ZD_SLOTS] = {ZSQL_ADDRESS(a), ZD_APPENDER_DEFAULT_TO_CHUNK,
                          ZSQL_ADDRESS(chunk), (int64_t)col, (int64_t)row};
  return zd_state(ZD_OP_APPENDER, at);
}

static inline duckdb_state duckdb_append_data_chunk(duckdb_appender a,
                                                    duckdb_data_chunk chunk) {
  return zd_append_state(a, ZD_APPENDER_CHUNK, ZSQL_ADDRESS(chunk));
}

static inline duckdb_state zd_append_cell(duckdb_appender a, int type, const void *data,
                                          idx_t length) {
  int64_t at[ZD_SLOTS] = {ZSQL_ADDRESS(a), type, ZSQL_ADDRESS(data), (int64_t)length};
  return zd_state(ZD_OP_APPEND, at);
}

#define ZD_APPEND(name, T)                                                             \
  static inline duckdb_state duckdb_append_##name(duckdb_appender a, T value) {        \
    return zd_append_cell(a, ZD_APPEND_##name, &value, 0);                             \
  }
ZD_APPEND_TYPES(ZD_APPEND)
#undef ZD_APPEND

static inline duckdb_state duckdb_append_null(duckdb_appender a) {
  return zd_append_cell(a, ZD_APPEND_NULL, NULL, 0);
}

static inline duckdb_state duckdb_append_varchar(duckdb_appender a, const char *text) {
  return zd_append_cell(a, ZD_APPEND_TEXT, text, 0);
}

static inline duckdb_state
duckdb_append_varchar_length(duckdb_appender a, const char *text, idx_t length) {
  return zd_append_cell(a, ZD_APPEND_TEXT_LENGTH, text, length);
}

static inline duckdb_state duckdb_append_blob(duckdb_appender a, const void *data,
                                              idx_t length) {
  return zd_append_cell(a, ZD_APPEND_BLOB, data, length);
}

static inline duckdb_state duckdb_append_value(duckdb_appender a, duckdb_value value) {
  return zd_append_cell(a, ZD_APPEND_VALUE, value, 0);
}

/* ---- table descriptions ---- */

static inline duckdb_state
duckdb_table_description_create(duckdb_connection con, const char *schema,
                                const char *table, duckdb_table_description *out) {
  int64_t at[ZD_SLOTS] = {0, ZD_DESCRIBE_CREATE,   ZSQL_ADDRESS(con),
                          0, ZSQL_ADDRESS(schema), ZSQL_ADDRESS(table)};
  return zd_create(ZD_OP_DESCRIBE, at, sizeof(struct _duckdb_table_description), out)
             ? DuckDBError
             : DuckDBSuccess;
}

static inline duckdb_state
duckdb_table_description_create_ext(duckdb_connection con, const char *catalog,
                                    const char *schema, const char *table,
                                    duckdb_table_description *out) {
  int64_t at[ZD_SLOTS] = {0,
                          ZD_DESCRIBE_CREATE,
                          ZSQL_ADDRESS(con),
                          ZSQL_ADDRESS(catalog),
                          ZSQL_ADDRESS(schema),
                          ZSQL_ADDRESS(table),
                          1};
  return zd_create(ZD_OP_DESCRIBE, at, sizeof(struct _duckdb_table_description), out)
             ? DuckDBError
             : DuckDBSuccess;
}

static inline void duckdb_table_description_destroy(duckdb_table_description *d) {
  zd_close(d, ZD_DESCRIPTION);
}

static inline const char *duckdb_table_description_error(duckdb_table_description d) {
  return zd_error(d, ZD_DESCRIPTION);
}

static inline duckdb_state duckdb_column_has_default(duckdb_table_description d,
                                                     idx_t index, bool *out) {
  int64_t at[ZD_SLOTS] = {ZSQL_ADDRESS(d), ZD_DESCRIBE_DEFAULT, (int64_t)index};
  duckdb_state state = out ? zd_state(ZD_OP_DESCRIBE, at) : DuckDBError;
  if (state == DuckDBSuccess) {
    *out = at[1] != 0;
  }
  return state;
}

/* The caller frees the name. */
static inline char *duckdb_table_description_get_column_name(duckdb_table_description d,
                                                             idx_t index) {
  return zd_name(d, ZD_DESCRIPTION, (int64_t)index + 1);
}

static inline duckdb_state duckdb_register_logical_type(duckdb_connection con,
                                                        duckdb_logical_type type,
                                                        duckdb_create_type_info info) {
  (void)info;
  int64_t at[ZD_SLOTS] = {ZSQL_ADDRESS(con), ZSQL_ADDRESS(type)};
  return zd_state(ZD_OP_REGISTER_TYPE, at);
}

/* ---- profiles ---- */

/* A node is its path from the root. The connection owns the nodes that a program has
 * asked for, so that they stay valid until it ends. */
typedef struct _duckdb_profiling_info {
  duckdb_connection con;
  struct _duckdb_profiling_info *next;
  idx_t depth;
  idx_t *path;
} *duckdb_profiling_info;

static inline int64_t zd_profile(duckdb_connection con, int what, const idx_t *path,
                                 idx_t depth, const char *key) {
  int64_t at[ZD_SLOTS] = {ZSQL_ADDRESS(con), what, ZSQL_ADDRESS(path), (int64_t)depth,
                          ZSQL_ADDRESS(key)};
  return zd_engine(ZD_OP_PROFILE, at);
}

static inline duckdb_profiling_info
zd_profile_node(duckdb_connection con, duckdb_profiling_info parent, idx_t index) {
  idx_t depth = parent ? parent->depth + 1 : 0;
  idx_t *path = calloc(depth + 1, sizeof(idx_t));
  if (!path) {
    return NULL;
  }
  if (parent) {
    memcpy(path, parent->path, parent->depth * sizeof(idx_t));
    path[parent->depth] = index;
  }
  duckdb_profiling_info node = NULL;
  if (zd_profile(con, ZD_PROFILE_EXISTS, path, depth, NULL)) {
    for (node = con->profile; node; node = node->next) {
      if (node->depth == depth && !memcmp(node->path, path, depth * sizeof(idx_t))) {
        break;
      }
    }
    if (!node) {
      node = calloc(1, sizeof(struct _duckdb_profiling_info));
      if (node) {
        node->con = con;
        node->depth = depth;
        node->path = path;
        node->next = con->profile;
        con->profile = node;
        return node;
      }
    }
  }
  free(path);
  return node;
}

static inline duckdb_profiling_info duckdb_get_profiling_info(duckdb_connection con) {
  return con ? zd_profile_node(con, NULL, 0) : NULL;
}

static inline duckdb_profiling_info
duckdb_profiling_info_get_child(duckdb_profiling_info node, idx_t index) {
  return node ? zd_profile_node(node->con, node, index) : NULL;
}

static inline idx_t duckdb_profiling_info_get_child_count(duckdb_profiling_info node) {
  return node ? (idx_t)zd_profile(node->con, ZD_PROFILE_CHILDREN, node->path,
                                  node->depth, NULL)
              : 0;
}

static inline duckdb_value duckdb_profiling_info_get_value(duckdb_profiling_info node,
                                                           const char *key) {
  return node ? ZSQL_POINTER(duckdb_value, zd_profile(node->con, ZD_PROFILE_VALUE,
                                                      node->path, node->depth, key))
              : NULL;
}

static inline duckdb_value
duckdb_profiling_info_get_metrics(duckdb_profiling_info node) {
  return node ? ZSQL_POINTER(duckdb_value, zd_profile(node->con, ZD_PROFILE_METRICS,
                                                      node->path, node->depth, NULL))
              : NULL;
}

static inline void duckdb_disconnect(duckdb_connection *con) {
  while (con && *con && (*con)->profile) {
    duckdb_profiling_info node = (*con)->profile;
    (*con)->profile = node->next;
    free(node->path);
    free(node);
  }
  zd_close(con, ZD_CONNECTION);
}

/* ---- tasks ---- */

static inline int64_t zd_tasks(void *handle, int what, idx_t count) {
  int64_t at[ZD_SLOTS] = {ZSQL_ADDRESS(handle), what, (int64_t)count};
  return zd_engine(ZD_OP_TASKS, at);
}

static inline void duckdb_execute_tasks(duckdb_database db, idx_t count) {
  zd_tasks(db, ZD_TASKS_DATABASE, count);
}

static inline duckdb_task_state duckdb_create_task_state(duckdb_database db) {
  zd_object *state = NULL;
  int64_t at[ZD_SLOTS] = {0, ZD_TASK_STATE, ZSQL_ADDRESS(db)};
  zd_create(ZD_OP_NEW, at, sizeof(zd_object), &state);
  return state;
}

static inline void duckdb_execute_tasks_state(duckdb_task_state state) {
  zd_tasks(state, ZD_TASKS_FOREVER, 0);
}

static inline idx_t duckdb_execute_n_tasks_state(duckdb_task_state state, idx_t count) {
  return (idx_t)zd_tasks(state, ZD_TASKS_SOME, count);
}

static inline void duckdb_finish_execution(duckdb_task_state state) {
  zd_tasks(state, ZD_TASKS_FINISH, 0);
}

static inline bool duckdb_task_state_is_finished(duckdb_task_state state) {
  return zd_tasks(state, ZD_TASKS_FINISHED, 0) != 0;
}

static inline void duckdb_destroy_task_state(duckdb_task_state state) {
  zd_close(&state, ZD_TASK_STATE);
}

#endif
