/* Materialized results, DuckDB 1.2.2 C API. See LICENSE.duckdb. */
#ifndef ZIRAN_DUCKDB_RESULTS_H
#define ZIRAN_DUCKDB_RESULTS_H
#include "query_source.h"

typedef enum duckdb_result_type {
  DUCKDB_RESULT_TYPE_INVALID = 0,
  DUCKDB_RESULT_TYPE_CHANGED_ROWS = 1,
  DUCKDB_RESULT_TYPE_NOTHING = 2,
  DUCKDB_RESULT_TYPE_QUERY_RESULT = 3,
} duckdb_result_type;

typedef enum duckdb_statement_type {
  DUCKDB_STATEMENT_TYPE_INVALID = 0,
  DUCKDB_STATEMENT_TYPE_SELECT = 1,
  DUCKDB_STATEMENT_TYPE_INSERT = 2,
  DUCKDB_STATEMENT_TYPE_UPDATE = 3,
  DUCKDB_STATEMENT_TYPE_EXPLAIN = 4,
  DUCKDB_STATEMENT_TYPE_DELETE = 5,
  DUCKDB_STATEMENT_TYPE_PREPARE = 6,
  DUCKDB_STATEMENT_TYPE_CREATE = 7,
  DUCKDB_STATEMENT_TYPE_EXECUTE = 8,
  DUCKDB_STATEMENT_TYPE_ALTER = 9,
  DUCKDB_STATEMENT_TYPE_TRANSACTION = 10,
  DUCKDB_STATEMENT_TYPE_COPY = 11,
  DUCKDB_STATEMENT_TYPE_ANALYZE = 12,
  DUCKDB_STATEMENT_TYPE_VARIABLE_SET = 13,
  DUCKDB_STATEMENT_TYPE_CREATE_FUNC = 14,
  DUCKDB_STATEMENT_TYPE_DROP = 15,
  DUCKDB_STATEMENT_TYPE_EXPORT = 16,
  DUCKDB_STATEMENT_TYPE_PRAGMA = 17,
  DUCKDB_STATEMENT_TYPE_VACUUM = 18,
  DUCKDB_STATEMENT_TYPE_CALL = 19,
  DUCKDB_STATEMENT_TYPE_SET = 20,
  DUCKDB_STATEMENT_TYPE_LOAD = 21,
  DUCKDB_STATEMENT_TYPE_RELATION = 22,
  DUCKDB_STATEMENT_TYPE_EXTENSION = 23,
  DUCKDB_STATEMENT_TYPE_LOGICAL_PLAN = 24,
  DUCKDB_STATEMENT_TYPE_ATTACH = 25,
  DUCKDB_STATEMENT_TYPE_DETACH = 26,
  DUCKDB_STATEMENT_TYPE_MULTI = 27,
} duckdb_statement_type;

typedef enum duckdb_error_type {
  DUCKDB_ERROR_INVALID = 0,
  DUCKDB_ERROR_OUT_OF_RANGE = 1,
  DUCKDB_ERROR_CONVERSION = 2,
  DUCKDB_ERROR_UNKNOWN_TYPE = 3,
  DUCKDB_ERROR_DECIMAL = 4,
  DUCKDB_ERROR_MISMATCH_TYPE = 5,
  DUCKDB_ERROR_DIVIDE_BY_ZERO = 6,
  DUCKDB_ERROR_OBJECT_SIZE = 7,
  DUCKDB_ERROR_INVALID_TYPE = 8,
  DUCKDB_ERROR_SERIALIZATION = 9,
  DUCKDB_ERROR_TRANSACTION = 10,
  DUCKDB_ERROR_NOT_IMPLEMENTED = 11,
  DUCKDB_ERROR_EXPRESSION = 12,
  DUCKDB_ERROR_CATALOG = 13,
  DUCKDB_ERROR_PARSER = 14,
  DUCKDB_ERROR_PLANNER = 15,
  DUCKDB_ERROR_SCHEDULER = 16,
  DUCKDB_ERROR_EXECUTOR = 17,
  DUCKDB_ERROR_CONSTRAINT = 18,
  DUCKDB_ERROR_INDEX = 19,
  DUCKDB_ERROR_STAT = 20,
  DUCKDB_ERROR_CONNECTION = 21,
  DUCKDB_ERROR_SYNTAX = 22,
  DUCKDB_ERROR_SETTINGS = 23,
  DUCKDB_ERROR_BINDER = 24,
  DUCKDB_ERROR_NETWORK = 25,
  DUCKDB_ERROR_OPTIMIZER = 26,
  DUCKDB_ERROR_NULL_POINTER = 27,
  DUCKDB_ERROR_IO = 28,
  DUCKDB_ERROR_INTERRUPT = 29,
  DUCKDB_ERROR_FATAL = 30,
  DUCKDB_ERROR_INTERNAL = 31,
  DUCKDB_ERROR_INVALID_INPUT = 32,
  DUCKDB_ERROR_OUT_OF_MEMORY = 33,
  DUCKDB_ERROR_PERMISSION = 34,
  DUCKDB_ERROR_PARAMETER_NOT_RESOLVED = 35,
  DUCKDB_ERROR_PARAMETER_NOT_ALLOWED = 36,
  DUCKDB_ERROR_DEPENDENCY = 37,
  DUCKDB_ERROR_HTTP = 38,
  DUCKDB_ERROR_MISSING_EXTENSION = 39,
  DUCKDB_ERROR_AUTOLOAD = 40,
  DUCKDB_ERROR_SEQUENCE = 41,
  DUCKDB_INVALID_CONFIGURATION = 42
} duckdb_error_type;

typedef struct {
  void *deprecated_data;
  bool *deprecated_nullmask;
  duckdb_type deprecated_type;
  char *deprecated_name;
  void *internal_data;
} duckdb_column;

typedef struct {
  char *data;
  idx_t size;
} duckdb_string;

typedef struct {
  idx_t deprecated_column_count;
  idx_t deprecated_row_count;
  idx_t deprecated_rows_changed;
  duckdb_column *deprecated_columns;
  char *deprecated_error_message;
  void *internal_data;
} duckdb_result;

typedef struct {
  zd_query_source source;
  bool legacy, chunks;
} zd_result;

/* Adopt one materialized query from a provider. On success the source is
 * cleared. On failure ownership stays with the caller. */
static inline duckdb_state ziran_duckdb_adopt_result(zd_query_source *source,
                                                     duckdb_result *out) {
  if (!out || !source) {
    return DuckDBError;
  }
  memset(out, 0, sizeof(*out));
  if (!source->error) {
    if (!source->destroy ||
        (!source->fetch && (!source->chunk || !source->release || !source->column)) ||
        !source->legacy || !source->text || !source->free_text || !source->convert ||
        (source->columns && !source->schema)) {
      return DuckDBError;
    }
    for (idx_t i = 0; i < source->columns; i++) {
      zd_source_column *c = source->schema + i;
      if (!c->name || !zd_supported_column(c)) {
        return DuckDBError;
      }
    }
  }
  zd_result *r = calloc(1, sizeof(*r));
  if (!r) {
    return DuckDBError;
  }
  r->source = *source;
  memset(source, 0, sizeof(*source));
  out->internal_data = r;
  out->deprecated_column_count = r->source.columns;
  return DuckDBSuccess;
}

#ifdef ZIRAN_DUCKDB_PROVIDER
typedef struct _duckdb_database {
  void *internal_ptr;
} *duckdb_database;

typedef struct _duckdb_connection {
  void *internal_ptr;
} *duckdb_connection;

/* The provider uses the engine's opaque database and connection directly. */
extern duckdb_state duckdb_open(const char *, duckdb_database *);
extern void duckdb_close(duckdb_database *);
extern duckdb_state duckdb_connect(duckdb_database, duckdb_connection *);
extern void duckdb_disconnect(duckdb_connection *);
extern int zd_query_122(duckdb_connection, const char *, zd_query_source *);

static inline duckdb_state duckdb_query(duckdb_connection con, const char *sql,
                                        duckdb_result *out) {
  if (!out) {
    return zd_query_122(con, sql, NULL) ? DuckDBError : DuckDBSuccess;
  }
  zd_query_source source = {0};
  int status = zd_query_122(con, sql, &source);
  if (ziran_duckdb_adopt_result(&source, out) != DuckDBSuccess) {
    zd_release_source(&source);
    return DuckDBError;
  }
  return status ? DuckDBError : DuckDBSuccess;
}
#endif

static inline void duckdb_destroy_result(duckdb_result *out) {
  if (!out) {
    return;
  }
  zd_result *r = out->internal_data;
  if (r) {
    zd_release_source(&r->source);
    free(r);
  }
  memset(out, 0, sizeof(*out));
}

static inline const char *duckdb_result_error(duckdb_result *out) {
  zd_result *r = out ? out->internal_data : NULL;
  return r ? r->source.error : NULL;
}

static inline duckdb_error_type duckdb_result_error_type(duckdb_result *out) {
  zd_result *r = out ? out->internal_data : NULL;
  return r ? (duckdb_error_type)r->source.error_type : DUCKDB_ERROR_INVALID;
}

static inline zd_result *zd_reader(duckdb_result *out) {
  zd_result *r = out ? out->internal_data : NULL;
  return r && !r->source.error ? r : NULL;
}

static inline idx_t duckdb_column_count(duckdb_result *out) {
  zd_result *r = zd_reader(out);
  return r ? r->source.columns : 0;
}

static inline idx_t duckdb_row_count(duckdb_result *out) {
  zd_result *r = zd_reader(out);
  return r ? r->source.rows : 0;
}

static inline idx_t duckdb_rows_changed(duckdb_result *out) {
  zd_result *r = zd_reader(out);
  return r ? r->source.changed : 0;
}

static inline duckdb_statement_type duckdb_result_statement_type(duckdb_result out) {
  zd_result *r = zd_reader(&out);
  return r ? (duckdb_statement_type)r->source.statement : DUCKDB_STATEMENT_TYPE_INVALID;
}

static inline duckdb_result_type duckdb_result_return_type(duckdb_result out) {
  zd_result *r = zd_reader(&out);
  return r ? (duckdb_result_type)r->source.return_type : DUCKDB_RESULT_TYPE_INVALID;
}

static inline bool duckdb_result_is_streaming(duckdb_result out) {
  /* duckdb_query always materializes. */
  zd_result *r = zd_reader(&out);
  return r && r->source.streaming;
}

static inline zd_source_column *zd_field(duckdb_result *out, idx_t i) {
  zd_result *r = zd_reader(out);
  return r && i < r->source.columns ? r->source.schema + i : NULL;
}

static inline const char *duckdb_column_name(duckdb_result *out, idx_t i) {
  zd_source_column *c = zd_field(out, i);
  return c ? c->name : NULL;
}

static inline duckdb_type duckdb_column_type(duckdb_result *out, idx_t i) {
  zd_source_column *c = zd_field(out, i);
  return c ? (duckdb_type)c->type : DUCKDB_TYPE_INVALID;
}

static inline duckdb_logical_type duckdb_column_logical_type(duckdb_result *out,
                                                             idx_t i) {
  zd_source_column *c = zd_field(out, i);
  if (!c) {
    return NULL;
  }
  if (c->logical) {
    return zd_clone_type(c->logical);
  }
  return c->type == DUCKDB_TYPE_DECIMAL
             ? duckdb_create_decimal_type(c->width, c->scale)
             : duckdb_create_logical_type((duckdb_type)c->type);
}

static inline idx_t duckdb_result_chunk_count(duckdb_result out) {
  zd_result *r = zd_reader(&out);
  return r && !r->legacy ? r->source.chunks : 0;
}

static inline bool zd_import_vector(duckdb_vector v, idx_t n, const void *data,
                                    const uint64_t *mask) {
  if (mask) {
    duckdb_vector_ensure_validity_writable(v);
    if (!v->validity) {
      return false;
    }
    memcpy(v->validity, mask, ((n + 63) / 64) * sizeof(uint64_t));
  }
  if (!zd_string_type(v->type->id)) {
    memcpy(v->data, data, n * zd_stride(v->type));
    return true;
  }
  for (idx_t i = 0; i < n; i++) {
    if (!duckdb_validity_row_is_valid(v->validity, i)) {
      continue;
    }
    duckdb_string_t s;
    memcpy(&s, (const char *)data + i * sizeof(s), sizeof(s));
    uint32_t len = duckdb_string_t_length(s);
    struct zd_string_block *before = v->strings;
    duckdb_vector_assign_string_element_len(v, i, duckdb_string_t_data(&s), len);
    if (len > 12 && before == v->strings) {
      return false;
    }
  }
  return true;
}

static inline duckdb_data_chunk zd_fetch(duckdb_result out, idx_t i, int how) {
  zd_result *r = zd_reader(&out);
  if (!r || r->legacy) {
    return NULL;
  }
  r->chunks = true;
  zd_query_source *s = &r->source;
  if (s->fetch) {
    return s->fetch(s->handle, i, how);
  }
  idx_t n = 0;
  void *src = s->chunk(s->handle, i, how != ZD_FETCH_AT, &n);
  if (!src) {
    return NULL;
  }
  duckdb_data_chunk c = calloc(1, sizeof(*c));
  if (!c || n > duckdb_vector_size()) {
    goto fail;
  }
  c->columns = calloc(s->columns, sizeof(*c->columns));
  if (!c->columns) {
    goto fail;
  }
  c->size = n;
  for (idx_t j = 0; j < s->columns; j++) {
    duckdb_vector v =
        zd_vector_new(duckdb_column_logical_type(&out, j), duckdb_vector_size());
    if (!v) {
      goto fail;
    }
    c->columns[c->count++] = v;
    const uint64_t *mask = NULL;
    const void *data = s->column(src, j, &mask);
    if (!data || !zd_import_vector(v, n, data, mask)) {
      goto fail;
    }
  }
  s->release(src);
  return c;
fail:
  s->error = "Could not import DuckDB result chunk";
  s->error_type = DUCKDB_ERROR_INTERNAL;
  s->release(src);
  duckdb_destroy_data_chunk(&c);
  return NULL;
}

static inline duckdb_data_chunk duckdb_result_get_chunk(duckdb_result out, idx_t i) {
  return zd_fetch(out, i, ZD_FETCH_AT);
}

static inline duckdb_data_chunk duckdb_fetch_chunk(duckdb_result out) {
  return zd_fetch(out, 0, ZD_FETCH_NEXT);
}

static inline void *zd_legacy(duckdb_result *out, idx_t col, bool **mask) {
  zd_result *r = zd_reader(out);
  if (!r || r->chunks || col >= r->source.columns) {
    return NULL;
  }
  r->legacy = true;
  return r->source.legacy(r->source.handle, col, mask);
}

static inline void *duckdb_column_data(duckdb_result *out, idx_t col) {
  bool *mask = NULL;
  return zd_legacy(out, col, &mask);
}

static inline bool *duckdb_nullmask_data(duckdb_result *out, idx_t col) {
  bool *mask = NULL;
  zd_legacy(out, col, &mask);
  return mask;
}

static inline bool duckdb_value_is_null(duckdb_result *out, idx_t col, idx_t row) {
  bool *mask = duckdb_nullmask_data(out, col);
  return mask && row < duckdb_row_count(out) && mask[row];
}

static inline void *zd_cells(duckdb_result *out, idx_t col, idx_t row) {
  bool *mask = NULL;
  void *p = zd_legacy(out, col, &mask);
  return mask && row < duckdb_row_count(out) && !mask[row] ? p : NULL;
}

/* Read matching physical types directly. SQL casts use the provider's cast
 * rules, which differ from boxed duckdb_value conversions. */
#define ZD_RESULT_GETTER(name, T, tag)                                                 \
  static inline T duckdb_value_##name(duckdb_result *out, idx_t col, idx_t row) {      \
    T value;                                                                           \
    memset(&value, 0, sizeof(value));                                                  \
    const void *data = zd_cells(out, col, row);                                        \
    if (data) {                                                                        \
      if (duckdb_column_type(out, col) == DUCKDB_TYPE_##tag)                           \
        memcpy(&value, (const char *)data + row * sizeof(T), sizeof(T));               \
      else {                                                                           \
        zd_query_source *s = &zd_reader(out)->source;                                  \
        s->convert(s->handle, col, row, DUCKDB_TYPE_##tag, &value);                    \
      }                                                                                \
    }                                                                                  \
    return value;                                                                      \
  }
ZD_RESULT_TYPES(ZD_RESULT_GETTER)
#undef ZD_RESULT_GETTER

static inline duckdb_decimal duckdb_value_decimal(duckdb_result *out, idx_t col,
                                                  idx_t row) {
  duckdb_decimal d = {0};
  const void *data = zd_cells(out, col, row);
  zd_source_column *field = zd_field(out, col);
  if (data && field->type == DUCKDB_TYPE_DECIMAL) {
    d.width = field->width;
    d.scale = field->scale;
    memcpy(&d.value, (const char *)data + row * sizeof(d.value), sizeof(d.value));
  }
  return d;
}

static inline duckdb_blob duckdb_value_blob(duckdb_result *out, idx_t col, idx_t row) {
  duckdb_blob b = {0};
  const void *data = zd_cells(out, col, row);
  if (data && duckdb_column_type(out, col) == DUCKDB_TYPE_BLOB) {
    memcpy(&b, (const char *)data + row * sizeof(b), sizeof(b));
    b.data = zd_copy(b.data, b.size);
    if (!b.data) {
      b.size = 0;
    }
  }
  return b;
}

static inline char *duckdb_value_varchar_internal(duckdb_result *out, idx_t col,
                                                  idx_t row) {
  char **data = zd_cells(out, col, row);
  return data && duckdb_column_type(out, col) == DUCKDB_TYPE_VARCHAR ? data[row] : NULL;
}

static inline duckdb_string duckdb_value_string_internal(duckdb_result *out, idx_t col,
                                                         idx_t row) {
  duckdb_string str = {0};
  str.data = duckdb_value_varchar_internal(out, col, row);
  if (str.data) {
    str.size = strlen(str.data);
  }
  return str;
}

static inline duckdb_string duckdb_value_string(duckdb_result *out, idx_t col,
                                                idx_t row) {
  duckdb_string str = {0};
  if (zd_cells(out, col, row)) {
    zd_query_source *s = &zd_reader(out)->source;
    char *text = s->text(s->handle, col, row, &str.size);
    if (text) {
      str.data = zd_copy(text, str.size);
      s->free_text(text);
    }
    if (!str.data) {
      str.size = 0;
    }
  }
  return str;
}

static inline char *duckdb_value_varchar(duckdb_result *out, idx_t col, idx_t row) {
  return duckdb_value_string(out, col, row).data;
}
#endif
