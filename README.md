# csv

Standalone RFC4180-ish CSV reader, extracted from `db5`. Only dependency is
`arena.c`/`arena.h` (a block-based bump allocator) — no libc extensions, no
external libraries. Meant to be vendored (copy `include/` + `src/` in whole)
into other projects.

## Layout

- `src/arena.c`, `include/arena.h` — bump allocator the reader allocates rows
  and fields through
- `src/csv.c`, `include/csv.h` — the reader: handles quoted fields, embedded
  commas/newlines, escaped `""` quotes, a UTF-8 BOM, and optional per-row
  field-count validation. `CsvRow` is a read-only view (`fields`, `count`);
  the backing storage for a row's fields lives on `CsvReader` and is reused
  across calls to `csv_reader_next_row()`
- `tests/` — unit + integration tests (`tests/test_csv.c` includes a small
  local file-read helper so the tests don't need to vendor anything beyond
  `arena.c`/`arena.h` either)

## Usage

```c
Arena arena;
arena_init(&arena, 1 << 16);

CsvReader reader;
csv_reader_init(&reader, buf, len);        // buf is mutable -- reader
                                            // unescapes quotes in place
csv_reader_enable_field_count_check(&reader); // optional: flag ragged rows

CsvRow row = {0};
CsvRowStatus status;
while ((status = csv_reader_next_row(&reader, &arena, &row)) == CSV_ROW_OK) {
	for (size_t i = 0; i < row.count; i++) {
		CsvField f = row.fields[i];
		// f.ptr, f.len -- not null-terminated, not a copy: points into buf
	}
}

if (status == CSV_ROW_ERROR) {
	// reader.error_kind, reader.error_pos
}
```

`buf` must stay alive and unmodified elsewhere for as long as any `CsvRow`
from it is in use — fields point directly into it.

`row.fields` is only valid until the next `csv_reader_next_row()` call on
that same `reader`: each row reuses the previous row's backing storage, so
`out_row` doesn't need to be re-initialized between calls, but a row's data
must be copied out (or consumed) before advancing to the next one.

## Build

```
make        # build bin/libcsv.a
make test   # build and run tests/*.c against the lib
make clean
```
