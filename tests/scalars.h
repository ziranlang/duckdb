#include <math.h>
#define BOX(name, tag, x)                                                              \
  do {                                                                                 \
    duckdb_value value = duckdb_create_##name(x);                                      \
    assert(duckdb_get_type_id(duckdb_get_value_type(value)) == DUCKDB_TYPE_##tag);     \
    assert(duckdb_get_##name(value) == (x));                                           \
    duckdb_destroy_value(&value);                                                      \
    assert(!value);                                                                    \
  } while (0)

static void scalars(void) {
  BOX(bool, BOOLEAN, true);
  BOX(int8, TINYINT, -127);
  BOX(int16, SMALLINT, -30000);
  BOX(int32, INTEGER, -100000);
  BOX(int64, BIGINT, INT64_MIN);
  BOX(uint8, UTINYINT, 255);
  BOX(uint16, USMALLINT, 65535);
  BOX(uint32, UINTEGER, UINT32_MAX);
  BOX(uint64, UBIGINT, UINT64_MAX);
  BOX(float, FLOAT, 1.25f);
  BOX(double, DOUBLE, -2.5);
  duckdb_value v = duckdb_create_null_value();
  assert(duckdb_get_type_id(duckdb_get_value_type(v)) == DUCKDB_TYPE_SQLNULL);
  duckdb_destroy_value(&v);
  v = duckdb_create_varchar(" -42.5 ");
  duckdb_logical_type t = duckdb_get_value_type(v);
  assert(duckdb_get_int16(v) == -43);
  assert(duckdb_get_type_id(t) == DUCKDB_TYPE_SMALLINT);
  assert(duckdb_get_uint8(v) == 0);
  assert(duckdb_get_type_id(t) == DUCKDB_TYPE_SMALLINT);
  assert(duckdb_get_double(v) == -43);
  assert(duckdb_get_bool(v));
  duckdb_destroy_value(&v);
  v = duckdb_create_double(2.5);
  assert(duckdb_get_int8(v) == 2);
  duckdb_destroy_value(&v);
  v = duckdb_create_varchar("bad");
  assert(duckdb_get_int32(v) == INT32_MIN);
  assert(isnan(duckdb_get_float(v)));
  duckdb_destroy_value(&v);
  v = duckdb_create_varchar("TRUE");
  assert(duckdb_get_bool(v));
  assert(duckdb_get_uint64(v) == 1);
  duckdb_destroy_value(&v);
  v = duckdb_create_varchar("18446744073709551615");
  assert(duckdb_get_uint64(v) == UINT64_MAX);
  assert(duckdb_get_int64(v) == INT64_MIN);
  duckdb_hugeint h = duckdb_get_hugeint(v);
  assert(!h.upper && h.lower == UINT64_MAX);
  duckdb_destroy_value(&v);
  const char *big = "340282366920938463463374607431768211455";
  v = duckdb_create_varchar(big);
  duckdb_uhugeint u = duckdb_get_uhugeint(v);
  assert(u.upper == UINT64_MAX && u.lower == UINT64_MAX);
  char *s = duckdb_get_varchar(v);
  duckdb_destroy_value(&v);
  assert(!strcmp(s, big));
  duckdb_free(s);
  duckdb_decimal d = duckdb_double_to_decimal(-123.75, 8, 2);
  assert(d.width == 8 && d.scale == 2 && duckdb_decimal_to_double(d) == -123.75);
  v = duckdb_create_decimal(d);
  t = duckdb_get_value_type(v);
  assert(duckdb_decimal_width(t) == 8 && duckdb_decimal_scale(t) == 2 &&
         duckdb_decimal_internal_type(t) == DUCKDB_TYPE_INTEGER);
  d = duckdb_get_decimal(v);
  assert(d.value.upper == -1 && d.value.lower == (uint64_t)-12375);
  s = duckdb_get_varchar(v);
  assert(!strcmp(s, "-123.75"));
  duckdb_free(s);
  assert(duckdb_get_int32(v) == -124);
  duckdb_destroy_value(&v);
  t = duckdb_create_decimal_type(38, 9);
  assert(duckdb_decimal_internal_type(t) == DUCKDB_TYPE_HUGEINT);
  duckdb_destroy_logical_type(&t);
  assert(!t);
  t = duckdb_create_logical_type(DUCKDB_TYPE_DOUBLE);
  assert(duckdb_get_type_id(t) == DUCKDB_TYPE_DOUBLE);
  duckdb_destroy_logical_type(&t);
  duckdb_interval it = {-3, 5, -123};
  v = duckdb_create_interval(it);
  it = duckdb_get_interval(v);
  assert(it.months == -3 && it.days == 5 && it.micros == -123);
  duckdb_destroy_value(&v);
  const char *uuid = "ff001122-3344-5566-7788-99aabbccddee";
  v = duckdb_create_varchar(uuid);
  u = duckdb_get_uuid(v);
  assert(u.lower == 0x778899aabbccddeeULL && u.upper == 0xff00112233445566ULL);
  duckdb_destroy_value(&v);
  v = duckdb_create_uuid(u);
  s = duckdb_get_varchar(v);
  assert(!strcmp(s, uuid));
  duckdb_free(s);
  duckdb_destroy_value(&v);
}

static void buffers(void) {
  char text[] = "a\0bc";
  duckdb_value v = duckdb_create_varchar_length(text, 3);
  text[0] = 'x';
  char *s = duckdb_get_varchar(v);
  duckdb_destroy_value(&v);
  assert(!memcmp(s, "a\0b\0", 4));
  duckdb_free(s);
  uint8_t bytes[] = {65, 0, 255};
  v = duckdb_create_blob(bytes, 3);
  bytes[0] = 0;
  duckdb_blob b = duckdb_get_blob(v);
  s = duckdb_get_varchar(v);
  duckdb_destroy_value(&v);
  assert(!strcmp(s, "A\\x00\\xFF"));
  assert(b.size == 3 && !memcmp(b.data, "A\0\xff", 3));
  duckdb_free(b.data);
  v = duckdb_create_varchar(s);
  duckdb_free(s);
  b = duckdb_get_blob(v);
  assert(b.size == 3 && !memcmp(b.data, "A\0\xff", 3));
  duckdb_free(b.data);
  duckdb_destroy_value(&v);
  uint8_t bits[] = {3, 0xed};
  duckdb_bit bit = {bits, 2};
  v = duckdb_create_bit(bit);
  bits[1] = 0;
  bit = duckdb_get_bit(v);
  s = duckdb_get_varchar(v);
  assert(!strcmp(s, "01101"));
  duckdb_free(s);
  duckdb_destroy_value(&v);
  assert(bit.size == 2 && bit.data[0] == 3 && bit.data[1] == 237);
  duckdb_free(bit.data);
  uint8_t digits[] = {1, 2, 3};
  duckdb_varint var = {digits, 3, true};
  v = duckdb_create_varint(var);
  digits[0] = 0;
  s = duckdb_get_varchar(v);
  assert(s && !strcmp(s, "-66051"));
  duckdb_free(s);
  var = duckdb_get_varint(v);
  duckdb_destroy_value(&v);
  assert(var.is_negative && var.size == 3 && var.data[0] == 1 && var.data[2] == 3);
  duckdb_free(var.data);
  v = duckdb_create_int32(-66051);
  var = duckdb_get_varint(v);
  assert(var.size == 3 && var.data[0] == 1 && var.data[2] == 3 && var.is_negative);
  duckdb_free(var.data);
  duckdb_destroy_value(&v);
  void *p = duckdb_malloc(32);
  assert(p);
  duckdb_free(p);
}

static void conversions(void) {
  duckdb_timestamp ts = {-1234567};
  duckdb_value v = duckdb_create_timestamp(ts);
  assert(duckdb_get_timestamp_ms(v).millis == -1235);
  assert(duckdb_get_timestamp_ns(v).nanos == -1235000000);
  duckdb_destroy_value(&v);
  v = duckdb_create_timestamp(ts);
  assert(duckdb_get_time(v).micros == 86398765433LL);
  duckdb_destroy_value(&v);
  v = duckdb_create_timestamp(ts);
  assert(duckdb_get_date(v).days == -1);
  assert(duckdb_get_timestamp_s(v).seconds == -86400);
  duckdb_destroy_value(&v);
  double inputs[] = {1.25, -42.0, 1e6, 0.0001, 1e-5};
  for (int i = 0; i < 5; i++) {
    v = duckdb_create_double(inputs[i]);
    char *s = duckdb_get_varchar(v);
    printf("number %s\n", s);
    duckdb_free(s);
    duckdb_destroy_value(&v);
  }
  v = duckdb_create_varchar("-170141183460469231731687303715884105728");
  duckdb_hugeint h = duckdb_get_hugeint(v);
  assert(h.upper == INT64_MIN && !h.lower);
  char *s = duckdb_get_varchar(v);
  printf("minimum %s %d\n", s, duckdb_get_type_id(duckdb_get_value_type(v)));
  duckdb_free(s);
  duckdb_destroy_value(&v);
}

static void dictionaries(void) {
  char green[] = "green";
  const char *names[] = {"red", green, "blue"};
  duckdb_logical_type t = duckdb_create_enum_type(names, 3);
  green[0] = 'x';
  assert(duckdb_enum_internal_type(t) == DUCKDB_TYPE_UTINYINT);
  assert(duckdb_enum_dictionary_size(t) == 3);
  duckdb_logical_type_set_alias(t, "color");
  char *alias = duckdb_logical_type_get_alias(t);
  assert(!duckdb_create_enum_value(t, 3));
  duckdb_value v = duckdb_create_enum_value(t, 1);
  duckdb_destroy_logical_type(&t);
  assert(!strcmp(alias, "color"));
  duckdb_free(alias);
  assert(duckdb_get_enum_value(v) == 1);
  char *s = duckdb_get_varchar(v);
  char *label = duckdb_enum_dictionary_value(duckdb_get_value_type(v), 1);
  duckdb_destroy_value(&v);
  assert(!strcmp(label, "green") && !strcmp(s, "green"));
  duckdb_free(s);
  duckdb_free(label);
  v = duckdb_create_varchar("01101");
  duckdb_bit b = duckdb_get_bit(v);
  duckdb_destroy_value(&v);
  assert(b.size == 2 && b.data[0] == 3 && b.data[1] == 237);
  duckdb_free(b.data);
}
