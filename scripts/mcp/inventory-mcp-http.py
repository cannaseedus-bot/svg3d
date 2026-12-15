"""Probe existing EverythingServer/Elicitation builds on temporary loopback ports.

Only initializes MCP and lists tools. No tool invocation or build occurs.
Stops only the child processes created by this script.
"""
import json
import argparse
import os
from pathlib import Path
import socket
import subprocess
import sys
import time
import urllib.request
import uuid

ROOT = Path(__file__).resolve().parents[1]


def probe(name, port):
    with socket.socket() as check:
        check.bind(("127.0.0.1", port))
    directory = ROOT / "artifacts/bin" / name / "Release/net9.0"
    logfile = ROOT / ".runtime" / f"inventory-{name}-{uuid.uuid4().hex}.log"
    logfile.parent.mkdir(parents=True, exist_ok=True)
    environment = dict(os.environ, OTEL_SDK_DISABLED="true", ASPNETCORE_ENVIRONMENT="Production")
    result = {"name": name, "port": port, "log": str(logfile), "status": "unverified"}
    process = None
    try:
        with logfile.open("wb") as log:
            process = subprocess.Popen(["dotnet", str(directory / (name + ".dll")), "--urls", f"http://127.0.0.1:{port}"],
                                       cwd=directory, env=environment, stdout=log, stderr=log,
                                       creationflags=subprocess.CREATE_NO_WINDOW if os.name == "nt" else 0)
            deadline = time.monotonic() + 15
            while time.monotonic() < deadline:
                if process.poll() is not None:
                    raise RuntimeError(f"Host exited ({process.returncode})")
                try:
                    with socket.create_connection(("127.0.0.1", port), timeout=.2):
                        break
                except OSError:
                    time.sleep(.1)
            else:
                raise TimeoutError("Host did not listen")
            headers = {"Content-Type": "application/json", "Accept": "application/json, text/event-stream"}
            def rpc(message):
                request = urllib.request.Request(f"http://127.0.0.1:{port}/", data=json.dumps(message).encode(), headers=headers)
                with urllib.request.urlopen(request, timeout=8) as response:
                    if response.headers.get("Mcp-Session-Id"):
                        headers["Mcp-Session-Id"] = response.headers["Mcp-Session-Id"]
                    if response.status == 202:
                        return {}
                    body = response.read(1024 * 1024).decode()
                if body.lstrip().startswith("{"):
                    return json.loads(body)
                return next(json.loads(line[5:].strip()) for line in body.splitlines() if line.startswith("data:"))
            initialized = rpc({"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {
                "protocolVersion": "2025-03-26", "capabilities": {},
                "clientInfo": {"name": "local-inventory", "version": "1"}}})
            if "error" in initialized:
                raise RuntimeError(str(initialized["error"]))
            headers["MCP-Protocol-Version"] = initialized["result"]["protocolVersion"]
            rpc({"jsonrpc": "2.0", "method": "notifications/initialized"})
            listed = rpc({"jsonrpc": "2.0", "id": 2, "method": "tools/list", "params": {}})
            result.update(status="mcp_initialize_and_tools_list_passed", server=initialized["result"]["serverInfo"],
                          tools=[t["name"] for t in listed["result"]["tools"]])
    except Exception as error:
        result["error"] = f"{type(error).__name__}: {error}"
    finally:
        if process is not None:
            if process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait(timeout=5)
            result["temporary_host_stopped"] = process.poll() is not None
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sample", choices=["EverythingServer", "Elicitation"])
    args = parser.parse_args()
    samples = {"EverythingServer": 18790, "Elicitation": 18791}
    results = [probe(name, port) for name, port in samples.items() if args.sample is None or name == args.sample]
    print(json.dumps(results, indent=2))
    sys.exit(0 if all(r["status"] == "mcp_initialize_and_tools_list_passed" for r in results) else 1)
