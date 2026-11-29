#!/usr/bin/env python3
"""Shorter focused session: capture the gallery screenshots used as
documentation (pages, 12-bit animated frame, animated JPEG XL, freeze/step)
and two gameplay shots of the real platformer, all via the Godot-MCP
runtime bridge.

Same environment variables as mcp_flow.py (GODOT_TEST_PROJECT,
GODOT_MCP_SERVER_JS, GODOT_PATH, DISPLAY).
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
KEY_SPACE, KEY_RIGHT = 32, 4194321


def server_cmd():
    if SERVER_JS:
        return ["node", SERVER_JS, "-p", PROJECT]
    return ["npx", "-y", "@yanhuifair/godot-mcp", "-p", PROJECT]


def wait_bridge(cli, tries=30):
    for _ in range(tries):
        r = cli.call("runtime_ping", {})
        if not r["isError"]:
            return True
        time.sleep(2)
    return False


def main():
    cli = McpClient(server_cmd(),
                    {"GODOT_PATH": GODOT_BIN, "DISPLAY": DISPLAY,
                     "LIBGL_ALWAYS_SOFTWARE": "1"},
                    log_path="/tmp/mcp_gameplay_session.log")
    print("server:", cli.initialize()["name"])
    cli.list_tools()

    # ── gallery ──
    cli.call("run_project", {"scene": "res://scenes/image_gallery.tscn",
                             "window_size": "1600x960"})
    assert wait_bridge(cli), "runtime bridge not reachable"
    time.sleep(12)
    print("page1:", cli.call("runtime_screenshot",
                             {"path": "user://final_page1.png"})["text"][:90])
    # animated 12-bit AVIF (first animated entry)
    cli.call("runtime_input", {"keycode": KEY_SPACE, "action": "press"})
    time.sleep(2.5)
    print("anim12:", cli.call("runtime_screenshot",
                              {"path": "user://final_anim_12bit.png"})["text"][:90])
    # animated JPEG XL (traffic light, 4 frames x 3s)
    for _ in range(4):
        cli.call("runtime_input", {"keycode": KEY_RIGHT, "action": "press"})
        time.sleep(1.0)
    time.sleep(1.0)
    print("state:", cli.call("runtime_call_method",
                             {"path": ".", "method": "get_state"})["text"][:250])
    print("anim_jxl:", cli.call("runtime_screenshot",
                                {"path": "user://final_anim_jxl.png"})["text"][:90])
    cli.call("runtime_freeze", {})
    cli.call("runtime_step", {"frames": 25})
    print("stepped:", cli.call("runtime_screenshot",
                               {"path": "user://final_stepped.png"})["text"][:90])
    cli.call("runtime_resume", {})
    cli.call("stop_project", {})
    time.sleep(3)

    # ── real game ──
    cli.call("run_project", {"window_size": "1600x960"})
    assert wait_bridge(cli), "runtime bridge not reachable"
    time.sleep(6)
    print("tree:", cli.call("runtime_get_tree", {})["text"][:400])
    cli.call("runtime_input", {"keycode": 68, "action": "press"})   # walk right
    time.sleep(1.2)
    cli.call("runtime_input", {"keycode": 87, "action": "press"})   # jump
    time.sleep(0.4)
    cli.call("runtime_input", {"keycode": 87, "action": "release"})
    print("game1:", cli.call("runtime_screenshot",
                             {"path": "user://final_gameplay1.png"})["text"][:90])
    time.sleep(1.5)
    print("game2:", cli.call("runtime_screenshot",
                             {"path": "user://final_gameplay2.png"})["text"][:90])
    cli.call("runtime_input", {"keycode": 68, "action": "release"})
    cli.call("stop_project", {})
    cli.close()
    print("GAMEPLAY SESSION OK — screenshots in user:// of the project")


if __name__ == "__main__":
    main()
