/* DuckDB 1.2.2 client value interface. See LICENSE.duckdb. */
#ifndef ZIRAN_DUCKDB_H
#define ZIRAN_DUCKDB_H
#include <math.h>
#include <string.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include "../time/gregorian.h"
typedef uint64_t idx_t;

typedef struct {
  int32_t days;
} duckdb_date;

typedef struct {
  int32_t year;
  int8_t month;
  int8_t day;
} duckdb_date_struct;

//! Time is stored as microseconds since 00:00:00
//! Use the duckdb_from_time/duckdb_to_time function to extract individual information
typedef struct {
  int64_t micros;
} duckdb_time;

typedef struct {
  int8_t hour;
  int8_t min;
  int8_t sec;
  int32_t micros;
} duckdb_time_struct;

//! TIME_TZ is stored as 40 bits for int64_t micros, and 24 bits for int32_t offset
typedef struct {
  uint64_t bits;
} duckdb_time_tz;

typedef struct {
  duckdb_time_struct time;
  int32_t offset;
} duckdb_time_tz_struct;

//! TIMESTAMP values are stored as microseconds since 1970-01-01.
//! Use the duckdb_from_timestamp and duckdb_to_timestamp functions to extract
//! individual information.
typedef struct {
  int64_t micros;
} duckdb_timestamp;

//! TIMESTAMP_S values are stored as seconds since 1970-01-01.
typedef struct {
  int64_t seconds;
} duckdb_timestamp_s;

//! TIMESTAMP_MS values are stored as milliseconds since 1970-01-01.
typedef struct {
  int64_t millis;
} duckdb_timestamp_ms;

//! TIMESTAMP_NS values are stored as nanoseconds since 1970-01-01.
typedef struct {
  int64_t nanos;
} duckdb_timestamp_ns;

typedef struct {
  duckdb_date_struct date;
  duckdb_time_struct time;
} duckdb_timestamp_struct;

typedef struct {
  int32_t months;
  int32_t days;
  int64_t micros;
} duckdb_interval;

//! Hugeints are composed of a (lower, upper) component
//! The value of the hugeint is upper * 2^64 + lower
//! For easy usage, the functions duckdb_hugeint_to_double/duckdb_double_to_hugeint are
//! recommended
typedef struct {
  uint64_t lower;
  int64_t upper;
} duckdb_hugeint;

typedef struct {
  uint64_t lower;
  uint64_t upper;
} duckdb_uhugeint;

static inline duckdb_date duckdb_to_date(duckdb_date_struct d) {
  duckdb_date out = {0};
  if (d.day >= 1 && d.day <= ziran_days_in_month(d.year, d.month)) {
    long long days = ziran_ymd_to_ord(d.year, d.month, d.day) - 719163;
    if (days > -INT32_MAX && days < INT32_MAX) {
      out.days = (int32_t)days;
    }
  }
  return out;
}

static inline duckdb_date_struct duckdb_from_date(duckdb_date d) {
  int y, m, day;
  ziran_ord_to_ymd((long long)d.days + 719163, &y, &m, &day);
  duckdb_date_struct out = {y, m, day};
  return out;
}

static inline bool duckdb_is_finite_date(duckdb_date d) {
  return d.days != INT32_MAX && d.days != -INT32_MAX;
}

static inline duckdb_time duckdb_to_time(duckdb_time_struct t) {
  duckdb_time out = {((t.hour * 60 + t.min) * 60 + t.sec) * 1000000LL + t.micros};
  return out;
}

static inline duckdb_time_struct duckdb_from_time(duckdb_time t) {
  int64_t s = t.micros / 1000000;
  duckdb_time_struct out = {s / 3600, s / 60 % 60, s % 60, t.micros % 1000000};
  return out;
}

/* DuckDB orders offsets in reverse, relative to 15:59:59. */
static inline duckdb_time_tz duckdb_create_time_tz(int64_t micros, int32_t offset) {
  duckdb_time_tz out = {((uint64_t)micros << 24) | (57599U - (uint32_t)offset)};
  return out;
}

static inline duckdb_time_tz_struct duckdb_from_time_tz(duckdb_time_tz tz) {
  duckdb_time t = {tz.bits >> 24};
  duckdb_time_tz_struct out = {duckdb_from_time(t),
                               57599 - (int32_t)(tz.bits & 16777215)};
  return out;
}

#define ZD_DAY 86400000000LL

static inline duckdb_timestamp_struct duckdb_from_timestamp(duckdb_timestamp ts) {
  duckdb_date d = {ts.micros / ZD_DAY};
  duckdb_time t = {ts.micros % ZD_DAY};
  if (t.micros < 0) {
    d.days--;
    t.micros += ZD_DAY;
  }
  duckdb_timestamp_struct out = {duckdb_from_date(d), duckdb_from_time(t)};
  return out;
}

static inline duckdb_timestamp duckdb_to_timestamp(duckdb_timestamp_struct ts) {
  int64_t days = duckdb_to_date(ts.date).days;
  int64_t us = duckdb_to_time(ts.time).micros;
  duckdb_timestamp out = {0};
  /* Move the partial first day toward zero before multiplying. */
  if (days < 0) {
    days++;
    us -= ZD_DAY;
  }
  if (days < INT64_MIN / ZD_DAY || days > INT64_MAX / ZD_DAY) {
    return out;
  }
  int64_t base = days * ZD_DAY;
  if ((us < 0 && base < INT64_MIN - us) || (us > 0 && base > INT64_MAX - us)) {
    return out;
  }
  out.micros = base + us;
  return out;
}

#undef ZD_DAY

static inline bool zd_finite(int64_t n) {
  return n != INT64_MAX && n != -INT64_MAX;
}

static inline bool duckdb_is_finite_timestamp(duckdb_timestamp t) {
  return zd_finite(t.micros);
}

static inline bool duckdb_is_finite_timestamp_s(duckdb_timestamp_s t) {
  return zd_finite(t.seconds);
}

static inline bool duckdb_is_finite_timestamp_ms(duckdb_timestamp_ms t) {
  return zd_finite(t.millis);
}

static inline bool duckdb_is_finite_timestamp_ns(duckdb_timestamp_ns t) {
  return zd_finite(t.nanos);
}

#define ZD_RADIX 18446744073709551616.0

static inline double duckdb_hugeint_to_double(duckdb_hugeint n) {
  if (n.upper == -1) {
    return -(double)(UINT64_MAX - n.lower) - 1;
  }
  return (double)n.upper * ZD_RADIX + (double)n.lower;
}

static inline double duckdb_uhugeint_to_double(duckdb_uhugeint n) {
  return (double)n.upper * ZD_RADIX + (double)n.lower;
}

static inline duckdb_uhugeint duckdb_double_to_uhugeint(double x) {
  duckdb_uhugeint out = {0, 0};
  if (x >= 0 && x < ZD_RADIX * ZD_RADIX) {
    out.upper = (uint64_t)(x / ZD_RADIX);
    out.lower = (uint64_t)fmod(x, ZD_RADIX);
  }
  return out;
}

static inline duckdb_hugeint duckdb_double_to_hugeint(double x) {
  duckdb_hugeint out = {0, 0};
  double magnitude = fabs(x);
  if (magnitude < ZD_RADIX * ZD_RADIX / 2) {
    duckdb_uhugeint n = duckdb_double_to_uhugeint(magnitude);
    out.lower = n.lower;
    out.upper = (int64_t)n.upper;
    if (x < 0) {
      out.lower = 0 - out.lower;
      out.upper = -out.upper - (out.lower != 0);
    }
  }
  return out;
}

#undef ZD_RADIX

static inline bool duckdb_validity_row_is_valid(uint64_t *bits, idx_t row) {
  return !bits || ((bits[row / 64] >> (row % 64)) & 1);
}

static inline void duckdb_validity_set_row_validity(uint64_t *bits, idx_t row,
                                                    bool valid) {
  if (!bits) {
    return;
  }
  uint64_t mask = (uint64_t)1 << (row % 64);
  if (valid) {
    bits[row / 64] |= mask;
  } else {
    bits[row / 64] &= ~mask;
  }
}

static inline void duckdb_validity_set_row_valid(uint64_t *bits, idx_t row) {
  duckdb_validity_set_row_validity(bits, row, true);
}

static inline void duckdb_validity_set_row_invalid(uint64_t *bits, idx_t row) {
  duckdb_validity_set_row_validity(bits, row, false);
}

typedef enum DUCKDB_TYPE {
  DUCKDB_TYPE_INVALID = 0,
  DUCKDB_TYPE_BOOLEAN = 1,
  DUCKDB_TYPE_TINYINT = 2,
  DUCKDB_TYPE_SMALLINT = 3,
  DUCKDB_TYPE_INTEGER = 4,
  DUCKDB_TYPE_BIGINT = 5,
  DUCKDB_TYPE_UTINYINT = 6,
  DUCKDB_TYPE_USMALLINT = 7,
  DUCKDB_TYPE_UINTEGER = 8,
  DUCKDB_TYPE_UBIGINT = 9,
  DUCKDB_TYPE_FLOAT = 10,
  DUCKDB_TYPE_DOUBLE = 11,
  DUCKDB_TYPE_TIMESTAMP = 12,
  DUCKDB_TYPE_DATE = 13,
  DUCKDB_TYPE_TIME = 14,
  DUCKDB_TYPE_INTERVAL = 15,
  DUCKDB_TYPE_HUGEINT = 16,
  DUCKDB_TYPE_UHUGEINT = 32,
  DUCKDB_TYPE_VARCHAR = 17,
  DUCKDB_TYPE_BLOB = 18,
  DUCKDB_TYPE_DECIMAL = 19,
  DUCKDB_TYPE_TIMESTAMP_S = 20,
  DUCKDB_TYPE_TIMESTAMP_MS = 21,
  DUCKDB_TYPE_TIMESTAMP_NS = 22,
  DUCKDB_TYPE_ENUM = 23,
  DUCKDB_TYPE_LIST = 24,
  DUCKDB_TYPE_STRUCT = 25,
  DUCKDB_TYPE_MAP = 26,
  DUCKDB_TYPE_ARRAY = 33,
  DUCKDB_TYPE_UUID = 27,
  DUCKDB_TYPE_UNION = 28,
  DUCKDB_TYPE_BIT = 29,
  DUCKDB_TYPE_TIME_TZ = 30,
  DUCKDB_TYPE_TIMESTAMP_TZ = 31,
  DUCKDB_TYPE_ANY = 34,
  DUCKDB_TYPE_VARINT = 35,
  DUCKDB_TYPE_SQLNULL = 36,
  DUCKDB_TYPE_STRING_LITERAL = 37,
  DUCKDB_TYPE_INTEGER_LITERAL = 38,
} duckdb_type;

typedef struct {
  uint8_t width, scale;
  duckdb_hugeint value;
} duckdb_decimal;

typedef struct {
  void *data;
  idx_t size;
} duckdb_blob;

typedef struct {
  uint8_t *data;
  idx_t size;
} duckdb_bit;

typedef struct {
  uint8_t *data;
  idx_t size;
  bool is_negative;
} duckdb_varint;

typedef struct _duckdb_logical_type {
  duckdb_type id;
  struct _duckdb_logical_type **children;
  idx_t child_count, array_size;
  char *alias;
  const char **names;
  uint32_t count;
  uint8_t width, scale;
} *duckdb_logical_type;

static inline duckdb_type duckdb_get_type_id(duckdb_logical_type t) {
  return t ? t->id : DUCKDB_TYPE_INVALID;
}

static inline duckdb_logical_type zd_type(duckdb_type id) {
  duckdb_logical_type t = calloc(1, sizeof(struct _duckdb_logical_type));
  if (t) {
    t->id = id;
  }
  return t;
}

static inline duckdb_logical_type duckdb_create_logical_type(duckdb_type id) {
  if (id == DUCKDB_TYPE_DECIMAL || (id >= DUCKDB_TYPE_ENUM && id <= DUCKDB_TYPE_MAP) ||
      id == DUCKDB_TYPE_UNION || id == DUCKDB_TYPE_ARRAY) {
    id = DUCKDB_TYPE_INVALID;
  }
  return zd_type(id);
}

static inline duckdb_logical_type duckdb_create_decimal_type(uint8_t width,
                                                             uint8_t scale) {
  if (!width || width > 38 || scale > width) {
    return NULL;
  }
  duckdb_logical_type t = zd_type(DUCKDB_TYPE_DECIMAL);
  if (t) {
    t->width = width;
    t->scale = scale;
  }
  return t;
}

static inline void zd_clear_type(duckdb_logical_type t) {
  for (idx_t i = 0; i < t->child_count; i++) {
    zd_clear_type(t->children[i]);
    free(t->children[i]);
  }
  free(t->children);
  t->children = NULL;
  t->child_count = 0;
  t->array_size = 0;
  free(t->alias);
  t->alias = NULL;
  for (uint32_t i = 0; i < t->count; i++) {
    free((void *)t->names[i]);
  }
  free(t->names);
  t->names = NULL;
  t->count = 0;
}

static inline void duckdb_destroy_logical_type(duckdb_logical_type *t) {
  if (t && *t) {
    zd_clear_type(*t);
    free(*t);
    *t = NULL;
  }
}

static inline uint8_t duckdb_decimal_width(duckdb_logical_type t) {
  return t ? t->width : 0;
}

static inline uint8_t duckdb_decimal_scale(duckdb_logical_type t) {
  return t ? t->scale : 0;
}

static inline duckdb_type duckdb_decimal_internal_type(duckdb_logical_type t) {
  int w = duckdb_decimal_width(t);
  if (!w) {
    return DUCKDB_TYPE_INVALID;
  }
  return w <= 4    ? DUCKDB_TYPE_SMALLINT
         : w <= 9  ? DUCKDB_TYPE_INTEGER
         : w <= 18 ? DUCKDB_TYPE_BIGINT
                   : DUCKDB_TYPE_HUGEINT;
}

static inline void *duckdb_malloc(size_t n) {
  return malloc(n);
}

static inline void duckdb_free(void *p) {
  free(p);
}

/* Type handles borrowed from a value track successful in-place casts. */
typedef struct _duckdb_value {
  struct _duckdb_logical_type type;
  duckdb_varint bytes;
  struct _duckdb_value **items;
  idx_t item_count;
  bool is_null;

  union {
    duckdb_uhugeint bits;
    double real;
    duckdb_interval interval;
  } data;
} *duckdb_value;

static inline duckdb_logical_type duckdb_get_value_type(duckdb_value v) {
  return v ? &v->type : NULL;
}

static inline duckdb_value zd_new(duckdb_type id) {
  duckdb_value v = calloc(1, sizeof(struct _duckdb_value));
  if (v) {
    v->type.id = id;
  }
  return v;
}

static inline duckdb_value duckdb_create_null_value(void) {
  return zd_new(DUCKDB_TYPE_SQLNULL);
}

static inline bool duckdb_is_null_value(duckdb_value v) {
  return v && (v->is_null || v->type.id == DUCKDB_TYPE_SQLNULL);
}

static inline void duckdb_destroy_value(duckdb_value *v) {
  if (v && *v) {
    for (idx_t i = 0; i < (*v)->item_count; i++) {
      duckdb_destroy_value(&(*v)->items[i]);
    }
    free((*v)->items);
    zd_clear_type(&(*v)->type);
    free((*v)->bytes.data);
    free(*v);
    *v = NULL;
  }
}

static inline void zd_cast(duckdb_value v, duckdb_type id) {
  zd_clear_type(&v->type);
  free(v->bytes.data);
  v->bytes.data = NULL;
  v->bytes.size = 0;
  v->type.id = id;
  v->type.width = 0;
  v->type.scale = 0;
}

static inline void *zd_copy(const void *p, idx_t n) {
  if (n >= SIZE_MAX || (!p && n)) {
    return NULL;
  }
  uint8_t *s = malloc(n + 1);
  if (s) {
    if (n) {
      memcpy(s, p, n);
    }
    s[n] = 0;
  }
  return s;
}

static inline char *duckdb_logical_type_get_alias(duckdb_logical_type t) {
  return t && t->alias ? zd_copy(t->alias, strlen(t->alias)) : NULL;
}

static inline void duckdb_logical_type_set_alias(duckdb_logical_type t,
                                                 const char *alias) {
  if (!t || !alias) {
    return;
  }
  char *a = zd_copy(alias, strlen(alias));
  if (a) {
    free(t->alias);
    t->alias = a;
  }
}

static inline bool zd_dictionary(duckdb_logical_type t, const char **names,
                                 idx_t count) {
  if (count > UINT32_MAX || !names || !count) {
    return false;
  }
  t->names = calloc(count, sizeof(char *));
  if (!t->names) {
    return false;
  }
  for (idx_t i = 0; i < count; i++) {
    if (!names[i]) {
      return false;
    }
    t->names[i] = zd_copy(names[i], strlen(names[i]));
    if (!t->names[i]) {
      return false;
    }
    t->count++;
  }
  return true;
}

/* Nested types own all their children. Child accessors return independent
 * handles even for a type borrowed from a value. */
static inline duckdb_logical_type zd_clone_type(duckdb_logical_type source) {
  if (!source) {
    return NULL;
  }
  duckdb_logical_type t = zd_type(source->id);
  if (!t) {
    return NULL;
  }
  t->width = source->width;
  t->scale = source->scale;
  t->array_size = source->array_size;
  t->alias = duckdb_logical_type_get_alias(source);
  if ((source->alias && !t->alias) ||
      (source->count && !zd_dictionary(t, source->names, source->count))) {
    goto fail;
  }
  if (source->child_count) {
    t->children = calloc(source->child_count, sizeof(duckdb_logical_type));
    if (!t->children) {
      goto fail;
    }
    for (idx_t i = 0; i < source->child_count; i++) {
      t->children[i] = zd_clone_type(source->children[i]);
      if (!t->children[i]) {
        goto fail;
      }
      t->child_count++;
    }
  }
  return t;
fail:
  duckdb_destroy_logical_type(&t);
  return NULL;
}

static inline duckdb_logical_type zd_nested(duckdb_type id, duckdb_logical_type *types,
                                            const char **names, idx_t count,
                                            idx_t size) {
  if (!types || count > UINT32_MAX) {
    return NULL;
  }
  struct _duckdb_logical_type view = {0};
  view.id = id;
  view.children = types;
  view.child_count = count;
  view.array_size = size;
  if (names) {
    view.names = names;
    view.count = count;
  }
  return zd_clone_type(&view);
}

static inline duckdb_logical_type duckdb_create_list_type(duckdb_logical_type child) {
  return zd_nested(DUCKDB_TYPE_LIST, &child, NULL, 1, 0);
}

static inline duckdb_logical_type duckdb_create_array_type(duckdb_logical_type child,
                                                           idx_t size) {
  if (size >= 100000) {
    return NULL;
  }
  return zd_nested(DUCKDB_TYPE_ARRAY, &child, NULL, 1, size);
}

static inline duckdb_logical_type
duckdb_create_struct_type(duckdb_logical_type *types, const char **names, idx_t count) {
  if (!names) {
    return NULL;
  }
  return zd_nested(DUCKDB_TYPE_STRUCT, types, names, count, 0);
}

static inline duckdb_logical_type
duckdb_create_union_type(duckdb_logical_type *types, const char **names, idx_t count) {
  if (!names || !count || count > 256) {
    return NULL;
  }
  return zd_nested(DUCKDB_TYPE_UNION, types, names, count, 0);
}

static inline duckdb_logical_type duckdb_create_map_type(duckdb_logical_type key,
                                                         duckdb_logical_type value) {
  duckdb_logical_type types[] = {key, value};
  return zd_nested(DUCKDB_TYPE_MAP, types, NULL, 2, 0);
}

static inline duckdb_logical_type duckdb_list_type_child_type(duckdb_logical_type t) {
  if (!t) {
    return NULL;
  }
  if (t->id == DUCKDB_TYPE_MAP) {
    const char *names[] = {"key", "value"};
    return duckdb_create_struct_type(t->children, names, 2);
  }
  return t->id == DUCKDB_TYPE_LIST ? zd_clone_type(t->children[0]) : NULL;
}

static inline duckdb_logical_type duckdb_array_type_child_type(duckdb_logical_type t) {
  return t && t->id == DUCKDB_TYPE_ARRAY ? zd_clone_type(t->children[0]) : NULL;
}

static inline idx_t duckdb_array_type_array_size(duckdb_logical_type t) {
  return t && t->id == DUCKDB_TYPE_ARRAY ? t->array_size : 0;
}

static inline duckdb_logical_type duckdb_map_type_key_type(duckdb_logical_type t) {
  return t && t->id == DUCKDB_TYPE_MAP ? zd_clone_type(t->children[0]) : NULL;
}

static inline duckdb_logical_type duckdb_map_type_value_type(duckdb_logical_type t) {
  return t && t->id == DUCKDB_TYPE_MAP ? zd_clone_type(t->children[1]) : NULL;
}

static inline idx_t duckdb_union_type_member_count(duckdb_logical_type t) {
  return t && t->id == DUCKDB_TYPE_UNION ? t->child_count : 0;
}

static inline duckdb_logical_type duckdb_union_type_member_type(duckdb_logical_type t,
                                                                idx_t i) {
  return i < duckdb_union_type_member_count(t) ? zd_clone_type(t->children[i]) : NULL;
}

static inline char *duckdb_union_type_member_name(duckdb_logical_type t, idx_t i) {
  return i < duckdb_union_type_member_count(t)
             ? zd_copy(t->names[i], strlen(t->names[i]))
             : NULL;
}

/* The physical STRUCT view of a UNION exposes an unnamed UTINYINT tag. */
static inline idx_t duckdb_struct_type_child_count(duckdb_logical_type t) {
  if (!t) {
    return 0;
  }
  if (t->id == DUCKDB_TYPE_UNION) {
    return t->child_count + 1;
  }
  return t->id == DUCKDB_TYPE_STRUCT ? t->child_count : 0;
}

static inline char *duckdb_struct_type_child_name(duckdb_logical_type t, idx_t i) {
  if (i >= duckdb_struct_type_child_count(t)) {
    return NULL;
  }
  if (t->id == DUCKDB_TYPE_UNION) {
    return i ? duckdb_union_type_member_name(t, i - 1) : zd_copy("", 0);
  }
  return zd_copy(t->names[i], strlen(t->names[i]));
}

static inline duckdb_logical_type duckdb_struct_type_child_type(duckdb_logical_type t,
                                                                idx_t i) {
  if (i >= duckdb_struct_type_child_count(t)) {
    return NULL;
  }
  if (t->id == DUCKDB_TYPE_UNION) {
    return i ? duckdb_union_type_member_type(t, i - 1) : zd_type(DUCKDB_TYPE_UTINYINT);
  }
  return zd_clone_type(t->children[i]);
}

static inline duckdb_logical_type duckdb_create_enum_type(const char **names,
                                                          idx_t count) {
  duckdb_logical_type t = zd_type(DUCKDB_TYPE_ENUM);
  if (t && !zd_dictionary(t, names, count)) {
    duckdb_destroy_logical_type(&t);
  }
  return t;
}

static inline duckdb_type duckdb_enum_internal_type(duckdb_logical_type t) {
  if (!t || t->id != DUCKDB_TYPE_ENUM) {
    return DUCKDB_TYPE_INVALID;
  }
  return t->count <= UINT8_MAX    ? DUCKDB_TYPE_UTINYINT
         : t->count <= UINT16_MAX ? DUCKDB_TYPE_USMALLINT
                                  : DUCKDB_TYPE_UINTEGER;
}

static inline uint32_t duckdb_enum_dictionary_size(duckdb_logical_type t) {
  return t && t->id == DUCKDB_TYPE_ENUM ? t->count : 0;
}

static inline char *duckdb_enum_dictionary_value(duckdb_logical_type t, idx_t i) {
  return i < duckdb_enum_dictionary_size(t) ? zd_copy(t->names[i], strlen(t->names[i]))
                                            : NULL;
}

static inline duckdb_value duckdb_create_enum_value(duckdb_logical_type t,
                                                    uint64_t index) {
  if (index >= duckdb_enum_dictionary_size(t)) {
    return NULL;
  }
  duckdb_value v = zd_new(DUCKDB_TYPE_ENUM);
  if (v) {
    v->data.bits.lower = index;
    v->type.alias = duckdb_logical_type_get_alias(t);
    if ((t->alias && !v->type.alias) || !zd_dictionary(&v->type, t->names, t->count)) {
      duckdb_destroy_value(&v);
    }
  }
  return v;
}

static inline uint64_t duckdb_get_enum_value(duckdb_value v) {
  return v && v->type.id == DUCKDB_TYPE_ENUM ? v->data.bits.lower : 0;
}

static inline duckdb_value zd_bytes(duckdb_type id, const void *p, idx_t n) {
  duckdb_value v = zd_new(id);
  if (v) {
    v->bytes.data = zd_copy(p, n);
    v->bytes.size = n;
    if (!v->bytes.data) {
      duckdb_destroy_value(&v);
    }
  }
  return v;
}

static inline duckdb_value duckdb_create_varchar_length(const char *s, idx_t n) {
  return zd_bytes(DUCKDB_TYPE_VARCHAR, s, n);
}

static inline duckdb_value duckdb_create_varchar(const char *s) {
  return duckdb_create_varchar_length(s, strlen(s));
}

static inline duckdb_value duckdb_create_blob(const uint8_t *s, idx_t n) {
  return zd_bytes(DUCKDB_TYPE_BLOB, s, n);
}

static inline duckdb_value duckdb_create_bit(duckdb_bit b) {
  return zd_bytes(DUCKDB_TYPE_BIT, b.data, b.size);
}

static inline duckdb_value duckdb_create_varint(duckdb_varint b) {
  duckdb_value v = zd_bytes(DUCKDB_TYPE_VARINT, b.data, b.size);
  if (v) {
    v->bytes.is_negative = b.is_negative;
  }
  return v;
}

static inline duckdb_bit duckdb_get_bit(duckdb_value v) {
  duckdb_bit b = {0};
  if (v && v->type.id == DUCKDB_TYPE_VARCHAR && v->bytes.size) {
    idx_t len = v->bytes.size;
    int pad = (8 - len % 8) % 8;
    idx_t size = 1 + (len + pad) / 8;
    uint8_t *p = calloc(size, 1);
    if (!p) {
      return b;
    }
    p[0] = pad;
    p[1] = 255 << (8 - pad);
    for (idx_t i = 0; i < len; i++) {
      int c = v->bytes.data[i];
      if (c != '0' && c != '1') {
        free(p);
        return b;
      }
      idx_t j = i + pad;
      if (c == '1') {
        p[1 + j / 8] |= 1 << (7 - j % 8);
      }
    }
    b.size = size;
    b.data = p;
    return b;
  }
  if (v && v->type.id == DUCKDB_TYPE_BIT) {
    b.data = zd_copy(v->bytes.data, v->bytes.size);
    if (b.data) {
      b.size = v->bytes.size;
    }
  }
  return b;
}

static inline int zd_hex(int c) {
  if (c >= '0' && c <= '9') {
    return c - '0';
  }
  if (c >= 'A' && c <= 'F') {
    return c - 'A' + 10;
  }
  if (c >= 'a' && c <= 'f') {
    return c - 'a' + 10;
  }
  return -1;
}

static inline duckdb_blob duckdb_get_blob(duckdb_value v) {
  duckdb_blob b = {0};
  if (!v || (v->type.id != DUCKDB_TYPE_BLOB && v->type.id != DUCKDB_TYPE_VARCHAR)) {
    return b;
  }
  uint8_t *p = zd_copy(v->bytes.data, v->bytes.size);
  if (!p) {
    return b;
  }
  idx_t n = 0;
  for (idx_t i = 0; i < v->bytes.size; i++) {
    if (v->type.id == DUCKDB_TYPE_VARCHAR && p[i] == '\\') {
      if (i + 3 >= v->bytes.size || p[i + 1] != 'x' || zd_hex(p[i + 2]) < 0 ||
          zd_hex(p[i + 3]) < 0) {
        free(p);
        return b;
      }
      p[n++] = 16 * zd_hex(p[i + 2]) + zd_hex(p[i + 3]);
      i += 3;
    } else {
      p[n++] = p[i];
    }
  }
  b.data = p;
  b.size = n;
  return b;
}

static inline duckdb_value zd_integer(duckdb_type id, uint64_t lo, uint64_t hi) {
  duckdb_value v = zd_new(id);
  if (v) {
    v->data.bits.lower = lo;
    v->data.bits.upper = hi;
  }
  return v;
}

static inline duckdb_value duckdb_create_hugeint(duckdb_hugeint h) {
  return zd_integer(DUCKDB_TYPE_HUGEINT, h.lower, h.upper);
}

static inline duckdb_value duckdb_create_uhugeint(duckdb_uhugeint h) {
  return zd_integer(DUCKDB_TYPE_UHUGEINT, h.lower, h.upper);
}

static inline duckdb_value duckdb_create_uuid(duckdb_uhugeint h) {
  return zd_integer(DUCKDB_TYPE_UUID, h.lower, h.upper);
}

static inline duckdb_value duckdb_create_decimal(duckdb_decimal d) {
  if (!d.width || d.width > 38 || d.scale > d.width) {
    return NULL;
  }
  duckdb_value v = zd_integer(DUCKDB_TYPE_DECIMAL, d.value.lower, d.value.upper);
  if (v) {
    v->type.width = d.width;
    v->type.scale = d.scale;
  }
  return v;
}

static inline duckdb_decimal duckdb_get_decimal(duckdb_value v) {
  duckdb_decimal d = {0};
  if (v && v->type.id == DUCKDB_TYPE_DECIMAL) {
    d.width = v->type.width;
    d.scale = v->type.scale;
    d.value.lower = v->data.bits.lower;
    d.value.upper = v->data.bits.upper;
  }
  return d;
}

static inline double zd_power(int scale) {
  double p = 1;
  while (scale-- > 0) {
    p *= 10;
  }
  return p;
}

static inline double duckdb_decimal_to_double(duckdb_decimal d) {
  return duckdb_hugeint_to_double(d.value) / zd_power(d.scale);
}

static inline duckdb_decimal duckdb_double_to_decimal(double x, uint8_t width,
                                                      uint8_t scale) {
  duckdb_decimal d = {0};
  if (width && width <= 38 && scale <= width) {
    double n = round(x * zd_power(scale));
    if (fabs(n) < zd_power(width)) {
      d.width = width;
      d.scale = scale;
      d.value = duckdb_double_to_hugeint(n);
    }
  }
  return d;
}

static inline duckdb_uhugeint zd_negate(duckdb_uhugeint x) {
  x.lower = 0 - x.lower;
  x.upper = ~x.upper + (x.lower == 0);
  return x;
}

/* Long division in base 2^32 keeps every intermediate within uint64_t. */
static inline int zd_div10(duckdb_uhugeint *x) {
  uint64_t carry = x->upper % 10;
  x->upper /= 10;
  uint64_t mid = (carry << 32) + (x->lower >> 32);
  uint64_t end = ((mid % 10) << 32) + (uint32_t)x->lower;
  x->lower = ((mid / 10) << 32) + end / 10;
  return end % 10;
}

static inline bool zd_digit(duckdb_uhugeint *x, int digit) {
  uint64_t lo = (uint64_t)(uint32_t)x->lower * 10 + digit;
  uint64_t hi = (x->lower >> 32) * 10 + (lo >> 32);
  if (x->upper > (UINT64_MAX - (hi >> 32)) / 10) {
    return false;
  }
  x->upper = x->upper * 10 + (hi >> 32);
  x->lower = (hi << 32) + (uint32_t)lo;
  return true;
}

static inline bool zd_integral(duckdb_type id) {
  return (id >= DUCKDB_TYPE_BOOLEAN && id <= DUCKDB_TYPE_UBIGINT) ||
         id == DUCKDB_TYPE_HUGEINT || id == DUCKDB_TYPE_UHUGEINT ||
         id == DUCKDB_TYPE_DECIMAL;
}

static inline bool zd_negative(duckdb_value v) {
  return v->type.id != DUCKDB_TYPE_UHUGEINT && (v->data.bits.upper >> 63) != 0;
}

static inline const char *zd_skip(const char *s) {
  while (*s == ' ' || (*s >= 9 && *s <= 13)) {
    s++;
  }
  return s;
}

static inline bool zd_real(duckdb_value v, double *out) {
  if (!v || duckdb_is_null_value(v)) {
    return false;
  }
  duckdb_type id = v->type.id;
  if (id == DUCKDB_TYPE_FLOAT || id == DUCKDB_TYPE_DOUBLE) {
    *out = v->data.real;
    return true;
  }
  if (id == DUCKDB_TYPE_VARCHAR) {
    const char *s = (const char *)v->bytes.data;
    char *end;
    *out = strtod(s, &end);
    return end != s && zd_skip(end) == s + v->bytes.size;
  }
  if (!zd_integral(id)) {
    return false;
  }
  if (id == DUCKDB_TYPE_DECIMAL) {
    *out = duckdb_decimal_to_double(duckdb_get_decimal(v));
  } else if (zd_negative(v)) {
    *out = -duckdb_uhugeint_to_double(zd_negate(v->data.bits));
  } else {
    *out = duckdb_uhugeint_to_double(v->data.bits);
  }
  return true;
}

static inline bool zd_magnitude(duckdb_value v, duckdb_uhugeint *x, bool *negative) {
  duckdb_type id = v->type.id;
  if (zd_integral(id)) {
    *negative = zd_negative(v);
    *x = *negative ? zd_negate(v->data.bits) : v->data.bits;
    int digit = 0;
    for (int i = 0; i < v->type.scale; i++) {
      digit = zd_div10(x);
    }
    if (digit >= 5 && ++x->lower == 0) {
      x->upper++;
    }
    return true;
  }
  if (id == DUCKDB_TYPE_VARCHAR) {
    const char *s = (const char *)v->bytes.data, *p = zd_skip(s);
    *negative = *p == '-';
    if (*negative || *p == '+') {
      p++;
    }
    const char *start = p;
    while (*p >= '0' && *p <= '9') {
      if (!zd_digit(x, *p - '0')) {
        return false;
      }
      p++;
    }
    if (p != start && zd_skip(p) == s + v->bytes.size) {
      return true;
    }
  }
  double d;
  if (!zd_real(v, &d)) {
    return false;
  }
  *negative = d < 0;
  d = fabs(d);
  if (id == DUCKDB_TYPE_VARCHAR) {
    d = round(d);
  } else {
    double f = floor(d);
    if (d - f > 0.5 || (d - f == 0.5 && fmod(f, 2) != 0)) {
      f++;
    }
    d = f;
  }
  if (!(d < 340282366920938463463374607431768211456.0)) {
    return false;
  }
  *x = duckdb_double_to_uhugeint(d);
  return true;
}

static inline bool zd_int_cast(duckdb_value v, duckdb_type id, int width, bool sign) {
  if (!v || duckdb_is_null_value(v)) {
    return false;
  }
  if (v->type.id == id) {
    return true;
  }
  duckdb_uhugeint x = {0};
  bool neg = false;
  if (!zd_magnitude(v, &x, &neg)) {
    return false;
  }
  if (!x.upper && !x.lower) {
    neg = false;
  }
  if (!sign && neg) {
    return false;
  }
  if (width == 128) {
    if (sign && (x.upper > INT64_MAX) &&
        (!neg || x.lower || x.upper != (UINT64_C(1) << 63))) {
      return false;
    }
  } else {
    uint64_t limit = UINT64_MAX >> (64 - width + sign);
    if (x.upper || x.lower > limit + neg) {
      return false;
    }
  }
  zd_cast(v, id);
  v->data.bits = neg ? zd_negate(x) : x;
  return true;
}

#define ZD_INT(name, T, tag, width, sign, fail)                                        \
  static inline duckdb_value duckdb_create_##name(T x) {                               \
    return zd_integer(DUCKDB_TYPE_##tag, x,                                            \
                      sign && ((uint64_t)x >> 63) ? UINT64_MAX : 0);                   \
  }                                                                                    \
  static inline T duckdb_get_##name(duckdb_value v) {                                  \
    if (!zd_int_cast(v, DUCKDB_TYPE_##tag, width, sign))                               \
      return fail;                                                                     \
    return (T)v->data.bits.lower;                                                      \
  }
ZD_INT(int8, int8_t, TINYINT, 8, true, INT8_MIN)
ZD_INT(int16, int16_t, SMALLINT, 16, true, INT16_MIN)
ZD_INT(int32, int32_t, INTEGER, 32, true, INT32_MIN)
ZD_INT(int64, int64_t, BIGINT, 64, true, INT64_MIN)
ZD_INT(uint8, uint8_t, UTINYINT, 8, false, 0)
ZD_INT(uint16, uint16_t, USMALLINT, 16, false, 0)
ZD_INT(uint32, uint32_t, UINTEGER, 32, false, 0)
ZD_INT(uint64, uint64_t, UBIGINT, 64, false, 0)
#undef ZD_INT

static inline duckdb_hugeint duckdb_get_hugeint(duckdb_value v) {
  duckdb_hugeint h = {0, INT64_MIN};
  if (zd_int_cast(v, DUCKDB_TYPE_HUGEINT, 128, true)) {
    h.lower = v->data.bits.lower;
    h.upper = v->data.bits.upper;
  }
  return h;
}

static inline duckdb_uhugeint duckdb_get_uhugeint(duckdb_value v) {
  duckdb_uhugeint h = {0};
  if (zd_int_cast(v, DUCKDB_TYPE_UHUGEINT, 128, false)) {
    h = v->data.bits;
  }
  return h;
}

static inline duckdb_value duckdb_create_bool(bool x) {
  return zd_integer(DUCKDB_TYPE_BOOLEAN, x, 0);
}

static inline bool duckdb_get_bool(duckdb_value v) {
  if (!v || duckdb_is_null_value(v)) {
    return false;
  }
  bool b;
  if (v->type.id == DUCKDB_TYPE_VARCHAR) {
    char s[6] = {0};
    if (v->bytes.size > 5) {
      return false;
    }
    for (idx_t i = 0; i < v->bytes.size; i++) {
      int c = v->bytes.data[i];
      if (!c) {
        return false;
      }
      s[i] = c >= 'A' && c <= 'Z' ? c + 32 : c;
    }
    b = !strcmp(s, "true") || !strcmp(s, "1") || !strcmp(s, "t");
    if (!b && strcmp(s, "false") && strcmp(s, "0") && strcmp(s, "f")) {
      return false;
    }
  } else {
    double d;
    if (!zd_real(v, &d)) {
      return false;
    }
    b = d != 0;
  }
  zd_cast(v, DUCKDB_TYPE_BOOLEAN);
  v->data.bits.lower = b;
  v->data.bits.upper = 0;
  return b;
}

#define ZD_REAL(T, tag)                                                                \
  static inline duckdb_value duckdb_create_##T(T x) {                                  \
    duckdb_value v = zd_new(DUCKDB_TYPE_##tag);                                        \
    if (v)                                                                             \
      v->data.real = x;                                                                \
    return v;                                                                          \
  }                                                                                    \
  static inline T duckdb_get_##T(duckdb_value v) {                                     \
    double d;                                                                          \
    if (!zd_real(v, &d))                                                               \
      return NAN;                                                                      \
    if (sizeof(T) == 4 && isfinite(d) && fabs(d) > 3.4028234663852886e38)              \
      return NAN;                                                                      \
    zd_cast(v, DUCKDB_TYPE_##tag);                                                     \
    v->data.real = (T)d;                                                               \
    return (T)d;                                                                       \
  }
ZD_REAL(float, FLOAT)
ZD_REAL(double, DOUBLE)
#undef ZD_REAL

static inline duckdb_uhugeint duckdb_get_uuid(duckdb_value v) {
  duckdb_uhugeint x = {0};
  if (v && v->type.id == DUCKDB_TYPE_UUID) {
    return v->data.bits;
  }
  if (v && v->type.id == DUCKDB_TYPE_VARCHAR) {
    int n = 0;
    for (idx_t i = 0; i < v->bytes.size; i++) {
      int c = v->bytes.data[i];
      if (c == '-') {
        continue;
      }
      int h = zd_hex(c);
      if (h < 0 || n >= 32) {
        break;
      }
      x.upper = (x.upper << 4) | (x.lower >> 60);
      x.lower = (x.lower << 4) + h;
      n++;
      if (n == 32 && i + 1 == v->bytes.size) {
        zd_cast(v, DUCKDB_TYPE_UUID);
        v->data.bits = x;
        return x;
      }
    }
  }
  x.lower = x.upper = 0;
  return x;
}

static inline int64_t zd_ticks(duckdb_type id) {
  if (id == DUCKDB_TYPE_TIMESTAMP_S) {
    return 1;
  }
  if (id == DUCKDB_TYPE_TIMESTAMP_MS) {
    return 1000;
  }
  if (id == DUCKDB_TYPE_TIMESTAMP_NS) {
    return 1000000000;
  }
  if (id == DUCKDB_TYPE_TIMESTAMP || id == DUCKDB_TYPE_TIMESTAMP_TZ) {
    return 1000000;
  }
  return 0;
}

/* Date extraction floors before the epoch. Precision reduction rounds milliseconds
 * and truncates seconds, as in DuckDB's timestamp casts. */
static inline bool zd_temporal(duckdb_value v, duckdb_type target) {
  if (!v || duckdb_is_null_value(v)) {
    return false;
  }
  duckdb_type id = v->type.id;
  if (id == target) {
    return true;
  }
  int64_t src = zd_ticks(id), dst = zd_ticks(target), factor = 1;
  if (!src && id != DUCKDB_TYPE_DATE) {
    return false;
  }
  int64_t x = (int64_t)v->data.bits.lower;
  if (id == DUCKDB_TYPE_DATE) {
    if (!dst) {
      return false;
    }
    factor = 86400 * dst;
  } else if (target == DUCKDB_TYPE_DATE || target == DUCKDB_TYPE_TIME) {
    int64_t day = src * 86400, rem = x % day;
    if (target == DUCKDB_TYPE_DATE) {
      x = x / day - (rem < 0);
      if (x <= -INT32_MAX || x >= INT32_MAX) {
        return false;
      }
    } else {
      if (rem < 0) {
        rem += day;
      }
      x = src > 1000000 ? rem / 1000 : rem * (1000000 / src);
    }
  } else if (!dst) {
    return false;
  } else if (dst >= src) {
    factor = dst / src;
  } else {
    int64_t divisor = src / dst, rem = x % divisor;
    x /= divisor;
    if (dst == 1000) {
      if (rem >= divisor / 2) {
        x++;
      }
      if (rem <= -divisor / 2) {
        x--;
      }
    }
  }
  if (x > INT64_MAX / factor || x < INT64_MIN / factor) {
    return false;
  }
  zd_cast(v, target);
  v->data.bits.lower = x * factor;
  return true;
}

#define ZD_TEMP(name, T, field, tag)                                                   \
  static inline duckdb_value duckdb_create_##name(T x) {                               \
    return zd_integer(DUCKDB_TYPE_##tag, x.field, 0);                                  \
  }                                                                                    \
  static inline T duckdb_get_##name(duckdb_value v) {                                  \
    T t = {0};                                                                         \
    if (zd_temporal(v, DUCKDB_TYPE_##tag))                                             \
      t.field = v->data.bits.lower;                                                    \
    return t;                                                                          \
  }
ZD_TEMP(date, duckdb_date, days, DATE)
ZD_TEMP(time, duckdb_time, micros, TIME)
ZD_TEMP(timestamp, duckdb_timestamp, micros, TIMESTAMP)
ZD_TEMP(timestamp_tz, duckdb_timestamp, micros, TIMESTAMP_TZ)
ZD_TEMP(timestamp_s, duckdb_timestamp_s, seconds, TIMESTAMP_S)
ZD_TEMP(timestamp_ms, duckdb_timestamp_ms, millis, TIMESTAMP_MS)
ZD_TEMP(timestamp_ns, duckdb_timestamp_ns, nanos, TIMESTAMP_NS)
#undef ZD_TEMP

static inline duckdb_value duckdb_create_time_tz_value(duckdb_time_tz x) {
  return zd_integer(DUCKDB_TYPE_TIME_TZ, x.bits, 0);
}

static inline duckdb_time_tz duckdb_get_time_tz(duckdb_value v) {
  duckdb_time_tz t = {0};
  if (v && v->type.id == DUCKDB_TYPE_TIME_TZ) {
    t.bits = v->data.bits.lower;
  }
  return t;
}

static inline duckdb_value duckdb_create_interval(duckdb_interval x) {
  duckdb_value v = zd_new(DUCKDB_TYPE_INTERVAL);
  if (v) {
    v->data.interval = x;
  }
  return v;
}

static inline duckdb_interval duckdb_get_interval(duckdb_value v) {
  duckdb_interval x = {0};
  if (v && v->type.id == DUCKDB_TYPE_INTERVAL) {
    x = v->data.interval;
  }
  return x;
}

/* Expand the binary significand exactly in decimal. A double needs at most
 * 53 binary digits times 5^1074, which fits in 768 decimal digits. */
static inline char *zd_real_text(double x, bool single) {
  if (isnan(x)) {
    return zd_copy("nan", 3);
  }
  if (isinf(x)) {
    return x < 0 ? zd_copy("-inf", 4) : zd_copy("inf", 3);
  }
  if (x == 0) {
    return signbit(x) ? zd_copy("-0.0", 4) : zd_copy("0.0", 3);
  }
  double m = fabs(x);
  int power = 0;
  while (m >= 9007199254740992.0) {
    m /= 2;
    power++;
  }
  while (m != floor(m)) {
    m *= 2;
    power--;
  }
  uint64_t bits = (uint64_t)m;
  uint8_t digits[800];
  int count = 0;
  while (bits) {
    digits[count++] = bits % 10;
    bits /= 10;
  }
  int factor = power < 0 ? 5 : 2;
  for (int i = 0; i < abs(power); i++) {
    int carry = 0;
    for (int j = 0; j < count; j++) {
      int t = digits[j] * factor + carry;
      digits[j] = t % 10;
      carry = t / 10;
    }
    if (carry) {
      digits[count++] = carry;
    }
  }
  int exponent = count - 1 + (power < 0 ? power : 0);
  char text[48];
  for (int precision = 1; precision <= 17; precision++) {
    int exp = exponent;
    int n = 0;
    char sig[18];
    for (int i = 0; i < precision; i++) {
      sig[i] = i < count ? '0' + digits[count - 1 - i] : '0';
    }
    int cut = count - precision - 1;
    if (cut >= 0) {
      bool up = digits[cut] > 5;
      if (digits[cut] == 5) {
        up = (sig[precision - 1] - '0') % 2;
        for (int k = 0; k < cut; k++) {
          if (digits[k]) {
            up = true;
          }
        }
      }
      if (up) {
        int k = precision - 1;
        while (k >= 0 && sig[k] == '9') {
          sig[k--] = '0';
        }
        if (k < 0) {
          sig[0] = '1';
          exp++;
        } else {
          sig[k]++;
        }
      }
    }
    if (x < 0) {
      text[n++] = '-';
    }
    if (exp < -4 || exp >= 16) {
      text[n++] = sig[0];
      if (precision > 1) {
        text[n++] = '.';
      }
      for (int i = 1; i < precision; i++) {
        text[n++] = sig[i];
      }
      text[n++] = 'e';
      text[n++] = exp < 0 ? '-' : '+';
      int e = abs(exp);
      if (e >= 100) {
        text[n++] = '0' + e / 100;
      }
      text[n++] = '0' + e / 10 % 10;
      text[n++] = '0' + e % 10;
    } else {
      if (exp < 0) {
        text[n++] = '0';
      }
      for (int i = 0; i <= exp; i++) {
        text[n++] = i < precision ? sig[i] : '0';
      }
      text[n++] = '.';
      if (exp + 1 >= precision) {
        text[n++] = '0';
      }
      for (int i = exp + 1; i < precision; i++) {
        text[n++] = i < 0 ? '0' : sig[i];
      }
    }
    text[n] = 0;
    double parsed = strtod(text, NULL);
    if ((single ? (double)(float)parsed : parsed) == x) {
      return zd_copy(text, n);
    }
  }
  return NULL;
}

/* VARINT stores a big-endian magnitude. Accumulate into the destination
 * radix from the least significant end, without a machine-word size limit. */
static inline uint8_t *zd_radix(const uint8_t *input, idx_t size, bool decimal,
                                bool negative, idx_t *length) {
  if (!size || size > (SIZE_MAX - 2) / 3) {
    return NULL;
  }
  idx_t cap = decimal ? size : size * 3;
  uint8_t *p = calloc(cap + 2, 1);
  if (!p) {
    return NULL;
  }
  int from = decimal ? 10 : 256, to = decimal ? 256 : 10;
  idx_t first = cap;
  for (idx_t i = 0; i < size; i++) {
    int carry = input[i] - (decimal ? '0' : 0);
    if (carry < 0 || carry >= from) {
      free(p);
      return NULL;
    }
    for (idx_t j = cap; j >= first; j--) {
      carry += p[j] * from;
      p[j] = carry % to;
      carry /= to;
    }
    while (carry) {
      p[--first] = carry % to;
      carry /= to;
    }
  }
  if (!decimal) {
    for (idx_t j = first; j <= cap; j++) {
      p[j] += '0';
    }
    if (negative) {
      p[--first] = '-';
    }
  }
  *length = cap - first + 1;
  memmove(p, p + first, *length + 1);
  return p;
}

static inline char *duckdb_get_varchar(duckdb_value v);

static inline duckdb_varint duckdb_get_varint(duckdb_value v) {
  duckdb_varint b = {0};
  if (!v) {
    return b;
  }
  if (v->type.id == DUCKDB_TYPE_VARINT) {
    b = v->bytes;
    b.data = zd_copy(b.data, b.size);
    if (!b.data) {
      b.size = 0;
    }
  } else if (v->type.id == DUCKDB_TYPE_VARCHAR || zd_integral(v->type.id)) {
    char *s = duckdb_get_varchar(v);
    if (!s) {
      return b;
    }
    bool sign = s[0] == '-' || s[0] == '+';
    idx_t len = v->type.id == DUCKDB_TYPE_VARCHAR ? v->bytes.size : strlen(s);
    b.data = zd_radix((uint8_t *)s + sign, len - sign, true, false, &b.size);
    b.is_negative = b.data && s[0] == '-' && b.data[0] != 0;
    free(s);
  }
  return b;
}

static inline bool zd_compound_id(duckdb_type id) {
  return id == DUCKDB_TYPE_LIST || id == DUCKDB_TYPE_ARRAY ||
         id == DUCKDB_TYPE_STRUCT || id == DUCKDB_TYPE_MAP || id == DUCKDB_TYPE_UNION;
}

typedef struct {
  char *data;
  size_t used, capacity;
} zd_text;

static inline bool zd_append(zd_text *out, const char *s, size_t len) {
  if (len >= SIZE_MAX - out->used) {
    return false;
  }
  size_t need = out->used + len + 1;
  if (need > out->capacity) {
    size_t capacity = need > SIZE_MAX / 2 ? need : need * 2;
    char *data = realloc(out->data, capacity);
    if (!data) {
      return false;
    }
    out->data = data;
    out->capacity = capacity;
  }
  memcpy(out->data + out->used, s, len);
  out->used += len;
  out->data[out->used] = 0;
  return true;
}

static inline bool zd_format_child(zd_text *out, duckdb_value v) {
  if (duckdb_is_null_value(v)) {
    return zd_append(out, "NULL", 4);
  }
  if (!zd_compound_id(v->type.id)) {
    if (v->type.id == DUCKDB_TYPE_VARCHAR) {
      return zd_append(out, (const char *)v->bytes.data, v->bytes.size);
    }
    char *s = duckdb_get_varchar(v);
    if (!s) {
      return false;
    }
    bool ok = zd_append(out, s, strlen(s));
    free(s);
    return ok;
  }
  if (v->type.id == DUCKDB_TYPE_UNION) {
    return zd_format_child(out, v->items[0]);
  }
  bool map = v->type.id == DUCKDB_TYPE_MAP;
  bool record = v->type.id == DUCKDB_TYPE_STRUCT;
  if (!zd_append(out, (record || map) ? "{" : "[", 1)) {
    return false;
  }
  for (idx_t i = 0; i < v->item_count; i++) {
    if (i && !(map && i % 2 ? zd_append(out, "=", 1) : zd_append(out, ", ", 2))) {
      return false;
    }
    if (record) {
      const char *name = v->type.names[i];
      if (!zd_append(out, "'", 1) || !zd_append(out, name, strlen(name)) ||
          !zd_append(out, "': ", 3)) {
        return false;
      }
    }
    if (!zd_format_child(out, v->items[i])) {
      return false;
    }
  }
  return zd_append(out, (record || map) ? "}" : "]", 1);
}

static inline char *duckdb_get_varchar(duckdb_value v) {
  if (!v || duckdb_is_null_value(v)) {
    return NULL;
  }
  duckdb_type id = v->type.id;
  if (zd_compound_id(id)) {
    zd_text out = {0};
    if (zd_format_child(&out, v)) {
      return out.data;
    }
    free(out.data);
    return NULL;
  }
  if (id == DUCKDB_TYPE_VARINT) {
    idx_t len;
    return (char *)zd_radix(v->bytes.data, v->bytes.size, false, v->bytes.is_negative,
                            &len);
  }
  if (id == DUCKDB_TYPE_ENUM) {
    return duckdb_enum_dictionary_value(&v->type, v->data.bits.lower);
  }
  if (id == DUCKDB_TYPE_VARCHAR) {
    return zd_copy(v->bytes.data, v->bytes.size);
  }
  if (id == DUCKDB_TYPE_BOOLEAN) {
    return v->data.bits.lower ? zd_copy("true", 4) : zd_copy("false", 5);
  }
  if (id == DUCKDB_TYPE_FLOAT || id == DUCKDB_TYPE_DOUBLE) {
    return zd_real_text(v->data.real, id == DUCKDB_TYPE_FLOAT);
  }
  if (id == DUCKDB_TYPE_BIT) {
    uint8_t *p = v->bytes.data;
    if (v->bytes.size < 2 || p[0] > 7 || v->bytes.size > SIZE_MAX / 8) {
      return NULL;
    }
    idx_t len = (v->bytes.size - 1) * 8 - p[0];
    char *s = malloc(len + 1);
    if (!s) {
      return NULL;
    }
    for (idx_t i = 0; i < len; i++) {
      idx_t j = i + p[0];
      s[i] = '0' + ((p[1 + j / 8] >> (7 - j % 8)) & 1);
    }
    s[len] = 0;
    return s;
  }
  char buf[64];
  int n = 0;
  if (zd_integral(id)) {
    bool neg = zd_negative(v);
    duckdb_uhugeint x = neg ? zd_negate(v->data.bits) : v->data.bits;
    int scale = v->type.scale;
    int pos = 63;
    do {
      buf[--pos] = '0' + zd_div10(&x);
      if (--scale == 0) {
        buf[--pos] = '.';
      }
    } while (x.lower || x.upper || scale >= 0);
    if (neg) {
      buf[--pos] = '-';
    }
    return zd_copy(buf + pos, 63 - pos);
  }
  if (id == DUCKDB_TYPE_UUID) {
    for (int i = 31; i >= 0; i--) {
      if (i == 23 || i == 19 || i == 15 || i == 11) {
        buf[n++] = '-';
      }
      uint64_t word = i >= 16 ? v->data.bits.upper : v->data.bits.lower;
      buf[n++] = "0123456789abcdef"[(word >> (4 * (i % 16))) & 15];
    }
    return zd_copy(buf, n);
  }
  if (id == DUCKDB_TYPE_BLOB) {
    if (v->bytes.size > (SIZE_MAX - 1) / 4) {
      return NULL;
    }
    char *s = malloc(4 * v->bytes.size + 1);
    if (!s) {
      return NULL;
    }
    idx_t j = 0;
    for (idx_t i = 0; i < v->bytes.size; i++) {
      int c = v->bytes.data[i];
      if (c >= 32 && c < 127 && c != '\\' && c != '\'' && c != '"') {
        s[j++] = c;
      } else {
        s[j++] = '\\';
        s[j++] = 'x';
        s[j++] = "0123456789ABCDEF"[c >> 4];
        s[j++] = "0123456789ABCDEF"[c & 15];
      }
    }
    s[j] = 0;
    return s;
  }
  return NULL;
}

/* A compound value owns a snapshot of its schema and each converted child.
 * The constructor and extraction paths use the same recursive copy operation. */
static inline bool zd_concrete_type(duckdb_logical_type t) {
  if (!t || t->id == DUCKDB_TYPE_INVALID || t->id == DUCKDB_TYPE_ANY) {
    return false;
  }
  for (idx_t i = 0; i < t->child_count; i++) {
    if (!zd_concrete_type(t->children[i])) {
      return false;
    }
  }
  return true;
}

static inline duckdb_value zd_typed_value(duckdb_logical_type owned) {
  if (!owned) {
    return NULL;
  }
  duckdb_value v = zd_new(owned->id);
  if (!v) {
    duckdb_destroy_logical_type(&owned);
    return NULL;
  }
  v->type = *owned;
  free(owned);
  return v;
}

static inline duckdb_value zd_copy_as(duckdb_value source, duckdb_logical_type target);

/* MAP stores alternating typed keys and values. Check uniqueness after
 * conversion so that e.g. 01 and 1 collide for INTEGER keys. */
static inline bool zd_key_equal(duckdb_value a, duckdb_value b) {
  if (a->is_null || b->is_null) {
    return a->is_null == b->is_null;
  }
  if (a->bytes.data) {
    return a->bytes.size == b->bytes.size &&
           a->bytes.is_negative == b->bytes.is_negative &&
           !memcmp(a->bytes.data, b->bytes.data, a->bytes.size);
  }
  if (a->type.id == DUCKDB_TYPE_DOUBLE || a->type.id == DUCKDB_TYPE_FLOAT) {
    return a->data.real == b->data.real || (isnan(a->data.real) && isnan(b->data.real));
  }
  if (a->item_count != b->item_count || a->data.bits.lower != b->data.bits.lower ||
      a->data.bits.upper != b->data.bits.upper) {
    return false;
  }
  for (idx_t i = 0; i < a->item_count; i++) {
    if (!zd_key_equal(a->items[i], b->items[i])) {
      return false;
    }
  }
  return true;
}

static inline duckdb_value zd_compound(duckdb_logical_type owned, duckdb_value *values,
                                       idx_t count) {
  if ((!values && count) || count > SIZE_MAX / sizeof(duckdb_value) ||
      !zd_concrete_type(owned)) {
    duckdb_destroy_logical_type(&owned);
    return NULL;
  }
  duckdb_value v = zd_typed_value(owned);
  if (!v) {
    return NULL;
  }
  if (count) {
    v->items = calloc(count, sizeof(duckdb_value));
    if (!v->items) {
      goto fail;
    }
  }
  for (idx_t i = 0; i < count; i++) {
    duckdb_logical_type child = v->type.children[v->type.id == DUCKDB_TYPE_STRUCT ? i
                                                 : v->type.id == DUCKDB_TYPE_MAP ? i % 2
                                                                                 : 0];
    v->items[i] = zd_copy_as(values[i], child);
    if (!v->items[i]) {
      goto fail;
    }
    v->item_count++;
    if (v->type.id == DUCKDB_TYPE_MAP && i % 2 == 0) {
      if (duckdb_is_null_value(v->items[i])) {
        goto fail;
      }
      for (idx_t j = 0; j < i; j += 2) {
        if (zd_key_equal(v->items[i], v->items[j])) {
          goto fail;
        }
      }
    }
  }
  return v;
fail:
  duckdb_destroy_value(&v);
  return NULL;
}

/* Numeric getters cast in place. Only run them on a private copy, and use
 * the resulting type to distinguish failed casts from legitimate sentinels. */
static inline bool zd_convert_child(duckdb_value v, duckdb_type id) {
  if (id >= DUCKDB_TYPE_TINYINT && id <= DUCKDB_TYPE_BIGINT) {
    return zd_int_cast(v, id, 8 << (id - DUCKDB_TYPE_TINYINT), true);
  }
  if (id >= DUCKDB_TYPE_UTINYINT && id <= DUCKDB_TYPE_UBIGINT) {
    return zd_int_cast(v, id, 8 << (id - DUCKDB_TYPE_UTINYINT), false);
  }
  if (id == DUCKDB_TYPE_HUGEINT || id == DUCKDB_TYPE_UHUGEINT) {
    return zd_int_cast(v, id, 128, id == DUCKDB_TYPE_HUGEINT);
  }
  if (id == DUCKDB_TYPE_BOOLEAN) {
    duckdb_get_bool(v);
  } else if (id == DUCKDB_TYPE_FLOAT) {
    duckdb_get_float(v);
  } else if (id == DUCKDB_TYPE_DOUBLE) {
    duckdb_get_double(v);
  } else if (id == DUCKDB_TYPE_UUID) {
    duckdb_get_uuid(v);
  } else if (id == DUCKDB_TYPE_VARCHAR) {
    char *s = duckdb_get_varchar(v);
    if (!s) {
      return false;
    }
    zd_cast(v, id);
    v->bytes.data = (uint8_t *)s;
    v->bytes.size = strlen(s);
  } else if (id == DUCKDB_TYPE_DATE || id == DUCKDB_TYPE_TIME || zd_ticks(id)) {
    return zd_temporal(v, id);
  }
  return v->type.id == id;
}

/* DuckDB 1.2.2 constructs MAP values through typed casts. Split only at
 * top-level delimiters, leaving nested literals for the child cast. */
static inline duckdb_value zd_token(const char **cursor, char close, bool key) {
  const char *start = zd_skip(*cursor), *p = start;
  char quote = 0;
  size_t depth = 0;
  while (*p) {
    char c = *p;
    if (quote) {
      if (c == '\\' && p[1]) {
        p++;
      } else if (c == quote) {
        quote = 0;
      }
    } else if (c == '\'' || c == '"') {
      quote = c;
    } else if (c == '[' || c == '{') {
      depth++;
    } else if (!depth && (c == close || c == ',' || (key && c == '='))) {
      break;
    } else if (c == ']' || c == '}') {
      if (!depth) {
        return NULL;
      }
      depth--;
    }
    p++;
  }
  if (!*p || quote || depth || (key && *p != '=')) {
    return NULL;
  }
  *cursor = p;
  while (p > start && (p[-1] == ' ' || (p[-1] >= 9 && p[-1] <= 13))) {
    p--;
  }
  size_t n = p - start;
  if (n == 4 && (start[0] | 32) == 'n' && (start[1] | 32) == 'u' &&
      (start[2] | 32) == 'l' && (start[3] | 32) == 'l') {
    return duckdb_create_null_value();
  }
  if (n >= 2 && (*start == '\'' || *start == '"') && p[-1] == *start) {
    duckdb_value token = duckdb_create_varchar_length(start + 1, n - 2);
    if (!token) {
      return NULL;
    }
    uint8_t *bytes = token->bytes.data;
    idx_t used = 0;
    for (idx_t i = 0; i < token->bytes.size; i++) {
      if (bytes[i] == '\\' && i + 1 < token->bytes.size) {
        i++;
      }
      bytes[used++] = bytes[i];
    }
    bytes[used] = 0;
    token->bytes.size = used;
    return token;
  }
  return duckdb_create_varchar_length(start, n);
}

static inline duckdb_value zd_parse_collection(duckdb_value source,
                                               duckdb_logical_type target) {
  bool map = target->id == DUCKDB_TYPE_MAP;
  char close = map ? '}' : ']';
  const char *s = (const char *)source->bytes.data, *p = zd_skip(s);
  if (*p != (map ? '{' : '[')) {
    return NULL;
  }
  p = zd_skip(p + 1);
  duckdb_value *parts = NULL, result = NULL;
  idx_t count = 0, capacity = 0;
  while (*p != close) {
    if (count == capacity) {
      if (capacity > SIZE_MAX / sizeof(duckdb_value) / 2) {
        goto done;
      }
      capacity = capacity ? capacity * 2 : 8;
      duckdb_value *more = realloc(parts, capacity * sizeof(duckdb_value));
      if (!more) {
        goto done;
      }
      parts = more;
    }
    bool key = map && count % 2 == 0;
    duckdb_value part = zd_token(&p, close, key);
    if (!part) {
      goto done;
    }
    parts[count++] = part;
    if (*p == close) {
      break;
    }
    p = zd_skip(p + 1);
    if (*p == close && !key) {
      goto done;
    }
    if (*p == close && key) {
      parts[count] = duckdb_create_varchar("");
      if (!parts[count]) {
        goto done;
      }
      count++;
    }
  }
  if (zd_skip(p + 1) != s + source->bytes.size ||
      (target->id == DUCKDB_TYPE_ARRAY && target->array_size != count)) {
    goto done;
  }
  result = zd_compound(zd_clone_type(target), parts, count);
done:
  for (idx_t i = 0; i < count; i++) {
    duckdb_destroy_value(&parts[i]);
  }
  free(parts);
  return result;
}

/* Cost ordering from DuckDB's cast_rules.cpp for implicit numeric widening. */
static inline int zd_member_cost(duckdb_type from, duckdb_type to) {
  if (from == to) {
    return 0;
  }
  if (from == DUCKDB_TYPE_FLOAT && to == DUCKDB_TYPE_DOUBLE) {
    return 104;
  }
  bool sign = from >= DUCKDB_TYPE_TINYINT && from <= DUCKDB_TYPE_BIGINT;
  bool unsign = from >= DUCKDB_TYPE_UTINYINT && from <= DUCKDB_TYPE_UBIGINT;
  if (!sign && !unsign && from != DUCKDB_TYPE_HUGEINT && from != DUCKDB_TYPE_UHUGEINT) {
    return -1;
  }
  if (to == DUCKDB_TYPE_DOUBLE) {
    return 104;
  }
  if (to == DUCKDB_TYPE_FLOAT) {
    return 110;
  }
  if (to == DUCKDB_TYPE_HUGEINT && (sign || unsign)) {
    return 103;
  }
  if (unsign &&
      (to == DUCKDB_TYPE_UHUGEINT || (to > from && to <= DUCKDB_TYPE_UBIGINT))) {
    return 110;
  }
  if ((sign || unsign) && to >= DUCKDB_TYPE_TINYINT && to <= DUCKDB_TYPE_BIGINT &&
      to - DUCKDB_TYPE_TINYINT >
          from - (sign ? DUCKDB_TYPE_TINYINT : DUCKDB_TYPE_UTINYINT)) {
    return to == DUCKDB_TYPE_BIGINT ? 101 : to == DUCKDB_TYPE_INTEGER ? 102 : 110;
  }
  return -1;
}

static inline duckdb_value zd_union_cast(duckdb_value source,
                                         duckdb_logical_type target) {
  idx_t selected = 0;
  int best = 1000;
  bool ambiguous = false;
  if (source->type.id == DUCKDB_TYPE_UNION) {
    const char *name = source->type.names[source->data.bits.lower];
    while (selected < target->count && strcmp(name, target->names[selected])) {
      selected++;
    }
    if (selected == target->count) {
      return NULL;
    }
    source = source->items[0];
  } else {
    for (idx_t i = 0; i < target->count; i++) {
      int cost = zd_member_cost(source->type.id, target->children[i]->id);
      if (cost < 0 || cost > best) {
        continue;
      }
      ambiguous = cost == best;
      selected = i;
      best = cost;
    }
    if (ambiguous || best == 1000) {
      return NULL;
    }
  }
  duckdb_value v = zd_typed_value(zd_clone_type(target));
  if (!v) {
    return NULL;
  }
  v->items = calloc(1, sizeof(duckdb_value));
  if (!v->items || !(v->items[0] = zd_copy_as(source, target->children[selected]))) {
    duckdb_destroy_value(&v);
    return NULL;
  }
  v->item_count = 1;
  v->data.bits.lower = selected;
  return v;
}

static inline duckdb_value zd_copy_as(duckdb_value source, duckdb_logical_type target) {
  if (!source || !target) {
    return NULL;
  }
  if (duckdb_is_null_value(source)) {
    duckdb_value v = zd_typed_value(zd_clone_type(target));
    if (v) {
      v->is_null = true;
    }
    return v;
  }
  duckdb_type id = target->id, from = source->type.id;
  if (id == DUCKDB_TYPE_UNION) {
    return zd_union_cast(source, target);
  }
  if (from == DUCKDB_TYPE_VARCHAR &&
      (id == DUCKDB_TYPE_LIST || id == DUCKDB_TYPE_ARRAY || id == DUCKDB_TYPE_MAP)) {
    return zd_parse_collection(source, target);
  }
  if (id == DUCKDB_TYPE_MAP) {
    return from == id
               ? zd_compound(zd_clone_type(target), source->items, source->item_count)
               : NULL;
  }
  if (zd_compound_id(id)) {
    if (id == DUCKDB_TYPE_STRUCT) {
      if (from != id || target->child_count != source->item_count) {
        return NULL;
      }
      /* Do not silently relabel fields when schemas differ. */
      for (idx_t i = 0; i < source->item_count; i++) {
        if (strcmp(target->names[i], source->type.names[i])) {
          return NULL;
        }
      }
    } else if ((from != DUCKDB_TYPE_LIST && from != DUCKDB_TYPE_ARRAY) ||
               (id == DUCKDB_TYPE_ARRAY && target->array_size != source->item_count)) {
      return NULL;
    }
    return zd_compound(zd_clone_type(target), source->items, source->item_count);
  }
  if (zd_compound_id(from)) {
    if (id != DUCKDB_TYPE_VARCHAR) {
      return NULL;
    }
    zd_text out = {0};
    if (!zd_format_child(&out, source)) {
      free(out.data);
      return NULL;
    }
    duckdb_value text = zd_typed_value(zd_clone_type(target));
    if (!text) {
      free(out.data);
      return NULL;
    }
    text->bytes.data = (uint8_t *)out.data;
    text->bytes.size = out.used;
    return text;
  }
  if (id == from && id == DUCKDB_TYPE_DECIMAL &&
      (target->width != source->type.width || target->scale != source->type.scale)) {
    return NULL;
  }
  bool direct = id == from && id != DUCKDB_TYPE_ENUM;
  duckdb_value v = zd_typed_value(zd_clone_type(direct ? target : &source->type));
  if (!v) {
    return NULL;
  }
  v->data = source->data;
  if (source->bytes.data) {
    v->bytes = source->bytes;
    v->bytes.data = zd_copy(source->bytes.data, source->bytes.size);
    if (!v->bytes.data) {
      goto fail;
    }
  }
  if (direct) {
    return v;
  }
  if (id == DUCKDB_TYPE_ENUM) {
    char *label = duckdb_get_varchar(v);
    if (!label) {
      goto fail;
    }
    idx_t i = 0;
    while (i < target->count && strcmp(label, target->names[i])) {
      i++;
    }
    free(label);
    if (i == target->count) {
      goto fail;
    }
    zd_cast(v, id);
    v->data.bits.lower = i;
  } else if (from != id && !zd_convert_child(v, id)) {
    goto fail;
  }
  duckdb_logical_type type = zd_clone_type(target);
  if (!type) {
    goto fail;
  }
  zd_clear_type(&v->type);
  v->type = *type;
  free(type);
  return v;
fail:
  duckdb_destroy_value(&v);
  return NULL;
}

static inline duckdb_value duckdb_create_struct_value(duckdb_logical_type t,
                                                      duckdb_value *values) {
  if (!values || !t || t->id != DUCKDB_TYPE_STRUCT) {
    return NULL;
  }
  return zd_compound(zd_clone_type(t), values, t->child_count);
}

static inline duckdb_value duckdb_create_list_value(duckdb_logical_type t,
                                                    duckdb_value *values, idx_t count) {
  if (!values) {
    return NULL;
  }
  return zd_compound(duckdb_create_list_type(t), values, count);
}

static inline duckdb_value
duckdb_create_array_value(duckdb_logical_type t, duckdb_value *values, idx_t count) {
  if (!values) {
    return NULL;
  }
  return zd_compound(duckdb_create_array_type(t, count), values, count);
}

static inline idx_t duckdb_get_map_size(duckdb_value v) {
  return v && v->type.id == DUCKDB_TYPE_MAP ? v->item_count / 2 : 0;
}

static inline duckdb_value duckdb_get_map_key(duckdb_value v, idx_t i) {
  return i < duckdb_get_map_size(v) ? zd_copy_as(v->items[2 * i], v->type.children[0])
                                    : NULL;
}

static inline duckdb_value duckdb_get_map_value(duckdb_value v, idx_t i) {
  return i < duckdb_get_map_size(v)
             ? zd_copy_as(v->items[2 * i + 1], v->type.children[1])
             : NULL;
}

static inline idx_t duckdb_get_list_size(duckdb_value v) {
  return v && v->type.id == DUCKDB_TYPE_LIST ? v->item_count : 0;
}

static inline duckdb_value duckdb_get_list_child(duckdb_value v, idx_t index) {
  if (index >= duckdb_get_list_size(v)) {
    return NULL;
  }
  return zd_copy_as(v->items[index], v->type.children[0]);
}

static inline duckdb_value duckdb_get_struct_child(duckdb_value v, idx_t index) {
  if (!v || v->type.id != DUCKDB_TYPE_STRUCT || index >= v->item_count) {
    return NULL;
  }
  return zd_copy_as(v->items[index], v->type.children[index]);
}

/* DuckDB 1.2.2 flat data chunks. Only the chunk owns vector handles. */
typedef enum duckdb_state { DuckDBSuccess = 0, DuckDBError = 1 } duckdb_state;

typedef struct {
  uint64_t offset, length;
} duckdb_list_entry;

typedef struct {
  union {
    struct {
      uint32_t length;
      char prefix[4];
      char *ptr;
    } pointer;

    struct {
      uint32_t length;
      char inlined[12];
    } inlined;
  } value;
} duckdb_string_t;

static inline idx_t duckdb_vector_size(void) {
  return 2048;
}

static inline uint32_t duckdb_string_t_length(duckdb_string_t s) {
  return s.value.inlined.length;
}

static inline bool duckdb_string_is_inlined(duckdb_string_t s) {
  return duckdb_string_t_length(s) <= 12;
}

static inline const char *duckdb_string_t_data(duckdb_string_t *s) {
  return duckdb_string_is_inlined(*s) ? s->value.inlined.inlined : s->value.pointer.ptr;
}

/* The heap is separate from writable string slots: clients can copy slots
 * between rows and retain earlier pointers until the chunk is reset. */
struct zd_string_block {
  struct zd_string_block *next;
};

typedef struct _duckdb_vector {
  duckdb_logical_type type;
  void *data;
  uint64_t *validity;
  struct zd_string_block *strings;
  struct _duckdb_vector **children;
  idx_t child_count, capacity, list_size;
} *duckdb_vector;

typedef struct _duckdb_data_chunk {
  duckdb_vector *columns;
  idx_t count, size;
} *duckdb_data_chunk;

static inline bool zd_string_type(duckdb_type id) {
  return id == DUCKDB_TYPE_VARCHAR || id == DUCKDB_TYPE_BLOB || id == DUCKDB_TYPE_BIT ||
         id == DUCKDB_TYPE_VARINT;
}

static inline bool zd_list_type(duckdb_type id) {
  return id == DUCKDB_TYPE_LIST || id == DUCKDB_TYPE_MAP;
}

static inline size_t zd_stride(duckdb_logical_type t) {
  duckdb_type id = t->id;
  if (id == DUCKDB_TYPE_ENUM) {
    id = duckdb_enum_internal_type(t);
  }
  if (id == DUCKDB_TYPE_DECIMAL) {
    id = duckdb_decimal_internal_type(t);
  }
  if (zd_string_type(id)) {
    return sizeof(duckdb_string_t);
  }
  if (zd_list_type(id)) {
    return sizeof(duckdb_list_entry);
  }
  switch (id) {
  case DUCKDB_TYPE_BOOLEAN:
  case DUCKDB_TYPE_TINYINT:
  case DUCKDB_TYPE_UTINYINT:
    return 1;
  case DUCKDB_TYPE_SMALLINT:
  case DUCKDB_TYPE_USMALLINT:
    return 2;
  case DUCKDB_TYPE_INTEGER:
  case DUCKDB_TYPE_UINTEGER:
  case DUCKDB_TYPE_DATE:
  case DUCKDB_TYPE_FLOAT:
  case DUCKDB_TYPE_SQLNULL:
    return 4;
  case DUCKDB_TYPE_BIGINT:
  case DUCKDB_TYPE_UBIGINT:
  case DUCKDB_TYPE_DOUBLE:
  case DUCKDB_TYPE_TIME:
  case DUCKDB_TYPE_TIME_TZ:
  case DUCKDB_TYPE_TIMESTAMP:
  case DUCKDB_TYPE_TIMESTAMP_S:
  case DUCKDB_TYPE_TIMESTAMP_MS:
  case DUCKDB_TYPE_TIMESTAMP_NS:
  case DUCKDB_TYPE_TIMESTAMP_TZ:
    return 8;
  case DUCKDB_TYPE_UUID:
  case DUCKDB_TYPE_HUGEINT:
  case DUCKDB_TYPE_UHUGEINT:
    return sizeof(duckdb_hugeint);
  case DUCKDB_TYPE_INTERVAL:
    return sizeof(duckdb_interval);
  default:
    return 0;
  }
}

static inline void zd_vector_clear(duckdb_vector v, bool destroy) {
  if (!v) {
    return;
  }
  for (idx_t i = 0; i < v->child_count; i++) {
    zd_vector_clear(v->children[i], destroy);
  }
  while (v->strings) {
    struct zd_string_block *block = v->strings;
    v->strings = block->next;
    free(block);
  }
  free(v->validity);
  v->validity = NULL;
  v->list_size = 0;
  if (destroy) {
    free(v->data);
    free(v->children);
    duckdb_destroy_logical_type(&v->type);
    free(v);
  }
}

static inline idx_t zd_mask_words(idx_t rows) {
  return rows / 64 + (rows % 64 != 0);
}

/* Struct members share their parent's row count. Array children are flattened,
 * whereas lists have independent offsets, capacity and cardinality. */
static inline bool zd_grow(duckdb_vector v, idx_t capacity) {
  if (capacity <= v->capacity) {
    return true;
  }
  if (capacity > SIZE_MAX) {
    return false;
  }
  duckdb_type id = v->type->id;
  if (!zd_list_type(id)) {
    idx_t factor = id == DUCKDB_TYPE_ARRAY ? v->type->array_size : 1;
    if (!factor || capacity > SIZE_MAX / factor) {
      return false;
    }
    for (idx_t i = 0; i < v->child_count; i++) {
      if (!zd_grow(v->children[i], capacity * factor)) {
        return false;
      }
    }
  }
  size_t width = zd_stride(v->type);
  if (width) {
    if (capacity > SIZE_MAX / width) {
      return false;
    }
    void *data = realloc(v->data, capacity * width);
    if (!data) {
      return false;
    }
    v->data = data;
  } else if (!v->child_count && id != DUCKDB_TYPE_STRUCT) {
    return false;
  }
  if (v->validity) {
    idx_t old = zd_mask_words(v->capacity), words = zd_mask_words(capacity);
    uint64_t *mask = realloc(v->validity, words * sizeof(uint64_t));
    if (!mask) {
      return false;
    }
    memset(mask + old, 255, (words - old) * sizeof(uint64_t));
    v->validity = mask;
  }
  v->capacity = capacity;
  return true;
}

/* Takes ownership of type, including on allocation failure. */
static inline duckdb_vector zd_vector_new(duckdb_logical_type type, idx_t capacity) {
  if (!type) {
    return NULL;
  }
  duckdb_vector v = calloc(1, sizeof(struct _duckdb_vector));
  if (!v) {
    duckdb_destroy_logical_type(&type);
    return NULL;
  }
  v->type = type;
  bool list = zd_list_type(type->id), array = type->id == DUCKDB_TYPE_ARRAY;
  idx_t count = list || array ? 1 : duckdb_struct_type_child_count(type);
  if (count) {
    v->children = calloc(count, sizeof(duckdb_vector));
    if (!v->children) {
      goto fail;
    }
  }
  for (idx_t i = 0; i < count; i++) {
    duckdb_logical_type child = list    ? duckdb_list_type_child_type(type)
                                : array ? duckdb_array_type_child_type(type)
                                        : duckdb_struct_type_child_type(type, i);
    v->children[i] = zd_vector_new(child, list ? duckdb_vector_size() : 0);
    if (!v->children[i]) {
      goto fail;
    }
    v->child_count++;
  }
  if (!zd_grow(v, capacity)) {
    goto fail;
  }
  return v;
fail:
  zd_vector_clear(v, true);
  return NULL;
}

static inline void duckdb_destroy_data_chunk(duckdb_data_chunk *chunk) {
  if (!chunk || !*chunk) {
    return;
  }
  duckdb_data_chunk c = *chunk;
  for (idx_t i = 0; i < c->count; i++) {
    zd_vector_clear(c->columns[i], true);
  }
  free(c->columns);
  free(c);
  *chunk = NULL;
}

static inline duckdb_data_chunk duckdb_create_data_chunk(duckdb_logical_type *types,
                                                         idx_t count) {
  if (!types || count > SIZE_MAX / sizeof(duckdb_vector)) {
    return NULL;
  }
  duckdb_data_chunk c = calloc(1, sizeof(struct _duckdb_data_chunk));
  if (!c) {
    return NULL;
  }
  c->columns = calloc(count, sizeof(duckdb_vector));
  if (!c->columns && count) {
    free(c);
    return NULL;
  }
  for (idx_t i = 0; i < count; i++) {
    c->columns[i] = zd_vector_new(zd_clone_type(types[i]), duckdb_vector_size());
    if (!c->columns[i]) {
      duckdb_destroy_data_chunk(&c);
      return NULL;
    }
    c->count++;
  }
  return c;
}

static inline void duckdb_data_chunk_reset(duckdb_data_chunk c) {
  if (c) {
    for (idx_t i = 0; i < c->count; i++) {
      zd_vector_clear(c->columns[i], false);
    }
    c->size = 0;
  }
}

static inline idx_t duckdb_data_chunk_get_column_count(duckdb_data_chunk c) {
  return c ? c->count : 0;
}

static inline duckdb_vector duckdb_data_chunk_get_vector(duckdb_data_chunk c,
                                                         idx_t col) {
  return c && col < c->count ? c->columns[col] : NULL;
}

static inline idx_t duckdb_data_chunk_get_size(duckdb_data_chunk c) {
  return c ? c->size : 0;
}

static inline void duckdb_data_chunk_set_size(duckdb_data_chunk c, idx_t size) {
  if (c && size <= duckdb_vector_size()) {
    c->size = size;
  }
}

static inline duckdb_logical_type duckdb_vector_get_column_type(duckdb_vector v) {
  return v ? zd_clone_type(v->type) : NULL;
}

static inline void *duckdb_vector_get_data(duckdb_vector v) {
  return v ? v->data : NULL;
}

static inline uint64_t *duckdb_vector_get_validity(duckdb_vector v) {
  return v ? v->validity : NULL;
}

static inline void duckdb_vector_ensure_validity_writable(duckdb_vector v) {
  if (v && !v->validity) {
    size_t bytes = zd_mask_words(v->capacity) * sizeof(uint64_t);
    v->validity = malloc(bytes);
    if (v->validity) {
      memset(v->validity, 255, bytes);
    }
  }
}

static inline void duckdb_vector_assign_string_element_len(duckdb_vector v, idx_t index,
                                                           const char *s, idx_t len) {
  if (!v || !zd_string_type(v->type->id) || index >= v->capacity || len > UINT32_MAX ||
      len > SIZE_MAX - sizeof(struct zd_string_block) || (!s && len)) {
    return;
  }
  duckdb_string_t slot = {0};
  if (len <= 12) {
    slot.value.inlined.length = len;
    if (len) {
      memcpy(slot.value.inlined.inlined, s, len);
    }
  } else {
    struct zd_string_block *block = malloc(sizeof(struct zd_string_block) + len);
    if (!block) {
      return;
    }
    block->next = v->strings;
    v->strings = block;
    slot.value.pointer.length = len;
    memcpy(slot.value.pointer.prefix, s, 4);
    slot.value.pointer.ptr = (char *)(block + 1);
    memcpy(slot.value.pointer.ptr, s, len);
  }
  ((duckdb_string_t *)v->data)[index] = slot;
}

static inline void duckdb_vector_assign_string_element(duckdb_vector v, idx_t index,
                                                       const char *s) {
  if (s) {
    duckdb_vector_assign_string_element_len(v, index, s, strlen(s));
  }
}

static inline duckdb_vector duckdb_list_vector_get_child(duckdb_vector v) {
  return v && zd_list_type(v->type->id) ? v->children[0] : NULL;
}

static inline idx_t duckdb_list_vector_get_size(duckdb_vector v) {
  return v ? v->list_size : 0;
}

static inline duckdb_state duckdb_list_vector_set_size(duckdb_vector v, idx_t size) {
  if (!duckdb_list_vector_get_child(v)) {
    return DuckDBError;
  }
  v->list_size = size;
  return DuckDBSuccess;
}

static inline duckdb_state duckdb_list_vector_reserve(duckdb_vector v, idx_t capacity) {
  duckdb_vector child = duckdb_list_vector_get_child(v);
  return child && zd_grow(child, capacity) ? DuckDBSuccess : DuckDBError;
}

static inline duckdb_vector duckdb_struct_vector_get_child(duckdb_vector v, idx_t i) {
  return v && i < duckdb_struct_type_child_count(v->type) ? v->children[i] : NULL;
}

static inline duckdb_vector duckdb_array_vector_get_child(duckdb_vector v) {
  return v && v->type->id == DUCKDB_TYPE_ARRAY ? v->children[0] : NULL;
}

/* Scalar and aggregate function signatures are copied into overload sets. The
 * executable and its extra data are shared until the last signature is destroyed. */
typedef void (*duckdb_delete_callback_t)(void *data);

typedef enum duckdb_cast_mode {
  DUCKDB_CAST_NORMAL = 0,
  DUCKDB_CAST_TRY = 1
} duckdb_cast_mode;

typedef struct _duckdb_function_info {
  duckdb_cast_mode mode;
  void *extra;
  bool failed;
  char *error;
  int64_t call; /* The engine's number of a table function call. */
} *duckdb_function_info;

typedef void (*duckdb_scalar_function_t)(duckdb_function_info info,
                                         duckdb_data_chunk input, duckdb_vector output);

struct zd_function_body {
  size_t refs;
  duckdb_scalar_function_t execute;
  struct zd_aggregate_callbacks *aggregate;
  void *extra;
  duckdb_delete_callback_t destroy;
};

typedef struct _duckdb_scalar_function {
  char *name;
  duckdb_logical_type *parameters;
  idx_t count;
  duckdb_logical_type varargs, result;
  bool special, volatile_function, failed;
  struct zd_function_body *body;
} *duckdb_scalar_function;

typedef struct _duckdb_scalar_function_set {
  char *name;
  duckdb_scalar_function *functions;
  idx_t count;
} *duckdb_scalar_function_set;

static inline duckdb_scalar_function duckdb_create_scalar_function(void) {
  duckdb_scalar_function f = calloc(1, sizeof(struct _duckdb_scalar_function));
  if (!f) {
    return NULL;
  }
  f->body = calloc(1, sizeof(struct zd_function_body));
  if (!f->body) {
    free(f);
    return NULL;
  }
  f->body->refs = 1;
  return f;
}

static inline void zd_release_body(struct zd_function_body *body) {
  if (--body->refs == 0) {
    if (body->extra && body->destroy) {
      body->destroy(body->extra);
    }
    free(body->aggregate);
    free(body);
  }
}

static inline void duckdb_destroy_scalar_function(duckdb_scalar_function *function) {
  if (!function || !*function) {
    return;
  }
  duckdb_scalar_function f = *function;
  *function = NULL;
  for (idx_t i = 0; i < f->count; i++) {
    duckdb_destroy_logical_type(&f->parameters[i]);
  }
  free(f->parameters);
  free(f->name);
  duckdb_destroy_logical_type(&f->varargs);
  duckdb_destroy_logical_type(&f->result);
  zd_release_body(f->body);
  free(f);
}

static inline void duckdb_scalar_function_set_name(duckdb_scalar_function f,
                                                   const char *name) {
  if (!f || !name) {
    return;
  }
  char *copy = zd_copy(name, strlen(name));
  if (!copy) {
    f->failed = true;
    return;
  }
  free(f->name);
  f->name = copy;
}

static inline void zd_scalar_type(duckdb_scalar_function f, duckdb_logical_type *slot,
                                  duckdb_logical_type t) {
  if (!t) {
    return;
  }
  duckdb_logical_type copy = zd_clone_type(t);
  if (!copy) {
    f->failed = true;
    return;
  }
  duckdb_destroy_logical_type(slot);
  *slot = copy;
}

static inline void duckdb_scalar_function_set_varargs(duckdb_scalar_function f,
                                                      duckdb_logical_type t) {
  if (f) {
    zd_scalar_type(f, &f->varargs, t);
  }
}

static inline void duckdb_scalar_function_set_return_type(duckdb_scalar_function f,
                                                          duckdb_logical_type t) {
  if (f) {
    zd_scalar_type(f, &f->result, t);
  }
}

static inline void duckdb_scalar_function_add_parameter(duckdb_scalar_function f,
                                                        duckdb_logical_type t) {
  if (!f || !t) {
    return;
  }
  if (f->count >= SIZE_MAX / sizeof(duckdb_logical_type)) {
    f->failed = true;
    return;
  }
  duckdb_logical_type *p =
      realloc(f->parameters, (f->count + 1) * sizeof(duckdb_logical_type));
  if (!p) {
    f->failed = true;
    return;
  }
  f->parameters = p;
  p[f->count] = NULL;
  zd_scalar_type(f, &p[f->count], t);
  if (p[f->count]) {
    f->count++;
  }
}

static inline void
duckdb_scalar_function_set_special_handling(duckdb_scalar_function f) {
  if (f) {
    f->special = true;
  }
}

static inline void duckdb_scalar_function_set_volatile(duckdb_scalar_function f) {
  if (f) {
    f->volatile_function = true;
  }
}

static inline void
duckdb_scalar_function_set_extra_info(duckdb_scalar_function f, void *extra,
                                      duckdb_delete_callback_t destroy) {
  if (f && extra) {
    f->body->extra = extra;
    f->body->destroy = destroy;
  }
}

static inline void
duckdb_scalar_function_set_function(duckdb_scalar_function f,
                                    duckdb_scalar_function_t execute) {
  if (f && execute) {
    f->body->execute = execute;
  }
}

static inline void *duckdb_scalar_function_get_extra_info(duckdb_function_info info) {
  return info ? info->extra : NULL;
}

static inline void duckdb_scalar_function_set_error(duckdb_function_info info,
                                                    const char *error) {
  if (!info || !error) {
    return;
  }
  char *message = zd_copy(error, strlen(error));
  free(info->error);
  info->error = message;
  info->failed = true;
}

static inline duckdb_scalar_function_set
duckdb_create_scalar_function_set(const char *name) {
  if (!name || !*name) {
    return NULL;
  }
  duckdb_scalar_function_set set =
      calloc(1, sizeof(struct _duckdb_scalar_function_set));
  if (!set) {
    return NULL;
  }
  set->name = zd_copy(name, strlen(name));
  if (!set->name) {
    free(set);
    return NULL;
  }
  return set;
}

static inline void
duckdb_destroy_scalar_function_set(duckdb_scalar_function_set *functions) {
  if (!functions || !*functions) {
    return;
  }
  duckdb_scalar_function_set set = *functions;
  *functions = NULL;
  for (idx_t i = 0; i < set->count; i++) {
    duckdb_destroy_scalar_function(&set->functions[i]);
  }
  free(set->functions);
  free(set->name);
  free(set);
}

static inline duckdb_state
duckdb_add_scalar_function_to_set(duckdb_scalar_function_set set,
                                  duckdb_scalar_function f) {
  if (!set || !f || f->failed ||
      set->count >= SIZE_MAX / sizeof(duckdb_scalar_function)) {
    return DuckDBError;
  }
  duckdb_scalar_function copy = calloc(1, sizeof(struct _duckdb_scalar_function));
  if (!copy) {
    return DuckDBError;
  }
  copy->body = f->body;
  copy->body->refs++;
  copy->special = f->special;
  copy->volatile_function = f->volatile_function;
  duckdb_scalar_function_set_name(copy, f->name);
  duckdb_scalar_function_set_varargs(copy, f->varargs);
  duckdb_scalar_function_set_return_type(copy, f->result);
  for (idx_t i = 0; i < f->count; i++) {
    duckdb_scalar_function_add_parameter(copy, f->parameters[i]);
  }
  if (copy->failed) {
    duckdb_destroy_scalar_function(&copy);
    return DuckDBError;
  }
  duckdb_scalar_function *p =
      realloc(set->functions, (set->count + 1) * sizeof(duckdb_scalar_function));
  if (!p) {
    duckdb_destroy_scalar_function(&copy);
    return DuckDBError;
  }
  set->functions = p;
  p[set->count++] = copy;
  return DuckDBSuccess;
}

static inline bool zd_parameter_matches(duckdb_logical_type expected,
                                        duckdb_logical_type actual) {
  if (expected->id == DUCKDB_TYPE_ANY) {
    return true;
  }
  if (expected->id != actual->id || expected->width != actual->width ||
      expected->scale != actual->scale || expected->array_size != actual->array_size ||
      expected->count != actual->count ||
      expected->child_count != actual->child_count) {
    return false;
  }
  for (idx_t i = 0; i < expected->count; i++) {
    if (strcmp(expected->names[i], actual->names[i])) {
      return false;
    }
  }
  for (idx_t i = 0; i < expected->child_count; i++) {
    if (!zd_parameter_matches(expected->children[i], actual->children[i])) {
      return false;
    }
  }
  return true;
}

static inline bool zd_accepts_chunk(duckdb_scalar_function f, duckdb_data_chunk input) {
  if (input->count < f->count || (!f->varargs && input->count != f->count)) {
    return false;
  }
  for (idx_t i = 0; i < input->count; i++) {
    if (!zd_parameter_matches(i < f->count ? f->parameters[i] : f->varargs,
                              input->columns[i]->type)) {
      return false;
    }
  }
  return true;
}

static inline duckdb_scalar_function zd_resolve_overload(duckdb_scalar_function_set set,
                                                         duckdb_data_chunk input) {
  duckdb_scalar_function f = NULL;
  for (idx_t i = 0; i < set->count; i++) {
    duckdb_scalar_function candidate = set->functions[i];
    if (!zd_accepts_chunk(candidate, input)) {
      continue;
    }
    if (f) {
      return NULL;
    }
    f = candidate;
  }
  if (!f || !f->name || !*f->name || !zd_concrete_type(f->result)) {
    return NULL;
  }
  return f;
}

/* Module-local flat batch invocation. No SQL binder, implicit argument casts,
 * constant folding or catalog registration. The caller owns the returned chunk
 * and any error message. */
static inline duckdb_state ziran_duckdb_execute_scalar(duckdb_scalar_function_set set,
                                                       duckdb_data_chunk input,
                                                       duckdb_data_chunk *output,
                                                       char **error) {
  if (error) {
    *error = NULL;
  }
  if (!output) {
    return DuckDBError;
  }
  *output = NULL;
  if (!set || !input) {
    return DuckDBError;
  }
  duckdb_scalar_function f = zd_resolve_overload(set, input);
  if (!f || !f->body->execute) {
    return DuckDBError;
  }
  duckdb_data_chunk result = duckdb_create_data_chunk(&f->result, 1);
  if (!result) {
    return DuckDBError;
  }
  result->size = input->size;
  duckdb_vector out = result->columns[0];
  /* An explicit SQLNULL argument is a constant null, unlike a nullable
   * flat column. Special handling lets the callback process that argument. */
  if (!f->special) {
    for (idx_t i = 0; i < input->count; i++) {
      if (input->columns[i]->type->id != DUCKDB_TYPE_SQLNULL) {
        continue;
      }
      duckdb_vector_ensure_validity_writable(out);
      if (!out->validity) {
        duckdb_destroy_data_chunk(&result);
        return DuckDBError;
      }
      memset(out->validity, 0, zd_mask_words(input->size) * sizeof(uint64_t));
      *output = result;
      return DuckDBSuccess;
    }
  }
  struct _duckdb_function_info info = {0};
  info.extra = f->body->extra;
  if (input->size) {
    f->body->execute(&info, input, out);
  }
  if (info.failed) {
    if (error) {
      *error = info.error;
    } else {
      free(info.error);
    }
    duckdb_destroy_data_chunk(&result);
    return DuckDBError;
  }
  /* Flat callbacks own the output validity mask. For a nonvolatile
   * zero-argument function DuckDB materializes the first result as a constant. */
  if (!input->count && !f->volatile_function && input->size > 1 && !out->child_count) {
    size_t width = zd_stride(out->type);
    bool valid = duckdb_validity_row_is_valid(out->validity, 0);
    for (idx_t row = 1; row < input->size; row++) {
      if (valid) {
        memcpy((uint8_t *)out->data + row * width, out->data, width);
      }
      duckdb_validity_set_row_validity(out->validity, row, valid);
    }
  }
  *output = result;
  return DuckDBSuccess;
}

/* Aggregate state pointers address the callback's storage directly. */
typedef struct _duckdb_aggregate_state {
  void *internal_ptr;
} *duckdb_aggregate_state;

typedef idx_t (*duckdb_aggregate_state_size)(duckdb_function_info info);
typedef void (*duckdb_aggregate_init_t)(duckdb_function_info info,
                                        duckdb_aggregate_state state);
typedef void (*duckdb_aggregate_destroy_t)(duckdb_aggregate_state *states, idx_t count);
typedef void (*duckdb_aggregate_update_t)(duckdb_function_info info,
                                          duckdb_data_chunk input,
                                          duckdb_aggregate_state *states);
typedef void (*duckdb_aggregate_combine_t)(duckdb_function_info info,
                                           duckdb_aggregate_state *source,
                                           duckdb_aggregate_state *target, idx_t count);
typedef void (*duckdb_aggregate_finalize_t)(duckdb_function_info info,
                                            duckdb_aggregate_state *source,
                                            duckdb_vector result, idx_t count,
                                            idx_t offset);

struct zd_aggregate_callbacks {
  duckdb_aggregate_state_size size;
  duckdb_aggregate_init_t init;
  duckdb_aggregate_update_t update;
  duckdb_aggregate_combine_t combine;
  duckdb_aggregate_finalize_t finalize;
  duckdb_aggregate_destroy_t destroy;
};

/* Keep distinct public handles while reusing the signature, overload snapshot,
 * and extra-data ownership machinery used by scalar callbacks. */
typedef struct _duckdb_aggregate_function {
  duckdb_scalar_function signature;
} *duckdb_aggregate_function;

typedef struct _duckdb_aggregate_function_set {
  duckdb_scalar_function_set signatures;
} *duckdb_aggregate_function_set;

static inline duckdb_aggregate_function duckdb_create_aggregate_function(void) {
  duckdb_aggregate_function f = calloc(1, sizeof(struct _duckdb_aggregate_function));
  if (!f) {
    return NULL;
  }
  f->signature = duckdb_create_scalar_function();
  if (!f->signature) {
    free(f);
    return NULL;
  }
  f->signature->body->aggregate = calloc(1, sizeof(struct zd_aggregate_callbacks));
  if (!f->signature->body->aggregate) {
    duckdb_destroy_scalar_function(&f->signature);
    free(f);
    return NULL;
  }
  return f;
}

static inline void duckdb_destroy_aggregate_function(duckdb_aggregate_function *f) {
  if (f && *f) {
    duckdb_destroy_scalar_function(&(*f)->signature);
    free(*f);
    *f = NULL;
  }
}

static inline void duckdb_aggregate_function_set_name(duckdb_aggregate_function f,
                                                      const char *name) {
  if (f) {
    duckdb_scalar_function_set_name(f->signature, name);
  }
}

static inline void duckdb_aggregate_function_add_parameter(duckdb_aggregate_function f,
                                                           duckdb_logical_type type) {
  if (f) {
    duckdb_scalar_function_add_parameter(f->signature, type);
  }
}

static inline void
duckdb_aggregate_function_set_return_type(duckdb_aggregate_function f,
                                          duckdb_logical_type type) {
  if (f) {
    duckdb_scalar_function_set_return_type(f->signature, type);
  }
}

static inline void
duckdb_aggregate_function_set_special_handling(duckdb_aggregate_function f) {
  if (f) {
    duckdb_scalar_function_set_special_handling(f->signature);
  }
}

static inline void duckdb_aggregate_function_set_functions(
    duckdb_aggregate_function f, duckdb_aggregate_state_size size,
    duckdb_aggregate_init_t init, duckdb_aggregate_update_t update,
    duckdb_aggregate_combine_t combine, duckdb_aggregate_finalize_t finalize) {
  if (!f || !size || !init || !update || !combine || !finalize) {
    return;
  }
  struct zd_aggregate_callbacks *ops = f->signature->body->aggregate;
  ops->size = size;
  ops->init = init;
  ops->update = update;
  ops->combine = combine;
  ops->finalize = finalize;
}

static inline void
duckdb_aggregate_function_set_destructor(duckdb_aggregate_function f,
                                         duckdb_aggregate_destroy_t destroy) {
  if (f && destroy) {
    f->signature->body->aggregate->destroy = destroy;
  }
}

static inline void
duckdb_aggregate_function_set_extra_info(duckdb_aggregate_function f, void *extra,
                                         duckdb_delete_callback_t destroy) {
  if (f) {
    duckdb_scalar_function_set_extra_info(f->signature, extra, destroy);
  }
}

static inline void *
duckdb_aggregate_function_get_extra_info(duckdb_function_info info) {
  return info ? info->extra : NULL;
}

static inline void duckdb_aggregate_function_set_error(duckdb_function_info info,
                                                       const char *error) {
  duckdb_scalar_function_set_error(info, error);
}

static inline duckdb_aggregate_function_set
duckdb_create_aggregate_function_set(const char *name) {
  duckdb_aggregate_function_set set =
      calloc(1, sizeof(struct _duckdb_aggregate_function_set));
  if (!set) {
    return NULL;
  }
  set->signatures = duckdb_create_scalar_function_set(name);
  if (!set->signatures) {
    free(set);
    return NULL;
  }
  return set;
}

static inline void
duckdb_destroy_aggregate_function_set(duckdb_aggregate_function_set *set) {
  if (set && *set) {
    duckdb_destroy_scalar_function_set(&(*set)->signatures);
    free(*set);
    *set = NULL;
  }
}

static inline duckdb_state
duckdb_add_aggregate_function_to_set(duckdb_aggregate_function_set set,
                                     duckdb_aggregate_function f) {
  if (!set || !f) {
    return DuckDBError;
  }
  return duckdb_add_scalar_function_to_set(set->signatures, f->signature);
}

/* Each bank owns the state buffers. The optional destroy callback releases
 * resources within initialized states, never the buffers themselves. */
static inline void zd_release_states(struct zd_aggregate_callbacks *ops,
                                     duckdb_aggregate_state *states, idx_t count) {
  if (!states) {
    return;
  }
  if (ops->destroy && count) {
    ops->destroy(states, count);
  }
  for (idx_t i = 0; i < count; i++) {
    free(states[i]);
  }
  free(states);
}

static inline duckdb_aggregate_state *zd_init_states(struct zd_aggregate_callbacks *ops,
                                                     duckdb_function_info info,
                                                     idx_t bytes, idx_t count) {
  duckdb_aggregate_state *states = calloc(count, sizeof(duckdb_aggregate_state));
  if (!states) {
    return NULL;
  }
  for (idx_t i = 0; i < count; i++) {
    states[i] = calloc(1, bytes);
    if (!states[i]) {
      zd_release_states(ops, states, i);
      return NULL;
    }
    ops->init(info, states[i]);
    if (info->failed) {
      zd_release_states(ops, states, i + 1);
      return NULL;
    }
  }
  return states;
}

/* Reduce flat chunks into one output row per dense group ID. NULL group IDs
 * select one global group. Each nonempty chunk produces partial states, which
 * are combined into the final states before the next chunk is processed. */
static inline duckdb_state
ziran_duckdb_execute_aggregate(duckdb_aggregate_function_set set,
                               duckdb_data_chunk *chunks, idx_t chunk_count,
                               const idx_t *const *group_ids, idx_t group_count,
                               duckdb_data_chunk *output, char **error) {
  if (error) {
    *error = NULL;
  }
  if (!output) {
    return DuckDBError;
  }
  *output = NULL;
  if (!set || !chunks || !chunk_count || !chunks[0] || !group_count ||
      group_count > duckdb_vector_size() || (!group_ids && group_count != 1)) {
    return DuckDBError;
  }
  duckdb_scalar_function f = zd_resolve_overload(set->signatures, chunks[0]);
  if (!f) {
    return DuckDBError;
  }
  struct zd_aggregate_callbacks *ops = f->body->aggregate;
  if (!ops || !ops->size || !ops->init || !ops->update || !ops->combine ||
      !ops->finalize) {
    return DuckDBError;
  }
  idx_t max_rows = 0;
  for (idx_t i = 0; i < chunk_count; i++) {
    duckdb_data_chunk c = chunks[i];
    if (!c || !zd_accepts_chunk(f, c)) {
      return DuckDBError;
    }
    if (c->size > max_rows) {
      max_rows = c->size;
    }
    if (group_ids && c->size) {
      if (!group_ids[i]) {
        return DuckDBError;
      }
      for (idx_t j = 0; j < c->size; j++) {
        if (group_ids[i][j] >= group_count) {
          return DuckDBError;
        }
      }
    }
  }
  struct _duckdb_function_info info = {0};
  info.extra = f->body->extra;
  duckdb_data_chunk result = NULL;
  duckdb_aggregate_state *totals = NULL, *rows = NULL;
  idx_t bytes = ops->size(&info);
  if (!bytes || bytes > SIZE_MAX || info.failed) {
    goto done;
  }
  totals = zd_init_states(ops, &info, bytes, group_count);
  if (!totals) {
    goto done;
  }
  if (max_rows) {
    rows = calloc(max_rows, sizeof(duckdb_aggregate_state));
    if (!rows) {
      goto done;
    }
  }
  for (idx_t i = 0; i < chunk_count; i++) {
    duckdb_data_chunk c = chunks[i];
    if (!c->size) {
      continue;
    }
    duckdb_aggregate_state *partial = zd_init_states(ops, &info, bytes, group_count);
    if (!partial) {
      goto done;
    }
    for (idx_t j = 0; j < c->size; j++) {
      rows[j] = partial[group_ids ? group_ids[i][j] : 0];
    }
    ops->update(&info, c, rows);
    if (!info.failed) {
      ops->combine(&info, partial, totals, group_count);
    }
    zd_release_states(ops, partial, group_count);
    if (info.failed) {
      goto done;
    }
  }
  result = duckdb_create_data_chunk(&f->result, 1);
  if (!result) {
    goto done;
  }
  result->size = group_count;
  ops->finalize(&info, totals, result->columns[0], group_count, 0);
  if (!info.failed) {
    *output = result;
    result = NULL;
  }
done:
  zd_release_states(ops, totals, group_count);
  free(rows);
  duckdb_destroy_data_chunk(&result);
  if (error) {
    *error = info.error;
  } else {
    free(info.error);
  }
  return *output ? DuckDBSuccess : DuckDBError;
}

/* DuckDB 1.2.2 cast_function-c.cpp keeps extra data on the registered cast,
 * never on the temporary descriptor. Local binding has the same lifetime. */
typedef bool (*duckdb_cast_function_t)(duckdb_function_info, idx_t, duckdb_vector,
                                       duckdb_vector);

typedef struct _duckdb_cast_function {
  duckdb_logical_type source, target;
  int64_t cost;
  duckdb_cast_function_t execute;
  void *extra;
  duckdb_delete_callback_t destroy;
} *duckdb_cast_function;

static inline duckdb_cast_function duckdb_create_cast_function(void) {
  duckdb_cast_function f = calloc(1, sizeof(struct _duckdb_cast_function));
  if (f) {
    f->cost = -1;
  }
  return f;
}

static inline void duckdb_destroy_cast_function(duckdb_cast_function *f) {
  if (f && *f) {
    duckdb_destroy_logical_type(&(*f)->source);
    duckdb_destroy_logical_type(&(*f)->target);
    free(*f);
    *f = NULL;
  }
}

static inline void zd_cast_type(duckdb_logical_type *slot, duckdb_logical_type type) {
  if (type) {
    duckdb_logical_type copy = zd_clone_type(type);
    duckdb_destroy_logical_type(slot);
    *slot = copy;
  }
}

static inline void duckdb_cast_function_set_source_type(duckdb_cast_function f,
                                                        duckdb_logical_type type) {
  if (f) {
    zd_cast_type(&f->source, type);
  }
}

static inline void duckdb_cast_function_set_target_type(duckdb_cast_function f,
                                                        duckdb_logical_type type) {
  if (f) {
    zd_cast_type(&f->target, type);
  }
}

static inline void duckdb_cast_function_set_implicit_cast_cost(duckdb_cast_function f,
                                                               int64_t cost) {
  if (f) {
    f->cost = cost;
  }
}

static inline void duckdb_cast_function_set_function(duckdb_cast_function f,
                                                     duckdb_cast_function_t execute) {
  if (f && execute) {
    f->execute = execute;
  }
}

static inline void
duckdb_cast_function_set_extra_info(duckdb_cast_function f, void *extra,
                                    duckdb_delete_callback_t destroy) {
  if (f && extra) {
    f->extra = extra;
    f->destroy = destroy;
  }
}

static inline void *duckdb_cast_function_get_extra_info(duckdb_function_info info) {
  return info ? info->extra : NULL;
}

static inline duckdb_cast_mode
duckdb_cast_function_get_cast_mode(duckdb_function_info info) {
  return info->mode;
}

static inline void duckdb_cast_function_set_error(duckdb_function_info info,
                                                  const char *error) {
  duckdb_scalar_function_set_error(info, error);
}

static inline void duckdb_cast_function_set_row_error(duckdb_function_info info,
                                                      const char *error, idx_t row,
                                                      duckdb_vector output) {
  duckdb_cast_function_set_error(info, error);
  if (output && row < output->capacity) {
    duckdb_vector_ensure_validity_writable(output);
    duckdb_validity_set_row_invalid(output->validity, row);
  }
}

typedef struct zd_bound_cast {
  struct _duckdb_cast_function function;
} *ziran_duckdb_bound_cast;

static inline ziran_duckdb_bound_cast ziran_duckdb_bind_cast(duckdb_cast_function f) {
  if (!f || !f->execute || !zd_concrete_type(f->source) ||
      !zd_concrete_type(f->target)) {
    return NULL;
  }
  ziran_duckdb_bound_cast bound = malloc(sizeof(struct zd_bound_cast));
  if (!bound) {
    return NULL;
  }
  duckdb_cast_function copy = &bound->function;
  *copy = *f;
  copy->source = zd_clone_type(f->source);
  copy->target = zd_clone_type(f->target);
  if (!copy->source || !copy->target) {
    duckdb_destroy_logical_type(&copy->source);
    duckdb_destroy_logical_type(&copy->target);
    free(bound);
    return NULL;
  }
  /* Transfer the cleanup obligation only after both schema copies succeed. */
  f->extra = NULL;
  f->destroy = NULL;
  return bound;
}

static inline void ziran_duckdb_destroy_bound_cast(ziran_duckdb_bound_cast *bound) {
  if (bound && *bound) {
    duckdb_cast_function f = &(*bound)->function;
    if (f->extra && f->destroy) {
      f->destroy(f->extra);
    }
    duckdb_destroy_logical_type(&f->source);
    duckdb_destroy_logical_type(&f->target);
    free(*bound);
    *bound = NULL;
  }
}

static inline duckdb_state ziran_duckdb_execute_cast(ziran_duckdb_bound_cast bound,
                                                     duckdb_cast_mode mode,
                                                     duckdb_data_chunk input,
                                                     duckdb_data_chunk *output,
                                                     char **error) {
  if (error) {
    *error = NULL;
  }
  if (!output) {
    return DuckDBError;
  }
  *output = NULL;
  if (!bound || !input || input->count != 1 ||
      (mode != DUCKDB_CAST_NORMAL && mode != DUCKDB_CAST_TRY)) {
    return DuckDBError;
  }
  duckdb_cast_function f = &bound->function;
  if (!zd_parameter_matches(f->source, input->columns[0]->type)) {
    return DuckDBError;
  }
  duckdb_data_chunk result = duckdb_create_data_chunk(&f->target, 1);
  if (!result) {
    return DuckDBError;
  }
  result->size = input->size;
  struct _duckdb_function_info info = {0};
  info.mode = mode;
  info.extra = f->extra;
  /* The return flag controls failure. TRY keeps the validity written by the callback.
   */
  if (input->size &&
      !f->execute(&info, input->size, input->columns[0], result->columns[0]) &&
      mode == DUCKDB_CAST_NORMAL) {
    duckdb_destroy_data_chunk(&result);
    if (error) {
      *error = info.error;
    } else {
      free(info.error);
    }
    return DuckDBError;
  }
  free(info.error);
  *output = result;
  return DuckDBSuccess;
}

#include "results.h"
/* A ZX image reaches the engine through its provider. */
#if !__STDC_HOSTED__ && !defined(__GNUC__) && !defined(__clang__) && !defined(_MSC_VER)
#include "engine.h"
#include "callbacks.h"
#include "arrow.h"
#endif
#endif
