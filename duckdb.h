/* DuckDB 1.2.2 client value interface. See LICENSE.duckdb. */
#ifndef ZIRAN_DUCKDB_H
#define ZIRAN_DUCKDB_H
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

/* Client-owned handles. Keep a type discriminator so a mismatched read cannot
 * reinterpret a small allocation as a larger value. */
typedef struct _duckdb_value {
  int kind;

  union {
    duckdb_date date;
    duckdb_time time;
    duckdb_time_tz time_tz;
    duckdb_timestamp timestamp;
    duckdb_timestamp timestamp_tz;
    duckdb_timestamp_s timestamp_s;
    duckdb_timestamp_ms timestamp_ms;
    duckdb_timestamp_ns timestamp_ns;
    duckdb_hugeint hugeint;
    duckdb_uhugeint uhugeint;
  } data;
} *duckdb_value;

static inline duckdb_value duckdb_create_null_value(void) {
  return (duckdb_value)calloc(1, sizeof(struct _duckdb_value));
}

static inline bool duckdb_is_null_value(duckdb_value v) {
  return !v || !v->kind;
}

static inline void duckdb_destroy_value(duckdb_value *v) {
  if (v && *v) {
    free(*v);
    *v = NULL;
  }
}

#define ZD_VALUE(create, name, type, tag)                                              \
  static inline duckdb_value duckdb_create_##create(type input) {                      \
    duckdb_value v = duckdb_create_null_value();                                       \
    if (v) {                                                                           \
      v->kind = tag;                                                                   \
      v->data.name = input;                                                            \
    }                                                                                  \
    return v;                                                                          \
  }                                                                                    \
  static inline type duckdb_get_##name(duckdb_value v) {                               \
    type empty = {0};                                                                  \
    if (!v || v->kind != tag) {                                                        \
      return empty;                                                                    \
    }                                                                                  \
    return v->data.name;                                                               \
  }
ZD_VALUE(date, date, duckdb_date, 1)
ZD_VALUE(time, time, duckdb_time, 2)
ZD_VALUE(time_tz_value, time_tz, duckdb_time_tz, 3)
ZD_VALUE(timestamp, timestamp, duckdb_timestamp, 4)
ZD_VALUE(timestamp_s, timestamp_s, duckdb_timestamp_s, 5)
ZD_VALUE(timestamp_ms, timestamp_ms, duckdb_timestamp_ms, 6)
ZD_VALUE(timestamp_ns, timestamp_ns, duckdb_timestamp_ns, 7)
ZD_VALUE(timestamp_tz, timestamp_tz, duckdb_timestamp, 8)
ZD_VALUE(hugeint, hugeint, duckdb_hugeint, 9)
ZD_VALUE(uhugeint, uhugeint, duckdb_uhugeint, 10)
#undef ZD_VALUE
#endif
