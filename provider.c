/* Compile separately with the upstream DuckDB 1.2.2 include directory first. */
#include <duckdb.h>

#include "query_source.h"
#include <stdlib.h>
#include <string.h>

static void destroy(void *handle) {
  duckdb_destroy_result(handle);
  free(handle);
}
static void *chunk(void *handle, uint64_t index, bool sequential, uint64_t *size) {
  duckdb_result *result = handle;
  duckdb_data_chunk c = sequential ? duckdb_fetch_chunk(*result)
                                   : duckdb_result_get_chunk(*result, index);
  if (c)
    *size = duckdb_data_chunk_get_size(c);
  return c;
}
static void release(void *handle) {
  duckdb_data_chunk c = handle;
  duckdb_destroy_data_chunk(&c);
}
static const void *column(void *handle, uint64_t index, const uint64_t **validity) {
  duckdb_vector vector = duckdb_data_chunk_get_vector(handle, index);
  *validity = duckdb_vector_get_validity(vector);
  return duckdb_vector_get_data(vector);
}
static void *legacy(void *handle, uint64_t index, bool **mask) {
  *mask = duckdb_nullmask_data(handle, index);
  return duckdb_column_data(handle, index);
}

static char *text(void *handle, uint64_t col, uint64_t row, uint64_t *length) {
  duckdb_string str = duckdb_value_string(handle, col, row);
  *length = str.size;
  return str.data;
}
static void convert(void *handle, uint64_t col, uint64_t row, int type, void *out) {
  switch (type) {
#define ZD_CONVERT(name, T, tag)                                                       \
  case DUCKDB_TYPE_##tag: {                                                            \
    T value = duckdb_value_##name(handle, col, row);                                   \
    memcpy(out, &value, sizeof(value));                                                \
    break;                                                                             \
  }
    ZD_RESULT_TYPES(ZD_CONVERT)
#undef ZD_CONVERT
  }
}

int zd_query_122(duckdb_connection connection, const char *sql,
                 zd_query_source *source) {
  if (strcmp(duckdb_library_version(), "v1.2.2")) {
    if (!source)
      return DuckDBError;
    source->error = "DuckDB 1.2.2 required";
    source->error_type = DUCKDB_ERROR_INVALID_INPUT;
    return DuckDBError;
  }
  if (!source)
    return duckdb_query(connection, sql, NULL);
  duckdb_result *r = calloc(1, sizeof(*r));
  if (!r)
    goto oom;
  source->handle = r;
  source->destroy = destroy;
  if (duckdb_query(connection, sql, r) != DuckDBSuccess) {
    source->error = duckdb_result_error(r);
    source->error_type = duckdb_result_error_type(r);
    return DuckDBError;
  }
  source->columns = duckdb_column_count(r);
  source->rows = duckdb_row_count(r);
  source->changed = duckdb_rows_changed(r);
  source->chunks = duckdb_result_chunk_count(*r);
  source->statement = duckdb_result_statement_type(*r);
  source->return_type = duckdb_result_return_type(*r);
  source->schema = calloc(source->columns, sizeof(*source->schema));
  if (source->columns && !source->schema)
    goto oom;
  for (idx_t i = 0; i < source->columns; ++i) {
    zd_source_column *c = source->schema + i;
    c->name = duckdb_column_name(r, i);
    c->type = duckdb_column_type(r, i);
    if (c->type == DUCKDB_TYPE_DECIMAL) {
      duckdb_logical_type t = duckdb_column_logical_type(r, i);
      c->width = duckdb_decimal_width(t);
      c->scale = duckdb_decimal_scale(t);
      duckdb_destroy_logical_type(&t);
    }
    if (!zd_supported_column(c)) {
      source->error = "Unsupported result column type";
      source->error_type = DUCKDB_ERROR_NOT_IMPLEMENTED;
      return DuckDBError;
    }
  }
  source->chunk = chunk;
  source->release = release;
  source->column = column;
  source->legacy = legacy;
  source->convert = convert;
  source->text = text;
  source->free_text = duckdb_free;
  return DuckDBSuccess;
oom:
  source->error = "Unable to allocate DuckDB result";
  source->error_type = DUCKDB_ERROR_OUT_OF_MEMORY;
  return DuckDBError;
}
