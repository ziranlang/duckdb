/* Print values, vectors and results the same way natively and on ZX. */
#include <duckdb.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(call) check((call) == DuckDBSuccess, #call, __LINE__)

static void check(int ok, const char *call, int line) {
  if (!ok) {
    printf("FAILED line %d: %s\n", line, call);
    exit(1);
  }
}

static inline void show_text(const char *text, idx_t length, int hex) {
  for (idx_t i = 0; i < length; i++) {
    unsigned char c = (unsigned char)text[i];
    if (hex) {
      printf("%02x", c);
    } else {
      putchar(c);
    }
  }
}

/* One row of a vector, with its nested values. */
static inline void show_cell(duckdb_vector v, idx_t row) {
  duckdb_logical_type t = duckdb_vector_get_column_type(v);
  duckdb_type id = duckdb_get_type_id(t), unit = id;
  uint8_t *data = duckdb_vector_get_data(v);
  if (id == DUCKDB_TYPE_ENUM) {
    unit = duckdb_enum_internal_type(t);
  } else if (id == DUCKDB_TYPE_DECIMAL) {
    unit = duckdb_decimal_internal_type(t);
  }
  if (!duckdb_validity_row_is_valid(duckdb_vector_get_validity(v), row)) {
    printf("null");
    duckdb_destroy_logical_type(&t);
    return;
  }
  switch (unit) {
  case DUCKDB_TYPE_BOOLEAN:
    printf("%s", ((bool *)data)[row] ? "true" : "false");
    break;
  case DUCKDB_TYPE_TINYINT:
    printf("%d", ((int8_t *)data)[row]);
    break;
  case DUCKDB_TYPE_UTINYINT:
    printf("%u", (unsigned)data[row]);
    break;
  case DUCKDB_TYPE_SMALLINT:
    printf("%d", ((int16_t *)data)[row]);
    break;
  case DUCKDB_TYPE_USMALLINT:
    printf("%u", (unsigned)((uint16_t *)data)[row]);
    break;
  case DUCKDB_TYPE_INTEGER:
  case DUCKDB_TYPE_DATE:
    printf("%d", (int)((int32_t *)data)[row]);
    break;
  case DUCKDB_TYPE_UINTEGER:
    printf("%u", (unsigned)((uint32_t *)data)[row]);
    break;
  case DUCKDB_TYPE_FLOAT:
    printf("%.4f", (double)((float *)data)[row]);
    break;
  case DUCKDB_TYPE_DOUBLE:
    printf("%.6f", ((double *)data)[row]);
    break;
  case DUCKDB_TYPE_UUID:
  case DUCKDB_TYPE_HUGEINT:
  case DUCKDB_TYPE_UHUGEINT:
  case DUCKDB_TYPE_INTERVAL: {
    uint64_t words[2];
    memcpy(words, data + row * 16, 16);
    printf("%016llx%016llx", (unsigned long long)words[1],
           (unsigned long long)words[0]);
    break;
  }
  case DUCKDB_TYPE_VARCHAR:
  case DUCKDB_TYPE_BLOB:
  case DUCKDB_TYPE_BIT:
  case DUCKDB_TYPE_VARINT: {
    duckdb_string_t *s = (duckdb_string_t *)data + row;
    show_text(duckdb_string_t_data(s), duckdb_string_t_length(*s),
              unit != DUCKDB_TYPE_VARCHAR);
    break;
  }
  case DUCKDB_TYPE_LIST:
  case DUCKDB_TYPE_MAP: {
    duckdb_list_entry e = ((duckdb_list_entry *)data)[row];
    printf("[");
    for (idx_t i = 0; i < e.length; i++) {
      printf(i ? "," : "");
      show_cell(duckdb_list_vector_get_child(v), e.offset + i);
    }
    printf("]");
    break;
  }
  case DUCKDB_TYPE_ARRAY: {
    idx_t size = duckdb_array_type_array_size(t);
    printf("(");
    for (idx_t i = 0; i < size; i++) {
      printf(i ? "," : "");
      show_cell(duckdb_array_vector_get_child(v), row * size + i);
    }
    printf(")");
    break;
  }
  case DUCKDB_TYPE_STRUCT:
  case DUCKDB_TYPE_UNION: {
    idx_t count = duckdb_struct_type_child_count(t);
    printf("{");
    for (idx_t i = 0; i < count; i++) {
      char *name = duckdb_struct_type_child_name(t, i);
      printf("%s%s:", i ? "," : "", name);
      show_cell(duckdb_struct_vector_get_child(v, i), row);
      duckdb_free(name);
    }
    printf("}");
    break;
  }
  default:
    printf("%lld", (long long)((int64_t *)data)[row]);
  }
  if (id == DUCKDB_TYPE_ENUM) {
    uint32_t index = unit == DUCKDB_TYPE_UTINYINT ? data[row] : 0;
    char *name = duckdb_enum_dictionary_value(t, index);
    printf("=%s", name);
    duckdb_free(name);
  }
  duckdb_destroy_logical_type(&t);
}

static inline void show_chunk(duckdb_data_chunk chunk) {
  idx_t rows = duckdb_data_chunk_get_size(chunk);
  idx_t columns = duckdb_data_chunk_get_column_count(chunk);
  for (idx_t row = 0; row < rows && row < 6; row++) {
    for (idx_t col = 0; col < columns; col++) {
      printf(col ? " | " : "  ");
      show_cell(duckdb_data_chunk_get_vector(chunk, col), row);
    }
    printf("\n");
  }
  if (rows > 6) {
    printf("  ... %d rows\n", (int)rows);
  }
}

/* Read a result to its end and destroy it. */
static inline void show_result(duckdb_result *result) {
  const char *error = duckdb_result_error(result);
  if (error) {
    printf("  error %d: %s\n", (int)duckdb_result_error_type(result), error);
  }
  idx_t columns = duckdb_column_count(result);
  for (idx_t i = 0; i < columns; i++) {
    printf("%s%s:%d", i ? ", " : "  ", duckdb_column_name(result, i),
           (int)duckdb_column_type(result, i));
  }
  if (!error) {
    printf(" rows=%d changed=%d chunks=%d statement=%d return=%d streaming=%d\n",
           (int)duckdb_row_count(result), (int)duckdb_rows_changed(result),
           (int)duckdb_result_chunk_count(*result),
           (int)duckdb_result_statement_type(*result),
           (int)duckdb_result_return_type(*result),
           (int)duckdb_result_is_streaming(*result));
  }
  duckdb_data_chunk chunk;
  while ((chunk = duckdb_fetch_chunk(*result)) != NULL) {
    show_chunk(chunk);
    duckdb_destroy_data_chunk(&chunk);
  }
  duckdb_destroy_result(result);
}

static inline void show_query(duckdb_connection con, const char *sql) {
  duckdb_result result;
  duckdb_state state = duckdb_query(con, sql, &result);
  printf("%s -> %d\n", sql, (int)state);
  show_result(&result);
}

static inline void show_value(const char *label, duckdb_value value) {
  char *text = value ? duckdb_get_varchar(value) : NULL;
  printf("%s: %s type=%d\n", label, text ? text : "none",
         value ? (int)duckdb_get_type_id(duckdb_get_value_type(value)) : -1);
  duckdb_free(text);
  duckdb_destroy_value(&value);
}
