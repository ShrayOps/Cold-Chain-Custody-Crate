#!/usr/bin/env python3
"""
Cold-chain crate: test data for the ThingsBoard dashboard (Stage 6).

Follows the manual:
  B1  record format  seq,time,cargoT,outsideT,insideT,humidity,shock,lid,lat,lon,flags,hmac
  B3  thresholds     normal mode and demo mode timings
  F   test plan      normal run, lid, shock, power gap, no GPS, breach, probe tamper

Uses only the Python standard library. By default it only WRITES FILES.
Nothing is sent to the cloud until you add --push.

Examples
  python3 make_test_data.py                      # normal mode, writes files
  python3 make_test_data.py --demo               # demo-mode timings
  python3 make_test_data.py --only lid,shock     # normal data + just those events
  python3 make_test_data.py --push --host thingsboard.cloud --token YOUR_TOKEN
  python3 make_test_data.py --demo --live --push --host eu.thingsboard.cloud --token YOUR_TOKEN
  python3 make_test_data.py --verify log.csv     # check a log.csv hash chain

The hash chain uses a TEST key (below), NOT your real secret key.
"""
import argparse, hashlib, hmac, json, math, os, random, sys, time, urllib.request, urllib.error

TEST_KEY = b"TEST-KEY-ONLY-NOT-THE-REAL-SECRET"
ZERO_HASH = "0" * 64

MODES = {
    # all values in seconds, from table B3
    "normal": dict(interval=60, breach=300, tamper=1800, anchor=900),
    "demo":   dict(interval=10, breach=30,  tamper=60,   anchor=60),
}
LIMIT_C = 8.0          # cargo temperature limit
SHOCK_G = 2.5          # shock threshold
TAMPER_DELTA = 8.0     # cargo probe this much colder than inside air
EVENTS = ["lid", "shock", "nogps", "gap", "breach", "tamper"]

FLAG_NAMES = {1: "breach", 2: "lid", 4: "shock", 8: "tamper", 16: "no GPS", 32: "power gap"}


def chain_hmac(key, prev_hash, line):
    return hmac.new(key, (prev_hash + line).encode(), hashlib.sha256).hexdigest()


def fmt_line(r):
    return "{seq},{time},{cargoT:.1f},{outsideT:.1f},{insideT:.1f},{humidity:d},{shock:.1f},{lid:d},{lat:.5f},{lon:.5f},{flags:d}".format(**r)


def build_plan(only, cfg):
    I = cfg["interval"]
    hold_breach = math.ceil(cfg["breach"] / I) + 6
    hold_tamper = math.ceil(cfg["tamper"] / I) + 6
    plan = [("normal", 20)]
    def add(kind, n, lead):
        if only is None or kind in only:
            plan.append((kind, n))
            plan.append(("normal", lead))
    add("lid", 3, 10)
    add("shock", 1, 8)
    add("nogps", 6, 6)
    add("gap", 1, 8)
    add("breach", 8 + hold_breach + 8, 10)
    add("tamper", 3 + hold_tamper + 4, 15)
    return plan


def build_records(cfg, only, seed):
    rnd = random.Random(seed)
    I = cfg["interval"]
    raw, t_rel, t = [], [], 0
    i = 0
    for kind, n in build_plan(only, cfg):
        for k in range(n):
            cargo = 4.2 + 0.4 * math.sin(i / 9) + rnd.uniform(-0.1, 0.1)
            outside = 3.2 + 0.3 * math.sin(i / 13 + 1) + rnd.uniform(-0.1, 0.1)
            inside = cargo + 0.6 + rnd.uniform(-0.15, 0.15)
            hum = 88 + 3 * math.sin(i / 11) + rnd.uniform(-1, 1)
            shock = 1.0 + rnd.uniform(0, 0.25)
            lid, gps_ok, gap = 0, True, 0
            if kind == "lid":
                lid = 1
                inside += 0.5 * (k + 1)
                hum -= 4
            elif kind == "shock" and k == 0:
                shock = 3.4
            elif kind == "nogps":
                gps_ok = False
            elif kind == "gap":
                gap = 6 * I          # records missing for 6 intervals; seq carries on
            elif kind == "breach":
                hold = n - 16
                if k < 8:
                    cargo = 4.6 + (9.4 - 4.6) * (k + 1) / 8
                elif k < 8 + hold:
                    cargo = 9.4 + rnd.uniform(-0.2, 0.2)
                else:
                    cargo = 9.4 - (9.4 - 5.5) * (k - 8 - hold + 1) / 8
                inside = cargo + 0.6 + rnd.uniform(-0.15, 0.15)
            elif kind == "tamper":
                hold = n - 7
                if k < 3:
                    f = (k + 1) / 3
                    cargo, inside = 4.2 + (1.5 - 4.2) * f, 4.8 + (11.2 - 4.8) * f
                elif k < 3 + hold:
                    cargo, inside = 1.5 + rnd.uniform(-0.2, 0.2), 11.2 + rnd.uniform(-0.3, 0.3)
                else:
                    f = (k - 3 - hold + 1) / 4
                    cargo, inside = 1.5 + (4.2 - 1.5) * f, 11.2 + (4.8 - 11.2) * f
            t += gap if gap else (0 if not raw else I)
            if not raw:
                t = 0
            raw.append(dict(cargoT=round(cargo, 1), outsideT=round(outside, 1), insideT=round(inside, 1),
                            humidity=int(round(hum)), shock=round(shock, 1), lid=lid, gps_ok=gps_ok, gap=gap))
            t_rel.append(t)
            i += 1
    N = len(raw)
    now = int(time.time()) // I * I
    start = now - t_rel[-1]
    records, last = [], (25.0120, 55.0610)
    breach_since = tamper_since = None
    prev_hash = ZERO_HASH
    for idx, (r, tr) in enumerate(zip(raw, t_rel)):
        ts = start + tr
        p = idx / max(N - 1, 1)
        if r["gps_ok"]:
            last = (25.0120 + (25.2048 - 25.0120) * p + 0.004 * math.sin(p * 6),
                    55.0610 + (55.2708 - 55.0610) * p + 0.004 * math.cos(p * 5))
        flags = 0
        if r["cargoT"] > LIMIT_C:
            breach_since = ts if breach_since is None else breach_since
            if ts - breach_since >= cfg["breach"]:
                flags |= 1
        else:
            breach_since = None
        if r["insideT"] - r["cargoT"] >= TAMPER_DELTA:
            tamper_since = ts if tamper_since is None else tamper_since
            if ts - tamper_since >= cfg["tamper"]:
                flags |= 8
        else:
            tamper_since = None
        if r["lid"]:
            flags |= 2
        if r["shock"] >= SHOCK_G:
            flags |= 4
        if not r["gps_ok"]:
            flags |= 16
        if r["gap"]:
            flags |= 32
        rec = dict(seq=idx + 1, time=ts, cargoT=r["cargoT"], outsideT=r["outsideT"], insideT=r["insideT"],
                   humidity=r["humidity"], shock=r["shock"], lid=r["lid"],
                   lat=round(last[0], 5), lon=round(last[1], 5), flags=flags)
        rec["hmac"] = chain_hmac(TEST_KEY, prev_hash, fmt_line(rec))
        prev_hash = rec["hmac"]
        records.append(rec)
    return records


def build_messages(records, cfg):
    """ThingsBoard telemetry: ts in milliseconds plus the agreed keys. Anchors are separate messages."""
    msgs, anchors = [], []
    nxt = records[0]["time"] + cfg["anchor"]
    for r in records:
        msgs.append({"ts": r["time"] * 1000, "values": {k: r[k] for k in
                     ["seq", "time", "cargoT", "outsideT", "insideT", "humidity", "shock", "lid", "lat", "lon", "flags", "hmac"]}})
        if r["time"] >= nxt or r is records[-1]:       # the last record is always anchored
            a = {"anchorSeq": r["seq"], "anchorHash": r["hmac"]}
            anchors.append(a)
            msgs.append({"ts": r["time"] * 1000, "values": a})
            while nxt <= r["time"]:
                nxt += cfg["anchor"]
    return msgs, anchors


def verify(path, key=TEST_KEY, anchors=None):
    prev, last_seq, last_time, bad = ZERO_HASH, 0, 0, []
    with open(path) as f:
        for n, raw in enumerate(f, 1):
            raw = raw.rstrip("\n")
            if not raw:
                continue
            parts = raw.split(",")
            if len(parts) != 12:
                bad.append((n, "wrong number of fields")); continue
            line, h = ",".join(parts[:11]), parts[11]
            if chain_hmac(key, prev, line) != h:
                bad.append((n, "hash mismatch (line edited or chain broken)"))
            if int(parts[0]) != last_seq + 1:
                bad.append((n, "record number is not previous + 1"))
            if int(parts[1]) < last_time:
                bad.append((n, "time went backwards"))
            prev, last_seq, last_time = h, int(parts[0]), int(parts[1])
    if anchors and last_seq < anchors[-1]["anchorSeq"]:
        bad.append((last_seq, "log ends before the latest cloud anchor (records deleted)"))
    return bad


def push(msgs, host, token, live, interval_s=0):
    url = "https://%s/api/v1/%s/telemetry" % (host, token)
    def post(body):
        req = urllib.request.Request(url, data=json.dumps(body).encode(), headers={"Content-Type": "application/json"})
        try:
            with urllib.request.urlopen(req, timeout=20) as resp:
                return resp.status
        except urllib.error.HTTPError as e:
            return e.code
        except Exception as e:
            print("   network error:", e); return None
    if not live:
        for i in range(0, len(msgs), 25):
            code = post(msgs[i:i + 25])
            print("  sent %d-%d  -> HTTP %s" % (i + 1, min(i + 25, len(msgs)), code))
            if code != 200:
                print("  stopping: a 200 is expected. 401/404 usually means a wrong token or host."); return
        return
    base = msgs[0]["ts"]
    t0 = time.time()
    for m in msgs:
        wait = (m["ts"] - base) / 1000 - (time.time() - t0)
        if wait > 0:
            time.sleep(wait)
        body = {"ts": int(time.time() * 1000), "values": m["values"]}
        code = post(body)
        v = m["values"]
        print("  %s  seq=%s -> HTTP %s" % (time.strftime("%H:%M:%S"), v.get("seq", "anchor"), code))
        if code != 200:
            print("  stopping: a 200 is expected."); return


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--demo", action="store_true", help="use demo-mode timings (10 s interval, 30 s breach, 1 min tamper)")
    ap.add_argument("--only", help="comma list of events to include: " + ",".join(EVENTS) + " (default all)")
    ap.add_argument("--seed", type=int, default=7)
    ap.add_argument("--out", default=".", help="folder for log.csv and telemetry.json")
    ap.add_argument("--push", action="store_true", help="send to ThingsBoard (needs --host and --token)")
    ap.add_argument("--live", action="store_true", help="with --push: send in real time, stamped with the current time")
    ap.add_argument("--host", default="thingsboard.cloud", help="thingsboard.cloud or eu.thingsboard.cloud")
    ap.add_argument("--token", default=os.environ.get("TB_TOKEN"), help="device access token (or set TB_TOKEN)")
    ap.add_argument("--verify", metavar="LOG", help="verify a log.csv hash chain with the test key, then exit")
    a = ap.parse_args()

    if a.verify:
        bad = verify(a.verify)
        print("chain OK" if not bad else "PROBLEMS:")
        for n, why in bad:
            print("  line %d: %s" % (n, why))
        sys.exit(1 if bad else 0)

    cfg = MODES["demo" if a.demo else "normal"]
    only = None
    if a.only:
        only = [x.strip() for x in a.only.split(",")]
        for x in only:
            if x not in EVENTS:
                sys.exit("unknown event '%s'. Choose from: %s" % (x, ", ".join(EVENTS)))
    records = build_records(cfg, only, a.seed)
    msgs, anchors = build_messages(records, cfg)

    os.makedirs(a.out, exist_ok=True)
    with open(os.path.join(a.out, "log.csv"), "w") as f:      # no header, like the ESP32's file
        for r in records:
            f.write(fmt_line(r) + "," + r["hmac"] + "\n")
    with open(os.path.join(a.out, "telemetry.json"), "w") as f:
        json.dump(msgs, f, indent=1)

    span = (records[-1]["time"] - records[0]["time"]) / 60
    print("Mode: %s | %d records over %.0f min | %d anchor messages" % ("demo" if a.demo else "normal", len(records), span, len(anchors)))
    print("Data points: about %d (the free plan limits points per month)" % (len(records) * 12 + len(anchors) * 2))
    print("Records per flag value:")
    for bit, name in FLAG_NAMES.items():
        c = sum(1 for r in records if r["flags"] & bit)
        print("  %2d %-9s %d" % (bit, name, c))
    print("Files: %s, %s" % (os.path.join(a.out, "log.csv"), os.path.join(a.out, "telemetry.json")))

    if a.push:
        if not a.token:
            sys.exit("--push needs --token (or set TB_TOKEN)")
        print("Sending to %s (%s)..." % (a.host, "live" if a.live else "as history"))
        push(msgs, a.host, a.token, a.live)
    else:
        print("Dry run: nothing was sent. Add --push to send.")


if __name__ == "__main__":
    main()
