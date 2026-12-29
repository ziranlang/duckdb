/* The Arrow C data interface between DuckDB and records in an image. */
struct ArrowSchema {
  const char *format, *name, *metadata;
  int64_t flags, n_children;
  struct ArrowSchema **children, *dictionary;
  void (*release)(struct ArrowSchema *);
  void *private_data;
};

struct ArrowArray {
  int64_t length, null_count, offset, n_buffers, n_children;
  const void **buffers;
  struct ArrowArray **children, *dictionary;
  void (*release)(struct ArrowArray *);
  void *private_data;
};

struct ArrowArrayStream {
  int (*get_schema)(struct ArrowArrayStream *, struct ArrowSchema *);
  int (*get_next)(struct ArrowArrayStream *, struct ArrowArray *);
  const char *(*get_last_error)(struct ArrowArrayStream *);
  void (*release)(struct ArrowArrayStream *);
  void *private_data;
};

typedef struct ArrowSchema Schema;
typedef struct ArrowArray Array;

/* A stream of the program that DuckDB reads. The database keeps it until the end,
 * because views refer to it. */
struct ArrowProxy {
  struct ArrowArrayStream stream;
  int number;
  EngineCall *call;
  Schema **schemas;
  size_t count;
  char *error;
  ArrowProxy *next;
};

enum { ARROW_CHILDREN = UINT16_MAX, ARROW_BUFFERS = 3 };

static _Noreturn void arrow_refuse(void) {
  engine_throw("DuckDB cannot exchange this Arrow data with a ZX program");
}

/* ---- formats ---- */

/* The bytes of buffer I for ROWS rows, whose earlier buffers are in BUFFERS. */
static uint64_t arrow_size(const char *f, int64_t i, uint64_t rows,
                           const void *const *buffers) {
  uint64_t bits = 0;
  bool text = *f == 'u' || *f == 'z', large = *f == 'U' || *f == 'Z';
  if (f[0] == '+' && f[1] == 'u') {
    return i == 0 ? rows : f[2] == 'd' && i == 1 ? rows * 4 : 0;
  }
  if (*f == 'n') {
    return 0;
  }
  if (i == 0) {
    return (rows + 7) / 8;
  }
  if (i == 2) {
    int32_t end = 0;
    int64_t wide = 0;
    if ((!text && !large) || !buffers[1]) {
      return 0;
    }
    if (text) {
      memcpy(&end, (const char *)buffers[1] + rows * 4, sizeof end);
      wide = end;
    } else {
      memcpy(&wide, (const char *)buffers[1] + rows * 8, sizeof wide);
    }
    return wide > 0 ? (uint64_t)wide : 0;
  }
  switch (*f) {
  case 'b':
    return (rows + 7) / 8;
  case 'c':
  case 'C':
    return rows;
  case 's':
  case 'S':
    return rows * 2;
  case 'i':
  case 'I':
  case 'f':
    return rows * 4;
  case 'l':
  case 'L':
  case 'g':
    return rows * 8;
  case 'u':
  case 'z':
    return (rows + 1) * 4;
  case 'U':
  case 'Z':
    return (rows + 1) * 8;
  case 'w':
    return f[1] == ':' ? rows * strtoul(f + 2, NULL, 10) : 0;
  case 'd':
    bits = 128;
    if (strchr(f, ',') && strchr(strchr(f, ',') + 1, ',')) {
      bits = strtoul(strchr(strchr(f, ',') + 1, ',') + 1, NULL, 10);
    }
    return rows * (bits / 8);
  case 't':
    return rows * (f[1] == 'i' ? (f[2] == 'M'   ? 4
                                  : f[2] == 'D' ? 8
                                                : 16)
                   : (f[1] == 'd' && f[2] == 'D') ||
                           (f[1] == 't' && (f[2] == 's' || f[2] == 'm'))
                       ? 4
                       : 8);
  case '+':
    return f[1] == 'l' || f[1] == 'm' ? (rows + 1) * 4
           : f[1] == 'L'              ? (rows + 1) * 8
                                      : 0;
  }
  return 0;
}

/* The number of buffers of a format, or -1 for a layout that is not supported here. */
static int arrow_buffers(const char *f) {
  if (*f == '+') {
    return f[1] == 'l' || f[1] == 'L' || f[1] == 'm' ? 2
           : f[1] == 's' || f[1] == 'w'              ? 1
           : f[1] == 'u'                             ? 1 + (f[2] == 'd')
                                                     : -1;
  }
  return *f == 'n'                            ? 0
         : *f && strchr("uUzZ", *f)           ? 3
         : *f && strchr("bcCsSiIlLfgwdt", *f) ? 2
                                              : -1;
}

/* The width of the offsets of lists and text, or zero. */
static int arrow_offsets(const char *f) {
  char kind = *f == '+' ? f[1] : *f;
  return *f == '+'                    ? (kind == 'l' || kind == 'm' ? 4
                                         : kind == 'L'              ? 8
                                                                    : 0)
         : kind == 'u' || kind == 'z' ? 4
         : kind == 'U' || kind == 'Z' ? 8
                                      : 0;
}

/* ---- native trees ---- */

static void schema_free(Schema *s) {
  if (s) {
    for (int64_t i = 0; s->children && i < s->n_children; ++i) {
      schema_free(s->children[i]);
    }
    schema_free(s->dictionary);
    free(s->children);
    free((void *)s->format);
    free((void *)s->name);
    free(s);
  }
}

static void array_free(Array *a) {
  if (a) {
    for (int64_t i = 0; a->children && i < a->n_children; ++i) {
      array_free(a->children[i]);
    }
    for (int64_t i = 0; a->buffers && i < a->n_buffers; ++i) {
      free((void *)a->buffers[i]);
    }
    array_free(a->dictionary);
    free(a->children);
    free(a->buffers);
    free(a);
  }
}

static char *arrow_text(const char *text) {
  size_t size = strlen(text) + 1;
  char *copy = malloc(size);
  if (copy) {
    memcpy(copy, text, size);
  }
  return copy;
}

/* ---- from the program to DuckDB ---- */

static Schema *schema_out(int64_t address, int depth) {
  record_depth(depth);
  ZdArrowSchema g;
  record_read(address, &g, sizeof g);
  const char *format = engine_view((int64_t)g.format);
  if (!format || arrow_buffers(format) < 0 || g.child_count < 0 ||
      g.child_count > ARROW_CHILDREN) {
    arrow_refuse();
  }
  Schema *s = calloc(1, sizeof *s);
  if (!s) {
    engine_throw("DuckDB is out of memory");
  }
  const char *name = engine_view((int64_t)g.name);
  s->flags = g.flags;
  s->format = arrow_text(format);
  s->name = arrow_text(name ? name : "");
  s->children = calloc((size_t)g.child_count + 1, sizeof *s->children);
  if (s->children) {
    s->n_children = g.child_count;
  }
  for (int64_t i = 0; i < s->n_children; ++i) {
    s->children[i] =
        schema_out(engine_pointer_at((int64_t)g.children + i * 8), depth + 1);
  }
  s->dictionary = g.dictionary ? schema_out((int64_t)g.dictionary, depth + 1) : NULL;
  return s;
}

/* Offsets must rise within SIZE items. */
static void offsets_check(const void *data, uint64_t rows, int width, uint64_t size) {
  int64_t last = 0;
  for (uint64_t i = 0; data && i <= rows; ++i) {
    int64_t now = width == 8 ? ((const int64_t *)data)[i] : ((const int32_t *)data)[i];
    if (now < last || (uint64_t)now > size) {
      arrow_refuse();
    }
    last = now;
  }
}

static Array *array_out(int64_t address, const Schema *s, int depth) {
  record_depth(depth);
  ZdArrowArray g;
  record_read(address, &g, sizeof g);
  int buffers = arrow_buffers(s->format);
  if (g.length < 0 || g.offset < 0 || g.length > INT32_MAX || g.offset > INT32_MAX ||
      g.child_count != s->n_children || g.buffer_count != buffers ||
      !g.dictionary != !s->dictionary) {
    arrow_refuse();
  }
  uint64_t rows = (uint64_t)(g.length + g.offset);
  int offsets = arrow_offsets(s->format);
  Array *a = calloc(1, sizeof *a);
  if (a) {
    a->buffers = calloc(ARROW_BUFFERS, sizeof *a->buffers);
    a->children = calloc((size_t)g.child_count + 1, sizeof *a->children);
  }
  if (!a || !a->buffers || !a->children) {
    engine_throw("DuckDB is out of memory");
  }
  a->length = g.length;
  a->null_count = g.null_count;
  a->offset = g.offset;
  a->n_buffers = buffers;
  a->n_children = g.child_count;
  for (int64_t i = 0; i < buffers; ++i) {
    uint64_t size = arrow_size(s->format, i, rows, a->buffers);
    int64_t from = engine_pointer_at((int64_t)g.buffers + i * 8);
    if (from) {
      void *to = calloc(1, (size_t)size + 8);
      a->buffers[i] = to;
      if (!to) {
        engine_throw("DuckDB is out of memory");
      }
      memcpy(to, engine_bytes(from, size), (size_t)size);
    } else if (i && rows && size) {
      arrow_refuse();
    }
    if (i == 1 && offsets) {
      offsets_check(a->buffers[1], rows, offsets, INT32_MAX);
    }
  }
  for (int64_t i = 0; i < a->n_children; ++i) {
    Array *child = a->children[i] = array_out(
        engine_pointer_at((int64_t)g.children + i * 8), s->children[i], depth + 1);
    uint64_t items = (uint64_t)child->length;
    if (offsets) {
      offsets_check(a->buffers[1], rows, offsets, items);
    } else if (s->format[1] == 'w'   ? rows * strtoul(s->format + 3, NULL, 10) > items
               : s->format[1] == 's' ? rows > items
                                     : false) {
      arrow_refuse();
    }
  }
  if (s->format[0] == '+' && s->format[1] == 'u') {
    const int8_t *tags = a->buffers[0];
    const int32_t *at = s->format[2] == 'd' ? a->buffers[1] : NULL;
    for (uint64_t i = 0; tags && i < rows; ++i) {
      if (tags[i] < 0 || tags[i] >= a->n_children ||
          (at ? at[i] < 0 || at[i] >= a->children[tags[i]]->length
              : (int64_t)i >= a->children[tags[i]]->length)) {
        arrow_refuse();
      }
    }
  }
  if (s->dictionary) {
    a->dictionary = array_out((int64_t)g.dictionary, s->dictionary, depth + 1);
    size_t width = (size_t)arrow_size(s->format, 1, 1, a->buffers);
    for (uint64_t i = 0; i < rows; ++i) {
      uint64_t index = 0;
      memcpy(&index, (const char *)a->buffers[1] + i * width, width);
      if (index >= (uint64_t)a->dictionary->length &&
          (!a->buffers[0] || ((const uint8_t *)a->buffers[0])[i / 8] >> (i % 8) & 1)) {
        arrow_refuse();
      }
    }
  }
  return a;
}

/* ---- from DuckDB to the program ---- */

static void schema_in(const Schema *s, int64_t address) {
  ZdArrowSchema g = {.flags = s->flags, .child_count = s->n_children};
  g.format = engine_copy_text(s->format);
  g.name = engine_copy_text(s->name);
  g.children = record_pointers((uint64_t)s->n_children);
  for (int64_t i = 0; i < s->n_children; ++i) {
    uint32_t child = record_alloc(sizeof g);
    schema_in(s->children[i], child);
    engine_store_pointer((int64_t)g.children + i * 8, child);
  }
  if (s->dictionary) {
    g.dictionary = record_alloc(sizeof g);
    schema_in(s->dictionary, (int64_t)g.dictionary);
  }
  engine_store(address, &g, sizeof g);
}

static void array_in(const Array *a, const Schema *s, int64_t address) {
  int buffers = arrow_buffers(s->format);
  if (buffers < 0 || a->n_children != s->n_children || a->n_buffers < buffers) {
    arrow_refuse();
  }
  ZdArrowArray g = {.length = a->length,
                    .null_count = a->null_count,
                    .offset = a->offset,
                    .buffer_count = buffers,
                    .child_count = a->n_children};
  uint64_t rows = (uint64_t)(a->length + a->offset);
  g.buffers = record_pointers((uint64_t)buffers);
  for (int64_t i = 0; i < buffers; ++i) {
    uint64_t size = a->buffers[i] ? arrow_size(s->format, i, rows, a->buffers) : 0;
    if (a->buffers[i]) {
      vector_size(size, 1);
      uint32_t to = record_alloc(size);
      engine_store(to, a->buffers[i], (size_t)size);
      engine_store_pointer((int64_t)g.buffers + i * 8, to);
    }
  }
  g.children = record_pointers((uint64_t)a->n_children);
  for (int64_t i = 0; i < a->n_children; ++i) {
    uint32_t child = record_alloc(sizeof g);
    array_in(a->children[i], s->children[i], child);
    engine_store_pointer((int64_t)g.children + i * 8, child);
  }
  if (a->dictionary && s->dictionary) {
    g.dictionary = record_alloc(sizeof g);
    array_in(a->dictionary, s->dictionary, (int64_t)g.dictionary);
  }
  engine_store(address, &g, sizeof g);
}

/* ---- formats of types ---- */

/* The schema that DuckDB's default settings give a column. T ends here. */
static Schema *schema_of(duckdb_logical_type t) {
  static const char *const formats[] = {[DUCKDB_TYPE_BOOLEAN] = "b",
                                        [DUCKDB_TYPE_TINYINT] = "c",
                                        [DUCKDB_TYPE_SMALLINT] = "s",
                                        [DUCKDB_TYPE_INTEGER] = "i",
                                        [DUCKDB_TYPE_BIGINT] = "l",
                                        [DUCKDB_TYPE_UTINYINT] = "C",
                                        [DUCKDB_TYPE_USMALLINT] = "S",
                                        [DUCKDB_TYPE_UINTEGER] = "I",
                                        [DUCKDB_TYPE_UBIGINT] = "L",
                                        [DUCKDB_TYPE_FLOAT] = "f",
                                        [DUCKDB_TYPE_DOUBLE] = "g",
                                        [DUCKDB_TYPE_TIMESTAMP] = "tsu:",
                                        [DUCKDB_TYPE_DATE] = "tdD",
                                        [DUCKDB_TYPE_TIME] = "ttu",
                                        [DUCKDB_TYPE_INTERVAL] = "tin",
                                        [DUCKDB_TYPE_HUGEINT] = "d:38,0",
                                        [DUCKDB_TYPE_VARCHAR] = "u",
                                        [DUCKDB_TYPE_BLOB] = "z",
                                        [DUCKDB_TYPE_TIMESTAMP_S] = "tss:",
                                        [DUCKDB_TYPE_TIMESTAMP_MS] = "tsm:",
                                        [DUCKDB_TYPE_TIMESTAMP_NS] = "tsn:",
                                        [DUCKDB_TYPE_UUID] = "u",
                                        [DUCKDB_TYPE_BIT] = "z",
                                        [DUCKDB_TYPE_TIME_TZ] = "ttu",
                                        [DUCKDB_TYPE_TIMESTAMP_TZ] = "tsu:UTC",
                                        [DUCKDB_TYPE_LIST] = "+l",
                                        [DUCKDB_TYPE_MAP] = "+m",
                                        [DUCKDB_TYPE_STRUCT] = "+s",
                                        [DUCKDB_TYPE_UNION] = "+us",
                                        [DUCKDB_TYPE_SQLNULL] = "n"};
  duckdb_type id = duckdb_get_type_id(t);
  char text[32] = "";
  if (id == DUCKDB_TYPE_ENUM) {
    size_t width = type_width(t);
    strcpy(text, width == 1 ? "C" : width == 2 ? "S" : "I");
  } else if (id == DUCKDB_TYPE_ARRAY) {
    snprintf(text, sizeof text, "+w:%u", (unsigned)duckdb_array_type_array_size(t));
  } else if (id == DUCKDB_TYPE_DECIMAL) {
    strcpy(text, "d:38,0");
  } else if ((size_t)id < sizeof formats / sizeof *formats && formats[id]) {
    strcpy(text, formats[id]);
  } else {
    arrow_refuse();
  }
  Schema *s = calloc(1, sizeof *s);
  idx_t count =
      id == DUCKDB_TYPE_UNION ? duckdb_union_type_member_count(t) : type_vectors(t);
  if (s) {
    s->format = arrow_text(text);
    s->name = arrow_text("");
    s->children = calloc((size_t)count + 1, sizeof *s->children);
  }
  if (!s || !s->children || !s->format) {
    engine_throw("DuckDB is out of memory");
  }
  s->n_children = (int64_t)count;
  for (idx_t i = 0; i < count; ++i) {
    s->children[i] =
        schema_of(id == DUCKDB_TYPE_UNION ? duckdb_union_type_member_type(t, i)
                                          : vector_child_type(t, i));
  }
  if (id == DUCKDB_TYPE_ENUM) {
    s->dictionary = schema_of(duckdb_create_logical_type(DUCKDB_TYPE_VARCHAR));
  }
  duckdb_destroy_logical_type(&t);
  return s;
}

/* ---- operations ---- */

/* at: handle, what, source, SQL. */
static void op_arrow_query(int64_t *at) {
  int64_t handle = at[0], state = DuckDBError;
  duckdb_arrow arrow = object_pointer(handle, ZD_ARROW);
  switch (at[1]) {
  case ZD_ARROW_ROWS:
    at[0] = arrow ? (int64_t)duckdb_arrow_row_count(arrow) : 0;
    return;
  case ZD_ARROW_COLUMNS:
    at[0] = arrow ? (int64_t)duckdb_arrow_column_count(arrow) : 0;
    return;
  case ZD_ARROW_CHANGED:
    at[0] = arrow ? (int64_t)duckdb_arrow_rows_changed(arrow) : 0;
    return;
  case ZD_ARROW_SQL: {
    duckdb_connection con = object_pointer(at[2], ZD_CONNECTION);
    const char *sql = engine_text(at[3]);
    if (con && sql) {
      state = duckdb_query_arrow(con, sql, &arrow);
    }
    break;
  }
  default:
    state = duckdb_execute_prepared_arrow(object_pointer(at[2], ZD_PREPARED), &arrow);
  }
  if (arrow) {
    object_put(at, handle, ZD_ARROW, arrow);
  } else {
    at[1] = 0;
  }
  at[0] = state;
}

/* Copy and release a schema of DuckDB. */
static void schema_give(Schema *s, int64_t address) {
  schema_in(s, address);
  if (s->release) {
    s->release(s);
  }
}

/* Chunk export depends on settings that no function of the C API reports. */
static void arrow_default(const Instance *i) {
  duckdb_result r = {0};
  bool ok = i && i->service &&
            duckdb_query(i->service,
                         "SELECT NOT (current_setting('arrow_large_buffer_size') OR "
                         "current_setting('arrow_lossless_conversion') OR "
                         "current_setting('arrow_output_list_view') OR "
                         "current_setting('produce_arrow_string_view'))",
                         &r) == DuckDBSuccess &&
            duckdb_value_boolean(&r, 0, 0);
  duckdb_destroy_result(&r);
  if (!ok) {
    engine_throw("duckdb_result_arrow_array needs DuckDB's default Arrow settings");
  }
}

/* at: source, what, destination record, chunk. Returns the state and whether the
 * destination was filled. */
static void op_arrow_export(int64_t *at) {
  int64_t out = at[2], what = at[1], state = DuckDBError;
  at[1] = 0;
  if (what == ZD_EXPORT_CHUNK) {
    EngineObject *o = object_at(at[0], ZD_RESULT);
    ZdChunk g = chunk_read(at[3]);
    if (!o || g.count != duckdb_column_count(o->pointer)) {
      engine_throw("The chunk does not belong to this DuckDB result");
    }
    arrow_default(o->extra);
    duckdb_data_chunk c = chunk_copy(at[3], true);
    Schema root = {.format = "+s", .n_children = (int64_t)g.count};
    root.children = calloc((size_t)g.count + 1, sizeof *root.children);
    for (idx_t i = 0; root.children && i < g.count; ++i) {
      root.children[i] = schema_of(duckdb_column_logical_type(o->pointer, i));
    }
    Array a = {0};
    duckdb_arrow_array to = (duckdb_arrow_array)&a;
    if (c && root.children) {
      duckdb_result_arrow_array(*(duckdb_result *)o->pointer, c, &to);
      array_in(&a, &root, out);
      at[1] = 1;
    }
    if (a.release) {
      a.release(&a);
    }
    duckdb_destroy_data_chunk(&c);
    for (idx_t i = 0; root.children && i < g.count; ++i) {
      schema_free(root.children[i]);
    }
    free(root.children);
    at[0] = DuckDBSuccess;
    return;
  }
  Schema s = {0};
  duckdb_arrow_schema to = (duckdb_arrow_schema)&s;
  if (what == ZD_EXPORT_PARAMETERS) {
    state = duckdb_prepared_arrow_schema(object_pointer(at[0], ZD_PREPARED), &to);
    if (state == DuckDBSuccess && out) {
      schema_give(&s, out);
      at[1] = 1;
    }
    at[0] = state;
    return;
  }
  duckdb_arrow arrow = object_pointer(at[0], ZD_ARROW);
  if (arrow) {
    state = duckdb_query_arrow_schema(arrow, &to);
  }
  if (state == DuckDBSuccess && what == ZD_EXPORT_SCHEMA) {
    schema_give(&s, out);
    at[1] = 1;
  } else if (state == DuckDBSuccess) {
    Array a = {0};
    duckdb_arrow_array array = (duckdb_arrow_array)&a;
    state = duckdb_query_arrow_array(arrow, &array);
    if (state == DuckDBSuccess && a.release) {
      array_in(&a, &s, out);
      at[1] = 1;
      a.release(&a);
    }
    s.release(&s);
  }
  at[0] = state;
}

/* ---- streams of the program ---- */

static void schema_keep(Schema *s) {
  s->release = NULL;
}

static void array_release(Array *a) {
  array_free(a->private_data);
  a->private_data = NULL;
  a->release = NULL;
}

/* DuckDB asks that a column is not released, and releases only the whole array. */
static void array_keep(Array *a) {
  a->release = NULL;
}

static void stream_keep(struct ArrowArrayStream *stream) {
  stream->release = NULL;
}

static int stream_run(struct ArrowArrayStream *stream, int event, void *out) {
  ArrowProxy *p = stream->private_data;
  EngineContext c = {.proxy = p, .arrow = out};
  int64_t at[] = {0, DuckDBError};
  return context_run(&c, p->call, event, at, 2) ? (int)at[1] : DuckDBError;
}

static int stream_schema(struct ArrowArrayStream *stream, Schema *out) {
  memset(out, 0, sizeof *out);
  return stream_run(stream, ZD_STREAM_SCHEMA, out);
}

static int stream_next(struct ArrowArrayStream *stream, Array *out) {
  memset(out, 0, sizeof *out);
  return stream_run(stream, ZD_STREAM_NEXT, out);
}

static const char *stream_error(struct ArrowArrayStream *stream) {
  ArrowProxy *p = stream->private_data;
  free(p->error);
  p->error = NULL;
  stream_run(stream, ZD_STREAM_ERROR, NULL);
  return p->error ? p->error : "The ZX program gave no Arrow error";
}

static void proxy_free(ArrowProxy *p) {
  call_free(p->call);
  for (size_t i = 0; i < p->count; ++i) {
    schema_free(p->schemas[i]);
  }
  free(p->schemas);
  free(p->error);
  free(p);
}

/* at: call, record. The callback of a stream gives its result this way. */
static void op_arrow_put(int64_t *at) {
  EngineContext *c = context_at(at[0]);
  ArrowProxy *p = c->proxy;
  if (!p) {
    engine_throw("This DuckDB callback does not read an Arrow stream");
  }
  if (c->event == ZD_STREAM_ERROR) {
    const char *text = engine_view(at[1]);
    free(p->error);
    p->error = text ? arrow_text(text) : NULL;
  } else if (c->event == ZD_STREAM_SCHEMA) {
    Schema **schemas = realloc(p->schemas, (p->count + 1) * sizeof *schemas);
    if (!schemas) {
      engine_throw("DuckDB is out of memory");
    }
    p->schemas = schemas;
    Schema *s = schemas[p->count] = schema_out(at[1], 0);
    p->count++;
    *(Schema *)c->arrow = *s;
    ((Schema *)c->arrow)->release = schema_keep;
    for (int64_t i = 0; i < s->n_children; ++i) {
      s->children[i]->release = schema_keep;
    }
  } else if (p->count) {
    Array *a = array_out(at[1], p->schemas[p->count - 1], 0), *out = c->arrow;
    *out = *a;
    out->release = array_release;
    out->private_data = a;
    for (int64_t i = 0; i < a->n_children; ++i) {
      a->children[i]->release = array_keep;
    }
  }
}

/* The C interface of DuckDB 1.2.2 always gives all columns and rows of a stream, even
 * where the scan asked for less. A materialized step makes the scan ask for all. */
static duckdb_state stream_view(duckdb_connection con, const char *name,
                                ArrowProxy *p) {
  char scan[40];
  snprintf(scan, sizeof scan, "ziran_arrow_%d", p->number);
  size_t length = strlen(name), used = 0;
  char *quoted = malloc(length * 2 + 1), *sql = malloc(length * 2 + 200);
  duckdb_state state = DuckDBError;
  if (quoted && sql &&
      duckdb_arrow_scan(con, scan, (duckdb_arrow_stream)&p->stream) == DuckDBSuccess) {
    for (size_t i = 0; i < length; ++i) {
      if (name[i] == '"') {
        quoted[used++] = '"';
      }
      quoted[used++] = name[i];
    }
    quoted[used] = 0;
    sprintf(sql,
            "CREATE OR REPLACE VIEW \"%s\" AS WITH a AS MATERIALIZED (FROM %s) FROM a",
            quoted, scan);
    state = duckdb_query(con, sql, NULL);
  }
  free(quoted);
  free(sql);
  return state;
}

/* at: connection, name of the view, registration. */
static void op_arrow_scan(int64_t *at) {
  EngineObject *con = object_at(at[0], ZD_CONNECTION);
  const char *name = engine_text(at[1]);
  EngineCall *call = call_new(at[2]);
  ArrowProxy *p = name && instance_single(con) ? calloc(1, sizeof *p) : NULL;
  if (!p) {
    call_free(call);
    at[0] = DuckDBError;
    return;
  }
  p->call = call;
  p->stream = (struct ArrowArrayStream){stream_schema, stream_next, stream_error,
                                        stream_keep, p};
  Instance *i = con->extra;
  p->next = i->streams;
  p->number = p->next ? p->next->number + 1 : 1;
  i->streams = p;
  at[0] = stream_view(con->pointer, name, p);
}
