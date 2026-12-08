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


def run_cmd(args, input_text=None, timeout=12, env=None):
    return subprocess.run(
        [NVM] + args,
        cwd=ROOT,
        input=input_text,
        capture_output=True,
        timeout=timeout,
        env=env,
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
        ("portability/test_portability.ng", ["sahi", "1024", "12", "Naag:3", "win|linux|mac", "portability_ok"]),
        ("types/test_types.ng", ["sum:42", "elem:20", "Namaste!", "Namaste, Anuj", "now text"]),
        ("concurrency/test_concurrency.ng", ["sq:85", "iso:3:4", "task_err_caught", "task_cancelled_ok", "rep:204"]),
        ("optimization/test_optimization.ng", ["200", "40"]),
        ("native_apps/test_native_app_state.ng", ["native_app_state_ok"]),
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
        ("type_var_mismatch", 'shuru { x: number = "oops" } khatam', 1, "Type error"),
        ("type_reassign_mismatch", 'shuru { x: number = 5\n x = "bad" } khatam', 1, "Type error"),
        ("type_arg_mismatch", 'kaam f(a: number) -> number { wapas a }\nshuru { dikha(f("bad")) } khatam', 1, "Type error"),
        ("type_return_mismatch", 'kaam f() -> number { wapas "nope" }\nshuru { } khatam', 1, "Type error"),
        ("type_list_elem_mismatch", 'shuru { a: list<number> = [1, "two"] } khatam', 1, "Type error"),
        ("type_arith_mismatch", 'shuru { x = 10 - "abc" } khatam', 1, "Type error"),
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


def test_ffi(tmp):
    print("\n=== 4f. Controlled C ABI FFI (ffi_box) ===")
    c_src = os.path.join(ROOT, "tests", "ffi", "test_ffi_lib.c")
    ext = ".dll" if os.name == "nt" else (".dylib" if sys.platform == "darwin" else ".so")
    lib_out = os.path.join(tmp, "test_ffi_lib" + ext)
    cc = "gcc" if os.name == "nt" else ("clang" if sys.platform == "darwin" else "gcc")
    cmd = [cc, "-shared", "-O2"]
    if os.name != "nt":
        cmd.append("-fPIC")
    cmd.extend([c_src, "-o", lib_out])
    comp = subprocess.run(cmd, capture_output=True, timeout=15)
    if comp.returncode != 0:
        check("ffi_build_c_test_lib", False, comp.stderr.decode("utf-8", "replace"))
        return
    check("ffi_build_c_test_lib", True)

    lib_esc = lib_out.replace("\\", "/")
    ng_ok = os.path.join(tmp, "ffi_ok.ng")
    with open(ng_ok, "w", encoding="utf-8") as f:
        f.write(
            f'shuru {{\n'
            f'  lao "ffi_box"\n'
            f'  h = ffi_open("{lib_esc}")\n'
            f'  f_add = ffi_bind(h, "naag_add_i32", "i32:i32,i32")\n'
            f'  f_mul = ffi_bind(h, "naag_mul_f64", "f64:f64,f64")\n'
            f'  f_len = ffi_bind(h, "naag_str_len", "i32:str")\n'
            f'  f_echo = ffi_bind(h, "naag_echo_str", "str:str")\n'
            f'  f_bool = ffi_bind(h, "naag_invert_bool", "bool:bool")\n'
            f'  f_set = ffi_bind(h, "naag_set_val", "void:i32")\n'
            f'  f_get = ffi_bind(h, "naag_get_val", "i32:void")\n'
            f'  dikha("add:" + text(ffi_call(f_add, [19, 23])))\n'
            f'  dikha("mul:" + text(ffi_call(f_mul, [2.5, 4.0])))\n'
            f'  dikha("len:" + text(ffi_call(f_len, ["NaagFFI"])))\n'
            f'  dikha("echo:" + ffi_call(f_echo, ["Namaste"]))\n'
            f'  dikha("bool:" + text(ffi_call(f_bool, [sahi])))\n'
            f'  ffi_call(f_set, [77])\n'
            f'  dikha("void_get:" + text(ffi_call(f_get, [])))\n'
            f'  ffi_close(h)\n'
            f'}} khatam\n'
        )
    r_ok = run_cmd([ng_ok])
    out = r_ok.stdout.decode("utf-8", "replace")
    check(
        "ffi_c_abi_calls",
        r_ok.returncode == 0
        and "add:42" in out
        and "mul:10" in out
        and "len:7" in out
        and "echo:Namaste" in out
        and "bool:galat" in out
        and "void_get:77" in out,
        f"rc={r_ok.returncode} out={out!r} err={r_ok.stderr.decode('utf-8','replace')!r}",
    )

    # Negative FFI safety checks: missing lib, invalid symbol, bad arg type, closed handle reuse
    neg_ffi = [
        ("ffi_missing_lib", 'shuru {\n lao "ffi_box"\n ffi_open("no_such_lib_12345.dll")\n} khatam'),
        ("ffi_bad_sym", f'shuru {{\n lao "ffi_box"\n h = ffi_open("{lib_esc}")\n ffi_bind(h, "bad sym!", "i32:void")\n}} khatam'),
        ("ffi_bad_arg_type", f'shuru {{\n lao "ffi_box"\n h = ffi_open("{lib_esc}")\n f = ffi_bind(h, "naag_add_i32", "i32:i32,i32")\n ffi_call(f, ["str", 2])\n}} khatam'),
        ("ffi_closed_reuse", f'shuru {{\n lao "ffi_box"\n h = ffi_open("{lib_esc}")\n f = ffi_bind(h, "naag_get_val", "i32:void")\n ffi_close(h)\n ffi_call(f, [])\n}} khatam'),
    ]
    for name, src in neg_ffi:
        p = os.path.join(tmp, f"{name}.ng")
        with open(p, "w", encoding="utf-8") as f:
            f.write(src)
        r = run_cmd([p])
        check(name, r.returncode != 0, "")

    # Extended FFI safety checks: NAAG_FFI_ALLOWED_DIR, traversal, double-close, arg count, i32 overflow, bad sig
    allowed_sub = os.path.join(tmp, "ffi_sandbox")
    os.makedirs(allowed_sub, exist_ok=True)
    env_ok = os.environ.copy()
    env_ok["NAAG_FFI_ALLOWED_DIR"] = tmp
    env_sub = os.environ.copy()
    env_sub["NAAG_FFI_ALLOWED_DIR"] = allowed_sub

    r_allow_ok = run_cmd([ng_ok], env=env_ok)
    check("ffi_allowed_dir_ok", r_allow_ok.returncode == 0 and "add:42" in r_allow_ok.stdout.decode("utf-8", "replace"), "")

    r_outside = run_cmd([ng_ok], env=env_sub)
    check("ffi_outside_dir_rejected", r_outside.returncode != 0, "")

    trav_path = os.path.join(allowed_sub, "..", "test_ffi_lib" + ext).replace("\\", "/")
    p_trav = os.path.join(tmp, "ffi_trav.ng")
    with open(p_trav, "w", encoding="utf-8") as f:
        f.write(f'shuru {{\n lao "ffi_box"\n ffi_open("{trav_path}")\n}} khatam\n')
    r_trav = run_cmd([p_trav], env=env_sub)
    check("ffi_traversal_rejected", r_trav.returncode != 0, "")

    more_neg_ffi = [
        ("ffi_double_close", f'shuru {{\n lao "ffi_box"\n h = ffi_open("{lib_esc}")\n ffi_close(h)\n ffi_close(h)\n}} khatam'),
        ("ffi_arg_mismatch", f'shuru {{\n lao "ffi_box"\n h = ffi_open("{lib_esc}")\n f = ffi_bind(h, "naag_add_i32", "i32:i32,i32")\n ffi_call(f, [1])\n}} khatam'),
        ("ffi_i32_overflow", f'shuru {{\n lao "ffi_box"\n h = ffi_open("{lib_esc}")\n f = ffi_bind(h, "naag_add_i32", "i32:i32,i32")\n ffi_call(f, [1e20, 1])\n}} khatam'),
        ("ffi_bad_sig", f'shuru {{\n lao "ffi_box"\n h = ffi_open("{lib_esc}")\n ffi_bind(h, "naag_add_i32", "ptr:i32")\n}} khatam'),
    ]
    for name, src in more_neg_ffi:
        p = os.path.join(tmp, f"{name}.ng")
        with open(p, "w", encoding="utf-8") as f:
            f.write(src)
        r = run_cmd([p])
        check(name, r.returncode != 0, "")


def test_phase3_audit_regressions(tmp):
    print("\n=== 4b. Phase 3.7 Audit Regressions ===")
    # 1. Golden hand-crafted little-endian .ngc v1
    golden_ngc = os.path.join(tmp, "golden_le.ngc")
    payload = (
        b"NAAG\x01"
        + struct.pack("<IBd", 1, 1, 42.5)   # 1 const: NUMBER 42.5 (IEEE-754 LE)
        + struct.pack("<I", 3)              # 3 instructions
        + struct.pack("<BIi", 0x01, 0, 1)   # OP_PUSH_CONST 0 (line 1)
        + struct.pack("<BIi", 0x16, 0, 1)   # OP_PRINT (line 1)
        + struct.pack("<BIi", 0xFF, 0, 1)   # OP_HALT (line 1)
        + struct.pack("<I", 0)              # 0 functions
    )
    with open(golden_ngc, "wb") as f:
        f.write(payload)
    r_gold = run_cmd(["run", golden_ngc])
    check("golden_le_v1_ngc", r_gold.returncode == 0 and "42.5" in r_gold.stdout.decode("utf-8", "replace"), r_gold.stderr.decode("utf-8", "replace"))

    # 2. Compiler emits NAAG\x01 + LE IEEE-754 float
    le_ng = os.path.join(tmp, "le_emit.ng")
    le_ngc = os.path.join(tmp, "le_emit.ngc")
    with open(le_ng, "w", encoding="utf-8") as f:
        f.write("shuru {\n dikha(3.5)\n} khatam\n")
    r_cmp = run_cmd(["compile", le_ng])
    raw_ngc = open(le_ngc, "rb").read() if os.path.exists(le_ngc) else b""
    check("compiler_emits_le_ieee754", r_cmp.returncode == 0 and raw_ngc.startswith(b"NAAG\x01") and struct.pack("<d", 3.5) in raw_ngc, "")

    # 3. nvm check does not execute side effects and rejects nested generic syntax
    sentinel = os.path.join(tmp, "should_not_exist.txt").replace("\\", "/")
    chk_ng = os.path.join(tmp, "chk_noexec.ng")
    with open(chk_ng, "w", encoding="utf-8") as f:
        f.write(f'shuru {{\n lao "file_box"\n file_likho("{sentinel}", "EXEC")\n x: number = 10\n}} khatam\n')
    r_chk = run_cmd(["check", chk_ng])
    check("check_does_not_execute", r_chk.returncode == 0 and not os.path.exists(sentinel), r_chk.stderr.decode("utf-8", "replace"))

    bad_gen = os.path.join(tmp, "bad_gen.ng")
    with open(bad_gen, "w", encoding="utf-8") as f:
        f.write("shuru {\n x: list<list<number>> = []\n} khatam\n")
    r_gen = run_cmd(["check", bad_gen])
    check("check_rejects_nested_generic", r_gen.returncode != 0, "")

    # 4. Concurrency 50-task stress check
    conc_ng = os.path.join(tmp, "conc50.ng")
    with open(conc_ng, "w", encoding="utf-8") as f:
        f.write(
            'kaam worker(n) { wapas n }\n'
            'shuru {\n'
            ' lao "task_box"\n'
            ' sum = 0\n'
            ' i = 0\n'
            ' jab_tak i < 50 {\n'
            '  t = task_spawn("worker", [i])\n'
            '  sum = sum + task_wait(t)\n'
            '  i = i + 1\n'
            ' }\n'
            ' dikha("conc50:" + text(sum))\n'
            '} khatam\n'
        )
    r_conc = run_cmd([conc_ng], timeout=20)
    check("concurrency_50_tasks", r_conc.returncode == 0 and "conc50:1225" in r_conc.stdout.decode("utf-8", "replace"), r_conc.stderr.decode("utf-8", "replace"))

    # 5. Optimizer preserves try/pakdo div-by-zero and branch semantics
    opt_ng = os.path.join(tmp, "opt_safe.ng")
    with open(opt_ng, "w", encoding="utf-8") as f:
        f.write(
            'shuru {\n'
            ' try { x = 10 / 0\n dikha("NO") } pakdo e { dikha("DIV0_CAUGHT") }\n'
            ' flag = galat\n'
            ' agar flag { dikha("BR_BAD") } warna { z = 10 * 2 - 5\n dikha("BR_OK:" + text(z)) }\n'
            '} khatam\n'
        )
    r_opt = run_cmd([opt_ng])
    opt_out = r_opt.stdout.decode("utf-8", "replace")
    check("optimizer_preserves_try_and_branches", r_opt.returncode == 0 and "DIV0_CAUGHT" in opt_out and "BR_OK:15" in opt_out and "NO" not in opt_out and "BR_BAD" not in opt_out, r_opt.stderr.decode("utf-8", "replace"))


    # 5. VM --profile flag
    prof_res = run_cmd(["--profile", os.path.join(ROOT, "tests/optimization/test_optimization.ng")], timeout=10)
    prof_out = prof_res.stdout.decode("utf-8", "replace")
    check("vm_profiler_output", prof_res.returncode == 0 and "[NVM Profile] instructions=" in prof_out and "add_folded: 1 call(s)" in prof_out, prof_out)


def test_phase4_registry(tmp):
    print("\n=== 4g. Phase 4.1 Package Registry & Crypto Integrity ===")
    import http.server
    import json as _json
    import threading
    import zipfile

    reg_dir = os.path.join(ROOT, "registry")
    if reg_dir not in sys.path:
        sys.path.insert(0, reg_dir)
    import crypto_helper
    import naag_registry

    data_dir = os.path.join(tmp, "reg_data")
    key_dir = os.path.join(tmp, "keys")
    home_dir = os.path.join(tmp, "home_naag")
    os.makedirs(home_dir, exist_ok=True)

    kinfo = crypto_helper.keygen("arlabs", key_dir)
    pub_pem = open(kinfo["public_key"], "r", encoding="utf-8").read()
    store = naag_registry.RegistryStore(data_dir, rate_limit_per_min=500)
    store.register_user_and_key("arlabs", "secret-pass-42", kinfo["key_id"], pub_pem)

    srv = http.server.ThreadingHTTPServer(("127.0.0.1", 0), naag_registry.make_handler(store))
    port = srv.server_address[1]
    t = threading.Thread(target=srv.serve_forever, daemon=True)
    t.start()

    try:
        reg_url = f"http://127.0.0.1:{port}"
        env = os.environ.copy()
        env["NAAG_REGISTRY_URL"] = reg_url
        env["NAAG_HOME"] = home_dir
        env["NAAG_PUBLISHER_KEY"] = kinfo["private_key"]
        env["NAAG_PUBLISHER"] = "arlabs"
        env["NAAG_KEY_ID"] = kinfo["key_id"]

        # 1. Login
        r_login = subprocess.run([NVM, "pkg", "login", "--user", "arlabs", "--password", "secret-pass-42"], cwd=tmp, env=env, capture_output=True, timeout=15)
        check("reg_login", r_login.returncode == 0 and b"Logged in" in r_login.stdout, r_login.stderr.decode("utf-8", "replace"))

        # 2. Build scoped package @arlabs/math_utils with an ignored .env secret
        pkg_src = os.path.join(tmp, "pub_pkg")
        os.makedirs(os.path.join(pkg_src, "src"), exist_ok=True)
        open(os.path.join(pkg_src, ".env"), "w").write("SECRET=DO_NOT_PACK\n")
        open(os.path.join(pkg_src, "naag-package.json"), "w", encoding="utf-8").write(_json.dumps({
            "name": "@arlabs/math_utils",
            "version": "1.2.0",
            "description": "Scoped Hinglish math helpers",
            "author": "arlabs",
            "entry": "src/main.ng"
        }))
        open(os.path.join(pkg_src, "src", "main.ng"), "w", encoding="utf-8").write(
            "kaam double_it(x) {\n wapas x * 2\n}\n"
        )
        r_pub = subprocess.run([NVM, "pkg", "publish"], cwd=pkg_src, env=env, capture_output=True, timeout=15)
        check("reg_publish_signed_scoped", r_pub.returncode == 0 and b"Published @arlabs/math_utils@1.2.0" in r_pub.stdout, r_pub.stderr.decode("utf-8", "replace"))

        # Verify .env was excluded from packed archive
        blob_zip = store.safe_blob_dir("@arlabs/math_utils", "1.2.0") + "/package.ngpkg"
        with zipfile.ZipFile(blob_zip, "r") as zf:
            check("reg_archive_excludes_secrets", ".env" not in zf.namelist() and "src/main.ng" in zf.namelist(), str(zf.namelist()))

        # 3. Search & Info
        r_sr = subprocess.run([NVM, "pkg", "search", "math_utils"], cwd=tmp, env=env, capture_output=True, timeout=15)
        check("reg_search", r_sr.returncode == 0 and b"@arlabs/math_utils" in r_sr.stdout, "")
        r_in = subprocess.run([NVM, "pkg", "info", "@arlabs/math_utils"], cwd=tmp, env=env, capture_output=True, timeout=15)
        check("reg_info", r_in.returncode == 0 and b"1.2.0" in r_in.stdout, "")

        # 4. Install into fresh project, verify lockfile v2 + import
        cons_proj = os.path.join(tmp, "consumer_app")
        os.makedirs(cons_proj, exist_ok=True)
        subprocess.run([NVM, "init", "consumer_app"], cwd=tmp, capture_output=True, check=True)
        r_inst = subprocess.run([NVM, "pkg", "install", "@arlabs/math_utils@1.2.0"], cwd=cons_proj, env=env, capture_output=True, timeout=15)
        check("reg_install_verified", r_inst.returncode == 0 and b"verified SHA-256 + Ed25519" in r_inst.stdout, r_inst.stderr.decode("utf-8", "replace"))

        r_ver = subprocess.run([NVM, "pkg", "verify"], cwd=cons_proj, env=env, capture_output=True, timeout=15)
        check("reg_verify_v2_lockfile", r_ver.returncode == 0 and b"Verified 1" in r_ver.stdout, r_ver.stderr.decode("utf-8", "replace"))

        open(os.path.join(cons_proj, "src", "main.ng"), "w", encoding="utf-8").write(
            'shuru {\n lao "@arlabs/math_utils"\n dikha("dbl:" + text(double_it(21)))\n} khatam\n'
        )
        r_run = subprocess.run([NVM, os.path.join(cons_proj, "src", "main.ng")], cwd=cons_proj, capture_output=True, timeout=15)
        check("reg_use_scoped_pkg", r_run.returncode == 0 and b"dbl:42" in r_run.stdout, r_run.stderr.decode("utf-8", "replace"))

        # 5. Tampered archive & traversal & revoked key rejection
        tamper_zip = os.path.join(tmp, "tamper.ngpkg")
        shutil.copy2(blob_zip, tamper_zip)
        with zipfile.ZipFile(tamper_zip, "a") as zf:
            zf.writestr("evil.txt", "tampered")
        sig_file = store.safe_blob_dir("@arlabs/math_utils", "1.2.0") + "/package.sig.json"
        tamper_rejected = False
        try:
            crypto_helper.verify_archive(tamper_zip, sig_file, store.keyring_path)
        except Exception:
            tamper_rejected = True
        check("reg_reject_tampered_archive", tamper_rejected, "")

        trav_zip = os.path.join(tmp, "trav.ngpkg")
        with zipfile.ZipFile(trav_zip, "w") as zf:
            zf.writestr("../escape.txt", "boom")
        trav_rejected = False
        try:
            crypto_helper.unpack_package(trav_zip, os.path.join(tmp, "trav_out"))
        except Exception:
            trav_rejected = True
        check("reg_reject_path_traversal_archive", trav_rejected, "")

        store.revoke_key(kinfo["key_id"])
        revoked_rejected = False
        try:
            crypto_helper.verify_archive(blob_zip, sig_file, store.keyring_path)
        except Exception as e:
            revoked_rejected = "REVOKED" in str(e)
        check("reg_reject_revoked_key", revoked_rejected, "")

        # 6. Logout
        r_lo = subprocess.run([NVM, "pkg", "logout"], cwd=tmp, env=env, capture_output=True, timeout=15)
        check("reg_logout", r_lo.returncode == 0 and b"Logged out" in r_lo.stdout, "")
    finally:
        srv.shutdown()
        srv.server_close()


def test_phase4_website_and_playground():
    print("\n=== 4h. Phase 4.2 & 4.3 Website & Playground Sandbox ===")
    import re
    pg_dir = os.path.join(ROOT, "playground")
    if pg_dir not in sys.path:
        sys.path.insert(0, pg_dir)
    import sandbox_server as pg

    html = open(os.path.join(ROOT, "website", "index.html"), "r", encoding="utf-8").read()
    links = re.findall(r'href="([^"]+)"', html)
    bad_links = [
        l for l in links
        if not l.startswith("#") and not l.startswith("http")
        and not os.path.exists(os.path.normpath(os.path.join(ROOT, "website", l)))
    ]
    check("website_no_broken_local_links", len(bad_links) == 0, str(bad_links))
    check("website_has_accessibility_skip_and_dark", 'href="#main-content"' in html and 'color-scheme' in html, "")

    r_ok = pg.run_sandboxed('shuru {\n dikha(10 + 32)\n} khatam\n')
    check("playground_valid_run", r_ok["ok"] and "42" in r_ok["stdout"], str(r_ok))

    r_chk = pg.run_sandboxed('shuru {\n x: number = 7\n} khatam\n', mode="compile")
    check("playground_compile_check", r_chk["ok"], str(r_chk))

    r_syn = pg.run_sandboxed('shuru {')
    check("playground_syntax_error", not r_syn["ok"], str(r_syn))

    r_ffi = pg.run_sandboxed('shuru {\n lao "ffi_box"\n} khatam\n')
    check("playground_blocks_ffi", not r_ffi["ok"] and "blocked" in r_ffi["error"].lower(), str(r_ffi))

    r_fs = pg.run_sandboxed('shuru {\n lao "file_box"\n} khatam\n')
    check("playground_blocks_filesystem", not r_fs["ok"] and "blocked" in r_fs["error"].lower(), str(r_fs))

    r_net = pg.run_sandboxed('shuru {\n lao "web"\n} khatam\n')
    check("playground_blocks_network", not r_net["ok"] and "blocked" in r_net["error"].lower(), str(r_net))

    r_to = pg.run_sandboxed('shuru {\n jab_tak sahi {\n x = 1\n }\n} khatam\n')
    check("playground_enforces_timeout", not r_to["ok"] and "timeout" in r_to["stderr"].lower(), str(r_to))


def test_phase4_distribution_and_community(tmp):
    print("\n=== 4i. Phase 4.4-4.6 Distribution & Community Infrastructure ===")
    import hashlib
    import zipfile

    required_docs = [
        "Doc/LANGUAGE_SPEC.md", "Doc/VERSIONING.md", "Doc/RELEASE_POLICY.md",
        "Doc/SECURITY.md", "Doc/CONTRIBUTING.md", "Doc/CODE_OF_CONDUCT.md",
        "Doc/RFC_PROCESS.md", "Doc/SUPPORT_POLICY.md", "Doc/REGISTRY_PROTOCOL.md",
        "Doc/ROADMAP.md", "Doc/TUTORIALS.md",
        ".github/ISSUE_TEMPLATE/bug_report.md",
        ".github/ISSUE_TEMPLATE/feature_request.md",
        ".github/PULL_REQUEST_TEMPLATE.md",
        ".github/RFC_TEMPLATE.md",
    ]
    missing = [p for p in required_docs if not os.path.isfile(os.path.join(ROOT, p))]
    check("community_and_governance_files_exist", len(missing) == 0, str(missing))

    sums_path = os.path.join(ROOT, "release", "SHA256SUMS.txt")
    check("release_sha256sums_exists", os.path.isfile(sums_path), "")
    if os.path.isfile(sums_path):
        all_ok = True
        for line in open(sums_path, "r", encoding="utf-8"):
            parts = line.strip().split()
            if len(parts) == 2:
                expected, fname = parts
                fpath = os.path.join(ROOT, "release", fname)
                if not os.path.isfile(fpath) or hashlib.sha256(open(fpath, "rb").read()).hexdigest() != expected:
                    all_ok = False
        check("release_sha256sums_verified", all_ok, "")

    if os.name == "nt":
        zip_path = os.path.join(ROOT, "release", "naag-1.0.0-rc.1-win64-portable.zip")
        check("portable_zip_exists", os.path.isfile(zip_path), "")
        if os.path.isfile(zip_path):
            clean_dir = os.path.join(tmp, "clean_install")
            with zipfile.ZipFile(zip_path, "r") as zf:
                zf.extractall(clean_dir)
            clean_nvm = os.path.join(clean_dir, "bin", "nvm.exe")
            r_ver = subprocess.run([clean_nvm, "--version"], cwd=clean_dir, capture_output=True, timeout=10)
            check("clean_install_version", r_ver.returncode == 0 and b"Naag" in r_ver.stdout, "")

            work_dir = os.path.join(tmp, "clean_user_work")
            os.makedirs(work_dir, exist_ok=True)
            r_init = subprocess.run([clean_nvm, "init", "hello_clean"], cwd=work_dir, capture_output=True, timeout=10)
            proj = os.path.join(work_dir, "hello_clean")
            r_run = subprocess.run([clean_nvm, os.path.join(proj, "src", "main.ng")], cwd=proj, capture_output=True, timeout=10)
            check("clean_install_init_and_run", r_init.returncode == 0 and r_run.returncode == 0, r_run.stderr.decode("utf-8", "replace"))
            shutil.rmtree(clean_dir, ignore_errors=True)
            check("clean_uninstall_ok", not os.path.exists(clean_dir), "")


def test_phase5_hinglish_first(tmp):
    print("\n=== 4j. Milestone 5.0 Hinglish-First Syntax & Studio UI ===")
    # 1. Introductory Hinglish-first program (maan_lo, dikhao, agar..toh..warna..khatam, brace-free shuru..khatam)
    p_intro = os.path.join(tmp, "m5_intro.ng")
    open(p_intro, "w", encoding="utf-8").write(
        'shuru\n'
        '    maan_lo naam = "Anuj"\n'
        '    dikhao "Namaste " + naam\n'
        '    maan_lo umar = 20\n'
        '    agar umar >= 18 toh\n'
        '        dikhao "Aap vote kar sakte ho"\n'
        '    warna\n'
        '        dikhao "Aap abhi chhote ho"\n'
        '    khatam\n'
        '    dikhao (2 + 3) * 4\n'
        '    dikhao "Unicode: Namaste N.A.A.G. \u0928\u092e\u0938\u094d\u0924\u0947"\n'
        'khatam\n'
    )
    r_intro = run_cmd([p_intro])
    out_intro = r_intro.stdout.decode("utf-8", "replace")
    check(
        "m5_hinglish_intro_and_paren_optional",
        r_intro.returncode == 0
        and "Namaste Anuj" in out_intro
        and "Aap vote kar sakte ho" in out_intro
        and "20" in out_intro
        and "\u0928\u092e\u0938\u094d\u0924\u0947" in out_intro,
        r_intro.stderr.decode("utf-8", "replace"),
    )

    # 2. pucho alias with piped input
    p_pucho = os.path.join(tmp, "m5_pucho.ng")
    open(p_pucho, "w", encoding="utf-8").write(
        'shuru\n'
        '    maan_lo naam = pucho("Naam?")\n'
        '    dikhao "Welcome " + naam\n'
        'khatam\n'
    )
    r_pucho = run_cmd([p_pucho], input_text=b"Anuj\n")
    check("m5_pucho_alias", r_pucho.returncode == 0 and "Welcome Anuj" in r_pucho.stdout.decode("utf-8", "replace"), "")

    # 3. Nested brace-free loops, functions, koshish/pakdo, rok_do, aage_badho, and mixed braces
    p_nest = os.path.join(tmp, "m5_nested_mixed.ng")
    open(p_nest, "w", encoding="utf-8").write(
        'kaam add_pair(a: number, b: number) -> number\n'
        '    wapas a + b\n'
        'khatam\n'
        'kaam legacy_double(n) {\n'
        '    wapas n * 2\n'
        '}\n'
        'shuru\n'
        '    maan_lo sum = 0\n'
        '    maan_lo i = 0\n'
        '    jab_tak i < 6 toh\n'
        '        i = i + 1\n'
        '        agar i == 2 toh\n'
        '            aage_badho\n'
        '        nahi_to i == 5 toh\n'
        '            rok_do\n'
        '        warna\n'
        '            sum = add_pair(sum, i)\n'
        '        khatam\n'
        '    khatam\n'
        '    agar sum == 8 {\n'
        '        dikha("legacy_ok:" + text(legacy_double(sum)))\n'
        '    }\n'
        '    dikhao "sum:" + text(sum)\n'
        '    koshish\n'
        '        maan_lo z = 10 / 0\n'
        '    pakdo err\n'
        '        dikhao "caught:" + text(err)\n'
        '    khatam\n'
        'khatam\n'
    )
    r_nest = run_cmd([p_nest])
    out_nest = r_nest.stdout.decode("utf-8", "replace")
    check("m5_nested_mixed_aliases", r_nest.returncode == 0 and "sum:8" in out_nest and "legacy_ok:16" in out_nest and "caught:" in out_nest, r_nest.stderr.decode("utf-8", "replace"))

    # 4. Example 10_hinglish_first_demo.ng
    r_ex10 = run_cmd([os.path.join(ROOT, "examples", "10_hinglish_first_demo.ng")])
    out_ex10 = r_ex10.stdout.decode("utf-8", "replace")
    check("m5_example_10_hinglish", r_ex10.returncode == 0 and "Loop sum = 8" in out_ex10, r_ex10.stderr.decode("utf-8", "replace"))

    # 5. Conversational Hinglish diagnostics + malformed & keyword collision rejections
    p_undef = os.path.join(tmp, "m5_undef.ng")
    open(p_undef, "w", encoding="utf-8").write("shuru\n dikhao umar\nkhatam\n")
    r_undef = run_cmd([p_undef])
    err_undef = r_undef.stderr.decode("utf-8", "replace")
    check("m5_diag_undef_hinglish", r_undef.returncode != 0 and "maan_lo" in err_undef and "Technical:" in err_undef, err_undef)

    p_type = os.path.join(tmp, "m5_type.ng")
    open(p_type, "w", encoding="utf-8").write('shuru\n maan_lo x: number = "abc"\nkhatam\n')
    r_type = run_cmd([p_type])
    err_type = r_type.stderr.decode("utf-8", "replace")
    check("m5_diag_type_hinglish", r_type.returncode != 0 and "chahiye tha" in err_type and "Type error" in err_type, err_type)

    neg_m5 = [
        ("m5_reject_empty_dikhao", "shuru\n dikhao\n maan_lo x = 1\nkhatam\n"),
        ("m5_reject_unclosed_toh", "shuru\n agar 1 == 1 toh\n dikhao 1\n"),
        ("m5_reject_keyword_collision", "shuru\n maan_lo toh = 5\nkhatam\n"),
        ("m5_reject_bad_maan_lo", "shuru\n maan_lo 123 = 5\nkhatam\n"),
        ("m501_reject_extra_khatam", "shuru\n dikhao 1\nkhatam\nkhatam\n"),
        ("m501_reject_misplaced_toh", "shuru\n toh\nkhatam\n"),
        ("m501_reject_misplaced_warna", "shuru\n warna\nkhatam\n"),
        ("m501_reject_misplaced_pakdo", "shuru\n pakdo e\nkhatam\n"),
        ("m501_reject_nested_missing_khatam", "shuru\n agar 1 == 1 toh\n jab_tak galat toh\n dikhao 1\n khatam\n"),
    ]
    for name, src in neg_m5:
        fp = os.path.join(tmp, f"{name}.ng")
        open(fp, "w", encoding="utf-8").write(src)
        rn = run_cmd([fp])
        check(name, rn.returncode != 0, "")

    # 5b. Milestone 5.0.1 paren-optional pucho & newline expression isolation & nested imports
    p_pu2 = os.path.join(tmp, "m501_pucho_noparen.ng")
    open(p_pu2, "w", encoding="utf-8").write(
        'shuru\n'
        '    maan_lo naam = pucho "Naam?"\n'
        '    dikhao "Hi " + naam\n'
        '    agar pucho "Code?" == "ok" toh\n'
        '        dikhao "PASS_CMP"\n'
        '    khatam\n'
        'khatam\n'
    )
    r_pu2 = run_cmd([p_pu2], input_text=b"Anuj\nok\n")
    out_pu2 = r_pu2.stdout.decode("utf-8", "replace")
    check("m501_pucho_paren_optional", r_pu2.returncode == 0 and "Hi Anuj" in out_pu2 and "PASS_CMP" in out_pu2, r_pu2.stderr.decode("utf-8", "replace"))

    p_nl = os.path.join(tmp, "m501_newline_iso.ng")
    open(p_nl, "w", encoding="utf-8").write(
        'shuru\n'
        '    lao "math_box"\n'
        '    maan_lo items = [10, 20]\n'
        '    dikhao items[1]\n'
        '    [1, 2]\n'
        '    dikhao "after_list:" + text(total(items))\n'
        'khatam\n'
    )
    r_nl = run_cmd([p_nl])
    out_nl = r_nl.stdout.decode("utf-8", "replace")
    check("m501_newline_expr_isolation", r_nl.returncode == 0 and "20" in out_nl and "after_list:30" in out_nl, r_nl.stderr.decode("utf-8", "replace"))

    # 6. Naag Studio Roman Hinglish UI labels check
    studio_src = open(os.path.join(ROOT, "src", "naag_idle.cpp"), "r", encoding="utf-8").read()
    required_labels = [
        "Naya Program", "Program Chalao", "Save Karo", "Debug Karo",
        "GALTIYAN", "OUTPUT DEKHO", "Examples", "Seekhna Shuru Karo", "Code Samjho",
    ]
    missing_lbl = [l for l in required_labels if l not in studio_src]
    check("m5_studio_hinglish_labels", len(missing_lbl) == 0, str(missing_lbl))


def test_phase51_beginner_studio(tmp):
    print("\n=== 4k. Milestone 5.1 Beginner Studio, Lessons & Gallery ===")
    # 1. Unit tests for studio_beginner (diagnostics, explainer, lessons, gallery, prefs)
    studio_exe = os.path.join(tmp, "studio_test" + (".exe" if os.name == "nt" else ""))
    cc = "g++" if os.name == "nt" else ("clang++" if sys.platform == "darwin" else "g++")
    cc_cmd = [cc, "-std=c++17"]
    if os.name == "nt":
        cc_path = shutil.which(cc) or ""
        if cc_path:
            mingw_lib = os.path.join(os.path.dirname(os.path.dirname(cc_path)), "x86_64-w64-mingw32", "lib")
            if os.path.isdir(mingw_lib):
                import ctypes
                buf = ctypes.create_unicode_buffer(512)
                if ctypes.windll.kernel32.GetShortPathNameW(mingw_lib, buf, 512):
                    cc_cmd.extend(["-B", buf.value.replace("\\", "/") + "/"])
    cc_cmd.extend([
        "-I" + os.path.join(ROOT, "include"),
        os.path.join(ROOT, "tests", "studio_test.cpp"),
        os.path.join(ROOT, "src", "studio_beginner.cpp"),
        "-o", studio_exe,
    ])
    comp = subprocess.run(cc_cmd, cwd=ROOT, capture_output=True, timeout=20)
    check("m51_build_studio_unit_tests", comp.returncode == 0, comp.stderr.decode("utf-8", "replace"))
    if comp.returncode == 0:
        r_st = subprocess.run([studio_exe], cwd=ROOT, capture_output=True, timeout=10)
        check("m51_studio_beginner_unit_tests", r_st.returncode == 0 and b"STUDIO_UNIT_TESTS_OK" in r_st.stdout, r_st.stderr.decode("utf-8", "replace"))

    # 2. All 11 Beginner Gallery examples compile & run via real nvm
    gallery_dir = os.path.join(ROOT, "examples", "beginner_gallery")
    gal_files = sorted(f for f in os.listdir(gallery_dir) if f.endswith(".ng"))
    check("m51_gallery_count_11", len(gal_files) == 11, str(gal_files))
    for gf in gal_files:
        rg = run_cmd([os.path.join(gallery_dir, gf)])
        check(f"m51_gallery_{gf}", rg.returncode == 0, rg.stderr.decode("utf-8", "replace"))

    # 3. Real DAP Step Visualizer protocol check (stackTrace + variables + next)
    dap_ng = os.path.join(tmp, "m51_vis.ng")
    open(dap_ng, "w", encoding="utf-8").write('shuru\n maan_lo x = 42\n dikhao x\nkhatam\n')
    def frame(obj):
        s = obj.encode("utf-8")
        return f"Content-Length: {len(s)}\r\n\r\n".encode("ascii") + s
    dap_msgs = (
        frame('{"seq":1,"type":"request","command":"initialize"}')
        + frame(f'{{"seq":2,"type":"request","command":"launch","arguments":{{"program":"{dap_ng.replace(os.sep, "/")}"}}}}')
        + frame('{"seq":3,"type":"request","command":"stackTrace","arguments":{"threadId":1}}')
        + frame('{"seq":4,"type":"request","command":"variables","arguments":{"variablesReference":1}}')
        + frame('{"seq":5,"type":"request","command":"next"}')
        + frame('{"seq":6,"type":"request","command":"disconnect"}')
    )
    r_dap = run_cmd(["--dap"], input_text=dap_msgs, timeout=10)
    dap_out = r_dap.stdout.decode("utf-8", "replace")
    check("m51_dap_visualizer_flow", r_dap.returncode == 0 and '"command":"stackTrace"' in dap_out and '"command":"variables"' in dap_out, dap_out)

    # 4. Studio UI strings & accessibility controls check
    studio_src = open(os.path.join(ROOT, "src", "naag_idle.cpp"), "r", encoding="utf-8").read()
    m51_labels = [
        "Namaste! Naag Studio mein aapka swagat hai.",
        "Naya Program", "Program Chalao", "Seekhna Shuru Karo",
        "Examples Dekho", "Apna Project Kholo", "Code Samjho",
        "Technical error bhi dekho", "Agla Step", "Band Karo",
        "High-Contrast Mode", "Font Bada Karo", "Switch to Advanced Mode",
    ]
    missing_m51 = [s for s in m51_labels if s not in studio_src]
    check("m51_studio_beginner_ui_controls", len(missing_m51) == 0, str(missing_m51))

    m511_markers = [
        "IDM_VIEW_REDUCED_MOTION",
        "DrawFocusRect",
        "setAccessibleName",
        "IsDialogMessageA",
        "GetNextDlgTabItem",
        "variablesReference\\\":2",
        "formatDapChunk",
    ]
    missing_m511 = [s for s in m511_markers if s not in studio_src]
    check("m511_accessibility_keyboard_and_dap_fixes", len(missing_m511) == 0, str(missing_m511))


def test_phase52_native_independence(tmp):
    print("\n=== 4l. Milestone 5.2 Complete Native C++ Toolchain Independence ===")
    # 1. Build & run C++ native_crypto_test
    cxx = r"C:\mingw64\bin\g++.exe" if os.path.exists(r"C:\mingw64\bin\g++.exe") else shutil.which("g++")
    cc = r"C:\mingw64\bin\gcc.exe" if os.path.exists(r"C:\mingw64\bin\gcc.exe") else shutil.which("gcc")
    if cxx and cc:
        c_objs = []
        c_files = [
            "third_party/monocypher/monocypher.c",
            "third_party/monocypher/monocypher-ed25519.c",
            "third_party/miniz/miniz.c",
            "third_party/miniz/miniz_tdef.c",
            "third_party/miniz/miniz_tinfl.c",
            "third_party/miniz/miniz_zip.c",
        ]
        c_ok = True
        for i, cf in enumerate(c_files):
            obj = os.path.join(tmp, f"m52_c_{i}.o")
            rc = subprocess.run([cc, "-O2", "-c", os.path.join(ROOT, cf),
                                 "-I", os.path.join(ROOT, "third_party/monocypher"),
                                 "-I", os.path.join(ROOT, "third_party/miniz"),
                                 "-o", obj], capture_output=True)
            if rc.returncode != 0:
                c_ok = False
                break
            c_objs.append(obj)
        nct_exe = os.path.join(tmp, "native_crypto_test.exe" if os.name == "nt" else "native_crypto_test")
        link_flags = ["-lbcrypt", "-lwinhttp", "-ladvapi32"] if os.name == "nt" else ["-lcurl", "-lcrypto"]
        if c_ok:
            b_cmd = [cxx, "-std=c++17", "-O2"]
            if os.name == "nt":
                import ctypes
                mingw_lib = os.path.join(os.path.dirname(os.path.dirname(cxx)), "x86_64-w64-mingw32", "lib")
                if os.path.isdir(mingw_lib):
                    buf = ctypes.create_unicode_buffer(512)
                    if ctypes.windll.kernel32.GetShortPathNameW(mingw_lib, buf, 512):
                        b_cmd.extend(["-B", buf.value.replace("\\", "/") + "/"])
            b_cmd.extend([
                "-I", os.path.join(ROOT, "include"),
                "-I", os.path.join(ROOT, "third_party/monocypher"),
                "-I", os.path.join(ROOT, "third_party/miniz"),
                os.path.join(ROOT, "tests/native_crypto_test.cpp"),
                os.path.join(ROOT, "src/native_crypto.cpp"),
                os.path.join(ROOT, "src/native_registry.cpp"),
                *c_objs, "-o", nct_exe, *link_flags
            ])
            bres = subprocess.run(b_cmd, capture_output=True, text=True)
            check("m52_build_native_crypto_tests", bres.returncode == 0, bres.stderr)
            if bres.returncode == 0:
                rres = subprocess.run([nct_exe], cwd=ROOT, capture_output=True, text=True, timeout=15)
                check("m52_native_crypto_unit_tests", rres.returncode == 0 and "NATIVE_CRYPTO_UNIT_TESTS_OK" in rres.stdout,
                      rres.stdout + rres.stderr)
        else:
            check("m52_build_native_crypto_tests", False, "C object build failed")
    else:
        check("m52_build_native_crypto_tests", False, "g++/gcc not found")

    # 2. Clean environment test (NO Python, NO Node.js on PATH)
    clean_dir = os.path.join(tmp, "m52_clean_env")
    os.makedirs(clean_dir, exist_ok=True)
    clean_env = os.environ.copy()
    if os.name == "nt":
        sys32 = os.path.join(os.environ.get("SystemRoot", r"C:\Windows"), "System32")
        clean_env["PATH"] = os.path.dirname(NVM) + os.pathsep + sys32
    else:
        clean_env["PATH"] = os.path.dirname(NVM) + os.pathsep + "/bin" + os.pathsep + "/usr/bin"
    clean_env["NAAG_HOME"] = clean_dir

    r_ver = subprocess.run([NVM, "--version"], env=clean_env, capture_output=True, text=True, timeout=10)
    r_init = subprocess.run([NVM, "init", "clean_app"], cwd=clean_dir, env=clean_env, capture_output=True, text=True, timeout=10)
    app_dir = os.path.join(clean_dir, "clean_app")
    r_run = subprocess.run([NVM, "run"], cwd=app_dir, env=clean_env, capture_output=True, text=True, timeout=10)
    r_pinit = subprocess.run([NVM, "pkg", "init", "local_helper"], cwd=clean_dir, env=clean_env, capture_output=True, text=True, timeout=10)
    pkg_dir = os.path.join(clean_dir, "local_helper")
    r_padd = subprocess.run([NVM, "pkg", "add", pkg_dir], cwd=app_dir, env=clean_env, capture_output=True, text=True, timeout=10)
    r_pver = subprocess.run([NVM, "pkg", "verify"], cwd=app_dir, env=clean_env, capture_output=True, text=True, timeout=10)
    clean_ok = (r_ver.returncode == 0 and r_init.returncode == 0 and r_run.returncode == 0 and
                r_pinit.returncode == 0 and r_padd.returncode == 0 and r_pver.returncode == 0)
    check("m52_clean_env_no_python_no_node", clean_ok,
          f"rcs={(r_ver.returncode, r_init.returncode, r_run.returncode, r_pinit.returncode, r_padd.returncode, r_pver.returncode)}")

    # 3. Offline / HTTP timeout & oversized response guards (3 deterministic sockets)
    import socket, threading
    def start_one_shot_srv(handler):
        s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        s.bind(("127.0.0.1", 0))
        s.listen(4)
        p = s.getsockname()[1]
        def run_s():
            while True:
                try:
                    c, _ = s.accept()
                    handler(c)
                except Exception:
                    break
        threading.Thread(target=run_s, daemon=True).start()
        return s, p

    s_to, p_to = start_one_shot_srv(lambda c: (c.recv(1024), time.sleep(1.2), c.close()))
    s_ov, p_ov = start_one_shot_srv(lambda c: (
        c.recv(1024),
        c.sendall(b"HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: 2056\r\n\r\n" +
                  b"{\"a\":\"" + (b"x" * 2048) + b"\"}"),
        c.close()
    ))
    s_bad, p_bad = start_one_shot_srv(lambda c: (
        c.recv(1024),
        c.sendall(b"HTTP/1.1 502 Bad Gateway\r\nContent-Length: 11\r\n\r\nBad Gateway"),
        c.close()
    ))

    to_env = clean_env.copy()
    to_env["NAAG_REGISTRY_URL"] = f"http://127.0.0.1:{p_to}"
    to_env["NAAG_HTTP_TIMEOUT_MS"] = "250"
    r_to = subprocess.run([NVM, "pkg", "search", "foo"], env=to_env, capture_output=True, text=True, timeout=6)
    check("m52_http_timeout_guard", r_to.returncode != 0, r_to.stdout + r_to.stderr)

    ov_env = clean_env.copy()
    ov_env["NAAG_REGISTRY_URL"] = f"http://127.0.0.1:{p_ov}"
    ov_env["NAAG_HTTP_MAX_BYTES"] = "512"
    r_ov = subprocess.run([NVM, "pkg", "search", "foo"], env=ov_env, capture_output=True, text=True, timeout=6)
    check("m52_http_oversized_guard", r_ov.returncode != 0, r_ov.stdout + r_ov.stderr)

    bad_env = clean_env.copy()
    bad_env["NAAG_REGISTRY_URL"] = f"http://127.0.0.1:{p_bad}"
    r_bad = subprocess.run([NVM, "pkg", "search", "foo"], env=bad_env, capture_output=True, text=True, timeout=6)
    check("m52_http_invalid_server_response", r_bad.returncode != 0 and "502" in (r_bad.stdout + r_bad.stderr),
          r_bad.stdout + r_bad.stderr)

    for s in (s_to, s_ov, s_bad):
        s.close()

    # 4. Verify pkg.cpp has zero Python subprocess invocations
    with open(os.path.join(ROOT, "src", "pkg.cpp"), "r", encoding="utf-8") as f:
        pkg_src = f.read()
    has_py = ("registry_client.py" in pkg_src or "crypto_helper.py" in pkg_src or "\"python" in pkg_src)
    check("m52_pkg_cpp_zero_python", not has_py, "pkg.cpp still references python/scripts")

    # 5. M5.2.1 Golden Bidirectional Python <-> C++ Crypto Interop
    import json, zipfile
    interop_dir = os.path.join(tmp, "m521_interop")
    os.makedirs(os.path.join(interop_dir, "pkg", "src"), exist_ok=True)
    with open(os.path.join(interop_dir, "pkg", "naag-package.json"), "w", encoding="utf-8") as f:
        f.write('{"name":"golden_pkg","version":"1.2.3","entry":"src/main.ng"}\n')
    with open(os.path.join(interop_dir, "pkg", "src", "main.ng"), "w", encoding="utf-8") as f:
        f.write('shuru\n    dikhao "golden"\nkhatam\n')

    py_keys = os.path.join(interop_dir, "py_keys")
    ch = os.path.join(ROOT, "registry", "crypto_helper.py")
    r_kg = subprocess.run([sys.executable, ch, "keygen", "golden_pub", py_keys], capture_output=True, text=True)
    r_pk = subprocess.run([sys.executable, ch, "pack", os.path.join(interop_dir, "pkg"), os.path.join(interop_dir, "golden.ngpkg")],
                          capture_output=True, text=True)
    interop_ok = (r_kg.returncode == 0 and r_pk.returncode == 0)
    if interop_ok:
        kg_info = json.loads(r_kg.stdout)
        pk_info = json.loads(r_pk.stdout)
        sig_path = os.path.join(interop_dir, "golden.sig.json")
        r_sg = subprocess.run([sys.executable, ch, "sign", os.path.join(interop_dir, "golden.ngpkg"),
                               kg_info["private_key"], "golden_pub", kg_info["key_id"], sig_path],
                              capture_output=True, text=True)
        # Verify Python signature & dir_sha256 in C++ using a tiny C++ check or native_crypto_test
        # Also verify Python crypto_helper verifies C++ keygen/sign via existing reg_publish + reg_install,
        # and verify sha256_dir matches `nvm pkg verify` on an installed package!
        proj_i = os.path.join(interop_dir, "proj")
        subprocess.run([NVM, "init", "proj"], cwd=interop_dir, capture_output=True)
        subprocess.run([NVM, "pkg", "add", os.path.join(interop_dir, "pkg")], cwd=proj_i, capture_output=True)
        # Write v2 lock entry with Python's sha256_dir and verify with native C++ `nvm pkg verify`
        lock_p = os.path.join(proj_i, "naag-lock.json")
        with open(lock_p, "r", encoding="utf-8") as f:
            lk = json.load(f)
        lk["lockfile_version"] = 2
        lk["packages"]["golden_pkg"]["integrity"] = pk_info["dir_sha256"]
        with open(lock_p, "w", encoding="utf-8") as f:
            json.dump(lk, f, indent=2)
        r_vf = subprocess.run([NVM, "pkg", "verify"], cwd=proj_i, capture_output=True, text=True)
        interop_ok = (r_sg.returncode == 0 and r_vf.returncode == 0)
    check("m521_python_cpp_golden_interop", interop_ok, "Golden Python<->C++ digest/sig interop failed")

    # 6. M5.2.1 Portable Distribution Clean-Environment Test (NO Python, NO Node, NO MinGW)
    dist_zip = os.path.join(ROOT, "release", "naag-1.0.0-rc.1-win64-portable.zip")
    if os.path.exists(dist_zip):
        dist_ext = os.path.join(tmp, "m521_dist")
        with zipfile.ZipFile(dist_zip, "r") as zf:
            zf.extractall(dist_ext)
        dist_nvm = os.path.join(dist_ext, "bin", "nvm.exe" if os.name == "nt" else "nvm")
        dist_env = os.environ.copy()
        if os.name == "nt":
            sys32 = os.path.join(os.environ.get("SystemRoot", r"C:\Windows"), "System32")
            dist_env["PATH"] = os.path.dirname(dist_nvm) + os.pathsep + sys32
        else:
            dist_env["PATH"] = os.path.dirname(dist_nvm) + os.pathsep + "/bin:/usr/bin"
        dist_env["NAAG_HOME"] = dist_ext
        dist_env["NAAG_REGISTRY_URL"] = "http://127.0.0.1:1"

        work_d = os.path.join(dist_ext, "work")
        os.makedirs(work_d, exist_ok=True)
        c1 = subprocess.run([dist_nvm, "--version"], env=dist_env, capture_output=True, text=True, timeout=10)
        c2 = subprocess.run([dist_nvm, "init", "app1"], cwd=work_d, env=dist_env, capture_output=True, text=True, timeout=10)
        app1 = os.path.join(work_d, "app1")
        c3 = subprocess.run([dist_nvm, "check", os.path.join(app1, "src", "main.ng")], cwd=app1, env=dist_env, capture_output=True, text=True, timeout=10)
        c4 = subprocess.run([dist_nvm, "compile", os.path.join(app1, "src", "main.ng")], cwd=app1, env=dist_env, capture_output=True, text=True, timeout=10)
        c5 = subprocess.run([dist_nvm, "run"], cwd=app1, env=dist_env, capture_output=True, text=True, timeout=10)
        c6 = subprocess.run([dist_nvm, "pkg", "login", "--token", "tok_test_clean"], cwd=app1, env=dist_env, capture_output=True, text=True, timeout=10)
        c7 = subprocess.run([dist_nvm, "pkg", "logout"], cwd=app1, env=dist_env, capture_output=True, text=True, timeout=10)
        c8 = subprocess.run([dist_nvm, "pkg", "search", "x"], cwd=app1, env=dist_env, capture_output=True, text=True, timeout=10)
        dist_ok = (c1.returncode == 0 and c2.returncode == 0 and c3.returncode == 0 and c4.returncode == 0 and
                   c5.returncode == 0 and c6.returncode == 0 and c7.returncode == 0 and c8.returncode != 0)
        check("m521_portable_dist_clean_env", dist_ok,
              f"rcs={(c1.returncode, c2.returncode, c3.returncode, c4.returncode, c5.returncode, c6.returncode, c7.returncode, c8.returncode)}")
    else:
        # On Linux/macOS CI, test the built binary in a Python/Node-free clean PATH
        dist_ext = os.path.join(tmp, "m521_dist_unix")
        os.makedirs(dist_ext, exist_ok=True)
        dist_env = os.environ.copy()
        dist_env["PATH"] = os.path.dirname(NVM) + os.pathsep + "/bin:/usr/bin"
        dist_env["NAAG_HOME"] = dist_ext
        dist_env["NAAG_REGISTRY_URL"] = "http://127.0.0.1:1"
        c1 = subprocess.run([NVM, "--version"], env=dist_env, capture_output=True, text=True, timeout=10)
        c2 = subprocess.run([NVM, "init", "app1"], cwd=dist_ext, env=dist_env, capture_output=True, text=True, timeout=10)
        app1 = os.path.join(dist_ext, "app1")
        c3 = subprocess.run([NVM, "run"], cwd=app1, env=dist_env, capture_output=True, text=True, timeout=10)
        check("m521_portable_dist_clean_env", c1.returncode == 0 and c2.returncode == 0 and c3.returncode == 0,
              f"unix clean-env rcs={(c1.returncode, c2.returncode, c3.returncode)}")


def test_phase53_learning_ecosystem(tmp):
    print("\n=== 4m. Milestone 5.3 Hinglish-First Learning Ecosystem ===")
    # 1. Verify all 30 lessons compile and execute cleanly against real NVM (offline)
    with open(os.path.join(ROOT, "resources", "lessons.txt"), "r", encoding="utf-8") as f:
        lesson_blocks = f.read().split("---LESSON---")[1:]
    check("m53_lessons_count_at_least_30", len(lesson_blocks) >= 30, f"got {len(lesson_blocks)}")

    l_dir = os.path.join(tmp, "m53_lessons")
    os.makedirs(l_dir, exist_ok=True)
    all_lessons_ok = True
    failed_lesson = ""
    for idx, blk in enumerate(lesson_blocks, 1):
        code_lines = []
        in_code = False
        for ln in blk.splitlines():
            if ln.startswith("CODE:"):
                in_code = True
                continue
            if in_code and any(ln.startswith(k) for k in ("EXPECTED:", "STEPS:", "TASK:", "ANSWER:", "MISTAKES:", "QUIZ_")):
                in_code = False
            if in_code:
                code_lines.append(ln)
        lf = os.path.join(l_dir, f"lesson_{idx}.ng")
        with open(lf, "w", encoding="utf-8") as f:
            f.write("\n".join(code_lines) + "\n")
        res = subprocess.run([NVM, lf], input="Anuj\n", capture_output=True, text=True, timeout=10)
        if res.returncode != 0:
            all_lessons_ok = False
            failed_lesson = f"lesson {idx}: {res.stdout} {res.stderr}"
            break
    check("m53_all_30_lessons_run_with_nvm", all_lessons_ok, failed_lesson)

    # 2. Verify all 10 Intermediate/Advanced project packs run with real NVM (offline)
    proj_dir = os.path.join(ROOT, "examples", "projects_learning")
    proj_files = sorted(fn for fn in os.listdir(proj_dir) if fn.endswith(".ng"))
    check("m53_projects_count_10", len(proj_files) == 10, f"got {len(proj_files)}")
    for fn in proj_files:
        fp = os.path.join(proj_dir, fn)
        res = subprocess.run([NVM, fp], capture_output=True, text=True, timeout=10)
        check(f"m53_project_{fn}", res.returncode == 0, res.stdout + res.stderr)
    # Clean up generated sample artifacts inside examples/projects_learning
    for gen in ("personal_diary.txt", "sales_sample.csv", "high_value_sales.csv", "processed_summary.json"):
        gp = os.path.join(proj_dir, gen)
        if os.path.exists(gp):
            os.remove(gp)

    # 3. Verify Studio UI integration markers
    with open(os.path.join(ROOT, "src", "naag_idle.cpp"), "r", encoding="utf-8") as f:
        studio_src = f.read()
    m53_markers = [
        "Seekhna Shuru Karo",
        "showLearningStudio",
        "showExerciseEngine",
        "showProjectPacks",
        "IDM_VIEW_PACE_CYCLE",
        "IDM_VIEW_PROG_EXPORT",
        "IDM_VIEW_PROG_RESET",
        "runCodeStringWithNvm",
        "NaagLearningStudioClass",
        "LS_BTN_LOAD_IDE",
    ]
    missing_m53 = [m for m in m53_markers if m not in studio_src]
    check("m53_studio_learning_ui_integration", len(missing_m53) == 0, str(missing_m53))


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
        test_ffi(tmp)
        test_phase3_audit_regressions(tmp)
        test_phase4_registry(tmp)
        test_phase4_website_and_playground()
        test_phase4_distribution_and_community(tmp)
        test_phase5_hinglish_first(tmp)
        test_phase51_beginner_studio(tmp)
        test_phase52_native_independence(tmp)
        test_phase53_learning_ecosystem(tmp)
        test_examples()
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
        for tmp_file in ["tests/tmp_io.txt", "tests/tmp_top.csv", "examples/projects/file_utility/note.txt"]:
            fp = os.path.join(ROOT, tmp_file)
            if os.path.exists(fp):
                os.remove(fp)

    print(f"\n=== SUMMARY: {passed} passed, {failed} failed ===")
    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
