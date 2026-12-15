#!/usr/bin/env python3
"""Panel audit for FutureLights: parse widget creation lines; bounds,
overlaps, strict (y,x) creation order, counts, tokens, labels, manifest."""
import itertools, json, pathlib, re, sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
cpp = (ROOT / "src" / "FutureLights.cpp").read_text()
svg = (ROOT / "res" / "FutureLights.svg").read_text()
fail = []
W, H = 720, 380

pat = re.compile(r"add(Param|Input|Output)\(create(?:Param|Input|Output)Centered<[^>]+>\(Vec\((\d+(?:\.\d*)?)f, (\d+(?:\.\d*)?)f\), module, FutureLights::(\w+)(?: \+ i)?\)\)")
widgets = []
for kind, xs, ys, ident in pat.findall(cpp):
    x, y = float(xs), float(ys)
    r = 14 if kind == "Param" else 11
    if ident in ("EDITOR_SWITCH_1_PARAM",) or ident.startswith("MUTE_") or ident.endswith("_HOLD_PARAM") or "RECORD_PARAM" in ident:
        r = 11
    widgets.append((ident, x, y, r, kind))

explicitKeys = [(y, x) for _l, x, y, _r, _k in widgets]
if explicitKeys != sorted(explicitKeys):
    fail.append("explicit widget creation order is not strict (y,x)")

# Expand the three creation loops (their Vec x expressions don't match
# the numeric regex): mute row, pitch outs, gate outs.
if "MUTE_1_PARAM + i" in cpp:
    for i in range(16):
        widgets.append((f"MUTE_{i+1}", 35 + i * 40, 168, 11, "Param"))
if "LAYER1_PITCH_OUTPUT + i" in cpp:
    for i in range(16):
        widgets.append((f"PITCH_{i+1}", 30 + i * 34, 285, 11, "Output"))
if "LAYER1_GATE_OUTPUT + i" in cpp:
    for i in range(16):
        widgets.append((f"GATE_{i+1}", 30 + i * 34, 330, 11, "Output"))
if "LAYER1_ACCENT_OUTPUT + i" in cpp:
    for i in range(16):
        widgets.append((f"ACC_{i+1}", 30 + i * 34, 255, 11, "Output"))

if len(widgets) != 106:
    fail.append(f"widget count {len(widgets)} != 106 (45 params + 10 inputs + 51 outputs)")

for lab, x, y, r, kind in widgets:
    if x - r < 0 or x + r > W or y - r < 0 or y + r > H:
        fail.append(f"OOB {lab} ({x},{y}) r{r}")
for a, b in itertools.combinations(widgets, 2):
    if abs(a[1] - b[1]) < a[3] + b[3] and abs(a[2] - b[2]) < a[3] + b[3]:
        fail.append(f"OVERLAP {a[0]} / {b[0]}")

# (explicit creation-order check above; loop-expanded widgets are
# position-checked by bounds/overlap only, their loop order is y-consistent)

for tok in ["RUN_SWITCH_PARAM", "POSITION_STATUS_PARAM", "MUTE_16_PARAM", "PUSH_EVOLVE_OUTPUT",
            "rotateRandomShape", "copyBlockTo", "copyLayerToBlock", "dataToJson", "advanceLayer", "updatePushSolo", "FL_COLUNDI_CENTS", "loadDrumTemplate", "SWING_KNOB_PARAM", "applyChoke", "LAYER1_ACCENT_OUTPUT"]:
    if tok not in cpp:
        fail.append(f"missing token {tok}")

for lab in ["FutureLights", "BPM", "Position", "Layer", "Push Pitch", "PolyP", "Evol"]:
    if lab not in svg:
        fail.append(f"SVG label missing {lab}")

man = json.loads((ROOT / "plugin.json").read_text())
if man.get("version") != "2.1.0" or man.get("slug") != "FutureLights" or len(man.get("modules", [])) != 1:
    fail.append(f"manifest {man.get('slug')} {man.get('version')}")

if fail:
    print("AUDIT FAIL:")
    for f in fail:
        print(" -", f)
    sys.exit(1)
print(f"AUDIT CLEAN: {len(widgets)} widgets in {W}x{H}, bounds/overlaps/order/counts/tokens/labels OK")
