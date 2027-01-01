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
#if defined(REFERENCE) || defined(ZIRAN_DUCKDB_PROVIDER)
#include "query_results.h"
#endif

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

/* The reference SQL binder and the local flat chunk executor run the same C
 * function, including its extra-data lifetime and explicit failure path. */
struct scalar_context {
  int32_t bias;
  int destroyed;
};

static void scalar_cleanup(void *data) {
  struct scalar_context *ctx = data;
  ctx->destroyed++;
}

static void add_columns(duckdb_function_info info, duckdb_data_chunk input,
                        duckdb_vector output) {
  struct scalar_context *ctx = duckdb_scalar_function_get_extra_info(info);
  assert(ctx);
  int32_t *out = duckdb_vector_get_data(output);
  for (idx_t row = 0; row < duckdb_data_chunk_get_size(input); row++) {
    int32_t total = ctx->bias;
    for (idx_t i = 0; i < duckdb_data_chunk_get_column_count(input); i++) {
      duckdb_vector column = duckdb_data_chunk_get_vector(input, i);
      if (!duckdb_validity_row_is_valid(duckdb_vector_get_validity(column), row)) {
        continue;
      }
      int32_t *values = duckdb_vector_get_data(column);
      if (values[row] < 0) {
        char message[] = "negative operand";
        duckdb_scalar_function_set_error(info, message);
        message[0] = 'X';
        return;
      }
      total += values[row];
    }
    out[row] = total;
  }
}

static void double_bigint(duckdb_function_info info, duckdb_data_chunk input,
                          duckdb_vector output) {
  assert(!duckdb_scalar_function_get_extra_info(info));
  duckdb_vector source = duckdb_data_chunk_get_vector(input, 0);
  int64_t *values = duckdb_vector_get_data(source),
          *dest = duckdb_vector_get_data(output);
  for (idx_t i = 0; i < duckdb_data_chunk_get_size(input); i++) {
    dest[i] = duckdb_validity_row_is_valid(duckdb_vector_get_validity(source), i)
                  ? values[i] * 2
                  : 0;
  }
}

static void row_numbers(duckdb_function_info info, duckdb_data_chunk input,
                        duckdb_vector output) {
  (void)info;
  int32_t *rows = duckdb_vector_get_data(output);
  for (idx_t i = 0; i < duckdb_data_chunk_get_size(input); i++) {
    rows[i] = (int32_t)i + 1;
  }
}

static void scalar_functions(void) {
  struct scalar_context ctx = {5, 0};
  duckdb_logical_type integer = duckdb_create_logical_type(DUCKDB_TYPE_INTEGER);
  duckdb_scalar_function f = duckdb_create_scalar_function();
  assert(f);
  duckdb_scalar_function_set_name(f, "client_total");
  duckdb_scalar_function_add_parameter(f, integer);
  duckdb_scalar_function_set_varargs(f, integer);
  duckdb_scalar_function_set_return_type(f, integer);
  duckdb_scalar_function_set_special_handling(f);
  duckdb_scalar_function_set_volatile(f);
  duckdb_scalar_function_set_extra_info(f, &ctx, scalar_cleanup);
  duckdb_scalar_function_set_function(f, add_columns);
  duckdb_destroy_logical_type(&integer);
  assert(!duckdb_create_scalar_function_set(""));
  duckdb_scalar_function_set set = duckdb_create_scalar_function_set("client_total");
  assert(set);
  assert(duckdb_add_scalar_function_to_set(NULL, f) == DuckDBError);
  assert(duckdb_add_scalar_function_to_set(set, f) == DuckDBSuccess);
  duckdb_destroy_scalar_function(&f);
  assert(!f && !ctx.destroyed);
  duckdb_logical_type bigint = duckdb_create_logical_type(DUCKDB_TYPE_BIGINT);
  f = duckdb_create_scalar_function();
  duckdb_scalar_function_set_name(f, "client_total");
  duckdb_scalar_function_add_parameter(f, bigint);
  duckdb_scalar_function_set_return_type(f, bigint);
  duckdb_scalar_function_set_function(f, double_bigint);
  assert(duckdb_add_scalar_function_to_set(set, f) == DuckDBSuccess);
  duckdb_destroy_scalar_function(&f);
  f = duckdb_create_scalar_function();
  duckdb_scalar_function_set_name(f, "client_total");
  integer = duckdb_create_logical_type(DUCKDB_TYPE_INTEGER);
  duckdb_scalar_function_set_return_type(f, integer);
  duckdb_scalar_function_set_function(f, row_numbers);
  duckdb_scalar_function_set_volatile(f);
  assert(duckdb_add_scalar_function_to_set(set, f) == DuckDBSuccess);
  duckdb_destroy_scalar_function(&f);
  duckdb_destroy_logical_type(&integer);
  duckdb_data_chunk result = NULL;
#ifdef REFERENCE
  duckdb_database db = NULL;
  duckdb_connection con = NULL;
  duckdb_result query;
  assert(duckdb_open(NULL, &db) == DuckDBSuccess);
  assert(duckdb_connect(db, &con) == DuckDBSuccess);
  assert(duckdb_register_scalar_function_set(con, set) == DuckDBSuccess);
  duckdb_destroy_scalar_function_set(&set);
  assert(!ctx.destroyed);
  assert(duckdb_query(con,
                      "SELECT client_total(a,b,c) FROM (VALUES "
                      "(1,2,3),(NULL,5,6),(7,8,NULL)) t(a,b,c)",
                      &query) == DuckDBSuccess);
  result = duckdb_result_get_chunk(query, 0);
#else
  integer = duckdb_create_logical_type(DUCKDB_TYPE_INTEGER);
  duckdb_logical_type types[] = {integer, integer, integer};
  duckdb_data_chunk input = duckdb_create_data_chunk(types, 3);
  duckdb_destroy_logical_type(&integer);
  duckdb_data_chunk_set_size(input, 3);
  for (idx_t col = 0; col < 3; col++) {
    duckdb_vector v = duckdb_data_chunk_get_vector(input, col);
    int32_t *p = duckdb_vector_get_data(v);
    for (idx_t row = 0; row < 3; row++) {
      p[row] = 3 * row + col + 1;
    }
    if (col != 1) {
      duckdb_vector_ensure_validity_writable(v);
      duckdb_validity_set_row_invalid(duckdb_vector_get_validity(v), col == 0 ? 1 : 2);
    }
  }
  char *error = NULL;
  assert(ziran_duckdb_execute_scalar(set, input, &result, &error) == DuckDBSuccess &&
         !error);
#endif
  assert(duckdb_data_chunk_get_size(result) == 3);
  int32_t *out = duckdb_vector_get_data(duckdb_data_chunk_get_vector(result, 0));
  printf("callback %d %d %d\n", out[0], out[1], out[2]);
  assert(out[0] == 11 && out[1] == 16 && out[2] == 20);
  duckdb_destroy_data_chunk(&result);
#ifdef REFERENCE
  duckdb_destroy_result(&query);
  assert(duckdb_query(con, "SELECT client_total(-1)", &query) == DuckDBError);
  assert(strstr(duckdb_result_error(&query), "negative operand"));
  duckdb_destroy_result(&query);
  assert(duckdb_query(
             con,
             "SELECT client_total(a) FROM (VALUES (21::BIGINT),(NULL::BIGINT)) t(a)",
             &query) == DuckDBSuccess);
  result = duckdb_result_get_chunk(query, 0);
#else
  int32_t *first = duckdb_vector_get_data(duckdb_data_chunk_get_vector(input, 0));
  first[0] = -1;
  assert(ziran_duckdb_execute_scalar(set, input, &result, &error) == DuckDBError);
  assert(!result && error && !strcmp(error, "negative operand"));
  duckdb_free(error);
  duckdb_destroy_data_chunk(&input);
  input = duckdb_create_data_chunk(&bigint, 1);
  duckdb_data_chunk_set_size(input, 2);
  duckdb_vector src = duckdb_data_chunk_get_vector(input, 0);
  int64_t *big = duckdb_vector_get_data(src);
  big[0] = 21;
  duckdb_vector_ensure_validity_writable(src);
  duckdb_validity_set_row_invalid(duckdb_vector_get_validity(src), 1);
  assert(ziran_duckdb_execute_scalar(set, input, &result, &error) == DuckDBSuccess &&
         !error);
  duckdb_destroy_data_chunk(&input);
#endif
  duckdb_destroy_logical_type(&bigint);
  duckdb_vector doubled = duckdb_data_chunk_get_vector(result, 0);
  int64_t *numbers = duckdb_vector_get_data(doubled);
  assert(numbers[0] == 42);
  printf("overload %lld %d\n", (long long)numbers[0],
         duckdb_validity_row_is_valid(duckdb_vector_get_validity(doubled), 1));
  duckdb_destroy_data_chunk(&result);
#ifdef REFERENCE
  duckdb_destroy_result(&query);
  assert(duckdb_query(con, "SELECT client_total() FROM range(3)", &query) ==
         DuckDBSuccess);
  result = duckdb_result_get_chunk(query, 0);
#else
  input = duckdb_create_data_chunk(types, 0);
  duckdb_data_chunk_set_size(input, 3);
  assert(ziran_duckdb_execute_scalar(set, input, &result, &error) == DuckDBSuccess);
  duckdb_destroy_data_chunk(&input);
  duckdb_destroy_scalar_function_set(&set);
#endif
  out = duckdb_vector_get_data(duckdb_data_chunk_get_vector(result, 0));
  assert(out[0] == 1 && out[1] == 2 && out[2] == 3);
  printf("volatile %d %d %d\n", out[0], out[1], out[2]);
  duckdb_destroy_data_chunk(&result);
#ifdef REFERENCE
  duckdb_destroy_result(&query);
  duckdb_disconnect(&con);
  duckdb_close(&db);
#endif
  assert(!set && ctx.destroyed == 1);
  printf("callback cleanup %d\n", ctx.destroyed);
}

static void scalar_nulls(void) {
  for (int special = 0; special <= 1; special++) {
    duckdb_scalar_function f = duckdb_create_scalar_function();
    duckdb_scalar_function_set set = duckdb_create_scalar_function_set("client_null");
    duckdb_logical_type any = duckdb_create_logical_type(DUCKDB_TYPE_ANY),
                        integer = duckdb_create_logical_type(DUCKDB_TYPE_INTEGER);
    duckdb_scalar_function_set_name(f, "client_null");
    duckdb_scalar_function_add_parameter(f, any);
    duckdb_scalar_function_set_return_type(f, integer);
    duckdb_scalar_function_set_function(f, row_numbers);
    if (special) {
      duckdb_scalar_function_set_special_handling(f);
    }
    assert(duckdb_add_scalar_function_to_set(set, f) == DuckDBSuccess);
    duckdb_destroy_scalar_function(&f);
    duckdb_destroy_logical_type(&integer);
    duckdb_destroy_logical_type(&any);
    duckdb_data_chunk result = NULL;
#ifdef REFERENCE
    duckdb_database db = NULL;
    duckdb_connection con = NULL;
    duckdb_result query;
    assert(duckdb_open(NULL, &db) == DuckDBSuccess);
    assert(duckdb_connect(db, &con) == DuckDBSuccess);
    assert(duckdb_register_scalar_function_set(con, set) == DuckDBSuccess);
    assert(duckdb_query(con, "SELECT client_null(NULL)", &query) == DuckDBSuccess);
    result = duckdb_result_get_chunk(query, 0);
#else
    duckdb_logical_type null_type = duckdb_create_logical_type(DUCKDB_TYPE_SQLNULL);
    duckdb_data_chunk input = duckdb_create_data_chunk(&null_type, 1);
    duckdb_destroy_logical_type(&null_type);
    duckdb_data_chunk_set_size(input, 1);
    duckdb_vector v = duckdb_data_chunk_get_vector(input, 0);
    duckdb_vector_ensure_validity_writable(v);
    duckdb_validity_set_row_invalid(duckdb_vector_get_validity(v), 0);
    assert(ziran_duckdb_execute_scalar(set, input, &result, NULL) == DuckDBSuccess);
    duckdb_destroy_data_chunk(&input);
#endif
    duckdb_vector out = duckdb_data_chunk_get_vector(result, 0);
    assert(out &&
           duckdb_validity_row_is_valid(duckdb_vector_get_validity(out), 0) == special);
    duckdb_destroy_data_chunk(&result);
    duckdb_destroy_scalar_function_set(&set);
#ifdef REFERENCE
    duckdb_destroy_result(&query);
    duckdb_disconnect(&con);
    duckdb_close(&db);
#endif
  }
}

/* Compare the same aggregate callbacks on DuckDB's grouped SQL execution and
 * on two independent batches of portable vectors. */
struct total_context {
  int initialized, destroyed, combined, released, fail_phase;
  bool wide;
};

struct total_state {
  struct total_context *context;
  int64_t *sum;
};

static idx_t total_size(duckdb_function_info info) {
  assert(duckdb_aggregate_function_get_extra_info(info));
  return sizeof(struct total_state);
}

static void total_init(duckdb_function_info info, duckdb_aggregate_state state) {
  struct total_state *s = (struct total_state *)state;
  s->context = duckdb_aggregate_function_get_extra_info(info);
  s->context->initialized++;
  s->sum = duckdb_malloc(sizeof(int64_t));
  assert(s->sum);
  *s->sum = 0;
  if (s->context->fail_phase == 1) {
    duckdb_aggregate_function_set_error(info, "init");
  }
}

static void total_update(duckdb_function_info info, duckdb_data_chunk input,
                         duckdb_aggregate_state *states) {
  struct total_context *ctx = duckdb_aggregate_function_get_extra_info(info);
  duckdb_vector v = duckdb_data_chunk_get_vector(input, 0);
  void *data = duckdb_vector_get_data(v);
  for (idx_t i = 0; i < duckdb_data_chunk_get_size(input); i++) {
    struct total_state *s = (struct total_state *)states[i];
    assert(s->context == ctx);
    if (!duckdb_validity_row_is_valid(duckdb_vector_get_validity(v), i)) {
      *s->sum += 10;
      continue;
    }
    int64_t n = ctx->wide ? ((int64_t *)data)[i] : ((int32_t *)data)[i];
    if (n < 0) {
      char msg[] = "negative aggregate input";
      duckdb_aggregate_function_set_error(info, msg);
      msg[0] = 'X';
      return;
    }
    *s->sum += n;
  }
}

static void total_combine(duckdb_function_info info, duckdb_aggregate_state *source,
                          duckdb_aggregate_state *target, idx_t count) {
  struct total_context *ctx = duckdb_aggregate_function_get_extra_info(info);
  ctx->combined++;
  if (ctx->fail_phase == 2) {
    duckdb_aggregate_function_set_error(info, "combine");
    return;
  }
  for (idx_t i = 0; i < count; i++) {
    struct total_state *src = (struct total_state *)source[i],
                       *dst = (struct total_state *)target[i];
    *dst->sum += *src->sum;
  }
}

static void total_finalize(duckdb_function_info info, duckdb_aggregate_state *states,
                           duckdb_vector result, idx_t count, idx_t offset) {
  struct total_context *ctx = duckdb_aggregate_function_get_extra_info(info);
  if (ctx->fail_phase == 3) {
    duckdb_aggregate_function_set_error(info, "finalize");
    return;
  }
  int64_t *data = duckdb_vector_get_data(result);
  for (idx_t i = 0; i < count; i++) {
    struct total_state *s = (struct total_state *)states[i];
    data[offset + i] = *s->sum * (ctx->wide ? 2 : 1);
  }
}

static void total_destroy(duckdb_aggregate_state *states, idx_t count) {
  for (idx_t i = 0; i < count; i++) {
    struct total_state *s = (struct total_state *)states[i];
    s->context->destroyed++;
    duckdb_free(s->sum);
  }
}

static void total_release(void *data) {
  struct total_context *ctx = data;
  ctx->released++;
}

static void aggregate_functions(void) {
  struct total_context contexts[2] = {{0}, {0}};
  assert(!duckdb_create_aggregate_function_set(""));
  duckdb_aggregate_function_set set =
      duckdb_create_aggregate_function_set("batch_total");
  assert(set);
  for (int i = 0; i < 2; i++) {
    contexts[i].wide = i != 0;
    duckdb_aggregate_function f = duckdb_create_aggregate_function();
    assert(f);
    duckdb_logical_type arg = duckdb_create_logical_type(i ? DUCKDB_TYPE_BIGINT
                                                           : DUCKDB_TYPE_INTEGER),
                        ret = duckdb_create_logical_type(DUCKDB_TYPE_BIGINT);
    duckdb_aggregate_function_set_name(f, "batch_total");
    duckdb_aggregate_function_add_parameter(f, arg);
    duckdb_aggregate_function_set_return_type(f, ret);
    duckdb_destroy_logical_type(&arg);
    duckdb_destroy_logical_type(&ret);
    duckdb_aggregate_function_set_functions(f, total_size, total_init, total_update,
                                            total_combine, total_finalize);
    duckdb_aggregate_function_set_destructor(f, total_destroy);
    duckdb_aggregate_function_set_extra_info(f, &contexts[i], total_release);
    if (!i) {
      duckdb_aggregate_function_set_special_handling(f);
    }
    assert(duckdb_add_aggregate_function_to_set(NULL, f) == DuckDBError);
    assert(duckdb_add_aggregate_function_to_set(set, f) == DuckDBSuccess);
    duckdb_destroy_aggregate_function(&f);
    assert(!f && !contexts[i].released);
  }
  duckdb_data_chunk result = NULL;
#ifdef REFERENCE
  duckdb_database db = NULL;
  duckdb_connection con = NULL;
  duckdb_result query;
  assert(duckdb_open(NULL, &db) == DuckDBSuccess);
  assert(duckdb_connect(db, &con) == DuckDBSuccess);
  assert(duckdb_query(con, "SET threads=1", NULL) == DuckDBSuccess);
  assert(duckdb_register_aggregate_function_set(con, set) == DuckDBSuccess);
  duckdb_destroy_aggregate_function_set(&set);
  assert(duckdb_query(con,
                      "SELECT batch_total(n) FROM (VALUES "
                      "(0,3),(1,NULL),(0,5),(1,7),(0,2)) t(g,n) GROUP BY g ORDER BY g",
                      &query) == DuckDBSuccess);
  result = duckdb_result_get_chunk(query, 0);
#else
  duckdb_logical_type type = duckdb_create_logical_type(DUCKDB_TYPE_INTEGER);
  duckdb_data_chunk chunks[] = {duckdb_create_data_chunk(&type, 1),
                                duckdb_create_data_chunk(&type, 1)};
  duckdb_destroy_logical_type(&type);
  duckdb_data_chunk_set_size(chunks[0], 3);
  duckdb_data_chunk_set_size(chunks[1], 2);
  duckdb_vector v = duckdb_data_chunk_get_vector(chunks[0], 0);
  int32_t *a = duckdb_vector_get_data(v);
  a[0] = 3;
  a[2] = 5;
  duckdb_vector_ensure_validity_writable(v);
  duckdb_validity_set_row_invalid(duckdb_vector_get_validity(v), 1);
  int32_t *b = duckdb_vector_get_data(duckdb_data_chunk_get_vector(chunks[1], 0));
  b[0] = 7;
  b[1] = 2;
  idx_t ids0[] = {0, 1, 0}, ids1[] = {1, 0};
  const idx_t *groups[] = {ids0, ids1};
  char *error = NULL;
  assert(ziran_duckdb_execute_aggregate(set, chunks, 2, groups, 2, &result, &error) ==
         DuckDBSuccess);
  assert(!error && contexts[0].combined == 2);
#endif
  assert(duckdb_data_chunk_get_size(result) == 2);
  int64_t *values = duckdb_vector_get_data(duckdb_data_chunk_get_vector(result, 0));
  printf("aggregate %lld %lld\n", (long long)values[0], (long long)values[1]);
  assert(values[0] == 10 && values[1] == 17);
  duckdb_destroy_data_chunk(&result);
#ifdef REFERENCE
  duckdb_destroy_result(&query);
  assert(duckdb_query(con, "SELECT batch_total(-1::INTEGER)", &query) == DuckDBError);
  assert(strstr(duckdb_result_error(&query), "negative aggregate input"));
  duckdb_destroy_result(&query);
  assert(duckdb_query(
             con, "SELECT batch_total(n) FROM (VALUES (5::BIGINT),(16::BIGINT)) t(n)",
             &query) == DuckDBSuccess);
  result = duckdb_result_get_chunk(query, 0);
#else
  const char *failures[] = {"init", "combine", "finalize"};
  for (int phase = 1; phase <= 3; phase++) {
    contexts[0].fail_phase = phase;
    assert(ziran_duckdb_execute_aggregate(set, chunks, 2, groups, 2, &result, &error) ==
           DuckDBError);
    assert(!result && error && !strcmp(error, failures[phase - 1]));
    assert(contexts[0].initialized == contexts[0].destroyed);
    duckdb_free(error);
  }
  contexts[0].fail_phase = 0;
  ids1[0] = 2;
  assert(ziran_duckdb_execute_aggregate(set, chunks, 2, groups, 2, &result, &error) ==
             DuckDBError &&
         !result);
  ids1[0] = 1;
  b[0] = -1;
  assert(ziran_duckdb_execute_aggregate(set, chunks, 2, groups, 2, &result, &error) ==
         DuckDBError);
  assert(!result && error && !strcmp(error, "negative aggregate input"));
  duckdb_free(error);
  duckdb_destroy_data_chunk(&chunks[0]);
  duckdb_destroy_data_chunk(&chunks[1]);
  type = duckdb_create_logical_type(DUCKDB_TYPE_BIGINT);
  chunks[0] = duckdb_create_data_chunk(&type, 1);
  duckdb_destroy_logical_type(&type);
  duckdb_data_chunk_set_size(chunks[0], 2);
  int64_t *wide = duckdb_vector_get_data(duckdb_data_chunk_get_vector(chunks[0], 0));
  wide[0] = 5;
  wide[1] = 16;
  assert(ziran_duckdb_execute_aggregate(set, chunks, 1, NULL, 1, &result, &error) ==
             DuckDBSuccess &&
         !error);
#endif
  values = duckdb_vector_get_data(duckdb_data_chunk_get_vector(result, 0));
  assert(values[0] == 42);
  printf("aggregate overload %lld\n", (long long)values[0]);
  duckdb_destroy_data_chunk(&result);
#ifdef REFERENCE
  duckdb_destroy_result(&query);
  assert(duckdb_query(
             con, "SELECT batch_total(n) FROM (SELECT 1::BIGINT AS n WHERE FALSE) t",
             &query) == DuckDBSuccess);
  result = duckdb_result_get_chunk(query, 0);
#else
  duckdb_data_chunk_reset(chunks[0]);
  assert(ziran_duckdb_execute_aggregate(set, chunks, 1, NULL, 1, &result, &error) ==
         DuckDBSuccess);
#endif
  duckdb_vector empty = duckdb_data_chunk_get_vector(result, 0);
  printf("aggregate empty %d\n",
         duckdb_validity_row_is_valid(duckdb_vector_get_validity(empty), 0));
  duckdb_destroy_data_chunk(&result);
#ifdef REFERENCE
  duckdb_destroy_result(&query);
  assert(duckdb_query(
             con, "SELECT batch_total(n) FROM (VALUES (NULL::BIGINT),(2::BIGINT)) t(n)",
             &query) == DuckDBSuccess);
  result = duckdb_result_get_chunk(query, 0);
#else
  duckdb_data_chunk_set_size(chunks[0], 2);
  duckdb_vector nullable = duckdb_data_chunk_get_vector(chunks[0], 0);
  duckdb_vector_ensure_validity_writable(nullable);
  duckdb_validity_set_row_invalid(duckdb_vector_get_validity(nullable), 0);
  wide = duckdb_vector_get_data(nullable);
  wide[1] = 2;
  assert(ziran_duckdb_execute_aggregate(set, chunks, 1, NULL, 1, &result, &error) ==
         DuckDBSuccess);
  duckdb_destroy_data_chunk(&chunks[0]);
  duckdb_destroy_aggregate_function_set(&set);
#endif
  values = duckdb_vector_get_data(duckdb_data_chunk_get_vector(result, 0));
  printf("aggregate nullable %lld\n", (long long)values[0]);
  duckdb_destroy_data_chunk(&result);
#ifdef REFERENCE
  duckdb_destroy_result(&query);
  duckdb_disconnect(&con);
  duckdb_close(&db);
#endif
  assert(!set);
  for (int i = 0; i < 2; i++) {
    assert(contexts[i].released == 1 && contexts[i].initialized > 0 &&
           contexts[i].initialized == contexts[i].destroyed);
  }
}

/* Real numbers with the fewest digits. Some have two shorter texts that are equally
 * close, or one halfway to the next number, and then have all digits. */
static void real_texts(void) {
  const float floats[] = {
      0.1f,      3.14f,     1e10f,         16777216,    1e-45f,       0x1p-96f,
      0x1p+87f,  0x1p-12f,  1870182.2f,    4169223.25f, 175653808,    157559648,
      203690928, 108036256, 6749024256.0f, 34288001024, 3.4028235e38f};
  const double doubles[] = {0.1,     1.0 / 3, 1e15, 1e16,      123456789012345678.0,
                            0.0001,  0.00001, -0.0, 0x1p-1017, 0x1p-921,
                            5e-324,  1e100,   -2.5, 1e22,      1.7976931348623157e308,
                            2.5e-300};
  for (int i = 0; i < 33; i++) {
    duckdb_value value =
        i < 17 ? duckdb_create_float(floats[i]) : duckdb_create_double(doubles[i - 17]);
    char *text = duckdb_get_varchar(value);
    printf("%s\n", text);
    duckdb_free(text);
    duckdb_destroy_value(&value);
  }
}

int main(void) {
  real_texts();
#ifdef REFERENCE
  assert(strcmp(duckdb_library_version(), "v1.2.2") == 0);
#endif
#if defined(REFERENCE) || defined(ZIRAN_DUCKDB_PROVIDER)
  materialized_results();
#endif
#ifndef REFERENCE
  /* Reject incomplete provider input before any access or ownership transfer. */
  zd_query_source incomplete = {0};
  duckdb_result rejected;
  assert(ziran_duckdb_adopt_result(&incomplete, &rejected) == DuckDBError);
  assert(!rejected.internal_data);
  duckdb_destroy_result(&rejected);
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
  cast_pairs();
  maps_and_unions();
  scalar_functions();
  scalar_nulls();
  aggregate_functions();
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
