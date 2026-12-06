# SPDX-License-Identifier: 0BSD
import pathlib
import subprocess


def default_nanaa_cli():
    cand = pathlib.Path(__file__).resolve().parents[3] / "NANAA" / "build" / "bin" / "nanaa"
    return str(cand) if cand.exists() else "nanaa"


def validate(path, compiler="noqeri"):
    subprocess.run([compiler, "nqsv-check", str(path)], check=True)


def validate_with_nanaa(path, nanaa_cli=None):
    cli = nanaa_cli or default_nanaa_cli()
    subprocess.run([cli, "parse-nqsv", str(path)], check=True)


def convert(source, destination, source_format, target_format, compiler="noqeri"):
    allowed = {"csv", "tsv", "nqsv"}
    if source_format not in allowed or target_format not in allowed:
        raise ValueError("unsupported format")
    subprocess.run([compiler, "nqsv-convert", source_format, target_format, str(source), str(destination)], check=True)
