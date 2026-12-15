"""Response alignment gate for typed Snowball contracts."""
import re

def align_response(response, contract, authoritative=None):
    """Return an acceptance receipt; never rewrite the model's text."""
    text = str(response or "")
    required = []
    if authoritative is not None:
        required.append(str(authoritative))
    if contract.get("kind") == "comparison" and "delta" in contract:
        required.append(str(contract["delta"]))
    if contract.get("kind") == "counterfactual" and "result" in contract:
        required.append(str(contract["result"]))
    present = [value for value in required if re.search(r"(?<!\w)" + re.escape(value) + r"(?!\w)", text)]
    accepted = len(present) == len(required)
    return {"accepted": accepted, "required_values": required, "present_values": present,
            "status": "aligned" if accepted else "alignment_required", "response": text}
