/* Identical SQL and assertions for the direct library and the C99 reader. */
static void materialized_results(void) {
  duckdb_database db = NULL;
  duckdb_connection con = NULL;
  duckdb_result r;
  assert(duckdb_open(NULL, &db) == DuckDBSuccess);
  assert(duckdb_connect(db, &con) == DuckDBSuccess);
  assert(duckdb_query(con, "SET threads=1", NULL) == DuckDBSuccess);
  assert(duckdb_query(con, "CREATE TABLE t(i BIGINT)", &r) == DuckDBSuccess);
  assert(duckdb_result_statement_type(r) == DUCKDB_STATEMENT_TYPE_CREATE);
  duckdb_destroy_result(&r);
  assert(duckdb_query(con, "INSERT INTO t SELECT i FROM range(4101) s(i)", &r) ==
         DuckDBSuccess);
  assert(duckdb_result_return_type(r) == DUCKDB_RESULT_TYPE_CHANGED_ROWS);
  assert(duckdb_rows_changed(&r) == 4101);
  duckdb_destroy_result(&r);
  const char *sql =
      "SELECT i AS id, CASE WHEN i%3=0 THEN NULL ELSE 'long string number ' || i END "
      "AS label, i::DECIMAL(9,2) AS amount FROM t ORDER BY i";
  assert(duckdb_query(con, sql, &r) == DuckDBSuccess);
  assert(!duckdb_result_error(&r) &&
         duckdb_result_error_type(&r) == DUCKDB_ERROR_INVALID);
  assert(duckdb_result_statement_type(r) == DUCKDB_STATEMENT_TYPE_SELECT);
  assert(duckdb_result_return_type(r) == DUCKDB_RESULT_TYPE_QUERY_RESULT);
  assert(!duckdb_result_is_streaming(r) && duckdb_rows_changed(&r) == 0);
  assert(duckdb_column_count(&r) == 3 && duckdb_row_count(&r) == 4101);
  assert(!strcmp(duckdb_column_name(&r, 1), "label") && !duckdb_column_name(&r, 3));
  assert(duckdb_column_type(&r, 0) == DUCKDB_TYPE_BIGINT &&
         duckdb_column_type(&r, 3) == DUCKDB_TYPE_INVALID);
  duckdb_logical_type type = duckdb_column_logical_type(&r, 2);
  assert(duckdb_result_chunk_count(r) == 3 && !duckdb_result_get_chunk(r, 3));
  duckdb_data_chunk c = duckdb_result_get_chunk(r, 2);
  assert(duckdb_data_chunk_get_size(c) == 5);
  assert(((int32_t *)duckdb_vector_get_data(duckdb_data_chunk_get_vector(c, 2)))[1] ==
         409700);
  duckdb_vector v = duckdb_data_chunk_get_vector(c, 1);
  assert(!duckdb_validity_row_is_valid(duckdb_vector_get_validity(v), 2));
  duckdb_string_t *strings = duckdb_vector_get_data(v);
  assert(duckdb_string_t_length(strings[0]) == 23 &&
         !memcmp(duckdb_string_t_data(strings), "long string number 4096", 23));
#ifdef ZIRAN_DUCKDB_PROVIDER
  duckdb_destroy_result(&r);
  assert(!memcmp(duckdb_string_t_data(strings), "long string number 4096", 23));
#endif
  duckdb_destroy_data_chunk(&c);
  duckdb_destroy_result(&r);
  assert(duckdb_decimal_width(type) == 9 && duckdb_decimal_scale(type) == 2);
  duckdb_destroy_logical_type(&type);
  assert(duckdb_query(con, sql, &r) == DuckDBSuccess);
  idx_t n = 0;
  while ((c = duckdb_fetch_chunk(r))) {
    int64_t *ids = duckdb_vector_get_data(duckdb_data_chunk_get_vector(c, 0));
    for (idx_t j = 0; j < duckdb_data_chunk_get_size(c); j++)
      assert(ids[j] == (int64_t)n++);
    duckdb_destroy_data_chunk(&c);
  }
  assert(n == 4101);
  duckdb_destroy_result(&r);
  assert(duckdb_query(con, sql, &r) == DuckDBSuccess);
  assert(duckdb_value_is_null(&r, 1, 2049) && !duckdb_value_is_null(&r, 1, 2048));
  assert(!duckdb_value_varchar(&r, 1, 2049));
  assert(duckdb_value_int32(&r, 0, 2048) == 2048 &&
         duckdb_value_int64(&r, 0, 4101) == 0);
  assert(((int64_t *)duckdb_column_data(&r, 0))[4100] == 4100 &&
         duckdb_nullmask_data(&r, 1)[3]);
  assert(!duckdb_result_chunk_count(r) && !duckdb_result_get_chunk(r, 0));
  duckdb_string borrowed = duckdb_value_string_internal(&r, 1, 1);
  assert(borrowed.size == 20 && !strcmp(borrowed.data, "long string number 1"));
  assert(!strcmp(duckdb_value_varchar_internal(&r, 1, 2), "long string number 2"));
  duckdb_string owned = duckdb_value_string(&r, 1, 4096);
  char *number = duckdb_value_varchar(&r, 0, 4097);
  duckdb_destroy_result(&r);
  assert(owned.size == 23 && !strcmp(owned.data, "long string number 4096") &&
         !strcmp(number, "4097"));
  duckdb_free(owned.data);
  duckdb_free(number);
  assert(
      duckdb_query(
          con,
          "SELECT true, -7::TINYINT, -300::SMALLINT, -40000::INTEGER, "
          "-5000000000::BIGINT, 250::UTINYINT, 60000::USMALLINT, 4000000000::UINTEGER, "
          "10000000000000000000::UBIGINT, 1.5::FLOAT, 2.25::DOUBLE, -3::HUGEINT, "
          "18446744073709551616::UHUGEINT, -12.34::DECIMAL(8,2), DATE '1969-12-31', "
          "TIME '00:00:01', TIMESTAMP '1970-01-01 00:00:02', INTERVAL '3 days', "
          "from_hex('410042'), NULL::INTEGER",
          &r) == DuckDBSuccess);
  assert(duckdb_value_boolean(&r, 0, 0));
  assert(duckdb_value_int8(&r, 1, 0) == -7 && duckdb_value_int16(&r, 2, 0) == -300);
  assert(duckdb_value_int32(&r, 3, 0) == -40000 &&
         duckdb_value_int64(&r, 4, 0) == -5000000000LL);
  assert(duckdb_value_uint8(&r, 5, 0) == 250 && duckdb_value_uint16(&r, 6, 0) == 60000);
  assert(duckdb_value_uint32(&r, 7, 0) == 4000000000U &&
         duckdb_value_uint64(&r, 8, 0) == 10000000000000000000ULL);
  assert(duckdb_value_float(&r, 9, 0) == 1.5 && duckdb_value_double(&r, 10, 0) == 2.25);
  assert(duckdb_value_hugeint(&r, 11, 0).upper == -1 &&
         duckdb_value_uhugeint(&r, 12, 0).upper == 1);
  duckdb_decimal d = duckdb_value_decimal(&r, 13, 0);
  assert(d.width == 8 && d.scale == 2 && (int64_t)d.value.lower == -1234);
  assert(duckdb_value_date(&r, 14, 0).days == -1 &&
         duckdb_value_time(&r, 15, 0).micros == 1000000);
  assert(duckdb_value_timestamp(&r, 16, 0).micros == 2000000 &&
         duckdb_value_interval(&r, 17, 0).days == 3);
  duckdb_blob blob = duckdb_value_blob(&r, 18, 0);
  assert(duckdb_value_int32(&r, 19, 0) == 0 && duckdb_value_is_null(&r, 19, 0));
  duckdb_destroy_result(&r);
  assert(blob.size == 3 && !memcmp(blob.data, "A\0B", 3));
  duckdb_free(blob.data);
  assert(duckdb_query(con, "SELECT i FROM t WHERE false", &r) == DuckDBSuccess);
  assert(!duckdb_row_count(&r) && duckdb_column_count(&r) == 1 &&
         !duckdb_fetch_chunk(r));
  duckdb_destroy_result(&r);
  assert(duckdb_query(con, "SELECT * FROM absent_table", &r) == DuckDBError);
  assert(duckdb_result_error_type(&r) == DUCKDB_ERROR_CATALOG &&
         strstr(duckdb_result_error(&r), "absent_table"));
  duckdb_destroy_result(&r);
#ifdef ZIRAN_DUCKDB_PROVIDER
  assert(duckdb_query(con, "SELECT [1,2]", &r) == DuckDBError);
  assert(duckdb_result_error_type(&r) == DUCKDB_ERROR_NOT_IMPLEMENTED);
  duckdb_destroy_result(&r);
#endif
  duckdb_disconnect(&con);
  duckdb_close(&db);
}
