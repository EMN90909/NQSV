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

if _LIB:
    _LIB.nqsvbe_detect_hw.argtypes = []
    _LIB.nqsvbe_detect_hw.restype = ctypes.c_uint32
    _LIB.nqsvbe_enc_name.argtypes = [ctypes.c_int]
    _LIB.nqsvbe_enc_name.restype = ctypes.c_char_p

def detect_hw() -> int:
    return _LIB.nqsvbe_detect_hw() if _LIB else 0

def default_nanaa_cli() -> str:
    root = pathlib.Path(__file__).resolve().parents[3]
    for cand in [
        root / "NANAA" / "build" / "bin" / "nanaa",
        root / "NANAA" / "build-noqeri" / "nanaa-noqeri",
    ]:
        if cand.exists():
            return str(cand)
    return str(root / "NANAA" / "build" / "bin" / "nanaa")

def validate_with_nanaa(path, cli=None) -> str:
    exe = str(cli or default_nanaa_cli())
    p = pathlib.Path(path)
    sub = "parse-nqsvbe" if p.suffix in (".nqsvbe", ".nqsvb") else "parse-nqsv"
    res = subprocess.run([exe, sub, str(p)], check=True, capture_output=True, text=True)
    return res.stdout


