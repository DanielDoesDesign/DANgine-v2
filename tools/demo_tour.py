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
EYE = 1.6  # player eye height; feet y + EYE = camera y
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


def orbit(lap=12.0):
    """One smooth lap computed in-game; the rise put the eye at the orbit's start point."""
    call("player_orbit", {"centre": [16, 0, 12], "radius": [14, 11], "height": 12 + EYE, "lap_seconds": lap})
    time.sleep(lap + 0.1)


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

    for lines, label in ((200, "chunky"), (720, "crisp"), (400, "default")):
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

ROUTE = [[2, 6], [2, 4], [1, 2], [3, 1], [6, 2], [7, 3], [10, 3], [13, 2], [13, 4], [12, 5], [12, 6],
         [10, 7], [8, 7], [8, 8], [7, 10], [4, 10], [1, 9], [3, 8], [4, 7], [3, 6]]


def flying():
    v = json.loads(call("watch_get", {"names": ["pl_flying"]})[1])["pl_flying"]
    return (v["value"] if isinstance(v, dict) else v) > 0.5


def fly():
    """Quick level fly-through, then a smooth orbit (both computed in-game, per frame)."""
    for _ in range(50):
        try:
            call("engine_status")
            break
        except OSError:
            time.sleep(0.2)
    call("cvar_set", {"name": "mcp_control_timeout", "value": "120"})
    say("FLY-THROUGH")
    _, text = call("player_flythrough", {"tiles": ROUTE, "speed": 5})
    print(text)
    time.sleep(0.5)
    while flying():
        time.sleep(0.25)
    say("ORBIT")
    call("player_teleport", {"x": 16, "y": 12, "z": 23, "duration": 2.5})
    call("player_look", {"track": [16, 0, 12]})
    time.sleep(2.6)
    orbit()
    call("player_teleport", {"tile": [2, 6], "duration": 2.5})
    time.sleep(2.6)
    call("player_look", {"track": False})
    call("player_look", {"yaw": 0, "pitch": 0, "duration": 0.6})
    time.sleep(0.7)
    print(call("engine_status")[1])
    call("control_release")


def nearest(kind):
    ents = json.loads(call("entity_list", {"kind": kind})[1])["entities"]
    return ents[0] if ents else None


def fight():
    """Walk into the east room, let a slime come, fight it until it bursts, grab the drop."""
    call("cvar_set", {"name": "mcp_control_timeout", "value": "120"})
    say("FIGHT: hunting a slime")
    call("console_exec", {"command": "respawn"})
    goto([9, 6], run=True)
    end = time.time() + 60
    while time.time() < end:
        s = nearest("slime")
        if not s:
            break
        x, _, z = s["pos"]
        if s["distance"] > 1.7:
            call("player_goto", {"x": x, "z": z, "run": True})
            time.sleep(0.3)
            continue
        call("player_stop")
        call("player_look", {"at": [x, 0.3, z], "duration": 0.15})
        time.sleep(0.2)
        _, text = call("player_attack")
        print(" ", json.loads(text))
        time.sleep(0.45)
        if json.loads(text).get("hp_left", 1) <= 0:
            say("The slime bursts - grabbing the gem")
            gem = nearest("gem")
            if gem and gem["distance"] < 4:
                call("player_goto", {"x": gem["pos"][0], "z": gem["pos"][2]})
                time.sleep(2.5)
            break
    print(call("engine_status")[1][:0], json.loads(call("entity_list", {"kind": "slime"})[1])["player"])
    say("Fight over")
    time.sleep(2)
    call("control_release")


def cmd(command):
    out = call("console_exec", {"command": command})[1].strip()
    print(f"  {command} -> {out}")
    return out


def walk_to(x, z, timeout=20):
    """Walk there with real movement; if the walk grid has no path (next to a building), glide."""
    err, text = call("player_goto", {"x": x, "z": z})
    if err:
        feet = state()["feet"]
        seconds = max(0.6, math.hypot(x - feet[0], z - feet[2]) / 3.0)
        call("player_teleport", {"x": x, "z": z, "duration": seconds})
        time.sleep(seconds + 0.2)
        return
    end = time.time() + timeout
    while time.time() < end and state()["goal"]["status"] == "moving":
        time.sleep(0.2)


def slay(weapon, distance, max_seconds=12):
    """Ready `weapon`, spawn a slime `distance` ahead and fight it with that weapon until it bursts."""
    cmd(f"weapon {weapon}")
    time.sleep(0.6)
    cmd(f"spawn slime {distance}")
    end = time.time() + max_seconds
    while time.time() < end:
        s = nearest("slime")
        if not s:
            break
        x, y, z = s["pos"]
        call("player_look", {"at": [x, y + 0.35, z], "duration": 0.2})
        time.sleep(0.25)
        if weapon == "bow" or s["distance"] < 1.9:
            call("player_attack")
        time.sleep(0.35)
    time.sleep(0.8)


def town():
    """Quick tour: the grim vale, the town well and merchant, every weapon, three fights."""
    for _ in range(50):
        try:
            call("engine_status")
            break
        except OSError:
            time.sleep(0.2)
    call("cvar_set", {"name": "mcp_control_timeout", "value": "120"})
    cmd("level overworld")
    cmd("respawn")
    time.sleep(1.0)
    say("GREYHOLLOW VALE - the road to the crypt")
    time.sleep(1.5)
    say("...and the town behind us")
    call("player_look", {"yaw": 180, "pitch": -3, "duration": 2.0})
    time.sleep(2.2)

    say("WELL: wounded? drink")
    cmd("hurt 55")
    walk_to(60, 203.8)
    call("player_look", {"at": [60, 0.6, 206], "duration": 0.5})
    time.sleep(0.8)
    cmd("use")
    time.sleep(1.8)

    say("MERCHANT: spending 25 gems")
    cmd("give gem 25")
    walk_to(70.4, 198)
    call("player_look", {"yaw": -90, "pitch": -5, "duration": 0.6})
    time.sleep(0.8)
    cmd("use")
    time.sleep(2.0)
    for offer in (6, 1, 4, 5, 7):  # bow, arrows, sword, axe, hammer
        cmd(f"buy {offer}")
        time.sleep(0.9)
    time.sleep(1.0)
    cmd("use")

    say("ARMOURY: dagger, sword, axe, hammer, bow")
    walk_to(60, 190)
    call("player_look", {"yaw": 0, "pitch": 0, "duration": 0.8})
    time.sleep(0.9)
    cmd("give weapon:dagger")
    for weapon in ("dagger", "sword", "axe", "hammer", "bow"):
        cmd(f"weapon {weapon}")
        time.sleep(0.5)
        if weapon != "bow":
            call("player_attack")
        time.sleep(1.0)

    say("FIGHT: hammer - one blow")
    slay("hammer", 2.5)
    say("FIGHT: sword")
    call("player_look", {"yaw": 0, "pitch": 0, "duration": 0.4})
    time.sleep(0.5)
    slay("sword", 2.5)
    say("FIGHT: bow, from range")
    call("player_look", {"yaw": 0, "pitch": 0, "duration": 0.4})
    time.sleep(0.5)
    slay("bow", 9)
    say("Demo over - you have control")
    time.sleep(1.5)
    call("control_release")


if __name__ == "__main__":
    if sys.argv[1:] == ["town"]:
        sys.exit(town())
    if sys.argv[1:] == ["fight"]:
        sys.exit(fight())
    sys.exit(fly() if sys.argv[1:] == ["fly"] else main())
