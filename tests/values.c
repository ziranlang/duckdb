#include <duckdb.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "scalars.h"
#include "logical_types.h"
#include "chunks.h"
#include "structured_values.h"

static void dates(void) {
  int days[] = {-2000000000, -719529, -719528, -1, 0, 11016, 2000000000};
  for (int i = 0; i < 7; i++) {
    duckdb_date d = {days[i]};
    duckdb_date_struct c = duckdb_from_date(d);
    assert(duckdb_to_date(c).days == d.days);
    printf("%d %d %d\n", c.year, c.month, c.day);
  }
  duckdb_date infinity = {INT32_MAX};
  assert(!duckdb_is_finite_date(infinity));
  int64_t times[] = {-86400000001LL,    -86400000000LL, -1, 0, 1,
                     951868799999999LL, INT64_MAX - 1};
  for (int i = 0; i < 7; i++) {
    duckdb_timestamp t = {times[i]};
    duckdb_timestamp_struct c = duckdb_from_timestamp(t);
    assert(duckdb_to_timestamp(c).micros == times[i]);
    printf("%d %d %d %d %d %d %d\n", c.date.year, c.date.month, c.date.day, c.time.hour,
           c.time.min, c.time.sec, c.time.micros);
    duckdb_time time = duckdb_to_time(c.time);
    assert(duckdb_from_time(time).micros == c.time.micros);
    duckdb_time_tz z = duckdb_create_time_tz(time.micros, -12600);
    duckdb_value boxed = duckdb_create_time_tz_value(z);
    assert(duckdb_get_time_tz(boxed).bits == z.bits);
    duckdb_destroy_value(&boxed);
    duckdb_time_tz_struct tz = duckdb_from_time_tz(z);
    assert(tz.offset == -12600 && duckdb_to_time(tz.time).micros == time.micros);
    printf("%llu\n", (unsigned long long)z.bits);
  }
  duckdb_timestamp t = {-INT64_MAX};
  duckdb_timestamp_s s = {INT64_MAX};
  duckdb_timestamp_ms ms = {-INT64_MAX};
  duckdb_timestamp_ns ns = {INT64_MAX};
  assert(!duckdb_is_finite_timestamp(t) && !duckdb_is_finite_timestamp_s(s) &&
         !duckdb_is_finite_timestamp_ms(ms) && !duckdb_is_finite_timestamp_ns(ns));
}

static void numbers(void) {
  double values[] = {-1e39, -1e30, -18446744073709551616.0, -42.75, 0, 42.75, 1e30,
                     2e38,  1e39};
  for (int i = 0; i < 9; i++) {
    duckdb_hugeint h = duckdb_double_to_hugeint(values[i]);
    duckdb_uhugeint u = duckdb_double_to_uhugeint(values[i]);
    printf("%lld %llu %llu %llu\n", (long long)h.upper, (unsigned long long)h.lower,
           (unsigned long long)u.upper, (unsigned long long)u.lower);
    double signed_result[] = {0, -1e30, -18446744073709551616.0, -42, 0, 42, 1e30,
                              0, 0};
    double unsigned_result[] = {0, 0, 0, 0, 0, 42, 1e30, 2e38, 0};
    assert(duckdb_hugeint_to_double(h) == signed_result[i]);
    assert(duckdb_uhugeint_to_double(u) == unsigned_result[i]);
  }
}

static void masks(void) {
  uint64_t bits[] = {UINT64_MAX, UINT64_MAX};
  assert(duckdb_validity_row_is_valid(NULL, 94));
  duckdb_validity_set_row_invalid(bits, 63);
  duckdb_validity_set_row_validity(bits, 64, false);
  duckdb_validity_set_row_valid(bits, 63);
  assert(duckdb_validity_row_is_valid(bits, 63) &&
         !duckdb_validity_row_is_valid(bits, 64) &&
         duckdb_validity_row_is_valid(bits, 65));
  duckdb_value v = duckdb_create_null_value();
  assert(v && duckdb_is_null_value(v));
  duckdb_destroy_value(&v);
  assert(!v);
}

#define CHECK_VALUE(name, type, field)                                                 \
  do {                                                                                 \
    type input = {42};                                                                 \
    duckdb_value v = duckdb_create_##name(input);                                      \
    assert(v && !duckdb_is_null_value(v));                                             \
    assert(duckdb_get_##name(v).field == 42);                                          \
    duckdb_destroy_value(&v);                                                          \
    assert(!v);                                                                        \
  } while (0)

int main(void) {
#ifdef REFERENCE
  assert(strcmp(duckdb_library_version(), "v1.2.2") == 0);
#endif
  dates();
  numbers();
  masks();
  scalars();
  buffers();
  conversions();
  dictionaries();
  nested_types();
  chunk_rows();
  nested_chunks();
  structured_values();
  structured_casts();
  CHECK_VALUE(date, duckdb_date, days);
  CHECK_VALUE(time, duckdb_time, micros);
  CHECK_VALUE(timestamp, duckdb_timestamp, micros);
  CHECK_VALUE(timestamp_tz, duckdb_timestamp, micros);
  CHECK_VALUE(timestamp_s, duckdb_timestamp_s, seconds);
  CHECK_VALUE(timestamp_ms, duckdb_timestamp_ms, millis);
  CHECK_VALUE(timestamp_ns, duckdb_timestamp_ns, nanos);
  CHECK_VALUE(hugeint, duckdb_hugeint, lower);
  CHECK_VALUE(uhugeint, duckdb_uhugeint, lower);
  return 0;
}
