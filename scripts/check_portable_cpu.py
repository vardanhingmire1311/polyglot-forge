#!/usr/bin/env python3
"""Fail if a binary that must run on any x64 CPU contains AVX-512 instructions.

AVX-512 backend variants are allowed to contain those instructions. ggml scores
them at load time and skips a variant the CPU cannot execute. Every other
shipped binary, including the Haswell/AVX2 backend, must stay free of AVX-512.
"""

from __future__ import annotations

import os
import shutil
import subprocess
import sys
from pathlib import Path

AVX512_VARIANTS = (
    "skylakex",
    "cannonlake",
    "cascadelake",
    "icelake",
    "cooperlake",
    "zen4",
    "sapphirerapids",
)

BINARY_SUFFIXES = {".exe", ".dll", ".so", ".dylib"}


def is_avx512_variant(path: Path) -> bool:
    name = path.name.lower()
    return any(tag in name for tag in AVX512_VARIANTS)


def disassemble(path: Path) -> str:
    if os.name == "nt":
        dumpbin = shutil.which("dumpbin")
        if not dumpbin:
            raise SystemExit("dumpbin was not found; run this from a Visual Studio developer shell")
        cmd = [dumpbin, "/DISASM", str(path)]
    else:
        objdump = shutil.which("objdump") or shutil.which("llvm-objdump")
        if not objdump and shutil.which("xcrun"):
            found = subprocess.run(["xcrun", "-f", "objdump"], check=False, capture_output=True, text=True)
            if found.returncode == 0:
                objdump = found.stdout.strip()
        if not objdump:
            raise SystemExit("objdump was not found")
        cmd = [objdump, "-d", str(path)]
    result = subprocess.run(cmd, check=False, capture_output=True, text=True, errors="replace")
    if result.returncode != 0 and not result.stdout:
        raise SystemExit(f"failed to disassemble {path}: {result.stderr}")
    return result.stdout


def contains_avx512(text: str) -> bool:
    lowered = text.lower()
    return "zmm" in lowered or "%zmm" in lowered


def iter_binaries(root: Path):
    for path in root.rglob("*"):
        if not path.is_file():
            continue
        if path.suffix.lower() not in BINARY_SUFFIXES and not path.name.startswith("forge"):
            continue
        if path.suffix.lower() not in BINARY_SUFFIXES:
            # Linux executables often have no suffix.
            if path.suffix:
                continue
            if not os.access(path, os.X_OK):
                continue
        # Skip CMake compiler probes and dependency build trees except copied runtime libs.
        parts = set(path.parts)
        if "CMakeFiles" in parts or "_deps" in parts:
            continue
        yield path


def main() -> int:
    root = Path(sys.argv[1] if len(sys.argv) > 1 else "build")
    if not root.exists():
        raise SystemExit(f"build directory not found: {root}")

    checked = 0
    failures = []
    saw_haswell = False
    saw_baseline = False
    for path in iter_binaries(root):
        name = path.name.lower()
        if "ggml-cpu-haswell" in name or "ggml-cpu-haswell" in name.replace("_", "-"):
            saw_haswell = True
        if name in {"ggml-cpu-x64.dll", "libggml-cpu-x64.so", "libggml-cpu-x64.dylib"}:
            saw_baseline = True
        if is_avx512_variant(path):
            print(f"allow AVX-512 variant: {path}")
            continue
        text = disassemble(path)
        checked += 1
        if contains_avx512(text):
            failures.append(str(path))
            print(f"AVX-512 instructions found in {path}")
        else:
            print(f"no AVX-512: {path}")

    if checked == 0:
        raise SystemExit(f"no binaries found under {root}")
    machine = os.uname().machine.lower() if hasattr(os, "uname") else ""
    if machine in {"x86_64", "amd64"} and (not saw_haswell or not saw_baseline):
        raise SystemExit("expected ggml CPU backends for x64 and haswell were not found")
    if failures:
        raise SystemExit("portable binaries contain AVX-512: " + ", ".join(failures))
    print(f"checked {checked} binaries; AVX-512 is confined to scored CPU variants")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
