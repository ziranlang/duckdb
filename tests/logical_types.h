static void nested_types(void) {
  duckdb_value number = duckdb_create_decimal(duckdb_double_to_decimal(1.25, 8, 2));
  duckdb_logical_type array =
      duckdb_create_array_type(duckdb_get_value_type(number), 7);
  duckdb_destroy_value(&number);
  duckdb_logical_type list = duckdb_create_list_type(array);
  duckdb_destroy_logical_type(&array);
  const char *labels[] = {"low", "high"};
  duckdb_logical_type key = duckdb_create_enum_type(labels, 2);
  duckdb_logical_type_set_alias(key, "rank");
  duckdb_logical_type map = duckdb_create_map_type(key, list);
  duckdb_logical_type fields[] = {map, key};
  char field[] = "ranks";
  const char *names[] = {field, "default"};
  duckdb_logical_type record = duckdb_create_struct_type(fields, names, 2);
  duckdb_logical_type choice = duckdb_create_union_type(fields, names, 2);
  field[0] = 'X';
  duckdb_destroy_logical_type(&key);
  duckdb_destroy_logical_type(&list);
  duckdb_destroy_logical_type(&map);
  assert(duckdb_get_type_id(record) == DUCKDB_TYPE_STRUCT &&
         duckdb_struct_type_child_count(record) == 2);
  assert(!duckdb_enum_dictionary_size(record) && !duckdb_create_enum_value(record, 0));
  char *name = duckdb_struct_type_child_name(record, 0);
  map = duckdb_struct_type_child_type(record, 0);
  duckdb_destroy_logical_type(&record);
  assert(!strcmp(name, "ranks"));
  duckdb_free(name);
  assert(duckdb_get_type_id(map) == DUCKDB_TYPE_MAP);
  key = duckdb_map_type_key_type(map);
  list = duckdb_map_type_value_type(map);
  duckdb_logical_type pair = duckdb_list_type_child_type(map);
  duckdb_destroy_logical_type(&map);
  assert(duckdb_struct_type_child_count(pair) == 2);
  char *k = duckdb_struct_type_child_name(pair, 0),
       *v = duckdb_struct_type_child_name(pair, 1);
  duckdb_destroy_logical_type(&pair);
  assert(!strcmp(k, "key") && !strcmp(v, "value"));
  duckdb_free(k);
  duckdb_free(v);
  char *alias = duckdb_logical_type_get_alias(key);
  char *label = duckdb_enum_dictionary_value(key, 1);
  duckdb_destroy_logical_type(&key);
  assert(!strcmp(alias, "rank") && !strcmp(label, "high"));
  duckdb_free(alias);
  duckdb_free(label);
  assert(duckdb_get_type_id(list) == DUCKDB_TYPE_LIST);
  array = duckdb_list_type_child_type(list);
  duckdb_destroy_logical_type(&list);
  assert(duckdb_get_type_id(array) == DUCKDB_TYPE_ARRAY &&
         duckdb_array_type_array_size(array) == 7);
  duckdb_logical_type decimal = duckdb_array_type_child_type(array);
  duckdb_destroy_logical_type(&array);
  assert(duckdb_decimal_width(decimal) == 8 && duckdb_decimal_scale(decimal) == 2);
  assert(!duckdb_create_array_type(decimal, 100000));
  array = duckdb_create_array_type(decimal, 99999);
  assert(duckdb_array_type_array_size(array) == 99999);
  duckdb_destroy_logical_type(&array);
  assert(!duckdb_create_map_type(decimal, NULL) && !duckdb_create_list_type(NULL));
  assert(!duckdb_list_type_child_type(decimal) &&
         !duckdb_struct_type_child_count(decimal));
  duckdb_logical_type invalid[] = {decimal, NULL};
  assert(!duckdb_create_struct_type(invalid, names, 2));
  duckdb_destroy_logical_type(&decimal);
  assert(duckdb_get_type_id(choice) == DUCKDB_TYPE_UNION);
  assert(duckdb_union_type_member_count(choice) == 2 &&
         duckdb_struct_type_child_count(choice) == 3);
  duckdb_logical_type tag = duckdb_struct_type_child_type(choice, 0);
  char *tag_name = duckdb_struct_type_child_name(choice, 0);
  name = duckdb_union_type_member_name(choice, 0);
  map = duckdb_union_type_member_type(choice, 0);
  key = duckdb_struct_type_child_type(choice, 2);
  duckdb_destroy_logical_type(&choice);
  assert(!*tag_name && duckdb_get_type_id(tag) == DUCKDB_TYPE_UTINYINT);
  assert(!strcmp(name, "ranks"));
  printf("union %s %d %d %d\n", name, duckdb_get_type_id(tag), duckdb_get_type_id(map),
         duckdb_get_type_id(key));
  duckdb_free(tag_name);
  duckdb_free(name);
  duckdb_destroy_logical_type(&tag);
  duckdb_destroy_logical_type(&map);
  duckdb_destroy_logical_type(&key);
}
