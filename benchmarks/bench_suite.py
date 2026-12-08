#!/usr/bin/env python3
"""Reproducible N.A.A.G. Phase 3.5 Benchmark Suite."""

import os
import platform
import statistics
import subprocess
import tempfile
import time

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
NVM = os.path.join(ROOT, "bin", "nvm.exe" if os.name == "nt" else "nvm")

BENCHMARKS = [
    ("bench_arith.ng", 3),
    ("bench_calls.ng", 3),
    ("bench_collections.ng", 3),
]

def main():
    print(f"OS: {platform.platform()} | Machine: {platform.machine()} | CPU count: {os.cpu_count()}")
    tmp = tempfile.mkdtemp(prefix="naag_bench_")
    try:
        for name, runs in BENCHMARKS:
            path = os.path.join(ROOT, "benchmarks", name)
            ngc = os.path.join(tmp, name.replace(".ng", ".ngc"))
            t_c0 = time.perf_counter()
            c_res = subprocess.run([NVM, "compile", path], cwd=ROOT, capture_output=True)
            t_c1 = time.perf_counter()
            # nvm compile writes next to source; measure size there
            src_ngc = path.replace(".ng", ".ngc")
            bc_size = os.path.getsize(src_ngc) if os.path.exists(src_ngc) else 0

            times = []
            last_out = ""
            for _ in range(runs):
                t0 = time.perf_counter()
                r = subprocess.run([NVM, "run", src_ngc], cwd=ROOT, capture_output=True)
                t1 = time.perf_counter()
                times.append((t1 - t0) * 1000.0)
                last_out = r.stdout.decode("utf-8", "replace").strip()
            if os.path.exists(src_ngc):
                os.remove(src_ngc)
            med = statistics.median(times)
            print(f"  {name:22s} | compile={(t_c1-t_c0)*1000:6.2f} ms | ngc={bc_size:5d} B | exec_median={med:7.2f} ms | out={last_out}")
    finally:
        if os.path.exists(tmp):
            os.rmdir(tmp)

if __name__ == "__main__":
    main()
