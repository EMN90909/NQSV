# Noqeri NQSV v0.1.1

A native Noqeri implementation of a minimal UTF-8 tabular format. All core modules and conversion/validation algorithms are .noqeri. Python, Rust and POSIX C bindings are thin process adapters.

Use the compiler at [EMN90909/Noqeri](https://github.com/EMN90909/Noqeri).

```sh
noqeri check tests/conformance.noqeri
noqeri run tests/conformance.noqeri -O0
noqeri nqsv-check examples/basic.nqsv
noqeri nqsv-convert nqsv csv examples/basic.nqsv basic.csv
noqeri nqsv-convert csv nqsv basic.csv roundtrip.nqsv
```

The test program prints 0 on success. Native callers supply byte slices, capacities and profile flags; negative results indicate errors. The CLI enables quotes and uses string columns for conversion. Numeric tokens are validated lexically, not materialized as binary64. Current native conversion rejects multiline fields, incomplete first rows, ragged CSV/TSV and capacity overflow. The index provides byte offsets; callers own previous-row spans. Serialized sidecars, automatic parallel orchestration and the full typed conversion CLI remain unimplemented in the native port. SHA-256 requires the compiler crypto ABI. See SPEC.md.

Source, bindings and new specification revisions: Apache-2.0 (LICENSE). Prior 0BSD source and CC0 specification grants remain available in LICENSE-0BSD and LICENSE-SPEC.

The native extended profile is synchronized with the compiler library. `nqsv_check_auto` selects an exact unquoted initial `@schema` directive; the legacy `nqsv_check` API is unchanged. Extended float schemas, packed files and typed conversion are not supported by this native CLI. Run `python3 benchmarks/cli.py /path/to/noqeri` for measured end-to-end validation latency and throughput.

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

## Parser performance
The ASCII fast path validates the header once and counts data-row fields without allocating field arrays per row or decoding values. Quotes, non-ASCII and CR trigger the reference parser. Use `python3 benchmarks/batch.py /path/to/noqeri benchmarks/batch.noqeri` to compare equivalent AOT builds on 327,660 rows (1.25 MiB of repeated scans); the harness verifies the row count and reports five-run median throughput and executable size.

Compact conversion with `--bool-column=N` always retains the explicitly selected Boolean column; suffix compression begins after it.

## Native accelerated validator (experimental)
Build a statically linked LLVM/Clang host executable with `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang++ -DNOQERI_ROOT=/path/to/Noqeri && cmake --build build`. Run `build/nqsv check examples/compact.nqsv`. It uses a read-only memory mapping and Noqeri Compute worker pool, with runtime AVX2, AVX512BW, AArch64 NEON and scalar dispatch. Ordinary NQSV/CSV/TSV validation is disk/virtual-address-space bound rather than limited to 1 MiB; typed extended schemas and conversion still require the existing compiler reference CLI. Native field views borrow immutable input; escaped fields require decoding. The native host ABI is C++ and is not Leash-verified. The separate pure Noqeri benchmark targets compiler LLVM AOT, Etch and Loom static linkage. No concurrent modification/truncation of a mapped file is supported.

## Native typed decoding and comparative benchmarks
The native host supports typed strings, bool, fixed-width integers, finite floating-point values, nullable fields, dictionary lookups, inheritance, defaults, deltas and block resets. `nqsv convert` materializes ordinary rows on Compute workers in bounded batches, resolves inherited suffixes in order, and publishes only successful output. Typed CSV/TSV output rejects nulls and embedded line breaks; typed-to-NQSV conversion is unsupported. The stateful typed decoder is sequential. `nqsv checksum FILE [--serial]` decodes all cells and reports row count and total field bytes. Compare identical ASCII workloads via `benchmarks/compare/compare.py`; Rust csv, Arrow CSV, DuckDB and Python csv are included, with matching aggregate checks and separate thread counts. Pure Noqeri AOT qualification is separate from the C++ host accelerator; the host is not Leash-verified.

Optional linked Noqeri AOT: add `-DNQSV_COMPILER=/absolute/path/to/noqeri` to the Clang CMake build. The resulting single binary also exposes `nqsv check-aot FILE`; it calls the compiler-produced byte-slice ABI directly. The C++ host remains responsible for mapping and SIMD/parallel acceleration. The pure Noqeri AOT conversion ABI accepts caller-owned buffers, and currently supports ordinary profiles, not extended typed conversion. The linked integration must pass its CI gate before production claims.
