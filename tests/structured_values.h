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
