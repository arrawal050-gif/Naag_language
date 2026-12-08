#!/usr/bin/env python3
"""N.A.A.G. Phase 1 Automated Regression & Reliability Test Suite."""

import os
import socket
import struct
import subprocess
import sys
import tempfile
import time
import shutil

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
NVM = os.path.join(ROOT, "bin", "nvm.exe" if os.name == "nt" else "nvm")

passed = 0
failed = 0


def run_cmd(args, input_text=None, timeout=12):
    return subprocess.run(
        [NVM] + args,
        cwd=ROOT,
        input=input_text,
        capture_output=True,
        timeout=timeout,
    )


def check(name, cond, detail=""):
    global passed, failed
    if cond:
        passed += 1
        print(f"  [PASS] {name}")
    else:
        failed += 1
        print(f"  [FAIL] {name} -- {detail}")


def test_ng_suites():
    print("\n=== 1. Core Language & StdLib Suites ===")
    suites = [
        ("lexer/test_lexer.ng", ["sahi", "1000.25", "lex_ok"]),
        ("compiler/test_compiler.ng", ["14", "512", "B+", "8", "60", "4", "120"]),
        ("vm/test_vm.ng", ["sahi", "99", "Naag:2", "B:3", "caught_in_fn", "inner_ok", "outer_ok"]),
        ("stdlib/test_stdlib.ng", ["60", "20", "32", "9", "alpha\nbeta", "5", "42", "a-b-c", "stdlib_ok"]),
        ("regression/test_regressions.ng", ["early_ret", "clean_outer_catch", "break_try_clean"]),
    ]
    for rel, expected in suites:
        p = os.path.join(ROOT, "tests", rel)
        res = run_cmd([p])
        out = res.stdout.decode("utf-8", errors="replace").replace("\r\n", "\n")
        err = res.stderr.decode("utf-8", errors="replace")
        ok = res.returncode == 0 and all(exp in out for exp in expected)
        check(rel, ok, f"rc={res.returncode} out={out!r} err={err!r}")


def test_negative_cases(tmp):
    print("\n=== 2. Compiler & Runtime Error Handling ===")
    neg_cases = [
        ("empty_file", "// only comment\n", 0, None),
        ("unterminated_string", 'shuru { x = "abc } khatam', 1, "Col "),
        ("unknown_char", "shuru { x = @ } khatam", 1, "Col "),
        ("dup_param", "kaam f(a, a) { wapas a } shuru { } khatam", 1, "Duplicate"),
        ("invalid_module", 'shuru { lao "no_such_mod" } khatam', 1, "Anjaan module"),
        ("div_zero", "shuru { x = 1 / 0 } khatam", 1, "Zero"),
        ("mod_zero", "shuru { x = 5 % 0 } khatam", 1, "Zero"),
        ("neg_index", "shuru { a = [1,2]\n dikha(a[-1]) } khatam", 1, "negative"),
        ("dec_index", "shuru { a = [1,2]\n dikha(a[0.5]) } khatam", 1, "decimal"),
        ("oob_index", "shuru { a = [1,2]\n dikha(a[9]) } khatam", 1, "out of range"),
        ("nan_pow", "shuru { dikha((-1) ** 0.5) } khatam", 1, "power"),
        ("undef_var", "shuru { dikha(missing_var) } khatam", 1, "define nahi"),
        ("literal_overflow", "shuru { x = 1e500 } khatam", 1, "range"),
        ("mul_overflow", "shuru { x = 1e308 * 10 } khatam", 1, "overflow"),
        ("neg_mul_overflow", "shuru { x = -1e308 * 10 } khatam", 1, "overflow"),
        ("add_overflow", "shuru { x = 1e308 + 1e308 } khatam", 1, "overflow"),
        ("div_overflow", "shuru { x = 1e308 / 1e-308 } khatam", 1, "overflow"),
        ("huge_neg_idx", "shuru { a = [1, 2]\n dikha(a[-1e20]) } khatam", 1, "negative"),
        ("huge_pos_idx", "shuru { a = [1, 2]\n dikha(a[1e20]) } khatam", 1, "out of range"),
        ("deep_recursion", "kaam rec(n) {\n wapas rec(n + 1)\n}\nshuru { rec(0) } khatam", 1, "Stack overflow"),
    ]
    for name, src, expected_rc_nonzero, substr in neg_cases:
        fp = os.path.join(tmp, f"{name}.ng")
        with open(fp, "w", encoding="utf-8") as f:
            f.write(src)
        res = run_cmd([fp])
        combined = (res.stdout + res.stderr).decode("utf-8", errors="replace")
        if expected_rc_nonzero == 0:
            ok = res.returncode == 0
        else:
            ok = res.returncode != 0 and (substr is None or substr in combined)
        check(name, ok, f"rc={res.returncode} msg={combined!r}")


def test_bytecode_and_malformed(tmp):
    print("\n=== 3. Bytecode Round-Trip, Legacy .ngc & Malformed .ngc ===")
    # Compile + run round-trip
    src = os.path.join(tmp, "rt.ng")
    ngc = os.path.join(tmp, "rt.ngc")
    with open(src, "w", encoding="utf-8") as f:
        f.write('shuru {\n x = 7 * 6\n dikha("rt:" + x)\n} khatam\n')
    c_res = run_cmd(["compile", src])
    r_res = run_cmd(["run", ngc])
    r_out = r_res.stdout.decode("utf-8", errors="replace")
    check("compile_run_roundtrip", c_res.returncode == 0 and r_res.returncode == 0 and "rt:42" in r_out, r_out)

    # Legacy pre-compiled .ngc compatibility
    for legacy in ["01_basics.ngc", "02_logic_loops.ngc", "03_functions_lists.ngc", "07_ai_ml_demo.ngc"]:
        lp = os.path.join(ROOT, "examples", legacy)
        if os.path.exists(lp):
            res = run_cmd(["run", lp])
            check(f"legacy_{legacy}", res.returncode == 0, res.stderr.decode("utf-8", errors="replace"))

    # Malformed .ngc tests
    bad_files = {
        "bad_magic.ngc": b"NOPE\x01" + b"\x00" * 12,
        "bad_version.ngc": b"NAAG\x09" + b"\x00" * 12,
        "truncated.ngc": b"NAAG\x01\x01\x00\x00\x00",
        "huge_const_count.ngc": b"NAAG\x01" + struct.pack("<I", 0xFFFFFFFF) + b"\x00" * 8,
        "huge_string_len.ngc": b"NAAG\x01" + struct.pack("<IBI", 1, 2, 0xFFFFFFFF) + b"\x00" * 4,
        "unknown_tag.ngc": b"NAAG\x01" + struct.pack("<IB", 1, 0x77) + b"\x00" * 10,
        "unknown_opcode.ngc": b"NAAG\x01" + struct.pack("<IIBI", 0, 1, 0xAA, 0) + struct.pack("<iI", 1, 0),
        "bad_jump.ngc": b"NAAG\x01" + struct.pack("<IIBI", 0, 1, 0x1B, 999) + struct.pack("<iI", 1, 0),
        "bad_arity.ngc": b"NAAG\x01" + struct.pack("<IIII", 0, 0, 1, 1) + b"f" + struct.pack("<II", 5, 0) + struct.pack("<I", 0),
        "trailing_bytes.ngc": b"NAAG\x01" + struct.pack("<III", 0, 0, 0) + b"EXTRA",
        "int_overflow_codeCount.ngc": b"NAAG\x01" + struct.pack("<II", 0, 0x1C71C71D),
        "int_overflow_constCount.ngc": b"NAAG\x01" + struct.pack("<I", 0x40000001),
        "int_overflow_funcCount.ngc": b"NAAG\x01" + struct.pack("<III", 0, 0, 0x20000001),
        "huge_build_list.ngc": b"NAAG\x01" + struct.pack("<IIBI", 0, 1, 0x1F, 0xFFFFFFFF) + struct.pack("<iI", 1, 0),
        "bad_jump_if_false.ngc": b"NAAG\x01" + struct.pack("<IIBI", 0, 1, 0x1C, 99) + struct.pack("<iI", 1, 0),
        "bad_try_begin.ngc": b"NAAG\x01" + struct.pack("<IIBI", 0, 1, 0x29, 99) + struct.pack("<iI", 1, 0),
        "bad_call_idx.ngc": b"NAAG\x01" + struct.pack("<IIBI", 0, 1, 0x1D, 5) + struct.pack("<iI", 1, 0),
        "bad_const_idx.ngc": b"NAAG\x01" + struct.pack("<IIBI", 0, 1, 0x01, 5) + struct.pack("<iI", 1, 0),
        "non_string_var.ngc": b"NAAG\x01" + struct.pack("<IBd", 1, 1, 42.0) + struct.pack("<IBI", 1, 0x05, 0) + struct.pack("<iI", 1, 0),
    }
    for name, data in bad_files.items():
        bp = os.path.join(tmp, name)
        with open(bp, "wb") as f:
            f.write(data)
        res = run_cmd(["run", bp])
        err = res.stderr.decode("utf-8", errors="replace")
        check(f"reject_{name}", res.returncode != 0 and len(err) > 0, f"rc={res.returncode}")


def test_repl_and_debugger():
    print("\n=== 4. REPL, CLI Debugger & DAP ===")
    # REPL persistence + braces inside string literal
    repl_in = 'dikha("{1}")\nx = 21\nkaam dbl(n) {\n wapas n * 2\n}\ndikha(dbl(x))\nexit\n'.encode()
    res = run_cmd([], input_text=repl_in)
    out = res.stdout.decode("utf-8", errors="replace")
    check("repl_persistence_and_braces", res.returncode == 0 and "{1}" in out and "42" in out, out)

    # CLI debugger
    dbg_in = b"b 3\nc\np x\nvars\nstack\nc\n"
    ex1 = os.path.join(ROOT, "examples", "01_basics.ng")
    d_res = run_cmd(["debug", ex1], input_text=dbg_in)
    d_out = d_res.stdout.decode("utf-8", errors="replace")
    check("cli_debugger", d_res.returncode == 0 and "Breakpoint lagaya gaya" in d_out and "Program khatam ho gaya" in d_out, d_out)

    # DAP valid framing + malformed JSON + oversized Content-Length
    def frame(txt):
        b = txt.encode("utf-8")
        return f"Content-Length: {len(b)}\r\n\r\n".encode("ascii") + b

    dap_in = (
        frame('{"seq":1,"type":"request","command":"initialize"}')
        + frame("NOT_JSON")
        + b"Content-Length: 99999999\r\n\r\n"
    )
    dap_res = run_cmd(["--dap"], input_text=dap_in)
    dap_out = dap_res.stdout.decode("utf-8", errors="replace")
    check("dap_framing_and_guards", dap_res.returncode == 0 and '"command":"initialize"' in dap_out and "Malformed DAP JSON" in dap_out, dap_out)

    # Consecutive valid DAP requests
    dap_seq = (
        frame('{"seq":1,"type":"request","command":"initialize"}')
        + frame('{"seq":2,"type":"request","command":"configurationDone"}')
        + frame('{"seq":3,"type":"request","command":"threads"}')
        + frame('{"seq":4,"type":"request","command":"disconnect"}')
    )
    dap_seq_res = run_cmd(["--dap"], input_text=dap_seq)
    dap_seq_out = dap_seq_res.stdout.decode("utf-8", errors="replace")
    check(
        "dap_consecutive_messages",
        dap_seq_res.returncode == 0
        and '"command":"initialize"' in dap_seq_out
        and '"command":"configurationDone"' in dap_seq_out
        and '"command":"threads"' in dap_seq_out
        and '"command":"disconnect"' in dap_seq_out,
        dap_seq_out,
    )

    # REPL recovery following syntax and runtime errors
    repl_rec_in = b"a = 10\nx = @\nb = a + 5\nc = 1 / 0\ndikha(b * 2)\nexit\n"
    rec_res = run_cmd([], input_text=repl_rec_in)
    rec_out = rec_res.stdout.decode("utf-8", errors="replace")
    rec_err = rec_res.stderr.decode("utf-8", errors="replace")
    check(
        "repl_error_recovery",
        rec_res.returncode == 0 and "30" in rec_out and "Anjaan character" in rec_err and "Zero" in rec_err,
        f"out={rec_out!r} err={rec_err!r}",
    )


def test_edge_control_flow_and_paths(tmp):
    print("\n=== 4b. Nested Try/Loop Control Flow & Script-Relative Paths ===")
    nested_src = """kaam test_ret_nested(mode) {
    try {
        try {
            agar mode == 1 {
                wapas "ret_inner_try"
            }
            z = 1 / 0
        } pakdo e1 {
            agar mode == 2 {
                wapas "ret_inner_pakdo"
            }
            z2 = 1 % 0
        }
    } pakdo e2 {
        wapas "ret_outer_pakdo"
    }
    wapas "end"
}
shuru {
    count = 0
    i = 0
    jab_tak i < 2 {
        i = i + 1
        j = 0
        jab_tak j < 2 {
            j = j + 1
            try {
                try {
                    x = 1 / 0
                } pakdo e1 {
                    count = count + 1
                    y = [1][9]
                }
            } pakdo e2 {
                count = count + 10
            }
        }
    }
    dikha("nested_loop_try:" + text(count))
    dikha(test_ret_nested(1))
    dikha(test_ret_nested(2))
    dikha(test_ret_nested(3))

    sum = 0
    k = 0
    jab_tak k < 5 {
        k = k + 1
        try {
            try {
                agar k == 2 {
                    agla
                }
                agar k == 4 {
                    bas_kar
                }
            } pakdo e3 {
                dikha("bad1")
            }
        } pakdo e4 {
            dikha("bad2")
        }
        sum = sum + k
    }
    dikha("loop_sum:" + text(sum))
    try {
        boom = 1 / 0
    } pakdo final_e {
        dikha("stack_clean")
    }
} khatam
"""
    np_path = os.path.join(tmp, "nested_cf.ng")
    with open(np_path, "w", encoding="utf-8") as f:
        f.write(nested_src)
    n_res = run_cmd([np_path])
    n_out = n_res.stdout.decode("utf-8", errors="replace")
    check(
        "nested_try_loops_break_continue_return",
        n_res.returncode == 0
        and "nested_loop_try:44" in n_out
        and "ret_inner_try" in n_out
        and "ret_inner_pakdo" in n_out
        and "ret_outer_pakdo" in n_out
        and "loop_sum:4" in n_out
        and "stack_clean" in n_out,
        n_out,
    )

    # Script-relative path portability across two different working directories
    rel_dir = os.path.join(tmp, "rel_proj")
    os.makedirs(rel_dir, exist_ok=True)
    with open(os.path.join(rel_dir, "data.txt"), "w", encoding="utf-8") as f:
        f.write("PORTABLE_OK")
    rel_ng = os.path.join(rel_dir, "read_rel.ng")
    with open(rel_ng, "w", encoding="utf-8") as f:
        f.write('shuru {\n lao "file_box"\n dikha(file_padho(script_path("data.txt")))\n} khatam\n')
    r_root = subprocess.run([NVM, rel_ng], cwd=ROOT, capture_output=True, timeout=10)
    r_other = subprocess.run([NVM, rel_ng], cwd=tempfile.gettempdir(), capture_output=True, timeout=10)
    check(
        "script_path_two_cwds",
        r_root.returncode == 0
        and r_other.returncode == 0
        and "PORTABLE_OK" in r_root.stdout.decode("utf-8", errors="replace")
        and "PORTABLE_OK" in r_other.stdout.decode("utf-8", errors="replace"),
        f"root={r_root.returncode} other={r_other.returncode}",
    )


def test_http_server(tmp):
    print("\n=== 4c. HTTP Server Correctness (site_chalao) ===")
    # Pick a free ephemeral port
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        s.bind(("127.0.0.1", 0))
        port = s.getsockname()[1]

    srv_src = f"""kaam on_get(req) {{
    wapas "GET_OK:" + req["path"]
}}
kaam on_post(req) {{
    wapas "POST_LEN:" + text(lambai(req["body"]))
}}
shuru {{
    lao "web"
    route_get("/ping", "on_get")
    route_post("/echo", "on_post")
    site_chalao({port})
}} khatam
"""
    srv_path = os.path.join(tmp, "http_srv.ng")
    with open(srv_path, "w", encoding="utf-8") as f:
        f.write(srv_src)

    proc = subprocess.Popen([NVM, srv_path], cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    try:
        # Wait until port accepts connections
        ready = False
        for _ in range(30):
            try:
                with socket.create_connection(("127.0.0.1", port), timeout=0.5):
                    ready = True
                    break
            except OSError:
                time.sleep(0.1)
        check("http_server_started", ready, "Server did not listen in time")
        if not ready:
            return

        def send_raw(raw_bytes, read_resp=True, timeout=5):
            with socket.create_connection(("127.0.0.1", port), timeout=timeout) as sock:
                sock.settimeout(timeout)
                try:
                    sock.sendall(raw_bytes)
                except OSError:
                    pass
                if not read_resp:
                    return b""
                chunks = []
                while True:
                    try:
                        data = sock.recv(65536)
                    except OSError:
                        break
                    if not data:
                        break
                    chunks.append(data)
                return b"".join(chunks)

        # 1. Normal GET
        r_get = send_raw(b"GET /ping HTTP/1.1\r\nHost: localhost\r\n\r\n")
        check("http_normal_get", b"200 OK" in r_get and b"GET_OK:/ping" in r_get, repr(r_get[:200]))

        # 2. Normal POST
        r_post = send_raw(b"POST /echo HTTP/1.1\r\nHost: localhost\r\nContent-Length: 5\r\n\r\nhello")
        check("http_normal_post", b"200 OK" in r_post and b"POST_LEN:5" in r_post, repr(r_post[:200]))

        # 3. POST > 4096 recv buffer (16 KB)
        big_body = b"B" * 16384
        r_big = send_raw(
            f"POST /echo HTTP/1.1\r\nHost: localhost\r\nContent-Length: {len(big_body)}\r\n\r\n".encode("ascii") + big_body
        )
        check("http_post_multi_buffer_16kb", b"200 OK" in r_big and b"POST_LEN:16384" in r_big, repr(r_big[:200]))

        # 4. Request exactly at 4 MiB limit
        hdr_4m = b"POST /echo HTTP/1.1\r\nHost: localhost\r\nContent-Length: "
        # compute exact body size so total == 4 * 1024 * 1024
        dummy_len = 4 * 1024 * 1024 - len(hdr_4m) - len(b"\r\n\r\n") - 7
        hdr_full = hdr_4m + str(dummy_len).encode("ascii") + b"\r\n\r\n"
        exact_body_len = 4 * 1024 * 1024 - len(hdr_full)
        hdr_full = hdr_4m + str(exact_body_len).encode("ascii") + b"\r\n\r\n"
        assert len(hdr_full) + exact_body_len == 4 * 1024 * 1024
        r_exact = send_raw(hdr_full + (b"X" * exact_body_len), timeout=10)
        check(
            "http_exact_4mb_limit",
            b"200 OK" in r_exact and f"POST_LEN:{exact_body_len}".encode("ascii") in r_exact,
            repr(r_exact[:200]),
        )

        # 5. Oversized Content-Length (> 4 MiB) -> 413 Payload Too Large
        r_over = send_raw(b"POST /echo HTTP/1.1\r\nHost: localhost\r\nContent-Length: 4500000\r\n\r\n")
        check("http_oversized_413", b"413 Payload Too Large" in r_over, repr(r_over[:200]))

        # 6. Malformed Content-Length -> 400 Bad Request
        r_bad_cl = send_raw(b"POST /echo HTTP/1.1\r\nHost: localhost\r\nContent-Length: abc\r\n\r\nhi")
        check("http_malformed_content_length_400", b"400 Bad Request" in r_bad_cl, repr(r_bad_cl[:200]))

        # 7. Oversized headers (> 64 KiB without \r\n\r\n) -> 431
        r_hdr_over = send_raw(b"GET /ping HTTP/1.1\r\nX-Pad: " + (b"H" * 70000))
        check("http_oversized_headers_431", b"431 Request Header Fields Too Large" in r_hdr_over, repr(r_hdr_over[:200]))

        # 8. Incomplete request followed by immediate disconnect
        with socket.create_connection(("127.0.0.1", port), timeout=2) as sock:
            sock.sendall(b"POST /echo HTTP/1.1\r\nContent-Length: 100\r\n\r\npartial")
        check("http_incomplete_disconnect_survives", proc.poll() is None, f"poll={proc.poll()}")

        # 9. Consecutive follow-up GET confirms server still healthy
        r_after = send_raw(b"GET /ping HTTP/1.1\r\nHost: localhost\r\n\r\n")
        check("http_consecutive_after_errors", b"200 OK" in r_after and b"GET_OK:/ping" in r_after, repr(r_after[:200]))
    finally:
        proc.terminate()
        try:
            proc.wait(timeout=3)
        except subprocess.TimeoutExpired:
            proc.kill()


def test_project_and_package_manager(tmp):
    print("\n=== 4d. Project CLI, Package Manager & Source Modules (M1-M3) ===")
    ws = os.path.join(tmp, "m123")
    os.makedirs(ws, exist_ok=True)

    # 1. Invalid project names rejected
    bad_init = subprocess.run([NVM, "init", "../evil"], cwd=ws, capture_output=True, timeout=10)
    check("m1_reject_invalid_project_name", bad_init.returncode != 0, bad_init.stderr.decode("utf-8", "replace"))

    # 2. nvm init creates project structure & runs/builds/checks/cleans
    ok_init = subprocess.run([NVM, "init", "demo_app"], cwd=ws, capture_output=True, timeout=10)
    app_dir = os.path.join(ws, "demo_app")
    check(
        "m1_init_structure",
        ok_init.returncode == 0
        and os.path.exists(os.path.join(app_dir, "naag.json"))
        and os.path.exists(os.path.join(app_dir, "src", "main.ng"))
        and os.path.exists(os.path.join(app_dir, "packages")),
        ok_init.stderr.decode("utf-8", "replace"),
    )

    r_chk = subprocess.run([NVM, "check"], cwd=app_dir, capture_output=True, timeout=10)
    r_bld = subprocess.run([NVM, "build"], cwd=app_dir, capture_output=True, timeout=10)
    r_run = subprocess.run([NVM, "run"], cwd=app_dir, capture_output=True, timeout=10)
    r_cln = subprocess.run([NVM, "clean"], cwd=app_dir, capture_output=True, timeout=10)
    check(
        "m1_project_check_build_run_clean",
        r_chk.returncode == 0
        and r_bld.returncode == 0
        and r_run.returncode == 0
        and "Namaste from demo_app!" in r_run.stdout.decode("utf-8", "replace")
        and r_cln.returncode == 0
        and not os.path.exists(os.path.join(app_dir, "build", "demo_app.ngc")),
        "project lifecycle failed",
    )

    # 3. Malformed manifest & unsafe entry point rejected
    bad_proj = os.path.join(ws, "bad_proj")
    os.makedirs(bad_proj, exist_ok=True)
    with open(os.path.join(bad_proj, "naag.json"), "w", encoding="utf-8") as f:
        f.write("{ bad json")
    check("m1_reject_malformed_manifest", subprocess.run([NVM, "check"], cwd=bad_proj, capture_output=True, timeout=10).returncode != 0, "")
    with open(os.path.join(bad_proj, "naag.json"), "w", encoding="utf-8") as f:
        f.write('{"name":"bad_proj","version":"1.0.0","entry":"../escape.ng"}')
    check("m1_reject_unsafe_entry", subprocess.run([NVM, "check"], cwd=bad_proj, capture_output=True, timeout=10).returncode != 0, "")

    # 4. Package init, add, install, list, verify, tamper detection, remove
    pkg_src = os.path.join(ws, "naag_math_lib")
    r_pi = subprocess.run([NVM, "pkg", "init", "naag_math_lib"], cwd=ws, capture_output=True, timeout=10)
    with open(os.path.join(pkg_src, "src", "main.ng"), "w", encoding="utf-8") as f:
        f.write('hidden_var = 999\nkaam add_nums(a, b) {\n wapas a + b\n}\n')
    r_pa = subprocess.run([NVM, "pkg", "add", pkg_src], cwd=app_dir, capture_output=True, timeout=10)
    r_pl = subprocess.run([NVM, "pkg", "list"], cwd=app_dir, capture_output=True, timeout=10)
    r_pv = subprocess.run([NVM, "pkg", "verify"], cwd=app_dir, capture_output=True, timeout=10)
    check(
        "m2_pkg_init_add_list_verify",
        r_pi.returncode == 0
        and r_pa.returncode == 0
        and "installed" in r_pl.stdout.decode("utf-8", "replace")
        and r_pv.returncode == 0
        and os.path.exists(os.path.join(app_dir, "naag-lock.json")),
        r_pa.stderr.decode("utf-8", "replace") + r_pv.stderr.decode("utf-8", "replace"),
    )

    # Tamper installed package -> verify must fail
    installed_main = os.path.join(app_dir, "packages", "naag_math_lib", "src", "main.ng")
    orig_content = open(installed_main, "r", encoding="utf-8").read()
    with open(installed_main, "a", encoding="utf-8") as f:
        f.write("// tampered\n")
    r_tamper = subprocess.run([NVM, "pkg", "verify"], cwd=app_dir, capture_output=True, timeout=10)
    check("m2_pkg_verify_detects_tamper", r_tamper.returncode != 0, "")
    with open(installed_main, "w", encoding="utf-8") as f:
        f.write(orig_content)

    # Native module name collision rejected
    r_col = subprocess.run([NVM, "pkg", "init", "math_box"], cwd=ws, capture_output=True, timeout=10)
    check("m2_reject_native_collision", r_col.returncode != 0, "")

    # Windows junction / reparse-point inside package rejected
    if os.name == "nt":
        junc_pkg = os.path.join(ws, "junc_pkg")
        subprocess.run([NVM, "pkg", "init", "junc_pkg"], cwd=ws, capture_output=True, timeout=10)
        outside_dir = os.path.join(ws, "outside_secret")
        os.makedirs(outside_dir, exist_ok=True)
        with open(os.path.join(outside_dir, "secret.txt"), "w", encoding="utf-8") as f:
            f.write("SECRET")
        junc_link = os.path.join(junc_pkg, "src", "escape_link")
        mk = subprocess.run(["cmd", "/c", "mklink", "/J", junc_link, outside_dir], capture_output=True)
        if mk.returncode == 0:
            r_junc = subprocess.run([NVM, "pkg", "add", junc_pkg], cwd=app_dir, capture_output=True, timeout=10)
            check(
                "m2_reject_windows_junction",
                r_junc.returncode != 0 and not os.path.exists(os.path.join(app_dir, "packages", "junc_pkg", "src", "escape_link", "secret.txt")),
                r_junc.stderr.decode("utf-8", "replace"),
            )

    # Circular dependency between packages rejected
    cyc_a = os.path.join(ws, "cyc_a")
    cyc_b = os.path.join(ws, "cyc_b")
    subprocess.run([NVM, "pkg", "init", "cyc_a"], cwd=ws, capture_output=True, timeout=10)
    subprocess.run([NVM, "pkg", "init", "cyc_b"], cwd=ws, capture_output=True, timeout=10)
    with open(os.path.join(cyc_a, "naag-package.json"), "w", encoding="utf-8") as f:
        f.write(f'{{"name":"cyc_a","version":"1.0.0","entry":"src/main.ng","dependencies":{{"cyc_b":"{cyc_b.replace(os.sep, "/")}"}}}}')
    with open(os.path.join(cyc_b, "naag-package.json"), "w", encoding="utf-8") as f:
        f.write(f'{{"name":"cyc_b","version":"1.0.0","entry":"src/main.ng","dependencies":{{"cyc_a":"{cyc_a.replace(os.sep, "/")}"}}}}')
    r_cyc = subprocess.run([NVM, "pkg", "add", cyc_a], cwd=app_dir, capture_output=True, timeout=10)
    check("m2_reject_circular_pkg_dep", r_cyc.returncode != 0, r_cyc.stderr.decode("utf-8", "replace"))

    # 5. Source module integration (M3): package import, repeated import, scope isolation, circular import
    with open(os.path.join(app_dir, "src", "main.ng"), "w", encoding="utf-8") as f:
        f.write(
            'shuru {\n'
            '  hidden_var = 1\n'
            '  lao "naag_math_lib"\n'
            '  lao "naag_math_lib"\n'
            '  dikha("pkg_sum:" + text(add_nums(19, 23)))\n'
            '  dikha("scope_iso:" + text(hidden_var))\n'
            '} khatam\n'
        )
    r_mod = subprocess.run([NVM, "run"], cwd=app_dir, capture_output=True, timeout=10)
    mod_out = r_mod.stdout.decode("utf-8", "replace")
    check(
        "m3_source_module_import_and_isolation",
        r_mod.returncode == 0 and "pkg_sum:42" in mod_out and "scope_iso:1" in mod_out,
        f"rc={r_mod.returncode} out={mod_out!r} err={r_mod.stderr.decode('utf-8', 'replace')!r}",
    )

    # Circular source module import rejected
    ca = os.path.join(ws, "ca.ng")
    cb = os.path.join(ws, "cb.ng")
    with open(ca, "w", encoding="utf-8") as f:
        f.write('shuru {\n lao "cb.ng"\n} khatam\n')
    with open(cb, "w", encoding="utf-8") as f:
        f.write('shuru {\n lao "ca.ng"\n} khatam\n')
    r_cmod = subprocess.run([NVM, ca], cwd=ws, capture_output=True, timeout=10)
    check("m3_reject_circular_source_import", r_cmod.returncode != 0 and "Circular" in r_cmod.stderr.decode("utf-8", "replace"), "")

    # Package removal cleans packages/ and lockfile
    r_pr = subprocess.run([NVM, "pkg", "remove", "naag_math_lib"], cwd=app_dir, capture_output=True, timeout=10)
    check(
        "m2_pkg_remove",
        r_pr.returncode == 0 and not os.path.exists(os.path.join(app_dir, "packages", "naag_math_lib")),
        r_pr.stderr.decode("utf-8", "replace"),
    )


def test_studio_and_vscode():
    print("\n=== 4e. Naag Studio 2.0, VS Code Extension & Docs ===")
    # 1. VS Code extension JSON/grammar/snippets validation
    import json
    vs_dir = os.path.join(ROOT, "vscode-naag")
    for rel in ["package.json", "language-configuration.json", "syntaxes/naag.tmLanguage.json", "snippets/naag.code-snippets"]:
        with open(os.path.join(vs_dir, rel), "r", encoding="utf-8") as f:
            data = json.load(f)
        check(f"vscode_{rel}", isinstance(data, dict), f"invalid {rel}")

    # 2. Naag Studio startup smoke test on Windows
    if os.name == "nt":
        studio_exe = os.path.join(ROOT, "bin", "naag_idle.exe")
        ex1 = os.path.join(ROOT, "examples", "01_basics.ng")
        if os.path.exists(studio_exe):
            p = subprocess.Popen([studio_exe, ex1], cwd=ROOT)
            time.sleep(1.0)
            alive = p.poll() is None
            p.terminate()
            try:
                p.wait(timeout=3)
            except subprocess.TimeoutExpired:
                p.kill()
            check("naag_studio_startup", alive, "naag_idle.exe exited prematurely")

    # 3. Phase 2 example projects
    for rel in [
        "examples/projects/student_management/student_mgmt.ng",
        "examples/projects/file_utility/file_util.ng",
        "examples/projects/full_app_with_packages/src/main.ng",
    ]:
        res = run_cmd([os.path.join(ROOT, rel)], timeout=10)
        check(f"phase2_example_{os.path.basename(rel)}", res.returncode == 0, res.stderr.decode("utf-8", "replace"))

    # 4. JSON API backend example (/health)
    api_ng = os.path.join(ROOT, "examples/projects/json_api_backend/api_server.ng")
    api_proc = subprocess.Popen([NVM, api_ng], cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    try:
        api_ok = False
        for _ in range(25):
            try:
                with socket.create_connection(("127.0.0.1", 8090), timeout=1.0) as s:
                    s.sendall(b"GET /health HTTP/1.1\r\nHost: localhost\r\n\r\n")
                    chunks = []
                    while True:
                        d = s.recv(4096)
                        if not d:
                            break
                        chunks.append(d)
                    resp = b"".join(chunks)
                    api_ok = (b"200 OK" in resp and b'"status": "ok"' in resp)
                    break
            except OSError:
                time.sleep(0.1)
        check("phase2_example_json_api_backend", api_ok, "GET /health failed")
    finally:
        api_proc.terminate()
        try:
            api_proc.wait(timeout=3)
        except subprocess.TimeoutExpired:
            api_proc.kill()


def test_examples():
    print("\n=== 5. Existing Examples ===")
    for ex in ["01_basics.ng", "02_logic_loops.ng", "03_functions_lists.ng", "07_ai_ml_demo.ng", "08_kids_easy_mode.ng", "09_full_power_demo.ng"]:
        res = run_cmd([os.path.join(ROOT, "examples", ex)], timeout=20)
        check(f"example_{ex}", res.returncode == 0, res.stderr.decode("utf-8", errors="replace"))

    # 04_csv_and_web.ng starts an HTTP server on port 8080; verify CSV/math output before timeout
    try:
        res = run_cmd([os.path.join(ROOT, "examples", "04_csv_and_web.ng")], timeout=3)
        out = res.stdout.decode("utf-8", errors="replace").replace("\r\n", "\n")
        check("example_04_csv_and_web.ng", "Toppers (Marks > 80): 3" in out, out)
    except subprocess.TimeoutExpired as te:
        out = (te.stdout or b"").decode("utf-8", errors="replace")
        check("example_04_csv_and_web.ng (server timeout)", "Toppers (Marks > 80): 3" in out and "Naag Web Server chal raha hai" in out, out)


def main():
    if not os.path.exists(NVM):
        print(f"ERROR: Missing executable at {NVM}")
        return 1
    tmp = tempfile.mkdtemp(prefix="naag_test_")
    try:
        test_ng_suites()
        test_negative_cases(tmp)
        test_bytecode_and_malformed(tmp)
        test_repl_and_debugger()
        test_edge_control_flow_and_paths(tmp)
        test_http_server(tmp)
        test_project_and_package_manager(tmp)
        test_studio_and_vscode()
        test_examples()
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
        for tmp_file in ["tests/tmp_io.txt", "tests/tmp_top.csv"]:
            fp = os.path.join(ROOT, tmp_file)
            if os.path.exists(fp):
                os.remove(fp)

    print(f"\n=== SUMMARY: {passed} passed, {failed} failed ===")
    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
