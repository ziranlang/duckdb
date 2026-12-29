static void chunk_rows(void) {
  duckdb_logical_type types[] = {duckdb_create_logical_type(DUCKDB_TYPE_INTEGER),
                                 duckdb_create_logical_type(DUCKDB_TYPE_VARCHAR),
                                 duckdb_create_logical_type(DUCKDB_TYPE_BLOB),
                                 duckdb_create_decimal_type(8, 2)};
  duckdb_data_chunk c = duckdb_create_data_chunk(types, 4);
  assert(c);
  for (int i = 0; i < 4; i++) {
    duckdb_destroy_logical_type(&types[i]);
  }
  assert(duckdb_vector_size() == 2048 && duckdb_data_chunk_get_column_count(c) == 4);
  assert(!duckdb_data_chunk_get_size(c) && !duckdb_data_chunk_get_vector(c, 4));
  duckdb_vector nums = duckdb_data_chunk_get_vector(c, 0),
                text = duckdb_data_chunk_get_vector(c, 1),
                blob = duckdb_data_chunk_get_vector(c, 2),
                price = duckdb_data_chunk_get_vector(c, 3);
  duckdb_logical_type owned = duckdb_vector_get_column_type(price);
  int32_t *data = duckdb_vector_get_data(nums), *amount = duckdb_vector_get_data(price);
  assert(!duckdb_vector_get_validity(nums));
  duckdb_vector_ensure_validity_writable(nums);
  uint64_t *mask = duckdb_vector_get_validity(nums);
  assert(mask);
  for (idx_t i = 0; i < duckdb_vector_size(); i++) {
    data[i] = i * 3;
    amount[i] = i * 125;
  }
  duckdb_validity_set_row_invalid(mask, 63);
  duckdb_validity_set_row_validity(mask, 64, false);
  duckdb_vector_ensure_validity_writable(nums);
  mask = duckdb_vector_get_validity(nums);
  assert(!duckdb_validity_row_is_valid(mask, 63) &&
         !duckdb_validity_row_is_valid(mask, 64));
  duckdb_validity_set_row_valid(mask, 63);
  duckdb_data_chunk_set_size(c, duckdb_vector_size());
  idx_t last = duckdb_data_chunk_get_size(c) - 1;
  printf("chunk %llu %d %d %d %d\n", (unsigned long long)last, data[last], amount[last],
         duckdb_validity_row_is_valid(mask, 63),
         duckdb_validity_row_is_valid(mask, 64));
  char long_text[] = "abcdefghijklmnop";
  duckdb_vector_assign_string_element(text, 0, "abcdefghijkl");
  duckdb_vector_assign_string_element(text, 1, long_text);
  long_text[0] = 'X';
  duckdb_string_t *s = duckdb_vector_get_data(text);
  assert(duckdb_string_is_inlined(s[0]) && !duckdb_string_is_inlined(s[1]));
  assert(duckdb_string_t_length(s[0]) == 12 &&
         !memcmp(duckdb_string_t_data(&s[0]), "abcdefghijkl", 12));
  assert(duckdb_string_t_length(s[1]) == 16 &&
         !memcmp(duckdb_string_t_data(&s[1]), "abcdefghijklmnop", 16) &&
         !memcmp(s[1].value.pointer.prefix, "abcd", 4));
  duckdb_vector_assign_string_element_len(blob, 0, "a\0bcdefghijkl", 13);
  duckdb_string_t *b = duckdb_vector_get_data(blob);
  assert(duckdb_string_t_length(b[0]) == 13 &&
         !memcmp(duckdb_string_t_data(b), "a\0bcdefghijkl", 13));
  duckdb_data_chunk_reset(c);
  assert(!duckdb_data_chunk_get_size(c));
  nums = duckdb_data_chunk_get_vector(c, 0);
  assert(duckdb_validity_row_is_valid(duckdb_vector_get_validity(nums), 64));
  duckdb_vector_assign_string_element(duckdb_data_chunk_get_vector(c, 1), 0,
                                      "after reset and reuse");
  duckdb_data_chunk_set_size(c, 1);
  assert(duckdb_data_chunk_get_size(c) == 1);
  duckdb_destroy_data_chunk(&c);
  assert(!c && duckdb_decimal_width(owned) == 8 && duckdb_decimal_scale(owned) == 2);
  duckdb_destroy_logical_type(&owned);
}

static void nested_chunks(void) {
  duckdb_logical_type i = duckdb_create_logical_type(DUCKDB_TYPE_INTEGER),
                      s = duckdb_create_logical_type(DUCKDB_TYPE_VARCHAR);
  duckdb_logical_type array = duckdb_create_array_type(i, 3);
  duckdb_logical_type fields[] = {array, s};
  const char *names[] = {"point", "name"};
  duckdb_logical_type rec = duckdb_create_struct_type(fields, names, 2);
  duckdb_logical_type cols[] = {duckdb_create_list_type(rec),
                                duckdb_create_map_type(s, i),
                                duckdb_create_union_type(fields, names, 2)};
  duckdb_data_chunk c = duckdb_create_data_chunk(cols, 3);
  assert(c);
  for (int j = 0; j < 3; j++) {
    duckdb_destroy_logical_type(&cols[j]);
  }
  duckdb_destroy_logical_type(&rec);
  duckdb_destroy_logical_type(&array);
  duckdb_destroy_logical_type(&i);
  duckdb_destroy_logical_type(&s);
  duckdb_vector list = duckdb_data_chunk_get_vector(c, 0),
                rows = duckdb_list_vector_get_child(list);
  duckdb_vector points =
      duckdb_array_vector_get_child(duckdb_struct_vector_get_child(rows, 0));
  int32_t *p = duckdb_vector_get_data(points);
  p[2] = -17;
  duckdb_vector_ensure_validity_writable(rows);
  duckdb_validity_set_row_invalid(duckdb_vector_get_validity(rows), 1);
  duckdb_vector_assign_string_element(duckdb_struct_vector_get_child(rows, 1), 0,
                                      "first point label");
  assert(duckdb_list_vector_set_size(list, 2) == DuckDBSuccess);
  idx_t n = duckdb_vector_size() + 33;
  assert(duckdb_list_vector_reserve(list, n) == DuckDBSuccess);
  assert(duckdb_list_vector_set_size(list, n) == DuckDBSuccess);
  rows = duckdb_list_vector_get_child(list);
  points = duckdb_array_vector_get_child(duckdb_struct_vector_get_child(rows, 0));
  p = duckdb_vector_get_data(points);
  p[n * 3 - 1] = 99;
  assert(p[2] == -17 &&
         !duckdb_validity_row_is_valid(duckdb_vector_get_validity(rows), 1) &&
         duckdb_validity_row_is_valid(duckdb_vector_get_validity(rows), n - 1));
  duckdb_string_t *labels =
      duckdb_vector_get_data(duckdb_struct_vector_get_child(rows, 1));
  assert(!memcmp(duckdb_string_t_data(labels), "first point label", 17));
  duckdb_list_entry *entries = duckdb_vector_get_data(list);
  entries[0].offset = 0;
  entries[0].length = n;
  duckdb_vector map = duckdb_data_chunk_get_vector(c, 1);
  duckdb_vector pairs = duckdb_list_vector_get_child(map);
  duckdb_vector_assign_string_element(duckdb_struct_vector_get_child(pairs, 0), 0,
                                      "answer");
  int32_t *values = duckdb_vector_get_data(duckdb_struct_vector_get_child(pairs, 1));
  values[0] = 42;
  assert(duckdb_list_vector_set_size(map, 1) == DuckDBSuccess);
  duckdb_list_entry *m = duckdb_vector_get_data(map);
  m[0].offset = 0;
  m[0].length = 1;
  duckdb_vector choice = duckdb_data_chunk_get_vector(c, 2);
  uint8_t *tags = duckdb_vector_get_data(duckdb_struct_vector_get_child(choice, 0));
  tags[0] = 1;
  duckdb_vector_assign_string_element(duckdb_struct_vector_get_child(choice, 2), 0,
                                      "named");
  duckdb_data_chunk_set_size(c, 1);
  printf("nested %llu %d %d %d %d\n",
         (unsigned long long)duckdb_list_vector_get_size(list), p[2],
         p[entries[0].length * 3 - 1], values[m[0].offset], tags[0]);
  duckdb_data_chunk_reset(c);
  assert(!duckdb_list_vector_get_size(duckdb_data_chunk_get_vector(c, 0)));
  duckdb_destroy_data_chunk(&c);
  duckdb_logical_type any = duckdb_create_logical_type(DUCKDB_TYPE_ANY);
  duckdb_logical_type bad = duckdb_create_list_type(any);
  assert(!duckdb_create_data_chunk(&bad, 1));
  duckdb_destroy_logical_type(&bad);
  duckdb_destroy_logical_type(&any);
  assert(duckdb_list_vector_reserve(NULL, 1) == DuckDBError &&
         duckdb_list_vector_set_size(NULL, 1) == DuckDBError);
  duckdb_validity_set_row_invalid(NULL, 0);
}
