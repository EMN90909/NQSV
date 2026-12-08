#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

cc -std=c11 -O3 -march=native -shared -fPIC bindings/c/nqsv.c bindings/c/nqsvbe.c -lbrotlienc -lbrotlidec -lpthread -ldl -o bindings/c/libnqsv.so
export LD_LIBRARY_PATH="$ROOT/bindings/c:${LD_LIBRARY_PATH:-}"

cc -std=c11 -O2 -Ibindings/c bindings/c/test_nqsv.c bindings/c/libnqsv.so -Wl,-rpath,"$ROOT/bindings/c" -o /tmp/nqsv_c_test && /tmp/nqsv_c_test
c++ -std=c++17 -O2 -Ibindings/c bindings/cpp/test_nqsv.cpp bindings/c/libnqsv.so -Wl,-rpath,"$ROOT/bindings/c" -o /tmp/nqsv_cpp_test && /tmp/nqsv_cpp_test
(cd bindings/rust && cargo test --quiet) && echo "RUST_NQSV_OK"
(cd bindings/go && go test ./...) && echo "GO_NQSV_OK"
(cd bindings/java && javac Nqsv.java && java Nqsv && rm -f *.class)
kotlinc bindings/kotlin/Nqsv.kt -include-runtime -d /tmp/nqsv_kt.jar && java -jar /tmp/nqsv_kt.jar
(cd bindings/csharp && dotnet run --nologo)
(cd bindings/fsharp && dotnet run --nologo)
(cd bindings/vbnet && dotnet run --nologo)
php bindings/php/test_nqsv.php
ruby bindings/ruby/test_nqsv.rb
perl bindings/perl/test_nqsv.pl
python3 -c "import sys; sys.path.insert(0, 'bindings/python'); import nqsv; ok,r,c = nqsv.validate_bytes(b'id name score\n1 alice 95\n2 bob 88\n'); assert ok and r==3 and c==3; print('PYTHON_NQSV_OK')"
node bindings/js/test_nqsv.mjs
(cd bindings/typescript && tsc && node dist/test_nqsv.js && rm -rf dist)
asc bindings/assemblyscript/nqsv.ts -O3 --outFile /tmp/as_nqsv.wasm
node -e "import { loadNqsvWasm } from './bindings/wasm/nqsv_wasm.mjs'; const w = await loadNqsvWasm('/tmp/as_nqsv.wasm'); if (!w.validate('id name score\n1 alice 95\n2 bob 88\n')) process.exit(1); console.log('AS_WASM_NQSV_OK')"
dart run bindings/dart/test/nqsv_test.dart
lua5.4 bindings/lua/test_nqsv.lua
bash bindings/bash/test_nqsv.sh
solcjs --bin --abi bindings/solidity/NqsvValidator.sol -o /tmp/sol_nqsv >/dev/null && echo "SOLIDITY_NQSV_OK"
groovy bindings/groovy/Nqsv.groovy
clojure bindings/clojure/nqsv.clj
mkdir -p /tmp/hs_nqsv && ghc -O2 -outputdir /tmp/hs_nqsv bindings/haskell/Nqsv.hs -o /tmp/nqsv_hs && /tmp/nqsv_hs
ocamlc bindings/ocaml/nqsv.ml -o /tmp/nqsv_ml && /tmp/nqsv_ml
erlc -o /tmp bindings/erlang/nqsv.erl && erl -pa /tmp -noshell -s nqsv main
elixir bindings/elixir/nqsv.exs
Rscript bindings/r/nqsv.R
gfortran -O2 bindings/fortran/nqsv.f90 bindings/c/libnqsv.so -Wl,-rpath,"$ROOT/bindings/c" -o /tmp/nqsv_f90 && /tmp/nqsv_f90
cc -std=c11 -O2 -c bindings/c/nqsv.c -o /tmp/nqsv_c.o
cobc -x -O2 bindings/cobol/nqsv.cob /tmp/nqsv_c.o -o /tmp/nqsv_cob && /tmp/nqsv_cob
gcc -O2 bindings/objc/nqsv_test.m bindings/c/libnqsv.so -Wl,-rpath,"$ROOT/bindings/c" -o /tmp/nqsv_objc && /tmp/nqsv_objc
mkdir -p /tmp/scala_nqsv && scalac -d /tmp/scala_nqsv bindings/scala/Nqsv.scala && scala -cp /tmp/scala_nqsv nqsv.Nqsv
ZIG_BIN="${ZIG_BIN:-$(command -v zig || echo /tmp/toolchains/zig-linux-x86_64-0.13.0/zig)}"
"$ZIG_BIN" run bindings/zig/test_nqsv.zig -lc -Ibindings/c bindings/c/libnqsv.so -rpath "$ROOT/bindings/c"
SWIFTC_BIN="${SWIFTC_BIN:-$(command -v swiftc || echo /tmp/toolchains/swift-6.0.3-RELEASE-ubuntu24.04/usr/bin/swiftc)}"
"$SWIFTC_BIN" bindings/swift/Nqsv.swift bindings/swift/main.swift -o /tmp/nqsv_swift && /tmp/nqsv_swift
JULIA_BIN="${JULIA_BIN:-$(command -v julia || echo /tmp/toolchains/julia-1.11.3/bin/julia)}"
"$JULIA_BIN" bindings/julia/test_nqsv.jl
PWSH_BIN="${PWSH_BIN:-$(command -v pwsh || echo /tmp/toolchains/pwsh/pwsh)}"
"$PWSH_BIN" -NoProfile -File bindings/powershell/test_nqsv.ps1

echo "=== All 36 NQSV language bindings passed! ==="
