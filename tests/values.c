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

/* 1.2.2 exposes MAP and UNION casts through typed collections. */
static void maps_and_unions(void) {
  duckdb_logical_type text = duckdb_create_logical_type(DUCKDB_TYPE_VARCHAR);
  duckdb_logical_type number = duckdb_create_logical_type(DUCKDB_TYPE_INTEGER);
  duckdb_logical_type map_type = duckdb_create_map_type(text, number);
  duckdb_value inputs[] = {duckdb_create_varchar("{ 'a,b'=42, missing=NULL, last=-3 }"),
                           duckdb_create_varchar("{}"), duckdb_create_null_value()};
  duckdb_value list = duckdb_create_list_value(map_type, inputs, 3);
  assert(list);
  for (int i = 0; i < 3; i++) {
    duckdb_destroy_value(&inputs[i]);
  }
  duckdb_value map = duckdb_get_list_child(list, 0),
               empty = duckdb_get_list_child(list, 1),
               null = duckdb_get_list_child(list, 2);
  assert(!duckdb_get_map_size(list) && !duckdb_get_map_key(list, 0));
  duckdb_destroy_value(&list);
  assert(duckdb_get_map_size(map) == 3 && !duckdb_get_map_size(empty) &&
         !duckdb_get_map_size(null));
  assert(!duckdb_is_null_value(empty) && duckdb_is_null_value(null));
  assert(!duckdb_get_map_value(null, 0) && !duckdb_get_map_key(map, 3) &&
         !duckdb_get_map_value(map, UINT64_MAX));
  duckdb_destroy_value(&empty);
  duckdb_destroy_value(&null);
  duckdb_value key = duckdb_get_map_key(map, 0), value = duckdb_get_map_value(map, 0),
               missing = duckdb_get_map_value(map, 1);
  assert(duckdb_get_bool(value));
  duckdb_destroy_value(&value);
  value = duckdb_get_map_value(map, 0);
  char *formatted = duckdb_get_varchar(map);
  assert(formatted);
  printf("map %s\n", formatted);
  duckdb_free(formatted);
  duckdb_destroy_value(&map);
  char *name = duckdb_get_varchar(key);
  assert(!strcmp(name, "a,b") && duckdb_get_int32(value) == 42);
  duckdb_free(name);
  assert(duckdb_is_null_value(missing) &&
         duckdb_get_type_id(duckdb_get_value_type(missing)) == DUCKDB_TYPE_INTEGER);
  duckdb_destroy_value(&key);
  duckdb_destroy_value(&value);
  duckdb_destroy_value(&missing);
  const char *bad[] = {"{a=1,a=2}", "{NULL=3}", "{a:2}", "{a=bad}", "{a=1,}"};
  for (int i = 0; i < 5; i++) {
    duckdb_value input = duckdb_create_varchar(bad[i]);
    assert(!duckdb_create_list_value(map_type, &input, 1));
    duckdb_destroy_value(&input);
  }
  duckdb_destroy_logical_type(&map_type);
  duckdb_logical_type numbers = duckdb_create_list_type(number);
  map_type = duckdb_create_map_type(number, numbers);
  duckdb_value literal = duckdb_create_varchar("{1=[3, NULL, 5], 2=[]}");
  list = duckdb_create_list_value(map_type, &literal, 1);
  assert(list);
  duckdb_destroy_value(&literal);
  map = duckdb_get_list_child(list, 0);
  duckdb_destroy_value(&list);
  value = duckdb_get_map_value(map, 0);
  duckdb_destroy_value(&map);
  assert(duckdb_get_list_size(value) == 3);
  duckdb_value last = duckdb_get_list_child(value, 2);
  assert(duckdb_get_int32(last) == 5);
  duckdb_destroy_value(&last);
  duckdb_destroy_value(&value);
  literal = duckdb_create_varchar("{1=[1], 01=[2]}");
  assert(!duckdb_create_list_value(map_type, &literal, 1));
  duckdb_destroy_value(&literal);
  duckdb_logical_type pair = duckdb_create_array_type(number, 2);
  duckdb_logical_type coords = duckdb_create_map_type(text, pair);
  literal = duckdb_create_varchar("{origin=[0, 0], end=[8, 9]}");
  list = duckdb_create_list_value(coords, &literal, 1);
  assert(list);
  duckdb_destroy_value(&literal);
  duckdb_destroy_logical_type(&coords);
  duckdb_destroy_logical_type(&pair);
  map = duckdb_get_list_child(list, 0);
  duckdb_destroy_value(&list);
  value = duckdb_get_map_value(map, 1);
  duckdb_destroy_value(&map);
  assert(duckdb_array_type_array_size(duckdb_get_value_type(value)) == 2);
  formatted = duckdb_get_varchar(value);
  assert(!strcmp(formatted, "[8, 9]"));
  duckdb_free(formatted);
  duckdb_destroy_value(&value);
  duckdb_destroy_logical_type(&numbers);
  duckdb_destroy_logical_type(&map_type);
  duckdb_logical_type fields[] = {text, number};
  const char *names[] = {"label", "amount"};
  duckdb_logical_type choice = duckdb_create_union_type(fields, names, 2);
  duckdb_value members[] = {duckdb_create_varchar("blue"), duckdb_create_int16(-7),
                            duckdb_create_null_value()};
  list = duckdb_create_list_value(choice, members, 3);
  assert(list);
  for (int i = 0; i < 3; i++) {
    duckdb_destroy_value(&members[i]);
  }
  duckdb_value strings = duckdb_create_list_value(text, &list, 1);
  assert(strings);
  duckdb_value rendered = duckdb_get_list_child(strings, 0);
  duckdb_destroy_value(&strings);
  formatted = duckdb_get_varchar(rendered);
  assert(!strcmp(formatted, "[blue, -7, NULL]"));
  duckdb_free(formatted);
  duckdb_destroy_value(&rendered);
  duckdb_destroy_logical_type(&choice);
  duckdb_destroy_logical_type(&number);
  duckdb_destroy_logical_type(&text);
  value = duckdb_get_list_child(list, 1);
  formatted = duckdb_get_varchar(list);
  assert(formatted);
  printf("union values %s\n", formatted);
  duckdb_free(formatted);
  duckdb_destroy_value(&list);
  assert(duckdb_get_type_id(duckdb_get_value_type(value)) == DUCKDB_TYPE_UNION);
  formatted = duckdb_get_varchar(value);
  assert(!strcmp(formatted, "-7"));
  duckdb_free(formatted);
  duckdb_destroy_value(&value);
}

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
  maps_and_unions();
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
