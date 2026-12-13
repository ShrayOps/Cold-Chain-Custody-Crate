#!/usr/bin/env python3
"""
Cold-Chain Crate: log verification script (manual Stage 3).  Standard library only (hmac, hashlib, json).

What it checks, line by line, in log.csv
  1. 12 fields per line, numbers that parse.
  2. HMAC-SHA256(key, previous_hash_text + this_line_text) equals the hmac field.   (edited line  -> that line is named)
  3. seq goes up by exactly 1, starting at 1.                                        (missing, repeated or re-ordered records)
  4. time never goes backwards.                                                      (replayed or re-ordered records)
Optional cloud anchor check (--anchor or --anchors)
  5. The record the cloud was told about (anchorSeq) exists in the file and has the same hash (anchorHash).
     This is what catches the END of the log being deleted: the chain alone cannot see that.

Usage
  python verify_log.py log.csv                                   # uses the TEST key from the sketch and says so
  python verify_log.py log.csv --key <64 hex characters>         # or set the environment variable COLDCHAIN_KEY
  python verify_log.py log.csv --anchor 152 9f3a...64hex...      # compare with one anchor
  python verify_log.py log.csv --anchors anchors.json            # ThingsBoard export of anchorSeq / anchorHash (see below)
  python verify_log.py --selftest                                # prints the agreed test vectors (compare with the ESP32's V command)

anchors.json can be the answer of the ThingsBoard REST call
  GET /api/plugins/telemetry/DEVICE/<id>/values/timeseries?keys=anchorSeq,anchorHash&startTs=0&endTs=<now ms>&limit=1000
i.e. {"anchorSeq":[{"ts":...,"value":"12"},...],"anchorHash":[{"ts":...,"value":"ab12..."},...]}
or a simple list of pairs  [{"anchorSeq":12,"anchorHash":"ab12..."}, ...].

Exit code: 0 = everything verified, 1 = a problem was found, 2 = bad input.
"""
import hashlib
import hmac
import json
import os
import sys

TEST_KEY_HEX = "000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f"   # same TEST key as the sketch: change it for the demo
FLAG_NAMES = {1: "temperature breach", 2: "lid open", 4: "shock", 8: "probe tamper suspected", 16: "no GPS fix", 32: "power gap"}
ZERO_HASH = "0" * 64


def chain_hash(key, prev_hash_text, line_text):
    return hmac.new(key, (prev_hash_text + line_text).encode(), hashlib.sha256).hexdigest()


def flags_text(v):
    return ", ".join(n for bit, n in FLAG_NAMES.items() if v & bit) or "none"


def verify_file(path, key):
    problems = []          # (line number, text)
    records = {}           # seq -> (line number, stored hash)
    prev_hash, last_seq, last_time = ZERO_HASH, 0, 0
    total = 0
    flagged = []           # (seq, flags) for the summary
    with open(path, "r", newline="") as f:
        raw_lines = f.read().split("\n")
    for n, raw in enumerate(raw_lines, 1):
        if raw.strip() == "":
            continue
        raw = raw.rstrip("\r")
        total += 1
        parts = raw.split(",")
        if len(parts) != 12:
            problems.append((n, "expected 12 fields, found %d (line damaged or edited)" % len(parts)))
            continue
        body = ",".join(parts[:11])
        stored = parts[11].strip().lower()
        try:
            seq, t, flags = int(parts[0]), int(parts[1]), int(parts[10])
            for k in (2, 3, 4, 5, 6, 8, 9):
                float(parts[k])
            int(parts[7])
        except ValueError:
            problems.append((n, "a number does not parse (line edited or damaged)"))
            continue
        if len(stored) != 64 or any(c not in "0123456789abcdef" for c in stored):
            problems.append((n, "hmac field is not 64 hex characters"))
        else:
            good = chain_hash(key, prev_hash, body)
            if good != stored:
                problems.append((n, "HASH MISMATCH at record %d: the line was changed, or the previous line was removed or replaced" % seq))
        if seq != last_seq + 1:
            if seq <= last_seq:
                problems.append((n, "record number %d comes after %d: repeated or re-ordered record" % (seq, last_seq)))
            else:
                problems.append((n, "record number jumps from %d to %d: %d record(s) missing" % (last_seq, seq, seq - last_seq - 1)))
        if t < last_time:
            problems.append((n, "time goes backwards (%d after %d)" % (t, last_time)))
        if flags:
            flagged.append((seq, flags))
        records[seq] = (n, stored)
        # the next line is checked against the hash STORED on this line, so one edited line is reported once, by itself
        prev_hash = stored if len(stored) == 64 else prev_hash
        last_seq, last_time = seq, t
    return total, last_seq, records, problems, flagged


def load_anchors(path):
    data = json.load(open(path))
    pairs = []
    if isinstance(data, dict) and "anchorSeq" in data and "anchorHash" in data:      # ThingsBoard timeseries answer
        seqs = {p["ts"]: p["value"] for p in data["anchorSeq"]}
        hashes = {p["ts"]: p["value"] for p in data["anchorHash"]}
        for ts in sorted(seqs):
            if ts in hashes:
                pairs.append((int(seqs[ts]), str(hashes[ts]).lower()))
    elif isinstance(data, list):
        for item in data:
            pairs.append((int(item["anchorSeq"]), str(item["anchorHash"]).lower()))
    else:
        raise ValueError("unknown anchors file layout")
    return pairs


def check_anchors(anchors, records, last_seq):
    problems = []
    for seq, h in anchors:
        if seq > last_seq:
            problems.append("ANCHOR: the cloud was told about record %d but this log ends at record %d: records %d..%d were deleted"
                            % (seq, last_seq, last_seq + 1, seq))
        elif seq not in records:
            problems.append("ANCHOR: record %d is missing from the log" % seq)
        elif records[seq][1] != h:
            problems.append("ANCHOR: record %d (line %d) has a different hash than the one stored in the cloud: the log was rewritten"
                            % (seq, records[seq][0]))
    return problems


def selftest(key):
    lines = ["1,1794830400,4.2,3.1,4.8,88,1.1,0,25.20480,55.27080,0",
             "2,1794830410,4.3,3.1,4.8,88,1.0,0,25.20480,55.27080,0",
             "3,1794830420,4.3,3.2,4.9,88,2.7,1,25.20480,55.27080,6"]
    prev = ZERO_HASH
    print("Test vectors (TEST key if no --key given). The ESP32's V command prints record 1's hash.")
    for ln in lines:
        h = chain_hash(key, prev, ln)
        print(ln + "," + h)
        prev = h


def main(argv):
    args = argv[1:]
    key_hex = os.environ.get("COLDCHAIN_KEY", TEST_KEY_HEX)
    anchor_pairs, path, do_self = [], None, False
    i = 0
    while i < len(args):
        a = args[i]
        if a == "--key" and i + 1 < len(args):
            key_hex = args[i + 1]; i += 2
        elif a == "--anchor" and i + 2 < len(args):
            anchor_pairs.append((int(args[i + 1]), args[i + 2].lower())); i += 3
        elif a == "--anchors" and i + 1 < len(args):
            try:
                anchor_pairs += load_anchors(args[i + 1])
            except Exception as e:
                print("Cannot read the anchors file: %s" % e); return 2
            i += 2
        elif a == "--selftest":
            do_self = True; i += 1
        elif not a.startswith("--") and path is None:
            path = a; i += 1
        else:
            print(__doc__); return 2
    try:
        key = bytes.fromhex(key_hex)
        if not key:
            raise ValueError
    except ValueError:
        print("The key must be hex characters (the ESP32 uses 64 hex characters = 32 bytes)."); return 2
    if len(key) != 32:
        print("NOTE: the key is %d bytes; the ESP32 firmware uses 32 bytes." % len(key))
    using_test_key = key_hex.lower() == TEST_KEY_HEX
    if do_self:
        selftest(key); return 0
    if not path:
        print(__doc__); return 2
    if not os.path.exists(path):
        print("File not found: %s" % path); return 2

    if using_test_key:
        print("NOTE: using the TEST key. If the ESP32 uses a different key every line will fail: pass --key.")
    total, last_seq, records, problems, flagged = verify_file(path, key)
    anchor_problems = check_anchors(anchor_pairs, records, last_seq) if anchor_pairs else []
    print("File: %s   records read: %d   last record number: %d" % (path, total, last_seq))
    if total and len(problems) >= total:
        print("EVERY line fails. Almost certainly the wrong key, or the log was produced by a different firmware version.")
    for n, text in problems:
        print("  line %d: %s" % (n, text))
    for text in anchor_problems:
        print("  " + text)
    if anchor_pairs and not anchor_problems:
        print("Anchor check: %d anchor(s) compared, all match the log." % len(anchor_pairs))
    if not anchor_pairs:
        print("Anchor check: not run (pass --anchor or --anchors). Without it, deleting the END of the log cannot be detected.")
    if flagged:
        counts = {}
        for _, f in flagged:
            for bit, name in FLAG_NAMES.items():
                if f & bit:
                    counts[name] = counts.get(name, 0) + 1
        print("Event totals: " + ", ".join("%s x%d" % (n, c) for n, c in counts.items()))
        notable = [(sq, f) for sq, f in flagged if f & ~16]
        if notable:
            print("Records with events other than 'no GPS fix': " + "; ".join("#%d %s" % (sq, flags_text(f & ~16)) for sq, f in notable[:10]) + (" ..." if len(notable) > 10 else ""))
    ok = not problems and not anchor_problems
    if ok and anchor_pairs:
        print("RESULT: ALL RECORDS VERIFIED AND MATCHED TO THE CLOUD ANCHOR")
    elif ok:
        print("RESULT: CHAIN INTACT (the END of the log was NOT compared with the cloud anchor)")
    else:
        print("RESULT: PROBLEMS FOUND")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv))
