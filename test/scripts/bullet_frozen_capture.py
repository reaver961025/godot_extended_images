#!/usr/bin/env python3
"""Deterministic QOI-bullet capture: fire while frozen, step 3 frames,
screenshot — the 16x16 QOI bullet sits right at the muzzle."""
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mcp_client import McpClient  # noqa: E402

ENV = {
    "GODOT_PATH": os.environ.get("GODOT_PATH", "godot"),
    "DISPLAY": os.environ.get("DISPLAY", ":99"),
    "LIBGL_ALWAYS_SOFTWARE": "1",
}


def main():
    cli = McpClient(server_cmd(), ENV, log_path="/tmp/mcp_session.log")
    cli.initialize()
    cli.call("launch_editor", {}, 180)
    for _ in range(40):
        r = cli.call("editor_get_project_directory", {}, 30)
        if not r["isError"]:
            break
        time.sleep(3)
    cli.call("stop_project", {}, 60)
    time.sleep(3)
    cli.call("run_project", {"window_size": "1600x960"}, 120)
    for _ in range(30):
        r = cli.call("runtime_ping", {}, 20)
        if not r["isError"] and "reachable" in r["text"].lower():
            break
        time.sleep(2)
    time.sleep(5)
    # disparo congelado + 3 frames: la bala QOI queda en el cañón
    cli.call("runtime_freeze", {}, 30)
    time.sleep(0.3)
    cli.call("runtime_input", {"keycode": 32, "action": "press"}, 30)
    time.sleep(0.15)
    cli.call("runtime_input", {"keycode": 32, "action": "release"}, 30)
    cli.call("runtime_step", {"frames": 3}, 60)
    print(cli.call("runtime_screenshot", {"path": "user://gamefmt_bullet_frozen.png"}, 60)["text"][:120])
    cli.call("runtime_resume", {}, 30)
    cli.call("stop_project", {}, 60)
    cli.close()
    print("BULLET_FROZEN_OK")


def server_cmd():
    js = os.environ.get("GODOT_MCP_SERVER_JS",
                        "/home/z/my-project/repo/Godot-MCP/dist/index.js")
    return ["node", js, "-p",
            os.environ.get("GODOT_TEST_PROJECT",
                           "/home/z/my-project/godot_test_project")]


if __name__ == "__main__":
    main()
