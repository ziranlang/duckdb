#ifndef ZIRAN_DUCKDB_APPENDER_H
#define ZIRAN_DUCKDB_APPENDER_H

/* Appenders. Rows wait in a chunk of the program until DuckDB gets all of them at once,
 * as often as its own appender adds its rows to the table. A value that DuckDB has to
 * convert, a default or a mistake hands the rows over. DuckDB then takes each value. */
#include "engine.h"

typedef struct _duckdb_appender {
  zd_object object;
  duckdb_data_chunk rows; /* the rows that wait, or NULL if DuckDB takes each value */
  idx_t column;           /* of the next value */
  bool asked;             /* whether ROWS is what the table allows */
} *duckdb_appender;

static inline int64_t zd_appender(duckdb_appender a, int what, int64_t argument) {
  int64_t at[ZD_SLOTS] = {ZSQL_ADDRESS(a), what, argument};
  return zd_engine(ZD_OP_APPENDER, at);
}

static inline duckdb_state zd_append_state(duckdb_appender a, int what,
                                           int64_t argument) {
  return zd_appender(a, what, argument) ? DuckDBError : DuckDBSuccess;
}

static inline duckdb_state zd_append_cell(duckdb_appender a, int what, const void *data,
                                          idx_t length) {
  int64_t at[ZD_SLOTS] = {ZSQL_ADDRESS(a), what, ZSQL_ADDRESS(data), (int64_t)length};
  return zd_state(ZD_OP_APPEND, at);
}

static inline idx_t duckdb_appender_column_count(duckdb_appender a) {
  return (idx_t)zd_appender(a, ZD_APPENDER_COLUMNS, 0);
}

static inline duckdb_logical_type duckdb_appender_column_type(duckdb_appender a,
                                                              idx_t col) {
  return ZSQL_POINTER(duckdb_logical_type,
                      zd_appender(a, ZD_APPENDER_COLUMN_TYPE, (int64_t)col));
}

/* ---- rows that wait ---- */

/* Nested values, and types with a name of their own, always go to DuckDB. */
static inline duckdb_data_chunk zd_rows_new(duckdb_appender a) {
  idx_t count = duckdb_appender_column_count(a), have = 0;
  duckdb_logical_type *types = count ? calloc((size_t)count, sizeof *types) : NULL;
  duckdb_data_chunk rows = NULL;
  bool simple = types != NULL;
  while (simple && have < count) {
    duckdb_logical_type t = duckdb_appender_column_type(a, have);
    types[have++] = t;
    simple = t && !t->child_count && !t->alias;
  }
  if (simple) {
    rows = duckdb_create_data_chunk(types, count);
  }
  while (have) {
    duckdb_destroy_logical_type(&types[--have]);
  }
  free(types);
  return rows;
}

/* The column of the next value, or NULL if DuckDB takes it. */
static inline duckdb_vector zd_rows_next(duckdb_appender a) {
  if (!a || (!a->rows && a->asked)) {
    return NULL;
  }
  if (!a->rows) {
    a->asked = true;
    a->rows = zd_rows_new(a);
    if (!a->rows) {
      return NULL;
    }
  }
  return a->column < a->rows->count ? a->rows->columns[a->column] : NULL;
}

/* Add the complete rows to the table. */
static inline duckdb_state zd_rows_append(duckdb_appender a) {
  duckdb_data_chunk rows = a ? a->rows : NULL;
  if (!rows || !rows->size) {
    return DuckDBSuccess;
  }
  duckdb_state state = zd_append_state(a, ZD_APPENDER_CHUNK, ZSQL_ADDRESS(rows));
  for (idx_t i = 0; i < rows->count; i++) {
    duckdb_vector v = rows->columns[i];
    struct zd_string_block *kept = v->strings;
    if (kept) {
      v->strings = kept->next;
    }
    zd_vector_clear(v, false);
    if (kept) {
      *kept = (struct zd_string_block){NULL, 0, kept->room};
      v->strings = kept;
    }
  }
  rows->size = 0;
  return state;
}

/* Give DuckDB a value of the row that is not complete. */
static inline duckdb_state zd_rows_repeat(duckdb_appender a, duckdb_vector v,
                                          idx_t row) {
  duckdb_string_t *text = (duckdb_string_t *)v->data + row;
  if (!duckdb_validity_row_is_valid(v->validity, row)) {
    return zd_append_cell(a, ZD_APPEND_NULL, NULL, 0);
  }
  switch (v->type->id) {
#define ZD_REPEAT(name, T, tag)                                                        \
  case DUCKDB_TYPE_##tag:                                                              \
    return zd_append_cell(a, ZD_APPEND_##name, (T *)v->data + row, 0);
    ZD_APPEND_TYPES(ZD_REPEAT)
#undef ZD_REPEAT
  default:
    return zd_append_cell(
        a, v->type->id == DUCKDB_TYPE_BLOB ? ZD_APPEND_BLOB : ZD_APPEND_TEXT_LENGTH,
        duckdb_string_t_data(text), duckdb_string_t_length(*text));
  }
}

/* Hand over all rows. From now on DuckDB takes each value. */
static inline duckdb_state zd_rows_give(duckdb_appender a) {
  duckdb_data_chunk rows = a ? a->rows : NULL;
  duckdb_state state = DuckDBSuccess;
  if (a) {
    a->asked = true;
  }
  if (!rows) {
    return state;
  }
  for (idx_t i = 0; i < a->column && state == DuckDBSuccess; i++) {
    state = zd_rows_repeat(a, rows->columns[i], rows->size);
  }
  if (zd_rows_append(a) != DuckDBSuccess) {
    state = DuckDBError;
  }
  a->rows = NULL;
  a->column = 0;
  duckdb_destroy_data_chunk(&rows);
  return state;
}

/* Append a value that is not of the type of the column. TYPE is its own. */
static inline duckdb_state zd_append_other(duckdb_appender a, duckdb_type type,
                                           int what, const void *data, idx_t length) {
  duckdb_vector v = zd_rows_next(a);
  int64_t whole;
  if (v && zd_load_whole(type, data, 0, &whole) &&
      zd_store_whole(v->type->id, v->data, a->rows->size, whole)) {
    a->column++;
    return DuckDBSuccess;
  }
  duckdb_state state = zd_rows_give(a);
  return zd_append_cell(a, what, data, length) == DuckDBSuccess ? state : DuckDBError;
}

static inline duckdb_state zd_append_text(duckdb_appender a, duckdb_type type, int what,
                                          const char *text, idx_t length) {
  duckdb_vector v = zd_rows_next(a);
  if (v && v->type->id == type && (text || !length) && length <= UINT32_MAX) {
    duckdb_string_t *slot = (duckdb_string_t *)v->data + a->rows->size;
    slot->value.inlined.length = 0;
    duckdb_vector_assign_string_element_len(v, a->rows->size, text, length);
    if (slot->value.inlined.length == length) {
      a->column++;
      return DuckDBSuccess;
    }
  }
  return zd_append_other(a, type, what, text, length);
}

/* ---- the API ---- */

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

static inline const char *duckdb_appender_error(duckdb_appender a) {
  return zd_error(a, ZD_APPENDER);
}

/* Add the rows that wait, then let DuckDB do WHAT. */
static inline duckdb_state zd_append_then(duckdb_appender a, int what) {
  duckdb_state state = a && a->column ? zd_rows_give(a) : zd_rows_append(a);
  return zd_append_state(a, what, 0) == DuckDBSuccess ? state : DuckDBError;
}

static inline duckdb_state duckdb_appender_flush(duckdb_appender a) {
  return zd_append_then(a, ZD_APPENDER_FLUSH);
}

static inline duckdb_state duckdb_appender_close(duckdb_appender a) {
  return zd_append_then(a, ZD_APPENDER_CLOSE);
}

static inline duckdb_state duckdb_appender_destroy(duckdb_appender *a) {
  duckdb_state state = a ? zd_rows_give(*a) : DuckDBSuccess;
  return zd_close(a, ZD_APPENDER) == DuckDBSuccess ? state : DuckDBError;
}

static inline duckdb_state duckdb_appender_add_column(duckdb_appender a,
                                                      const char *name) {
  duckdb_state state = zd_rows_give(a);
  return zd_append_state(a, ZD_APPENDER_ADD_COLUMN, ZSQL_ADDRESS(name)) == DuckDBSuccess
             ? state
             : DuckDBError;
}

static inline duckdb_state duckdb_appender_clear_columns(duckdb_appender a) {
  duckdb_state state = zd_rows_give(a);
  return zd_append_state(a, ZD_APPENDER_CLEAR_COLUMNS, 0) == DuckDBSuccess
             ? state
             : DuckDBError;
}

static inline duckdb_state duckdb_appender_begin_row(duckdb_appender a) {
  return a && a->rows ? DuckDBSuccess : zd_append_state(a, ZD_APPENDER_BEGIN_ROW, 0);
}

static inline duckdb_state duckdb_appender_end_row(duckdb_appender a) {
  if (a && a->rows && a->column == a->rows->count) {
    a->column = 0;
    return ++a->rows->size < duckdb_vector_size() ? DuckDBSuccess : zd_rows_append(a);
  }
  duckdb_state state = zd_rows_give(a);
  return zd_append_state(a, ZD_APPENDER_END_ROW, 0) == DuckDBSuccess ? state
                                                                     : DuckDBError;
}

static inline duckdb_state duckdb_append_default(duckdb_appender a) {
  duckdb_state state = zd_rows_give(a);
  return zd_append_state(a, ZD_APPENDER_DEFAULT, 0) == DuckDBSuccess ? state
                                                                     : DuckDBError;
}

static inline duckdb_state duckdb_append_default_to_chunk(duckdb_appender a,
                                                          duckdb_data_chunk chunk,
                                                          idx_t col, idx_t row) {
  int64_t at[ZD_SLOTS] = {ZSQL_ADDRESS(a), ZD_APPENDER_DEFAULT_TO_CHUNK,
                          ZSQL_ADDRESS(chunk), (int64_t)col, (int64_t)row};
  return zd_state(ZD_OP_APPENDER, at);
}

/* DuckDB adds these rows before the ones that wait in its appender too. */
static inline duckdb_state duckdb_append_data_chunk(duckdb_appender a,
                                                    duckdb_data_chunk chunk) {
  return zd_append_state(a, ZD_APPENDER_CHUNK, ZSQL_ADDRESS(chunk));
}

#define ZD_APPEND(name, T, tag)                                                        \
  static inline duckdb_state duckdb_append_##name(duckdb_appender a, T value) {        \
    duckdb_vector v = zd_rows_next(a);                                                 \
    if (v && v->type->id == DUCKDB_TYPE_##tag) {                                       \
      ((T *)v->data)[a->rows->size] = value;                                           \
      a->column++;                                                                     \
      return DuckDBSuccess;                                                            \
    }                                                                                  \
    return zd_append_other(a, DUCKDB_TYPE_##tag, ZD_APPEND_##name, &value, 0);         \
  }
ZD_APPEND_TYPES(ZD_APPEND)
#undef ZD_APPEND

static inline duckdb_state duckdb_append_null(duckdb_appender a) {
  duckdb_vector v = zd_rows_next(a);
  if (v) {
    duckdb_vector_ensure_validity_writable(v);
    if (v->validity) {
      duckdb_validity_set_row_invalid(v->validity, a->rows->size);
      a->column++;
      return DuckDBSuccess;
    }
  }
  return zd_append_other(a, DUCKDB_TYPE_INVALID, ZD_APPEND_NULL, NULL, 0);
}

static inline duckdb_state duckdb_append_varchar(duckdb_appender a, const char *text) {
  return text ? zd_append_text(a, DUCKDB_TYPE_VARCHAR, ZD_APPEND_TEXT, text,
                               strlen(text))
              : zd_append_other(a, DUCKDB_TYPE_VARCHAR, ZD_APPEND_TEXT, text, 0);
}

static inline duckdb_state
duckdb_append_varchar_length(duckdb_appender a, const char *text, idx_t length) {
  return zd_append_text(a, DUCKDB_TYPE_VARCHAR, ZD_APPEND_TEXT_LENGTH, text, length);
}

static inline duckdb_state duckdb_append_blob(duckdb_appender a, const void *data,
                                              idx_t length) {
  return zd_append_text(a, DUCKDB_TYPE_BLOB, ZD_APPEND_BLOB, data, length);
}

static inline duckdb_state duckdb_append_value(duckdb_appender a, duckdb_value value) {
  return zd_append_other(a, DUCKDB_TYPE_INVALID, ZD_APPEND_VALUE, value, 0);
}
#endif
