/* Functions, casts, tables and replacement scans written in ZX. DuckDB calls the
 * functions below, which run the registration of the program. It then reads its
 * arguments and stores its results through operations with the number of the call. */
typedef struct ArrowProxy ArrowProxy;

/* What a database and its connections share. SERVICE serves the provider alone. */
typedef struct Instance {
  int references;
  bool single;
  duckdb_connection service;
  ArrowProxy *streams;
} Instance;

typedef struct EngineContext {
  struct EngineContext *outer;
  ZxRuntime *runtime;
  int64_t id;
  int event;
  void *info;
  duckdb_data_chunk chunk;
  duckdb_vector input, output;
  duckdb_aggregate_state *states[2];
  idx_t count;
  struct ArrowProxy *proxy;
  void *arrow;
} EngineContext;

static _Thread_local EngineContext *engine_context;

/* AT[0] becomes the number of the call. */
static bool context_run(EngineContext *c, const EngineCall *call, int event,
                        int64_t *at, size_t count) {
  static _Thread_local int64_t last;
  c->outer = engine_context;
  c->runtime = engine_frame ? engine_frame->runtime : NULL;
  c->id = at[0] = ++last;
  c->event = event;
  engine_context = c;
  bool ok = call_run(call, event, at, count);
  engine_context = c->outer;
  return ok;
}

static const char *context_failure(void) {
  return engine_frame ? "The ZX callback did not return"
                      : "ZX callbacks run only on the thread of their program";
}

static EngineContext *context_at(int64_t id) {
  EngineContext *c = engine_context;
  while (c && (c->id != id || c->runtime != engine_frame->runtime)) {
    c = c->outer;
  }
  if (!c) {
    engine_throw("This DuckDB callback has ended");
  }
  return c;
}

static void context_error(EngineContext *c, const char *text) {
  switch (c->event) {
  case ZD_SCALAR:
    duckdb_scalar_function_set_error(c->info, text);
    break;
  case ZD_AGGREGATE_INIT:
  case ZD_AGGREGATE_UPDATE:
  case ZD_AGGREGATE_COMBINE:
  case ZD_AGGREGATE_FINALIZE:
    duckdb_aggregate_function_set_error(c->info, text);
    break;
  case ZD_CAST:
    duckdb_cast_function_set_error(c->info, text);
    break;
  case ZD_TABLE_BIND_EVENT:
    duckdb_bind_set_error(c->info, text);
    break;
  case ZD_TABLE_INIT_EVENT:
  case ZD_TABLE_LOCAL_INIT_EVENT:
    duckdb_init_set_error(c->info, text);
    break;
  case ZD_TABLE_EVENT:
    duckdb_function_set_error(c->info, text);
    break;
  case ZD_REPLACEMENT_EVENT:
    duckdb_replacement_scan_set_error(c->info, text);
    break;
  }
}

/* ---- scalar functions ---- */

static void scalar_run(duckdb_function_info info, duckdb_data_chunk input,
                       duckdb_vector output) {
  EngineContext c = {.info = info, .chunk = input, .output = output};
  int64_t at[] = {0, (int64_t)duckdb_data_chunk_get_size(input)};
  if (!context_run(&c, duckdb_scalar_function_get_extra_info(info), ZD_SCALAR, at, 2)) {
    duckdb_scalar_function_set_error(info, context_failure());
  }
}

/* ---- aggregates ---- */

/* DuckDB moves states as bytes. The program's own state stays in its memory. */
typedef struct {
  EngineCall *call;
  uint64_t guest;
} AggregateState;

static idx_t aggregate_size(duckdb_function_info info) {
  (void)info;
  return sizeof(AggregateState);
}

static bool aggregate_run(EngineContext *c, int event, int64_t *at, size_t count) {
  bool ok = context_run(c, duckdb_aggregate_function_get_extra_info(c->info), event, at,
                        count);
  if (!ok) {
    duckdb_aggregate_function_set_error(c->info, context_failure());
  }
  return ok;
}

static void aggregate_init(duckdb_function_info info, duckdb_aggregate_state state) {
  AggregateState s = {.call = duckdb_aggregate_function_get_extra_info(info)};
  EngineContext c = {.info = info};
  int64_t at[] = {0, 0};
  if (aggregate_run(&c, ZD_AGGREGATE_INIT, at, 2)) {
    s.guest = (uint32_t)at[1];
  }
  memcpy(state, &s, sizeof s);
}

static void aggregate_update(duckdb_function_info info, duckdb_data_chunk input,
                             duckdb_aggregate_state *states) {
  EngineContext c = {.info = info,
                     .chunk = input,
                     .states = {states},
                     .count = duckdb_data_chunk_get_size(input)};
  int64_t at[] = {0, (int64_t)c.count};
  aggregate_run(&c, ZD_AGGREGATE_UPDATE, at, 2);
}

static void aggregate_combine(duckdb_function_info info, duckdb_aggregate_state *source,
                              duckdb_aggregate_state *target, idx_t count) {
  EngineContext c = {.info = info, .states = {source, target}, .count = count};
  int64_t at[] = {0, (int64_t)count};
  aggregate_run(&c, ZD_AGGREGATE_COMBINE, at, 2);
}

static void aggregate_finalize(duckdb_function_info info,
                               duckdb_aggregate_state *source, duckdb_vector result,
                               idx_t count, idx_t offset) {
  EngineContext c = {
      .info = info, .output = result, .states = {source}, .count = count};
  int64_t at[] = {0, (int64_t)count, (int64_t)offset};
  aggregate_run(&c, ZD_AGGREGATE_FINALIZE, at, 3);
}

static AggregateState aggregate_state(duckdb_aggregate_state state) {
  AggregateState s;
  memcpy(&s, state, sizeof s);
  return s;
}

/* DuckDB names no function here, so a state keeps its registration. */
static void aggregate_destroy(duckdb_aggregate_state *states, idx_t count) {
  if (count) {
    EngineContext c = {.states = {states}, .count = count};
    int64_t at[] = {0, (int64_t)count};
    context_run(&c, aggregate_state(states[0]).call, ZD_AGGREGATE_DESTROY, at, 2);
  }
}

/* ---- casts ---- */

static bool cast_run(duckdb_function_info info, idx_t count, duckdb_vector input,
                     duckdb_vector output) {
  EngineContext c = {.info = info, .input = input, .output = output, .count = count};
  int64_t at[] = {0, (int64_t)count, duckdb_cast_function_get_cast_mode(info)};
  if (!context_run(&c, duckdb_cast_function_get_extra_info(info), ZD_CAST, at, 3)) {
    duckdb_cast_function_set_error(info, context_failure());
    return false;
  }
  return at[1] != 0;
}

/* ---- table functions ---- */

static void table_bind(duckdb_bind_info info) {
  EngineContext c = {.info = info};
  int64_t at[] = {0};
  if (!context_run(&c, duckdb_bind_get_extra_info(info), ZD_TABLE_BIND_EVENT, at, 1)) {
    duckdb_bind_set_error(info, context_failure());
  }
}

static void table_start(duckdb_init_info info, int event) {
  EngineContext c = {.info = info};
  int64_t at[] = {0};
  if (!context_run(&c, duckdb_init_get_extra_info(info), event, at, 1)) {
    duckdb_init_set_error(info, context_failure());
  }
}

static void table_init(duckdb_init_info info) {
  table_start(info, ZD_TABLE_INIT_EVENT);
}

static void table_local_init(duckdb_init_info info) {
  table_start(info, ZD_TABLE_LOCAL_INIT_EVENT);
}

static void table_run(duckdb_function_info info, duckdb_data_chunk output) {
  EngineContext c = {.info = info, .chunk = output};
  int64_t at[] = {0};
  if (!context_run(&c, duckdb_function_get_extra_info(info), ZD_TABLE_EVENT, at, 1)) {
    duckdb_function_set_error(info, context_failure());
  }
}

static void replacement_run(duckdb_replacement_scan_info info, const char *name,
                            void *data) {
  const EngineCall *call = data;
  EngineContext c = {.info = info};
  bool here = engine_frame && call->runtime == engine_frame->runtime;
  int64_t at[] = {0, here ? engine_copy_text(name) : 0};
  if (!context_run(&c, call, ZD_REPLACEMENT_EVENT, at, 2)) {
    duckdb_replacement_scan_set_error(info, context_failure());
  }
}

/* ---- registration ---- */

/* A ZX program runs on one thread, so DuckDB must not start others for callbacks. */
static bool instance_single(const EngineObject *con) {
  Instance *i = con ? con->extra : NULL;
  if (i && !i->single && i->service) {
    i->single = duckdb_query(i->service, "SET threads = 1", NULL) == DuckDBSuccess;
  }
  return i && i->single;
}

static duckdb_scalar_function scalar_out(const ZdFunction *g, EngineCall *call) {
  duckdb_scalar_function f = duckdb_create_scalar_function();
  const char *name = engine_text((int64_t)g->name);
  if (name) {
    duckdb_scalar_function_set_name(f, name);
  }
  for (idx_t i = 0; i < g->count; ++i) {
    duckdb_logical_type t =
        type_out(engine_pointer_at((int64_t)(g->parameters + i * 8)));
    duckdb_scalar_function_add_parameter(f, t);
    duckdb_destroy_logical_type(&t);
  }
  duckdb_logical_type varargs = type_out((int64_t)g->varargs);
  duckdb_logical_type result = type_out((int64_t)g->result);
  duckdb_scalar_function_set_varargs(f, varargs);
  duckdb_scalar_function_set_return_type(f, result);
  duckdb_destroy_logical_type(&varargs);
  duckdb_destroy_logical_type(&result);
  if (g->special) {
    duckdb_scalar_function_set_special_handling(f);
  }
  if (g->volatile_function) {
    duckdb_scalar_function_set_volatile(f);
  }
  duckdb_scalar_function_set_extra_info(f, call, call_free);
  duckdb_scalar_function_set_function(f, scalar_run);
  return f;
}

static duckdb_aggregate_function aggregate_out(const ZdFunction *g, EngineCall *call) {
  duckdb_aggregate_function f = duckdb_create_aggregate_function();
  const char *name = engine_text((int64_t)g->name);
  if (name) {
    duckdb_aggregate_function_set_name(f, name);
  }
  for (idx_t i = 0; i < g->count; ++i) {
    duckdb_logical_type t =
        type_out(engine_pointer_at((int64_t)(g->parameters + i * 8)));
    duckdb_aggregate_function_add_parameter(f, t);
    duckdb_destroy_logical_type(&t);
  }
  duckdb_logical_type result = type_out((int64_t)g->result);
  duckdb_aggregate_function_set_return_type(f, result);
  duckdb_destroy_logical_type(&result);
  if (g->special) {
    duckdb_aggregate_function_set_special_handling(f);
  }
  duckdb_aggregate_function_set_extra_info(f, call, call_free);
  duckdb_aggregate_function_set_functions(f, aggregate_size, aggregate_init,
                                          aggregate_update, aggregate_combine,
                                          aggregate_finalize);
  duckdb_aggregate_function_set_destructor(f, aggregate_destroy);
  return f;
}

/* Register one function, or with SET all of them under its name. */
static int64_t scalars_register(duckdb_connection con, const char *set, idx_t count,
                                duckdb_scalar_function *functions) {
  if (!set) {
    return duckdb_register_scalar_function(con, functions[0]);
  }
  duckdb_scalar_function_set all = duckdb_create_scalar_function_set(set);
  int64_t state = all ? DuckDBSuccess : DuckDBError;
  for (idx_t i = 0; i < count && state == DuckDBSuccess; ++i) {
    state = duckdb_add_scalar_function_to_set(all, functions[i]);
  }
  if (state == DuckDBSuccess) {
    state = duckdb_register_scalar_function_set(con, all);
  }
  duckdb_destroy_scalar_function_set(&all);
  return state;
}

static int64_t aggregates_register(duckdb_connection con, const char *set, idx_t count,
                                   duckdb_aggregate_function *functions) {
  if (!set) {
    return duckdb_register_aggregate_function(con, functions[0]);
  }
  duckdb_aggregate_function_set all = duckdb_create_aggregate_function_set(set);
  int64_t state = all ? DuckDBSuccess : DuckDBError;
  for (idx_t i = 0; i < count && state == DuckDBSuccess; ++i) {
    state = duckdb_add_aggregate_function_to_set(all, functions[i]);
  }
  if (state == DuckDBSuccess) {
    state = duckdb_register_aggregate_function_set(con, all);
  }
  duckdb_destroy_aggregate_function_set(&all);
  return state;
}

static int64_t cast_register(duckdb_connection con, int64_t record, EngineCall *call) {
  ZdCast g;
  record_read(record, &g, sizeof g);
  duckdb_cast_function f = duckdb_create_cast_function();
  duckdb_logical_type source = type_out((int64_t)g.source);
  duckdb_logical_type target = type_out((int64_t)g.target);
  duckdb_cast_function_set_source_type(f, source);
  duckdb_cast_function_set_target_type(f, target);
  duckdb_destroy_logical_type(&source);
  duckdb_destroy_logical_type(&target);
  duckdb_cast_function_set_implicit_cast_cost(f, g.cost);
  duckdb_cast_function_set_function(f, cast_run);
  duckdb_cast_function_set_extra_info(f, call, call_free);
  int64_t state = duckdb_register_cast_function(con, f);
  duckdb_destroy_cast_function(&f);
  return state;
}

/* at: connection, what, name of a set, array of records, count, array of their
 * registrations. Returns the state and whether the registrations were taken. */
static void op_register(int64_t *at) {
  EngineObject *con = object_at(at[0], ZD_CONNECTION);
  int64_t what = at[1], records = at[3], calls = at[5], state = DuckDBError;
  const char *set = engine_text(at[2]);
  idx_t count = (idx_t)at[4];
  at[0] = DuckDBError;
  at[1] = 0;
  if (!instance_single(con) || count > UINT16_MAX) {
    return;
  }
  if (what == ZD_REGISTER_CAST) {
    state = cast_register(con->pointer, records, call_new(calls));
    at[1] = 1;
    at[0] = state;
    return;
  }
  void **functions = calloc((size_t)count + 1, sizeof *functions);
  if (!functions) {
    return;
  }
  for (idx_t i = 0; i < count; ++i) {
    ZdFunction g;
    record_read(engine_pointer_at(records + (int64_t)i * 8), &g, sizeof g);
    if (g.count > UINT16_MAX) {
      engine_throw("A DuckDB function record is not valid");
    }
    EngineCall *call = call_new(engine_pointer_at(calls + (int64_t)i * 8));
    functions[i] = what == ZD_REGISTER_SCALAR ? (void *)scalar_out(&g, call)
                                              : (void *)aggregate_out(&g, call);
  }
  at[1] = 1;
  if (count || set) {
    state = what == ZD_REGISTER_SCALAR
                ? scalars_register(con->pointer, set, count,
                                   (duckdb_scalar_function *)functions)
                : aggregates_register(con->pointer, set, count,
                                      (duckdb_aggregate_function *)functions);
  }
  for (idx_t i = 0; i < count; ++i) {
    if (what == ZD_REGISTER_SCALAR) {
      duckdb_destroy_scalar_function((duckdb_scalar_function *)&functions[i]);
    } else {
      duckdb_destroy_aggregate_function((duckdb_aggregate_function *)&functions[i]);
    }
  }
  free(functions);
  at[0] = state;
}

/* at: connection, type record. */
static void op_register_type(int64_t *at) {
  duckdb_logical_type t = type_out(at[1]);
  at[0] = duckdb_register_logical_type(object_pointer(at[0], ZD_CONNECTION), t, NULL);
  duckdb_destroy_logical_type(&t);
}

/* at: table function, what, then its argument. */
static void op_table_function(int64_t *at) {
  duckdb_table_function f = object_pointer(at[0], ZD_TABLE_FUNCTION);
  switch (at[1]) {
  case ZD_TABLE_NAME:
    duckdb_table_function_set_name(f, engine_text(at[2]));
    break;
  case ZD_TABLE_PARAMETER: {
    const char *name = engine_text(at[2]);
    duckdb_logical_type t = type_out(at[3]);
    if (name) {
      duckdb_table_function_add_named_parameter(f, name, t);
    } else {
      duckdb_table_function_add_parameter(f, t);
    }
    duckdb_destroy_logical_type(&t);
    break;
  }
  case ZD_TABLE_BIND:
    duckdb_table_function_set_bind(f, table_bind);
    break;
  case ZD_TABLE_INIT:
    duckdb_table_function_set_init(f, table_init);
    break;
  case ZD_TABLE_LOCAL_INIT:
    duckdb_table_function_set_local_init(f, table_local_init);
    break;
  case ZD_TABLE_FUNCTION_BODY:
    duckdb_table_function_set_function(f, table_run);
    break;
  case ZD_TABLE_PUSHDOWN:
    duckdb_table_function_supports_projection_pushdown(f, at[2] != 0);
    break;
  default: {
    EngineObject *con = object_at(at[2], ZD_CONNECTION);
    at[0] = instance_single(con) ? duckdb_register_table_function(con->pointer, f)
                                 : DuckDBError;
  }
  }
}

/* at: database, registration. */
static void op_replacement(int64_t *at) {
  duckdb_database db = object_pointer(at[0], ZD_DATABASE);
  EngineCall *call = call_new(at[1]);
  if (db) {
    duckdb_add_replacement_scan(db, replacement_run, call, call_free);
  } else {
    call_free(call);
  }
}

/* ---- operations of running callbacks ---- */

static int64_t call_address(const EngineCall *call) {
  return call ? call->guest : 0;
}

/* The callbacks that can use one part of INFO. */
static bool info_allowed(int event, int64_t what) {
  switch (what) {
  case ZD_INFO_ERROR:
    return true;
  case ZD_INFO_ADD_COLUMN:
  case ZD_INFO_PARAMETER_COUNT:
  case ZD_INFO_PARAMETER:
  case ZD_INFO_NAMED_PARAMETER:
  case ZD_INFO_CARDINALITY:
    return event == ZD_TABLE_BIND_EVENT;
  case ZD_INFO_SET_DATA:
    return event == ZD_TABLE_BIND_EVENT || event == ZD_TABLE_INIT_EVENT ||
           event == ZD_TABLE_LOCAL_INIT_EVENT;
  case ZD_INFO_COLUMN_COUNT:
  case ZD_INFO_COLUMN_INDEX:
  case ZD_INFO_MAX_THREADS:
    return event == ZD_TABLE_INIT_EVENT || event == ZD_TABLE_LOCAL_INIT_EVENT;
  case ZD_INFO_BIND_DATA:
    return event == ZD_TABLE_INIT_EVENT || event == ZD_TABLE_LOCAL_INIT_EVENT ||
           event == ZD_TABLE_EVENT;
  case ZD_INFO_INIT_DATA:
  case ZD_INFO_LOCAL_DATA:
    return event == ZD_TABLE_EVENT;
  case ZD_INFO_FUNCTION_NAME:
  case ZD_INFO_ADD_PARAMETER:
    return event == ZD_REPLACEMENT_EVENT;
  }
  return false;
}

/* at: call, what, then arguments. */
static void op_info(int64_t *at) {
  EngineContext *c = context_at(at[0]);
  void *info = c->info;
  if (!info || !info_allowed(c->event, at[1])) {
    engine_throw("This DuckDB callback cannot use that function");
  }
  switch (at[1]) {
  case ZD_INFO_ERROR: {
    const char *text = engine_text(at[2]);
    if (text) {
      context_error(c, text);
    }
    break;
  }
  case ZD_INFO_ADD_COLUMN: {
    duckdb_logical_type t = type_out(at[3]);
    duckdb_bind_add_result_column(info, engine_text(at[2]), t);
    duckdb_destroy_logical_type(&t);
    break;
  }
  case ZD_INFO_PARAMETER_COUNT:
    at[0] = (int64_t)duckdb_bind_get_parameter_count(info);
    break;
  case ZD_INFO_PARAMETER:
    at[0] = value_in(duckdb_bind_get_parameter(info, (idx_t)at[2]));
    break;
  case ZD_INFO_NAMED_PARAMETER:
    at[0] = value_in(duckdb_bind_get_named_parameter(info, engine_text(at[2])));
    break;
  case ZD_INFO_CARDINALITY:
    duckdb_bind_set_cardinality(info, (idx_t)at[2], at[3] != 0);
    break;
  case ZD_INFO_SET_DATA:
    if (c->event == ZD_TABLE_BIND_EVENT) {
      duckdb_bind_set_bind_data(info, call_new(at[2]), call_free);
    } else {
      duckdb_init_set_init_data(info, call_new(at[2]), call_free);
    }
    break;
  case ZD_INFO_BIND_DATA:
    at[0] =
        call_address(c->event == ZD_TABLE_EVENT ? duckdb_function_get_bind_data(info)
                                                : duckdb_init_get_bind_data(info));
    break;
  case ZD_INFO_INIT_DATA:
    at[0] = call_address(duckdb_function_get_init_data(info));
    break;
  case ZD_INFO_LOCAL_DATA:
    at[0] = call_address(duckdb_function_get_local_init_data(info));
    break;
  case ZD_INFO_COLUMN_COUNT:
    at[0] = (int64_t)duckdb_init_get_column_count(info);
    break;
  case ZD_INFO_COLUMN_INDEX:
    at[0] = (int64_t)duckdb_init_get_column_index(info, (idx_t)at[2]);
    break;
  case ZD_INFO_MAX_THREADS:
    duckdb_init_set_max_threads(info, (idx_t)at[2]);
    break;
  case ZD_INFO_FUNCTION_NAME:
    duckdb_replacement_scan_set_function_name(info, engine_text(at[2]));
    break;
  default: {
    duckdb_value v = value_out(at[2]);
    if (!v) {
      engine_throw("DuckDB cannot take this value as a parameter");
    }
    duckdb_replacement_scan_add_parameter(info, v);
    duckdb_destroy_value(&v);
  }
  }
}

/* at: call, what, then a record, or a list of states and where to put them. */
static void op_records(int64_t *at) {
  EngineContext *c = context_at(at[0]);
  int64_t what = at[1];
  bool table = c->event == ZD_TABLE_EVENT;
  bool ok = what == ZD_RECORDS_CHUNK    ? c->chunk && !table
            : what == ZD_RECORDS_VECTOR ? c->input != NULL
            : what == ZD_RECORDS_OUTPUT_VECTOR || what == ZD_RECORDS_STORE_VECTOR
                ? c->output != NULL
            : what == ZD_RECORDS_STATES ? (at[2] == 0 || at[2] == 1) && c->states[at[2]]
                                        : c->chunk && table;
  if (!ok) {
    engine_throw("This DuckDB callback does not have these records");
  }
  switch (what) {
  case ZD_RECORDS_CHUNK:
    at[0] = chunk_in(c->chunk);
    break;
  case ZD_RECORDS_VECTOR: {
    idx_t capacity = c->count > duckdb_vector_size() ? c->count : duckdb_vector_size();
    at[0] = vector_new(duckdb_vector_get_column_type(c->input), capacity);
    vector_in(at[0], 0, c->input, 0, c->count);
    break;
  }
  case ZD_RECORDS_OUTPUT_VECTOR: {
    idx_t capacity = (idx_t)at[2];
    capacity = capacity > duckdb_vector_size() ? capacity : duckdb_vector_size();
    at[0] = vector_new(duckdb_vector_get_column_type(c->output), capacity);
    break;
  }
  case ZD_RECORDS_OUTPUT_CHUNK:
    at[0] = chunk_new(c->chunk);
    break;
  case ZD_RECORDS_STORE_VECTOR:
    vector_out(c->output, (idx_t)at[3], at[2], (idx_t)at[3], (idx_t)at[4], 0);
    break;
  case ZD_RECORDS_STORE_CHUNK:
    chunk_out(c->chunk, at[2]);
    break;
  default:
    for (idx_t i = 0; i < c->count; ++i) {
      engine_store_pointer(at[3] + (int64_t)i * ENGINE_POINTER,
                           (uint32_t)aggregate_state(c->states[at[2]][i]).guest);
    }
  }
}
