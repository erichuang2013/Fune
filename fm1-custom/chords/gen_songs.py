#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""The six pieces, entered by hand (all by composers dead over a century), checked bar by bar, into a table: gen_songs.py OUT.h
Written as NOTE:LENGTH, the length in 1/12 of a beat; r a rest; + joins a chord. '|' ends a bar: its length is checked."""
import sys, re
Q, E, S, H = 12, 6, 3, 24
PC = dict(C=0, D=2, E=4, F=5, G=7, A=9, B=11)
def midi(n):
    m = re.fullmatch(r"([A-G])([#b]?)(\d)", n)
    if not m: raise SystemExit("note " + n)
    return 12 * (int(m[3]) + 1) + PC[m[1]] + {"": 0, "#": 1, "b": -1}[m[2]]
def voice(text, bar, pickup=0, name=""):
    t, ev, bars = 0, [], text.split("|")
    for i, b in enumerate(bars):
        s = t
        for w in b.split():
            n, d = w.split(":"); d = int(d)
            if n != "r": ev += [(t, midi(x), d) for x in n.split("+")]
            t += d
        want = pickup if pickup and i == 0 else bar
        if t - s != want: raise SystemExit("%s bar %d: %d ticks, not %d: %s" % (name, i, t - s, want, b))
    return ev, t
def oom(ch):          # a waltz bar: bass, chord, chord
    B = {"C": ("C3", "E3+G3"), "G": ("G2", "F3+B3"), "F": ("F2", "A3+C4")}[ch]; return "%s:12 %s:12 %s:12" % (B[0], B[1], B[1])
SONGS = []
# 1 Ode to Joy, in C, 4/4
a = "E5:12 E5:12 F5:12 G5:12 | G5:12 F5:12 E5:12 D5:12 | C5:12 C5:12 D5:12 E5:12 | "
b = "D5:12 D5:12 E5:12 C5:12 | D5:12 E5:6 F5:6 E5:12 C5:12 | D5:12 E5:6 F5:6 E5:12 D5:12 | C5:12 D5:12 G4:24 | "
e1, e2 = "E5:18 D5:6 D5:24", "D5:18 C5:6 C5:24"
C, G7, Am, D7, E7 = "C3+E3+G3", "G2+F3+B3", "A2+E3+C4", "D3+F#3+C4", "E3+G#3+D4"
la = f"{C}:48 | {G7}:24 {C}:12 {G7}:12 | {C}:24 {G7}:12 {C}:12 | "
SONGS.append(("歡樂頌", "貝多芬", 108, 4, a + e1 + " | " + a + e2 + " | " + b + a + e2,
  la + f"{C}:24 {G7}:24 | " + la + f"{G7}:24 {C}:24 | " + f"{G7}:24 {C}:24 | {G7}:24 {C}:24 | {G7}:24 {E7}:24 | {Am}:12 {D7}:12 G2+D3+B3:24 | " + la + f"{G7}:24 {C}:24", 0))
# 2 Fuer Elise, 3/8: a beat is an eighth, a sixteenth 6
th = lambda end: "E5:6 D#5:6 E5:6 B4:6 D5:6 C5:6 | A4:12 r:6 C4:6 E4:6 A4:6 | B4:12 r:6 E4:6 G#4:6 B4:6 | C5:12 r:6 E4:6 E5:6 D#5:6 | E5:6 D#5:6 E5:6 B4:6 D5:6 C5:6 | A4:12 r:6 C4:6 E4:6 A4:6 | B4:12 r:6 E4:6 C5:6 B4:6 | " + end
A_, E_ = "A2:6 E3:6 A3:6 r:18", "E2:6 E3:6 G#3:6 r:18"
lt = f"r:36 | {A_} | {E_} | {A_} | r:36 | {A_} | {E_} | {A_}"
mid = "E5:18 G4:6 F5:6 E5:6 | D5:18 F4:6 E5:6 D5:6 | C5:18 E4:6 D5:6 C5:6 | B4:12 r:6 E4:6 E5:6 E4:6 | E5:6 E5:6 E6:6 D#5:6 E5:6 D#5:6 | E5:6 D#5:6 E5:6 D#5:6 E5:6 D#5:6"
lm = f"C3:6 G3:6 C4:6 r:18 | G2:6 G3:6 B3:6 r:18 | {A_} | E2:6 E3:6 r:24 | r:36 | r:36"
SONGS.append(("給愛麗絲", "貝多芬", 140, 3, "E5:6 D#5:6 | " + th("A4:24 E5:6 D#5:6") + " | " + th("A4:12 r:6 B4:6 C5:6 D5:6") + " | " + mid + " | " + th("A4:36"),
  "r:12 | " + lt + " | " + lt + " | " + lm + " | " + lt, 12))
# 3 Pachelbel's canon, moved from D to C, 4/4
gr = "C3+E3+G3:12 G2+D3+B3:12 A2+C3+E3:12 E2+E3+G3:12 | F2+C3+A3:12 C3+E3+G3:12 F2+C3+A3:12 G2+D3+B3:12"
SONGS.append(("卡農", "帕海貝爾", 60, 4, "r:48 | r:48 | E5:12 D5:12 C5:12 B4:12 | A4:12 G4:12 A4:12 B4:12 | C5:12 B4:12 A4:12 G4:12 | F4:12 E4:12 F4:12 D4:12 | "
  "C4:6 E4:6 G4:6 F4:6 E4:6 C4:6 E4:6 D4:6 | C4:6 A3:6 C4:6 G4:6 F4:6 A4:6 G4:6 F4:6 | E4:6 C4:6 D4:6 B4:6 C5:6 E5:6 G5:6 G4:6 | A4:6 F4:6 G4:6 E4:6 C4:6 C5:6 C5:9 B4:3 | "
  "C5:3 B4:3 C5:3 C4:3 B3:3 G4:3 D4:3 E4:3 C4:3 C5:3 B4:3 A4:3 B4:3 E5:3 G5:3 A5:3 | F5:3 E5:3 D5:3 F5:3 E5:3 D5:3 C5:3 B4:3 A4:3 G4:3 F4:3 E4:3 D4:3 F4:3 E4:3 D4:3 | C4:48",
  " | ".join([gr] * 6) + " | C3+E3+G3:48", 0))
# 4 Bach, the first prelude: five notes a bar, a b c d e c d e, twice; bars 1 to 19
P = """C4 E4 G4 C5 E5;C4 D4 A4 D5 F5;B3 D4 G4 D5 F5;C4 E4 G4 C5 E5;C4 E4 A4 E5 A5;C4 D4 F#4 A4 D5;B3 D4 G4 D5 G5;B3 C4 E4 G4 C5;A3 C4 E4 G4 C5;D3 A3 D4 F#4 C5;
G3 B3 D4 G4 B4;G3 Bb3 E4 G4 C#5;F3 A3 D4 A4 D5;F3 Ab3 D4 F4 B4;E3 G3 C4 G4 C5;E3 F3 A3 C4 F4;D3 F3 A3 C4 F4;G2 D3 G3 B3 F4;C3 E3 G3 C4 E4""".replace("\n", "").split(";")
def pre(s):
    n = s.split(); return " ".join(["%s:3" % n[i] for i in (0, 1, 2, 3, 4, 2, 3, 4)] * 2)
SONGS.append(("C 大調前奏曲", "巴哈", 66, 4, " | ".join(map(pre, P)) + " | C3+C4+E4+G4+C5:48", None, 0))   # (the notes ring on: below)
# 5 Petzold's minuet in G, 3/4, its first half
m1 = "D5:12 G4:6 A4:6 B4:6 C5:6 | D5:12 G4:12 G4:12 | E5:12 C5:6 D5:6 E5:6 F#5:6 | G5:12 G4:12 G4:12 | C5:12 D5:6 C5:6 B4:6 A4:6 | B4:12 C5:6 B4:6 A4:6 G4:6 | "
SONGS.append(("G 大調小步舞曲", "佩措爾德", 116, 3, m1 + "F#4:12 G4:6 A4:6 B4:6 G4:6 | A4:36 | " + m1 + "A4:12 B4:6 A4:6 G4:6 F#4:6 | G4:36",
  "G3+B3+D4:24 A3:12 | B3:36 | C4:36 | B3:36 | A3:36 | G3:36 | D4:12 B3:12 G3:12 | D4:12 D3:6 C4:6 B3:6 A3:6 | B3:24 A3:12 | G3:12 B3:12 G3:12 | C4:36 | B3:12 C4:6 B3:6 A3:6 G3:6 | A3:24 F#3:12 | G3:24 B3:12 | C4:12 D4:12 D3:12 | G3:24 G2:12", 0))
# 6 Brahms's lullaby, moved from E flat to C, 3/4
SONGS.append(("搖籃曲", "布拉姆斯", 76, 3, "E4:6 E4:6 | G4:18 E4:6 E4:12 | G4:12 r:12 E4:6 G4:6 | C5:12 B4:18 A4:6 | A4:12 G4:12 D4:6 E4:6 | F4:12 D4:12 D4:6 E4:6 | F4:12 r:12 D4:6 F4:6 | B4:6 A4:6 G4:12 B4:12 | C5:12 r:12 C4:6 C4:6 | "
  "C5:24 A4:6 F4:6 | G4:24 E4:6 C4:6 | F4:12 G4:12 A4:12 | G4:24 C4:6 C4:6 | C5:24 A4:6 F4:6 | G4:24 E4:6 C4:6 | F4:12 E4:12 D4:12 | C4:36",
  "r:12 | " + " | ".join([oom("C")] * 3 + ["C3:12 E3+G3:12 F3+B3:12"] + [oom("G")] * 3 + [oom("C"), oom("F"), oom("C"), oom("G"), oom("C"), oom("F"), oom("C"), oom("G"), "C3+E3+G3:36"]), 12))
out = ["/* generated by gen_songs.py */"]; meta = []
for k, (title, who, bpm, beats, mel, acc, pick) in enumerate(SONGS):
    bar = 12 * beats
    ev, n = voice(mel, bar, pick, title); evs = [(t, p, d, 1) for t, p, d in ev]
    if acc:
        ev2, n2 = voice(acc, bar, pick, title + " (left)")
        if n2 != n: raise SystemExit("%s: hands %d and %d" % (title, n, n2))
        evs += [(t, p, d, 0) for t, p, d in ev2]
    light = 0
    if not acc:                              # the prelude: held as the hands hold it, lit only as each is struck
        light = 3; evs = [(t, p, d if d > 3 else (23, 20, 8, 8, 8, 8, 8, 8)[t // 3 % 8], m) for t, p, d, m in evs]
    evs.sort(key=lambda e: (e[0], e[3], e[1]))
    out.append("static const BcEv SONG_%d[] = {%s};" % (k, ",".join("{%d,%d,%d}" % (t, p | m << 7, d) for t, p, d, m in evs)))
    meta.append('{"%s", "%s", SONG_%d, %d, %d, %d, %d, %d, %d}' % (title, who, k, len(evs), n, bpm, beats, pick, light))
    print(title, "bars", (n - pick) // bar, "notes", len(evs), "range", min(e[1] for e in evs), max(e[1] for e in evs), "%.0f s" % (n / 12 * 60 / bpm))
out.append("static const BcSong SONGS[%d] = {%s};" % (len(SONGS), ",\n".join(meta)))
open(sys.argv[1], "w", encoding="utf-8").write("\n".join(out) + "\n")
