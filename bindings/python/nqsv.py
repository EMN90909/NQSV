# SPDX-License-Identifier: 0BSD
import ctypes, pathlib, subprocess

_LIB_PATH = pathlib.Path(__file__).resolve().parents[1] / "c" / "libnqsv.so"
_LIB = ctypes.CDLL(str(_LIB_PATH)) if _LIB_PATH.exists() else None
if _LIB:
    _LIB.nqsv_validate.argtypes = [ctypes.c_char_p, ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t), ctypes.POINTER(ctypes.c_size_t)]
    _LIB.nqsv_validate.restype = ctypes.c_int
    _LIB.nqsv_to_csv.argtypes = [ctypes.c_char_p, ctypes.c_size_t, ctypes.c_char_p, ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t)]
    _LIB.nqsv_to_csv.restype = ctypes.c_int

def validate_bytes(data: bytes):
    if _LIB:
        r, c = ctypes.c_size_t(), ctypes.c_size_t()
        rc = _LIB.nqsv_validate(data, len(data), ctypes.byref(r), ctypes.byref(c))
        return rc == 0, r.value, c.value
    lines = [l for l in data.decode().splitlines() if l]
    cols = len(lines[0].split()) if lines else 0
    return all(len(l.split()) == cols for l in lines), len(lines), cols

def to_csv_bytes(data: bytes) -> bytes:
    if _LIB:
        cap = len(data) * 2 + 16
        out = ctypes.create_string_buffer(cap)
        n = ctypes.c_size_t()
        rc = _LIB.nqsv_to_csv(data, len(data), out, cap, ctypes.byref(n))
        if rc != 0: raise ValueError(f"nqsv_to_csv failed: {rc}")
        return out.raw[:n.value]
    return "\n".join(",".join(l.split()) for l in data.decode().splitlines()).encode() + b"\n"

def validate(path, compiler="noqeri"):
    subprocess.run([compiler, "nqsv-check", str(path)], check=True)

def convert(source, destination, source_format, target_format, compiler="noqeri"):
    subprocess.run([compiler, "nqsv-convert", source_format, target_format, str(source), str(destination)], check=True)
