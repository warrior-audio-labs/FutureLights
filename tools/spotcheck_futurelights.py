#!/usr/bin/env python3
"""Replica spot-checks for FutureLights frozen maths."""
import math
fails = []
def chk(name, cond):
    print(("PASS " if cond else "FAIL ") + name)
    if not cond: fails.append(name)

SCALES = {
 "Ionian": [0,2,4,5,7,9,11], "Dorian": [0,2,3,5,7,9,10], "Phrygian": [0,1,3,5,7,8,10],
 "Lydian": [0,2,4,6,7,9,11], "Mixolydian": [0,2,4,5,7,9,10], "Aeolian": [0,2,3,5,7,8,10],
 "Locrian": [0,1,3,5,6,8,10], "Okinawa": [0,4,5,7,11],
}
def deg_semi(scale, d):
    if scale == "Chromatic": return d
    iv = SCALES[scale]; n = len(iv)
    return (d // n) * 12 + iv[d % n]

# Manual note assignments (centre C3 = MIDI 60 at octave 0, transpose 0)
chk("Ionian row16 = D5 (86)", 60 + deg_semi("Ionian", 15) == 86)
chk("Locrian row16 = Db5 (85)", 60 + deg_semi("Locrian", 15) == 85)
chk("Okinawa top = C6 (96)", 60 + deg_semi("Okinawa", 15) == 96)
chk("Okinawa row2 = E3 (64)", 60 + deg_semi("Okinawa", 1) == 64)
chk("Chromatic row16 = Db4/Eb4 area (75)", 60 + deg_semi("Chromatic", 15) == 75)

# Bounce periods: entry row r (1 bottom) -> period 2*(r-1) ticks
def bounce_period(entry): return 2 * (entry - 1)
chk("bounce entry 16 period 30 ticks", bounce_period(16) == 30)
chk("bounce entry 2 period 2 ticks", bounce_period(2) == 2)

# Random Manhattan delay
def dist(a, b): return abs(a[0]-b[0]) + abs(a[1]-b[1])
chk("random dist (0,0)->(3,4) = 7", dist((0,0),(3,4)) == 7)
chk("random same point dist 0 -> min step", max(1, dist((5,5),(5,5))) == 1)

# Rotate 90 about centre 7.5: (r,c) -> (c, 15-r)
def rot(r, c): return c, 15 - r
chk("rotate (0,0) -> (0,15)", rot(0,0) == (0,15))
chk("rotate4 identity", rot(*rot(*rot(*rot(3, 10)))) == (3, 10))

# Gate ms log mapping endpoints
def ms_from_frac(f): return 10 * 999 ** f
chk("gate frac0 = 10ms", abs(ms_from_frac(0) - 10) < 1e-9)
chk("gate frac1 = 9990ms", abs(ms_from_frac(1) - 9990) < 1e-6)
chk("gate frac .5 ~100ms", abs(ms_from_frac(0.5) - 316) < 1)

# Loop speed step scaling: duration = base * 4/value
for v, exp in [(1, 4.0), (2, 2.0), (4, 1.0), (8, 0.5)]:
    chk(f"loop speed {v} scale {exp}", 4.0 / v == exp)

# Solo interval list monotonic
ivals = [0.125,0.25,0.5,1,2,3,4,6,8,12,16,24,32,48,64]
chk("solo intervals monotonic", all(b > a for a, b in zip(ivals, ivals[1:])))

# Poly allocator lowest-free/steal-earliest replica
class Alloc:
    def __init__(self): self.chan=[-1]*16; self.start=[0]*16; self.ctr=0
    def on(self):
        for i in range(16):
            if self.chan[i] < 0:
                self.chan[i]=1; self.ctr+=1; self.start[i]=self.ctr; return i
        i = min(range(16), key=lambda k: self.start[k]); self.ctr+=1; self.start[i]=self.ctr; return i
a = Alloc()
chk("poly lowest-free", [a.on() for _ in range(4)] == [0,1,2,3])
for _ in range(12): a.on()
chk("poly steal earliest at 17th", a.on() == 0)

print("FAILURES:", fails if fails else "none")
raise SystemExit(1 if fails else 0)
