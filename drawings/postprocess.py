#!/usr/bin/env python3
"""Post-process the keymap-drawer YAML:

- drop unreachable empty spare layers from the diagram
- label the held activator cells
- keep the pipe shifted legend on backslash
"""
import sys, yaml

HELD = {
    "Nav":     {12: {"t": "Tab", "h": "held"}},
    "Symbols": {38: {"t": "Space", "h": "held"}},
    "Media":   {39: {"t": "Fn", "h": "held"}},
    "Digits":  {24: {"t": "123", "h": "tap/hold"}},
}

doc = yaml.safe_load(sys.stdin)
doc.pop("combos", None)

# Drop empty unreachable spare layers from the visual diagram.
doc["layers"] = {k: v for k, v in doc["layers"].items() if not k.startswith("Spare")}

for name, keys in doc["layers"].items():
    for i, k in enumerate(keys):
        if isinstance(k, dict) and k.get("type") == "held" and not k.get("t"):
            keys[i] = {"t": "held", "type": "held"}
    for pos, legend in HELD.get(name, {}).items():
        keys[pos] = {**legend, "type": "held"}
    if name.startswith(("Symbols", "Digits")):
        keys[31] = {"t": "\\", "s": "|"}

yaml.dump(doc, sys.stdout, sort_keys=False, allow_unicode=True, width=160)
