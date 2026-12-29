/* A provider owns the query and lends flat buffers to the reader, or with FETCH gives
 * it whole chunks. Only plain C data crosses this boundary. Engine handles stay in the
 * provider. */
#ifndef ZIRAN_DUCKDB_QUERY_SOURCE_H
#define ZIRAN_DUCKDB_QUERY_SOURCE_H
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

typedef struct {
  const char *name;
  int type;
  uint8_t width, scale;
  struct _duckdb_logical_type *logical; /* The whole type, if the provider has it. */
} zd_source_column;

/* The three ways to fetch a chunk. */
enum { ZD_FETCH_AT, ZD_FETCH_NEXT, ZD_FETCH_STREAM };

typedef struct {
  void *handle;
  const char *error;
  int error_type, statement, return_type;
  uint64_t columns, rows, changed, chunks;
  zd_source_column *schema;
  void (*destroy)(void *);
  void *(*chunk)(void *, uint64_t, bool, uint64_t *);
  void (*release)(void *);
  const void *(*column)(void *, uint64_t, const uint64_t **);
  void (*convert)(void *, uint64_t, uint64_t, int, void *);
  char *(*text)(void *, uint64_t, uint64_t, uint64_t *);
  void (*free_text)(void *);
  void *(*legacy)(void *, uint64_t, bool **);
  void *(*fetch)(void *, uint64_t, int);
  bool streaming;
} zd_query_source;

static inline void zd_release_source(zd_query_source *s) {
  if (s->destroy) {
    s->destroy(s->handle);
  }
  free(s->schema);
}

static inline bool zd_supported_column(const zd_source_column *c) {
  if (c->logical) {
    return true;
  }
  if (c->type == DUCKDB_TYPE_DECIMAL) {
    return c->width && c->width <= 38 && c->scale <= c->width;
  }
  return (c->type >= DUCKDB_TYPE_BOOLEAN && c->type <= DUCKDB_TYPE_BLOB) ||
         c->type == DUCKDB_TYPE_UHUGEINT;
}

#define ZD_RESULT_TYPES(X)                                                             \
  X(boolean, bool, BOOLEAN)                                                            \
  X(int8, int8_t, TINYINT)                                                             \
  X(int16, int16_t, SMALLINT)                                                          \
  X(int32, int32_t, INTEGER)                                                           \
  X(int64, int64_t, BIGINT)                                                            \
  X(uint8, uint8_t, UTINYINT)                                                          \
  X(uint16, uint16_t, USMALLINT)                                                       \
  X(uint32, uint32_t, UINTEGER)                                                        \
  X(uint64, uint64_t, UBIGINT)                                                         \
  X(hugeint, duckdb_hugeint, HUGEINT)                                                  \
  X(uhugeint, duckdb_uhugeint, UHUGEINT)                                               \
  X(float, float, FLOAT)                                                               \
  X(double, double, DOUBLE)                                                            \
  X(date, duckdb_date, DATE)                                                           \
  X(time, duckdb_time, TIME)                                                           \
  X(timestamp, duckdb_timestamp, TIMESTAMP)                                            \
  X(interval, duckdb_interval, INTERVAL)
#endif
