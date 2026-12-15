"""Evaluate a saved experiment without making model calls or modifying receipts."""
import argparse
import hashlib
import json
from pathlib import Path
import re


def evaluate(receipts, expected):
    arms = []
    for receipt in receipts:
        projection = receipt.get("projection", {})
        packet = projection.get("packet", {})
        content = receipt.get("response", {}).get("content", "")
        checks = {name: bool(re.search(pattern, content, re.IGNORECASE))
                  for name, pattern in expected["checks"].items()} if receipt["arm"] != "deterministic" else None
        if receipt["arm"] in ("selected", "developed"):
            ids = {o["id"] for group in packet.get("observations", []) for o in group["observations"]}
            fidelity = {"required_observations_preserved": set(expected["required_observation_ids"]) <= ids,
                        "computed_value": any(c["value"] == expected["computed_value"] for c in packet.get("computed", [])) if receipt["arm"] == "developed" else None,
                        "conflict_retained": any(g["conflict"] and g["distinct_lineages"] == 2 for g in packet.get("observations", []))}
        else:
            fidelity = None
        arms.append({"arm": receipt["arm"], "status": receipt["status"], "answer_checks": checks,
                     "packet_fidelity": fidelity, "prompt_tokens": projection.get("prompt_tokens"),
                     "model_calls": receipt["budget"]["model_calls"],
                     "clocks": receipt["budget"].get("clocks"),
                     "resources": receipt.get("resources"),
                     "output_tokens": receipt.get("response", {}).get("tokens_predicted"),
                     "operations": receipt["budget"]["operations_used"],
                     "elapsed_ms": receipt["budget"]["elapsed_ms"],
                     "backend_timings": receipt.get("response", {}).get("timings"),
                     "packet_utf8_bytes": len(json.dumps(packet, ensure_ascii=False).encode("utf-8")),
                     "development_json_bytes": len(json.dumps(receipt.get("development", {}), ensure_ascii=False).encode("utf-8")),
                     "response": content, "deterministic_result": receipt.get("deterministic_result"), "error": receipt.get("error")})
    by_arm = {r["arm"]: r for r in receipts}
    comparison = None
    if "selected" in by_arm and "developed" in by_arm:
        b, c = by_arm["selected"], by_arm["developed"]
        def ids(r):
            return {o["id"] for g in r.get("projection", {}).get("packet", {}).get("observations", []) for o in g["observations"]}
        comparable = (b["status"] == c["status"] == "completed" and bool(b.get("model")) and
                      all(b.get(k) == c.get(k) for k in ("model", "input_digest", "generation", "instructions_digest")) and
                      b["budget"]["limits"] == c["budget"]["limits"] and ids(b) == ids(c))
        evaluated = {a["arm"]: a for a in arms}
        comparison = {"comparable_completed_arms": comparable,
                      "same_projected_observation_ids": ids(b) == ids(c),
                      "scope": "same CPU reference selector; developed adds checked arithmetic and parent-lineage inspection"}
        if comparable:
            comparison.update({"developed_minus_selected": {
                "answer_checks_passed": sum(evaluated["developed"]["answer_checks"].values()) - sum(evaluated["selected"]["answer_checks"].values()),
                "prompt_tokens": evaluated["developed"]["prompt_tokens"] - evaluated["selected"]["prompt_tokens"],
                "operations": evaluated["developed"]["operations"] - evaluated["selected"]["operations"],
                "elapsed_ms": round(evaluated["developed"]["elapsed_ms"] - evaluated["selected"]["elapsed_ms"], 3)}})
    return {"schema": "thinking-well.evaluation.v2", "arms": arms, "development_vs_selection": comparison,
            "scope": "one synthetic task; serialized byte counts are not GPU allocations; Python peak excludes server memory",
            "quality_claim": "fixture checks only; no general improvement established"}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("receipt", type=Path)
    parser.add_argument("--expect", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    data = args.receipt.read_bytes()
    expected = args.expect.read_bytes()
    result = evaluate([json.loads(line) for line in data.splitlines() if line], json.loads(expected))
    result["receipt_sha256"] = hashlib.sha256(data).hexdigest()
    result["expectations_sha256"] = hashlib.sha256(expected).hexdigest()
    with args.output.open("x", encoding="utf-8") as out:
        json.dump(result, out, indent=2, ensure_ascii=False)
        out.write("\n")
    print(json.dumps(result, indent=2, ensure_ascii=False))


if __name__ == "__main__":
    main()
