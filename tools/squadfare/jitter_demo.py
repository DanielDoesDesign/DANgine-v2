"""Shows the player-jitter test on screen: the player walks a fixed pattern while the game switches
between drawing the player in the world frame and on the player layer, named in the control banner.

    python tools/squadfare/jitter_demo.py            # starts squadfare.exe (debug build), borderless 1080p
    python tools/squadfare/jitter_demo.py --windowed # in a 1920x1080 window instead
    python tools/squadfare/jitter_demo.py --attach   # uses a game already running with +mcp_port 7790
    options: --port 7790  --level flatland  --rounds 2  --seconds 8  --run

  A  sf_player_layer 0 (before): the player is drawn in the low-res world frame, snapped to its
     texels, while the world glides by sub-texel shifts: the player slides and jumps back (jitter).
  B  sf_player_layer 1 (the test): the player is drawn on its own render layer, a pass at the
     window's resolution after the upscale, placed where it really is; art still at the world's
     texel size; hidden where the world is in front (the world's depth).

At the end the game stays open on mode B with control handed back: walk about yourself (behind
things too), and type sf_player_layer 0 / 1 in the console (~) to compare. pc_shift 0 is the other
test (the world steps, nothing shifts).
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
    ap.add_argument("--windowed", action="store_true", help="a 1920x1080 window, not borderless fullscreen")
    args = ap.parse_args()

    if not args.attach:
        subprocess.Popen([os.path.join(EXE_DIR, "squadfare.exe")] + ([] if args.windowed else ["--fullscreen"]) +
                         ["+mcp_port", str(args.port), "+sf_menu", "0", "+sf_start_level", args.level], cwd=EXE_DIR)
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

    modes = [("0", "A  sf_player_layer 0 (before): player in the world frame, snapped - watch it jitter"),
             ("1", "B  sf_player_layer 1 (test): player on its own render layer at window resolution")]
    for r in range(args.rounds):
        for value, text in modes:
            call(args.port, "console_exec", {"command": f"sf_player_layer {value}"})
            say(f"[{r + 1}/{args.rounds}] {text}")
            walk(args.seconds)
    call(args.port, "console_exec", {"command": "sf_player_layer 1"})
    call(args.port, "control_release")
    print("done: the game is yours, on sf_player_layer 1 (type sf_player_layer 0 in the console to compare)")


if __name__ == "__main__":
    main()
