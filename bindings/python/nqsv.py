# SPDX-License-Identifier: 0BSD
import subprocess
def validate(path, compiler="noqeri"):
    subprocess.run([compiler, "nqsv-check", str(path)], check=True)
def convert(source, destination, source_format, target_format, compiler="noqeri"):
    allowed = {"csv", "tsv", "nqsv"}
    if source_format not in allowed or target_format not in allowed:
        raise ValueError("unsupported format")
    subprocess.run([compiler, "nqsv-convert", source_format, target_format, str(source), str(destination)], check=True)
