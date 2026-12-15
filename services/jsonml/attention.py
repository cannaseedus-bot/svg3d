"""Deterministic semantic-axis attention primitives."""

def weighted_axis_fold(values, weights, axes=("V", "R", "C", "W", "I")):
    if not isinstance(values, (list, tuple)) or not isinstance(weights, (list, tuple)):
        raise ValueError("values and weights must be sequences")
    if len(values) != len(weights) or len(values) != len(axes):
        raise ValueError("semantic axis lengths must match")
    if any(not isinstance(v, (int, float)) for v in list(values) + list(weights)):
        raise ValueError("semantic attention values must be numeric")
    total = sum(float(w) for w in weights)
    if total <= 0:
        raise ValueError("attention weights must have positive mass")
    score = sum(float(v) * float(w) for v, w in zip(values, weights)) / total
    return {"value": score, "value_type": "number", "unit": "attention_score",
            "axis": list(axes), "reduction": "weighted_sum", "weights": list(weights)}
