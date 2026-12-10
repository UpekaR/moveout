"""Stand-in engine for failure-mode tests: python fake_engine.py <mode> --config-dir <dir>  (reads stdin)."""
import json
import sys
import time

mode = sys.argv[1] if len(sys.argv) > 1 else "exit1"
sys.stdin.buffer.read()

if mode == "exit2":
    print(json.dumps({"error": "unknown value for scenario", "code": 2}))
    sys.exit(2)
if mode == "exit3":
    print(json.dumps({"error": "risk_weights.json: weights must sum to 100", "code": 3}))
    sys.exit(3)
if mode == "exit1":
    print(json.dumps({"error": "internal error", "code": 1}))
    sys.exit(1)
if mode == "sleep":
    time.sleep(30)
    sys.exit(0)
if mode == "badjson":
    sys.stdout.write("this is not json")
    sys.exit(0)
if mode == "big":
    sys.stdout.write("[" + "0," * (6 * 1024 * 1024) + "0]")
    sys.exit(0)
if mode == "missingkeys":
    print(json.dumps({"schema_version": 1, "accounts": []}))
    sys.exit(0)
sys.exit(1)
