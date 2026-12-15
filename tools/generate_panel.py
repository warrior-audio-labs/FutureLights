#!/usr/bin/env python3
"""Generate res/FutureLights.svg from frozen panel coordinates (720x380)."""
import pathlib

PX_W, PX_H = 720.0, 380.0
MM_W, MM_H = 243.8, 128.5
FX, FY = MM_W / PX_W, MM_H / PX_H

def text(x_px, y_px, s, size=2.0, anchor="middle", bold=False, fill="#d7dde2"):
    w = ' font-weight="bold"' if bold else ""
    return (f'<text x="{x_px * FX:.2f}" y="{y_px * FY:.2f}" font-family="Arial, sans-serif" '
            f'font-size="{size}" fill="{fill}" text-anchor="{anchor}"{w}>{s}</text>')

parts = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{MM_W}mm" height="{MM_H}mm" viewBox="0 0 {MM_W} {MM_H}">',
         f'<rect width="{MM_W}" height="{MM_H}" fill="#1f2630"/>',
         f'<rect x="0.3" y="0.3" width="{MM_W - 0.6:.1f}" height="{MM_H - 0.6:.1f}" fill="none" stroke="#4a5560"/>',
         text(PX_W / 2, 14, "FutureLights", size=4, bold=True, fill="#f0f0f0")]

for x, lab in [(40, "Run"), (95, "BPM"), (160, "Scale"), (230, "Transp"), (300, "Block"), (360, "Position"), (430, "Swing")]:
    parts.append(text(x, 18, lab, size=1.9))
for x, lab in [(60, "Layer"), (140, "Step/Col"), (220, "Row"), (320, "Section"),
               (420, "Push Pitch"), (472, "Push Hold"), (524, "Solo Pitch"), (576, "Solo Int"), (628, "Solo Hold")]:
    parts.append(text(x, 62, lab, size=1.8))
for i, lab in enumerate(["Sel 1", "Sel 2", "Sel 3", "Sw", "K1", "K2", "K3", "K4", "K5", "K6", "K7"]):
    parts.append(text(55 + i * 53, 105, lab, size=1.8))
for i in range(16):
    parts.append(text(35 + i * 40, 152, str(i + 1), size=1.8))
parts.append(text(685, 152, "Rec1", size=1.8))
for x, lab in [(60, "Draw1 P"), (95, "G"), (140, "Draw2 P"), (175, "G"), (230, "Push P"),
               (265, "G"), (320, "Solo P"), (355, "G"), (430, "Clock"), (465, "BlockCV"), (650, "Rec2")]:
    parts.append(text(x, 228, lab, size=1.7))
for i in range(16):
    parts.append(text(30 + i * 34, 239, f"A{i+1}", size=1.6))
for i in range(16):
    parts.append(text(30 + i * 34, 276, f"P{i+1}", size=1.6))
parts.append(text(600, 276, "PolyP", size=1.7))
for i in range(16):
    parts.append(text(30 + i * 34, 321, f"G{i+1}", size=1.6))
parts.append(text(600, 321, "PolyG", size=1.7))
parts.append(text(645, 321, "Evol", size=1.7))

parts.append("</svg>")
out = pathlib.Path(__file__).resolve().parent.parent / "res" / "FutureLights.svg"
out.write_text("\n".join(parts) + "\n")
print("wrote", out)
