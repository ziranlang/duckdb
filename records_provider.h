/* Types, values and vectors between DuckDB and duckdb.h records in an image. Only
 * operations use these functions, so a bad record ends the operation. */
enum { RECORD_DEPTH = 64 };

static uint32_t record_alloc(uint64_t size) {
  uint32_t address = engine_alloc(size ? (size_t)size : 1);
  if (!address) {
    engine_throw("The ZX program is out of memory");
  }
  return address;
}

static uint32_t record_new(const void *data, size_t size) {
  uint32_t address = record_alloc(size);
  engine_store(address, data, size);
  return address;
}

/* Copy text that DuckDB allocated, and free it. */
static uint32_t record_text(char *text) {
  uint32_t address = engine_copy_text(text);
  duckdb_free(text);
  return address;
}

static void record_read(int64_t address, void *out, size_t size) {
  const void *from = engine_bytes(address, size);
  if (!from) {
    engine_throw("A DuckDB record is a null pointer");
  }
  memcpy(out, from, size);
}

/* Room for COUNT pointers in the image, without its contents. */
static uint32_t record_pointers(uint64_t count) {
  uint32_t address = record_alloc(count * ENGINE_POINTER);
  memset(engine_bytes(address, count * ENGINE_POINTER), 0,
         (size_t)count * ENGINE_POINTER);
  return address;
}

static void record_depth(int depth) {
  if (depth > RECORD_DEPTH) {
    engine_throw("A DuckDB type is nested too deeply");
  }
}

/* ---- types ---- */

static bool type_is_text(duckdb_type id) {
  return id == DUCKDB_TYPE_VARCHAR || id == DUCKDB_TYPE_BLOB || id == DUCKDB_TYPE_BIT ||
         id == DUCKDB_TYPE_VARINT;
}

static bool type_is_list(duckdb_type id) {
  return id == DUCKDB_TYPE_LIST || id == DUCKDB_TYPE_MAP;
}

static size_t type_width(duckdb_logical_type t) {
  duckdb_type id = duckdb_get_type_id(t);
  if (id == DUCKDB_TYPE_ENUM) {
    id = duckdb_enum_internal_type(t);
  } else if (id == DUCKDB_TYPE_DECIMAL) {
    id = duckdb_decimal_internal_type(t);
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
  case DUCKDB_TYPE_INTERVAL:
  case DUCKDB_TYPE_LIST:
  case DUCKDB_TYPE_MAP:
    return 16;
  default:
    return type_is_text(id) ? 16 : 0;
  }
}

static uint32_t type_in(duckdb_logical_type t);

/* The record of a type, which the caller stores and DuckDB's T ends with. */
static ZdType type_record(duckdb_logical_type t) {
  ZdType g = {.id = duckdb_get_type_id(t)};
  char *alias = duckdb_logical_type_get_alias(t);
  g.alias = record_text(alias);
  duckdb_logical_type (*child)(duckdb_logical_type, idx_t) = NULL;
  char *(*name)(duckdb_logical_type, idx_t) = NULL;
  switch (g.id) {
  case DUCKDB_TYPE_DECIMAL:
    g.width = duckdb_decimal_width(t);
    g.scale = duckdb_decimal_scale(t);
    break;
  case DUCKDB_TYPE_ENUM:
    g.count = duckdb_enum_dictionary_size(t);
    name = duckdb_enum_dictionary_value;
    break;
  case DUCKDB_TYPE_STRUCT:
    g.child_count = g.count = (uint32_t)duckdb_struct_type_child_count(t);
    child = duckdb_struct_type_child_type;
    name = duckdb_struct_type_child_name;
    break;
  case DUCKDB_TYPE_UNION:
    g.child_count = g.count = (uint32_t)duckdb_union_type_member_count(t);
    child = duckdb_union_type_member_type;
    name = duckdb_union_type_member_name;
    break;
  case DUCKDB_TYPE_ARRAY:
    g.array_size = duckdb_array_type_array_size(t);
    g.child_count = 1;
    break;
  case DUCKDB_TYPE_LIST:
    g.child_count = 1;
    break;
  case DUCKDB_TYPE_MAP:
    g.child_count = 2;
    break;
  }
  if (g.child_count) {
    g.children = record_pointers(g.child_count);
    for (idx_t i = 0; i < g.child_count; ++i) {
      duckdb_logical_type c =
          child                       ? child(t, i)
          : g.id == DUCKDB_TYPE_LIST  ? duckdb_list_type_child_type(t)
          : g.id == DUCKDB_TYPE_ARRAY ? duckdb_array_type_child_type(t)
          : i                         ? duckdb_map_type_value_type(t)
                                      : duckdb_map_type_key_type(t);
      engine_store_pointer((int64_t)(g.children + i * ENGINE_POINTER), type_in(c));
    }
  }
  if (g.count) {
    g.names = record_pointers(g.count);
    for (idx_t i = 0; i < g.count; ++i) {
      engine_store_pointer((int64_t)(g.names + i * ENGINE_POINTER),
                           record_text(name(t, i)));
    }
  }
  duckdb_destroy_logical_type(&t);
  return g;
}

/* A new record for T, which ends here. */
static uint32_t type_in(duckdb_logical_type t) {
  if (!t) {
    return 0;
  }
  ZdType g = type_record(t);
  return record_new(&g, sizeof g);
}

static duckdb_logical_type type_out_at(int64_t address, int depth) {
  if (!address) {
    return NULL;
  }
  record_depth(depth);
  ZdType g;
  record_read(address, &g, sizeof g);
  if (g.child_count > UINT16_MAX ||
      !engine_inside((int64_t)g.children + !g.child_count, g.child_count * 8) ||
      !engine_inside((int64_t)g.names + !g.count, (uint64_t)g.count * 8)) {
    engine_throw("A DuckDB type record is not valid");
  }
  duckdb_logical_type t = NULL;
  duckdb_logical_type *children = calloc((size_t)g.child_count + 1, sizeof *children);
  const char **names = calloc((size_t)g.count + 1, sizeof *names);
  bool ok = children && names;
  for (idx_t i = 0; ok && i < g.child_count; ++i) {
    children[i] =
        type_out_at(engine_pointer_at((int64_t)(g.children + i * 8)), depth + 1);
    ok = children[i] != NULL;
  }
  for (idx_t i = 0; ok && i < g.count; ++i) {
    names[i] = engine_text(engine_pointer_at((int64_t)(g.names + i * 8)));
    ok = names[i] != NULL;
  }
  if (ok) {
    switch (g.id) {
    case DUCKDB_TYPE_DECIMAL:
      t = duckdb_create_decimal_type(g.width, g.scale);
      break;
    case DUCKDB_TYPE_ENUM:
      t = duckdb_create_enum_type(names, g.count);
      break;
    case DUCKDB_TYPE_LIST:
      t = g.child_count == 1 ? duckdb_create_list_type(children[0]) : NULL;
      break;
    case DUCKDB_TYPE_ARRAY:
      t = g.child_count == 1 ? duckdb_create_array_type(children[0], g.array_size)
                             : NULL;
      break;
    case DUCKDB_TYPE_MAP:
      t = g.child_count == 2 ? duckdb_create_map_type(children[0], children[1]) : NULL;
      break;
    case DUCKDB_TYPE_STRUCT:
      t = g.count == g.child_count
              ? duckdb_create_struct_type(children, names, g.child_count)
              : NULL;
      break;
    case DUCKDB_TYPE_UNION:
      t = g.count == g.child_count
              ? duckdb_create_union_type(children, names, g.child_count)
              : NULL;
      break;
    default:
      t = duckdb_create_logical_type((duckdb_type)g.id);
    }
  }
  for (idx_t i = 0; children && i < g.child_count; ++i) {
    duckdb_destroy_logical_type(&children[i]);
  }
  free(children);
  free(names);
  const char *alias = engine_text((int64_t)g.alias);
  if (t && alias) {
    duckdb_logical_type_set_alias(t, alias);
  }
  return t;
}

/* DuckDB's type for a record, or NULL. */
static duckdb_logical_type type_out(int64_t address) {
  return type_out_at(address, 0);
}

/* ---- values ---- */

/* Values whose bits a record keeps in the low end of two words. EXTEND repeats the
 * sign in the first word, or in both. */
#define VALUE_TYPES(X)                                                                 \
  X(bool, bool, BOOLEAN, 0)                                                            \
  X(int8, int8_t, TINYINT, 2)                                                          \
  X(int16, int16_t, SMALLINT, 2)                                                       \
  X(int32, int32_t, INTEGER, 2)                                                        \
  X(int64, int64_t, BIGINT, 2)                                                         \
  X(uint8, uint8_t, UTINYINT, 0)                                                       \
  X(uint16, uint16_t, USMALLINT, 0)                                                    \
  X(uint32, uint32_t, UINTEGER, 0)                                                     \
  X(uint64, uint64_t, UBIGINT, 0)                                                      \
  X(hugeint, duckdb_hugeint, HUGEINT, 0)                                               \
  X(uhugeint, duckdb_uhugeint, UHUGEINT, 0)                                            \
  X(uuid, duckdb_uhugeint, UUID, 0)                                                    \
  X(date, duckdb_date, DATE, 1)                                                        \
  X(time, duckdb_time, TIME, 0)                                                        \
  X(timestamp, duckdb_timestamp, TIMESTAMP, 0)                                         \
  X(timestamp_tz, duckdb_timestamp, TIMESTAMP_TZ, 0)                                   \
  X(timestamp_s, duckdb_timestamp_s, TIMESTAMP_S, 0)                                   \
  X(timestamp_ms, duckdb_timestamp_ms, TIMESTAMP_MS, 0)                                \
  X(timestamp_ns, duckdb_timestamp_ns, TIMESTAMP_NS, 0)                                \
  X(interval, duckdb_interval, INTERVAL, 0)

static void value_extend(uint64_t bits[2], size_t size, int extend) {
  if (extend) {
    int shift = 64 - 8 * (int)size;
    int64_t value = (int64_t)(bits[0] << shift) >> shift;
    bits[0] = (uint64_t)value;
    bits[1] = extend == 2 && value < 0 ? UINT64_MAX : 0;
  }
}

/* A new record for V, which ends here. */
static uint32_t value_in(duckdb_value v) {
  if (!v) {
    return 0;
  }
  ZdValue g = {0};
  duckdb_logical_type t = duckdb_get_value_type(v); /* Belongs to the value. */
  duckdb_type id = duckdb_get_type_id(t);
  idx_t count = 0;
  duckdb_value (*item)(duckdb_value, idx_t) = NULL;
  g.is_null = duckdb_is_null_value(v);
  switch (g.is_null ? DUCKDB_TYPE_INVALID : id) {
#define VALUE_IN(name, T, tag, extend)                                                 \
  case DUCKDB_TYPE_##tag: {                                                            \
    T x = duckdb_get_##name(v);                                                        \
    memcpy(g.data.bits, &x, sizeof x);                                                 \
    value_extend(g.data.bits, sizeof x, extend);                                       \
    break;                                                                             \
  }
    VALUE_TYPES(VALUE_IN)
#undef VALUE_IN
  case DUCKDB_TYPE_FLOAT:
    g.data.real = duckdb_get_float(v);
    break;
  case DUCKDB_TYPE_DOUBLE:
    g.data.real = duckdb_get_double(v);
    break;
  case DUCKDB_TYPE_TIME_TZ:
    g.data.bits[0] = duckdb_get_time_tz(v).bits;
    break;
  case DUCKDB_TYPE_DECIMAL: {
    duckdb_hugeint x = duckdb_get_decimal(v).value;
    memcpy(g.data.bits, &x, sizeof x);
    break;
  }
  case DUCKDB_TYPE_ENUM:
    g.data.bits[0] = duckdb_get_enum_value(v);
    break;
  case DUCKDB_TYPE_VARCHAR: {
    char *text = duckdb_get_varchar(v);
    g.size = text ? strlen(text) : 0;
    g.bytes = record_text(text);
    break;
  }
  case DUCKDB_TYPE_BLOB: {
    duckdb_blob x = duckdb_get_blob(v);
    g.bytes = engine_copy(x.data, (size_t)x.size);
    g.size = x.size;
    duckdb_free(x.data);
    break;
  }
  case DUCKDB_TYPE_BIT: {
    duckdb_bit x = duckdb_get_bit(v);
    g.bytes = engine_copy(x.data, (size_t)x.size);
    g.size = x.size;
    duckdb_free(x.data);
    break;
  }
  case DUCKDB_TYPE_VARINT: {
    duckdb_varint x = duckdb_get_varint(v);
    g.bytes = engine_copy(x.data, (size_t)x.size);
    g.size = x.size;
    g.negative = x.is_negative;
    duckdb_free(x.data);
    break;
  }
  case DUCKDB_TYPE_LIST:
    count = duckdb_get_list_size(v);
    item = duckdb_get_list_child;
    break;
  case DUCKDB_TYPE_STRUCT:
    count = duckdb_struct_type_child_count(t);
    item = duckdb_get_struct_child;
    break;
  case DUCKDB_TYPE_MAP:
    count = 2 * duckdb_get_map_size(v);
    break;
  default:
    break;
  }
  if (count) {
    g.items = record_pointers(count);
    g.item_count = count;
    for (idx_t i = 0; i < count; ++i) {
      duckdb_value child = item    ? item(v, i)
                           : i % 2 ? duckdb_get_map_value(v, i / 2)
                                   : duckdb_get_map_key(v, i / 2);
      engine_store_pointer((int64_t)(g.items + i * ENGINE_POINTER), value_in(child));
    }
  }
  /* An independent type, since the record outlives the value. */
  duckdb_logical_type list = duckdb_create_list_type(t);
  g.type = type_record(duckdb_list_type_child_type(list));
  duckdb_destroy_logical_type(&list);
  duckdb_destroy_value(&v);
  return record_new(&g, sizeof g);
}

static duckdb_value value_out_at(int64_t address, int depth) {
  if (!address) {
    return NULL;
  }
  record_depth(depth);
  ZdValue g;
  record_read(address, &g, sizeof g);
  if (g.is_null || g.type.id == DUCKDB_TYPE_SQLNULL) {
    return duckdb_create_null_value();
  }
  switch (g.type.id) {
#define VALUE_OUT(name, T, tag, extend)                                                \
  case DUCKDB_TYPE_##tag: {                                                            \
    T x;                                                                               \
    memcpy(&x, g.data.bits, sizeof x);                                                 \
    return duckdb_create_##name(x);                                                    \
  }
    VALUE_TYPES(VALUE_OUT)
#undef VALUE_OUT
  case DUCKDB_TYPE_FLOAT:
    return duckdb_create_float((float)g.data.real);
  case DUCKDB_TYPE_DOUBLE:
    return duckdb_create_double(g.data.real);
  case DUCKDB_TYPE_TIME_TZ:
    return duckdb_create_time_tz_value((duckdb_time_tz){g.data.bits[0]});
  case DUCKDB_TYPE_DECIMAL: {
    duckdb_decimal x = {.width = g.type.width, .scale = g.type.scale};
    memcpy(&x.value, g.data.bits, sizeof x.value);
    return duckdb_create_decimal(x);
  }
  case DUCKDB_TYPE_VARCHAR:
  case DUCKDB_TYPE_BLOB:
  case DUCKDB_TYPE_BIT:
  case DUCKDB_TYPE_VARINT: {
    void *data = engine_data((int64_t)g.bytes, g.size);
    if (!data || (!g.size && g.type.id != DUCKDB_TYPE_VARCHAR &&
                  g.type.id != DUCKDB_TYPE_BLOB)) {
      return NULL;
    }
    return g.type.id == DUCKDB_TYPE_VARCHAR ? duckdb_create_varchar_length(data, g.size)
           : g.type.id == DUCKDB_TYPE_BLOB  ? duckdb_create_blob(data, g.size)
           : g.type.id == DUCKDB_TYPE_BIT
               ? duckdb_create_bit((duckdb_bit){data, g.size})
               : duckdb_create_varint((duckdb_varint){data, g.size, g.negative});
  }
  default:
    break;
  }
  duckdb_logical_type t = type_out(address);
  duckdb_value v = NULL;
  if (g.type.id == DUCKDB_TYPE_ENUM) {
    v = t ? duckdb_create_enum_value(t, g.data.bits[0]) : NULL;
  } else if (t && (g.type.id == DUCKDB_TYPE_LIST || g.type.id == DUCKDB_TYPE_ARRAY ||
                   g.type.id == DUCKDB_TYPE_STRUCT)) {
    if (!engine_inside((int64_t)g.items + !g.item_count, g.item_count * 8) ||
        (g.type.id == DUCKDB_TYPE_STRUCT && g.item_count != g.type.child_count)) {
      duckdb_destroy_logical_type(&t);
      engine_throw("A DuckDB value record is not valid");
    }
    duckdb_value *items = calloc((size_t)g.item_count + 1, sizeof *items);
    bool ok = items != NULL;
    for (idx_t i = 0; ok && i < g.item_count; ++i) {
      items[i] = value_out_at(engine_pointer_at((int64_t)(g.items + i * 8)), depth + 1);
      ok = items[i] != NULL;
    }
    if (ok && g.type.id == DUCKDB_TYPE_STRUCT) {
      v = duckdb_create_struct_value(t, items);
    } else if (ok) {
      duckdb_logical_type child = g.type.id == DUCKDB_TYPE_LIST
                                      ? duckdb_list_type_child_type(t)
                                      : duckdb_array_type_child_type(t);
      v = g.type.id == DUCKDB_TYPE_LIST
              ? duckdb_create_list_value(child, items, g.item_count)
              : duckdb_create_array_value(child, items, g.item_count);
      duckdb_destroy_logical_type(&child);
    }
    for (idx_t i = 0; items && i < g.item_count; ++i) {
      duckdb_destroy_value(&items[i]);
    }
    free(items);
  }
  duckdb_destroy_logical_type(&t);
  return v;
}

/* DuckDB's value for a record, or NULL if it has no constructor for that type. */
static duckdb_value value_out(int64_t address) {
  return value_out_at(address, 0);
}

/* ---- vectors ---- */

/* Texts of more than 12 bytes are outside their slots. */
static inline uint32_t text_outside(const duckdb_string_t *s) {
  uint32_t length = s->value.inlined.length;
  return length > sizeof s->value.inlined.inlined ? length : 0;
}

static inline bool row_valid(const uint64_t *mask, idx_t row) {
  return !mask || (mask[row / 64] >> (row % 64) & 1);
}

static uint64_t vector_size(idx_t rows, uint64_t width) {
  if (width && rows > INT32_MAX / width) {
    engine_throw("A DuckDB vector is too large for the ZX program");
  }
  return rows * width;
}

/* The type of a child in its vector, which for MAP is a STRUCT of key and value. */
static duckdb_logical_type vector_child_type(duckdb_logical_type t, idx_t i) {
  duckdb_type id = duckdb_get_type_id(t);
  return type_is_list(id)          ? duckdb_list_type_child_type(t)
         : id == DUCKDB_TYPE_ARRAY ? duckdb_array_type_child_type(t)
                                   : duckdb_struct_type_child_type(t, i);
}

static duckdb_vector vector_child(duckdb_vector v, duckdb_type id, idx_t i) {
  return type_is_list(id)          ? duckdb_list_vector_get_child(v)
         : id == DUCKDB_TYPE_ARRAY ? duckdb_array_vector_get_child(v)
                                   : duckdb_struct_vector_get_child(v, i);
}

/* An empty vector for CAPACITY rows of type T, which ends here. */
static uint32_t vector_new(duckdb_logical_type t, idx_t capacity) {
  duckdb_type id = duckdb_get_type_id(t);
  ZdVector g = {.capacity = capacity};
  idx_t rows = capacity;
  if (type_is_list(id)) {
    g.child_count = 1;
    rows = duckdb_vector_size();
  } else if (id == DUCKDB_TYPE_ARRAY) {
    g.child_count = 1;
    rows = vector_size(capacity, duckdb_array_type_array_size(t));
  } else {
    g.child_count = duckdb_struct_type_child_count(t);
  }
  uint64_t width = type_width(t);
  if (width) {
    uint64_t size = vector_size(capacity, width);
    g.data = record_alloc(size);
    memset(engine_bytes((int64_t)g.data, size), 0, (size_t)size);
  }
  if (g.child_count) {
    g.children = record_pointers(g.child_count);
    for (idx_t i = 0; i < g.child_count; ++i) {
      engine_store_pointer((int64_t)(g.children + i * ENGINE_POINTER),
                           vector_new(vector_child_type(t, i), rows));
    }
  }
  g.type = type_in(t);
  return record_new(&g, sizeof g);
}

/* The program's allocator in place of realloc. */
static uint64_t record_grow(uint64_t address, uint64_t old, uint64_t size) {
  uint32_t to = record_alloc(size);
  if (address && old) {
    memcpy(engine_bytes(to, size), engine_bytes((int64_t)address, old), (size_t)old);
  }
  engine_release((uint32_t)address);
  return to;
}

static uint64_t mask_size(idx_t rows) {
  return (rows + 63) / 64 * 8;
}

/* The same rules as zd_grow in duckdb.h. */
static void vector_grow(int64_t address, idx_t capacity) {
  ZdVector g;
  ZdType t;
  record_read(address, &g, sizeof g);
  record_read((int64_t)g.type, &t, sizeof t);
  if (capacity <= g.capacity) {
    return;
  }
  if (!type_is_list((duckdb_type)t.id)) {
    idx_t rows =
        t.id == DUCKDB_TYPE_ARRAY ? vector_size(capacity, t.array_size) : capacity;
    for (idx_t i = 0; i < g.child_count; ++i) {
      vector_grow(engine_pointer_at((int64_t)(g.children + i * 8)), rows);
    }
  }
  duckdb_logical_type type = type_out((int64_t)g.type);
  uint64_t width = type ? type_width(type) : 0;
  duckdb_destroy_logical_type(&type);
  if (width) {
    g.data = record_grow(g.data, g.capacity * width, vector_size(capacity, width));
  }
  if (g.validity) {
    uint64_t old = mask_size(g.capacity), size = mask_size(capacity);
    g.validity = record_grow(g.validity, old, size);
    memset((char *)engine_bytes((int64_t)g.validity, size) + old, 255,
           (size_t)(size - old));
  }
  g.capacity = capacity;
  engine_store(address, &g, sizeof g);
}

/* The vector at ADDRESS after a check that it has type ID and rows up to END. */
static ZdVector vector_read(int64_t address, duckdb_type id, idx_t from, idx_t count,
                            idx_t children) {
  ZdVector g;
  record_read(address, &g, sizeof g);
  int32_t type = 0;
  record_read((int64_t)g.type, &type, sizeof type);
  if (type != (int32_t)id || g.child_count != children || from > g.capacity ||
      count > g.capacity - from) {
    engine_throw("A DuckDB vector does not have the expected type and size");
  }
  return g;
}

static idx_t type_vectors(duckdb_logical_type t) {
  duckdb_type id = duckdb_get_type_id(t);
  return type_is_list(id) || id == DUCKDB_TYPE_ARRAY
             ? 1
             : duckdb_struct_type_child_count(t);
}

/* Copy COUNT rows from row FROM of V to row TO of the program's vector. The items of
 * lists go after those that its child already has. */
static void vector_in(int64_t address, idx_t to, duckdb_vector v, idx_t from,
                      idx_t count) {
  duckdb_logical_type t = duckdb_vector_get_column_type(v);
  duckdb_type id = duckdb_get_type_id(t);
  idx_t children = type_vectors(t), size = duckdb_array_type_array_size(t);
  size_t width = type_width(t);
  duckdb_destroy_logical_type(&t);
  ZdVector g = vector_read(address, id, to, count, children);
  const uint64_t *mask = duckdb_vector_get_validity(v);
  const char *data = duckdb_vector_get_data(v);
  if (mask || g.validity) {
    if (!g.validity) {
      g.validity = record_alloc(mask_size(g.capacity));
      memset(engine_bytes((int64_t)g.validity, mask_size(g.capacity)), 255,
             (size_t)mask_size(g.capacity));
    }
    uint64_t *bits = engine_bytes((int64_t)g.validity, mask_size(g.capacity));
    for (idx_t i = 0; i < count; ++i) {
      duckdb_validity_set_row_validity(bits, to + i, row_valid(mask, from + i));
    }
  }
  if (type_is_text(id)) {
    uint64_t heap = 0;
    duckdb_string_t *strings = (duckdb_string_t *)data + from;
    for (idx_t i = 0; i < count; ++i) {
      if (row_valid(mask, from + i)) {
        heap += text_outside(&strings[i]);
      }
    }
    uint32_t block = 0;
    if (heap) {
      vector_size(heap, 1);
      ZdStrings head = {g.strings, heap, heap};
      block = record_alloc(sizeof head + heap);
      engine_store(block, &head, sizeof head);
      g.strings = block;
      block += sizeof head;
    }
    duckdb_string_t *slots =
        engine_bytes((int64_t)(g.data + to * width), count * width);
    char *texts = engine_bytes(block, heap);
    for (idx_t i = 0; i < count; ++i) {
      if (!row_valid(mask, from + i)) {
        memset(&slots[i], 0, sizeof slots[i]);
        continue;
      }
      slots[i] = strings[i];
      uint32_t length = text_outside(&strings[i]);
      if (length) {
        uint64_t pointer = block;
        memcpy(texts, strings[i].value.pointer.ptr, length);
        memcpy(&slots[i].value.pointer.ptr, &pointer, sizeof pointer);
        block += length;
        texts += length;
      }
    }
  } else if (width) {
    engine_store((int64_t)(g.data + to * width), data + from * width, count * width);
  }
  if (type_is_list(id)) {
    idx_t items = duckdb_list_vector_get_size(v), old = g.list_size;
    duckdb_list_entry *entries =
        engine_bytes((int64_t)(g.data + to * width), count * width);
    for (idx_t i = 0; i < count; ++i) {
      if (row_valid(mask, from + i)) {
        entries[i].offset += old;
      } else {
        entries[i] = (duckdb_list_entry){old, 0};
      }
    }
    int64_t child = engine_pointer_at((int64_t)g.children);
    vector_grow(child, old + items);
    vector_in(child, old, vector_child(v, id, 0), 0, items);
    g.list_size = old + items;
  } else {
    idx_t factor = id == DUCKDB_TYPE_ARRAY ? size : 1;
    for (idx_t i = 0; i < children; ++i) {
      vector_in(engine_pointer_at((int64_t)(g.children + i * 8)), to * factor,
                vector_child(v, id, i), from * factor, count * factor);
    }
  }
  engine_store(address, &g, sizeof g);
}

/* The same in the other direction. V has room for the rows. */
static void vector_out(duckdb_vector v, idx_t to, int64_t address, idx_t from,
                       idx_t count, int depth) {
  record_depth(depth);
  duckdb_logical_type t = duckdb_vector_get_column_type(v);
  duckdb_type id = duckdb_get_type_id(t);
  idx_t children = type_vectors(t), size = duckdb_array_type_array_size(t);
  idx_t names = id == DUCKDB_TYPE_ENUM    ? duckdb_enum_dictionary_size(t)
                : id == DUCKDB_TYPE_UNION ? children - 1
                                          : 0;
  size_t width = type_width(t);
  duckdb_destroy_logical_type(&t);
  ZdVector g = vector_read(address, id, from, count, children);
  if (!count) {
    return;
  }
  const uint64_t *mask = NULL;
  if (g.validity) {
    mask = engine_bytes((int64_t)g.validity, mask_size(from + count));
  }
  if (mask || duckdb_vector_get_validity(v)) {
    duckdb_vector_ensure_validity_writable(v);
    uint64_t *bits = duckdb_vector_get_validity(v);
    for (idx_t i = 0; i < count; ++i) {
      duckdb_validity_set_row_validity(bits, to + i, row_valid(mask, from + i));
    }
  }
  const char *data =
      width ? engine_bytes((int64_t)(g.data + from * width), vector_size(count, width))
            : NULL;
  if (width && !data) {
    engine_throw("A DuckDB vector has no data");
  }
  if (type_is_text(id)) {
    for (idx_t i = 0; i < count; ++i) {
      duckdb_string_t s;
      memcpy(&s, data + i * sizeof s, sizeof s);
      if (row_valid(mask, from + i)) {
        uint32_t length = duckdb_string_t_length(s);
        const char *text = s.value.inlined.inlined;
        if (!duckdb_string_is_inlined(s)) {
          uint64_t pointer;
          memcpy(&pointer, &s.value.pointer.ptr, sizeof pointer);
          text = engine_bytes((int64_t)pointer, length);
        }
        duckdb_vector_assign_string_element_len(v, to + i, text ? text : "",
                                                text ? length : 0);
      }
    }
    return;
  }
  char *out = (char *)duckdb_vector_get_data(v) + to * width;
  if (width) {
    memcpy(out, data, count * width);
  }
  if (type_is_list(id)) {
    idx_t old = duckdb_list_vector_get_size(v), items = g.list_size;
    for (idx_t i = 0; i < count; ++i) {
      duckdb_list_entry e;
      memcpy(&e, data + i * sizeof e, sizeof e);
      if (!row_valid(mask, from + i)) {
        e = (duckdb_list_entry){0, 0};
      } else if (e.offset > items || e.length > items - e.offset) {
        engine_throw("A DuckDB list entry is outside its child vector");
      }
      e.offset += old;
      memcpy(out + i * sizeof e, &e, sizeof e);
    }
    if (duckdb_list_vector_reserve(v, old + items) != DuckDBSuccess ||
        duckdb_list_vector_set_size(v, old + items) != DuckDBSuccess) {
      engine_throw("DuckDB is out of memory");
    }
    vector_out(vector_child(v, id, 0), old, engine_pointer_at((int64_t)g.children), 0,
               items, depth + 1);
    return;
  }
  /* An index outside its names would make DuckDB read beyond them. */
  if (names) {
    int64_t tags =
        id == DUCKDB_TYPE_UNION
            ? (int64_t)engine_pointer_at(engine_pointer_at((int64_t)g.children) + 8)
            : (int64_t)g.data;
    size_t unit = width ? width : 1;
    const uint8_t *index = engine_bytes(tags + (int64_t)(from * unit), count * unit);
    for (idx_t i = 0; index && i < count; ++i) {
      uint32_t value = 0;
      memcpy(&value, index + i * unit, unit);
      if (row_valid(mask, from + i) && value >= names) {
        engine_throw("A DuckDB enum or union index is out of range");
      }
    }
  }
  idx_t factor = id == DUCKDB_TYPE_ARRAY ? size : 1;
  for (idx_t i = 0; i < children; ++i) {
    vector_out(vector_child(v, id, i), to * factor,
               engine_pointer_at((int64_t)(g.children + i * 8)), from * factor,
               count * factor, depth + 1);
  }
}

/* An empty chunk with the columns of C. */
static uint32_t chunk_new(duckdb_data_chunk c) {
  ZdChunk g = {.count = duckdb_data_chunk_get_column_count(c)};
  g.columns = record_pointers(g.count);
  for (idx_t i = 0; i < g.count; ++i) {
    duckdb_vector v = duckdb_data_chunk_get_vector(c, i);
    engine_store_pointer(
        (int64_t)(g.columns + i * ENGINE_POINTER),
        vector_new(duckdb_vector_get_column_type(v), duckdb_vector_size()));
  }
  return record_new(&g, sizeof g);
}

static ZdChunk chunk_read(int64_t address) {
  ZdChunk g;
  record_read(address, &g, sizeof g);
  if (g.size > duckdb_vector_size() ||
      !engine_inside((int64_t)g.columns + !g.count, g.count * 8)) {
    engine_throw("A DuckDB chunk record is not valid");
  }
  return g;
}

/* Copy the rows of C, which the caller keeps, into a new chunk. */
static uint32_t chunk_in(duckdb_data_chunk c) {
  uint32_t address = chunk_new(c);
  ZdChunk g = chunk_read(address);
  g.size = duckdb_data_chunk_get_size(c);
  for (idx_t i = 0; i < g.count; ++i) {
    vector_in(engine_pointer_at((int64_t)(g.columns + i * 8)), 0,
              duckdb_data_chunk_get_vector(c, i), 0, g.size);
  }
  engine_store(address, &g, sizeof g);
  return address;
}

/* Fill C, which has the same types, and set its size. */
static void chunk_out(duckdb_data_chunk c, int64_t address) {
  ZdChunk g = chunk_read(address);
  if (g.count != duckdb_data_chunk_get_column_count(c)) {
    engine_throw("A DuckDB chunk has the wrong number of columns");
  }
  for (idx_t i = 0; i < g.count; ++i) {
    vector_out(duckdb_data_chunk_get_vector(c, i), 0,
               engine_pointer_at((int64_t)(g.columns + i * 8)), 0, g.size, 0);
  }
  duckdb_data_chunk_set_size(c, g.size);
}

/* A DuckDB chunk with the types of a record, and with ROWS its rows, or NULL. */
static duckdb_data_chunk chunk_copy(int64_t address, bool rows) {
  ZdChunk g = chunk_read(address);
  duckdb_logical_type *types = calloc((size_t)g.count + 1, sizeof *types);
  bool ok = types != NULL;
  for (idx_t i = 0; ok && i < g.count; ++i) {
    ZdVector v;
    record_read(engine_pointer_at((int64_t)(g.columns + i * 8)), &v, sizeof v);
    types[i] = type_out((int64_t)v.type);
    ok = types[i] != NULL;
  }
  duckdb_data_chunk c = ok ? duckdb_create_data_chunk(types, g.count) : NULL;
  for (idx_t i = 0; types && i < g.count; ++i) {
    duckdb_destroy_logical_type(&types[i]);
  }
  free(types);
  if (c && rows) {
    chunk_out(c, address);
  }
  return c;
}
