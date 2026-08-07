#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "csv.h"
#include "arena.h"

/* Standalone stand-in for the file.h this suite used inside db5 -- kept local
 * so this module's only real dependency stays arena.c/.h. */
static char *read_file_into_arena(Arena *arena, const char *path, size_t *out_len) {
	FILE *fp = fopen(path, "rb");
	if (!fp) {
		return NULL;
	}

	fseek(fp, 0, SEEK_END);
	long size = ftell(fp);
	fseek(fp, 0, SEEK_SET);

	char *buf = arena_alloc(arena, (size_t)size + 1);
	fread(buf, 1, (size_t)size, fp);
	buf[size] = '\0';
	fclose(fp);

	if (out_len) {
		*out_len = (size_t)size;
	}
	return buf;
}

static void test_init_sets_fields(void) {
	CsvReader reader;
	csv_reader_init(&reader, "a,b,c", 5);

	assert(reader.buf != NULL);
	assert(reader.len == 5);
	assert(reader.pos == 0);

	printf("[PASS] test_init_sets_fields\n");
}

static void test_next_row_wide_row_grows_backing_storage(void) {
	Arena arena;
	arena_init(&arena, 256);

	/* 10 fields forces the reader's row storage (starts at capacity 8) to grow past its initial size. */
	const char *data = "a,b,c,d,e,f,g,h,i,j";
	CsvReader reader;
	csv_reader_init(&reader, data, strlen(data));

	CsvRow row = {0};
	assert(csv_reader_next_row(&reader, &arena, &row) == CSV_ROW_OK);
	assert(row.count == 10);

	const char *values[] = {"a", "b", "c", "d", "e", "f", "g", "h", "i", "j"};
	for (int i = 0; i < 10; i++) {
		assert(row.fields[i].len == 1);
		assert(row.fields[i].ptr[0] == values[i][0]);
	}

	arena_destroy(&arena);
	printf("[PASS] test_next_row_wide_row_grows_backing_storage\n");
}

static void test_next_row_reuses_backing_storage_across_rows(void) {
	Arena arena;
	arena_init(&arena, 256);

	const char *data = "a,b,c\nd,e,f\n";
	CsvReader reader;
	csv_reader_init(&reader, data, strlen(data));

	CsvRow row = {0};
	assert(csv_reader_next_row(&reader, &arena, &row) == CSV_ROW_OK);
	assert(row.count == 3);
	assert(memcmp(row.fields[0].ptr, "a", 1) == 0);

	/* second row reuses the same reader-owned backing storage as the first */
	assert(csv_reader_next_row(&reader, &arena, &row) == CSV_ROW_OK);
	assert(row.count == 3);
	assert(memcmp(row.fields[0].ptr, "d", 1) == 0);
	assert(memcmp(row.fields[2].ptr, "f", 1) == 0);

	arena_destroy(&arena);
	printf("[PASS] test_next_row_reuses_backing_storage_across_rows\n");
}

static void test_next_row_splits_unquoted_fields(void) {
	Arena arena;
	arena_init(&arena, 256);

	CsvReader reader;
	csv_reader_init(&reader, "a,bb,ccc", 8);

	CsvRow row = {0};
	CsvRowStatus status = csv_reader_next_row(&reader, &arena, &row);

	assert(status == CSV_ROW_OK);
	assert(row.count == 3);
	assert(row.fields[0].len == 1 && memcmp(row.fields[0].ptr, "a", 1) == 0);
	assert(row.fields[1].len == 2 && memcmp(row.fields[1].ptr, "bb", 2) == 0);
	assert(row.fields[2].len == 3 && memcmp(row.fields[2].ptr, "ccc", 3) == 0);

	status = csv_reader_next_row(&reader, &arena, &row);
	assert(status == CSV_ROW_EOF);

	arena_destroy(&arena);
	printf("[PASS] test_next_row_splits_unquoted_fields\n");
}

static void test_next_row_empty_buffer_is_eof(void) {
	Arena arena;
	arena_init(&arena, 256);

	CsvReader reader;
	csv_reader_init(&reader, "", 0);

	CsvRow row = {0};
	assert(csv_reader_next_row(&reader, &arena, &row) == CSV_ROW_EOF);

	arena_destroy(&arena);
	printf("[PASS] test_next_row_empty_buffer_is_eof\n");
}

static void test_next_row_trailing_comma_yields_empty_field(void) {
	Arena arena;
	arena_init(&arena, 256);

	CsvReader reader;
	csv_reader_init(&reader, "a,b,", 4);

	CsvRow row = {0};
	CsvRowStatus status = csv_reader_next_row(&reader, &arena, &row);

	assert(status == CSV_ROW_OK);
	assert(row.count == 3);
	assert(row.fields[2].len == 0); /* trailing comma -> empty final field */

	arena_destroy(&arena);
	printf("[PASS] test_next_row_trailing_comma_yields_empty_field\n");
}

static void test_next_row_handles_lf_terminated_rows(void) {
	Arena arena;
	arena_init(&arena, 256);

	const char *data = "a,b\nc,d\n";
	CsvReader reader;
	csv_reader_init(&reader, data, strlen(data));

	CsvRow row = {0};

	assert(csv_reader_next_row(&reader, &arena, &row) == CSV_ROW_OK);
	assert(row.count == 2 && memcmp(row.fields[0].ptr, "a", 1) == 0 && memcmp(row.fields[1].ptr, "b", 1) == 0);

	assert(csv_reader_next_row(&reader, &arena, &row) == CSV_ROW_OK);
	assert(row.count == 2 && memcmp(row.fields[0].ptr, "c", 1) == 0 && memcmp(row.fields[1].ptr, "d", 1) == 0);

	assert(csv_reader_next_row(&reader, &arena, &row) == CSV_ROW_EOF);

	arena_destroy(&arena);
	printf("[PASS] test_next_row_handles_lf_terminated_rows\n");
}

static void test_next_row_handles_crlf_terminated_rows(void) {
	Arena arena;
	arena_init(&arena, 256);

	const char *data = "a,b\r\nc,d\r\n";
	CsvReader reader;
	csv_reader_init(&reader, data, strlen(data));

	CsvRow row = {0};

	assert(csv_reader_next_row(&reader, &arena, &row) == CSV_ROW_OK);
	assert(row.count == 2);
	assert(row.fields[1].len == 1 && memcmp(row.fields[1].ptr, "b", 1) == 0); /* not "b\r" */

	assert(csv_reader_next_row(&reader, &arena, &row) == CSV_ROW_OK);
	assert(row.count == 2);

	assert(csv_reader_next_row(&reader, &arena, &row) == CSV_ROW_EOF);

	arena_destroy(&arena);
	printf("[PASS] test_next_row_handles_crlf_terminated_rows\n");
}

static void test_next_row_last_row_without_trailing_newline(void) {
	Arena arena;
	arena_init(&arena, 256);

	const char *data = "a,b\nc,d";
	CsvReader reader;
	csv_reader_init(&reader, data, strlen(data));

	CsvRow row = {0};

	assert(csv_reader_next_row(&reader, &arena, &row) == CSV_ROW_OK);
	assert(row.count == 2);

	assert(csv_reader_next_row(&reader, &arena, &row) == CSV_ROW_OK);
	assert(row.count == 2 && memcmp(row.fields[0].ptr, "c", 1) == 0 && memcmp(row.fields[1].ptr, "d", 1) == 0);

	assert(csv_reader_next_row(&reader, &arena, &row) == CSV_ROW_EOF);

	arena_destroy(&arena);
	printf("[PASS] test_next_row_last_row_without_trailing_newline\n");
}

static void test_next_row_blank_line_yields_single_empty_field(void) {
	Arena arena;
	arena_init(&arena, 256);

	const char *data = "a,b\n\nc,d\n";
	CsvReader reader;
	csv_reader_init(&reader, data, strlen(data));

	CsvRow row = {0};

	csv_reader_next_row(&reader, &arena, &row); /* consumes "a,b" */

	assert(csv_reader_next_row(&reader, &arena, &row) == CSV_ROW_OK);
	assert(row.count == 1 && row.fields[0].len == 0); /* blank line -> one empty field */

	assert(csv_reader_next_row(&reader, &arena, &row) == CSV_ROW_OK);
	assert(row.count == 2);

	arena_destroy(&arena);
	printf("[PASS] test_next_row_blank_line_yields_single_empty_field\n");
}

static void test_next_row_quoted_field_with_comma(void) {
	Arena arena;
	arena_init(&arena, 256);

	const char *data = "a,\"b,c\",d\n";
	CsvReader reader;
	csv_reader_init(&reader, data, strlen(data));

	CsvRow row = {0};
	assert(csv_reader_next_row(&reader, &arena, &row) == CSV_ROW_OK);
	assert(row.count == 3);
	assert(row.fields[0].len == 1 && memcmp(row.fields[0].ptr, "a", 1) == 0);
	assert(row.fields[1].len == 3 && memcmp(row.fields[1].ptr, "b,c", 3) == 0);
	assert(row.fields[2].len == 1 && memcmp(row.fields[2].ptr, "d", 1) == 0);

	arena_destroy(&arena);
	printf("[PASS] test_next_row_quoted_field_with_comma\n");
}

static void test_next_row_quoted_field_with_embedded_newline(void) {
	Arena arena;
	arena_init(&arena, 256);

	const char *data = "a,\"b\nc\",d\n";
	CsvReader reader;
	csv_reader_init(&reader, data, strlen(data));

	CsvRow row = {0};
	assert(csv_reader_next_row(&reader, &arena, &row) == CSV_ROW_OK);
	assert(row.count == 3);
	assert(row.fields[1].len == 3 && memcmp(row.fields[1].ptr, "b\nc", 3) == 0);
	assert(row.fields[2].len == 1 && memcmp(row.fields[2].ptr, "d", 1) == 0);

	assert(csv_reader_next_row(&reader, &arena, &row) == CSV_ROW_EOF); /* embedded \n didn't end the row early */

	arena_destroy(&arena);
	printf("[PASS] test_next_row_quoted_field_with_embedded_newline\n");
}

static void test_next_row_empty_quoted_field(void) {
	Arena arena;
	arena_init(&arena, 256);

	const char *data = "a,\"\",b\n";
	CsvReader reader;
	csv_reader_init(&reader, data, strlen(data));

	CsvRow row = {0};
	assert(csv_reader_next_row(&reader, &arena, &row) == CSV_ROW_OK);
	assert(row.count == 3);
	assert(row.fields[1].len == 0);

	arena_destroy(&arena);
	printf("[PASS] test_next_row_empty_quoted_field\n");
}

static void test_next_row_quoted_field_with_escaped_quotes(void) {
	Arena arena;
	arena_init(&arena, 256);

	char data[] = "a,\"say \"\"hi\"\" there\",b\n";
	CsvReader reader;
	csv_reader_init(&reader, data, strlen(data));

	CsvRow row = {0};
	assert(csv_reader_next_row(&reader, &arena, &row) == CSV_ROW_OK);
	assert(row.count == 3);
	assert(row.fields[1].len == 14);
	assert(memcmp(row.fields[1].ptr, "say \"hi\" there", 14) == 0);

	arena_destroy(&arena);
	printf("[PASS] test_next_row_quoted_field_with_escaped_quotes\n");
}

static void test_next_row_field_is_single_escaped_quote(void) {
	Arena arena;
	arena_init(&arena, 256);

	char data[] = "a,\"\"\"\",b\n"; /* field content is just one literal " */
	CsvReader reader;
	csv_reader_init(&reader, data, strlen(data));

	CsvRow row = {0};
	assert(csv_reader_next_row(&reader, &arena, &row) == CSV_ROW_OK);
	assert(row.count == 3);
	assert(row.fields[1].len == 1);
	assert(row.fields[1].ptr[0] == '"');

	arena_destroy(&arena);
	printf("[PASS] test_next_row_field_is_single_escaped_quote\n");
}

static void test_next_row_unterminated_quote_returns_error(void) {
	Arena arena;
	arena_init(&arena, 256);

	char data[] = "a,\"bc"; /* opening quote is at index 2, opens a quote, never closes, hits EOF */
	CsvReader reader;
	csv_reader_init(&reader, data, strlen(data));

	CsvRow row = {0};
	assert(csv_reader_next_row(&reader, &arena, &row) == CSV_ROW_ERROR);
	assert(reader.error_kind == CSV_ERROR_UNTERMINATED_QUOTE);
	assert(reader.error_pos == 2);

	arena_destroy(&arena);
	printf("[PASS] test_next_row_unterminated_quote_returns_error\n");
}

static void test_next_row_trailing_garbage_after_quote_returns_error(void) {
	Arena arena;
	arena_init(&arena, 256);

	char data[] = "a,\"bc\"def,x\n"; /* closing quote at index 5, garbage 'd' at index 6 */
	CsvReader reader;
	csv_reader_init(&reader, data, strlen(data));

	CsvRow row = {0};
	assert(csv_reader_next_row(&reader, &arena, &row) == CSV_ROW_ERROR);
	assert(reader.error_kind == CSV_ERROR_TRAILING_GARBAGE);
	assert(reader.error_pos == 6);

	arena_destroy(&arena);
	printf("[PASS] test_next_row_trailing_garbage_after_quote_returns_error\n");
}

static void test_next_row_stray_quote_in_unquoted_field_returns_error(void) {
	Arena arena;
	arena_init(&arena, 256);

	char data[] = "a,b\"c,d\n"; /* stray quote at index 3 */
	CsvReader reader;
	csv_reader_init(&reader, data, strlen(data));

	CsvRow row = {0};
	assert(csv_reader_next_row(&reader, &arena, &row) == CSV_ROW_ERROR);
	assert(reader.error_kind == CSV_ERROR_STRAY_QUOTE);
	assert(reader.error_pos == 3);

	arena_destroy(&arena);
	printf("[PASS] test_next_row_stray_quote_in_unquoted_field_returns_error\n");
}

static void test_next_row_error_does_not_advance_reader_pos(void) {
	Arena arena;
	arena_init(&arena, 256);

	char data[] = "a,\"bc";
	CsvReader reader;
	csv_reader_init(&reader, data, strlen(data));

	size_t pos_before = reader.pos;
	CsvRow row = {0};
	assert(csv_reader_next_row(&reader, &arena, &row) == CSV_ROW_ERROR);
	assert(reader.pos == pos_before);

	arena_destroy(&arena);
	printf("[PASS] test_next_row_error_does_not_advance_reader_pos\n");
}

static void test_reader_strips_utf8_bom(void) {
	Arena arena;
	arena_init(&arena, 256);

	char data[] = "\xEF\xBB\xBF" "a,b\n"; /* separate literals so \xBF doesn't greedily absorb 'a' as a hex digit */
	CsvReader reader;
	csv_reader_init(&reader, data, strlen(data));

	CsvRow row = {0};
	assert(csv_reader_next_row(&reader, &arena, &row) == CSV_ROW_OK);
	assert(row.count == 2);
	assert(row.fields[0].len == 1 && memcmp(row.fields[0].ptr, "a", 1) == 0);

	arena_destroy(&arena);
	printf("[PASS] test_reader_strips_utf8_bom\n");
}

static void test_field_count_check_disabled_by_default_allows_ragged_rows(void) {
	Arena arena;
	arena_init(&arena, 256);

	const char *data = "a,b,c\nd,e\n";
	CsvReader reader;
	csv_reader_init(&reader, data, strlen(data));

	CsvRow row = {0};
	assert(csv_reader_next_row(&reader, &arena, &row) == CSV_ROW_OK);
	assert(row.count == 3);

	assert(csv_reader_next_row(&reader, &arena, &row) == CSV_ROW_OK); /* ragged row allowed */
	assert(row.count == 2);

	arena_destroy(&arena);
	printf("[PASS] test_field_count_check_disabled_by_default_allows_ragged_rows\n");
}

static void test_field_count_check_enabled_flags_mismatch(void) {
	Arena arena;
	arena_init(&arena, 256);

	const char *data = "a,b,c\nd,e\n";
	CsvReader reader;
	csv_reader_init(&reader, data, strlen(data));
	csv_reader_enable_field_count_check(&reader);

	CsvRow row = {0};
	assert(csv_reader_next_row(&reader, &arena, &row) == CSV_ROW_OK);
	assert(row.count == 3); /* establishes expected_field_count = 3 */

	assert(csv_reader_next_row(&reader, &arena, &row) == CSV_ROW_ERROR);
	assert(reader.error_kind == CSV_ERROR_FIELD_COUNT_MISMATCH);

	arena_destroy(&arena);
	printf("[PASS] test_field_count_check_enabled_flags_mismatch\n");
}

static void test_field_count_check_enabled_passes_consistent_rows(void) {
	Arena arena;
	arena_init(&arena, 256);

	const char *data = "a,b\nc,d\ne,f\n";
	CsvReader reader;
	csv_reader_init(&reader, data, strlen(data));
	csv_reader_enable_field_count_check(&reader);

	CsvRow row = {0};
	assert(csv_reader_next_row(&reader, &arena, &row) == CSV_ROW_OK);
	assert(csv_reader_next_row(&reader, &arena, &row) == CSV_ROW_OK);
	assert(csv_reader_next_row(&reader, &arena, &row) == CSV_ROW_OK);
	assert(csv_reader_next_row(&reader, &arena, &row) == CSV_ROW_EOF);

	arena_destroy(&arena);
	printf("[PASS] test_field_count_check_enabled_passes_consistent_rows\n");
}

static void test_large_dataset_parses_cleanly(void) {
	Arena arena;
	arena_init(&arena, 1 << 16);

	size_t len = 0;
	char *buf = read_file_into_arena(&arena, "resources/large_test_dataset.csv", &len);
	assert(buf != NULL);

	CsvReader reader;
	csv_reader_init(&reader, buf, len);
	csv_reader_enable_field_count_check(&reader);

	CsvRow row = {0};
	size_t row_count = 0;
	CsvRowStatus status;

	while ((status = csv_reader_next_row(&reader, &arena, &row)) == CSV_ROW_OK) {
		row_count++;
	}

	assert(status == CSV_ROW_EOF); /* no CSV_ROW_ERROR anywhere, including no ragged rows */
	assert(row_count == 851); /* header + 850 data rows */

	arena_destroy(&arena);
	printf("[PASS] test_large_dataset_parses_cleanly\n");
}

static void test_read_file_and_parse_csv_end_to_end(void) {
	const char *path = "test_csv_integration_tmp.csv";
	const char *content =
		"name,age,city\n"
		"Alice,30,\"New York\"\n"
		"Bob,25,\"Boston, MA\"\n";

	FILE *fp = fopen(path, "wb");
	assert(fp != NULL);
	assert(fwrite(content, 1, strlen(content), fp) == strlen(content));
	fclose(fp);

	Arena arena;
	arena_init(&arena, 256);

	size_t len = 0;
	char *buf = read_file_into_arena(&arena, path, &len);
	assert(buf != NULL);

	CsvReader reader;
	csv_reader_init(&reader, buf, len);

	CsvRow row = {0};

	/* header row */
	assert(csv_reader_next_row(&reader, &arena, &row) == CSV_ROW_OK);
	assert(row.count == 3);
	assert(memcmp(row.fields[0].ptr, "name", 4) == 0);
	assert(memcmp(row.fields[1].ptr, "age", 3) == 0);
	assert(memcmp(row.fields[2].ptr, "city", 4) == 0);

	/* Alice row */
	assert(csv_reader_next_row(&reader, &arena, &row) == CSV_ROW_OK);
	assert(row.count == 3);
	assert(memcmp(row.fields[0].ptr, "Alice", 5) == 0);
	assert(row.fields[2].len == 8 && memcmp(row.fields[2].ptr, "New York", 8) == 0);

	/* Bob row -- quoted field containing a comma, proving the whole pipeline
	 * (file bytes -> arena buffer -> tokenizer) handles it end-to-end */
	assert(csv_reader_next_row(&reader, &arena, &row) == CSV_ROW_OK);
	assert(row.count == 3);
	assert(memcmp(row.fields[0].ptr, "Bob", 3) == 0);
	assert(row.fields[2].len == 10 && memcmp(row.fields[2].ptr, "Boston, MA", 10) == 0);

	assert(csv_reader_next_row(&reader, &arena, &row) == CSV_ROW_EOF);

	arena_destroy(&arena);
	remove(path);

	printf("[PASS] test_read_file_and_parse_csv_end_to_end\n");
}

int main(void) {
	test_init_sets_fields();
	test_next_row_wide_row_grows_backing_storage();
	test_next_row_reuses_backing_storage_across_rows();
	test_next_row_splits_unquoted_fields();
	test_next_row_empty_buffer_is_eof();
	test_next_row_trailing_comma_yields_empty_field();
	test_next_row_handles_lf_terminated_rows();
	test_next_row_handles_crlf_terminated_rows();
	test_next_row_last_row_without_trailing_newline();
	test_next_row_blank_line_yields_single_empty_field();
	test_next_row_quoted_field_with_comma();
	test_next_row_quoted_field_with_embedded_newline();
	test_next_row_empty_quoted_field();
	test_next_row_quoted_field_with_escaped_quotes();
	test_next_row_field_is_single_escaped_quote();
	test_next_row_unterminated_quote_returns_error();
	test_next_row_trailing_garbage_after_quote_returns_error();
	test_next_row_stray_quote_in_unquoted_field_returns_error();
	test_next_row_error_does_not_advance_reader_pos();
	test_reader_strips_utf8_bom();
	test_field_count_check_disabled_by_default_allows_ragged_rows();
	test_field_count_check_enabled_flags_mismatch();
	test_field_count_check_enabled_passes_consistent_rows();
	test_large_dataset_parses_cleanly();
	test_read_file_and_parse_csv_end_to_end();
	printf("all tests passed\n");
	return 0;
}
