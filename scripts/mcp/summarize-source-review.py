"""Bind a source-based review to immutable receipts and summarize all questions."""
import argparse
from collections import Counter, defaultdict
import hashlib
import json
from pathlib import Path


def summarize(receipts, review):
    if not receipts:
        raise ValueError("No receipts to review")
    for key in ("model", "fixture_digest", "instructions_digest", "generation"):
        if any(r.get(key) != receipts[0].get(key) for r in receipts):
            raise ValueError(f"Mixed run configuration: {key}")
    by_id = {r["question_id"]: r for r in receipts}
    grades = review["reviews"]
    if len(by_id) != len(receipts) or len({g["id"] for g in grades}) != len(grades) or {g["id"] for g in grades} != set(by_id):
        raise ValueError("Review must cover every unique receipt exactly once")
    counts, per_case = Counter(), defaultdict(Counter)
    for grade in grades:
        if grade["grade"] not in ("correct", "partial", "incorrect"):
            raise ValueError("Invalid grade")
        if by_id[grade["id"]]["status"] != "completed":
            raise ValueError("Stopped inference requires separate operational review")
        counts[grade["grade"]] += 1
        per_case[by_id[grade["id"]]["case_id"]][grade["grade"]] += 1
    return {"schema": "source-only-reasoning.summary.v1", "reviewer": review["reviewer"],
            "questions": len(receipts), "grades": dict(counts), "by_case": {k: dict(v) for k, v in per_case.items()},
            "inference_calls": sum(r["budget"]["model_calls"] for r in receipts),
            "prompt_tokens": sum(r["prompt_tokens"] for r in receipts),
            "output_tokens": sum(r["response"]["tokens_predicted"] for r in receipts),
            "elapsed_ms_sum": round(sum(r["budget"]["elapsed_ms"] for r in receipts), 3),
            "model": receipts[0]["model"],
            "scope": "Single-run inference baseline, source-based assistant review; not general reasoning accuracy."}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("review", type=Path)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    review_bytes = args.review.read_bytes()
    review = json.loads(review_bytes)
    source = args.review.parent / review["receipt"]
    data = source.read_bytes()
    result = summarize([json.loads(line) for line in data.splitlines() if line], review)
    result["receipt_sha256"] = hashlib.sha256(data).hexdigest()
    result["review_sha256"] = hashlib.sha256(review_bytes).hexdigest()
    with args.output.open("x", encoding="utf-8") as out:
        json.dump(result, out, indent=2)
        out.write("\n")
    print(json.dumps(result, indent=2))


if __name__ == "__main__":
    main()
