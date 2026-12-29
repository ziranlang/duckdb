#include "duckdb.h"
#include <zx.h>

static double date_days(double year, double month, double day) {
  if (!(year >= -5877641 && year <= 5881580 && month >= 1 && month <= 12 && day >= 1 &&
        day <= 31 && floor(year) == year && floor(month) == month &&
        floor(day) == day && day <= ziran_days_in_month((int)year, (int)month))) {
    return NAN;
  }
  duckdb_date_struct d = {(int)year, (int)month, (int)day};
  duckdb_date result = duckdb_to_date(d);
  if (!result.days && !(year == 1970 && month == 1 && day == 1)) {
    return NAN;
  }
  return result.days;
}

static double time_micros(double h, double m, double s, double us) {
  if (!(h >= 0 && h <= 24 && m >= 0 && m < 60 && s >= 0 && s < 60 && us >= 0 &&
        us < 1000000 && floor(h) == h && floor(m) == m && floor(s) == s &&
        floor(us) == us && (h < 24 || m + s + us == 0))) {
    return NAN;
  }
  duckdb_time_struct t = {(int)h, (int)m, (int)s, (int)us};
  return duckdb_to_time(t).micros;
}

static double timestamp_days(double micros) {
  if (!(fabs(micros) <= 9007199254740991.0 && floor(micros) == micros)) {
    return NAN;
  }
  duckdb_timestamp t = {(int64_t)micros};
  return duckdb_to_date(duckdb_from_timestamp(t).date).days;
}

static double huge_high(double x) {
  return (double)duckdb_double_to_hugeint(x).upper;
}

static zx_value row_valid(double word, double row) {
  if (!(word >= 0 && word <= 4294967295.0 && floor(word) == word && row >= 0 &&
        row < 32 && floor(row) == row)) {
    return zxv_boolean(false);
  }
  uint64_t mask = (uint64_t)word;
  return zxv_boolean(duckdb_validity_row_is_valid(&mask, (idx_t)row));
}

static void zx_module_init(void) {
  zxv_export("dateDays", zxv_callback(date_days));
  zxv_export("timeMicros", zxv_callback(time_micros));
  zxv_export("timestampDays", zxv_callback(timestamp_days));
  zxv_export("hugeHigh", zxv_callback(huge_high));
  zxv_export("rowValid", zxv_callback(row_valid));
  zxv_type_source(
      "export declare function dateDays(year: number, month: number, day: number): "
      "number;\n"
      "export declare function timeMicros(hour: number, minute: number, second: "
      "number, micros: number): number;\n"
      "export declare function timestampDays(micros: number): number;\n"
      "export declare function hugeHigh(value: number): number;\n"
      "export declare function rowValid(word: number, row: number): boolean;\n");
}
