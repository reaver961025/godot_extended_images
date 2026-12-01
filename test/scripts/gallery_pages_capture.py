#!/usr/bin/env python3
"""Capture v1.3.0 gallery pages 2 and 3 (HEIC / JXL / QOI items with ICC
badges) for the main README. Page 1 (AVIF) already exists as screenshot 12."""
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
    cli.call("run_project", {
        "scene": "res://scenes/image_gallery.tscn",
        "window_size": "1600x960"}, 120)
    for _ in range(30):
        r = cli.call("runtime_ping", {}, 20)
        if not r["isError"] and "reachable" in r["text"].lower():
            break
        time.sleep(2)
    time.sleep(6)
    # página 1 → 2 → 3 con ui_right (keycode 4194321)
    cli.call("runtime_input", {"keycode": 4194321, "action": "press"}, 30)
    time.sleep(1.2)
    cli.call("runtime_input", {"keycode": 4194321, "action": "release"}, 30)
    time.sleep(0.8)
    print("p2:", cli.call("runtime_screenshot",
                          {"path": "user://gal_p2.png"}, 60)["text"][:100])
    cli.call("runtime_input", {"keycode": 4194321, "action": "press"}, 30)
    time.sleep(1.2)
    cli.call("runtime_input", {"keycode": 4194321, "action": "release"}, 30)
    time.sleep(0.8)
    print("p3:", cli.call("runtime_screenshot",
                          {"path": "user://gal_p3.png"}, 60)["text"][:100])
    cli.call("stop_project", {}, 60)
    cli.close()
    print("GALLERY_PAGES_OK")


def server_cmd():
    js = os.environ.get("GODOT_MCP_SERVER_JS",
                        "/home/z/my-project/repo/Godot-MCP/dist/index.js")
    return ["node", js, "-p",
            os.environ.get("GODOT_TEST_PROJECT",
                           "/home/z/my-project/godot_test_project")]


if __name__ == "__main__":
    main()
