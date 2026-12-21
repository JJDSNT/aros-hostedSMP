#!/usr/bin/env python3
"""D4: exhaustive check of the affinity change's memory ordering.

Enumerates every execution of small litmus tests under RC11 (the repaired
C11 model), which is weaker than x86-TSO and is what compilers map to ARM,
RISC-V and PowerPC. Each test abstracts one race between SetTaskAffinity()
and another CPU; "bad" is an outcome in which nobody looks for the task.
The controls drop an ordering step and must reach the bad outcome.
This checks the algorithm, not the compiled code, and treats an aligned
mask word, pointer or tc_State access as single (a relaxed atomic).

M mask word: 1 old, 0 cleared, 2 new.  S state: 0 waiting/earlier epoch,
1 ready, 2 running.  N CPU number.  P pending IPI word.
"""
import itertools, sys

def W(l, v, o=""): return ("W", l, v, o)
def R(l, r, o=""): return ("R", l, r, o)
def U(l, f, r, o="ar"): return ("U", l, f, r, o)      # atomic read-modify-write
F = ("F",)                                            # full (seq_cst) fence

def closure(n, e):
    m = [0] * n
    for a, b in e: m[a] |= 1 << b
    for k in range(n):
        for i in range(n):
            if m[i] >> k & 1: m[i] |= m[k]
    return m
def pairs(m): return [(i, j) for i in range(len(m)) for j in range(len(m)) if m[i] >> j & 1]
def acyclic(n, e): return not any(m >> i & 1 for i, m in enumerate(closure(n, e)))

def outcomes(init, threads, sections=()):
    """sections: (thread, first, last) critical sections of one lock"""
    ev = [("W", l, v, "") for l, v in init.items()]; th = [-1] * len(ev); at = {}
    for t, prog in enumerate(threads):
        for i, e in enumerate(prog): at[t, i] = len(ev); ev.append(e); th.append(t)
    n, ni = len(ev), len(init)
    sb = [(a, b) for a in range(n) for b in range(a + 1, n) if th[a] == th[b] != -1]
    base = sb + [(i, j) for i in range(ni) for j in range(ni, n)]
    wr = lambda i: ev[i][0] in "WU"; rd = lambda i: ev[i][0] in "RU"
    reads = [i for i in range(n) if rd(i)]
    fences = [i for i in range(n) if ev[i][0] == "F"]
    order = lambda i: ev[i][-1] if ev[i][0] != "F" else ""
    out, count = set(), 0
    for rf in itertools.product(*[[w for w in range(n) if wr(w) and w != r and ev[w][1] == ev[r][1]] for r in reads]):
        rf = dict(zip(reads, rf))
        if not acyclic(n, sb + [(w, r) for r, w in rf.items()]): continue
        val = {}
        def value(i):
            if i not in val: val[i] = ev[i][2] if ev[i][0] == "W" else ev[i][2](value(rf[i]))
            return val[i]
        locs = {l: [i for i in range(ni, n) if wr(i) and ev[i][1] == l] for l in init}
        for mos in itertools.product(*[itertools.permutations(v) for v in locs.values()]):
            seq = {l: [k] + list(p) for k, (l, p) in enumerate(zip(locs, mos))}
            pos = {i: (l, k) for l, s in seq.items() for k, i in enumerate(s)}
            if any(ev[r][0] == "U" and pos[r][1] != pos[w][1] + 1 for r, w in rf.items()): continue
            mo = [(s[a], s[b]) for s in seq.values() for a in range(len(s)) for b in range(a + 1, len(s))]
            rb = [(r, b) for r, w in rf.items() for a, b in mo if a == w and b != r]
            eco = pairs(closure(n, [(w, r) for r, w in rf.items()] + mo + rb))
            sw = []
            for r, w in rf.items():
                acq = [r] if "a" in order(r) else []
                acq += [f for f in fences if (r, f) in sb]
                while True:                           # release sequence through RMWs
                    rel = ([w] if "r" in order(w) else []) + [f for f in fences if (f, w) in sb]
                    sw += [(a, b) for a in rel for b in acq]
                    if ev[w][0] != "U": break
                    w = rf[w]
            for perm in itertools.permutations(sections):
                cs = [(at[a[0], a[2]], at[b[0], b[1]]) for k, a in enumerate(perm) for b in perm[k + 1:]]
                hb = closure(n, base + sw + cs)
                if any(m >> i & 1 for i, m in enumerate(hb)): continue
                if any(hb[b] >> a & 1 for a, b in eco): continue
                psc = [(f, g) for f in fences for g in fences if hb[f] >> g & 1 or
                       any(hb[f] >> a & 1 and hb[b] >> g & 1 for a, b in eco)]
                if not acyclic(n, psc): continue
                count += 1
                o = {ev[r][-2]: value(rf[r]) for r in reads}
                o["cs"] = tuple(s[0] for s in perm)
                out.add(tuple(sorted(o.items())))
    return [dict(o) for o in out], count

def writer(*tail, fence=True): return [W("M", 0), W("M", 2)] + ([F] if fence else []) + list(tail)
ST = R("S", "st", "a"); KICK = U("P", lambda v: v | 1, "_k"); ACK = U("P", lambda v: 0, "ack")
rlx = lambda u: u[:-1] + ("",)
def wake(f): return [W("S", 1)] + ([F] if f else []) + [R("M", "mask")]
A = {"M": 1, "S": 0}
lost = lambda o: o["st"] == 0 and o["mask"] != 2
moved = lambda o: o["cs"] == (1, 2) and o["st"] == 0 and (o["mask"] != 2 or o["mask2"] != 2)
stale = lambda o: o["ack"] == 1 and o["mask"] != 2
def dispatch_bad(o):
    return (o["st"] not in (1, 2) or (o["st"] == 2 and o["cpu"] != 1) or (o["ack"] == 1 and o["mask2"] != 2))
def dispatcher(rel): return [R("M", "mask"), W("N", 1), W("S", 2, rel), ACK, R("M", "mask2")]
def publish(o): return o["st"] == 0 and (o["ptr"] != 1 or o["data"] != 2)
D = {"M": 1, "S": 1, "N": 0, "P": 0}
tests = [  # name, expected bad reachable, init, threads, sections, bad
 ("G1 ready (wake, unspin, new, switched out)", 0, A, [writer(ST), wake(1)], (), lost),
 ("  control: no fence when made ready", 1, A, [writer(ST), wake(0)], (), lost),
 ("  control: no fence in the writer", 1, A, [writer(ST, fence=False), wake(1)], (), lost),
 ("  control: release/acquire instead of fences", 1, A,
  [[W("M", 0), W("M", 2, "r"), ST], [W("S", 1, "r"), R("M", "mask", "a")]], (), lost),
 ("G1 switched out, then taken by a third CPU", 0, A, [writer(ST), wake(1), [R("M", "mask2")]],
  ((1, 0, 2), (2, 0, 0)), moved),
 ("  control: mask read before ready is written", 1, A,
  [writer(ST), [R("M", "mask"), F, W("S", 1)]], (), lost),
 ("G3 started under the old mask: CPU known, asked, sees new", 0, D,
  [writer(ST, R("N", "cpu"), KICK), dispatcher("r")], (), dispatch_bad),
 ("  control: TS_RUN written without release", 1, D,
  [writer(ST, R("N", "cpu"), KICK), dispatcher("")], (), dispatch_bad),
 ("G2 a CPU that takes the request reads the new mask", 0, {"M": 1, "P": 0},
  [writer(KICK), [ACK, R("M", "mask")]], (), stale),
 ("  control: relaxed pending word, no fence", 1, {"M": 1, "P": 0},
  [writer(rlx(KICK), fence=False), [rlx(ACK), R("M", "mask")]], (), stale),
 ("first mask published by pointer", 0, {"D": 0, "T": 0, "S": 0},
  [[W("D", 2), W("T", 1, "r"), F, ST], [W("S", 1), F, R("T", "ptr"), R("D", "data")]], (), publish),
]
failed = 0
for name, expect, init, threads, sections, bad in tests:
    outs, count = outcomes(init, threads, sections)
    hits = [o for o in outs if bad(o)]
    ok = bool(hits) == bool(expect); failed += not ok
    print(f"{'PASS' if ok else 'FAIL'}: {name}: {count} executions, {len(outs)} outcomes, "
          f"bad {'reachable' if hits else 'unreachable'}")
print(f"model: failures={failed}"); sys.exit(bool(failed))
