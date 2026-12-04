# Noqeri NQSV

A small, UTF-8, configurable tabular format for data exchange and machine-learning datasets. It is data, not executable Noqeri code. This is an independent reference implementation of the Noqeri NQSV design draft v0.1.

```text
id name active country
1 James 1 Kenya
2 John
3 Mary 0
4 Jane 1
```

With the example profile, the omitted suffix inherits the preceding decoded row. Defaults are strings, spaces, LF/CRLF and a header; every advanced option is opt-in.

## Quick start

Requires Node.js 20 or later; no runtime dependencies.

```sh
npm test
node cli.mjs from-csv examples/people.csv people.nqsv --profile examples/profile.json
node cli.mjs to-tsv people.nqsv people.tsv --profile examples/profile.json
node cli.mjs validate people.nqsv --profile examples/profile.json
node cli.mjs index people.nqsv --profile examples/profile.json --every 4096
node cli.mjs seek people.nqsv 1 --profile examples/profile.json
node cli.mjs parallel people.nqsv --profile examples/profile.json --workers 2
```

Use `node cli.mjs --help` for commands. After `npm install -g .`, use `nqsv` instead.

## API

`read(textOrIterable, profile)` yields the column names first (including headerless data), then decoded rows. `write(columns, rows, profile, checkpointEvery=0)` yields serialized records without terminators. Join using the normalized profile's record separator. `fromDelimited` and `toDelimited` convert CSV/TSV via generators. `buildIndex`, `seek`, `readBlock` and `parallelRead` provide optional sidecar tooling. See [SPEC.md](SPEC.md).

The codec streams record by record. CLI input is strict UTF-8 and conversions write to a temporary file before replacing the destination. The parallel API collects results in memory. CSV/TSV have no intrinsic null or typed-string distinction: conversions reject unrepresentable values. Typed numeric conversion normalizes numeric spelling; default string mode preserves cell text.

## Licensing

- Format specification (`SPEC.md`): **CC0-1.0**, see [legal code](LICENSES/CC0-1.0.txt).
- Source code, tests, examples and remaining repository files: **0BSD**, see [LICENSE](LICENSE).

No performance or universal compression claim is made. The four-row PDF example uses 96 CSV bytes and 65 NQSV bytes; the maximal-inheritance writer produces 63 bytes for the same typed data, excluding a terminal newline. See the specification for caveats.
