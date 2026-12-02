import re, sys, statistics

def load(path):
    rows = []
    for line in open(path, encoding="utf-8", errors="replace"):
        m = re.match(r"^S (\d+) ([0-9a-fA-F]+) ([0-9a-fA-F]+)", line.strip())
        if m:
            rows.append((int(m.group(1)), int(m.group(2), 16), int(m.group(3), 16)))
    return rows

def analyze(path, bit=6, label=""):
    rows = load(path)
    if not rows:
        print("no samples"); return
    print("== %s  samples=%d span=%d ms" % (label or path, len(rows), rows[-1][0]-rows[0][0]))
    lev = [(t, 1 if (odr >> bit) & 1 else 0) for t, odr, ms in rows]
    edges = [(lev[i][0], lev[i][1]) for i in range(1, len(lev)) if lev[i][1] != lev[i-1][1]]
    if len(edges) >= 2:
        iv = [edges[i][0]-edges[i-1][0] for i in range(1, len(edges))]
        print("  edge_times_ms:", [e[0] for e in edges][:12])
        print("  toggle_interval n=%d mean=%.1f ms min=%d max=%d stdev=%.1f"
              % (len(iv), statistics.mean(iv), min(iv), max(iv), statistics.pstdev(iv)))
        print("  full_period(2x toggle) = %.1f ms" % (2*statistics.mean(iv)))
        print("  levels_after_edges:", [e[1] for e in edges][:12])
    else:
        print("  no transition: PF6 constant level =", lev[0][1], "(1=high=LED off, 0=low=LED on)")
    dt = rows[-1][0] - rows[0][0]
    dms = (rows[-1][2] - rows[0][2]) & 0xFFFFFFFF
    if dt > 0 and dms > 0:
        print("  app_ms %d -> %d (delta=%d) => %.1f ticks/s, %.3f ms per tick"
              % (rows[0][2], rows[-1][2], dms, dms*1000.0/dt, dt*1000.0/dms))
    on = sum(1 for _, v in lev if v == 0) / len(lev)
    print("  PF6 low ratio = %.1f%%" % (on*100))

for arg in sys.argv[1:]:
    p = arg.split("::")
    analyze(p[0], label=p[1] if len(p) > 1 else "")