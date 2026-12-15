"""Verified semantic accumulation buffer (CPU reference implementation)."""
import math

class AccumulationBuffer:
    def __init__(self, shape, axes, dtype="float32", initial=0.0, bounds=None):
        if not shape or any(int(d) <= 0 for d in shape) or len(shape) != len(axes):
            raise ValueError("shape and axes must be non-empty and aligned")
        self.shape, self.axes, self.dtype = list(shape), list(axes), dtype
        self.bounds = bounds
        self.state = [float(initial)] * math.prod(self.shape)

    def propose(self, contribution, law="sum"):
        values = list(contribution)
        if len(values) != len(self.state):
            raise ValueError("contribution shape does not match buffer")
        if any(not math.isfinite(float(v)) for v in values):
            raise ValueError("contribution must be finite")
        if law == "sum": next_state = [a + float(b) for a, b in zip(self.state, values)]
        elif law == "max": next_state = [max(a, float(b)) for a, b in zip(self.state, values)]
        elif law == "min": next_state = [min(a, float(b)) for a, b in zip(self.state, values)]
        else: raise ValueError("unsupported accumulation law")
        if self.bounds and any(v < self.bounds[0] or v > self.bounds[1] for v in next_state):
            raise ValueError("accumulation exceeds bounds")
        return next_state

    def commit(self, next_state):
        if len(next_state) != len(self.state) or any(not math.isfinite(float(v)) for v in next_state):
            raise ValueError("invalid state commit")
        self.state = [float(v) for v in next_state]
        return self.state[:]
