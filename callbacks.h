#ifndef ZIRAN_DUCKDB_CALLBACKS_H
#define ZIRAN_DUCKDB_CALLBACKS_H

/* Functions, casts, tables and replacement scans that the engine calls. Included by
 * duckdb.h in a ZX image, after engine.h. */
typedef struct _duckdb_bind_info {
  int64_t call;
  struct zd_call *table;
} *duckdb_bind_info;

typedef struct _duckdb_init_info {
  int64_t call;
  struct zd_call *table;
} *duckdb_init_info;

typedef struct _duckdb_replacement_scan_info {
  int64_t call;
} *duckdb_replacement_scan_info;

typedef void (*duckdb_table_function_bind_t)(duckdb_bind_info info);
typedef void (*duckdb_table_function_init_t)(duckdb_init_info info);
typedef void (*duckdb_table_function_t)(duckdb_function_info info,
                                        duckdb_data_chunk output);
typedef void (*duckdb_replacement_callback_t)(duckdb_replacement_scan_info info,
                                              const char *table_name, void *data);

/* A registration: the ZX function that the provider calls, the program's data and the
 * C functions that it serves. The provider releases it once. */
typedef struct zd_call {
  zx_value run;
  void *data;
  duckdb_delete_callback_t destroy;
  struct zd_function_body *body;
  duckdb_cast_function_t cast;
  duckdb_table_function_bind_t bind;
  duckdb_table_function_init_t init, local_init;
  duckdb_table_function_t function;
  duckdb_replacement_callback_t replace;
} zd_call;

typedef struct _duckdb_table_function {
  zd_object object;
  zd_call *call;
} *duckdb_table_function;

static inline zd_call *zd_call_new(zx_value run, void *data,
                                   duckdb_delete_callback_t destroy) {
  zd_call *c = calloc(1, sizeof(zd_call));
  if (c) {
    c->run = run;
    c->data = data;
    c->destroy = destroy;
  }
  return c;
}

static inline void zd_call_free(zd_call *c) {
  if (c->data && c->destroy) {
    c->destroy(c->data);
  }
  free(c);
}

/* ---- records of a running callback ---- */

static inline int64_t zd_records(int64_t call, int what, int64_t argument) {
  int64_t at[ZD_SLOTS] = {call, what, argument};
  return zd_engine(ZD_OP_RECORDS, at);
}

static inline duckdb_vector zd_output(int64_t call, idx_t rows) {
  return ZSQL_POINTER(duckdb_vector,
                      zd_records(call, ZD_RECORDS_OUTPUT_VECTOR, (int64_t)rows));
}

/* Give the engine COUNT rows of its output vector from row FIRST. */
static inline void zd_store(int64_t call, duckdb_vector v, idx_t first, idx_t count) {
  int64_t at[ZD_SLOTS] = {call, ZD_RECORDS_STORE_VECTOR, ZSQL_ADDRESS(v),
                          (int64_t)first, (int64_t)count};
  zd_engine(ZD_OP_RECORDS, at);
}

static inline int64_t zd_info(int64_t call, int what, int64_t a, int64_t b) {
  int64_t at[ZD_SLOTS] = {call, what, a, b};
  return zd_engine(ZD_OP_INFO, at);
}

/* Give the engine the error of a callback, if it set one. */
static inline bool zd_failed(int64_t call, duckdb_function_info info) {
  if (info->failed) {
    zd_info(call, ZD_INFO_ERROR,
            ZSQL_ADDRESS(info->error ? info->error : "The callback is out of memory"),
            0);
  }
  free(info->error);
  return info->failed;
}

/* ---- scalar functions ---- */

static void zd_scalar_run(double address) {
  int64_t *at = ZSQL_POINTER(int64_t *, address);
  zd_call *c = ZSQL_POINTER(zd_call *, at[0]);
  if (at[1] == ZD_RELEASE) {
    zd_release_body(c->body);
    free(c);
    return;
  }
  struct _duckdb_function_info info = {0};
  info.extra = c->body->extra;
  duckdb_data_chunk input =
      ZSQL_POINTER(duckdb_data_chunk, zd_records(at[2], ZD_RECORDS_CHUNK, 0));
  duckdb_vector output = zd_output(at[2], (idx_t)at[3]);
  c->body->execute(&info, input, output);
  if (!zd_failed(at[2], &info)) {
    zd_store(at[2], output, 0, (idx_t)at[3]);
  }
  duckdb_destroy_data_chunk(&input);
  zd_vector_clear(output, true);
}

/* ---- aggregates ---- */

/* The program's states for COUNT rows or groups. */
static inline duckdb_aggregate_state *zd_states(int64_t call, int which, idx_t count) {
  duckdb_aggregate_state *states = calloc(count + 1, sizeof(duckdb_aggregate_state));
  int64_t at[ZD_SLOTS] = {call, ZD_RECORDS_STATES, which, ZSQL_ADDRESS(states)};
  zd_engine(ZD_OP_RECORDS, at);
  return states;
}

static void zd_aggregate_run(double address) {
  int64_t *at = ZSQL_POINTER(int64_t *, address);
  zd_call *c = ZSQL_POINTER(zd_call *, at[0]);
  if (at[1] == ZD_RELEASE) {
    zd_release_body(c->body);
    free(c);
    return;
  }
  struct zd_aggregate_callbacks *ops = c->body->aggregate;
  struct _duckdb_function_info info = {0};
  info.extra = c->body->extra;
  int64_t call = at[2];
  idx_t count = (idx_t)at[3];
  if (at[1] == ZD_AGGREGATE_INIT) {
    idx_t size = ops->size(&info);
    duckdb_aggregate_state state = calloc(1, (size_t)size + 1);
    if (state && !info.failed) {
      ops->init(&info, state);
    }
    zd_failed(call, &info);
    at[3] = ZSQL_ADDRESS(state);
    return;
  }
  duckdb_aggregate_state *states = zd_states(call, 0, count);
  if (at[1] == ZD_AGGREGATE_UPDATE) {
    duckdb_data_chunk input =
        ZSQL_POINTER(duckdb_data_chunk, zd_records(call, ZD_RECORDS_CHUNK, 0));
    ops->update(&info, input, states);
    zd_failed(call, &info);
    duckdb_destroy_data_chunk(&input);
  } else if (at[1] == ZD_AGGREGATE_COMBINE) {
    duckdb_aggregate_state *target = zd_states(call, 1, count);
    ops->combine(&info, states, target, count);
    zd_failed(call, &info);
    free(target);
  } else if (at[1] == ZD_AGGREGATE_FINALIZE) {
    idx_t offset = (idx_t)at[4];
    duckdb_vector output = zd_output(call, offset + count);
    ops->finalize(&info, states, output, count, offset);
    if (!zd_failed(call, &info)) {
      zd_store(call, output, offset, count);
    }
    zd_vector_clear(output, true);
  } else {
    /* A state that failed to start has no memory. */
    idx_t kept = 0;
    for (idx_t i = 0; i < count; i++) {
      if (states[i]) {
        states[kept++] = states[i];
      }
    }
    zd_release_states(ops, states, kept);
    return;
  }
  free(states);
}

/* Register functions that share a signature record, each with a registration. */
static inline duckdb_state zd_register(duckdb_connection con, int what, const char *set,
                                       duckdb_scalar_function *functions, idx_t count) {
  for (idx_t i = 0; i < count; i++) {
    struct zd_function_body *body = functions[i]->body;
    if (functions[i]->failed ||
        (what == ZD_REGISTER_SCALAR ? !body->execute : !body->aggregate->size)) {
      return DuckDBError;
    }
  }
  zd_call **calls = calloc(count + 1, sizeof(zd_call *));
  bool ok = calls != NULL;
  for (idx_t i = 0; ok && i < count; i++) {
    calls[i] = zd_call_new(what == ZD_REGISTER_SCALAR ? zxv_callback(zd_scalar_run)
                                                      : zxv_callback(zd_aggregate_run),
                           NULL, NULL);
    ok = calls[i] != NULL;
    if (ok) {
      calls[i]->body = functions[i]->body;
      calls[i]->body->refs++;
    }
  }
  int64_t at[ZD_SLOTS] = {ZSQL_ADDRESS(con),       what,           ZSQL_ADDRESS(set),
                          ZSQL_ADDRESS(functions), (int64_t)count, ZSQL_ADDRESS(calls)};
  duckdb_state state = ok ? zd_state(ZD_OP_REGISTER, at) : DuckDBError;
  for (idx_t i = 0; calls && !(ok && at[1]) && i < count; i++) {
    if (calls[i]) {
      calls[i]->body->refs--;
      free(calls[i]);
    }
  }
  free(calls);
  return state;
}

static inline duckdb_state duckdb_register_scalar_function(duckdb_connection con,
                                                           duckdb_scalar_function f) {
  return con && f ? zd_register(con, ZD_REGISTER_SCALAR, NULL, &f, 1) : DuckDBError;
}

static inline duckdb_state
duckdb_register_scalar_function_set(duckdb_connection con,
                                    duckdb_scalar_function_set set) {
  return con && set ? zd_register(con, ZD_REGISTER_SCALAR, set->name, set->functions,
                                  set->count)
                    : DuckDBError;
}

static inline duckdb_state
duckdb_register_aggregate_function(duckdb_connection con, duckdb_aggregate_function f) {
  return con && f ? zd_register(con, ZD_REGISTER_AGGREGATE, NULL, &f->signature, 1)
                  : DuckDBError;
}

static inline duckdb_state
duckdb_register_aggregate_function_set(duckdb_connection con,
                                       duckdb_aggregate_function_set set) {
  return con && set ? zd_register(con, ZD_REGISTER_AGGREGATE, set->signatures->name,
                                  set->signatures->functions, set->signatures->count)
                    : DuckDBError;
}

/* ---- casts ---- */

static void zd_cast_run(double address) {
  int64_t *at = ZSQL_POINTER(int64_t *, address);
  zd_call *c = ZSQL_POINTER(zd_call *, at[0]);
  if (at[1] == ZD_RELEASE) {
    zd_call_free(c);
    return;
  }
  struct _duckdb_function_info info = {0};
  info.extra = c->data;
  info.mode = (duckdb_cast_mode)at[4];
  int64_t call = at[2];
  idx_t count = (idx_t)at[3];
  duckdb_vector input =
      ZSQL_POINTER(duckdb_vector, zd_records(call, ZD_RECORDS_VECTOR, 0));
  duckdb_vector output = zd_output(call, count);
  at[3] = c->cast(&info, count, input, output);
  zd_failed(call, &info);
  zd_store(call, output, 0, count);
  zd_vector_clear(input, true);
  zd_vector_clear(output, true);
}

static inline duckdb_state duckdb_register_cast_function(duckdb_connection con,
                                                         duckdb_cast_function f) {
  if (!con || !f || !f->execute || !zd_concrete_type(f->source) ||
      !zd_concrete_type(f->target)) {
    return DuckDBError;
  }
  zd_call *c = zd_call_new(zxv_callback(zd_cast_run), f->extra, f->destroy);
  if (!c) {
    return DuckDBError;
  }
  c->cast = f->execute;
  int64_t at[ZD_SLOTS] = {ZSQL_ADDRESS(con), ZD_REGISTER_CAST, 0, ZSQL_ADDRESS(f), 1,
                          ZSQL_ADDRESS(c)};
  duckdb_state state = zd_state(ZD_OP_REGISTER, at);
  if (!at[1]) {
    free(c);
  }
  return state;
}

/* ---- table functions ---- */

/* A registration that only holds data. */
static void zd_data_run(double address) {
  int64_t *at = ZSQL_POINTER(int64_t *, address);
  zd_call_free(ZSQL_POINTER(zd_call *, at[0]));
}

static void zd_table_run(double address) {
  int64_t *at = ZSQL_POINTER(int64_t *, address);
  zd_call *c = ZSQL_POINTER(zd_call *, at[0]);
  if (at[1] == ZD_TABLE_BIND_EVENT) {
    struct _duckdb_bind_info info = {at[2], c};
    c->bind(&info);
  } else if (at[1] == ZD_TABLE_INIT_EVENT || at[1] == ZD_TABLE_LOCAL_INIT_EVENT) {
    struct _duckdb_init_info info = {at[2], c};
    (at[1] == ZD_TABLE_INIT_EVENT ? c->init : c->local_init)(&info);
  } else if (at[1] == ZD_TABLE_EVENT) {
    struct _duckdb_function_info info = {0};
    info.extra = c->data;
    info.call = at[2];
    duckdb_data_chunk output =
        ZSQL_POINTER(duckdb_data_chunk, zd_records(at[2], ZD_RECORDS_OUTPUT_CHUNK, 0));
    c->function(&info, output);
    if (!zd_failed(at[2], &info)) {
      zd_records(at[2], ZD_RECORDS_STORE_CHUNK, ZSQL_ADDRESS(output));
    }
    duckdb_destroy_data_chunk(&output);
  } else {
    zd_call_free(c);
  }
}

static inline duckdb_table_function duckdb_create_table_function(void) {
  duckdb_table_function f = NULL;
  zd_call *c = zd_call_new(zxv_callback(zd_table_run), NULL, NULL);
  if (c) {
    int64_t at[ZD_SLOTS] = {0, ZD_TABLE_FUNCTION, ZSQL_ADDRESS(c)};
    zd_create(ZD_OP_NEW, at, sizeof(struct _duckdb_table_function), &f);
    if (f) {
      f->call = c;
    }
  }
  return f;
}

static inline void duckdb_destroy_table_function(duckdb_table_function *f) {
  zd_close(f, ZD_TABLE_FUNCTION);
}

static inline int64_t zd_table(duckdb_table_function f, int what, int64_t a,
                               int64_t b) {
  int64_t at[ZD_SLOTS] = {ZSQL_ADDRESS(f), what, a, b};
  return zd_engine(ZD_OP_TABLE_FUNCTION, at);
}

static inline void duckdb_table_function_set_name(duckdb_table_function f,
                                                  const char *name) {
  zd_table(f, ZD_TABLE_NAME, ZSQL_ADDRESS(name), 0);
}

static inline void duckdb_table_function_add_parameter(duckdb_table_function f,
                                                       duckdb_logical_type type) {
  zd_table(f, ZD_TABLE_PARAMETER, 0, ZSQL_ADDRESS(type));
}

static inline void duckdb_table_function_add_named_parameter(duckdb_table_function f,
                                                             const char *name,
                                                             duckdb_logical_type type) {
  if (name) {
    zd_table(f, ZD_TABLE_PARAMETER, ZSQL_ADDRESS(name), ZSQL_ADDRESS(type));
  }
}

static inline void
duckdb_table_function_set_extra_info(duckdb_table_function f, void *extra,
                                     duckdb_delete_callback_t destroy) {
  if (f) {
    f->call->data = extra;
    f->call->destroy = destroy;
  }
}

static inline void duckdb_table_function_set_bind(duckdb_table_function f,
                                                  duckdb_table_function_bind_t bind) {
  if (f && bind) {
    f->call->bind = bind;
    zd_table(f, ZD_TABLE_BIND, 0, 0);
  }
}

static inline void duckdb_table_function_set_init(duckdb_table_function f,
                                                  duckdb_table_function_init_t init) {
  if (f && init) {
    f->call->init = init;
    zd_table(f, ZD_TABLE_INIT, 0, 0);
  }
}

static inline void
duckdb_table_function_set_local_init(duckdb_table_function f,
                                     duckdb_table_function_init_t init) {
  if (f && init) {
    f->call->local_init = init;
    zd_table(f, ZD_TABLE_LOCAL_INIT, 0, 0);
  }
}

static inline void
duckdb_table_function_set_function(duckdb_table_function f,
                                   duckdb_table_function_t function) {
  if (f && function) {
    f->call->function = function;
    zd_table(f, ZD_TABLE_FUNCTION_BODY, 0, 0);
  }
}

static inline void
duckdb_table_function_supports_projection_pushdown(duckdb_table_function f,
                                                   bool pushdown) {
  zd_table(f, ZD_TABLE_PUSHDOWN, pushdown, 0);
}

static inline duckdb_state duckdb_register_table_function(duckdb_connection con,
                                                          duckdb_table_function f) {
  if (!con || !f) {
    return DuckDBError;
  }
  return zd_table(f, ZD_TABLE_REGISTER, ZSQL_ADDRESS(con), 0) ? DuckDBError
                                                              : DuckDBSuccess;
}

/* Data that the program gives to the engine for one query. */
static inline void zd_set_data(int64_t call, void *data,
                               duckdb_delete_callback_t destroy) {
  zd_call *c = zd_call_new(zxv_callback(zd_data_run), data, destroy);
  if (c) {
    zd_info(call, ZD_INFO_SET_DATA, ZSQL_ADDRESS(c), 0);
  }
}

static inline void *zd_get_data(int64_t call, int what) {
  zd_call *c = ZSQL_POINTER(zd_call *, zd_info(call, what, 0, 0));
  return c ? c->data : NULL;
}

static inline void *duckdb_bind_get_extra_info(duckdb_bind_info info) {
  return info ? info->table->data : NULL;
}

static inline void duckdb_bind_add_result_column(duckdb_bind_info info,
                                                 const char *name,
                                                 duckdb_logical_type type) {
  if (info) {
    zd_info(info->call, ZD_INFO_ADD_COLUMN, ZSQL_ADDRESS(name), ZSQL_ADDRESS(type));
  }
}

static inline idx_t duckdb_bind_get_parameter_count(duckdb_bind_info info) {
  return info ? (idx_t)zd_info(info->call, ZD_INFO_PARAMETER_COUNT, 0, 0) : 0;
}

static inline duckdb_value duckdb_bind_get_parameter(duckdb_bind_info info,
                                                     idx_t index) {
  return info ? ZSQL_POINTER(duckdb_value,
                             zd_info(info->call, ZD_INFO_PARAMETER, (int64_t)index, 0))
              : NULL;
}

static inline duckdb_value duckdb_bind_get_named_parameter(duckdb_bind_info info,
                                                           const char *name) {
  return info && name
             ? ZSQL_POINTER(duckdb_value, zd_info(info->call, ZD_INFO_NAMED_PARAMETER,
                                                  ZSQL_ADDRESS(name), 0))
             : NULL;
}

static inline void duckdb_bind_set_bind_data(duckdb_bind_info info, void *data,
                                             duckdb_delete_callback_t destroy) {
  if (info) {
    zd_set_data(info->call, data, destroy);
  }
}

static inline void duckdb_bind_set_cardinality(duckdb_bind_info info, idx_t cardinality,
                                               bool is_exact) {
  if (info) {
    zd_info(info->call, ZD_INFO_CARDINALITY, (int64_t)cardinality, is_exact);
  }
}

static inline void duckdb_bind_set_error(duckdb_bind_info info, const char *error) {
  if (info) {
    zd_info(info->call, ZD_INFO_ERROR, ZSQL_ADDRESS(error), 0);
  }
}

static inline void *duckdb_init_get_extra_info(duckdb_init_info info) {
  return info ? info->table->data : NULL;
}

static inline void *duckdb_init_get_bind_data(duckdb_init_info info) {
  return info ? zd_get_data(info->call, ZD_INFO_BIND_DATA) : NULL;
}

static inline void duckdb_init_set_init_data(duckdb_init_info info, void *data,
                                             duckdb_delete_callback_t destroy) {
  if (info) {
    zd_set_data(info->call, data, destroy);
  }
}

static inline idx_t duckdb_init_get_column_count(duckdb_init_info info) {
  return info ? (idx_t)zd_info(info->call, ZD_INFO_COLUMN_COUNT, 0, 0) : 0;
}

static inline idx_t duckdb_init_get_column_index(duckdb_init_info info, idx_t index) {
  return info ? (idx_t)zd_info(info->call, ZD_INFO_COLUMN_INDEX, (int64_t)index, 0) : 0;
}

/* The engine runs callbacks on the thread of the program whatever this says. */
static inline void duckdb_init_set_max_threads(duckdb_init_info info, idx_t threads) {
  if (info) {
    zd_info(info->call, ZD_INFO_MAX_THREADS, (int64_t)threads, 0);
  }
}

static inline void duckdb_init_set_error(duckdb_init_info info, const char *error) {
  if (info) {
    zd_info(info->call, ZD_INFO_ERROR, ZSQL_ADDRESS(error), 0);
  }
}

static inline void *duckdb_function_get_extra_info(duckdb_function_info info) {
  return info ? info->extra : NULL;
}

static inline void *duckdb_function_get_bind_data(duckdb_function_info info) {
  return info ? zd_get_data(info->call, ZD_INFO_BIND_DATA) : NULL;
}

static inline void *duckdb_function_get_init_data(duckdb_function_info info) {
  return info ? zd_get_data(info->call, ZD_INFO_INIT_DATA) : NULL;
}

static inline void *duckdb_function_get_local_init_data(duckdb_function_info info) {
  return info ? zd_get_data(info->call, ZD_INFO_LOCAL_DATA) : NULL;
}

static inline void duckdb_function_set_error(duckdb_function_info info,
                                             const char *error) {
  duckdb_scalar_function_set_error(info, error);
}

/* ---- replacement scans ---- */

static void zd_replacement_run(double address) {
  int64_t *at = ZSQL_POINTER(int64_t *, address);
  zd_call *c = ZSQL_POINTER(zd_call *, at[0]);
  if (at[1] == ZD_RELEASE) {
    /* Unlike other owners, the engine passes a null pointer here too. */
    if (c->destroy) {
      c->destroy(c->data);
    }
    free(c);
    return;
  }
  struct _duckdb_replacement_scan_info info = {at[2]};
  char *name = ZSQL_POINTER(char *, at[3]);
  c->replace(&info, name, c->data);
  free(name);
}

static inline void
duckdb_add_replacement_scan(duckdb_database db,
                            duckdb_replacement_callback_t replacement, void *extra,
                            duckdb_delete_callback_t destroy) {
  zd_call *c = db && replacement
                   ? zd_call_new(zxv_callback(zd_replacement_run), extra, destroy)
                   : NULL;
  if (c) {
    c->replace = replacement;
    int64_t at[ZD_SLOTS] = {ZSQL_ADDRESS(db), ZSQL_ADDRESS(c)};
    zd_engine(ZD_OP_REPLACEMENT, at);
  }
}

static inline void
duckdb_replacement_scan_set_function_name(duckdb_replacement_scan_info info,
                                          const char *name) {
  if (info) {
    zd_info(info->call, ZD_INFO_FUNCTION_NAME, ZSQL_ADDRESS(name), 0);
  }
}

static inline void
duckdb_replacement_scan_add_parameter(duckdb_replacement_scan_info info,
                                      duckdb_value parameter) {
  if (info && parameter) {
    zd_info(info->call, ZD_INFO_ADD_PARAMETER, ZSQL_ADDRESS(parameter), 0);
  }
}

static inline void duckdb_replacement_scan_set_error(duckdb_replacement_scan_info info,
                                                     const char *error) {
  if (info) {
    zd_info(info->call, ZD_INFO_ERROR, ZSQL_ADDRESS(error), 0);
  }
}

#endif
