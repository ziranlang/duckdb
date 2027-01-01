/* Rows that an appender collects, and single values of results. */
#include "show.h"

static duckdb_connection con;

static void run(const char *sql) {
  CHECK(duckdb_query(con, sql, NULL));
}

static duckdb_appender open_table(const char *table) {
  duckdb_appender a = NULL;
  CHECK(duckdb_appender_create(con, NULL, table, &a));
  return a;
}

static void show_state(const char *what, duckdb_state state, duckdb_appender a) {
  const char *error = duckdb_appender_error(a);
  printf("%s: %d, %s\n", what, (int)state, error ? error : "no error");
}

/* More rows than DuckDB adds at once, with texts of all sizes and nulls everywhere. */
static void many(void) {
  char text[80];
  run("CREATE TABLE many(big BIGINT, small INTEGER, tiny UTINYINT, real DOUBLE, "
      "single DOUBLE, name VARCHAR, data BLOB, flag BOOLEAN, day DATE, same FLOAT)");
  duckdb_appender a = open_table("many");
  for (int i = 0; i < 9000; i++) {
    for (int k = 0; k < 80; k++) {
      text[k] = (char)('a' + (i + k) % 26);
    }
    CHECK(duckdb_appender_begin_row(a));
    CHECK(i % 7 ? duckdb_append_int32(a, i * -5) : duckdb_append_null(a));
    CHECK(i % 5 ? duckdb_append_int64(a, i * 3) : duckdb_append_null(a));
    CHECK(duckdb_append_uint16(a, (uint16_t)(i % 256)));
    CHECK(i % 3 ? duckdb_append_uint32(a, 4000000000u) : duckdb_append_int8(a, -3));
    CHECK(duckdb_append_float(a, (float)i * 0.25f));
    CHECK(i % 11 ? duckdb_append_varchar_length(a, text, (idx_t)(i % 80))
                 : duckdb_append_null(a));
    CHECK(duckdb_append_blob(a, text + 1, (idx_t)(i % 30)));
    CHECK(duckdb_append_bool(a, i % 2));
    CHECK(duckdb_append_date(a, (duckdb_date){i}));
    CHECK(duckdb_append_float(a, (float)i / 3));
    CHECK(duckdb_appender_end_row(a));
    if (i == 2500) {
      CHECK(duckdb_appender_flush(a));
      show_query(con, "SELECT count(*), max(rowid) FROM many");
    }
  }
  show_query(con, "SELECT count(*), max(rowid) FROM many");
  CHECK(duckdb_appender_destroy(&a));
  show_query(con, "SELECT count(*), count(big), count(name), sum(big), sum(small), "
                  "sum(tiny), sum(real), sum(single), sum(strlen(name)) FROM many");
  show_query(con,
             "SELECT md5(string_agg(concat_ws('|', big, small, tiny, real, single, "
             "name, data, flag, day, same), ';' ORDER BY rowid)) FROM many");
  show_query(con, "FROM many WHERE rowid IN (0, 1, 13, 2047, 2048, 2501, 8999)");
}

/* Values that only DuckDB converts, in the middle of a row. */
static void conversions(void) {
  run("CREATE TABLE mixed(id INTEGER, day DATE, price DECIMAL(8, 2), name VARCHAR "
      "DEFAULT"
      " 'nobody', n SMALLINT)");
  duckdb_appender a = open_table("mixed");
  for (int i = 0; i < 30; i++) {
    CHECK(duckdb_append_int32(a, i));
    CHECK(i == 10 ? duckdb_append_varchar(a, "2024-02-29") : duckdb_append_null(a));
    CHECK(i > 20 ? duckdb_append_double(a, i * 1.25) : duckdb_append_null(a));
    CHECK(i == 15 ? duckdb_append_default(a)
                  : duckdb_append_varchar(a, "a longer name"));
    CHECK(duckdb_append_int32(a, i));
    CHECK(duckdb_appender_end_row(a));
  }
  CHECK(duckdb_appender_close(a));
  CHECK(duckdb_appender_destroy(&a));
  show_query(con, "FROM mixed WHERE id > 8 AND id < 17 OR id > 27");
  a = open_table("mixed");
  CHECK(duckdb_append_int32(a, 100));
  CHECK(duckdb_append_date(a, (duckdb_date){5}));
  show_state("a text that is no number", duckdb_append_varchar(a, "much"), a);
  CHECK(duckdb_append_null(a));
  CHECK(duckdb_append_varchar(a, "x"));
  show_state("a number that is too large", duckdb_append_int32(a, 70000), a);
  CHECK(duckdb_append_int64(a, -7));
  CHECK(duckdb_appender_end_row(a));
  CHECK(duckdb_appender_destroy(&a));
  show_query(con, "FROM mixed WHERE id = 100");
}

static void mistakes(void) {
  run("CREATE TABLE pairs(a INTEGER, b VARCHAR)");
  duckdb_appender a = open_table("pairs");
  CHECK(duckdb_append_int32(a, 1));
  CHECK(duckdb_append_varchar(a, "one"));
  CHECK(duckdb_appender_end_row(a));
  CHECK(duckdb_append_int32(a, 2));
  show_state("a row that is too short", duckdb_appender_end_row(a), a);
  show_state("flush in a row", duckdb_appender_flush(a), a);
  CHECK(duckdb_append_varchar(a, "two, with a longer text"));
  show_state("a value too many", duckdb_append_int32(a, 3), a);
  CHECK(duckdb_appender_end_row(a));
  show_state("flush", duckdb_appender_flush(a), a);
  CHECK(duckdb_append_int32(a, 3));
  printf("destroyed: %d\n", (int)duckdb_appender_destroy(&a));
  printf("again: %d\n", (int)duckdb_appender_destroy(&a));
  show_query(con, "FROM pairs");
  printf("without an appender: %d %d %d %d\n", (int)duckdb_append_int32(NULL, 1),
         (int)duckdb_append_varchar(NULL, "a"), (int)duckdb_append_null(NULL),
         (int)duckdb_appender_end_row(NULL));
}

/* Rows of a chunk come before the rows that wait. */
static void chunks(void) {
  duckdb_logical_type types[] = {duckdb_create_logical_type(DUCKDB_TYPE_INTEGER),
                                 duckdb_create_logical_type(DUCKDB_TYPE_VARCHAR)};
  duckdb_data_chunk c = duckdb_create_data_chunk(types, 2);
  duckdb_appender a = open_table("pairs");
  CHECK(duckdb_append_int32(a, 10));
  CHECK(duckdb_append_varchar(a, "waits"));
  CHECK(duckdb_appender_end_row(a));
  CHECK(duckdb_append_int32(a, 11));
  for (int i = 0; i < 40; i++) {
    ((int32_t *)duckdb_vector_get_data(duckdb_data_chunk_get_vector(c, 0)))[i] = 20 + i;
    duckdb_vector_assign_string_element_len(duckdb_data_chunk_get_vector(c, 1),
                                            (idx_t)i, "a text of the chunk, in parts",
                                            (idx_t)(i % 30));
  }
  duckdb_data_chunk_set_size(c, 40);
  CHECK(duckdb_append_data_chunk(a, c));
  CHECK(duckdb_append_varchar(a, "waits too, but for longer"));
  CHECK(duckdb_appender_end_row(a));
  CHECK(duckdb_appender_destroy(&a));
  show_query(con, "SELECT rowid, * FROM pairs");
  duckdb_destroy_data_chunk(&c);
  duckdb_destroy_logical_type(&types[0]);
  duckdb_destroy_logical_type(&types[1]);
}

static void chosen_columns(void) {
  run("CREATE TABLE wide(a INTEGER, b INTEGER DEFAULT 5, c VARCHAR DEFAULT 'none')");
  duckdb_appender a = open_table("wide");
  CHECK(duckdb_append_int32(a, 1));
  CHECK(duckdb_append_int32(a, 2));
  CHECK(duckdb_append_varchar(a, "three"));
  CHECK(duckdb_appender_end_row(a));
  CHECK(duckdb_appender_add_column(a, "c"));
  CHECK(duckdb_appender_add_column(a, "a"));
  for (int i = 0; i < 3; i++) {
    CHECK(duckdb_append_varchar(a, "chosen"));
    CHECK(duckdb_append_int32(a, i));
    CHECK(duckdb_appender_end_row(a));
  }
  CHECK(duckdb_appender_clear_columns(a));
  CHECK(duckdb_append_int32(a, 7));
  CHECK(duckdb_append_default(a));
  CHECK(duckdb_append_default(a));
  CHECK(duckdb_appender_end_row(a));
  CHECK(duckdb_appender_destroy(&a));
  show_query(con, "FROM wide");
}

/* DuckDB looks at keys when it adds many rows. The mistake appears in the same call. */
static void duplicates(void) {
  run("CREATE TABLE keys(id INTEGER PRIMARY KEY)");
  duckdb_appender a = open_table("keys");
  for (int i = 0; i < 300000; i++) {
    CHECK(duckdb_append_int32(a, i == 150000 ? 149 : i));
    if (duckdb_appender_end_row(a) == DuckDBError) {
      printf("row %d: %s\n", i, duckdb_appender_error(a));
      break;
    }
  }
  printf("destroyed: %d\n", (int)duckdb_appender_destroy(&a));
  show_query(con, "SELECT count(*) FROM keys");
}

static void single_values(void) {
  duckdb_result r;
  CHECK(duckdb_query(
      con,
      "SELECT * FROM (VALUES (1::TINYINT, 2::SMALLINT, 3::INTEGER, 4::BIGINT, "
      "5::UTINYINT, 6::USMALLINT, 7::UINTEGER, 8::UBIGINT, 9::HUGEINT, 1.5::FLOAT, "
      "2.75::DOUBLE, true, 'twelve', DATE '2024-02-29', 12.34::DECIMAL(6,2)), "
      "(-128, -32768, -2147483648, -9223372036854775808, 255, 65535, 4294967295, "
      "18446744073709551615, -170141183460469231731687303715884105727, -3.75, 1e15, "
      "false, 'a text that is longer than twelve', DATE '1900-01-01', -9999.99), "
      "(NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, "
      "NULL, NULL)) ORDER BY 1 DESC NULLS LAST",
      &r));
  for (idx_t row = 0; row < 4; row++) {
    for (idx_t col = 0; col < 16; col++) {
      duckdb_hugeint huge = duckdb_value_hugeint(&r, col, row);
      char *text = duckdb_value_varchar(&r, col, row);
      duckdb_string string = duckdb_value_string(&r, col, row);
      printf("%d,%d null %d: %d %d %d %" PRId64 " %u %u %u %" PRIu64, (int)row,
             (int)col, duckdb_value_is_null(&r, col, row),
             duckdb_value_int8(&r, col, row), duckdb_value_int16(&r, col, row),
             (int)duckdb_value_int32(&r, col, row), duckdb_value_int64(&r, col, row),
             (unsigned)duckdb_value_uint8(&r, col, row),
             (unsigned)duckdb_value_uint16(&r, col, row),
             (unsigned)duckdb_value_uint32(&r, col, row),
             duckdb_value_uint64(&r, col, row));
      printf(" %" PRId64 ":%" PRIu64 " %.4f %.4f %d %d \"%s\" \"%s\" %d\n", huge.upper,
             huge.lower, (double)duckdb_value_float(&r, col, row),
             duckdb_value_double(&r, col, row), duckdb_value_boolean(&r, col, row),
             (int)duckdb_value_date(&r, col, row).days, text ? text : "no text",
             string.data ? string.data : "no text", (int)string.size);
      duckdb_free(text);
      duckdb_free(string.data);
    }
  }
  duckdb_destroy_result(&r);
}

int main(void) {
  duckdb_database base;
  CHECK(duckdb_open(NULL, &base));
  CHECK(duckdb_connect(base, &con));
  run("SET threads = 1");
  many();
  conversions();
  mistakes();
  chunks();
  chosen_columns();
  duplicates();
  single_values();
  duckdb_disconnect(&con);
  duckdb_close(&base);
  return 0;
}
