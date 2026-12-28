"""Shows the player-jitter test on screen: the player walks a fixed pattern while the pixel camera
switches between its two modes, named in the control banner at the top of the window.

    python tools/squadfare/jitter_demo.py            # starts squadfare.exe (debug build) in a window
    python tools/squadfare/jitter_demo.py --attach   # uses a game already running with +mcp_port 7790
    options: --port 7790  --level flatland  --rounds 2  --seconds 8  --run

  A  pc_shift 1 (today): the world glides by sub-texel blit shifts; the player, snapped to the
     world's texels, slides up to half a texel and jumps back (the jitter).
  B  pc_shift 0: the world still snaps but is not shifted, so it steps one texel at a time; the
     player, whom the camera is locked on, stands still in the middle of the screen.

At the end the game stays open on mode B with control handed back: walk about yourself, and type
pc_shift 1 / pc_shift 0 in the console (~) to compare.
"""
import argparse
import json
import os
import subprocess
import time
import urllib.request

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
EXE_DIR = os.path.join(REPO, "build", "debug", "squadfare")

# Keys held for one leg of the walk, in order: a square, then its diagonals.
PATTERN = [["D"], ["S"], ["A"], ["W"], ["D", "S"], ["A", "S"], ["A", "W"], ["D", "W"]]


def call(port, tool, args=None):
    body = json.dumps({"jsonrpc": "2.0", "id": 1, "method": "tools/call",
                       "params": {"name": tool, "arguments": args or {}}}).encode()
    req = urllib.request.Request(f"http://127.0.0.1:{port}/mcp", body, {"Content-Type": "application/json"})
    with urllib.request.urlopen(req, timeout=60) as resp:
        result = json.load(resp)["result"]
    return "".join(c["text"] for c in result.get("content", []) if c["type"] == "text")


def wait_for(port, seconds=60):
    end = time.time() + seconds
    while time.time() < end:
        try:
            call(port, "engine_status")
            return True
        except OSError:
            time.sleep(0.5)
    return False


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--attach", action="store_true")
    ap.add_argument("--port", type=int, default=7790)
    ap.add_argument("--level", default="flatland")
    ap.add_argument("--rounds", type=int, default=2)
    ap.add_argument("--seconds", type=float, default=8.0)
    ap.add_argument("--run", action="store_true", help="hold Shift: run instead of walk")
    args = ap.parse_args()

    if not args.attach:
        subprocess.Popen([os.path.join(EXE_DIR, "squadfare.exe"), "+mcp_port", str(args.port),
                          "+sf_menu", "0", "+sf_start_level", args.level], cwd=EXE_DIR)
    if not wait_for(args.port):
        raise SystemExit(f"no game answering on port {args.port}")
    time.sleep(2.0)  # the level loads

    def say(text):
        print(text, flush=True)
        call(args.port, "control_acquire", {"reason": text})

    def walk(seconds):
        leg = 0.0
        end = time.time() + seconds
        frames = 40  # each leg ~2/3 s at 60 Hz
        while time.time() < end:
            keys = PATTERN[int(leg) % len(PATTERN)] + (["Left Shift"] if args.run else [])
            call(args.port, "input_inject", {"keys": keys, "frames": frames})
            time.sleep(frames / 60.0)
            leg += 1

    modes = [("1", "A  pc_shift 1 (today): world glides, player snaps to world texels - watch the player jitter"),
             ("0", "B  pc_shift 0 (test): world steps a texel at a time, player stands still in the middle")]
    for r in range(args.rounds):
        for value, text in modes:
            call(args.port, "console_exec", {"command": f"pc_shift {value}"})
            say(f"[{r + 1}/{args.rounds}] {text}")
            walk(args.seconds)
    call(args.port, "console_exec", {"command": "pc_shift 0"})
    call(args.port, "control_release")
    print("done: the game is yours, on pc_shift 0 (type pc_shift 1 in the console to compare)")


if __name__ == "__main__":
    main()
