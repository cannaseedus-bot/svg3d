"""Run the isolated Snowball experiment against an already-running local llama-server.

Without --live this performs development only: no network or inference.
--live performs at most one model call per arm; --compare runs A/B/C.
--arm deterministic resolves an explicit typed contract without any network calls.
No model switching, training, grammar installation, or runtime admission occurs.
"""
from __future__ import annotations

import argparse
from datetime import datetime, timezone
import json
import pathlib
import subprocess
import sys
import time
import tracemalloc
import tomllib
import urllib.request
from urllib.parse import urlparse
import uuid

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from services.jsonml.thinking_well import (Limits, Meter, BudgetExceeded, compact, develop,
                                         digest, infer, messages_for, project, import_session, validate_input, resolve_typed, SYSTEM)


def process_snapshot(pid):
    """Optional Windows server snapshots. Never inferred from token counts."""
    if pid is None:
        return {"available": False, "reason": "no server PID supplied"}
    if sys.platform != "win32":
        return {"available": False, "reason": "server counters supported on Windows only"}
    try:
        command = (f"$p = Get-Process -Id {int(pid)} -ErrorAction Stop; "
                   "@{pid=$p.Id; started=$p.StartTime.ToUniversalTime().Ticks.ToString(); "
                   "cpu_seconds=$p.CPU; working_set_bytes=$p.WorkingSet64; "
                   "peak_working_set_bytes=$p.PeakWorkingSet64; executable=$p.Path} | ConvertTo-Json -Compress")
        result = subprocess.run(["pwsh", "-NoProfile", "-Command", command], capture_output=True, text=True,
                                timeout=10, check=True, creationflags=subprocess.CREATE_NO_WINDOW)
        return dict(json.loads(result.stdout), available=True)
    except Exception as error:
        return {"available": False, "reason": type(error).__name__}


class Llama:
    def __init__(self, endpoint, meter):
        url = urlparse(endpoint)
        if url.scheme != "http" or url.hostname not in ("127.0.0.1", "localhost", "::1") or url.path not in ("", "/") or url.username:
            raise ValueError("Use a loopback HTTP llama-server endpoint")
        self.endpoint = endpoint.rstrip("/")
        self.meter = meter
        self.http_calls = 0
        self.props = self.request("/props")
        capacity = self.props["default_generation_settings"]["n_ctx"]
        if meter.limits.model_context > capacity:
            raise ValueError(f"Requested context exceeds the loaded model capacity ({capacity})")

    def request(self, route, body=None):
        self.meter.check()
        remaining = self.meter.limits.timeout_seconds - (time.monotonic() - self.meter.started)
        payload = None if body is None else compact(body).encode("utf-8")
        req = urllib.request.Request(self.endpoint + route, data=payload, headers={"Content-Type": "application/json"})
        self.http_calls += 1
        with urllib.request.urlopen(req, timeout=max(.01, remaining)) as response:
            data = response.read(4 * 1024 * 1024 + 1)
            if len(data) > 4 * 1024 * 1024:
                raise ValueError("Backend response exceeds 4 MiB")
        self.meter.check()
        return json.loads(data)

    def encode(self, messages):
        formatted = self.request("/apply-template", {"messages": messages, "add_generation_prompt": True})["prompt"]
        return self.request("/tokenize", {"content": formatted, "add_special": True, "parse_special": True})["tokens"]

    def complete(self, tokens, reserve):
        current = self.request("/props")
        if current.get("model_path") != self.props.get("model_path") or current.get("chat_template") != self.props.get("chat_template"):
            raise RuntimeError("Model changed during characterization")
        result = self.request("/completion", {"prompt": tokens, "n_predict": reserve, "temperature": 0,
                                               "seed": 42, "stream": False, "cache_prompt": False})
        if result.get("truncated"):
            raise RuntimeError("Backend truncated the prompt")
        content = result.get("content")
        if not isinstance(content, str) or not content.strip():
            raise RuntimeError("Model returned no response")
        return {"content": content, "timings": result.get("timings"),
                "tokens_predicted": result.get("tokens_predicted"),
                "tokens_evaluated": result.get("tokens_evaluated"),
                "stopped_limit": result.get("stopped_limit")}


def run(request, limits, endpoint=None, baseline=False, arm=None, server_pid=None, expected_model=None):
    arm = arm or ("raw" if baseline else "developed")
    if arm not in ("raw", "direct", "selected", "developed", "deterministic"):
        raise ValueError("Unknown experiment arm")
    server_before = process_snapshot(server_pid) if endpoint and arm != "deterministic" else {"available": False, "reason": "no inference backend used"}
    meter = Meter(limits)
    cpu_started = time.process_time()
    owns_trace = not tracemalloc.is_tracing()
    if owns_trace:
        tracemalloc.start()
    trace_start, _ = tracemalloc.get_traced_memory()
    receipt = {"schema": "thinking-well.characterization.v2", "arm": arm,
               "status": "running", "authority": "characterization_only", "input_digest": digest(request),
               "neuralgrammar_dispatch": False, "gpu_dispatch": False, "knowledge_promotion": False,
               "weights_changed": False, "protected_fold_closed": False,
               "generation": {"temperature": 0, "seed": 42, "cache_prompt": False, "output_reserve": limits.output_tokens},
               "instructions_digest": digest(SYSTEM),
               "selection_backend": "cpu_lexical_reference" if arm in ("selected", "developed", "deterministic") else "none"}
    client = None
    try:
        validate_input(request)
        if arm == "deterministic":
            state, typed_result = resolve_typed(request, meter)
            receipt.update(development=state, deterministic_result=typed_result, status="resolved_without_inference")
            return receipt
        state = develop(request, meter, compute=arm == "developed") if arm in ("selected", "developed") else None
        if state:
            receipt["development"] = state
        if endpoint:
            client = Llama(endpoint, meter)
            receipt["model"] = {"path": client.props.get("model_path"), "build": client.props.get("build_info"),
                                "template_digest": digest(client.props.get("chat_template")),
                                "loaded_context": client.props["default_generation_settings"]["n_ctx"]}
            if expected_model is not None and receipt["model"] != expected_model:
                raise RuntimeError("Model identity/configuration differs between comparison arms")
            if arm in ("direct", "raw"):
                meter.charge("project_raw")
                # Same objective and source observations; no developed arithmetic.
                columns = ["id", "entity", "field", "kind", "value", "unit", "lineage"]
                packet = {"objective": request["objective"], "columns": columns,
                          "observations": [[o[k] for k in columns] for o in request["observations"]],
                          "status": "source_claims_unverified"}
                meter.charge("native_tokenize")
                tokens = client.encode(messages_for(packet))
                projection = {"packet": packet, "tokens": tokens, "prompt_tokens": len(tokens), "packet_digest": digest(packet)}
            else:
                projection = project(state, meter, client.encode)
            receipt["projection"] = {key: value for key, value in projection.items() if key != "tokens"}
            receipt["response"] = infer(projection, meter, client.complete)
            receipt["http_calls"] = client.http_calls
        receipt["status"] = "completed" if endpoint else "development_only"
    except Exception as error:
        receipt["status"] = "stopped"
        receipt["error"] = f"{type(error).__name__}: {error}"
    finally:
        receipt["budget"] = meter.receipt()
        current, peak = tracemalloc.get_traced_memory()
        if owns_trace:
            tracemalloc.stop()
        receipt["resources"] = {"client_cpu_ms": round((time.process_time() - cpu_started) * 1000, 3),
                                "python_traced_peak_bytes": peak if owns_trace else None,
                                "python_traced_live_delta_bytes": current - trace_start,
                                "gpu_utilization": None, "gpu_memory_bytes": None,
                                "gpu_measurement_status": "not_instrumented",
                                "server_before": server_before}
        if client:
            receipt["http_calls"] = client.http_calls
            after = process_snapshot(server_pid)
            receipt["resources"]["server_after"] = after
            if server_before.get("available") and after.get("available") and server_before["started"] == after["started"]:
                receipt["resources"]["server_cpu_ms"] = round((after["cpu_seconds"] - server_before["cpu_seconds"]) * 1000, 3)
            else:
                receipt["resources"]["server_cpu_ms"] = None
    return receipt


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", type=pathlib.Path, default=ROOT / "tests/fixtures/thinking-well.json")
    parser.add_argument("--profiles", type=pathlib.Path, default=ROOT / "services/jsonml/thinking-profiles.toml")
    parser.add_argument("--profile", default="bounded_reference")
    parser.add_argument("--session-jsonl", type=pathlib.Path)
    parser.add_argument("--session-id")
    parser.add_argument("--live", action="store_true")
    parser.add_argument("--baseline", action="store_true")
    parser.add_argument("--compare", action="store_true", help="Run direct, selected and developed with independent per-arm limits")
    parser.add_argument("--arm", choices=["direct", "selected", "developed", "deterministic"], default="developed")
    parser.add_argument("--server-pid", type=int, help="Optional server CPU/RAM snapshots; use the verified listener PID")
    parser.add_argument("--endpoint", default="http://127.0.0.1:8181")
    parser.add_argument("--output", type=pathlib.Path, default=ROOT / ".asx/session/thinking-experiments")
    args = parser.parse_args()
    if (args.baseline or args.compare) and (not args.live or args.arm != "developed"):
        parser.error("Comparison requires --live and the default arm")
    if args.baseline and args.compare:
        parser.error("Choose --baseline or --compare")
    if args.input.stat().st_size > 1048576:
        parser.error("Input exceeds 1 MiB")
    request = json.loads(args.input.read_text(encoding="utf-8-sig"))
    with args.profiles.open("rb") as source:
        config = tomllib.load(source)["profiles"][args.profile]
    limits = Limits(**config)
    limits.validate()
    if args.session_jsonl:
        if not args.session_id or args.session_jsonl.stat().st_size > 1048576:
            parser.error("Session import requires --session-id and a JSONL file <= 1 MiB")
        records = [json.loads(line) for line in args.session_jsonl.read_text(encoding="utf-8-sig").splitlines() if line.strip()]
        request["observations"].extend(import_session(records, args.session_id))
    endpoint = args.endpoint if args.live else None
    arms = ["direct", "selected", "developed"] if args.compare else (["developed", "raw"] if args.baseline else [args.arm])
    receipts = []
    pinned_model = None
    for arm in arms:
        receipt = run(request, limits, endpoint, arm=arm, server_pid=args.server_pid, expected_model=pinned_model)
        if pinned_model is None:
            pinned_model = receipt.get("model")
        receipts.append(receipt)
    args.output.mkdir(parents=True, exist_ok=True)
    path = args.output / (datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%SZ") + "-" + uuid.uuid4().hex + ".jsonl")
    with path.open("x", encoding="utf-8") as output:
        for receipt in receipts:
            receipt["implementation_digest"] = digest((ROOT / "services/jsonml/thinking_well.py").read_text(encoding="utf-8"))
            receipt["harness_digest"] = digest(pathlib.Path(__file__).read_text(encoding="utf-8"))
            output.write(compact(receipt) + "\n")
    print(compact({"receipt": str(path), "arms": [{"arm": r["arm"], "status": r["status"],
          "operations": r["budget"]["operations_used"], "model_calls": r["budget"]["model_calls"],
          "prompt_tokens": r.get("projection", {}).get("prompt_tokens"), "error": r.get("error")} for r in receipts]}))
    return 1 if any(r["status"] == "stopped" for r in receipts) else 0


if __name__ == "__main__":
    sys.exit(main())
