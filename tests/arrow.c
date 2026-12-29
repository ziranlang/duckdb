/* Results and views in the Arrow C data interface. */
#include "show.h"

typedef struct ArrowSchema {
  const char *format, *name, *metadata;
  int64_t flags, n_children;
  struct ArrowSchema **children, *dictionary;
  void (*release)(struct ArrowSchema *);
  void *private_data;
} ArrowSchema;

typedef struct ArrowArray {
  int64_t length, null_count, offset, n_buffers, n_children;
  const void **buffers;
  struct ArrowArray **children, *dictionary;
  void (*release)(struct ArrowArray *);
  void *private_data;
} ArrowArray;

typedef struct ArrowArrayStream {
  int (*get_schema)(struct ArrowArrayStream *, ArrowSchema *);
  int (*get_next)(struct ArrowArrayStream *, ArrowArray *);
  const char *(*get_last_error)(struct ArrowArrayStream *);
  void (*release)(struct ArrowArrayStream *);
  void *private_data;
} ArrowArrayStream;

static void show_schema(const ArrowSchema *s, int depth) {
  printf("%*s%s \"%s\" flags %d children %d%s\n", depth * 2, "", s->format,
         s->name ? s->name : "", (int)s->flags, (int)s->n_children,
         s->dictionary ? " dictionary" : "");
  for (int64_t i = 0; i < s->n_children; i++) {
    show_schema(s->children[i], depth + 1);
  }
  if (s->dictionary) {
    show_schema(s->dictionary, depth + 1);
  }
}

static int present(const ArrowArray *a, int64_t row) {
  const uint8_t *valid = a->buffers[0];
  row += a->offset;
  return !valid || (valid[row / 8] >> (row % 8) & 1);
}

static void show_item(const ArrowSchema *s, const ArrowArray *a, int64_t row) {
  if (!present(a, row)) {
    printf("null");
    return;
  }
  const void *data = a->n_buffers > 1 ? a->buffers[1] : NULL;
  int64_t at = row + a->offset;
  if (s->dictionary) {
    at = s->format[0] == 'C' ? ((const uint8_t *)data)[at]
                             : (int64_t)((const uint32_t *)data)[at];
    show_item(s->dictionary, a->dictionary, at);
  } else if (!strcmp(s->format, "+s")) {
    printf("{");
    for (int64_t i = 0; i < s->n_children; i++) {
      printf("%s%s:", i ? "," : "", s->children[i]->name);
      show_item(s->children[i], a->children[i], at);
    }
    printf("}");
  } else if (!strcmp(s->format, "+l") || !strcmp(s->format, "+m")) {
    const int32_t *offsets = data;
    printf("[");
    for (int32_t i = offsets[at]; i < offsets[at + 1]; i++) {
      printf(i > offsets[at] ? "," : "");
      show_item(s->children[0], a->children[0], i);
    }
    printf("]");
  } else if (!strncmp(s->format, "+w:", 3)) {
    int size = atoi(s->format + 3);
    printf("(");
    for (int i = 0; i < size; i++) {
      printf(i ? "," : "");
      show_item(s->children[0], a->children[0], at * size + i);
    }
    printf(")");
  } else if (s->format[0] == 'u' || s->format[0] == 'z') {
    const int32_t *offsets = data;
    show_text((const char *)a->buffers[2] + offsets[at],
              (idx_t)(offsets[at + 1] - offsets[at]), s->format[0] == 'z');
  } else if (s->format[0] == 'b') {
    printf("%d", ((const uint8_t *)data)[at / 8] >> (at % 8) & 1);
  } else if (s->format[0] == 'i' || !strcmp(s->format, "tdD")) {
    printf("%d", (int)((const int32_t *)data)[at]);
  } else if (s->format[0] == 'g') {
    printf("%.3f", ((const double *)data)[at]);
  } else if (s->format[0] == 'd') {
    const uint64_t *words = (const uint64_t *)data + at * 2;
    printf("%016llx%016llx", (unsigned long long)words[1],
           (unsigned long long)words[0]);
  } else {
    printf("%lld", (long long)((const int64_t *)data)[at]);
  }
}

static void show_array(const ArrowSchema *s, const ArrowArray *a) {
  printf("array of %d rows, %d columns\n", (int)a->length, (int)a->n_children);
  for (int64_t row = 0; row < a->length && row < 5; row++) {
    printf("  ");
    show_item(s, a, row);
    printf("\n");
  }
}

static void show_arrow(duckdb_arrow result) {
  ArrowSchema schema = {0}, *s = &schema;
  printf("rows %d columns %d changed %d error \"%s\"\n",
         (int)duckdb_arrow_row_count(result), (int)duckdb_arrow_column_count(result),
         (int)duckdb_arrow_rows_changed(result), duckdb_query_arrow_error(result));
  CHECK(duckdb_query_arrow_schema(result, (duckdb_arrow_schema *)&s));
  show_schema(s, 0);
  for (;;) {
    ArrowArray array = {0}, *a = &array;
    CHECK(duckdb_query_arrow_array(result, (duckdb_arrow_array *)&a));
    if (!array.release) {
      break;
    }
    show_array(s, a);
    array.release(&array);
    printf("released %d\n", array.release == NULL);
  }
  schema.release(&schema);
}

static void queries(duckdb_connection con) {
  duckdb_arrow result = NULL;
  CHECK(duckdb_query_arrow(
      con,
      "SELECT i AS id, 'name ' || i AS name, CASE WHEN i % 2 = 0 THEN i * 1.5::DOUBLE "
      "END "
      "AS half, i % 3 = 0 AS third, i::HUGEINT AS huge, (i / 4)::DECIMAL(9, 2) AS "
      "money, DATE '2024-01-01' + i::INTEGER AS day, ('x' || i)::BLOB AS bytes, "
      "i::INTEGER "
      "AS small FROM range(3000) t(i)",
      &result));
  show_arrow(result);
  duckdb_destroy_arrow(&result);
  printf("destroyed %d\n", result == NULL);
  CHECK(duckdb_query_arrow(
      con,
      "SELECT [i, NULL, i + 1] AS list, {'a': i, 'b': 'text ' || i} AS pair, "
      "[i, i * 2]::BIGINT[2] AS two, MAP {'k': i} AS map, 'b'::ENUM('a', 'b') AS e, "
      "[[i], []] AS lists FROM range(3) t(i)",
      &result));
  show_arrow(result);
  duckdb_destroy_arrow(&result);
  CHECK(duckdb_query_arrow(con, "CREATE TABLE t AS SELECT 1 AS x", &result));
  duckdb_destroy_arrow(&result);
  CHECK(duckdb_query_arrow(con, "INSERT INTO t VALUES (2), (3)", &result));
  printf("changed %d\n", (int)duckdb_arrow_rows_changed(result));
  duckdb_destroy_arrow(&result);
  printf("bad %d", (int)duckdb_query_arrow(con, "FROM nowhere", &result));
  printf(": %.60s\n", duckdb_query_arrow_error(result));
  duckdb_destroy_arrow(&result);
}

static void prepared(duckdb_connection con) {
  duckdb_prepared_statement s = NULL;
  duckdb_arrow result = NULL;
  ArrowSchema schema = {0}, *p = &schema;
  CHECK(
      duckdb_prepare(con, "SELECT x + $1::INTEGER AS y, $2::VARCHAR AS z FROM t", &s));
  CHECK(duckdb_prepared_arrow_schema(s, (duckdb_arrow_schema *)&p));
  show_schema(p, 0);
  schema.release(&schema);
  CHECK(duckdb_bind_int32(s, 1, 100));
  CHECK(duckdb_bind_varchar(s, 2, "bound"));
  CHECK(duckdb_execute_prepared_arrow(s, &result));
  show_arrow(result);
  duckdb_destroy_arrow(&result);
  duckdb_destroy_prepare(&s);
}

/* The chunks of an ordinary result as Arrow arrays, read with the schema of a query. */
static void chunks(duckdb_connection con) {
  const char *sql = "SELECT i, 'row ' || i AS t FROM range(2050) t(i)";
  duckdb_arrow result = NULL;
  duckdb_result r;
  duckdb_data_chunk chunk;
  ArrowSchema schema = {0}, *s = &schema;
  CHECK(duckdb_query_arrow(con, sql, &result));
  CHECK(duckdb_query_arrow_schema(result, (duckdb_arrow_schema *)&s));
  duckdb_destroy_arrow(&result);
  CHECK(duckdb_query(con, sql, &r));
  while ((chunk = duckdb_fetch_chunk(r)) != NULL) {
    ArrowArray array = {0}, *a = &array;
    duckdb_result_arrow_array(r, chunk, (duckdb_arrow_array *)&a);
    duckdb_destroy_data_chunk(&chunk);
    show_array(s, a);
    array.release(&array);
  }
  schema.release(&schema);
  duckdb_destroy_result(&r);
}

/* ---- the program's data as a view ---- */

static int living;

static void drop_schema(ArrowSchema *s) {
  for (int64_t i = 0; i < s->n_children; i++) {
    if (s->children[i]->release) {
      s->children[i]->release(s->children[i]);
    }
    free(s->children[i]);
  }
  free(s->children);
  s->release = NULL;
  living--;
}

static void drop_array(ArrowArray *a) {
  for (int64_t i = 0; i < a->n_children; i++) {
    if (a->children[i]->release) {
      a->children[i]->release(a->children[i]);
    }
    free(a->children[i]);
  }
  for (int64_t i = 0; i < a->n_buffers; i++) {
    free((void *)a->buffers[i]);
  }
  free(a->children);
  free(a->buffers);
  a->release = NULL;
  living--;
}

static void new_schema(ArrowSchema *s, const char *format, const char *name,
                       int children) {
  memset(s, 0, sizeof *s);
  s->format = format;
  s->name = name;
  s->flags = 2;
  s->n_children = children;
  s->children = children ? calloc((size_t)children, sizeof(ArrowSchema *)) : NULL;
  s->release = drop_schema;
  for (int i = 0; i < children; i++) {
    s->children[i] = malloc(sizeof(ArrowSchema));
  }
  living++;
}

static void new_array(ArrowArray *a, int64_t rows, int buffers, int children) {
  memset(a, 0, sizeof *a);
  a->length = rows;
  a->n_buffers = buffers;
  a->n_children = children;
  a->buffers = calloc((size_t)buffers, sizeof(void *));
  a->children = children ? calloc((size_t)children, sizeof(ArrowArray *)) : NULL;
  a->release = drop_array;
  for (int i = 0; i < children; i++) {
    a->children[i] = malloc(sizeof(ArrowArray));
  }
  living++;
}

/* A number that is null in each fourth row, and a text. */
static void table_schema(ArrowSchema *s) {
  new_schema(s, "+s", "", 2);
  new_schema(s->children[0], "i", "number", 0);
  new_schema(s->children[1], "u", "text", 0);
}

static void table_rows(ArrowArray *a, int first, int rows) {
  new_array(a, rows, 1, 2);
  new_array(a->children[0], rows, 2, 0);
  new_array(a->children[1], rows, 3, 0);
  int32_t *numbers = malloc((size_t)rows * 4);
  uint8_t *valid = calloc((size_t)rows / 8 + 1, 1);
  int32_t *offsets = calloc((size_t)rows + 1, 4);
  char *text = malloc((size_t)rows * 24);
  for (int i = 0; i < rows; i++) {
    numbers[i] = first + i;
    if (i % 4 == 3) {
      a->children[0]->null_count++;
    } else {
      valid[i / 8] |= (uint8_t)(1 << (i % 8));
    }
    offsets[i + 1] = offsets[i] + snprintf(text + offsets[i], 24, "text %d", first + i);
  }
  a->children[0]->buffers[0] = valid;
  a->children[0]->buffers[1] = numbers;
  a->children[1]->buffers[1] = offsets;
  a->children[1]->buffers[2] = text;
}

typedef struct {
  int batch, batches, fail;
  ArrowSchema schema;
} Batches;

/* DuckDB leaves the schema of a stream to the program, which lends it each time. */
static int stream_schema(ArrowArrayStream *stream, ArrowSchema *out) {
  *out = ((Batches *)stream->private_data)->schema;
  return 0;
}

static int stream_next(ArrowArrayStream *stream, ArrowArray *out) {
  Batches *b = stream->private_data;
  memset(out, 0, sizeof *out);
  if (b->fail && b->batch == b->fail) {
    return 5;
  }
  if (b->batch < b->batches) {
    table_rows(out, b->batch++ * 1000, 1000);
  }
  return 0;
}

static const char *stream_error(ArrowArrayStream *stream) {
  (void)stream;
  return "the second batch is lost";
}

static void stream_release(ArrowArrayStream *stream) {
  stream->release = NULL;
}

/* DuckDB 1.2.2 gives wrong rows here or crashes, because its C interface ignores the
 * columns and filters of a scan. The provider for ZX reads the right ones. */
static void some_columns(duckdb_connection con) {
#ifdef ZIRAN_DUCKDB_ENGINE_H
  duckdb_result r;
  CHECK(duckdb_query(con, "SELECT max(text) FROM batches WHERE number > 998", &r));
  char *text = duckdb_value_varchar(&r, 0, 0);
  if (strcmp(text, "text 2998")) {
    printf("wrong text %s\n", text);
  }
  duckdb_free(text);
  duckdb_destroy_result(&r);
#else
  (void)con;
#endif
}

static void views(duckdb_connection con) {
  Batches data = {.batches = 3};
  ArrowArrayStream stream = {stream_schema, stream_next, stream_error, stream_release,
                             &data};
  table_schema(&data.schema);
  CHECK(duckdb_arrow_scan(con, "batches", (duckdb_arrow_stream)&stream));
  show_query(con, "SELECT count(*), count(number), sum(number)::BIGINT, max(text) "
                  "FROM batches");
  data.batch = 0;
  show_query(con, "SELECT number, text FROM batches LIMIT 4 OFFSET 2046");
  data.batch = 0;
  some_columns(con);
  data.batch = 0;
  data.fail = 1;
  show_query(con, "SELECT count(number), count(text) FROM batches");
  printf("records before the end %d\n", living);
  data.schema.release(&data.schema);
  printf("records left %d\n", living);

  ArrowSchema schema;
  ArrowArray array;
  duckdb_arrow_stream own = NULL;
  table_schema(&schema);
  table_rows(&array, 50, 6);
  CHECK(duckdb_arrow_array_scan(con, "one_array", (duckdb_arrow_schema)&schema,
                                (duckdb_arrow_array)&array, &own));
  show_query(con, "FROM one_array");
  duckdb_destroy_arrow_stream(&own);
  printf("stream left %d\n", own != NULL);
  array.release(&array);
  schema.release(&schema);
  printf("records left %d\n", living);
}

int main(void) {
  duckdb_database db = NULL;
  duckdb_connection con = NULL;
  CHECK(duckdb_open(NULL, &db));
  CHECK(duckdb_connect(db, &con));
  CHECK(duckdb_query(con, "SET threads = 1", NULL));
  queries(con);
  prepared(con);
  chunks(con);
  views(con);
  duckdb_disconnect(&con);
  duckdb_close(&db);
  return 0;
}
