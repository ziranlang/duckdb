#ifndef ZIRAN_DUCKDB_ARROW_H
#define ZIRAN_DUCKDB_ARROW_H

/* Results and views in the Arrow C data interface. Included by duckdb.h in a ZX image,
 * after callbacks.h. A program declares ArrowSchema, ArrowArray and ArrowArrayStream
 * itself, as with the original library, and passes their addresses in these types. */
typedef struct _duckdb_arrow {
  zd_object object;
} *duckdb_arrow;

typedef struct _duckdb_arrow_stream {
  void *internal_ptr;
} *duckdb_arrow_stream;

typedef struct _duckdb_arrow_schema {
  void *internal_ptr;
} *duckdb_arrow_schema;

typedef struct _duckdb_arrow_array {
  void *internal_ptr;
} *duckdb_arrow_array;

struct zd_arrow_schema {
  const char *format, *name, *metadata;
  int64_t flags, count;
  struct zd_arrow_schema **children, *dictionary;
  void (*release)(struct zd_arrow_schema *);
  void *data;
};

struct zd_arrow_array {
  int64_t length, null_count, offset, buffer_count, count;
  const void **buffers;
  struct zd_arrow_array **children, *dictionary;
  void (*release)(struct zd_arrow_array *);
  void *data;
};

struct zd_arrow_stream {
  int (*get_schema)(struct zd_arrow_stream *, struct zd_arrow_schema *);
  int (*get_next)(struct zd_arrow_stream *, struct zd_arrow_array *);
  const char *(*get_last_error)(struct zd_arrow_stream *);
  void (*release)(struct zd_arrow_stream *);
  void *data;
};

typedef char
    zd_layout_arrow[sizeof(struct zd_arrow_schema) == sizeof(ZdArrowSchema) &&
                            sizeof(struct zd_arrow_array) == sizeof(ZdArrowArray)
                        ? 1
                        : -1];

/* ---- records that the provider allocated ---- */

static void zd_schema_release(struct zd_arrow_schema *s) {
  for (int64_t i = 0; i < s->count; i++) {
    if (s->children[i]->release) {
      s->children[i]->release(s->children[i]);
    }
    free(s->children[i]);
  }
  if (s->dictionary && s->dictionary->release) {
    s->dictionary->release(s->dictionary);
  }
  free(s->dictionary);
  free(s->children);
  free((void *)s->format);
  free((void *)s->name);
  s->release = NULL;
}

static inline void zd_schema_own(struct zd_arrow_schema *s) {
  s->release = zd_schema_release;
  for (int64_t i = 0; i < s->count; i++) {
    zd_schema_own(s->children[i]);
  }
  if (s->dictionary) {
    zd_schema_own(s->dictionary);
  }
}

static void zd_array_release(struct zd_arrow_array *a) {
  for (int64_t i = 0; i < a->count; i++) {
    if (a->children[i]->release) {
      a->children[i]->release(a->children[i]);
    }
    free(a->children[i]);
  }
  if (a->dictionary && a->dictionary->release) {
    a->dictionary->release(a->dictionary);
  }
  for (int64_t i = 0; i < a->buffer_count; i++) {
    free((void *)a->buffers[i]);
  }
  free(a->dictionary);
  free(a->children);
  free(a->buffers);
  a->release = NULL;
}

static inline void zd_array_own(struct zd_arrow_array *a) {
  a->release = zd_array_release;
  for (int64_t i = 0; i < a->count; i++) {
    zd_array_own(a->children[i]);
  }
  if (a->dictionary) {
    zd_array_own(a->dictionary);
  }
}

/* ---- queries ---- */

static inline duckdb_state duckdb_query_arrow(duckdb_connection con, const char *sql,
                                              duckdb_arrow *out) {
  int64_t at[ZD_SLOTS] = {0, ZD_ARROW_SQL, ZSQL_ADDRESS(con), ZSQL_ADDRESS(sql)};
  return zd_create(ZD_OP_ARROW_QUERY, at, sizeof(struct _duckdb_arrow), out)
             ? DuckDBError
             : DuckDBSuccess;
}

static inline duckdb_state duckdb_execute_prepared_arrow(duckdb_prepared_statement s,
                                                         duckdb_arrow *out) {
  int64_t at[ZD_SLOTS] = {0, ZD_ARROW_PREPARED, ZSQL_ADDRESS(s)};
  return zd_create(ZD_OP_ARROW_QUERY, at, sizeof(struct _duckdb_arrow), out)
             ? DuckDBError
             : DuckDBSuccess;
}

static inline idx_t zd_arrow_count(duckdb_arrow result, int what) {
  int64_t at[ZD_SLOTS] = {ZSQL_ADDRESS(result), what};
  return (idx_t)zd_engine(ZD_OP_ARROW_QUERY, at);
}

static inline idx_t duckdb_arrow_row_count(duckdb_arrow result) {
  return zd_arrow_count(result, ZD_ARROW_ROWS);
}

static inline idx_t duckdb_arrow_column_count(duckdb_arrow result) {
  return zd_arrow_count(result, ZD_ARROW_COLUMNS);
}

static inline idx_t duckdb_arrow_rows_changed(duckdb_arrow result) {
  return zd_arrow_count(result, ZD_ARROW_CHANGED);
}

static inline const char *duckdb_query_arrow_error(duckdb_arrow result) {
  return zd_error(result, ZD_ARROW);
}

static inline void duckdb_destroy_arrow(duckdb_arrow *result) {
  zd_close(result, ZD_ARROW);
}

/* The record at OUT is filled in place, as with the original library. */
static inline duckdb_state zd_export_schema(void *source, int what,
                                            duckdb_arrow_schema *out) {
  if (!out) {
    return DuckDBSuccess;
  }
  struct zd_arrow_schema *s = (struct zd_arrow_schema *)*out;
  if (!s) {
    return DuckDBError;
  }
  int64_t at[ZD_SLOTS] = {ZSQL_ADDRESS(source), what, ZSQL_ADDRESS(s)};
  duckdb_state state = zd_state(ZD_OP_ARROW_EXPORT, at);
  if (at[1]) {
    zd_schema_own(s);
  }
  return state;
}

static inline duckdb_state duckdb_query_arrow_schema(duckdb_arrow result,
                                                     duckdb_arrow_schema *out) {
  return zd_export_schema(result, ZD_EXPORT_SCHEMA, out);
}

static inline duckdb_state duckdb_prepared_arrow_schema(duckdb_prepared_statement s,
                                                        duckdb_arrow_schema *out) {
  struct zd_arrow_schema *old = out ? (struct zd_arrow_schema *)*out : NULL;
  if (old && old->release) {
    old->release(old);
  }
  return zd_export_schema(s, ZD_EXPORT_PARAMETERS, out);
}

static inline duckdb_state zd_export_array(void *source, int what,
                                           duckdb_data_chunk chunk,
                                           duckdb_arrow_array *out) {
  struct zd_arrow_array *a = out ? (struct zd_arrow_array *)*out : NULL;
  if (!a) {
    return out ? DuckDBError : DuckDBSuccess;
  }
  int64_t at[ZD_SLOTS] = {ZSQL_ADDRESS(source), what, ZSQL_ADDRESS(a),
                          ZSQL_ADDRESS(chunk)};
  duckdb_state state = zd_state(ZD_OP_ARROW_EXPORT, at);
  if (at[1]) {
    zd_array_own(a);
  }
  return state;
}

/* The next rows, or an unchanged record at the end. */
static inline duckdb_state duckdb_query_arrow_array(duckdb_arrow result,
                                                    duckdb_arrow_array *out) {
  return zd_export_array(result, ZD_EXPORT_ARRAY, NULL, out);
}

static inline void duckdb_result_arrow_array(duckdb_result result,
                                             duckdb_data_chunk chunk,
                                             duckdb_arrow_array *out) {
  zd_result *r = zd_reader(&result);
  if (r && chunk) {
    zd_export_array(r->source.handle, ZD_EXPORT_CHUNK, chunk, out);
  }
}

/* ---- views of the program's streams ---- */

static void zd_stream_run(double address) {
  int64_t *at = ZSQL_POINTER(int64_t *, address);
  zd_call *c = ZSQL_POINTER(zd_call *, at[0]);
  struct zd_arrow_stream *stream = c->data;
  int64_t put[ZD_SLOTS] = {at[2]};
  if (at[1] == ZD_STREAM_SCHEMA) {
    struct zd_arrow_schema schema = {0};
    at[3] = stream->get_schema(stream, &schema);
    if (!at[3]) {
      put[1] = ZSQL_ADDRESS(&schema);
      zd_engine(ZD_OP_ARROW_PUT, put);
    }
  } else if (at[1] == ZD_STREAM_NEXT) {
    struct zd_arrow_array array = {0};
    at[3] = stream->get_next(stream, &array);
    if (!at[3] && array.release) {
      put[1] = ZSQL_ADDRESS(&array);
      zd_engine(ZD_OP_ARROW_PUT, put);
      array.release(&array);
    }
  } else if (at[1] == ZD_STREAM_ERROR) {
    put[1] = ZSQL_ADDRESS(stream->get_last_error(stream));
    zd_engine(ZD_OP_ARROW_PUT, put);
  } else {
    free(c);
  }
}

/* The stream stays with the program, which keeps it while it uses the view. */
static inline duckdb_state duckdb_arrow_scan(duckdb_connection con, const char *name,
                                             duckdb_arrow_stream arrow) {
  zd_call *c = arrow ? zd_call_new(zxv_callback(zd_stream_run), arrow, NULL) : NULL;
  if (!c) {
    return DuckDBError;
  }
  int64_t at[ZD_SLOTS] = {ZSQL_ADDRESS(con), ZSQL_ADDRESS(name), ZSQL_ADDRESS(c)};
  return zd_state(ZD_OP_ARROW_SCAN, at);
}

/* A stream of one array, which the caller keeps with its schema. */
struct zd_array_stream {
  struct zd_arrow_schema *schema;
  struct zd_arrow_array *array;
  bool done;
};

static void zd_schema_lend(struct zd_arrow_schema *s) {
  s->release = NULL;
}

static void zd_array_lend(struct zd_arrow_array *a) {
  a->release = NULL;
}

static int zd_stream_schema(struct zd_arrow_stream *stream,
                            struct zd_arrow_schema *out) {
  struct zd_array_stream *own = stream->data;
  if (!own->schema) {
    return DuckDBError;
  }
  *out = *own->schema;
  out->release = zd_schema_lend;
  return DuckDBSuccess;
}

static int zd_stream_next(struct zd_arrow_stream *stream, struct zd_arrow_array *out) {
  struct zd_array_stream *own = stream->data;
  *out = *own->array;
  out->release = own->done ? NULL : zd_array_lend;
  own->done = true;
  return DuckDBSuccess;
}

static const char *zd_stream_error(struct zd_arrow_stream *stream) {
  (void)stream;
  return NULL;
}

static void zd_stream_release(struct zd_arrow_stream *stream) {
  free(stream->data);
  stream->data = NULL;
  stream->release = NULL;
}

static inline duckdb_state duckdb_arrow_array_scan(duckdb_connection con,
                                                   const char *name,
                                                   duckdb_arrow_schema schema,
                                                   duckdb_arrow_array array,
                                                   duckdb_arrow_stream *out) {
  struct zd_arrow_stream *stream = calloc(1, sizeof(struct zd_arrow_stream));
  struct zd_array_stream *own = calloc(1, sizeof(struct zd_array_stream));
  if (!stream || !own) {
    free(stream);
    free(own);
    return DuckDBError;
  }
  own->schema = (struct zd_arrow_schema *)schema;
  own->array = (struct zd_arrow_array *)array;
  stream->get_schema = zd_stream_schema;
  stream->get_next = zd_stream_next;
  stream->get_last_error = zd_stream_error;
  stream->release = zd_stream_release;
  stream->data = own;
  *out = (duckdb_arrow_stream)stream;
  return duckdb_arrow_scan(con, name, *out);
}

static inline void duckdb_destroy_arrow_stream(duckdb_arrow_stream *arrow) {
  struct zd_arrow_stream *stream = arrow ? (struct zd_arrow_stream *)*arrow : NULL;
  if (stream) {
    if (stream->release) {
      stream->release(stream);
    }
    free(stream);
    *arrow = NULL;
  }
}

#endif
