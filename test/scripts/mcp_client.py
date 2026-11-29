#!/usr/bin/env python3
"""Cliente MCP stdio minimalista para el servidor godot-mcp.

Habla JSON-RPC delimitado por saltos de línea sobre stdin/stdout del
servidor (transporte stdio estándar de MCP). Registra todo el tráfico en
un log para el informe.
"""
import json
import os
import queue
import subprocess
import threading
import time


class McpClient:
    def __init__(self, server_cmd, env_extra=None, log_path="/tmp/mcp_session.log"):
        env = dict(os.environ)
        env.update(env_extra or {})
        self.log_f = open(log_path, "a", buffering=1)
        self.proc = subprocess.Popen(
            server_cmd,
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            env=env,
            text=True,
            bufsize=1,
        )
        self.q = queue.Queue()
        self._reader = threading.Thread(target=self._read_loop, daemon=True)
        self._reader.start()
        self.next_id = 0
        self.server_info = None
        self.tools = {}

    def _read_loop(self):
        for line in self.proc.stdout:
            line = line.strip()
            if not line:
                continue
            self.log_f.write("< " + line + "\n")
            try:
                msg = json.loads(line)
            except json.JSONDecodeError:
                self.log_f.write("<! (no-json) " + line[:200] + "\n")
                continue
            self.q.put(msg)

    def send(self, method, params=None, notify=False):
        msg = {"jsonrpc": "2.0", "method": method}
        if params is not None:
            msg["params"] = params
        if not notify:
            self.next_id += 1
            msg["id"] = self.next_id
        line = json.dumps(msg) + "\n"
        self.log_f.write("> " + line)
        self.proc.stdin.write(line)
        self.proc.stdin.flush()
        return msg.get("id")

    def wait_response(self, rid, timeout=90):
        deadline = time.time() + timeout
        stash = {}
        while time.time() < deadline:
            try:
                msg = self.q.get(timeout=max(0.05, deadline - time.time()))
            except queue.Empty:
                break
            if msg.get("id") == rid:
                # devolver los stash igualmente? no: los soltamos
                return msg
            if "id" in msg:
                stash[msg["id"]] = msg
        raise TimeoutError("timeout esperando respuesta id=%s" % rid)

    def request(self, method, params=None, timeout=90):
        rid = self.send(method, params)
        return self.wait_response(rid, timeout)

    def initialize(self):
        r = self.request("initialize", {
            "protocolVersion": "2024-11-05",
            "capabilities": {},
            "clientInfo": {"name": "zai-godot-addon-test", "version": "1.0"},
        })
        self.server_info = r["result"]["serverInfo"]
        self.send("notifications/initialized", {}, notify=True)
        return self.server_info

    def list_tools(self):
        r = self.request("tools/list", {})
        for t in r["result"]["tools"]:
            self.tools[t["name"]] = t
        return list(self.tools.keys())

    def call(self, tool, args=None, timeout=120):
        r = self.request("tools/call", {"name": tool, "arguments": args or {}}, timeout)
        result = r.get("result", {})
        texts = []
        for c in result.get("content", []):
            if c.get("type") == "text":
                texts.append(c.get("text", ""))
        out = {"isError": result.get("isError", False), "text": "\n".join(texts)}
        if result.get("isError"):
            out["text"] = "TOOL ERROR: " + out["text"]
        return out

    def close(self):
        try:
            self.proc.terminate()
            self.proc.wait(timeout=10)
        except Exception:
            self.proc.kill()
        self.log_f.close()
