"""Scripted ~5-minute tour of the sandbox, driven entirely over MCP.

    build/debug/bin/sandbox.exe --fullscreen
    python tools/demo_tour.py

Narrates through the control banner (control_acquire reason), walks/runs the
player between rooms, jumps, slides along walls, changes resolution, flies
over in noclip, runs the scenario scripts live, then releases control.
"""
import json
import math
import sys
import time
import urllib.request

URL = "http://127.0.0.1:7777/mcp"
T0 = time.time()


def call(tool, args=None):
    body = json.dumps({"jsonrpc": "2.0", "id": 1, "method": "tools/call",
                       "params": {"name": tool, "arguments": args or {}}}).encode()
    req = urllib.request.Request(URL, body, {"Content-Type": "application/json"})
    with urllib.request.urlopen(req, timeout=200) as resp:
        result = json.load(resp)["result"]
    text = "".join(c["text"] for c in result.get("content", []) if c["type"] == "text")
    return result.get("isError", False), text


def say(msg):
    print(f"[{time.time() - T0:6.1f}s] {msg}", flush=True)
    call("control_acquire", {"reason": msg})


def state():
    return json.loads(call("player_state")[1])


def pause(seconds):
    time.sleep(seconds)


def goto(tile, run=False, timeout=30):
    err, text = call("player_goto", {"tile": tile, "run": run})
    if err:
        print("  goto failed:", text)
        return
    end = time.time() + timeout
    while time.time() < end:
        time.sleep(0.25)
        s = state()
        if s["goal"]["status"] != "moving":
            print(f"  -> {tile} {s['goal']['status']} feet={s['feet']}")
            return
    call("player_stop")


def sweep(yaw_from, yaw_to, seconds, pitch=0.0):
    """Eased turn animated inside the game; split into <180 degree legs (shortest-path turns)."""
    legs = max(1, math.ceil(abs(yaw_to - yaw_from) / 150))
    for i in range(1, legs + 1):
        call("player_look", {"yaw": yaw_from + (yaw_to - yaw_from) * i / legs, "pitch": pitch,
                             "duration": seconds / legs})
        time.sleep(seconds / legs)


def hold(keys, frames, mouse=None):
    args = {"keys": keys, "frames": frames}
    if mouse:
        args["mouse"] = mouse
    call("input_inject", args)
    time.sleep(frames / 60 + 0.1)


def jump_and_land():
    call("player_jump")
    time.sleep(1.4)


def orbit(centre=(16, 12), radius=(14, 11), height=12, lap=12.0, segments=24):
    cx, cz = centre
    call("player_look", {"track": [cx, 0, cz]})
    for i in range(1, segments + 1):
        a = 2 * math.pi * i / segments
        call("player_teleport", {"x": cx + radius[0] * math.sin(a), "y": height,
                                 "z": cz + radius[1] * math.cos(a), "duration": lap / segments, "ease": False})
        time.sleep(lap / segments * 0.97)


def main():
    call("cvar_set", {"name": "mcp_control_timeout", "value": "120"})
    say("DEMO: Claude is driving the player over MCP")
    call("console_exec", {"command": "respawn"})
    pause(1)

    say("Noclip: flying up for an overview")
    call("player_noclip", {"on": True})
    call("player_look", {"track": [16, 0, 12]})
    call("player_teleport", {"x": 16, "y": 12, "z": 23, "duration": 2.5})
    time.sleep(2.6)
    say("Overview: orbiting the whole map")
    orbit()
    say("Diving back down to spawn")
    call("player_teleport", {"x": 5, "y": 0.2, "z": 13, "duration": 2.5})
    time.sleep(2.6)
    call("player_look", {"track": False})
    call("player_look", {"yaw": 0, "pitch": 0, "duration": 0.8})
    time.sleep(0.8)
    call("player_noclip", {"on": False})

    say("Path-finding: running around the pillar")
    for tile in ([2, 2], [5, 2], [5, 5]):
        goto(tile, run=True)

    say("Running into the north-east hall")
    goto([14, 1], run=True)
    say("Jumping: 6.5 m/s take-off, gravity 10")
    for _ in range(2):
        jump_and_land()

    say("Through the gap to the east room")
    goto([12, 6], run=True)
    goto([9, 7], run=True)

    say("Wall slide: pushing diagonally into the wall")
    call("player_look", {"yaw": 45, "pitch": 0, "duration": 0.6}); time.sleep(0.6)
    hold(["W"], 90)
    call("player_look", {"yaw": -45, "pitch": 0, "duration": 0.6}); time.sleep(0.6)
    hold(["W", "D"], 90)

    say("Southern colonnade: weaving between columns")
    goto([9, 10], run=True)
    for tile in ([7, 9], [5, 9], [3, 9], [1, 10]):
        goto(tile, run=True)
    say("Running jump")
    call("player_look", {"yaw": -90, "pitch": 0, "duration": 0.6}); time.sleep(0.6)
    call("input_inject", {"keys": ["W", "Left Shift"], "frames": 120})
    time.sleep(0.5)
    call("player_jump")
    time.sleep(1.8)

    for lines, label in ((100, "chunky"), (400, "crisp"), (200, "default")):
        say(f"Resolution: {lines} lines ({label})")
        call("cvar_set", {"name": "r_height", "value": str(lines)})
        yaw = state()["yaw_deg"]
        sweep(yaw, yaw + 120, 3)

    for name in ("walk_into_wall", "jump_arc", "run_and_stop", "goto_across_map"):
        say(f"Running test scenario live: {name}")
        err, text = call("run_script", {"file": f"tests/scenarios/{name}.json"})
        print(f"  {name}: {'FAIL' if err else 'PASS'}")
        say(f"Scenario {name}: {'FAILED' if err else 'PASSED'}")
        pause(1.5)

    say("Encore: one more orbit")
    call("player_noclip", {"on": True})
    call("player_teleport", {"x": 16, "y": 12, "z": 23, "duration": 2.5})
    call("player_look", {"track": [16, 0, 12]})
    time.sleep(2.6)
    orbit(lap=10.0)
    call("player_look", {"track": False})
    call("player_noclip", {"on": False})
    call("console_exec", {"command": "respawn"})

    say("Demo complete - handing control back")
    pause(3)
    print(call("engine_status")[1])
    call("control_release")
    print(f"done in {time.time() - T0:.0f}s")

if __name__ == "__main__":
    sys.exit(main())
