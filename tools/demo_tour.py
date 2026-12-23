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


def main():
    call("cvar_set", {"name": "mcp_control_timeout", "value": "120"})
    say("DEMO: Claude is driving the player over MCP")
    call("console_exec", {"command": "respawn"})
    pause(3)

    say("Looking around the spawn room")
    yaw = state()["yaw_deg"]
    sweep(yaw, yaw + 360, 9)
    sweep(yaw, yaw - 40, 2, pitch=-25)
    sweep(yaw - 40, yaw + 40, 3, pitch=20)
    sweep(yaw + 40, yaw, 1.5)

    say("Walking around the pillar (grid path-finding)")
    for tile in ([2, 2], [5, 2], [5, 5], [2, 5]):
        goto(tile)
    pause(1)

    say("Running into the north-east hall")
    goto([10, 2], run=True)
    sweep(state()["yaw_deg"], state()["yaw_deg"] - 180, 4)
    goto([14, 1], run=True)
    pause(1)

    say("Jumping in place: 6.5 m/s take-off, gravity 10")
    for _ in range(3):
        jump_and_land()

    say("Walking down through the gap to the east room")
    goto([12, 6])
    goto([14, 7], run=True)
    goto([9, 7], run=True)
    pause(1)

    say("Wall slide: pushing diagonally into the wall")
    call("player_look", {"yaw": 45, "pitch": 0, "duration": 0.8}); time.sleep(0.8)
    hold(["W"], 150)
    call("player_look", {"yaw": -45, "pitch": 0, "duration": 0.8}); time.sleep(0.8)
    hold(["W", "D"], 150)
    pause(1)

    say("Down to the southern colonnade")
    goto([9, 10], run=True)
    goto([1, 10], run=True)
    goto([1, 8])
    pause(1)

    say("Weaving between the columns")
    for tile in ([3, 9], [5, 9], [7, 9], [9, 9]):
        goto(tile)
    say("Jumping while running")
    call("player_look", {"yaw": -90, "pitch": 0, "duration": 0.8}); time.sleep(0.8)
    call("input_inject", {"keys": ["W", "Left Shift"], "frames": 150})
    time.sleep(0.6)
    call("player_jump")
    time.sleep(2.2)
    pause(1)

    say("Resolution: 320x200 -> 160x100 (chunky)")
    call("cvar_set", {"name": "r_width", "value": "160"})
    call("cvar_set", {"name": "r_height", "value": "100"})
    sweep(state()["yaw_deg"], state()["yaw_deg"] + 180, 6)
    say("Resolution: 640x400 (crisp)")
    call("cvar_set", {"name": "r_width", "value": "640"})
    call("cvar_set", {"name": "r_height", "value": "400"})
    sweep(state()["yaw_deg"], state()["yaw_deg"] + 180, 6)
    say("Back to 320x200")
    call("cvar_set", {"name": "r_width", "value": "320"})
    call("cvar_set", {"name": "r_height", "value": "200"})
    pause(2)

    say("Noclip: flying up for an overview")
    call("player_noclip", {"on": True})
    s = state()
    x, z = s["feet"][0], s["feet"][2]
    call("player_look", {"at": [16, 0, 12], "duration": 1.5})
    time.sleep(1.5)
    call("player_look", {"track": [16, 0, 12]})
    call("player_teleport", {"x": 16, "y": 12, "z": 23, "duration": 4})
    time.sleep(4.2)
    say("Overview: the whole test map from above")
    segments, lap = 24, 16.0
    for i in range(1, segments + 1):
        a = 2 * math.pi * i / segments
        call("player_teleport", {"x": 16 + 14 * math.sin(a), "y": 12, "z": 12 + 11 * math.cos(a),
                                 "duration": lap / segments, "ease": False})
        time.sleep(lap / segments * 0.97)
    time.sleep(0.3)
    say("Diving back down")
    call("player_teleport", {"x": 16, "y": 1, "z": 13, "duration": 3})
    time.sleep(3.2)
    call("player_look", {"track": False})
    call("player_look", {"yaw": 0, "pitch": 0, "duration": 1})
    time.sleep(1)
    hold(["W"], 120)
    call("player_noclip", {"on": False})
    call("console_exec", {"command": "respawn"})
    pause(2)

    for name in ("walk_into_wall", "jump_arc", "run_and_stop", "goto_across_map"):
        say(f"Running test scenario live: {name}")
        err, text = call("run_script", {"file": f"tests/scenarios/{name}.json"})
        first = text.splitlines()[0] if text else ""
        print(f"  {name}: {'FAIL' if err else 'PASS'} {first}")
        say(f"Scenario {name}: {'FAILED' if err else 'PASSED'}")
        pause(3)

    say("Final lap: running back to spawn the long way")
    goto([14, 9], run=True)
    goto([14, 1], run=True)
    goto([2, 6], run=True)
    yaw = state()["yaw_deg"]
    sweep(yaw, yaw + 360, 6)

    say("Demo complete - handing control back")
    pause(4)
    print(call("engine_status")[1])
    call("control_release")
    print(f"done in {time.time() - T0:.0f}s")


if __name__ == "__main__":
    sys.exit(main())
