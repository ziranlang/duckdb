/* The portable reader must never dispatch through missing provider callbacks
 * after an error, a rejected transfer, or destruction. Successful SQL queries
 * are checked separately against the native provider in query_results.h. */
#include <duckdb.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <string.h>

static void unreadable(duckdb_result *r) {
  assert(duckdb_column_count(r) == 0 && duckdb_row_count(r) == 0);
  assert(duckdb_rows_changed(r) == 0 && duckdb_result_chunk_count(*r) == 0);
  assert(!duckdb_result_is_streaming(*r));
  assert(duckdb_result_statement_type(*r) == DUCKDB_STATEMENT_TYPE_INVALID);
  assert(duckdb_result_return_type(*r) == DUCKDB_RESULT_TYPE_INVALID);
  assert(!duckdb_column_name(r, 0) && !duckdb_column_logical_type(r, 0));
  assert(duckdb_column_type(r, 0) == DUCKDB_TYPE_INVALID);
  assert(!duckdb_column_data(r, 0) && !duckdb_nullmask_data(r, 0));
  assert(!duckdb_fetch_chunk(*r) && !duckdb_result_get_chunk(*r, 0));
  assert(!duckdb_value_is_null(r, 0, 0) && !duckdb_value_boolean(r, 0, 0));
  assert(!duckdb_value_int8(r, 0, 0) && !duckdb_value_uint8(r, 0, 0));
  assert(!duckdb_value_int16(r, 0, 0) && !duckdb_value_uint16(r, 0, 0));
  assert(!duckdb_value_int32(r, 0, 0) && !duckdb_value_uint32(r, 0, 0));
  assert(!duckdb_value_int64(r, 0, 0) && !duckdb_value_uint64(r, 0, 0));
  duckdb_hugeint h = duckdb_value_hugeint(r, 0, 0);
  duckdb_uhugeint u = duckdb_value_uhugeint(r, 0, 0);
  assert(!h.upper && !h.lower && !u.upper && !u.lower);
  assert(duckdb_value_float(r, 0, 0) == 0 && duckdb_value_double(r, 0, 0) == 0);
  duckdb_decimal d = duckdb_value_decimal(r, 0, 0);
  assert(!d.width && !d.scale && !d.value.upper && !d.value.lower);
  assert(!duckdb_value_date(r, 0, 0).days && !duckdb_value_time(r, 0, 0).micros);
  assert(!duckdb_value_timestamp(r, 0, 0).micros);
  duckdb_interval span = duckdb_value_interval(r, 0, 0);
  assert(!span.months && !span.days && !span.micros);
  duckdb_blob blob = duckdb_value_blob(r, 0, 0);
  duckdb_string copy = duckdb_value_string(r, 0, 0);
  duckdb_string view = duckdb_value_string_internal(r, 0, 0);
  assert(!blob.data && !blob.size && !copy.data && !copy.size && !view.data && !view.size);
  assert(!duckdb_value_varchar(r, 0, 0) && !duckdb_value_varchar_internal(r, 0, 0));
}

int main(void) {
  zd_query_source source = {0};
  duckdb_result result;
  assert(ziran_duckdb_adopt_result(&source, &result) == DuckDBError);
  unreadable(&result);
  source.error = "query interrupted";
  source.error_type = DUCKDB_ERROR_INTERRUPT;
  assert(ziran_duckdb_adopt_result(&source, &result) == DuckDBSuccess);
  assert(!source.error && result.internal_data);
  unreadable(&result);
  assert(duckdb_result_error_type(&result) == DUCKDB_ERROR_INTERRUPT);
  assert(!strcmp(duckdb_result_error(&result), "query interrupted"));
  duckdb_destroy_result(&result);
  assert(!duckdb_result_error(&result));
  assert(duckdb_result_error_type(&result) == DUCKDB_ERROR_INVALID);
  unreadable(&result);
  duckdb_destroy_result(&result);
  return 0;
}
