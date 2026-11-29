#!/usr/bin/env python3
"""v1.3.0 in-game format integration test.

The platformer demo's OWN sprites were converted to the 4 formats the
addon supports (robot.jxl, coin.avif, bullet.qoi, tree_1.heic) and the
scenes repointed. This flow plays the real game via MCP: walk, jump,
shoot, freeze/step — screenshots at each stage — then scans the runtime
terminal output AND the editor log for errors.

Run:  DISPLAY=:99 GODOT_PATH=... GODOT_MCP_SERVER_JS=... python3 mcp_flow_gameplay_formats.py
"""
import os
import re
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mcp_client import McpClient  # noqa: E402

ENV = {
    "GODOT_PATH": os.environ.get("GODOT_PATH", "godot"),
    "DISPLAY": os.environ.get("DISPLAY", ":99"),
    "LIBGL_ALWAYS_SOFTWARE": "1",
}
results = []


def step(name, fn):
    print(f"\n=== {name} ===")
    try:
        out = fn()
        results.append((name, "OK", out))
        if out is not None:
            print(str(out)[:1000])
    except Exception as e:
        results.append((name, "FAIL", str(e)))
        print("FAIL:", str(e)[:800])


ERROR_PAT = re.compile(
    r"(ERROR|WARNING|SCRIPT ERROR|Parse Error|Failed|failed to|undefined|"
    r"dlopen|extended_images|extended images|Cannot|cannot open)", re.I)


def scan_terminal(label, text):
    """Scan terminal output for error indicators; report per line."""
    lines = [l for l in text.splitlines() if l.strip()]
    hits = [(i, l.strip()) for i, l in enumerate(lines) if ERROR_PAT.search(l)]
    print(f"[scan {label}] {len(lines)} líneas de terminal, {len(hits)} con patrones:")
    for i, l in hits[:40]:
        print(f"   L{i}: {l[:160]}")
    return len(lines), len(hits)


def main():
    cli = McpClient(server_cmd(), ENV, log_path="/tmp/mcp_session.log")
    scan_total = {"lines": 0, "hits": 0}

    step("A1 initialize", lambda: cli.initialize())

    # ── editor real ──
    step("B1 launch_editor", lambda: cli.call("launch_editor", {}, 180) or None)

    def b2():
        for _ in range(40):
            r = cli.call("editor_get_project_directory", {}, 30)
            if not r["isError"]:
                return r["text"][:150]
            time.sleep(3)
        raise RuntimeError("editor bridge no respondió")
    step("B2 editor bridge", b2)
    step("B3 editor screenshot", lambda: cli.call(
        "editor_take_screenshot", {"path": "user://gamefmt_editor.png"}, 120)["text"][:150])

    # ── el juego real (main scene = game_singleplayer) ──
    def g1():
        cli.call("stop_project", {}, 60)
        time.sleep(3)
        return cli.call("run_project", {"window_size": "1600x960"}, 120)["text"][:300]
    step("G1 run_project (juego real, sprites en 4 formatos)", g1)

    def g2():
        for _ in range(30):
            r = cli.call("runtime_ping", {}, 20)
            if not r["isError"] and "reachable" in r["text"].lower():
                break
            time.sleep(2)
        time.sleep(6)
        return cli.call("runtime_get_tree", {}, 60)["text"][:900]
    step("G2 runtime_get_tree (árbol vivo del juego)", g2)

    def g3():  # caminar a la derecha: robot JXL corre junto a árboles HEIC
        cli.call("runtime_input", {"keycode": 68, "physical_keycode": 68, "action": "press"}, 30)
        time.sleep(2.0)
        r = cli.call("runtime_screenshot", {"path": "user://gamefmt_walk.png"}, 60)
        return r["text"][:120]
    step("G3 caminar + screenshot (JXL robot / HEIC trees)", g3)

    def g4():  # saltar
        cli.call("runtime_input", {"keycode": 87, "physical_keycode": 87, "action": "press"}, 30)
        time.sleep(0.25)
        cli.call("runtime_input", {"keycode": 87, "physical_keycode": 87, "action": "release"}, 30)
        r = cli.call("runtime_screenshot", {"path": "user://gamefmt_jump.png"}, 60)
        cli.call("runtime_input", {"keycode": 68, "physical_keycode": 68, "action": "release"}, 30)
        return r["text"][:120]
    step("G4 saltar + screenshot", g4)

    def g5():  # disparar balas QOI
        cli.call("runtime_input", {"keycode": 32, "physical_keycode": 32, "action": "press"}, 30)
        time.sleep(0.15)
        r = cli.call("runtime_screenshot", {"path": "user://gamefmt_bullet.png"}, 60)
        cli.call("runtime_input", {"keycode": 32, "physical_keycode": 32, "action": "release"}, 30)
        return r["text"][:120]
    step("G5 disparar (bala QOI) + screenshot", g5)

    def g6():  # avanzar hacia las monedas (AVIF) y capturar contador
        cli.call("runtime_input", {"keycode": 68, "physical_keycode": 68, "action": "press"}, 30)
        time.sleep(2.2)
        cli.call("runtime_input", {"keycode": 68, "physical_keycode": 68, "action": "release"}, 30)
        time.sleep(0.5)
        r = cli.call("runtime_screenshot", {"path": "user://gamefmt_coin.png"}, 60)
        return r["text"][:120]
    step("G6 avanzar + screenshot (moneda AVIF / UI)", g6)

    def g7():  # freeze/step determinista
        cli.call("runtime_freeze", {}, 30)
        time.sleep(0.3)
        cli.call("runtime_step", {"frames": 20}, 60)
        r = cli.call("runtime_screenshot", {"path": "user://gamefmt_stepped.png"}, 60)
        cli.call("runtime_resume", {}, 30)
        return r["text"][:120]
    step("G7 freeze/step + screenshot + resume", g7)

    def g8():  # salida de terminal del runtime (el paso que pide el usuario)
        r = cli.call("monitor_output", {}, 60)
        text = r["text"]
        with open("/tmp/monitor_output_gamefmt.txt", "w") as f:
            f.write(text)
        lines, hits = scan_terminal("runtime monitor_output", text)
        scan_total["lines"] += lines
        scan_total["hits"] += hits
        return f"{lines} líneas totales, {hits} con patrones (guardado en /tmp/monitor_output_gamefmt.txt)"
    step("G8 monitor_output + escaneo de errores", g8)

    step("G9 stop_project", lambda: cli.call("stop_project", {}, 60)["text"][:150])
    cli.close()

    # ── escaneo del log del editor (la otra mitad de la terminal) ──
    print("\n=== G10 escaneo del log del editor (godot.log) ===")
    log_dir = "/home/z/.local/share/godot/app_userdata/Platformer 2D/logs"
    try:
        import glob
        logs = sorted(glob.glob(f"{log_dir}/godot.log"))
        elog = open(logs[-1], errors="replace").read() if logs else ""
        lines, hits = scan_terminal("editor godot.log", elog[-20000:])
        scan_total["lines"] += lines
        scan_total["hits"] += hits
    except Exception as e:
        print("no se pudo leer el log del editor:", e)

    print("\n\n═══════ RESUMEN ═══════")
    failed = 0
    for name, status, out in results:
        print(f"[{status}] {name}")
        if status != "OK":
            failed += 1
    print(f"\n{len(results) - failed}/{len(results)} pasos MCP OK")
    print(f"Escaneo de terminal: {scan_total['lines']} líneas analizadas, "
          f"{scan_total['hits']} líneas con patrones de error (revisar arriba)")
    sys.exit(1 if failed else 0)


def server_cmd():
    js = os.environ.get("GODOT_MCP_SERVER_JS",
                        "/home/z/my-project/repo/Godot-MCP/dist/index.js")
    return ["node", js, "-p",
            os.environ.get("GODOT_TEST_PROJECT",
                           "/home/z/my-project/godot_test_project")]


if __name__ == "__main__":
    main()
