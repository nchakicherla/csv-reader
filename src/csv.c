#include "csv.h"

#include <string.h>

static void csv_reader_push_field(Arena *arena, CsvReader *reader, size_t count, const char *ptr, size_t len) {
	if (count == reader->row_capacity) {
		size_t new_capacity = reader->row_capacity == 0 ? 8 : reader->row_capacity * 2;
		reader->row_fields = arena_realloc(arena, reader->row_fields,
			reader->row_capacity * sizeof(CsvField), new_capacity * sizeof(CsvField));
		reader->row_capacity = new_capacity;
	}
	reader->row_fields[count].ptr = ptr;
	reader->row_fields[count].len = len;
}

void csv_reader_init(CsvReader *reader, const char *buf, size_t len) {
	static const unsigned char bom[3] = {0xEF, 0xBB, 0xBF};

	if (len >= 3 && memcmp(buf, bom, 3) == 0) {
		buf += 3;
		len -= 3;
	}

	reader->buf = buf;
	reader->len = len;
	reader->pos = 0;
	reader->error_kind = CSV_ERROR_NONE;
	reader->error_pos = 0;
	reader->check_field_count = false;
	reader->expected_field_count = 0;
	reader->row_fields = NULL;
	reader->row_capacity = 0;
}

void csv_reader_enable_field_count_check(CsvReader *reader) {
	reader->check_field_count = true;
	reader->expected_field_count = 0;
}

CsvRowStatus csv_reader_next_row(CsvReader *reader, Arena *arena, CsvRow *out_row) {
	if (reader->pos >= reader->len) {
		return CSV_ROW_EOF;
	}

	size_t count = 0;
	reader->error_kind = CSV_ERROR_NONE;

	char *buf = (char *)reader->buf;
	size_t len = reader->len;
	size_t i = reader->pos;

	for (;;) {
		size_t field_start;
		size_t field_len;

		if (i < len && buf[i] == '"') {
			size_t quote_start = i;
			i++; /* consume opening quote */
			size_t content_start = i;
			size_t write = i;

			while (i < len) {
				if (buf[i] == '"') {
					if (i + 1 < len && buf[i + 1] == '"') {
						buf[write] = '"'; /* escaped quote -> literal " */
						write++;
						i += 2;
					} else {
						break; /* real closing quote */
					}
				} else {
					if (write != i) {
						buf[write] = buf[i];
					}
					write++;
					i++;
				}
			}

			if (i >= len) {
				reader->error_kind = CSV_ERROR_UNTERMINATED_QUOTE;
				reader->error_pos = quote_start;
				return CSV_ROW_ERROR; /* ran out of buffer while still inside quotes */
			}

			field_start = content_start;
			field_len = write - content_start;
			i++; /* consume closing quote (loop only breaks when buf[i] == '"') */

			if (i < len && buf[i] != ',' && buf[i] != '\r' && buf[i] != '\n') {
				reader->error_kind = CSV_ERROR_TRAILING_GARBAGE;
				reader->error_pos = i;
				return CSV_ROW_ERROR; /* trailing garbage between closing quote and delimiter */
			}
		} else {
			field_start = i;
			while (i < len && buf[i] != ',' && buf[i] != '\r' && buf[i] != '\n' && buf[i] != '"') {
				i++;
			}

			if (i < len && buf[i] == '"') {
				reader->error_kind = CSV_ERROR_STRAY_QUOTE;
				reader->error_pos = i;
				return CSV_ROW_ERROR; /* stray quote inside an unquoted field */
			}

			field_len = i - field_start;
		}

		csv_reader_push_field(arena, reader, count, buf + field_start, field_len);
		count++;

		if (i < len && buf[i] == ',') {
			i++;
			continue;
		}

		break;
	}

	if (i < len && buf[i] == '\r') {
		i++;
	}
	if (i < len && buf[i] == '\n') {
		i++;
	}

	if (reader->check_field_count) {
		if (reader->expected_field_count == 0) {
			reader->expected_field_count = count;
		} else if (count != reader->expected_field_count) {
			reader->error_kind = CSV_ERROR_FIELD_COUNT_MISMATCH;
			reader->error_pos = reader->pos; /* start of this row -- pos not yet advanced */
			return CSV_ROW_ERROR;
		}
	}

	out_row->fields = reader->row_fields;
	out_row->count = count;
	reader->pos = i;
	return CSV_ROW_OK;
}
