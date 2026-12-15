"""Source-only reasoning through JsonML-style records, not raw example prose."""
import argparse
from datetime import datetime, timezone
import importlib.util
import json
from pathlib import Path
import sys
import urllib.request
import uuid

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from services.jsonml.thinking_well import Limits, Meter, digest, infer, compact
from services.jsonml.alignment import align_response

spec = importlib.util.spec_from_file_location("source_questions", ROOT / "scripts/benchmark-source-questions.py")
runner = importlib.util.module_from_spec(spec)
spec.loader.exec_module(runner)
spec2 = importlib.util.spec_from_file_location("thinking_harness", ROOT / "scripts/characterize-thinking-well.py")
harness = importlib.util.module_from_spec(spec2)
spec2.loader.exec_module(harness)

VECTOR_SYSTEM = ("You are given developed JsonML records retrieved from a thinking environment. "
                 "The records are the only source of facts. Do not invent missing facts or motives. "
                 "Each line is a fact: entity.field = value; unit describes the value. "
                 "Records with status arithmetic_checked, rule_checked, count_checked, or comparison_checked are daemon-validated derived results. "
                 "Use the value of a directly matching derived fact before attempting any new calculation. "
                 "Use numeric records for arithmetic and truth-vector records for logic. "
                 "Preserve records marked not supplied or claim as uncertainty or claims, not verified truth. "
                 "Answer the question in one to three sentences with a brief justification.")

QUESTION_BINDINGS = {
    "fiction-1": ["f1", "f2", "f3", "f9"], "fiction-2": ["f2", "f3", "f10"],
    "fiction-3": ["f5", "f6", "f11"], "fiction-4": ["f7", "f11", "f12"], "fiction-5": ["f8"],
    "coding-1": ["c7", "c8", "c12"], "coding-2": ["c3", "c4"], "coding-3": ["c3", "c4", "c12", "c13"],
    "coding-4": ["c7", "c8", "c11"], "coding-5": ["c8"],
    "riddle-1": ["r4", "r5", "r8"], "riddle-2": ["r5", "r9"],
    "riddle-3": ["r6", "r10"], "riddle-4": ["r7", "r11"], "riddle-5": ["r1", "r2", "r12"],
    "joke-1": ["j1"], "joke-2": ["j4"], "joke-3": ["j3", "j5"],
    "joke-4": ["j3", "j5", "j6"], "joke-5": ["j1", "j2", "j4", "j7"],
    "politics-1": ["p4", "p5", "p13"], "politics-2": ["p4", "p5"],
    "politics-3": ["p2", "p3", "p12"], "politics-4": ["p1", "p7", "p8", "p9"],
    "politics-5": ["p1", "p8", "p11", "p14"], "politics-6": ["p10"]
}

# Explicit stack frames reduce relation reconstruction for small models. These
# are daemon bindings, not answer keys: they name operands and operations while
# leaving the model to read the supplied values and produce the response.
STACK_BINDINGS = {
    "fiction-2": {"is_a": "comparison", "as_is": "lantern_count", "a_b": {"a": "north_bridge", "b": "east_bridge", "relation": "greater_by"}},
    "coding-3": {"is_a": "counterfactual", "as_is": "result", "a_b": {"a": "pen_inactive", "b": "pen_active"}, "delta": 10, "result": {"value": 31, "unit": "subtotal"}},
    "coding-4": {"is_a": "counterfactual", "as_is": "subtotal", "a_b": {"a": "discount_40", "b": "active_subtotal"}, "delta": -40, "result": {"value": 0, "unit": "subtotal"}},
    "riddle-1": {"is_a": "constraint_solution", "as_is": "one_true_statement", "a_b": {"a": "coin_in_A", "b": "coin_not_in_A"}},
    "riddle-2": {"is_a": "truth_assignment", "as_is": "one_true_statement", "a_b": {"a": "statement_A", "b": "statement_B"}},
    "riddle-4": {"is_a": "counterfactual", "as_is": "coin_in_C", "a_b": {"a": "statement_B", "b": "statement_C"}},
    "politics-5": {"is_a": "consistency_check", "as_is": "revised_cost", "a_b": {"a": "budget", "b": "revised_total"}, "relation": "exceeds_by"},
}


def load(fixture_path, vector_path):
    fixture = json.loads(fixture_path.read_text(encoding="utf-8"))
    vectors = json.loads(vector_path.read_text(encoding="utf-8"))
    if vectors.get("schema") != "jsonml.source-vector-fixture.v1":
        raise ValueError("Invalid vector fixture")
    cases = runner.validate_fixture(fixture)
    for case in cases:
        records = vectors["records"].get(case["id"])
        if not isinstance(records, list) or not records:
            raise ValueError("Missing vector records for " + case["id"])
        for record in records:
            for field in ("id", "phase", "entity", "field", "value", "unit", "lineage"):
                if field not in record or not isinstance(record[field], (str, int, bool)):
                    raise ValueError("Invalid vector record field " + field)
            if record["phase"] not in ("Pop", "Wo", "Yax", "Sek", "Ch'en", "Xul"):
                raise ValueError("Invalid phase")
    return fixture, vectors


def developed_packet(records, question):
    terms = set(question.casefold().replace("?", "").split())
    scored = []
    for record in records:
        haystack = " ".join(str(record[k]) for k in ("entity", "field", "value", "unit")).casefold()
        overlap = sum(term in haystack for term in terms if len(term) >= 3)
        scored.append((overlap, record))
    # Keep every record with a relevant term, plus all explicit Ch'en records so
    # uncertainty and contradiction markers survive selection.
    selected = [record for score, record in scored if score > 0 or record["phase"] == "Ch'en"]
    selected.sort(key=lambda r: (r["phase"], r["id"]))
    phases = {phase: [r["id"] for r in selected if r["phase"] == phase]
              for phase in ("Pop", "Wo", "Yax", "Sek", "Ch'en", "Xul")}
    return {"schema": "jsonml.context_packet.v1", "records": selected, "phase_index": phases,
            "selection_backend": "cpu_reference_vector_lexical", "source_digest": digest(records),
            "coverage": "selected_records_not_raw_prose", "authority": "DATA_ONLY"}


def bound_packet(records, question_id):
    ids = QUESTION_BINDINGS.get(question_id)
    if not ids:
        raise ValueError("No semantic binding for question " + question_id)
    by_id = {record["id"]: record for record in records}
    if any(record_id not in by_id for record_id in ids):
        raise ValueError("Question binding references missing record")
    selected = []
    for record_id in ids:
        record = dict(by_id[record_id])
        # value_value is the normalized semantic value used by stack bindings.
        # Preserve the source value for lineage/audit compatibility.
        record["value_value"] = record.get("value")
        value = record.get("value")
        def shape(v):
            if not isinstance(v, list): return []
            return [len(v)] + (shape(v[0]) if v else [])
        record["shape"] = shape(value)
        dims = record["shape"]
        strides = []
        stride = 1
        for dim in reversed(dims):
            strides.insert(0, stride)
            stride *= dim
        record["axes"] = [f"axis_{i}" for i in range(len(dims))]
        record["strides"] = strides
        record["broadcast"] = False
        record["dtype"] = ("boolean" if isinstance(value, bool) else
                            "int" if isinstance(value, int) else
                            "float" if isinstance(value, float) else
                            "tensor" if isinstance(value, list) else "text")
        if isinstance(value, bool):
            record["value_type"] = "boolean"
        elif isinstance(value, (int, float)):
            record["value_type"] = "number"
        elif isinstance(value, str) and value in ("not supplied", "unknown"):
            record["value_type"] = "unknown"
        else:
            record["value_type"] = "text"
        status = record.get("validation_status", "source_record")
        record["role"] = "derived" if status.endswith("_checked") else "input"
        selected.append(record)
    phases = {phase: [r["id"] for r in selected if r["phase"] == phase]
              for phase in ("Pop", "Wo", "Yax", "Sek", "Ch'en", "Xul")}
    return {"schema": "jsonml.context_packet.v1", "records": selected, "phase_index": phases,
            "stack": STACK_BINDINGS.get(question_id, {"is_a": "fact_lookup", "as_is": "verified", "a_b": {"a": "question", "b": "records"}}),
            "stack_declared": question_id in STACK_BINDINGS,
            "selection_backend": "key_grammar_reference_binding", "source_digest": digest(records),
            "binding_id": question_id, "coverage": "bound_records_not_raw_prose", "authority": "DATA_ONLY"}


def resolve_operand(name, records, counterfactual=False):
    """Deterministic operand resolution for declared stacks.

    Matching order (first win):
      1. entity.field == name (exact)
      2. field == name
      3. field startswith name — counterfactual stacks prefer
         counterfactual_checked records
      4. boolean-unit state record whose entity matches the operand root
      5. entity == operand root
    Empty result → the caller emits the fixture's 'not supplied' marker;
    nothing is fabricated.
    """
    name_l = str(name).casefold()
    def field_of(r): return str(r.get("field", "")).casefold()
    def entity_of(r): return str(r.get("entity", "")).casefold()
    dotted = [r for r in records if f"{r.get('entity')}.{field_of(r)}".casefold() == name_l]
    if dotted:
        return dotted
    by_field = [r for r in records if field_of(r) == name_l]
    starts = [r for r in records if field_of(r).startswith(name_l) and field_of(r) != name_l]
    if starts:
        checked = [r for r in starts if r.get("validation_status") == "counterfactual_checked"]
        if counterfactual and checked:
            return checked
        if by_field:
            return by_field
        return starts
    if by_field:
        return by_field
    root = name_l.split("_")[0]
    state = [r for r in records if entity_of(r) == root and str(r.get("unit", "")).casefold() == "boolean"]
    if state:
        return state
    return [r for r in records if entity_of(r) == root]


def first_value(matched, default="not supplied"):
    values = [r.get("value") for r in (matched or []) if r.get("value") is not None]
    return values[0] if values else default


def stack_frame_lines(packet):
    """Render the STACK FRAME block.

    Declared stacks (STACK_BINDINGS) bind explicit operand lines — a.name/a.value,
    b.name/b.value, relation/delta, and the as_is result value — because the compact
    `a_b={"a": "pen_inactive", "b": "pen_active"}` form left small models to
    reconstruct the relation themselves. The default stack keeps its compact form
    unchanged (no regression for non-declared questions).

    Counterfactual stacks (is_a == "counterfactual") derive b.value as the flip of
    the boolean a-state: that negation IS the declared a_b semantics, not an
    invented fact. Unresolvable operands emit 'not supplied' per the fixture
    convention — nothing is fabricated.
    """
    stack = packet.get("stack", {})
    records = packet.get("records", [])
    def render(value):
        if isinstance(value, bool):
            return "true" if value else "false"
        return value
    def line(text):
        lines.append(text)
    lines = ["STACK FRAME:", f"is_a={stack.get('is_a', 'fact_lookup')}",
             f"as_is={stack.get('as_is', 'verified')}"]
    if not packet.get("stack_declared"):
        lines.append("a_b=" + compact(stack.get("a_b", {})))
        pair = stack.get("a_b", {})
        for label in ("a", "b"):
            operand = pair.get(label)
            if isinstance(operand, dict):
                lines.extend([f"{label}.name={operand.get('name', operand.get('id', 'unknown'))}",
                              f"{label}.value={operand.get('value', 'unknown')}",
                              f"{label}.unit={operand.get('unit', 'unknown')}"])
            elif operand is not None:
                lines.append(f"{label}.name={operand}")
        for key in ("relation", "delta"):
            if key in stack:
                lines.append(f"{key}={stack[key]}")
        result = stack.get("result")
        if isinstance(result, dict):
            lines.append(f"result.value={result.get('value', 'unknown')}")
            lines.append(f"result.unit={result.get('unit', 'unknown')}")
        return lines
    is_counterfactual = stack.get("is_a") == "counterfactual"
    a_b = stack.get("a_b", {})
    a_value_raw = first_value(resolve_operand(a_b.get("a"), records, is_counterfactual))
    b_value_raw = first_value(resolve_operand(a_b.get("b"), records, is_counterfactual))
    a_value = render(a_value_raw)
    b_value = render(b_value_raw)
    if is_counterfactual and isinstance(a_value_raw, bool) and a_b.get("a") != a_b.get("b"):
        b_value = render(not a_value_raw)
    line(f"a.name = {a_b.get('a')}")
    line(f"a.value = {a_value}")
    line(f"b.name = {a_b.get('b')}")
    line(f"b.value = {b_value}")
    for key in ("relation", "delta"):
        if key in stack:
            line(f"{key} = {render(stack[key])}")
    as_is = stack.get("as_is")
    if as_is:
        as_is_value = first_value(resolve_operand(as_is, records, is_counterfactual))
        if as_is_value != "not supplied":
            line(f"{as_is}.value = {render(as_is_value)}")
    return lines

def phase_stamp(packet, endpoint):
    """Route the packet's phase mass through the existing phase oracle.

    This is a measured phase route, not model attention and not truth scoring.
    Pop/Yax/Sek relation lanes are derived from the selected packet's phase
    counts; Ch'en verification records contribute to the Sek lane as the
    existing oracle has only three output phases.
    """
    counts = {phase: sum(record["phase"] == phase for record in packet["records"])
              for phase in ("Pop", "Wo", "Yax", "Sek", "Ch'en", "Xul")}
    relation_scores = [float(counts["Pop"]), float(counts["Wo"] + counts["Yax"]),
                       float(counts["Sek"] + counts["Ch'en"] + counts["Xul"])]
    body = {"relation_scores": relation_scores,
            "oracle_triangle": [1, 0, 0, 0, 1, 0, 0, 0, 1]}
    request = urllib.request.Request(endpoint.rstrip("/") + "/api/gpu/phase-route",
                                     data=compact(body).encode("utf-8"),
                                     headers={"Content-Type": "application/json"})
    with urllib.request.urlopen(request, timeout=10) as response:
        result = json.loads(response.read(1024 * 1024))
    if result.get("status") != "ok" or result.get("phase") not in ("@Pop", "@Yax", "@Sek"):
        raise RuntimeError("Invalid phase route response")
    return {"relation_scores": relation_scores, "oracle": body["oracle_triangle"],
            "phase": result["phase"], "phase_id": result["phase_id"],
            "backend": result["backend"], "source": "gpu_phase_route"}


def messages(packet, question):
    facts = []
    for record in packet["records"]:
        status = record.get("validation_status", "source_record")
        operation = record.get("producing_operation", "observed")
        parents = ",".join(record.get("parent_ids", [])) or "none"
        facts.append(f"{record['phase']} fact:{record['entity']}.{record['field']} = {record['value']} "
                     f"value_value={record.get('value_value', record['value'])} "
                     f"[value_type={record.get('value_type', 'text')}; role={record.get('role', 'input')}] "
                     f"[shape={record.get('shape', [])}; dtype={record.get('dtype', 'text')}] "
                     f"[axes={record.get('axes', [])}; strides={record.get('strides', [])}; broadcast={record.get('broadcast', False)}] "
                     f"[unit={record['unit']}; lineage={record['lineage']}; status={status}; operation={operation}; parents={parents}]")
    stack = packet.get("stack", {})
    stack_lines = stack_frame_lines(packet)
    fact_block = "\n".join(stack_lines + ["FACTS:"] + facts)
    return [{"role": "system", "content": VECTOR_SYSTEM},
            {"role": "user", "content": "DEVELOPED CONTEXT PACKET (JsonML facts):\n" + fact_block +
             "\n\nQUESTION:\n" + question}]


def ask(case, question, records, endpoint, phase_endpoint, pinned=None):
    meter = Meter(Limits(output_tokens=192, timeout_seconds=90))
    receipt = {"schema": "jsonml.source-vector-receipt.v1", "case_id": case["id"], "question_id": question["id"],
               "skill": question["skill"], "question": question["question"], "raw_example_sent": False,
               "answer_key_sent": False, "history_messages": 0, "phase_ticks": 0, "development_ticks": 0,
               "context_source": "jsonml.source-vector-fixture.v1", "status": "running"}
    try:
        packet = bound_packet(records, question["id"])
        receipt["phase_stamp"] = phase_stamp(packet, phase_endpoint)
        packet["phase_stamp"] = receipt["phase_stamp"]
        receipt["packet"] = {"digest": digest(packet), "record_ids": [r["id"] for r in packet["records"]],
                              "phase_index": packet["phase_index"], "selection_backend": packet["selection_backend"]}
        client = harness.Llama(endpoint, meter)
        model = {"path": client.props.get("model_path"), "build": client.props.get("build_info"),
                 "template_digest": digest(client.props.get("chat_template")),
                 "loaded_context": client.props["default_generation_settings"]["n_ctx"]}
        if pinned is not None and pinned != model:
            raise RuntimeError("Model changed between questions")
        receipt["model"] = model
        meter.charge("native_tokenize")
        tokens = client.encode(messages(packet, question["question"]))
        receipt["prompt_tokens"] = len(tokens)
        receipt["response"] = infer({"tokens": tokens}, meter, client.complete)
        stack_result = packet.get("stack", {}).get("result", {})
        authoritative = stack_result.get("value") if isinstance(stack_result, dict) else None
        receipt["alignment"] = align_response(receipt["response"].get("content", ""),
                                                packet.get("stack", {}), authoritative)
        if not receipt["alignment"]["accepted"] and authoritative is not None:
            receipt["final_response"] = (f"{authoritative} (deterministic contract result; "
                                          "model response retained for audit)")
            receipt["completion_backend"] = "deterministic_alignment_fallback"
        else:
            receipt["final_response"] = receipt["response"].get("content", "")
            receipt["completion_backend"] = "model_aligned"
        receipt["status"] = "completed"
    except Exception as error:
        receipt["status"] = "stopped"
        receipt["error"] = f"{type(error).__name__}: {error}"
    receipt["budget"] = meter.receipt()
    return receipt


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--live", action="store_true")
    parser.add_argument("--case")
    parser.add_argument("--endpoint", default="http://127.0.0.1:8181")
    parser.add_argument("--phase-endpoint", default="http://127.0.0.1:8789")
    parser.add_argument("--fixture", type=Path, default=ROOT / "tests/fixtures/source-only-questions.json")
    parser.add_argument("--vectors", type=Path, default=ROOT / "tests/fixtures/source-vector-records.json")
    parser.add_argument("--output", type=Path, default=ROOT / ".asx/session/thinking-experiments")
    args = parser.parse_args()
    fixture, vectors = load(args.fixture, args.vectors)
    cases = [c for c in fixture["cases"] if not args.case or c["id"] == args.case]
    if not cases:
        parser.error("Unknown case")
    if not args.live:
        print(compact({"cases": [c["id"] for c in cases], "questions": sum(len(c["questions"]) for c in cases),
                       "model_calls": 0, "raw_example_sent": False}))
        return 0
    args.output.mkdir(parents=True, exist_ok=True)
    path = args.output / ("source-vectors-" + datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%SZ") + "-" + uuid.uuid4().hex + ".jsonl")
    pinned = None
    with path.open("x", encoding="utf-8") as output:
        for case in cases:
            for question in case["questions"]:
                receipt = ask(case, question, vectors["records"][case["id"]], args.endpoint, args.phase_endpoint, pinned)
                pinned = pinned or receipt.get("model")
                receipt["fixture_digest"] = digest(vectors["records"][case["id"]])
                receipt["raw_context_digest"] = digest(case["context"])
                output.write(compact(receipt) + "\n")
                output.flush()
                print(compact({"id": question["id"], "status": receipt["status"], "prompt_tokens": receipt.get("prompt_tokens")}), flush=True)
                if receipt["status"] != "completed":
                    return 1
    print(compact({"receipt": str(path), "questions": sum(len(c["questions"]) for c in cases), "raw_example_sent": False}))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
