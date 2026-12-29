/* Scalar functions, aggregates and casts that the engine calls. */
#include "show.h"

static int released;

static void release(void *data) {
  released++;
  free(data);
}

static int *number(int value) {
  int *data = malloc(sizeof(int));
  *data = value;
  return data;
}

/* ---- scalar functions ---- */

/* Every sum gets the extra data. A null in either column gives a null. */
static void add(duckdb_function_info info, duckdb_data_chunk input,
                duckdb_vector output) {
  int extra = *(int *)duckdb_scalar_function_get_extra_info(info);
  idx_t rows = duckdb_data_chunk_get_size(input);
  duckdb_vector a = duckdb_data_chunk_get_vector(input, 0);
  duckdb_vector b = duckdb_data_chunk_get_vector(input, 1);
  int64_t *x = duckdb_vector_get_data(a), *y = duckdb_vector_get_data(b);
  int64_t *out = duckdb_vector_get_data(output);
  for (idx_t i = 0; i < rows; i++) {
    if (duckdb_validity_row_is_valid(duckdb_vector_get_validity(a), i) &&
        duckdb_validity_row_is_valid(duckdb_vector_get_validity(b), i)) {
      out[i] = x[i] + y[i] + extra;
    } else {
      duckdb_vector_ensure_validity_writable(output);
      duckdb_validity_set_row_invalid(duckdb_vector_get_validity(output), i);
    }
  }
}

/* Join any number of texts and return them in a list with their length. */
static void words(duckdb_function_info info, duckdb_data_chunk input,
                  duckdb_vector output) {
  idx_t rows = duckdb_data_chunk_get_size(input);
  idx_t columns = duckdb_data_chunk_get_column_count(input);
  duckdb_vector child = duckdb_list_vector_get_child(output);
  duckdb_list_entry *entries = duckdb_vector_get_data(output);
  idx_t used = 0;
  if (duckdb_list_vector_reserve(output, rows * columns) != DuckDBSuccess) {
    duckdb_scalar_function_set_error(info, "no room");
    return;
  }
  for (idx_t row = 0; row < rows; row++) {
    entries[row].offset = used;
    entries[row].length = columns;
    for (idx_t col = 0; col < columns; col++) {
      duckdb_vector v = duckdb_data_chunk_get_vector(input, col);
      duckdb_string_t *s = (duckdb_string_t *)duckdb_vector_get_data(v) + row;
      char text[80];
      snprintf(text, sizeof text, "%.*s:%d", (int)duckdb_string_t_length(*s),
               duckdb_string_t_data(s), (int)duckdb_string_t_length(*s));
      duckdb_vector_assign_string_element(child, used++, text);
    }
  }
  duckdb_list_vector_set_size(output, used);
}

static void fail(duckdb_function_info info, duckdb_data_chunk input,
                 duckdb_vector output) {
  (void)input;
  (void)output;
  duckdb_scalar_function_set_error(info, "this function always fails");
}

static duckdb_scalar_function scalar(const char *name, duckdb_type parameter, int count,
                                     duckdb_logical_type result,
                                     duckdb_scalar_function_t body) {
  duckdb_scalar_function f = duckdb_create_scalar_function();
  duckdb_logical_type type = duckdb_create_logical_type(parameter);
  duckdb_scalar_function_set_name(f, name);
  for (int i = 0; i < count; i++) {
    duckdb_scalar_function_add_parameter(f, type);
  }
  if (!count) {
    duckdb_scalar_function_set_varargs(f, type);
  }
  duckdb_scalar_function_set_return_type(f, result);
  duckdb_scalar_function_set_function(f, body);
  duckdb_destroy_logical_type(&type);
  return f;
}

static void scalars(duckdb_connection con) {
  duckdb_logical_type big = duckdb_create_logical_type(DUCKDB_TYPE_BIGINT);
  duckdb_logical_type text = duckdb_create_logical_type(DUCKDB_TYPE_VARCHAR);
  duckdb_logical_type list = duckdb_create_list_type(text);
  duckdb_scalar_function f = scalar("add_more", DUCKDB_TYPE_BIGINT, 2, big, add);
  duckdb_scalar_function_set_extra_info(f, number(1000), release);
  CHECK(duckdb_register_scalar_function(con, f));
  printf("again %d\n", (int)duckdb_register_scalar_function(con, f));
  duckdb_destroy_scalar_function(&f);
  show_query(con, "SELECT add_more(1, 2) AS one, add_more(NULL, 2) AS nothing");
  show_query(con, "SELECT add_more(x, CASE WHEN x % 3 > 0 THEN x END) AS s "
                  "FROM range(5000) t(x)");
  show_query(con, "SELECT sum(add_more(x, x))::BIGINT AS total FROM range(5000) t(x)");
  f = scalar("words", DUCKDB_TYPE_VARCHAR, 0, list, words);
  CHECK(duckdb_register_scalar_function(con, f));
  duckdb_destroy_scalar_function(&f);
  show_query(con,
             "SELECT words('a', 'text of more than twelve bytes', x::VARCHAR) AS w "
             "FROM range(3) t(x)");
  f = scalar("always_fails", DUCKDB_TYPE_BIGINT, 1, big, fail);
  CHECK(duckdb_register_scalar_function(con, f));
  show_query(con, "SELECT always_fails(1)");

  duckdb_scalar_function_set set = duckdb_create_scalar_function_set("choose");
  duckdb_scalar_function two = scalar("choose", DUCKDB_TYPE_BIGINT, 2, big, add);
  duckdb_scalar_function many = scalar("choose", DUCKDB_TYPE_VARCHAR, 0, list, words);
  duckdb_scalar_function_set_extra_info(two, number(5), release);
  CHECK(duckdb_add_scalar_function_to_set(set, two));
  CHECK(duckdb_add_scalar_function_to_set(set, many));
  CHECK(duckdb_register_scalar_function_set(con, set));
  duckdb_destroy_scalar_function_set(&set);
  duckdb_destroy_scalar_function(&two);
  duckdb_destroy_scalar_function(&many);
  show_query(con, "SELECT choose(1, 2) AS number, choose('x', 'yz', 'word') AS list");
  duckdb_scalar_function empty = duckdb_create_scalar_function();
  printf("without a body %d\n", (int)duckdb_register_scalar_function(con, empty));
  duckdb_destroy_scalar_function(&empty);
  duckdb_destroy_scalar_function(&f);
  duckdb_destroy_logical_type(&list);
  duckdb_destroy_logical_type(&text);
  duckdb_destroy_logical_type(&big);
}

/* ---- aggregates ---- */

/* The longest text and the number of texts. */
typedef struct {
  char *longest;
  int64_t count;
} Longest;

static int living;

static idx_t longest_size(duckdb_function_info info) {
  (void)info;
  return sizeof(Longest);
}

static void longest_init(duckdb_function_info info, duckdb_aggregate_state state) {
  (void)info;
  memset(state, 0, sizeof(Longest));
}

static void longest_take(Longest *s, const char *text, size_t length, int64_t count) {
  if (!s->longest || length > strlen(s->longest)) {
    if (s->longest) {
      living--;
    }
    free(s->longest);
    s->longest = malloc(length + 1);
    memcpy(s->longest, text, length);
    s->longest[length] = 0;
    living++;
  }
  s->count += count;
}

static void longest_update(duckdb_function_info info, duckdb_data_chunk input,
                           duckdb_aggregate_state *states) {
  duckdb_vector v = duckdb_data_chunk_get_vector(input, 0);
  duckdb_string_t *texts = duckdb_vector_get_data(v);
  uint64_t *valid = duckdb_vector_get_validity(v);
  idx_t rows = duckdb_data_chunk_get_size(input);
  for (idx_t i = 0; i < rows; i++) {
    if (duckdb_validity_row_is_valid(valid, i)) {
      const char *text = duckdb_string_t_data(&texts[i]);
      uint32_t length = duckdb_string_t_length(texts[i]);
      if (length == 4 && !memcmp(text, "stop", 4)) {
        duckdb_aggregate_function_set_error(info, "a text said stop");
        return;
      }
      longest_take((Longest *)states[i], text, length, 1);
    }
  }
}

static void longest_combine(duckdb_function_info info, duckdb_aggregate_state *source,
                            duckdb_aggregate_state *target, idx_t count) {
  (void)info;
  for (idx_t i = 0; i < count; i++) {
    Longest *s = (Longest *)source[i];
    if (s->longest) {
      longest_take((Longest *)target[i], s->longest, strlen(s->longest), s->count);
    }
  }
}

static void longest_finalize(duckdb_function_info info, duckdb_aggregate_state *states,
                             duckdb_vector output, idx_t count, idx_t offset) {
  int extra = *(int *)duckdb_aggregate_function_get_extra_info(info);
  for (idx_t i = 0; i < count; i++) {
    Longest *s = (Longest *)states[i];
    if (s->longest) {
      char text[120];
      snprintf(text, sizeof text, "%s x%d+%d", s->longest, (int)s->count, extra);
      duckdb_vector_assign_string_element(output, offset + i, text);
    } else {
      duckdb_vector_ensure_validity_writable(output);
      duckdb_validity_set_row_invalid(duckdb_vector_get_validity(output), offset + i);
    }
  }
}

static void longest_destroy(duckdb_aggregate_state *states, idx_t count) {
  for (idx_t i = 0; i < count; i++) {
    Longest *s = (Longest *)states[i];
    if (s->longest) {
      living--;
    }
    free(s->longest);
  }
}

static duckdb_aggregate_function longest(const char *name, int parameters, int extra) {
  duckdb_aggregate_function f = duckdb_create_aggregate_function();
  duckdb_logical_type text = duckdb_create_logical_type(DUCKDB_TYPE_VARCHAR);
  duckdb_aggregate_function_set_name(f, name);
  for (int i = 0; i < parameters; i++) {
    duckdb_aggregate_function_add_parameter(f, text);
  }
  duckdb_aggregate_function_set_return_type(f, text);
  duckdb_aggregate_function_set_functions(f, longest_size, longest_init, longest_update,
                                          longest_combine, longest_finalize);
  duckdb_aggregate_function_set_destructor(f, longest_destroy);
  duckdb_aggregate_function_set_extra_info(f, number(extra), release);
  duckdb_destroy_logical_type(&text);
  return f;
}

static void aggregates(duckdb_connection con) {
  duckdb_aggregate_function f = longest("longest", 1, 7);
  CHECK(duckdb_register_aggregate_function(con, f));
  duckdb_destroy_aggregate_function(&f);
  show_query(con,
             "SELECT longest(x) FROM (VALUES ('a'), ('abc'), (NULL), ('ab')) t(x)");
  show_query(con, "SELECT longest(x) FROM (SELECT 'a' AS x WHERE false)");
  show_query(con,
             "SELECT x % 3 AS g, longest('text ' || x) AS l FROM range(10000) t(x) "
             "GROUP BY g ORDER BY g");
  show_query(con,
             "SELECT count(DISTINCT l) FROM (SELECT x % 3000 AS g, longest('' || x) "
             "AS l FROM range(9000) t(x) GROUP BY g)");
  show_query(con,
             "SELECT x, longest('' || x * x) OVER (ORDER BY x ROWS 1 PRECEDING) AS w "
             "FROM range(5) t(x)");
  show_query(con, "SELECT longest('stop')");
  duckdb_aggregate_function_set set =
      duckdb_create_aggregate_function_set("longest_of");
  duckdb_aggregate_function one = longest("longest_of", 1, 1);
  duckdb_aggregate_function two = longest("longest_of", 2, 2);
  CHECK(duckdb_add_aggregate_function_to_set(set, one));
  CHECK(duckdb_add_aggregate_function_to_set(set, two));
  CHECK(duckdb_register_aggregate_function_set(con, set));
  duckdb_destroy_aggregate_function_set(&set);
  duckdb_destroy_aggregate_function(&one);
  duckdb_destroy_aggregate_function(&two);
  show_query(con, "SELECT longest_of('one'), longest_of('two', 'more')");
  printf("states left %d\n", living);
  f = duckdb_create_aggregate_function();
  printf("without a body %d\n", (int)duckdb_register_aggregate_function(con, f));
  duckdb_destroy_aggregate_function(&f);
}

/* ---- casts ---- */

/* Read "x;y" texts. A TRY cast turns bad rows into nulls. */
static bool to_point(duckdb_function_info info, idx_t count, duckdb_vector input,
                     duckdb_vector output) {
  duckdb_string_t *texts = duckdb_vector_get_data(input);
  uint64_t *valid = duckdb_vector_get_validity(input);
  int32_t *x = duckdb_vector_get_data(duckdb_struct_vector_get_child(output, 0));
  int32_t *y = duckdb_vector_get_data(duckdb_struct_vector_get_child(output, 1));
  int scale = *(int *)duckdb_cast_function_get_extra_info(info);
  bool all = true;
  duckdb_vector_ensure_validity_writable(output);
  for (idx_t i = 0; i < count; i++) {
    char text[40] = "";
    char *end = NULL;
    if (!duckdb_validity_row_is_valid(valid, i)) {
      duckdb_validity_set_row_invalid(duckdb_vector_get_validity(output), i);
      continue;
    }
    uint32_t length = duckdb_string_t_length(texts[i]);
    memcpy(text, duckdb_string_t_data(&texts[i]), length < 39 ? length : 39);
    x[i] = (int32_t)strtol(text, &end, 10) * scale;
    if (*end == ';') {
      y[i] = (int32_t)strtol(end + 1, NULL, 10) * scale;
      continue;
    }
    all = false;
    if (duckdb_cast_function_get_cast_mode(info) == DUCKDB_CAST_TRY) {
      duckdb_cast_function_set_row_error(info, "not a point", i, output);
    } else {
      duckdb_cast_function_set_error(info, "a point needs a semicolon");
      return false;
    }
  }
  return all;
}

static void casts(duckdb_connection con) {
  const char *names[] = {"x", "y"};
  duckdb_logical_type integer = duckdb_create_logical_type(DUCKDB_TYPE_INTEGER);
  duckdb_logical_type text = duckdb_create_logical_type(DUCKDB_TYPE_VARCHAR);
  duckdb_logical_type parts[2] = {integer, integer};
  duckdb_logical_type point = duckdb_create_struct_type(parts, names, 2);
  duckdb_logical_type_set_alias(point, "point");
  CHECK(duckdb_register_logical_type(con, point, NULL));
  duckdb_cast_function c = duckdb_create_cast_function();
  printf("cast without types %d\n", (int)duckdb_register_cast_function(con, c));
  duckdb_cast_function_set_source_type(c, text);
  duckdb_cast_function_set_target_type(c, point);
  duckdb_cast_function_set_implicit_cast_cost(c, 100);
  duckdb_cast_function_set_function(c, to_point);
  duckdb_cast_function_set_extra_info(c, number(10), release);
  CHECK(duckdb_register_cast_function(con, c));
  duckdb_destroy_cast_function(&c);
  show_query(con, "SELECT x::point AS p FROM (VALUES ('1;2'), (NULL), ('-3;4')) t(x)");
  show_query(con,
             "SELECT TRY_CAST(x AS point) AS p FROM (VALUES ('1;2'), ('no')) t(x)");
  show_query(con, "SELECT x::point AS p FROM (VALUES ('1;2'), ('no')) t(x)");
  show_query(con,
             "SELECT sum(struct_extract((x || ';' || x)::point, 'y'))::BIGINT AS s "
             "FROM range(3000) t(x)");
  duckdb_destroy_logical_type(&point);
  duckdb_destroy_logical_type(&text);
  duckdb_destroy_logical_type(&integer);
}

int main(void) {
  duckdb_database db = NULL;
  duckdb_connection con = NULL;
  CHECK(duckdb_open(NULL, &db));
  CHECK(duckdb_connect(db, &con));
  CHECK(duckdb_query(con, "SET threads = 1", NULL));
  scalars(con);
  aggregates(con);
  casts(con);
  printf("released before close %d\n", released);
  duckdb_disconnect(&con);
  duckdb_close(&db);
  printf("released %d, states left %d\n", released, living);
  return 0;
}
