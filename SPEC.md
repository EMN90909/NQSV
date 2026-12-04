<!-- SPDX-License-Identifier: Apache-2.0 -->
# NQSV format specification — v0.1.1 draft

## Scope and core
NQSV is a UTF-8 tabular text data format with extension .nqsv. There is no required metadata preamble. Default field separator is ASCII space (runs collapse; outer spaces are ignored); default record separator accepts LF or CRLF. A header is required unless an external schema supplies column names. Names are unique and nonempty. A header-only file is valid; a headerless empty file is valid. Blank records, excess cells and missing first-row cells are invalid. One final terminator is allowed. No embedded CR/LF or configured record separator in cells, even inside quotes.

## External profile
JSON is the reference implementation's profile representation; the payload never contains it. The defaults are:
```json
{"separator":" ","records":"LF","header":true,"columns":null,"inherit":false,"bool01":false,"quotes":false,"nulls":false,"types":{}}
```
Field boundaries may be a single distinct Unicode scalar (except CR, LF, or quote); aliases space/tab are accepted. Records can be LF, CRLF or a different single scalar (except CR or quote). CRLF mode requires CRLF terminators. Use separators that do not collide with the desired unquoted typed tokens; unrepresentable values must be rejected. Headerless files need a nonempty columns array. A supplied schema must match a present header. The types map names to string (default), bool, int or float. No automatic type inference. Unknown options or types are errors.

## Optional conventions
- inherit: a short non-first row copies only the missing trailing columns from the preceding decoded row; no interior gaps; at least one explicit cell is required. First row is complete. Full rows reset the dependency. Writers may periodically emit full rows.
- bool01: declared Boolean columns use 1 and 0 instead of true and false. Other columns retain strings unless explicitly typed.
- quotes: whole fields may be enclosed in double quotes; two adjacent quotes inside represent one quote. Quoted fields are literal strings even in a typed column. An empty string is written as two quotes. With quotes off, quotes are ordinary characters and empty fields cannot be represented. Non-space separators do not collapse.
- nulls: unquoted null is missing; quoted "null" is literal; null and empty overwrite inherited state.
- int: signed decimal, reference implementation accepts only JavaScript safe integers. float: finite decimal with optional exponent, represented by IEEE-754 double; exact decimal arithmetic and arbitrary-width integers are not part of this reference implementation. Use string columns for exact lexical values. Reject invalid typed tokens.

## Validation and conversion
Read header/schema, split records, tokenize fields, validate widths and types, and apply inheritance to the suffix only. No silent guessing. CSV/TSV converters preserve string cell values (not formatting such as quote choice or line endings) or fail. CSV/TSV input has no implicit null, and typed conversion explicitly normalizes numeric spelling. Nulls and strings in typed columns cannot be exported losslessly to CSV/TSV by this implementation. Embedded newlines are invalid NQSV v0.1.

## Optional index (reference sidecar v1)
A .nqsv.idx JSON sidecar records profile, file identity, column names, header checksum, row count, checkpoint interval and blocks. Each block stores zero-based first data-row number, byte start/end offsets, preceding decoded row, count and SHA-256 of the raw bytes. A SHA-256 digest covers the complete index body (integrity, not authentication). Negative zero is represented in snapshots by a reserved object. The reader verifies profile, file identity, header, index and selected block checksums; it restores state then decodes at most K rows. The sidecar must be rebuilt after edits. The reference sidecar is tied to local filesystem identity; copying the payload requires rebuilding the index. Explicit recovery mode ignores timestamp/identity changes only when size matches, and checks the requested block and header against the original sidecar. Reject corrupt blocks; later valid blocks can be read using trusted checkpoint state. This is not protection against a malicious party who can replace both index and payload.

Workers process independent indexed blocks and merge in original order. No sidecar bytes are required in the NQSV payload. Standalone writers may emit a full row every K rows (K configurable); full rows do not detect corruption. Default index interval: 4096.

## Status
Draft v0.1.1, reference API and sidecar syntax may evolve. No claim of general savings or performance superiority. New revisions are licensed under Apache-2.0; earlier CC0-1.0 dedications remain unaffected.

## Native reference implementation (0.1.1)
This implementation currently validates lexical numeric tokens rather than materializing binary64 values. It supports ASCII field/record separators, caller-owned buffers and byte-offset checkpoints. The v1 serialized sidecar, automatic parallel orchestration, and general typed converter are not yet implemented in the native port. The CLI enables quotes explicitly for string conversion. JSON examples describe profiles; native callers pass explicit flags and types.

## Compact NQSV and CSV

```text
id name active country
1 James 1 Kenya
2 John 1
3 Mary 0
4 Jane 1
```

```csv
id,name,active,country
1,James,true,Kenya
2,John,true,Kenya
3,Mary,false,Kenya
4,Jane,true,Kenya
```

```sh
noqeri check examples/compact.nqsv
noqeri check examples/expanded.csv
noqeri nqsv-convert nqsv csv examples/compact.nqsv expanded.csv --bool-column=3
noqeri nqsv-convert csv nqsv expanded.csv compact.nqsv --bool-column=3 --compact
```

Automatic NQSV validation and conversion accept omitted trailing cells after a complete first row. CSV/TSV remain rectangular. The strict `nqsv_check` API remains available. `--bool-column=N` explicitly selects a one-based Boolean column: NQSV uses 1/0 and CSV/TSV use true/false; other values remain lexical strings. `--compact` omits only an unchanged trailing suffix in NQSV output, leaving at least one cell per record. Conversion without the Boolean flag does not infer types. Quoted empty values are explicit, not inherited. Current CLI limits: 1 MiB input, 2 MiB output, 1024 columns, 64 KiB field decoding; multiline CSV is unsupported.
