#!/usr/bin/env python3
"""Soak test of the standalone firmware on a real Cardputer (VALIDATION-14).

Drives the UI with random keys over the USB serial console (`press ...`) for N minutes while watching:
  - restarts (boot banner, panic, watchdog, abort): any restart fails the run;
  - the heap: free heap, lowest free heap and largest block, sampled with the `soak` command; a steady drop over
    the run (a leak) fails it;
  - warnings and errors in the log, counted per tag.

The firmware's soak guard is turned on first (`soak on`): nothing is sent on the radio, no setting, contact, channel,
timer or quick reply changes, no restore, no switch to phone mode. Received packets are still handled. The guard
lives in RAM: a restart clears it (and fails the run anyway).

Every key sequence is logged with the seed, so a failure can be replayed: `--seed S` gives the same keys.

  python3 tools/soak.py --minutes 30                  # /dev/ttyACM0, report on stdout, full log in soak.log
  python3 tools/soak.py -p COM5 --minutes 5 --seed 42 --log soak42.log
  python3 tools/soak.py --self-test                   # checks the log parser and the leak estimate, no device

Exit code: 0 pass, 1 fail (restart, leak, no answer), 2 bad arguments / no serial port.
"""
import argparse
import random
import re
import sys
import time

# A restart: the ROM / panic messages, or the boot banner outside a boot-log replay (the firmware replays its boot
# log whenever the USB link comes back, which is not a restart), or the uptime of the BEAT line going backwards.
CRASH_MARKS = ("Guru Meditation", "abort() was called", "Backtrace:", "Rebooting...", "rst:0x", "ESP-ROM:")
BANNER = "==== MeshCore Cardputer ADV"
REPLAY_BEGIN, REPLAY_END = "boot log replay ----", "end of replay ----"
DEV_T_RE = re.compile(r"\[CPADV\]\s+([\d.]+)\s")
SOAK_RE = re.compile(r"soak guard (ON|off), (\d+) action\(s\) blocked, heap free (\d+) min (\d+) largest (\d+)")
PRESS_RE = re.compile(r"press: (\d+) key\(s\) -> '([^']*)'")
BEAT_RE = re.compile(r"BEAT\s+up (\d+)s heap (\d+) min (\d+)")
LEVEL_RE = re.compile(r"\[CPADV\]\s+[\d.]+\s+([WE])\s+(\S+)")

# Weighted key alphabet: mostly navigation (to visit every screen), some text and edits, a few modifiers.
KEYS = ([("up", 6), ("down", 8), ("left", 3), ("right", 3), ("enter", 6), ("esc", 4), (";", 2), (".", 2),
         (",", 2), ("/", 2), ("`", 2), ("tab", 1), ("bksp", 2), ("space", 1), ("fn+;", 1), ("fn+.", 1),
         ("fn+,", 1), ("fn+/", 1), ("fn+`", 1)]
        + [(c, 1) for c in "abcdefghijklmnopqrstuvwxyz0123456789"]
        + [("ctrl+a", 1), ("shift+a", 1), ("alt+a", 1)])


def pick_keys(rng, n):
    names = [k for k, _ in KEYS]
    weights = [w for _, w in KEYS]
    return rng.choices(names, weights=weights, k=n)


def leak_slope(samples):
    """Least-squares slope of (seconds, free heap) samples, in bytes per hour (negative = memory going away)."""
    if len(samples) < 3:
        return 0.0
    n = len(samples)
    mx = sum(t for t, _ in samples) / n
    my = sum(h for _, h in samples) / n
    sxx = sum((t - mx) ** 2 for t, _ in samples)
    if sxx == 0:
        return 0.0
    sxy = sum((t - mx) * (h - my) for t, h in samples)
    return sxy / sxx * 3600.0


class Watch:
    """Reads the log lines: restarts, heap samples, warnings."""

    def __init__(self):
        self.restarts = []
        self.heap = []          # (t, free, min, largest)
        self.beats = 0
        self.warn = {}
        self.blocked = 0
        self.guard = None
        self.last_soak_line = None
        self.acks = 0
        self.screen = "?"
        self.screens = {}       # title -> visits
        self.in_replay = False
        self.replay_t = 0.0
        self.uptime = -1
        self.echo_t = None      # device time of the last "> press" echo
        self.latency = {}       # screen -> worst device-side time to handle a key sequence (s)

    def line(self, t, s):
        if REPLAY_BEGIN in s:
            self.in_replay = True
            self.replay_t = t
            return
        if REPLAY_END in s:
            self.in_replay = False
            return
        if self.in_replay:
            # The USB driver can lose part of a replay, its end marker included: a live line (console echo, answer,
            # BEAT) or 3 s later also ends it, or every line after it would be ignored (seen in a 10 min soak)
            live = "CONS   >" in s or "press:" in s or "BEAT " in s or "soak guard" in s
            if not live and t - self.replay_t < 3:
                return
            self.in_replay = False
        for m in CRASH_MARKS:
            if m in s:
                self.restarts.append((t, s.strip()))
                break
        else:
            if BANNER in s:
                self.restarts.append((t, s.strip()))
        m = BEAT_RE.search(s)
        if m:
            up = int(m.group(1))
            if up + 5 < self.uptime:
                self.restarts.append((t, f"uptime went back from {self.uptime}s to {up}s"))
            self.uptime = up
        # A line can hold the end of a cut replay then a live line: the live part's time is the last one on the line
        times = DEV_T_RE.findall(s)
        dev_t = float(times[-1]) if times else None
        if dev_t is not None and "CONS   > press" in s:
            self.echo_t = dev_t
        m = SOAK_RE.search(s)
        if m:
            self.guard = m.group(1) == "ON"
            if self.guard:
                self.blocked = max(self.blocked, int(m.group(2)))
            self.heap.append((t, int(m.group(3)), int(m.group(4)), int(m.group(5))))
            self.last_soak_line = t
        m = PRESS_RE.search(s)
        if m:
            self.acks += 1
            self.screen = re.sub(r"\d+", "#", m.group(2)) or "(no title)"
            self.screens[self.screen] = self.screens.get(self.screen, 0) + 1
            if dev_t is not None and self.echo_t is not None:
                dt = dev_t - self.echo_t
                self.latency[self.screen] = max(self.latency.get(self.screen, 0.0), dt)
                self.echo_t = None
        elif "press: unknown key" in s:
            self.acks += 1          # answered too (a merged or damaged line)
        if BEAT_RE.search(s):
            self.beats += 1
        m = LEVEL_RE.search(s)
        if m:
            key = m.group(1) + " " + m.group(2)
            self.warn[key] = self.warn.get(key, 0) + 1


def verdict(w, minutes, warmup_s, max_leak_per_hour, min_free):
    """Returns (ok, reasons)."""
    reasons = []
    if w.restarts:
        reasons.append("restart(s): " + "; ".join(f"{t:.0f}s {s[:80]}" for t, s in w.restarts[:3]))
    steady = [(t, f) for t, f, _, _ in w.heap if t >= warmup_s]
    slope = leak_slope(steady)
    if len(steady) >= 5 and slope < -max_leak_per_hour:
        reasons.append(f"heap going down {-slope:.0f} B/h (limit {max_leak_per_hour})")
    if w.heap and min(m for _, _, m, _ in w.heap) < min_free:
        reasons.append(f"lowest free heap {min(m for _, _, m, _ in w.heap)} < {min_free}")
    if not w.heap:
        reasons.append("no answer to the `soak` command (firmware without the soak guard?)")
    return (not reasons), reasons, slope


def self_test():
    w = Watch()
    lines = [
        (1, "[CPADV] 1.0 I CONS   soak guard ON, 0 action(s) blocked, heap free 150000 min 149000 largest 130000"),
        (10, "[CPADV] 10.0 I BEAT   up 10s heap 150000 min 149000 | bat 100%"),
        (11, "[CPADV] 11.0 W GPS    loop held 1131 ms"),
        (12, "[CPADV] 12.0 E SD     read failed"),
    ]
    for t, s in lines:
        w.line(t, s)
    assert w.guard is True and w.heap[0][1] == 150000 and w.beats == 1, w.__dict__
    assert w.warn == {"W GPS": 1, "E SD": 1}, w.warn
    w.line(13, "[CPADV] 13.0 I CONS   press: 3 key(s) -> 'Contacts 97/100'")
    assert w.acks == 1 and w.screens == {"Contacts #/#": 1}, w.screens
    assert not w.restarts
    w.line(14, "---- [CPADV] boot log replay ----")
    w.line(14, "[CPADV] 0.238 I BOOT   ==== MeshCore Cardputer ADV - standalone ====")
    w.line(14, "---- [CPADV] end of replay ----")
    assert not w.restarts, w.restarts          # a replay is not a restart
    w.line(14.5, "---- [CPADV] boot log replay ----")   # a replay cut by the USB driver: no end marker
    w.line(14.5, "[CPADV] 0.244 I BOOT   ==== MeshCore Cardputer ADV - standalone ====")
    w.line(14.6, "[CPADV] 30.1 I CONS   soak guard ON, 1 action(s) blocked, heap free 1 min 1 largest 1")
    assert not w.in_replay and not w.restarts and w.last_soak_line == 14.6, (w.in_replay, w.restarts)
    w.line(15, "[CPADV] 15.000 I CONS   > press up")
    w.line(15, "[CPADV] 15.750 I CONS   press: 1 key(s) -> 'Map'")
    assert abs(w.latency["Map"] - 0.75) < 1e-6, w.latency
    w.line(15, "[CPADV] 0.225 W I2C    M5Unif[CPADV] 48.651 I CONS   > press 0 m r")   # a cut replay merged with an echo
    w.line(15, "[CPADV] 48.900 I CONS   press: 3 key(s) -> 'Map'")
    assert abs(w.latency["Map"] - 0.75) < 1e-6, w.latency   # 0.249 s, not 48 s
    w.line(16, "[CPADV] 20.0 I BEAT   up 20s heap 150000 min 149000")
    w.line(17, "[CPADV] 3.0 I BEAT   up 3s heap 150000 min 149000")
    assert len(w.restarts) == 1 and "uptime" in w.restarts[0][1], w.restarts
    w.restarts = []
    w.line(20, "ESP-ROM:esp32s3-20210327")
    w.line(21, "[CPADV] 0.238 I BOOT   ==== MeshCore Cardputer ADV - standalone ====")
    assert len(w.restarts) == 2
    # Flat heap: no leak; 1 KB lost per minute: 60 KB/h
    assert abs(leak_slope([(t, 150000) for t in range(0, 3600, 60)])) < 1e-6
    s = leak_slope([(t, 150000 - t * 1024 // 60) for t in range(0, 3600, 60)])
    assert -62000 < s < -60000, s
    ok, why, _ = verdict(w, 1, 0, 20000, 30000)
    assert not ok and "restart" in why[0]
    w2 = Watch()
    for i in range(20):
        w2.line(i * 60, f"soak guard ON, 3 action(s) blocked, heap free {150000 - (i % 2) * 300} min 140000 largest 1")
    ok, why, slope = verdict(w2, 20, 0, 20000, 30000)
    assert ok, why
    keys = pick_keys(random.Random(1), 50)
    assert keys == pick_keys(random.Random(1), 50) and all(isinstance(k, str) for k in keys)
    print("soak.py self-test: ok")
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("-p", "--port", default="/dev/ttyACM0")
    ap.add_argument("--minutes", type=float, default=30)
    ap.add_argument("--seed", type=int, default=None)
    ap.add_argument("--rate", type=float, default=4.0, help="key sequences per second (default 4)")
    ap.add_argument("--log", default="soak.log")
    ap.add_argument("--warmup", type=float, default=120, help="seconds ignored by the leak estimate")
    ap.add_argument("--max-leak", type=float, default=20000, help="bytes of free heap lost per hour that fail")
    ap.add_argument("--min-free", type=int, default=30000, help="lowest free heap allowed")
    ap.add_argument("--self-test", action="store_true")
    a = ap.parse_args()
    if a.self_test:
        return self_test()
    try:
        import serial
    except ImportError:
        print("needs pyserial (pip install pyserial)", file=sys.stderr)
        return 2
    seed = a.seed if a.seed is not None else random.randrange(1 << 30)
    rng = random.Random(seed)
    try:
        port = serial.Serial(a.port, 115200, timeout=0.05)
    except Exception as e:
        print(f"cannot open {a.port}: {e}", file=sys.stderr)
        return 2
    log = open(a.log, "w", encoding="utf8")
    w = Watch()
    t0 = time.time()
    buf = b""

    def pump(sec):
        nonlocal buf
        end = time.time() + sec
        while True:
            buf += port.read(4096)
            while b"\n" in buf:
                raw, buf = buf.split(b"\n", 1)
                s = raw.decode("utf8", "replace").rstrip("\r")
                t = time.time() - t0
                log.write(f"{t:9.2f} {s}\n")
                w.line(t, s)
            if time.time() >= end:
                break

    def send(cmd):
        log.write(f"{time.time() - t0:9.2f} >>> {cmd}\n")
        port.write((cmd + "\r\n").encode())

    print(f"soak: {a.port}, {a.minutes} min, seed {seed}, log {a.log}")
    pump(0.5)
    send("soak on")
    pump(1.5)
    if not w.guard:
        send("soak on")
        pump(2.0)
    if not w.guard:
        print("FAIL: the firmware did not turn the soak guard on (flash a firmware with the `soak` command)")
        port.close()
        return 1
    w.restarts = []            # the boot log replayed when the port opened is not a restart of this run
    sequences = keys_sent = 0
    next_sample = 0.0
    next_home = 45.0
    end = t0 + a.minutes * 60
    period = 1.0 / max(a.rate, 0.1)
    while time.time() < end:
        t = time.time() - t0
        if t >= next_sample:
            send("soak")
            next_sample = t + 30
        if t >= next_home:
            send("press esc*6")       # back to the home screen now and then: visits every branch, not one text field
            next_home = t + rng.uniform(30, 90)
        keys = pick_keys(rng, rng.randint(1, 6))
        acks = w.acks
        sent_at = time.time()
        send("press " + " ".join(keys))
        sequences += 1
        keys_sent += len(keys)
        # Flow control: wait for the answer before the next line (the USB input buffer, 256 bytes, would overflow
        # while a slow screen holds the loop, and two lines would merge). The USB driver of the framework sometimes
        # holds the answers back for seconds (HWCDC), so give up waiting after 5 s; a console silent for 2 minutes
        # fails the run below.
        while w.acks == acks and time.time() - sent_at < 5 and not w.restarts:
            pump(0.05)
        pump(max(0.0, period - (time.time() - sent_at)))
        if w.restarts:
            pump(8)                   # keep the boot log and the crash report in the log file
            break
        if w.last_soak_line is not None and t - w.last_soak_line > 120:
            w.restarts.append((t, "no answer from the console for 2 minutes"))
            break
    send("soak")
    pump(1.5)
    if not w.restarts:
        send("soak off")
        pump(1.0)
    port.close()
    # After the run: the port closed then opened again, as a person would: the firmware must still talk (a BEAT
    # line every 10 s). Seen once after a 10 min run: no answer at all until a reset (VALIDATION-14).
    time.sleep(5)
    alive = False
    try:
        again = serial.Serial(a.port, 115200, timeout=0.05)
        again.write(b"status\r\n")
        end_at = time.time() + 15
        tail = b""
        while time.time() < end_at and not alive:
            tail += again.read(4096)
            alive = b"BEAT" in tail
        log.write(tail.decode("utf8", "replace"))
        again.close()
    except Exception as e:
        log.write(f"reopen failed: {e}\n")
    log.close()

    ok, reasons, slope = verdict(w, a.minutes, a.warmup, a.max_leak, a.min_free)
    if not alive:
        ok = False
        reasons.append("no BEAT within 15 s after reopening the port (stuck after the run?)")
    dur = time.time() - t0
    print(f"ran {dur / 60:.1f} min: {sequences} sequences, {keys_sent} keys, {w.beats} BEAT lines, "
          f"{w.blocked} action(s) blocked by the guard")
    if w.heap:
        free = [f for _, f, _, _ in w.heap]
        print(f"heap free first {free[0]} last {free[-1]} lowest-ever {min(m for _, _, m, _ in w.heap)} "
              f"largest block min {min(l for _, _, _, l in w.heap)}; trend {slope:+.0f} B/h after {a.warmup:.0f} s")
    if w.screens:
        print("screens visited: " + ", ".join(f"{k} x{v}" for k, v in sorted(w.screens.items(), key=lambda x: -x[1])))
        print("slowest screens (device time per key sequence): "
              + ", ".join(f"{k} {v:.2f}s" for k, v in sorted(w.latency.items(), key=lambda x: -x[1])[:6]))
    if w.warn:
        print("warnings/errors: " + ", ".join(f"{k} x{v}" for k, v in sorted(w.warn.items(), key=lambda x: -x[1])))
    print(("PASS" if ok else "FAIL: " + " | ".join(reasons)) + f"  (seed {seed})")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
