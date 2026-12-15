"""NEXT correction verification: explicit a_b operand binding lines in the STACK FRAME.

Builds the coding-3 and coding-1 context packets through the real bound_packet →
messages path and asserts the explicit STACK FRAME lines match the requested form:

    a.name = pen_inactive
    a.value = false
    b.name = pen_active
    b.value = true
    delta = 10
    result.value = 31

Also verifies: coding-1 keeps the compact default-stack form (only the delta-bearing
relation gains explicit lines), and the rendered weights are JSON-cased (false/true).
"""
import importlib.util
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("bsv", ROOT / "scripts/benchmark-source-vectors.py")
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)

fixture = json.loads((ROOT / "tests/fixtures/source-only-questions.json").read_text(encoding="utf-8"))
vectors = json.loads((ROOT / "tests/fixtures/source-vector-records.json").read_text(encoding="utf-8"))
coding_case = next(case for case in fixture["cases"] if case["id"] == "coding")
coding_records = vectors["records"]["coding"]


def stack_block(question_id):
    q = next(q for q in coding_case["questions"] if q["id"] == question_id)
    packet = mod.bound_packet(coding_records, q["id"])
    content = mod.messages(packet, q["question"])[1]["content"]
    lines = content.split("\n")
    start = lines.index("STACK FRAME:")
    end = lines.index("FACTS:")
    return lines[start:end]


# ── coding-3: the explicit binding exactly as requested ──────────────────────────
EXPECTED3 = [
    "STACK FRAME:",
    "is_a=counterfactual",
    "as_is=result",
    "a.name = pen_inactive",
    "a.value = false",
    "b.name = pen_active",
    "b.value = true",
    "delta = 10",
    "result.value = 31",
]
stack3 = stack_block("coding-3")
status3 = "PASS" if stack3 == EXPECTED3 else "FAIL"
print(f"[{status3}] coding-3 STACK FRAME — explicit operand binding")
if stack3 != EXPECTED3:
    print(f"   got:      {stack3}")
    print(f"   expected: {EXPECTED3}")
else:
    print("   " + "\n   ".join(stack3))

# ── the six decisive lines in the model's input ──────────────────────────────────
wanted = ["a.name = pen_inactive", "a.value = false", "b.name = pen_active",
          "b.value = true", "delta = 10", "result.value = 31"]
present = all(w in stack3 for w in wanted)
print(f"[{'PASS' if present else 'FAIL'}] all six explicit lines present in the model input")

# ── coding-1: default stack keeps its compact, unchanged form ────────────────────
stack1 = stack_block("coding-1")
stack1_flat = "".join(stack1)
no_regression = ("a_b=" in stack1_flat) and ("a.name = pen_inactive" not in stack1_flat) and ("a.name = false" not in stack1_flat)
print(f"[{'PASS' if no_regression else 'FAIL'}] coding-1 default stack unchanged (compact a_b, no explicit operand lines)")

print(f"\ncoding-3 STACK FRAME as the model will receive it:\n" + "\n".join(stack3))
