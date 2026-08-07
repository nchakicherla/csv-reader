#ifndef CSV_H
#define CSV_H

#include <stdbool.h>
#include <stddef.h>

#include "arena.h"

typedef enum {
	CSV_ROW_OK,
	CSV_ROW_EOF,
	CSV_ROW_ERROR,
} CsvRowStatus;

typedef enum {
	CSV_ERROR_NONE,
	CSV_ERROR_UNTERMINATED_QUOTE,
	CSV_ERROR_TRAILING_GARBAGE,
	CSV_ERROR_STRAY_QUOTE,
	CSV_ERROR_FIELD_COUNT_MISMATCH,
} CsvErrorKind;

typedef struct {
	const char *ptr;
	size_t len;
} CsvField;

typedef struct {
	CsvField *fields;
	size_t count;
} CsvRow;

typedef struct {
	const char *buf;
	size_t len;
	size_t pos;
	CsvErrorKind error_kind;
	size_t error_pos;
	bool check_field_count;
	size_t expected_field_count;
	CsvField *row_fields;   /* growable backing storage for the current row, reused across next_row() calls */
	size_t row_capacity;
} CsvReader;

void csv_reader_init(CsvReader *reader, const char *buf, size_t len);
void csv_reader_enable_field_count_check(CsvReader *reader);
CsvRowStatus csv_reader_next_row(CsvReader *reader, Arena *arena, CsvRow *out_row);

#endif // CSV_H
