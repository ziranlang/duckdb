/* Databases, configuration, results, statements and pending queries. */
#include "show.h"

static const char *const types_sql =
    "SELECT true AS flag, (-5)::TINYINT AS i8, (-300)::SMALLINT AS i16, -70000 AS i32, "
    "(-5000000000)::BIGINT AS i64, 200::UTINYINT AS u8, 60000::USMALLINT AS u16, "
    "4000000000::UINTEGER AS u32, 18446744073709551615::UBIGINT AS u64, "
    "170141183460469231731687303715884105727::HUGEINT AS huge, "
    "340282366920938463463374607431768211455::UHUGEINT AS uhuge, "
    "1.5::FLOAT AS f, 2.25::DOUBLE AS d, 12.34::DECIMAL(4,2) AS d4, "
    "-123456.789::DECIMAL(9,3) AS d9, 1234567890.12::DECIMAL(18,2) AS d18, "
    "-12345678901234567890.5::DECIMAL(38,1) AS d38, DATE '2024-02-29' AS day, "
    "TIME '12:34:56.789' AS clock, TIMESTAMP '2024-02-29 01:02:03.000004' AS at, "
    "INTERVAL '1 month 2 days 3 seconds' AS span, 'short' AS s, "
    "'a string that is longer than twelve bytes' AS l, '\\x00\\xFFab'::BLOB AS b, "
    "NULL::INTEGER AS none";

static const char *const nested_sql =
    "SELECT [1, 2, NULL] AS list, [['a'], ['a much longer string item', 'b'], []] AS "
    "lists, {'x': 1, 'y': 'a struct member of some length'} AS pair, "
    "MAP {'k': 1, 'other': 2} AS map, [1.5, 2.5]::DOUBLE[2] AS arr, "
    "'b'::ENUM('a', 'b') AS e, '101'::BIT AS bits, "
    "'123e4567-e89b-12d3-a456-426614174000'::UUID AS id, "
    "union_value(num := 7)::UNION(num INTEGER, str VARCHAR) AS u, "
    "TIMESTAMP_S '2024-01-01 00:00:01' AS ts, TIMESTAMP_MS '2024-01-01 00:00:01.002' "
    "AS tms, TIMESTAMP_NS '2024-01-01 00:00:01.000000003' AS tns, "
    "TIMESTAMPTZ '2024-01-01 00:00:00+00' AS tz, TIMETZ '01:02:03+01' AS ttz, "
    "123::VARINT AS v";

static void legacy(duckdb_connection con) {
  duckdb_result r;
  CHECK(duckdb_query(con, types_sql, &r));
  idx_t none = duckdb_column_count(&r) - 1;
  int32_t *numbers = duckdb_column_data(&r, 3);
  bool *nulls = duckdb_nullmask_data(&r, none);
  printf("cells %d %d\n", (int)numbers[0], (int)nulls[0]);
  for (idx_t col = 0; col < duckdb_column_count(&r); col++) {
    char *text = duckdb_value_varchar(&r, col, 0);
    printf("  %s=%s %d %.3f %d\n", duckdb_column_name(&r, col), text ? text : "none",
           (int)duckdb_value_int32(&r, col, 0), duckdb_value_double(&r, col, 0),
           (int)duckdb_value_is_null(&r, col, 0));
    duckdb_free(text);
  }
  duckdb_decimal d = duckdb_value_decimal(&r, 13, 0);
  duckdb_blob b = duckdb_value_blob(&r, 23, 0);
  duckdb_string s = duckdb_value_string(&r, 22, 0);
  duckdb_hugeint h = duckdb_value_hugeint(&r, 9, 0);
  printf("decimal %d %d %lld, blob %d, text %d %s, huge %llx\n", d.width, d.scale,
         (long long)d.value.lower, (int)b.size, (int)s.size, s.data,
         (unsigned long long)h.upper);
  duckdb_free(b.data);
  duckdb_free(s.data);
  duckdb_uhugeint u = duckdb_value_uhugeint(&r, 10, 0);
  duckdb_interval span = duckdb_value_interval(&r, 20, 0);
  printf(
      "integers %d %d %d %lld %u %u %u %llu %llx\n", duckdb_value_int8(&r, 1, 0),
      duckdb_value_int16(&r, 2, 0), duckdb_value_boolean(&r, 0, 0),
      (long long)duckdb_value_int64(&r, 4, 0), (unsigned)duckdb_value_uint8(&r, 5, 0),
      (unsigned)duckdb_value_uint16(&r, 6, 0), (unsigned)duckdb_value_uint32(&r, 7, 0),
      (unsigned long long)duckdb_value_uint64(&r, 8, 0), (unsigned long long)u.upper);
  printf("others %.2f %d %lld %lld %d/%d/%lld\n", (double)duckdb_value_float(&r, 11, 0),
         (int)duckdb_value_date(&r, 17, 0).days,
         (long long)duckdb_value_time(&r, 18, 0).micros,
         (long long)duckdb_value_timestamp(&r, 19, 0).micros, (int)span.months,
         (int)span.days, (long long)span.micros);
  printf("borrowed %s, %s\n", duckdb_value_varchar_internal(&r, 21, 0),
         duckdb_value_string_internal(&r, 22, 0).data);
  printf("chunk after cells %d\n", duckdb_fetch_chunk(r) != NULL);
  duckdb_destroy_result(&r);
}

/* Chunks by index, and the full type of each column. */
static void indexed(duckdb_connection con) {
  duckdb_result r;
  CHECK(duckdb_query(con,
                     "SELECT x, [x] AS l, {'a': x} AS s, x::DECIMAL(12, 3) AS d "
                     "FROM range(5000) t(x)",
                     &r));
  for (idx_t i = 0; i < duckdb_column_count(&r); i++) {
    duckdb_logical_type t = duckdb_column_logical_type(&r, i);
    printf("%s is %d", duckdb_column_name(&r, i), (int)duckdb_get_type_id(t));
    if (duckdb_get_type_id(t) == DUCKDB_TYPE_LIST) {
      duckdb_logical_type child = duckdb_list_type_child_type(t);
      printf(" of %d", (int)duckdb_get_type_id(child));
      duckdb_destroy_logical_type(&child);
    } else if (duckdb_get_type_id(t) == DUCKDB_TYPE_DECIMAL) {
      printf(" with %d.%d", (int)duckdb_decimal_width(t), (int)duckdb_decimal_scale(t));
    }
    printf("\n");
    duckdb_destroy_logical_type(&t);
  }
  for (idx_t i = duckdb_result_chunk_count(r); i-- > 0;) {
    duckdb_data_chunk chunk = duckdb_result_get_chunk(r, i);
    printf("chunk %d\n", (int)i);
    show_chunk(chunk);
    duckdb_destroy_data_chunk(&chunk);
  }
  printf("past the end %d\n", duckdb_result_get_chunk(r, 99) != NULL);
  duckdb_destroy_result(&r);
}

static void configuration(void) {
  printf("version %s flags %d\n", duckdb_library_version(), (int)duckdb_config_count());
  for (size_t i = 0; i < 4; i++) {
    const char *name = NULL, *description = NULL;
    CHECK(duckdb_get_config_flag(i, &name, &description));
    printf("  %s: %s\n", name, description);
  }
  const char *name = NULL;
  printf("  past the end %d\n", (int)duckdb_get_config_flag(100000, &name, NULL));
  duckdb_config config = NULL;
  CHECK(duckdb_create_config(&config));
  CHECK(duckdb_set_config(config, "default_order", "DESC"));
  CHECK(duckdb_set_config(config, "threads", "1"));
  duckdb_database db = NULL;
  duckdb_connection con = NULL;
  char *error = NULL;
  CHECK(duckdb_open_ext(NULL, &db, config, &error));
  duckdb_destroy_config(&config);
  printf("config cleared %d\n", config == NULL);
  CHECK(duckdb_connect(db, &con));
  show_query(con, "SELECT x FROM range(3) t(x) ORDER BY x");
  duckdb_disconnect(&con);
  duckdb_close(&db);
  /* DuckDB checks the names of options when it opens the database. */
  CHECK(duckdb_create_config(&config));
  CHECK(duckdb_set_config(config, "no_such_option", "1"));
  duckdb_state state = duckdb_open_ext(NULL, &db, config, &error);
  printf("option %d: %.70s\n", (int)state, error ? error : "none");
  duckdb_free(error);
  duckdb_destroy_config(&config);
  error = NULL;
  state = duckdb_open_ext("/no/such/folder/a.db", &db, NULL, &error);
  printf("open %d: %.40s\n", (int)state, error ? error : "none");
  duckdb_free(error);
}

/* Two handles from a cache share one database file. */
static void files(void) {
  const char *directory = getenv("DUCKDB_TEST_DIR");
  char path[512];
  snprintf(path, sizeof path, "%s/shared.db", directory ? directory : ".");
  duckdb_instance_cache cache = duckdb_create_instance_cache();
  duckdb_database one = NULL, two = NULL;
  duckdb_connection a = NULL, b = NULL;
  char *error = NULL;
  CHECK(duckdb_get_or_create_from_cache(cache, path, &one, NULL, &error));
  CHECK(duckdb_get_or_create_from_cache(cache, path, &two, NULL, &error));
  CHECK(duckdb_connect(one, &a));
  CHECK(duckdb_connect(two, &b));
  CHECK(duckdb_query(a, "CREATE TABLE t(x INTEGER); INSERT INTO t VALUES (1), (2)",
                     NULL));
  show_query(b, "SELECT sum(x)::INTEGER AS total FROM t");
  duckdb_disconnect(&a);
  duckdb_disconnect(&b);
  duckdb_close(&one);
  duckdb_close(&two);
  duckdb_destroy_instance_cache(&cache);
  CHECK(duckdb_open(path, &one));
  CHECK(duckdb_connect(one, &a));
  duckdb_close(&one); /* A connection keeps the database open. */
  show_query(a, "SELECT * FROM t ORDER BY x");
  duckdb_disconnect(&a);
}

static void statements(duckdb_connection con) {
  duckdb_prepared_statement s = NULL;
  CHECK(duckdb_prepare(con, "SELECT $first::INTEGER + $second::INTEGER AS sum", &s));
  idx_t index = 0;
  CHECK(duckdb_bind_parameter_index(s, &index, "second"));
  const char *name = duckdb_parameter_name(s, 1);
  duckdb_logical_type type = duckdb_param_logical_type(s, 2);
  printf("params %d, second is %d, first is %s, types %d %d, statement %d, error %d\n",
         (int)duckdb_nparams(s), (int)index, name, (int)duckdb_param_type(s, 1),
         (int)duckdb_get_type_id(type), (int)duckdb_prepared_statement_type(s),
         duckdb_prepare_error(s) != NULL);
  duckdb_free((void *)name);
  duckdb_destroy_logical_type(&type);
  duckdb_result r;
  CHECK(duckdb_bind_int32(s, 1, 40));
  CHECK(duckdb_bind_int32(s, index, 2));
  CHECK(duckdb_execute_prepared(s, &r));
  show_result(&r);
  CHECK(duckdb_clear_bindings(s));
  printf("without values %d\n", (int)duckdb_execute_prepared(s, &r));
  show_result(&r);
  duckdb_destroy_prepare(&s);
  printf("prepare %d\n", (int)duckdb_prepare(con, "SELEC 1", &s));
  printf("  %.60s\n", duckdb_prepare_error(s));
  printf("  bind %d, execute %d\n", (int)duckdb_bind_int32(s, 1, 1),
         (int)duckdb_execute_prepared(s, NULL));
  duckdb_destroy_prepare(&s);
}

static void bindings(duckdb_connection con) {
  duckdb_prepared_statement s = NULL;
  CHECK(duckdb_prepare(
      con,
      "SELECT unnest([typeof($1)||'='||$1::VARCHAR, typeof($2)||'='||$2::VARCHAR, "
      "typeof($3)||'='||$3::VARCHAR, typeof($4)||'='||$4::VARCHAR, "
      "typeof($5)||'='||$5::VARCHAR, typeof($6)||'='||$6::VARCHAR]) AS v",
      &s));
  duckdb_hugeint huge = {5, -1};
  duckdb_uhugeint uhuge = {7, 1};
  duckdb_decimal decimal = {6, 2, {12345, 0}};
  duckdb_date date = {19782};
  duckdb_time time = {3661000001LL};
  duckdb_timestamp at = {1709168523000004LL};
  duckdb_interval span = {14, 3, 1000000};
  duckdb_result r;
  CHECK(duckdb_bind_boolean(s, 1, true));
  CHECK(duckdb_bind_int8(s, 2, -8));
  CHECK(duckdb_bind_int16(s, 3, -16));
  CHECK(duckdb_bind_int64(s, 4, -6400000000LL));
  CHECK(duckdb_bind_hugeint(s, 5, huge));
  CHECK(duckdb_bind_uhugeint(s, 6, uhuge));
  CHECK(duckdb_execute_prepared(s, &r));
  show_result(&r);
  CHECK(duckdb_bind_decimal(s, 1, decimal));
  CHECK(duckdb_bind_uint8(s, 2, 208));
  CHECK(duckdb_bind_uint16(s, 3, 60016));
  CHECK(duckdb_bind_uint32(s, 4, 4000000032u));
  CHECK(duckdb_bind_uint64(s, 5, 10000000000000000064ull));
  CHECK(duckdb_bind_float(s, 6, 0.5f));
  CHECK(duckdb_execute_prepared(s, &r));
  show_result(&r);
  CHECK(duckdb_bind_double(s, 1, -0.125));
  CHECK(duckdb_bind_date(s, 2, date));
  CHECK(duckdb_bind_time(s, 3, time));
  CHECK(duckdb_bind_timestamp(s, 4, at));
  CHECK(duckdb_bind_timestamp_tz(s, 5, at));
  CHECK(duckdb_bind_interval(s, 6, span));
  CHECK(duckdb_execute_prepared(s, &r));
  show_result(&r);
  duckdb_value items[2] = {duckdb_create_int32(3), duckdb_create_int32(4)};
  duckdb_logical_type integer = duckdb_create_logical_type(DUCKDB_TYPE_INTEGER);
  duckdb_value list = duckdb_create_list_value(integer, items, 2);
  CHECK(duckdb_bind_varchar(s, 1, "text"));
  CHECK(duckdb_bind_varchar_length(s, 2, "a piece of a longer text", 7));
  CHECK(duckdb_bind_blob(s, 3, "\0\1x", 3));
  CHECK(duckdb_bind_null(s, 4));
  CHECK(duckdb_bind_value(s, 5, list));
  CHECK(duckdb_bind_value(s, 6, items[1]));
  CHECK(duckdb_execute_prepared(s, &r));
  show_result(&r);
  printf("past the end %d\n", (int)duckdb_bind_null(s, 7));
  duckdb_destroy_value(&list);
  duckdb_destroy_value(&items[0]);
  duckdb_destroy_value(&items[1]);
  duckdb_destroy_logical_type(&integer);
  duckdb_destroy_prepare(&s);
}

static void extracted(duckdb_connection con) {
  duckdb_extracted_statements e = NULL;
  idx_t count = duckdb_extract_statements(
      con,
      "CREATE TABLE many(x INTEGER); INSERT INTO many VALUES (1), (2), (3); FROM many",
      &e);
  printf("extracted %d\n", (int)count);
  for (idx_t i = 0; i < count; i++) {
    duckdb_prepared_statement s = NULL;
    duckdb_result r;
    CHECK(duckdb_prepare_extracted_statement(con, e, i, &s));
    CHECK(duckdb_execute_prepared(s, &r));
    show_result(&r);
    duckdb_destroy_prepare(&s);
  }
  duckdb_destroy_extracted(&e);
  count = duckdb_extract_statements(con, "SELECT 1; SELEC", &e);
  printf("extracted %d: %.60s\n", (int)count, duckdb_extract_statements_error(e));
  duckdb_destroy_extracted(&e);
}

static void pending(duckdb_connection con) {
  duckdb_prepared_statement s = NULL;
  duckdb_pending_result p = NULL;
  duckdb_result r;
  CHECK(duckdb_prepare(con, "SELECT sum(x * 2)::BIGINT AS s FROM range(100000) t(x)",
                       &s));
  CHECK(duckdb_pending_prepared(s, &p));
  printf("before %d %d\n", (int)duckdb_execution_is_finished(con),
         (int)duckdb_pending_execute_check_state(p) == DUCKDB_PENDING_ERROR);
  int steps = 0;
  duckdb_pending_state state;
  do {
    state = duckdb_pending_execute_task(p);
    steps++;
  } while (!duckdb_pending_execution_is_finished(state));
  printf("finished %d after %s steps, check %d, error \"%s\"\n", (int)state,
         steps > 1 ? "several" : "no", (int)duckdb_pending_execute_check_state(p),
         duckdb_pending_error(p));
  CHECK(duckdb_execute_pending(p, &r));
  show_result(&r);
  duckdb_destroy_pending(&p);
  duckdb_destroy_prepare(&s);

  CHECK(
      duckdb_prepare(con, "SELECT x, 'row ' || x AS label FROM range(5000) t(x)", &s));
  CHECK(duckdb_pending_prepared_streaming(s, &p));
  CHECK(duckdb_execute_pending(p, &r));
  printf("streaming %d\n", (int)duckdb_result_is_streaming(r));
  duckdb_data_chunk chunk;
  idx_t rows = 0, chunks = 0;
  while ((chunk = duckdb_stream_fetch_chunk(r)) != NULL) {
    rows += duckdb_data_chunk_get_size(chunk);
    if (!chunks++) {
      show_chunk(chunk);
    }
    duckdb_destroy_data_chunk(&chunk);
  }
  printf("streamed %d rows in %d chunks\n", (int)rows, (int)chunks);
  duckdb_destroy_result(&r);
  duckdb_destroy_pending(&p);
  CHECK(duckdb_execute_prepared_streaming(s, &r));
  chunk = duckdb_stream_fetch_chunk(r);
  printf("streaming %d first %d\n", (int)duckdb_result_is_streaming(r),
         (int)duckdb_data_chunk_get_size(chunk));
  duckdb_destroy_data_chunk(&chunk);
  duckdb_destroy_result(&r);
  duckdb_destroy_prepare(&s);

  CHECK(duckdb_prepare(con, "SELECT error('stop ' || x) FROM range(3) t(x)", &s));
  CHECK(duckdb_pending_prepared(s, &p));
  while (!duckdb_pending_execution_is_finished(duckdb_pending_execute_task(p))) {
  }
  printf("pending failed: %.40s\n", duckdb_pending_error(p));
  printf("execute %d\n", (int)duckdb_execute_pending(p, &r));
  show_result(&r);
  duckdb_destroy_pending(&p);
  duckdb_destroy_prepare(&s);
}

/* An interrupt ends the query that is running, here between two of its tasks. */
static void interrupted(duckdb_connection con) {
  duckdb_prepared_statement s = NULL;
  duckdb_pending_result p = NULL;
  CHECK(duckdb_query(con,
                     "SET enable_progress_bar = true; SET enable_progress_bar_print "
                     "= false; SET progress_bar_time = 0",
                     NULL));
  duckdb_query_progress_type q = duckdb_query_progress(con);
  printf("progress %.1f %d %d\n", q.percentage, (int)q.rows_processed,
         (int)q.total_rows_to_process);
  CHECK(duckdb_prepare(con, "SELECT count(*) FROM range(3000000) a(x), range(3) b(y)",
                       &s));
  CHECK(duckdb_pending_prepared(s, &p));
  duckdb_pending_execute_task(p);
  duckdb_interrupt(con);
  duckdb_pending_state state;
  do {
    state = duckdb_pending_execute_task(p);
  } while (!duckdb_pending_execution_is_finished(state));
  printf("interrupted %d: %s\n", (int)state, duckdb_pending_error(p));
  duckdb_destroy_pending(&p);
  duckdb_destroy_prepare(&s);
  show_query(con, "SELECT 'still open' AS state");
}

int main(void) {
  duckdb_database db = NULL;
  duckdb_connection con = NULL;
  CHECK(duckdb_open(NULL, &db));
  CHECK(duckdb_connect(db, &con));
  CHECK(duckdb_query(con, "SET threads = 1; SET TimeZone = 'UTC'", NULL));
  show_query(con, types_sql);
  show_query(con, nested_sql);
  show_query(con, "SELECT x, CASE WHEN x % 2 = 0 THEN [x, x + 1] END AS l, "
                  "'text of row number ' || x AS t FROM range(4100) t(x)");
  show_query(con, "CREATE TABLE t(a INTEGER, b VARCHAR)");
  show_query(con, "INSERT INTO t VALUES (1, 'one'), (2, NULL)");
  show_query(con, "SELECT * FROM missing");
  printf("no result %d\n", (int)duckdb_query(con, "SELECT 1", NULL));
  legacy(con);
  indexed(con);
  statements(con);
  bindings(con);
  extracted(con);
  pending(con);
  interrupted(con);
  duckdb_disconnect(&con);
  duckdb_close(&db);
  printf("closed %d %d\n", con == NULL, db == NULL);
  configuration();
  files();
  return 0;
}
