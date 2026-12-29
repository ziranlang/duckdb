/* The provider of duckdb.engine: the DuckDB 1.2.2 C API for duckdb.h in an image. */
#include <duckdb.h>

#include "engine_ops.h"
#include "query_source.h"
#include <ctype.h>
#include <stdio.h>

#define BRIDGE_LIBRARY "DuckDB"
#include "bridge.h"
#include "records_provider.h"
#include "callback_provider.h"
#include "arrow_provider.h"

/* ---- handles ---- */

static Instance *instance_new(void) {
  Instance *i = calloc(1, sizeof *i);
  if (!i) {
    engine_throw("DuckDB is out of memory");
  }
  i->references = 1;
  return i;
}

static void *instance_keep(Instance *i) {
  if (i) {
    i->references++;
  }
  return i;
}

static void instance_release(Instance *i) {
  if (i && --i->references == 0) {
    while (i->streams) {
      ArrowProxy *p = i->streams;
      i->streams = p->next;
      proxy_free(p);
    }
    duckdb_disconnect(&i->service);
    free(i);
  }
}

static int64_t object_end(EngineObject *o) {
  EngineObject old = *o;
  void *p = old.pointer;
  o->kind = 0;
  o->pointer = o->extra = NULL;
  if (!p) {
    return DuckDBSuccess;
  }
  switch (old.kind) {
  case ZD_DATABASE:
    duckdb_close((duckdb_database *)&p);
    instance_release(old.extra);
    break;
  case ZD_CONNECTION:
    duckdb_disconnect((duckdb_connection *)&p);
    instance_release(old.extra);
    break;
  case ZD_CONFIGURATION:
    duckdb_destroy_config((duckdb_config *)&p);
    break;
  case ZD_CACHE:
    duckdb_destroy_instance_cache((duckdb_instance_cache *)&p);
    break;
  case ZD_RESULT:
    duckdb_destroy_result(p);
    free(p);
    instance_release(old.extra);
    break;
  case ZD_PREPARED:
    duckdb_destroy_prepare((duckdb_prepared_statement *)&p);
    instance_release(old.extra);
    break;
  case ZD_EXTRACTED:
    duckdb_destroy_extracted((duckdb_extracted_statements *)&p);
    break;
  case ZD_PENDING:
    duckdb_destroy_pending((duckdb_pending_result *)&p);
    instance_release(old.extra);
    break;
  case ZD_APPENDER:
    return duckdb_appender_destroy((duckdb_appender *)&p);
  case ZD_DESCRIPTION:
    duckdb_table_description_destroy((duckdb_table_description *)&p);
    break;
  case ZD_TASK_STATE:
    duckdb_destroy_task_state(p);
    break;
  case ZD_TABLE_FUNCTION:
    duckdb_destroy_table_function((duckdb_table_function *)&p);
    break;
  case ZD_ARROW:
    duckdb_destroy_arrow((duckdb_arrow *)&p);
    schema_free(old.extra);
    break;
  }
  return DuckDBSuccess;
}

/* at: handle, kind. */
static void op_close(int64_t *at) {
  EngineObject *o = object_at(at[0], (int)at[1]);
  at[0] = o ? object_end(o) : DuckDBError;
}

/* at: handle, kind, then a database for task states or the registration of a table
 * function. */
static void op_new(int64_t *at) {
  void *p = NULL;
  int kind = (int)at[1];
  int64_t state = DuckDBSuccess;
  if (kind == ZD_CONFIGURATION) {
    state = duckdb_create_config((duckdb_config *)&p);
  } else if (kind == ZD_CACHE) {
    p = duckdb_create_instance_cache();
  } else if (kind == ZD_TASK_STATE) {
    p = duckdb_create_task_state(object_pointer(at[2], ZD_DATABASE));
  } else if (kind == ZD_TABLE_FUNCTION) {
    EngineCall *call = call_new(at[2]);
    p = duckdb_create_table_function();
    duckdb_table_function_set_extra_info(p, call, call_free);
  }
  object_put(at, at[0], kind, p);
  at[0] = state;
}

/* at: handle, how, path, configuration, cache. Returns the state and an error. */
static void op_open(int64_t *at) {
  const char *path = engine_text(at[2]);
  duckdb_config config = object_pointer(at[3], ZD_CONFIGURATION);
  duckdb_database db = NULL;
  char *error = NULL;
  int64_t state, handle = at[0];
  if (at[1] == ZD_OPEN_CACHED) {
    state = duckdb_get_or_create_from_cache(object_pointer(at[4], ZD_CACHE), path, &db,
                                            config, &error);
  } else if (at[1] == ZD_OPEN_CONFIG) {
    state = duckdb_open_ext(path, &db, config, &error);
  } else {
    state = duckdb_open(path, &db);
  }
  EngineObject *o = object_put(at, handle, ZD_DATABASE, db);
  if (o) {
    o->extra = instance_new();
  }
  at[0] = state;
  at[2] = record_text(error);
}

/* at: handle, database. */
static void op_connect(int64_t *at) {
  EngineObject *db = object_at(at[1], ZD_DATABASE);
  duckdb_connection con = NULL;
  int64_t handle = at[0], state = duckdb_connect(db ? db->pointer : NULL, &con);
  EngineObject *o = object_put(at, handle, ZD_CONNECTION, con);
  if (o) {
    Instance *i = o->extra = instance_keep(db->extra);
    if (!i->service) {
      duckdb_connect(db->pointer, &i->service);
    }
  }
  at[0] = state;
}

static void op_connection(int64_t *at) {
  duckdb_connection con = object_pointer(at[0], ZD_CONNECTION);
  if (at[1] == ZD_CONNECTION_INTERRUPT) {
    duckdb_interrupt(con);
  } else if (at[1] == ZD_CONNECTION_FINISHED) {
    at[0] = duckdb_execution_is_finished(con);
  } else {
    duckdb_query_progress_type p = duckdb_query_progress(con);
    memcpy(&at[0], &p.percentage, sizeof at[0]);
    at[1] = (int64_t)p.rows_processed;
    at[2] = (int64_t)p.total_rows_to_process;
  }
}

/* at: configuration, what, then an index or a name and its value. */
static void op_config(int64_t *at) {
  switch (at[1]) {
  case ZD_CONFIG_VERSION:
    at[0] = engine_copy_text(duckdb_library_version());
    break;
  case ZD_CONFIG_COUNT:
    at[0] = (int64_t)duckdb_config_count();
    break;
  case ZD_CONFIG_FLAG: {
    const char *name = NULL, *description = NULL;
    at[0] = duckdb_get_config_flag((size_t)at[2], &name, &description);
    at[1] = engine_copy_text(name);
    at[2] = engine_copy_text(description);
    break;
  }
  default:
    at[0] = duckdb_set_config(object_pointer(at[0], ZD_CONFIGURATION),
                              engine_text(at[2]), engine_text(at[3]));
  }
}

/* Whether a table description has a table. */
static duckdb_table_description description_at(int64_t address, bool complete) {
  EngineObject *o = object_at(address, ZD_DESCRIPTION);
  return o && (o->extra || !complete) ? o->pointer : NULL;
}

/* at: handle, kind, index. Index zero is the error of the handle. */
static void op_text(int64_t *at) {
  void *p = object_pointer(at[0], (int)at[1]);
  int64_t index = at[2];
  const char *text = NULL;
  switch (at[1]) {
  case ZD_PREPARED:
    if (index) {
      at[0] = record_text((char *)duckdb_parameter_name(p, (idx_t)index));
      return;
    }
    text = duckdb_prepare_error(p);
    break;
  case ZD_EXTRACTED:
    text = p ? duckdb_extract_statements_error(p) : NULL;
    break;
  case ZD_PENDING:
    text = duckdb_pending_error(p);
    break;
  case ZD_APPENDER:
    text = duckdb_appender_error(p);
    break;
  case ZD_DESCRIPTION:
    if (index) {
      p = description_at(at[0], true);
      char *name =
          p ? duckdb_table_description_get_column_name(p, (idx_t)index - 1) : NULL;
      at[0] = record_text(name);
      return;
    }
    text = duckdb_table_description_error(p);
    break;
  case ZD_ARROW:
    text = p ? duckdb_query_arrow_error(p) : NULL;
    break;
  }
  at[0] = engine_copy_text(text);
}

/* ---- results ---- */

/* at: handle or zero, what, source, SQL. Returns the state, whether there is a
 * result, and then its description. */
static void op_query(int64_t *at) {
  int64_t handle = at[0], what = at[1], state = DuckDBError;
  duckdb_result *r = calloc(1, sizeof *r);
  if (!r) {
    engine_throw("DuckDB is out of memory");
  }
  duckdb_result *out = handle ? r : NULL;
  int kind = what == ZD_QUERY_SQL       ? ZD_CONNECTION
             : what == ZD_QUERY_PENDING ? ZD_PENDING
                                        : ZD_PREPARED;
  EngineObject *source = object_at(at[2], kind);
  void *from = source ? source->pointer : NULL;
  Instance *instance = instance_keep(source ? source->extra : NULL);
  if (what == ZD_QUERY_SQL) {
    const char *sql = engine_text(at[3]);
    if (from && sql) {
      state = duckdb_query(from, sql, out);
    }
  } else if (what == ZD_QUERY_PENDING) {
    state = duckdb_execute_pending(from, out);
  } else {
    state = what == ZD_QUERY_STREAMING ? duckdb_execute_prepared_streaming(from, out)
                                       : duckdb_execute_prepared(from, out);
  }
  memset(at, 0, ZD_SLOTS * sizeof *at);
  if (r->internal_data) {
    object_put(at, handle, ZD_RESULT, r)->extra = instance;
    const char *error = duckdb_result_error(r);
    if (error) {
      at[7] = duckdb_result_error_type(r);
      at[8] = engine_copy_text(error);
    } else {
      at[2] = (int64_t)duckdb_column_count(r);
      at[5] = duckdb_result_statement_type(*r);
      at[6] = duckdb_result_return_type(*r);
      at[9] = duckdb_result_is_streaming(*r);
      if (!at[9]) {
        at[3] = (int64_t)duckdb_row_count(r);
        at[4] = (int64_t)duckdb_rows_changed(r);
        at[10] = (int64_t)duckdb_result_chunk_count(*r);
      }
    }
  } else {
    instance_release(instance);
    free(r);
  }
  at[0] = state;
}

static duckdb_result *result_at(int64_t address, idx_t col) {
  duckdb_result *r = object_pointer(address, ZD_RESULT);
  return r && col < duckdb_column_count(r) ? r : NULL;
}

/* at: result, column. Returns its name, type record, type, width and scale. */
static void op_column(int64_t *at) {
  duckdb_result *r = result_at(at[0], (idx_t)at[1]);
  if (!r) {
    at[0] = 0;
    return;
  }
  idx_t col = (idx_t)at[1];
  duckdb_logical_type t = duckdb_column_logical_type(r, col);
  at[0] = engine_copy_text(duckdb_column_name(r, col));
  at[2] = duckdb_column_type(r, col);
  at[3] = duckdb_decimal_width(t);
  at[4] = duckdb_decimal_scale(t);
  at[1] = type_in(t);
}

/* at: result, how, index. Returns a chunk record. */
static void op_fetch(int64_t *at) {
  duckdb_result *r = object_pointer(at[0], ZD_RESULT);
  duckdb_data_chunk c = !r ? NULL
                        : at[1] == ZD_FETCH_AT
                            ? duckdb_result_get_chunk(*r, (idx_t)at[2])
                        : at[1] == ZD_FETCH_STREAM ? duckdb_stream_fetch_chunk(*r)
                                                   : duckdb_fetch_chunk(*r);
  at[0] = 0;
  if (c) {
    at[0] = chunk_in(c);
    duckdb_destroy_data_chunk(&c);
  }
}

/* The size of a cell in the arrays of duckdb_column_data. */
static size_t cell_width(duckdb_type id) {
  switch (id) {
#define CELL_WIDTH(name, T, tag)                                                       \
  case DUCKDB_TYPE_##tag:                                                              \
    return sizeof(T);
    ZD_RESULT_TYPES(CELL_WIDTH)
#undef CELL_WIDTH
  case DUCKDB_TYPE_DECIMAL:
    return sizeof(duckdb_hugeint);
  case DUCKDB_TYPE_BLOB:
    return sizeof(duckdb_blob);
  default:
    return 8;
  }
}

/* at: result, column. Returns the array of its cells and the array of null flags.
 * Text and binary data follow the cells in the same block. */
static void op_cells(int64_t *at) {
  idx_t col = (idx_t)at[1];
  duckdb_result *r = result_at(at[0], col);
  const char *data = r ? duckdb_column_data(r, col) : NULL;
  at[0] = at[1] = 0;
  if (!data) {
    return;
  }
  const bool *mask = duckdb_nullmask_data(r, col);
  duckdb_type id = duckdb_column_type(r, col);
  idx_t rows = duckdb_row_count(r);
  size_t width = cell_width(id);
  uint64_t cells = vector_size(rows, width), size = cells;
  for (idx_t i = 0; i < rows; ++i) {
    if (!mask[i] && id == DUCKDB_TYPE_VARCHAR) {
      size += strlen(((char **)data)[i]) + 1;
    } else if (!mask[i] && id == DUCKDB_TYPE_BLOB) {
      size += ((duckdb_blob *)data)[i].size;
    }
  }
  vector_size(size, 1);
  uint32_t address = record_alloc(size);
  at[1] = record_new(mask, (size_t)rows);
  at[0] = address;
  char *out = engine_bytes(address, size);
  memcpy(out, data, (size_t)cells);
  for (idx_t i = 0, to = cells; i < rows; ++i) {
    uint64_t pointer = mask[i] ? 0 : address + to;
    if (id == DUCKDB_TYPE_VARCHAR) {
      const char *text = ((char **)data)[i];
      size_t length = mask[i] ? 0 : strlen(text) + 1;
      memcpy(out + i * width, &pointer, sizeof pointer);
      memcpy(out + to, text ? text : "", length);
      to += length;
    } else if (id == DUCKDB_TYPE_BLOB) {
      const duckdb_blob *b = (duckdb_blob *)data + i;
      memcpy(out + i * width, &pointer, sizeof pointer);
      if (!mask[i]) {
        memcpy(out + to, b->data, (size_t)b->size);
        to += b->size;
      }
    }
  }
}

/* at: result, column, row, type, destination. Without a type, returns text and its
 * length. */
static void op_convert(int64_t *at) {
  idx_t col = (idx_t)at[1], row = (idx_t)at[2];
  duckdb_result *r = result_at(at[0], col);
  if (!r || row >= duckdb_row_count(r)) {
    at[0] = 0;
    return;
  }
  switch (at[3]) {
#define CONVERT(name, T, tag)                                                          \
  case DUCKDB_TYPE_##tag: {                                                            \
    T x = duckdb_value_##name(r, col, row);                                            \
    engine_store(at[4], &x, sizeof x);                                                 \
    break;                                                                             \
  }
    ZD_RESULT_TYPES(CONVERT)
#undef CONVERT
  default: {
    duckdb_string s = duckdb_value_string(r, col, row);
    at[0] = engine_copy(s.data, (size_t)s.size);
    at[1] = (int64_t)s.size;
    duckdb_free(s.data);
  }
  }
}

/* ---- statements ---- */

/* at: handle, what, connection, SQL or extracted statements, index. */
static void op_prepare(int64_t *at) {
  EngineObject *owner = object_at(at[2], ZD_CONNECTION);
  duckdb_connection con = owner ? owner->pointer : NULL;
  int64_t handle = at[0];
  if (at[1] == ZD_PREPARE_EXTRACT) {
    const char *sql = engine_text(at[3]);
    duckdb_extracted_statements e = NULL;
    idx_t count = con && sql ? duckdb_extract_statements(con, sql, &e) : 0;
    object_put(at, handle, ZD_EXTRACTED, e);
    at[0] = (int64_t)count;
    return;
  }
  duckdb_prepared_statement s = NULL;
  int64_t state;
  if (at[1] == ZD_PREPARE_EXTRACTED) {
    state = duckdb_prepare_extracted_statement(con, object_pointer(at[3], ZD_EXTRACTED),
                                               (idx_t)at[4], &s);
  } else {
    state = duckdb_prepare(con, engine_text(at[3]), &s);
  }
  EngineObject *o = object_put(at, handle, ZD_PREPARED, s);
  if (o) {
    o->extra = instance_keep(owner->extra);
  }
  at[0] = state;
}

/* at: statement, what, parameter index or name. */
static void op_statement(int64_t *at) {
  duckdb_prepared_statement s = object_pointer(at[0], ZD_PREPARED);
  idx_t index = (idx_t)at[2];
  switch (at[1]) {
  case ZD_STATEMENT_PARAMETERS:
    at[0] = (int64_t)duckdb_nparams(s);
    break;
  case ZD_STATEMENT_PARAMETER_TYPE:
    at[0] = duckdb_param_type(s, index);
    break;
  case ZD_STATEMENT_PARAMETER_LOGICAL_TYPE:
    at[0] = type_in(duckdb_param_logical_type(s, index));
    break;
  case ZD_STATEMENT_PARAMETER_INDEX: {
    idx_t found = 0;
    const char *name = engine_text(at[2]);
    at[0] = s && name ? duckdb_bind_parameter_index(s, &found, name) : DuckDBError;
    at[1] = (int64_t)found;
    break;
  }
  case ZD_STATEMENT_TYPE:
    /* DuckDB reads the plan, which a failed statement does not have. */
    at[0] = s && !duckdb_prepare_error(s) ? duckdb_prepared_statement_type(s)
                                          : DUCKDB_STATEMENT_TYPE_INVALID;
    break;
  default:
    at[0] = duckdb_clear_bindings(s);
  }
}

/* at: statement, type, parameter, data, length. */
static void op_bind(int64_t *at) {
  duckdb_prepared_statement s = object_pointer(at[0], ZD_PREPARED);
  idx_t index = (idx_t)at[2];
  if (!s) {
    at[0] = DuckDBError;
    return;
  }
  switch (at[1]) {
#define BIND(name, T)                                                                  \
  case ZD_BIND_##name: {                                                               \
    T x;                                                                               \
    record_read(at[3], &x, sizeof x);                                                  \
    at[0] = duckdb_bind_##name(s, index, x);                                           \
    break;                                                                             \
  }
    ZD_BIND_TYPES(BIND)
#undef BIND
  case ZD_BIND_TEXT: {
    const char *text = engine_text(at[3]);
    at[0] = text ? duckdb_bind_varchar(s, index, text) : DuckDBError;
    break;
  }
  case ZD_BIND_TEXT_LENGTH:
  case ZD_BIND_BLOB: {
    const void *data = engine_data(at[3], (uint64_t)at[4]);
    idx_t length = data ? (idx_t)at[4] : 0;
    data = data ? data : "";
    at[0] = at[1] == ZD_BIND_BLOB ? duckdb_bind_blob(s, index, data, length)
                                  : duckdb_bind_varchar_length(s, index, data, length);
    break;
  }
  case ZD_BIND_VALUE: {
    duckdb_value v = value_out(at[3]);
    at[0] = v ? duckdb_bind_value(s, index, v) : DuckDBError;
    duckdb_destroy_value(&v);
    break;
  }
  default:
    at[0] = duckdb_bind_null(s, index);
  }
}

/* at: handle, what, statement, whether the result can stream. */
static void op_pending(int64_t *at) {
  int64_t handle = at[0];
  if (at[1] == ZD_PENDING_START) {
    EngineObject *owner = object_at(at[2], ZD_PREPARED);
    duckdb_prepared_statement s = owner ? owner->pointer : NULL;
    duckdb_pending_result p = NULL;
    /* PendingQuery needs the plan too. */
    int64_t state = !s || duckdb_prepare_error(s) ? DuckDBError
                    : at[3] ? duckdb_pending_prepared_streaming(s, &p)
                            : duckdb_pending_prepared(s, &p);
    EngineObject *o = object_put(at, handle, ZD_PENDING, p);
    if (o) {
      o->extra = instance_keep(owner->extra);
    }
    at[0] = state;
  } else if (at[1] == ZD_PENDING_FINISHED) {
    at[0] = duckdb_pending_execution_is_finished((duckdb_pending_state)at[0]);
  } else {
    duckdb_pending_result p = object_pointer(handle, ZD_PENDING);
    at[0] = at[1] == ZD_PENDING_EXECUTE ? duckdb_pending_execute_task(p)
                                        : duckdb_pending_execute_check_state(p);
  }
}

/* ---- appenders and tables ---- */

/* at: handle, what, then connection, catalog, schema, table and whether there is a
 * catalog, or an index, a name or a chunk with a column and row. */
static void op_appender(int64_t *at) {
  int64_t handle = at[0];
  if (at[1] == ZD_APPENDER_CREATE) {
    duckdb_connection con = object_pointer(at[2], ZD_CONNECTION);
    const char *catalog = engine_text(at[3]), *schema = engine_text(at[4]);
    const char *table = engine_text(at[5]);
    duckdb_appender a = NULL;
    int64_t state = !table ? DuckDBError
                    : at[6]
                        ? duckdb_appender_create_ext(con, catalog, schema, table, &a)
                        : duckdb_appender_create(con, schema, table, &a);
    object_put(at, handle, ZD_APPENDER, a);
    at[0] = state;
    return;
  }
  duckdb_appender a = object_pointer(handle, ZD_APPENDER);
  if (!a) {
    at[0] = at[1] == ZD_APPENDER_COLUMNS || at[1] == ZD_APPENDER_COLUMN_TYPE
                ? 0
                : DuckDBError;
    return;
  }
  switch (at[1]) {
  case ZD_APPENDER_COLUMNS:
    at[0] = (int64_t)duckdb_appender_column_count(a);
    break;
  case ZD_APPENDER_COLUMN_TYPE:
    at[0] = (idx_t)at[2] < duckdb_appender_column_count(a)
                ? type_in(duckdb_appender_column_type(a, (idx_t)at[2]))
                : 0;
    break;
  case ZD_APPENDER_FLUSH:
    at[0] = duckdb_appender_flush(a);
    break;
  case ZD_APPENDER_CLOSE:
    at[0] = duckdb_appender_close(a);
    break;
  case ZD_APPENDER_ADD_COLUMN: {
    const char *name = engine_text(at[2]);
    at[0] = name ? duckdb_appender_add_column(a, name) : DuckDBError;
    break;
  }
  case ZD_APPENDER_CLEAR_COLUMNS:
    at[0] = duckdb_appender_clear_columns(a);
    break;
  case ZD_APPENDER_BEGIN_ROW:
    at[0] = duckdb_appender_begin_row(a);
    break;
  case ZD_APPENDER_END_ROW:
    at[0] = duckdb_appender_end_row(a);
    break;
  case ZD_APPENDER_DEFAULT:
    at[0] = duckdb_append_default(a);
    break;
  case ZD_APPENDER_DEFAULT_TO_CHUNK: {
    idx_t col = (idx_t)at[3], row = (idx_t)at[4];
    duckdb_data_chunk c = at[2] ? chunk_copy(at[2], false) : NULL;
    at[0] = DuckDBError;
    if (c && col < duckdb_data_chunk_get_column_count(c) &&
        col < duckdb_appender_column_count(a) && row < duckdb_vector_size()) {
      at[0] = duckdb_append_default_to_chunk(a, c, col, row);
      if (at[0] == DuckDBSuccess) {
        ZdChunk g = chunk_read(at[2]);
        vector_in(engine_pointer_at((int64_t)(g.columns + col * 8)), row,
                  duckdb_data_chunk_get_vector(c, col), row, 1);
      }
    }
    duckdb_destroy_data_chunk(&c);
    break;
  }
  default: {
    duckdb_data_chunk c = at[2] ? chunk_copy(at[2], true) : NULL;
    at[0] = c ? duckdb_append_data_chunk(a, c) : DuckDBError;
    duckdb_destroy_data_chunk(&c);
  }
  }
}

/* at: appender, type, data, length. */
static void op_append(int64_t *at) {
  duckdb_appender a = object_pointer(at[0], ZD_APPENDER);
  if (!a) {
    at[0] = DuckDBError;
    return;
  }
  switch (at[1]) {
#define APPEND(name, T)                                                                \
  case ZD_APPEND_##name: {                                                             \
    T x;                                                                               \
    record_read(at[2], &x, sizeof x);                                                  \
    at[0] = duckdb_append_##name(a, x);                                                \
    break;                                                                             \
  }
    ZD_APPEND_TYPES(APPEND)
#undef APPEND
  case ZD_APPEND_TEXT: {
    const char *text = engine_text(at[2]);
    at[0] = text ? duckdb_append_varchar(a, text) : DuckDBError;
    break;
  }
  case ZD_APPEND_TEXT_LENGTH:
  case ZD_APPEND_BLOB: {
    const void *data = engine_data(at[2], (uint64_t)at[3]);
    idx_t length = data ? (idx_t)at[3] : 0;
    data = data ? data : "";
    at[0] = at[1] == ZD_APPEND_BLOB ? duckdb_append_blob(a, data, length)
                                    : duckdb_append_varchar_length(a, data, length);
    break;
  }
  case ZD_APPEND_VALUE: {
    duckdb_value v = value_out(at[2]);
    at[0] = v ? duckdb_append_value(a, v) : DuckDBError;
    duckdb_destroy_value(&v);
    break;
  }
  default:
    at[0] = duckdb_append_null(a);
  }
}

/* at: handle, what, then as for appenders, or a column. */
static void op_describe(int64_t *at) {
  if (at[1] == ZD_DESCRIBE_CREATE) {
    duckdb_connection con = object_pointer(at[2], ZD_CONNECTION);
    const char *catalog = engine_text(at[3]), *schema = engine_text(at[4]);
    const char *table = engine_text(at[5]);
    duckdb_table_description d = NULL;
    int64_t handle = at[0];
    int64_t state =
        at[6] ? duckdb_table_description_create_ext(con, catalog, schema, table, &d)
              : duckdb_table_description_create(con, schema, table, &d);
    EngineObject *o = object_put(at, handle, ZD_DESCRIPTION, d);
    if (o && state == DuckDBSuccess) {
      o->extra = o;
    }
    at[0] = state;
    return;
  }
  duckdb_table_description d = description_at(at[0], true);
  bool has = false;
  at[0] = d ? duckdb_column_has_default(d, (idx_t)at[2], &has) : DuckDBError;
  at[1] = has;
}

/* ---- profiles and tasks ---- */

/* The names that DuckDB 1.2.2 can look up. It ends the process for others. */
static bool metric_known(const char *name) {
  static const char names[] =
      "|QUERY_NAME|BLOCKED_THREAD_TIME|CPU_TIME|EXTRA_INFO|CUMULATIVE_CARDINALITY"
      "|OPERATOR_TYPE|OPERATOR_CARDINALITY|CUMULATIVE_ROWS_SCANNED"
      "|OPERATOR_ROWS_SCANNED|OPERATOR_TIMING|RESULT_SET_SIZE|LATENCY"
      "|ROWS_RETURNED|OPERATOR_NAME|ALL_OPTIMIZERS|CUMULATIVE_OPTIMIZER_TIMING"
      "|PLANNER|PLANNER_BINDING|PHYSICAL_PLANNER|PHYSICAL_PLANNER_COLUMN_BINDING"
      "|PHYSICAL_PLANNER_RESOLVE_TYPES|PHYSICAL_PLANNER_CREATE_PLAN"
      "|OPTIMIZER_EXPRESSION_REWRITER|OPTIMIZER_FILTER_PULLUP"
      "|OPTIMIZER_FILTER_PUSHDOWN|OPTIMIZER_EMPTY_RESULT_PULLUP"
      "|OPTIMIZER_CTE_FILTER_PUSHER|OPTIMIZER_REGEX_RANGE|OPTIMIZER_IN_CLAUSE"
      "|OPTIMIZER_JOIN_ORDER|OPTIMIZER_DELIMINATOR|OPTIMIZER_UNNEST_REWRITER"
      "|OPTIMIZER_UNUSED_COLUMNS|OPTIMIZER_STATISTICS_PROPAGATION"
      "|OPTIMIZER_COMMON_SUBEXPRESSIONS|OPTIMIZER_COMMON_AGGREGATE"
      "|OPTIMIZER_COLUMN_LIFETIME|OPTIMIZER_BUILD_SIDE_PROBE_SIDE"
      "|OPTIMIZER_LIMIT_PUSHDOWN|OPTIMIZER_TOP_N"
      "|OPTIMIZER_COMPRESSED_MATERIALIZATION|OPTIMIZER_DUPLICATE_GROUPS"
      "|OPTIMIZER_REORDER_FILTER|OPTIMIZER_SAMPLING_PUSHDOWN"
      "|OPTIMIZER_JOIN_FILTER_PUSHDOWN|OPTIMIZER_EXTENSION"
      "|OPTIMIZER_MATERIALIZED_CTE|OPTIMIZER_SUM_REWRITER"
      "|OPTIMIZER_LATE_MATERIALIZATION|";
  char key[64] = "|";
  size_t n = 1;
  for (; name && *name && *name != '|' && n < sizeof key - 2; ++name) {
    key[n++] = (char)toupper((unsigned char)*name);
  }
  key[n++] = '|';
  return name && !*name && n > 2 && strstr(names, key);
}

/* at: connection, what, path, depth, metric. A node of the profile is the path of
 * child indexes from the root, so that it stays valid after another query. */
static void op_profile(int64_t *at) {
  duckdb_profiling_info node =
      duckdb_get_profiling_info(object_pointer(at[0], ZD_CONNECTION));
  for (int64_t i = 0; node && i < at[3]; ++i) {
    uint64_t index = 0;
    record_read(at[2] + i * 8, &index, sizeof index);
    node = duckdb_profiling_info_get_child(node, index);
  }
  if (at[1] == ZD_PROFILE_EXISTS) {
    at[0] = node != NULL;
  } else if (at[1] == ZD_PROFILE_CHILDREN) {
    at[0] = (int64_t)duckdb_profiling_info_get_child_count(node);
  } else if (at[1] == ZD_PROFILE_METRICS) {
    at[0] = value_in(duckdb_profiling_info_get_metrics(node));
  } else {
    const char *name = engine_text(at[4]);
    at[0] =
        metric_known(name) ? value_in(duckdb_profiling_info_get_value(node, name)) : 0;
  }
}

/* at: database or task state, what, number of tasks. */
static void op_tasks(int64_t *at) {
  duckdb_task_state state = object_pointer(at[0], ZD_TASK_STATE);
  switch (at[1]) {
  case ZD_TASKS_DATABASE:
    duckdb_execute_tasks(object_pointer(at[0], ZD_DATABASE), (idx_t)at[2]);
    break;
  case ZD_TASKS_FOREVER:
    duckdb_execute_tasks_state(state);
    break;
  case ZD_TASKS_SOME:
    at[0] = (int64_t)duckdb_execute_n_tasks_state(state, (idx_t)at[2]);
    break;
  case ZD_TASKS_FINISH:
    duckdb_finish_execution(state);
    break;
  default:
    at[0] = duckdb_task_state_is_finished(state);
  }
}

static ZxValue engine_native(ZxRuntime *r, ZxValue self, const ZxValue *args,
                             size_t count) {
#define ENGINE_ENTRY(name, function) op_##function,
  static void (*const operations[])(int64_t *) = {ZD_OPERATIONS(ENGINE_ENTRY)};
#undef ENGINE_ENTRY
  (void)self;
  if (count != 2 || args[0].type != ZX_NUMBER || !(args[0].number >= 0) ||
      args[0].number >= ZD_OP_COUNT || args[1].type != ZX_NUMBER ||
      !(args[1].number > 0 && args[1].number <= UINT32_MAX)) {
    zx_throw(r, zx_utf8(r, "duckdb.engine: unknown operation"));
  }
  uint32_t address = (uint32_t)args[1].number;
  int64_t at[ZD_SLOTS];
  EngineFrame f;
  engine_enter(r, &f);
  memcpy(at, engine_bytes(address, sizeof at), sizeof at);
  operations[(int)args[0].number](at);
  engine_store(address, at, sizeof at);
  engine_leave(&f);
  return zx_void();
}

void zx_duckdb_register(ZxRuntime *r, void *platform) {
  (void)platform;
  zx_register_native(r, "duckdb.engine", engine_native);
}
