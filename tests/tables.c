/* Table functions, replacement scans and tasks that run on the program's thread. */
#include "show.h"

static int released;

static void release(void *data) {
  released++;
  free(data);
}

typedef struct {
  int64_t rows, step;
  int starts, locals;
} Range;

typedef struct {
  int64_t next;
  idx_t columns;
  idx_t column[3];
} Cursor;

static void range_bind(duckdb_bind_info info) {
  const char *kind = duckdb_bind_get_extra_info(info);
  duckdb_logical_type big = duckdb_create_logical_type(DUCKDB_TYPE_BIGINT);
  duckdb_logical_type text = duckdb_create_logical_type(DUCKDB_TYPE_VARCHAR);
  duckdb_value rows = duckdb_bind_get_parameter(info, 0);
  duckdb_value step = duckdb_bind_get_named_parameter(info, "step");
  duckdb_value label = duckdb_bind_get_named_parameter(info, "label");
  Range *range = calloc(1, sizeof(Range));
  range->rows = duckdb_get_int64(rows);
  range->step = step ? duckdb_get_int64(step) : 1;
  printf("bind %s with %d parameters, step %d, label %d\n", kind,
         (int)duckdb_bind_get_parameter_count(info), (int)range->step, label != NULL);
  duckdb_bind_add_result_column(info, "i", big);
  duckdb_bind_add_result_column(info, "name", text);
  duckdb_bind_add_result_column(info, "square", big);
  duckdb_bind_set_cardinality(info, (idx_t)range->rows, true);
  duckdb_bind_set_bind_data(info, range, release);
  if (range->rows < 0) {
    duckdb_bind_set_error(info, "a table has no negative rows");
  }
  duckdb_destroy_value(&rows);
  duckdb_destroy_value(&step);
  duckdb_destroy_value(&label);
  duckdb_destroy_logical_type(&big);
  duckdb_destroy_logical_type(&text);
}

static void range_init(duckdb_init_info info) {
  Range *range = duckdb_init_get_bind_data(info);
  Cursor *cursor = calloc(1, sizeof(Cursor));
  range->starts++;
  cursor->columns = duckdb_init_get_column_count(info);
  printf("init %s columns", (char *)duckdb_init_get_extra_info(info));
  for (idx_t i = 0; i < cursor->columns; i++) {
    cursor->column[i] = duckdb_init_get_column_index(info, i);
    printf(" %d", (int)cursor->column[i]);
  }
  printf("\n");
  if (strcmp(duckdb_init_get_extra_info(info), "some")) {
    /* Without projection pushdown the function fills every column. */
    cursor->columns = 3;
    for (idx_t i = 0; i < 3; i++) {
      cursor->column[i] = i;
    }
  }
  duckdb_init_set_max_threads(info, 1);
  duckdb_init_set_init_data(info, cursor, release);
  if (range->rows == 13) {
    duckdb_init_set_error(info, "thirteen rows bring bad luck");
  }
}

static void range_local_init(duckdb_init_info info) {
  Range *range = duckdb_init_get_bind_data(info);
  int *chunks = calloc(1, sizeof(int));
  range->locals++;
  duckdb_init_set_init_data(info, chunks, release);
}

static void range_rows(duckdb_function_info info, duckdb_data_chunk output) {
  Range *range = duckdb_function_get_bind_data(info);
  Cursor *cursor = duckdb_function_get_init_data(info);
  int *chunks = duckdb_function_get_local_init_data(info);
  idx_t rows = 0;
  if (range->rows == 14) {
    duckdb_function_set_error(info, "fourteen rows fail while they are read");
    return;
  }
  while (rows < duckdb_vector_size() && cursor->next < range->rows) {
    int64_t i = cursor->next++ * range->step;
    for (idx_t c = 0; c < cursor->columns; c++) {
      duckdb_vector v = duckdb_data_chunk_get_vector(output, c);
      if (cursor->column[c] == 1) {
        char text[40];
        snprintf(text, sizeof text, "%s %d",
                 (char *)duckdb_function_get_extra_info(info), (int)i);
        duckdb_vector_assign_string_element(v, rows, text);
      } else {
        ((int64_t *)duckdb_vector_get_data(v))[rows] = cursor->column[c] ? i * i : i;
      }
    }
    rows++;
  }
  (*chunks)++;
  if (!rows) {
    printf("read in %d calls, %d init, %d local\n", *chunks, range->starts,
           range->locals);
  }
  duckdb_data_chunk_set_size(output, rows);
}

static duckdb_table_function range_function(const char *name, const char *kind) {
  duckdb_table_function f = duckdb_create_table_function();
  duckdb_logical_type big = duckdb_create_logical_type(DUCKDB_TYPE_BIGINT);
  duckdb_logical_type text = duckdb_create_logical_type(DUCKDB_TYPE_VARCHAR);
  char *extra = malloc(strlen(kind) + 1);
  strcpy(extra, kind);
  duckdb_table_function_set_name(f, name);
  duckdb_table_function_add_parameter(f, big);
  duckdb_table_function_add_named_parameter(f, "step", big);
  duckdb_table_function_add_named_parameter(f, "label", text);
  duckdb_table_function_set_extra_info(f, extra, release);
  duckdb_table_function_set_bind(f, range_bind);
  duckdb_table_function_set_init(f, range_init);
  duckdb_table_function_set_local_init(f, range_local_init);
  duckdb_table_function_set_function(f, range_rows);
  duckdb_destroy_logical_type(&big);
  duckdb_destroy_logical_type(&text);
  return f;
}

static void tables(duckdb_connection con) {
  duckdb_table_function f = range_function("squares", "all");
  CHECK(duckdb_register_table_function(con, f));
  duckdb_destroy_table_function(&f);
  f = range_function("pushed", "some");
  duckdb_table_function_supports_projection_pushdown(f, true);
  CHECK(duckdb_register_table_function(con, f));
  duckdb_destroy_table_function(&f);
  printf("destroyed %d\n", f == NULL);
  show_query(con, "FROM squares(3)");
  show_query(con,
             "SELECT sum(square)::BIGINT, max(name) FROM squares(5000, step := 2)");
  show_query(con, "SELECT square FROM pushed(4, label := 'x', step := 3)");
  show_query(con, "SELECT name, i FROM pushed(2)");
  show_query(con, "SELECT a.i, b.name FROM squares(3) a JOIN pushed(3) b ON a.i = b.i "
                  "ORDER BY a.i");
  show_query(con, "FROM squares(-1)");
  show_query(con, "FROM squares(13)");
  show_query(con, "FROM squares(14)");
  f = duckdb_create_table_function();
  printf("without callbacks %d\n", (int)duckdb_register_table_function(con, f));
  duckdb_destroy_table_function(&f);
}

/* Read missing tables that are named like numbers from range(). */
static void replace(duckdb_replacement_scan_info info, const char *name, void *data) {
  char *end = NULL;
  long rows = strtol(name, &end, 10);
  if (!strcmp(name, "forbidden")) {
    duckdb_replacement_scan_set_error(info, "this name is forbidden");
  } else if (end != name && !*end) {
    duckdb_value count = duckdb_create_int64(rows + *(int *)data);
    duckdb_replacement_scan_set_function_name(info, "range");
    duckdb_replacement_scan_add_parameter(info, count);
    duckdb_destroy_value(&count);
  }
}

static void replacements(duckdb_database db, duckdb_connection con) {
  int *extra = malloc(sizeof(int));
  *extra = 1;
  duckdb_add_replacement_scan(db, replace, extra, release);
  show_query(con, "SELECT * FROM \"3\"");
  show_query(con, "FROM forbidden");
  duckdb_result r;
  printf("other names %d", (int)duckdb_query(con, "FROM something_else", &r));
  printf(": %.60s\n", duckdb_result_error(&r));
  duckdb_destroy_result(&r);
}

/* ---- tasks ---- */

static duckdb_task_state running;

static void stop_bind(duckdb_bind_info info) {
  duckdb_logical_type integer = duckdb_create_logical_type(DUCKDB_TYPE_INTEGER);
  duckdb_bind_add_result_column(info, "x", integer);
  duckdb_destroy_logical_type(&integer);
}

static void stop_init(duckdb_init_info info) {
  duckdb_init_set_init_data(info, calloc(1, sizeof(int)), free);
}

/* One row. The call that finds the end also stops the task loop. */
static void stop_rows(duckdb_function_info info, duckdb_data_chunk output) {
  int *done = duckdb_function_get_init_data(info);
  if (*done) {
    duckdb_finish_execution(running);
  } else {
    ((int32_t *)duckdb_vector_get_data(duckdb_data_chunk_get_vector(output, 0)))[0] = 9;
  }
  duckdb_data_chunk_set_size(output, !*done);
  *done = 1;
}

/* Finish a query that only runs in the tasks of this thread. */
static void tasks(duckdb_database db, duckdb_connection con) {
  duckdb_table_function f = duckdb_create_table_function();
  duckdb_table_function_set_name(f, "stop_tasks");
  duckdb_table_function_set_bind(f, stop_bind);
  duckdb_table_function_set_init(f, stop_init);
  duckdb_table_function_set_function(f, stop_rows);
  CHECK(duckdb_register_table_function(con, f));
  duckdb_destroy_table_function(&f);
  duckdb_execute_tasks(db, 10); /* There is nothing to do yet. */
  for (int way = 0; way < 3; way++) {
    duckdb_prepared_statement s = NULL;
    duckdb_pending_result p = NULL;
    duckdb_result r;
    running = duckdb_create_task_state(db);
    printf("way %d finished %d", way, duckdb_task_state_is_finished(running));
    CHECK(duckdb_prepare(con, "SELECT sum(x)::INTEGER AS s FROM stop_tasks()", &s));
    CHECK(duckdb_pending_prepared(s, &p));
    if (way == 0) {
      duckdb_execute_tasks_state(running);
    } else if (way == 1) {
      idx_t count = 0;
      for (int i = 0; i < 100 && !duckdb_task_state_is_finished(running); i++) {
        count += duckdb_execute_n_tasks_state(running, 1);
      }
      printf(" ran %d", count > 0);
    } else {
      duckdb_execute_tasks(db, 100);
    }
    printf(" then %d\n", duckdb_task_state_is_finished(running));
    CHECK(duckdb_execute_pending(p, &r));
    show_result(&r);
    duckdb_destroy_pending(&p);
    duckdb_destroy_prepare(&s);
    duckdb_destroy_task_state(running);
  }
}

int main(void) {
  duckdb_database db = NULL;
  duckdb_connection con = NULL;
  CHECK(duckdb_open(NULL, &db));
  CHECK(duckdb_connect(db, &con));
  CHECK(duckdb_query(con, "SET threads = 1", NULL));
  tables(con);
  replacements(db, con);
  tasks(db, con);
  printf("released before close %d\n", released);
  duckdb_disconnect(&con);
  duckdb_close(&db);
  printf("released %d\n", released);
  return 0;
}
