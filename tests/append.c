/* Appenders, table descriptions, named types and query profiles. */
#include "show.h"

static void every_type(duckdb_connection con) {
  duckdb_appender a = NULL;
  duckdb_hugeint huge = {9, -2};
  duckdb_uhugeint uhuge = {9, 3};
  duckdb_date day = {19782};
  duckdb_time clock = {45296789000LL};
  duckdb_timestamp at = {1709168523000004LL};
  duckdb_interval span = {1, 2, 3000000};
  CHECK(duckdb_query(
      con,
      "CREATE TABLE numbers(b BOOLEAN, i1 TINYINT, i2 SMALLINT, i4 INTEGER, i8 BIGINT, "
      "u1 UTINYINT, u2 USMALLINT, u4 UINTEGER, u8 UBIGINT, h HUGEINT, uh UHUGEINT, "
      "f FLOAT, d DOUBLE);"
      "CREATE TABLE others(d DATE, t TIME, ts TIMESTAMP, i INTERVAL, v VARCHAR, "
      "p VARCHAR, b BLOB, n INTEGER, l INTEGER[], x INTEGER DEFAULT 77)",
      NULL));
  CHECK(duckdb_appender_create(con, NULL, "numbers", &a));
  printf("numbers has %d columns, error \"%s\"\n", (int)duckdb_appender_column_count(a),
         duckdb_appender_error(a) ? duckdb_appender_error(a) : "none");
  for (int row = 0; row < 3; row++) {
    CHECK(duckdb_appender_begin_row(a));
    CHECK(duckdb_append_bool(a, row != 1));
    CHECK(duckdb_append_int8(a, (int8_t)(-row - 1)));
    CHECK(duckdb_append_int16(a, (int16_t)(row * -300)));
    CHECK(duckdb_append_int32(a, row * 70000));
    CHECK(duckdb_append_int64(a, row * -5000000000LL));
    CHECK(duckdb_append_uint8(a, 250));
    CHECK(duckdb_append_uint16(a, 65000));
    CHECK(duckdb_append_uint32(a, 4000000000u));
    CHECK(duckdb_append_uint64(a, 18000000000000000000ull));
    CHECK(duckdb_append_hugeint(a, huge));
    CHECK(duckdb_append_uhugeint(a, uhuge));
    CHECK(duckdb_append_float(a, 0.5f * (float)row));
    CHECK(duckdb_append_double(a, 0.125 * row));
    CHECK(duckdb_appender_end_row(a));
  }
  CHECK(duckdb_appender_flush(a));
  show_query(con, "FROM numbers");
  CHECK(duckdb_appender_destroy(&a));
  CHECK(duckdb_appender_create_ext(con, "memory", "main", "others", &a));
  duckdb_value items[2] = {duckdb_create_int32(3), duckdb_create_null_value()};
  duckdb_logical_type integer = duckdb_create_logical_type(DUCKDB_TYPE_INTEGER);
  duckdb_value list = duckdb_create_list_value(integer, items, 2);
  for (int row = 0; row < 2; row++) {
    CHECK(duckdb_append_date(a, day));
    CHECK(duckdb_append_time(a, clock));
    CHECK(duckdb_append_timestamp(a, at));
    CHECK(duckdb_append_interval(a, span));
    CHECK(duckdb_append_varchar(a, "a text of more than twelve bytes"));
    CHECK(duckdb_append_varchar_length(a, "piece of text", 5));
    CHECK(duckdb_append_blob(a, "\0\1\2", 3));
    CHECK(duckdb_append_null(a));
    CHECK(duckdb_append_value(a, list));
    CHECK(row ? duckdb_append_default(a) : duckdb_append_int32(a, 5));
    CHECK(duckdb_appender_end_row(a));
  }
  duckdb_logical_type type = duckdb_appender_column_type(a, 8);
  printf("column 8 is type %d\n", (int)duckdb_get_type_id(type));
  duckdb_destroy_logical_type(&type);
  CHECK(duckdb_appender_close(a));
  CHECK(duckdb_appender_destroy(&a));
  printf("destroyed %d\n", a == NULL);
  show_query(con, "FROM others");
  duckdb_destroy_value(&items[0]);
  duckdb_destroy_value(&items[1]);
  duckdb_destroy_value(&list);
  duckdb_destroy_logical_type(&integer);
}

/* Append whole chunks, also to some columns of a table only. */
static void chunks(duckdb_connection con) {
  duckdb_appender a = NULL;
  duckdb_logical_type types[2] = {duckdb_create_logical_type(DUCKDB_TYPE_INTEGER),
                                  duckdb_create_logical_type(DUCKDB_TYPE_VARCHAR)};
  duckdb_data_chunk chunk = duckdb_create_data_chunk(types, 2);
  duckdb_vector numbers = duckdb_data_chunk_get_vector(chunk, 0);
  duckdb_vector texts = duckdb_data_chunk_get_vector(chunk, 1);
  CHECK(duckdb_query(con,
                     "CREATE TABLE rows(id INTEGER DEFAULT 42, label VARCHAR DEFAULT "
                     "'none given', extra DOUBLE DEFAULT 1.5)",
                     NULL));
  CHECK(duckdb_appender_create(con, "main", "rows", &a));
  CHECK(duckdb_appender_add_column(a, "id"));
  CHECK(duckdb_appender_add_column(a, "label"));
  printf("active columns %d\n", (int)duckdb_appender_column_count(a));
  for (int i = 0; i < 2000; i++) {
    char text[40];
    snprintf(text, sizeof text, "label of row %d", i);
    ((int32_t *)duckdb_vector_get_data(numbers))[i] = i;
    duckdb_vector_assign_string_element(texts, (idx_t)i, text);
  }
  duckdb_vector_ensure_validity_writable(texts);
  duckdb_validity_set_row_invalid(duckdb_vector_get_validity(texts), 1);
  CHECK(duckdb_append_default_to_chunk(a, chunk, 0, 2));
  CHECK(duckdb_append_default_to_chunk(a, chunk, 1, 3));
  duckdb_data_chunk_set_size(chunk, 2000);
  CHECK(duckdb_append_data_chunk(a, chunk));
  CHECK(duckdb_append_data_chunk(a, chunk));
  CHECK(duckdb_appender_flush(a));
  show_query(con, "FROM rows LIMIT 5");
  show_query(con,
             "SELECT count(*), sum(id)::BIGINT, count(label), max(label) FROM rows");
  CHECK(duckdb_appender_clear_columns(a));
  printf("all columns %d\n", (int)duckdb_appender_column_count(a));
  printf("two columns for three %d", (int)duckdb_append_data_chunk(a, chunk));
  printf(": %s\n", duckdb_appender_error(a));
  CHECK(duckdb_appender_destroy(&a));
  duckdb_destroy_data_chunk(&chunk);
  duckdb_destroy_logical_type(&types[0]);
  duckdb_destroy_logical_type(&types[1]);
}

static void failures(duckdb_connection con) {
  duckdb_appender a = NULL;
  printf("missing table %d", (int)duckdb_appender_create(con, NULL, "nowhere", &a));
  printf(": %.60s\n", duckdb_appender_error(a));
  duckdb_appender_destroy(&a);
  CHECK(duckdb_query(con, "CREATE TABLE keys(id INTEGER PRIMARY KEY)", NULL));
  CHECK(duckdb_appender_create(con, NULL, "keys", &a));
  for (int i = 0; i < 2; i++) {
    CHECK(duckdb_append_int32(a, 1));
    CHECK(duckdb_appender_end_row(a));
  }
  printf("same key %d", (int)duckdb_appender_flush(a));
  printf(": %.60s\n", duckdb_appender_error(a));
  printf("destroy %d\n", (int)duckdb_appender_destroy(&a));
  CHECK(duckdb_appender_create(con, NULL, "keys", &a));
  printf("not a number %d", (int)duckdb_append_varchar(a, "x"));
  printf(": %.70s\n", duckdb_appender_error(a));
  duckdb_appender_destroy(&a);
  show_query(con, "SELECT count(*) FROM keys");
}

static void descriptions(duckdb_connection con) {
  duckdb_table_description d = NULL;
  CHECK(duckdb_table_description_create(con, NULL, "rows", &d));
  for (idx_t i = 0; i < 3; i++) {
    bool has = false;
    char *name = duckdb_table_description_get_column_name(d, i);
    CHECK(duckdb_column_has_default(d, i, &has));
    printf("column %s default %d\n", name, has);
    duckdb_free(name);
  }
  bool has = false;
  printf("column 9 %d", (int)duckdb_column_has_default(d, 9, &has));
  printf(": %s\n", duckdb_table_description_error(d));
  duckdb_table_description_destroy(&d);
  CHECK(duckdb_table_description_create_ext(con, "memory", "main", "keys", &d));
  CHECK(duckdb_column_has_default(d, 0, &has));
  printf("key default %d, error \"%s\"\n", has,
         duckdb_table_description_error(d) ? duckdb_table_description_error(d)
                                           : "none");
  duckdb_table_description_destroy(&d);
  printf("missing %d", (int)duckdb_table_description_create(con, NULL, "nowhere", &d));
  printf(": %.60s\n", duckdb_table_description_error(d));
  duckdb_table_description_destroy(&d);
}

static void named_types(duckdb_connection con) {
  const char *names[] = {"x", "y"};
  duckdb_logical_type parts[2] = {duckdb_create_logical_type(DUCKDB_TYPE_INTEGER),
                                  duckdb_create_decimal_type(9, 2)};
  duckdb_logical_type type = duckdb_create_struct_type(parts, names, 2);
  printf("no name %d\n", (int)duckdb_register_logical_type(con, type, NULL));
  duckdb_logical_type_set_alias(type, "point");
  CHECK(duckdb_register_logical_type(con, type, NULL));
  show_query(con, "SELECT {'x': 1, 'y': 2.5}::point AS p, "
                  "typeof({'x': 1, 'y': 2.5}::point) AS t");
  const char *moods[] = {"calm", "glad"};
  duckdb_logical_type mood = duckdb_create_enum_type(moods, 2);
  duckdb_logical_type_set_alias(mood, "mood");
  CHECK(duckdb_register_logical_type(con, mood, NULL));
  show_query(con, "SELECT unnest(enum_range(NULL::mood)) AS m, 'glad'::mood AS g");
  duckdb_destroy_logical_type(&mood);
  duckdb_destroy_logical_type(&type);
  duckdb_destroy_logical_type(&parts[0]);
  duckdb_destroy_logical_type(&parts[1]);
}

/* Print the parts of a plan that do not depend on time. */
static void show_node(duckdb_profiling_info node, int depth) {
  static const char *const names[] = {"OPERATOR_TYPE", "OPERATOR_CARDINALITY",
                                      "OPERATOR_ROWS_SCANNED",
                                      "CUMULATIVE_CARDINALITY"};
  printf("%*splan", depth * 2, "");
  for (int i = 0; i < 4; i++) {
    duckdb_value value = duckdb_profiling_info_get_value(node, names[i]);
    char *text = value ? duckdb_get_varchar(value) : NULL;
    printf(" %s", text ? text : "-");
    duckdb_free(text);
    duckdb_destroy_value(&value);
  }
  duckdb_value metrics = duckdb_profiling_info_get_metrics(node);
  idx_t children = duckdb_profiling_info_get_child_count(node);
  printf(" metrics %d children %d\n", (int)duckdb_get_map_size(metrics), (int)children);
  duckdb_destroy_value(&metrics);
  for (idx_t i = 0; i < children; i++) {
    show_node(duckdb_profiling_info_get_child(node, i), depth + 1);
  }
}

static void profiles(duckdb_connection con) {
  printf("profile before %d\n", duckdb_get_profiling_info(con) != NULL);
  CHECK(duckdb_query(con, "PRAGMA enable_profiling = 'no_output'", NULL));
  CHECK(duckdb_query(con, "SET profiling_mode = 'detailed'", NULL));
  CHECK(duckdb_query(con,
                     "SELECT label, count(*) FROM rows WHERE id % 2 = 0 GROUP BY label "
                     "ORDER BY label LIMIT 3",
                     NULL));
  duckdb_profiling_info root = duckdb_get_profiling_info(con);
  duckdb_value query = duckdb_profiling_info_get_value(root, "QUERY_NAME");
  char *text = duckdb_get_varchar(query);
  printf("%s\n", text);
  duckdb_free(text);
  duckdb_destroy_value(&query);
  show_node(root, 0);
  printf("child 99 %d\n", duckdb_profiling_info_get_child(root, 99) != NULL);
  CHECK(duckdb_query(con, "PRAGMA disable_profiling", NULL));
}

int main(void) {
  duckdb_database db = NULL;
  duckdb_connection con = NULL;
  CHECK(duckdb_open(":memory:", &db));
  CHECK(duckdb_connect(db, &con));
  CHECK(duckdb_query(con, "SET threads = 1", NULL));
  every_type(con);
  chunks(con);
  failures(con);
  descriptions(con);
  named_types(con);
  profiles(con);
  duckdb_disconnect(&con);
  duckdb_close(&db);
  return 0;
}
