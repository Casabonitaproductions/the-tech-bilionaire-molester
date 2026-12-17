import json
import re

j = json.load(open('build/user_patch.json'))
FIELDS = ["smp_lvl", "syn_lvl", "noi_lvl", "cutoff", "reso", "ftype", "fenv", "alg",
          "a1", "d1", "s1", "r1", "a2", "d2", "s2", "r2", "ntype", "oct",
          "viol", "dis", "awar", "rev", "dtype", "mtype", "awtype", "rtype",
          "envsel", "intv", "l1w", "l1d", "l1r", "l1a", "l2w", "l2d", "l2r", "l2a"]
hdr = open('firmware/gen/user_patch.h').read()
rows = re.findall(r'\{ ([^{*}]+) \}', hdr)
old = [[int(x) for x in r.split(',')] for r in rows]
new = [[p[f] for f in FIELDS] for p in j['patches']]
print("patchs header:", len(old), " json:", len(new))
diffs = 0
for i, (a, b) in enumerate(zip(old, new)):
    if a != b:
        diffs += 1
        print("slot", i)
        for k, (x, y) in enumerate(zip(a, b)):
            if x != y:
                print("   %-8s header %4d  json %4d" % (FIELDS[k], x, y))
print("slots differents:", diffs)
