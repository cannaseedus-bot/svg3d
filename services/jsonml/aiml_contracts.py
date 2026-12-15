"""Minimal AIML-to-deterministic-contract matcher."""
import json
import re
from pathlib import Path

RULES = Path(__file__).parents[2] / "io" / "aiml-grams" / "deterministic-contract-rules.json"

def load_rules(path=RULES):
    return json.loads(Path(path).read_text(encoding="utf-8"))

def match_contract(text, rules=None):
    """Return a contract skeleton; record IDs are resolved by the caller."""
    normalized = " ".join(str(text).upper().split())
    for rule in (rules or load_rules())["patterns"]:
        pattern = rule["pattern"]
        regex = "^" + re.escape(pattern).replace(r"\*", "(.+?)") + "$"
        hit = re.match(regex, normalized)
        if not hit:
            continue
        captures = list(hit.groups())
        contract = {"kind": rule["contract_kind"], "scope": rule["scope"], "captures": captures,
                    "binding": rule["binding"], "semantics": rule["semantics"], "execution": rule.get("execution")}
        if rule["binding"] == "a_b" and len(captures) >= 2:
            contract["a_b"] = {"a": captures[0], "b": captures[1]}
        elif rule["binding"] == "as_is_delta" and len(captures) >= 2:
            contract["as_is"] = captures[0]
            contract["delta"] = captures[1]
        elif rule["binding"] == "result_ids":
            contract["result_ids"] = [item.strip() for item in captures[0].split(",") if item.strip()] if captures else []
        return contract
    raise ValueError("No deterministic AIML contract pattern matched")

def resolve_bindings(contract, observations):
    """Bind matcher captures to explicit observation IDs and typed values."""
    by_name = {}
    for item in observations:
        by_name[item["id"].casefold()] = item
        by_name[f"{item.get('entity','')}.{item.get('field','')}".casefold()] = item
    def resolve(name):
        key = str(name).casefold()
        if key not in by_name:
            raise ValueError(f"Unresolved Snowball binding: {name}")
        item = by_name[key]
        return {"id": item["id"], "value": item["value"], "unit": item.get("unit", "")}
    if contract["binding"] == "a_b":
        contract["a_b"] = {"a": resolve(contract["a_b"]["a"]), "b": resolve(contract["a_b"]["b"])}
    elif contract["binding"] == "as_is_delta":
        contract["as_is"] = resolve(contract["as_is"])
        try:
            contract["delta"] = float(contract["delta"])
        except (TypeError, ValueError):
            raise ValueError("Counterfactual delta must be numeric")
    elif contract["binding"] == "result_ids":
        contract["result_ids"] = [resolve(name)["id"] for name in contract["result_ids"]]
    return contract
