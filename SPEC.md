<!-- SPDX-License-Identifier: CC0-1.0 -->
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
Draft v0.1.1, reference API and sidecar syntax may evolve. No claim of general savings or performance superiority. This specification is dedicated under CC0-1.0.

## Native reference implementation (0.1.1)
This implementation currently validates lexical numeric tokens rather than materializing binary64 values. It supports ASCII field/record separators, caller-owned buffers and byte-offset checkpoints. The v1 serialized sidecar, automatic parallel orchestration, and general typed converter are not yet implemented in the native port. The CLI enables quotes explicitly for string conversion. JSON examples describe profiles; native callers pass explicit flags and types.

## NQSVB002 & NQSVBE01 binary containers
- **NQSVB001 (legacy compatibility)**: 8-byte magic `"NQSVB001"`, JSON schema length, fixed-width per-column frames. Preserved cleanly for backward compatibility.
- **NQSVB002 (optimized block binary)**: 8-byte magic `"NQSVB002"` + section headers for binary schema/stats, dictionary table, block index, and adaptive column blocks.
- **NQSVBE01 (extreme compression inside NQNX G1 container)**: Wraps schema (`0x200`), string/prefix dictionaries (`0x201`), Anchor block & column min/max/null index (`0x202`), adaptive encoded payload (`0x203`), and SHA-256 + FNV-1a-64 integrity (`0x204`) inside the 64-byte NQNX G1 container (`schema_id = 0x4E515345` `"NQSE"`).
- **14 Adaptive Lossless Per-Column Encodings** (automatically selected per column per block by minimum output bytes): Raw (`0`), Constant (`1`), Arithmetic Sequence (`2`), RLE (`3`), Adaptive Bitpack (`4`), ZigZag Bitpack (`5`), Delta Bitpack (`6`), Delta-of-Delta Bitpack (`7`), Dictionary Bitpack (`8`), Prefix String (`9`), Lossless Float XOR / Byte-Stream Split (`10`), Sparse Index (`11`), Natural-Language Zstandard/Brotli (`12`), Template Row (`13`).
- **Runtime Integration**: Leash bounded decoder arena (`nqsvbe_arena_t`), Swarm persistent pthread worker pool (`nqsvbe_pool_t`), Etch specialized bit-width unpackers, Anchor block/row range & column-pruning decoder (`nqsvbe_decode_range`), Core Compute HW detection, and direct zero-intermediate buffer output into NANAA (`nqsvbe_decode_columns`, `nqsvbe_extract_tensor_f32`).

