"""Deterministic session memory with WCR-backed entity gravity wells."""
from __future__ import annotations

from dataclasses import dataclass, field, replace
from collections import defaultdict
import hashlib
import json
import re


@dataclass
class MemoryFact:
    entity: str
    field: str
    value: str
    weight: float = 0.0
    confidence: float = 0.0
    relativity: float = 0.0
    observations: int = 0
    provenance: list[str] = field(default_factory=list)


@dataclass(frozen=True)
class MemoryEvent:
    sequence: int
    entity: str
    field: str
    value: str
    provenance: str

    def as_dict(self) -> dict:
        return {
            "sequence": self.sequence, "entity": self.entity,
            "field": self.field, "value": self.value,
            "provenance": self.provenance,
        }


class SessionMemory:
    """Accumulate facts without silently overwriting contradictory evidence."""

    def __init__(self) -> None:
        self._facts: dict[tuple[str, str, str], MemoryFact] = {}
        self._field_values: defaultdict[tuple[str, str], set[str]] = defaultdict(set)
        self._events: list[MemoryEvent] = []

    def observe(self, entity: str, field: str, value: str, provenance: str) -> MemoryFact:
        key = (entity.casefold(), field.casefold(), value.casefold())
        fact = self._facts.get(key)
        if fact is None:
            fact = MemoryFact(entity, field, value)
            self._facts[key] = fact
        fact.observations += 1
        fact.weight = min(1.0, 0.25 + 0.15 * fact.observations)
        fact.confidence = min(1.0, 0.40 + 0.12 * fact.observations)
        fact.relativity = 1.0
        if provenance not in fact.provenance:
            fact.provenance.append(provenance)
        self._field_values[(entity.casefold(), field.casefold())].add(value.casefold())
        if len(self._field_values[(entity.casefold(), field.casefold())]) > 1:
            fact.confidence = max(0.0, fact.confidence - 0.20)
        self._events.append(MemoryEvent(len(self._events) + 1, entity, field, value, provenance))
        return replace(fact, provenance=list(fact.provenance))

    @property
    def events(self) -> tuple[MemoryEvent, ...]:
        return tuple(self._events)

    def snapshot(self) -> dict:
        facts = []
        for fact in self._facts.values():
            facts.append({"entity": fact.entity, "field": fact.field, "value": fact.value,
                          "weight": fact.weight, "confidence": fact.confidence,
                          "relativity": fact.relativity, "observations": fact.observations,
                          "provenance": list(fact.provenance)})
        facts.sort(key=lambda item: (item["entity"].casefold(), item["field"].casefold(), item["value"].casefold()))
        return {"events": [event.as_dict() for event in self._events], "facts": facts}

    def snapshot_hash(self) -> str:
        payload = json.dumps(self.snapshot(), sort_keys=True, separators=(",", ":")).encode()
        return "sha256:" + hashlib.sha256(payload).hexdigest()

    def phase_binding(self, phase: str) -> dict:
        """Return phase metadata without inventing an unresolved score."""
        return {"phase": phase, "weight": None, "weight_status": "UNRESOLVED",
                "weight_source": "native_scorer_pending", "authority": "DATA_ONLY"}

    @classmethod
    def replay(cls, events: list[dict] | tuple[dict, ...]) -> "SessionMemory":
        memory = cls()
        expected = 1
        for event in events:
            if event.get("sequence") != expected:
                raise ValueError(f"event sequence gap: expected {expected}")
            memory.observe(event["entity"], event["field"], event["value"], event["provenance"])
            expected += 1
        return memory

    def relevant(self, entity: str, field: str | None = None) -> list[MemoryFact]:
        facts = [f for f in self._facts.values() if f.entity.casefold() == entity.casefold()]
        if field is not None:
            facts = [f for f in facts if f.field.casefold() == field.casefold()]
        return sorted(facts, key=lambda f: (f.weight * f.confidence * f.relativity), reverse=True)

    def facts_block(self, entity: str) -> str:
        facts = self.relevant(entity)
        lines = [f"FACTS:", f"entity:{entity}"]
        lines.extend(f"{fact.field}: {fact.value}" for fact in facts if fact.confidence > 0)
        lines.append("END FACTS")
        return "\n".join(lines)
