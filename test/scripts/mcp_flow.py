#!/usr/bin/env python3
"""End-to-end test of godot_extended_images inside the real demo project,
driving Godot through the yanhuifair/Godot-MCP MCP server (stdio).

Phases:
  A  initialize + tools/list
  B  live editor: launch_editor, editor_take_screenshot, project settings
  C  gallery scene: run_project + runtime_* (tree, live state, input,
     screenshots per page, animations with freeze/step)
  D  the real game (main scene): runtime_get_tree + gameplay screenshots
  E  monitor_output

Configuration via environment variables:
  GODOT_TEST_PROJECT   project dir        (default: ../demo_project)
  GODOT_MCP_SERVER_JS  path to dist/index.js of godot-mcp
                       (default: run via `npx -y @yanhuifair/godot-mcp`)
  GODOT_PATH           Godot binary       (default: `godot` on PATH)
  DISPLAY              X display          (default: :99; needs a real
                       renderer — e.g. `Xvfb :99 -screen 0 1920x1080x24`)

Requires: python3 (stdlib only), node >= 18, the MCP plugin enabled in the
project (already done) and the addon binaries installed
(demo_project/install_addon_binary.sh).
"""
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mcp_client import McpClient  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
PROJECT = os.environ.get("GODOT_TEST_PROJECT",
                         os.path.join(HERE, "..", "demo_project"))
SERVER_JS = os.environ.get("GODOT_MCP_SERVER_JS", "")
GODOT_BIN = os.environ.get("GODOT_PATH", "godot")
DISPLAY = os.environ.get("DISPLAY", ":99")


def server_cmd():
    if SERVER_JS:
        return ["node", SERVER_JS, "-p", PROJECT]
    return ["npx", "-y", "@yanhuifair/godot-mcp", "-p", PROJECT]


ENV = {
    "GODOT_PATH": GODOT_BIN,
    "DISPLAY": DISPLAY,
    "LIBGL_ALWAYS_SOFTWARE": "1",
}

KEY_RIGHT = 4194321
KEY_LEFT = 4194319
KEY_SPACE = 32

results = []


def step(name, fn):
    print(f"\n=== {name} ===")
    try:
        out = fn()
        results.append((name, "OK", out))
        if out is not None:
            print(str(out)[:1200])
    except Exception as e:
        results.append((name, "FAIL", str(e)))
        print("FAIL:", str(e)[:800])


def main():
    cli = McpClient(server_cmd(), ENV, log_path="/tmp/mcp_session.log")

    # ── Phase A: initialize + tool catalog ──
    step("A1 initialize", lambda: cli.initialize())

    def a2():
        tools = cli.list_tools()
        need = ["run_project", "runtime_screenshot", "runtime_input",
                "runtime_get_tree", "launch_editor", "editor_take_screenshot",
                "monitor_output", "stop_project", "runtime_freeze",
                "runtime_step", "runtime_call_method"]
        missing = [t for t in need if t not in tools]
        return f"{len(tools)} tools registered; missing: {missing or 'none'}"
    step("A2 tools/list", a2)

    # ── Phase B: live editor ──
    step("B1 launch_editor", lambda: cli.call("launch_editor", {}, 180) or None)

    def b2():
        for _ in range(60):
            r = cli.call("editor_get_project_directory", {}, 30)
            if not r["isError"]:
                return r["text"][:300]
            time.sleep(3)
        return "editor bridge did not answer within 180s"
    step("B2 wait for editor bridge", b2)
    step("B3 editor_take_screenshot", lambda: cli.call("editor_take_screenshot",
        {"path": "user://editor_screenshot.png"}, 120)["text"][:300])
    step("B4 editor_get_project_setting (rendering method)",
         lambda: cli.call("editor_get_project_setting",
                          {"setting": "rendering/renderer/rendering_method"}, 60)["text"][:200])

    # ── Phase C: gallery ──
    step("C1 run_project (gallery)", lambda: cli.call("run_project", {
        "scene": "res://scenes/image_gallery.tscn",
        "window_size": "1600x960"}, 120)["text"][:300])

    def c2():
        for _ in range(40):
            r = cli.call("runtime_ping", {}, 20)
            if not r["isError"] and "reachable" in r["text"].lower():
                return "runtime bridge reachable"
            time.sleep(2)
        return "runtime bridge NOT reachable"
    step("C2 runtime_ping", c2)
    time.sleep(8)  # let every image decode
    step("C3 runtime_get_tree", lambda: cli.call("runtime_get_tree", {}, 60)["text"][:1500])
    step("C4 get_state (live)", lambda: cli.call("runtime_call_method",
        {"path": ".", "method": "get_state"}, 60)["text"][:400])

    def shots_pages():
        out = []
        shot_names = ["mcp_page1", "mcp_page2", "mcp_page3"]
        for i, name in enumerate(shot_names):
            if i:
                cli.call("runtime_input", {"keycode": KEY_RIGHT, "action": "press"}, 30)
                time.sleep(2)
            r = cli.call("runtime_screenshot",
                         {"path": f"user://{name}.png"}, 60)  # NOTE: no subdir (tool does not mkdir)
            out.append(f"{name}: {r['text'][:120]}")
        return "\n".join(out)
    step("C5 pages + screenshots", shots_pages)

    def anim_demo():
        out = []
        cli.call("runtime_input", {"keycode": KEY_SPACE, "action": "press"}, 30)
        time.sleep(2)
        out.append("state: " + cli.call("runtime_call_method",
                   {"path": ".", "method": "get_state"}, 60)["text"][:200])
        r = cli.call("runtime_screenshot", {"path": "user://mcp_anim_12bit.png"}, 60)
        out.append("animated 12-bit: " + r["text"][:120])
        # jump to the animated JPEG XL (traffic light)
        for _ in range(4):
            cli.call("runtime_input", {"keycode": KEY_RIGHT, "action": "press"}, 30)
            time.sleep(1.0)
        time.sleep(1.5)
        out.append("state: " + cli.call("runtime_call_method",
                   {"path": ".", "method": "get_state"}, 60)["text"][:200])
        cli.call("runtime_screenshot", {"path": "user://mcp_anim_jxl.png"}, 60)
        # deterministic freeze/step while animating
        cli.call("runtime_freeze", {}, 30)
        out.append("frozen: " + cli.call("runtime_call_method",
                   {"path": ".", "method": "get_state"}, 60)["text"][:150])
        cli.call("runtime_step", {"frames": 25}, 60)
        cli.call("runtime_screenshot", {"path": "user://mcp_anim_stepped.png"}, 60)
        cli.call("runtime_resume", {}, 30)
        out.append("resumed")
        return "\n".join(out)
    step("C6 animations + freeze/step", anim_demo)

    step("C7 back to gallery", lambda: (cli.call("runtime_input",
        {"keycode": KEY_SPACE, "action": "press"}, 30), time.sleep(2),
        cli.call("runtime_screenshot", {"path": "user://mcp_page_final.png"}, 60)[
            "text"][:120])[2])

    # ── Phase D: the real game (2D platformer main scene) ──
    def d1():
        cli.call("stop_project", {}, 60)
        time.sleep(3)
        return cli.call("run_project", {"window_size": "1600x960"}, 120)["text"][:300]
    step("D1 run_project (real game main scene)", d1)

    def d2():
        for _ in range(30):
            r = cli.call("runtime_ping", {}, 20)
            if not r["isError"] and "reachable" in r["text"].lower():
                break
            time.sleep(2)
        time.sleep(6)
        return cli.call("runtime_get_tree", {}, 60)["text"][:1200]
    step("D2 runtime_get_tree of the real game", d2)

    def d3():
        # walk right (D) and jump (W), screenshot twice
        cli.call("runtime_input", {"keycode": 68, "action": "press"}, 30)
        time.sleep(1.2)
        cli.call("runtime_input", {"keycode": 87, "action": "press"}, 30)
        time.sleep(0.4)
        cli.call("runtime_input", {"keycode": 87, "action": "release"}, 30)
        r = cli.call("runtime_screenshot", {"path": "user://mcp_gameplay1.png"}, 60)
        time.sleep(1.5)
        cli.call("runtime_screenshot", {"path": "user://mcp_gameplay2.png"}, 60)
        cli.call("runtime_input", {"keycode": 68, "action": "release"}, 30)
        return r["text"][:200]
    step("D3 play + screenshots", d3)
    step("D4 stop_project", lambda: cli.call("stop_project", {}, 60)["text"][:150])

    # ── Phase E: game stdout (the [gallery] report lines) ──
    step("E1 monitor_output", lambda: cli.call("monitor_output", {}, 60)["text"][:2500])

    cli.close()

    print("\n\n═══════ SUMMARY ═══════")
    failed = 0
    for name, status, out in results:
        print(f"[{status}] {name}")
        if status != "OK":
            failed += 1
    print(f"\n{len(results) - failed}/{len(results)} steps OK")
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
