static void structured_values(void) {
  duckdb_logical_type integer = duckdb_create_logical_type(DUCKDB_TYPE_INTEGER);
  duckdb_value inputs[] = {duckdb_create_varchar("42"), duckdb_create_double(-2.5),
                           duckdb_create_null_value()};
  duckdb_value list = duckdb_create_list_value(integer, inputs, 3);
  duckdb_value array = duckdb_create_array_value(integer, inputs, 3);
  assert(list && array && duckdb_get_list_size(list) == 3 &&
         !duckdb_get_list_size(array));
  assert(duckdb_get_type_id(duckdb_get_value_type(inputs[0])) == DUCKDB_TYPE_VARCHAR);
  assert(duckdb_get_double(inputs[1]) == -2.5);
  assert(!duckdb_get_list_child(array, 0) && !duckdb_get_list_child(list, 3));
  assert(!duckdb_create_array_value(integer, inputs, 100000));
  assert(!duckdb_create_struct_value(integer, inputs));
  duckdb_value empty = duckdb_create_list_value(integer, inputs, 0);
  assert(empty && !duckdb_get_list_size(empty));
  duckdb_value nested_inputs[] = {list, empty};
  duckdb_value nested =
      duckdb_create_list_value(duckdb_get_value_type(list), nested_inputs, 2);
  assert(nested);
  duckdb_destroy_value(&empty);
  duckdb_destroy_value(&list);
  duckdb_logical_type fields[] = {duckdb_get_value_type(nested),
                                  duckdb_get_value_type(array),
                                  duckdb_get_value_type(inputs[0])};
  const char *names[] = {"rows", "fixed", "label"};
  duckdb_logical_type schema = duckdb_create_struct_type(fields, names, 3);
  duckdb_value parts[] = {nested, array, inputs[0]};
  duckdb_value record = duckdb_create_struct_value(schema, parts);
  assert(record);
  duckdb_destroy_logical_type(&schema);
  duckdb_destroy_value(&nested);
  duckdb_destroy_value(&array);
  for (int i = 0; i < 3; i++) {
    duckdb_destroy_value(&inputs[i]);
  }
  assert(!duckdb_get_struct_child(record, 3) && !duckdb_get_list_child(record, 0));
  char *text = duckdb_get_varchar(record);
  assert(text);
  printf("record %s\n", text);
  duckdb_free(text);
  nested = duckdb_get_struct_child(record, 0);
  array = duckdb_get_struct_child(record, 1);
  duckdb_value label = duckdb_get_struct_child(record, 2);
  duckdb_destroy_value(&record);
  assert(duckdb_array_type_array_size(duckdb_get_value_type(array)) == 3);
  text = duckdb_get_varchar(array);
  assert(!strcmp(text, "[42, -2, NULL]"));
  duckdb_free(text);
  duckdb_destroy_value(&array);
  text = duckdb_get_varchar(label);
  assert(!strcmp(text, "42"));
  duckdb_free(text);
  duckdb_destroy_value(&label);
  list = duckdb_get_list_child(nested, 0);
  empty = duckdb_get_list_child(nested, 1);
  duckdb_destroy_value(&nested);
  assert(empty && !duckdb_get_list_size(empty));
  duckdb_destroy_value(&empty);
  duckdb_value a = duckdb_get_list_child(list, 0);
  assert(duckdb_get_bool(a));
  duckdb_destroy_value(&a);
  a = duckdb_get_list_child(list, 0);
  duckdb_value b = duckdb_get_list_child(list, 1),
               null = duckdb_get_list_child(list, 2);
  duckdb_destroy_value(&list);
  assert(duckdb_get_int32(a) == 42 && duckdb_get_int32(b) == -2);
  assert(duckdb_is_null_value(null) &&
         duckdb_get_type_id(duckdb_get_value_type(null)) == DUCKDB_TYPE_INTEGER);
  assert(!duckdb_is_null_value(NULL));
  duckdb_destroy_value(&a);
  duckdb_destroy_value(&b);
  duckdb_destroy_value(&null);
  duckdb_value bad[] = {duckdb_create_int32(7), duckdb_create_varchar("invalid")};
  assert(!duckdb_create_list_value(integer, bad, 2) &&
         !duckdb_create_array_value(integer, bad, 2));
  assert(duckdb_get_type_id(duckdb_get_value_type(bad[1])) == DUCKDB_TYPE_VARCHAR);
  duckdb_destroy_value(&bad[1]);
  assert(!duckdb_create_list_value(integer, bad, 2));
  duckdb_destroy_value(&bad[0]);
  duckdb_logical_type any = duckdb_create_logical_type(DUCKDB_TYPE_ANY);
  duckdb_logical_type invalid = duckdb_create_list_type(any);
  assert(!duckdb_create_list_value(invalid, bad, 0) &&
         !duckdb_create_list_value(integer, NULL, 0));
  duckdb_destroy_logical_type(&any);
  duckdb_destroy_logical_type(&invalid);
  duckdb_destroy_logical_type(&integer);
}

static void structured_casts(void) {
  duckdb_logical_type tiny = duckdb_create_logical_type(DUCKDB_TYPE_TINYINT);
  duckdb_value x = duckdb_create_int64(-128);
  duckdb_value l = duckdb_create_list_value(tiny, &x, 1);
  assert(l);
  duckdb_value n = duckdb_get_list_child(l, 0);
  assert(duckdb_get_int64(n) == -128);
  duckdb_destroy_value(&n);
  duckdb_destroy_value(&l);
  duckdb_destroy_value(&x);
  x = duckdb_create_int64(128);
  assert(!duckdb_create_list_value(tiny, &x, 1));
  duckdb_destroy_value(&x);
  duckdb_destroy_logical_type(&tiny);
  duckdb_logical_type varchar = duckdb_create_logical_type(DUCKDB_TYPE_VARCHAR);
  duckdb_value cells[] = {duckdb_create_varchar_length("a\0b", 3),
                          duckdb_create_int32(65)};
  l = duckdb_create_list_value(varchar, cells, 2);
  duckdb_destroy_logical_type(&varchar);
  duckdb_destroy_value(&cells[0]);
  duckdb_destroy_value(&cells[1]);
  x = duckdb_get_list_child(l, 0);
  n = duckdb_get_list_child(l, 1);
  duckdb_destroy_value(&l);
  char *bytes = duckdb_get_varchar(x), *text = duckdb_get_varchar(n);
  assert(!memcmp(bytes, "a\0b", 3) && !strcmp(text, "65"));
  duckdb_free(bytes);
  duckdb_free(text);
  duckdb_destroy_value(&x);
  duckdb_destroy_value(&n);
}

struct cast_context {
  int released, normal, tried;
};

static void release_cast_context(void *data) {
  struct cast_context *ctx = data;
  ctx->released++;
}

static bool integer_pairs(duckdb_function_info info, idx_t count, duckdb_vector input,
                          duckdb_vector output) {
  struct cast_context *ctx = duckdb_cast_function_get_extra_info(info);
  assert(ctx && !ctx->released);
  bool trying = duckdb_cast_function_get_cast_mode(info) == DUCKDB_CAST_TRY;
  if (trying) {
    ctx->tried++;
  } else {
    ctx->normal++;
  }
  int32_t *values = duckdb_vector_get_data(input);
  duckdb_list_entry *entries = duckdb_vector_get_data(output);
  assert(duckdb_list_vector_reserve(output, count * 2) == DuckDBSuccess);
  int32_t *items = duckdb_vector_get_data(duckdb_list_vector_get_child(output));
  idx_t used = 0;
  bool success = true;
  for (idx_t i = 0; i < count; i++) {
    entries[i].offset = used;
    entries[i].length = 0;
    if (!duckdb_validity_row_is_valid(duckdb_vector_get_validity(input), i)) {
      duckdb_vector_ensure_validity_writable(output);
      duckdb_validity_set_row_invalid(duckdb_vector_get_validity(output), i);
    } else if (values[i] < 0) {
      if (!trying) {
        duckdb_cast_function_set_error(info, "negative pair");
        return false;
      }
      duckdb_cast_function_set_row_error(info, "negative pair", i, output);
      success = false;
    } else {
      entries[i].length = 2;
      items[used++] = values[i];
      items[used++] = -values[i];
    }
  }
  assert(duckdb_list_vector_set_size(output, used) == DuckDBSuccess);
  return success;
}

static void cast_pairs(void) {
  struct cast_context ctx = {0};
  duckdb_logical_type integer = duckdb_create_logical_type(DUCKDB_TYPE_INTEGER);
  duckdb_logical_type list = duckdb_create_list_type(integer);
  duckdb_cast_function f = duckdb_create_cast_function();
  duckdb_cast_function_set_extra_info(f, &ctx, release_cast_context);
  duckdb_destroy_cast_function(&f);
  assert(!f && !ctx.released);
  f = duckdb_create_cast_function();
  duckdb_cast_function_set_source_type(f, integer);
  duckdb_cast_function_set_target_type(f, list);
  duckdb_cast_function_set_implicit_cast_cost(f, 42);
  duckdb_cast_function_set_function(f, integer_pairs);
  duckdb_cast_function_set_extra_info(f, &ctx, release_cast_context);
#ifndef REFERENCE
  duckdb_data_chunk input = duckdb_create_data_chunk(&integer, 1);
#endif
  duckdb_destroy_logical_type(&integer);
  duckdb_destroy_logical_type(&list);
#ifdef REFERENCE
  duckdb_database db;
  duckdb_connection con;
  duckdb_result query;
  assert(duckdb_open(NULL, &db) == DuckDBSuccess);
  assert(duckdb_connect(db, &con) == DuckDBSuccess);
  assert(duckdb_register_cast_function(con, f) == DuckDBSuccess);
#else
  ziran_duckdb_bound_cast bound = ziran_duckdb_bind_cast(f);
  assert(bound && bound->function.cost == 42);
#endif
  duckdb_destroy_cast_function(&f);
  assert(!f && !ctx.released);
  duckdb_data_chunk result = NULL;
#ifdef REFERENCE
  assert(duckdb_query(con, "SELECT x::INTEGER[] FROM (VALUES (3),(-1)) t(x)", &query) ==
         DuckDBError);
  assert(strstr(duckdb_result_error(&query), "negative pair"));
  duckdb_destroy_result(&query);
  assert(duckdb_query(
             con,
             "SELECT TRY_CAST(x AS INTEGER[]) FROM (VALUES (3),(-1),(NULL),(8)) t(x)",
             &query) == DuckDBSuccess);
  result = duckdb_result_get_chunk(query, 0);
  duckdb_destroy_result(&query);
  duckdb_disconnect(&con);
  duckdb_close(&db);
#else
  duckdb_vector column = duckdb_data_chunk_get_vector(input, 0);
  int32_t *values = duckdb_vector_get_data(column);
  values[0] = 3;
  values[1] = -1;
  values[3] = 8;
  duckdb_vector_ensure_validity_writable(column);
  duckdb_validity_set_row_invalid(duckdb_vector_get_validity(column), 2);
  duckdb_data_chunk_set_size(input, 2);
  char *error = NULL;
  assert(ziran_duckdb_execute_cast(bound, DUCKDB_CAST_NORMAL, input, &result, &error) ==
         DuckDBError);
  assert(!result && error && !strcmp(error, "negative pair"));
  duckdb_free(error);
  duckdb_data_chunk_set_size(input, 4);
  assert(ziran_duckdb_execute_cast(bound, DUCKDB_CAST_TRY, input, &result, &error) ==
         DuckDBSuccess);
  assert(!error);
  duckdb_destroy_data_chunk(&input);
  ziran_duckdb_destroy_bound_cast(&bound);
#endif
  assert(ctx.normal && ctx.tried && ctx.released == 1);
  assert(duckdb_data_chunk_get_size(result) == 4);
  duckdb_vector out = duckdb_data_chunk_get_vector(result, 0);
  duckdb_list_entry *entries = duckdb_vector_get_data(out);
  int32_t *items = duckdb_vector_get_data(duckdb_list_vector_get_child(out));
  for (idx_t i = 0; i < 4; i++) {
    bool valid = duckdb_validity_row_is_valid(duckdb_vector_get_validity(out), i);
    assert(valid == (i == 0 || i == 3));
    if (valid) {
      idx_t start = entries[i].offset;
      assert(entries[i].length == 2 && start + 2 <= duckdb_list_vector_get_size(out));
      assert(items[start] == (i ? 8 : 3) && items[start + 1] == -items[start]);
      printf("cast pair %d %d\n", items[start], items[start + 1]);
    }
  }
  duckdb_destroy_data_chunk(&result);
}
