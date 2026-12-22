#!/usr/bin/env python3
"""Builds "BASH SEQ Key Link.amxd": a Max for Live MIDI effect that tells the FM-1 Live's key and scale (Live 12).
It sends CC 102-105 every 2 seconds and at every change, and passes no notes. No scripts or externals needed."""
import json, struct, sys, os
B, L = [], []
def add(cls, text=None, ins=1, outs=1, rect=None, **k):
    i = "obj-%d" % (len(B) + 1)
    b = {"id": i, "maxclass": cls, "numinlets": ins, "numoutlets": outs, "patching_rect": [30 + len(B) % 6 * 170, 220 + len(B) // 6 * 44, 150, 22]}
    if outs: b["outlettype"] = [""] * outs
    if text is not None: b["text"] = text
    if rect: b["presentation"] = 1; b["presentation_rect"] = rect
    b.update(k); B.append({"box": b}); return i
def obj(t, i, o): return add("newobj", t, i, o)
def msg(t): return add("message", t, 2, 1)
def w(a, ao, b, bi): L.append({"patchline": {"source": [a, ao], "destination": [b, bi]}})
AMB, GRY = [1, .722, 0, 1], [.55, .54, .53, 1]
add("panel", None, 1, 0, [0, 0, 190, 169], bgcolor=[.08, .08, .086, 1], background=1, mode=0)
add("comment", "BASH SEQ", 1, 0, [10, 8, 170, 24], fontsize=16.0, fontface=1, textcolor=AMB)
add("comment", "KEY LINK", 1, 0, [10, 28, 170, 18], fontsize=10.0, textcolor=GRY)
keyt = add("comment", "...", 1, 0, [10, 58, 60, 34], fontsize=24.0, fontface=1, textcolor=[.92, .9, .87, 1])
sclt = add("comment", "...", 1, 0, [10, 90, 170, 20], fontsize=12.0, textcolor=[.27, .84, .63, 1])
add("comment", "Set this track's MIDI To: the FM-1", 1, 0, [10, 140, 175, 18], fontsize=9.0, textcolor=GRY)
dev = obj("live.thisdevice", 1, 3); start = obj("t b b", 1, 2); pathm = msg("path live_set"); path = obj("live.path", 1, 3)
w(dev, 0, start, 0); w(start, 1, pathm, 0); w(pathm, 0, path, 0)
root, scale, name = obj("live.observer root_note", 2, 2), obj("live.observer scale_intervals", 2, 2), obj("live.observer scale_name", 2, 2)
for o in (root, scale, name): w(path, 0, o, 1)
bits, tot = obj("vexpr 1 << $i1", 1, 1), obj("zl.sum", 2, 2)
w(scale, 0, bits, 0); w(bits, 0, tot, 0)
pak = obj("pak 0 0", 2, 1); w(root, 0, pak, 0); w(tot, 0, pak, 1)
keep = obj("zl.reg", 2, 2); w(pak, 0, keep, 0)                      # a change goes out at once ...
met, on = obj("metro 2000", 2, 1), msg("1"); w(start, 0, on, 0); w(on, 0, met, 0); w(met, 0, keep, 0)   # ... and again every 2 s
un = obj("unpack 0 0", 1, 2); w(keep, 0, un, 0)
tr = obj("t i i", 1, 2)                                             # the mask in two halves, then the check
w(un, 1, tr, 0)
lo, hi = obj("& 127", 2, 1), obj(">> 7", 2, 1); w(tr, 1, lo, 0); w(tr, 0, hi, 0)
allp = obj("pack 0 0 0", 3, 1); w(lo, 0, allp, 1); w(hi, 0, allp, 2); w(un, 0, allp, 0)
sp = obj("unpack 0 0 0", 1, 3); pk = obj("pack 0 0 0 0", 4, 1); ex = obj("expr ($i1 ^ $i2) ^ ($i3 ^ 85)", 3, 1)
t1 = obj("t i i", 1, 2)
w(allp, 0, sp, 0); w(sp, 2, ex, 2); w(sp, 2, pk, 2); w(sp, 1, ex, 1); w(sp, 1, pk, 1); w(sp, 0, t1, 0); w(t1, 1, ex, 0); w(ex, 0, pk, 3); w(t1, 0, pk, 0)
out, it, mo = msg("176 102 $1, 176 103 $2, 176 104 $3, 176 105 $4"), obj("iter", 1, 1), obj("midiout", 1, 0)
w(pk, 0, out, 0); w(out, 0, it, 0); w(it, 0, mo, 0)
one, look, sk, names, ss = obj("+ 1", 2, 1), obj("zl.lookup", 2, 2), obj("prepend set", 2, 1), msg("C C# D D# E F F# G G# A A# B"), obj("prepend set", 2, 1)
w(dev, 0, names, 0); w(names, 0, look, 1); w(root, 0, one, 0); w(one, 0, look, 0); w(look, 0, sk, 0); w(sk, 0, keyt, 0); w(name, 0, ss, 0); w(ss, 0, sclt, 0)
patch = {"patcher": {"fileversion": 1, "appversion": {"major": 8, "minor": 6, "revision": 0, "architecture": "x64", "modernui": 1},
    "classnamespace": "box", "rect": [60.0, 80.0, 1100.0, 700.0], "openinpresentation": 1, "default_fontsize": 10.0, "default_fontname": "Arial",
    "gridsize": [15.0, 15.0], "boxes": B, "lines": L, "devicewidth": 190.0, "tags": "Kalabash", "digest": "",
    "description": "Sends Live's key and scale to an FM-1 running BASH SEQ. By Kalabash."}}
ids = {b["box"]["id"]: b["box"] for b in B}
for l in L:
    s, d = l["patchline"]["source"], l["patchline"]["destination"]
    assert s[1] < ids[s[0]]["numoutlets"] and d[1] < ids[d[0]]["numinlets"], (l, ids[s[0]].get("text"), ids[d[0]].get("text"))
assert len(ids) == len(B)
data = json.dumps(patch, indent=1).encode() + b"\0"
fn = os.path.join(sys.argv[1] if len(sys.argv) > 1 else ".", "BASH SEQ Key Link.amxd")
open(fn, "wb").write(b"ampf" + struct.pack("<I", 4) + b"mmmm" + b"meta" + struct.pack("<II", 4, 0) + b"ptch" + struct.pack("<I", len(data)) + data)
print(fn, len(B), "objects", len(L), "cords")
