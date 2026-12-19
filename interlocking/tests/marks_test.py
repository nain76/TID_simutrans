#!/usr/bin/env python3
"""
Magnets and memos (マグネット・メモ) (scenario il-tandem).

  1. a magnet "out of use" (使用停止) on a track tile: no route over it; on a signal: its lever cannot be turned;
     on a point: the point cannot be thrown
  2. tags and memos only show; they keep their text, company and month
  3. removed again: the route can be set
  4. the map is turned: they turn with it; saved and loaded: they are kept

Usage: marks_test.py --sim build/default/sim --workdir <dir>
"""
import argparse, json, urllib.request, os, subprocess, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from run_test import Panel, check, start_game, wait_until, simple_tool_id, PORT


def run(args):
    game = start_game(args, ["-scenario", "il-tandem"])
    try:
        p = Panel(PORT)
        wait_until(lambda: any(s["pos"] == [3, 5, 0] for s in p.request("signals 0 0 15 15")["signals"]), 60, "layout")
        time.sleep(2)
        check(p.cmd("st_new,T")["ok"], "station")
        sid = p.status()["stations"][0]["id"]
        check(p.cmd(f"sig_add,{sid},3,5,0")["ok"] and p.cmd(f"st_mode,{sid},1")["ok"], "S1, operator mode")
        home = ";".join(f"{x}:5:0" for x in range(3, 9))
        check(p.cmd(f"rt_path,{sid},{home},home")["ok"], "route S1 -> platform 1")
        rid = p.status()["routes"][0]["id"]
        marks = lambda: p.status()["stations"][0]["marks"]

        print("[1] out of use (使用停止)")
        check(p.cmd(f"mk_add,{sid},5,5,0,X,0")["ok"], "magnet on the track at (5,5)")
        r = p.cmd(f"set,{rid}")
        check(not r["ok"] and r["error"] == "out of use (magnet)", f"no route over it ({r.get('error')})")
        r = p.cmd(f"pt_set,{sid},4:5:0/R/2-4")
        check(r["ok"], f"the point at (4,5) can still be thrown ({r.get('error')})")
        check(p.cmd(f"pt_set,{sid},4:5:0//")["ok"], "back to automatic")
        check(p.cmd(f"mk_add,{sid},4,5,0,X,0")["ok"], "magnet on the point at (4,5)")
        r = p.cmd(f"pt_set,{sid},4:5:0/R/2-4")
        check(not r["ok"] and r["error"] == "out of use (magnet)", f"the point cannot be thrown ({r.get('error')})")
        check(p.cmd(f"st_cfg,{sid},1,0,5,3,2")["ok"], "relay interlocking")
        check(p.cmd(f"mk_add,{sid},3,5,0,X,0")["ok"], "magnet on S1")
        r = p.cmd(f"sl_turn,{sid},3,5,0,R")
        check(not r["ok"] and r["error"] == "out of use (magnet)", f"the lever of S1 cannot be turned ({r.get('error')})")
        check(p.cmd(f"st_cfg,{sid},0,0,5,3,2")["ok"], "electronic again")

        print("[2] tags and memos")
        check(p.cmd(f"mk_add,{sid},6,5,0,M,1,%E5%9B%9E%E9%80%81")["ok"], "tag 回送")
        check(p.cmd(f"mk_add,{sid},7,5,0,O,0,%E7%82%B9%E6%A4%9C%E4%B8%AD%2C%20%E6%B3%A8%E6%84%8F")["ok"], "memo (with a comma in its text)")
        check(not p.cmd(f"mk_add,{sid},7,5,0,Q,0")["ok"], "an unknown kind is refused")
        ms = marks()
        tag = next(m for m in ms if m["k"] == "M")
        memo = next(m for m in ms if m["k"] == "O")
        check(len(ms) == 5 and tag["s"] == "%E5%9B%9E%E9%80%81" and tag["c"] == 1 and tag["pos"] == [6, 5, 0], f"tag kept: {tag}")
        check(memo["s"] == "%E7%82%B9%E6%A4%9C%E4%B8%AD%2C%20%E6%B3%A8%E6%84%8F" and memo["m"] > 0, f"memo kept with its month: {memo}")

        check(p.cmd(f"mk_mov,{sid},{tag['id']},8,5,0")["ok"], "the tag dragged to (8,5)")
        check(next(m for m in marks() if m["id"] == tag["id"])["pos"] == [8, 5, 0], "it lies there now")
        check(not p.cmd(f"mk_mov,{sid},9999,8,5,0")["ok"], "an unknown magnet cannot be moved")
        x5 = next(m for m in marks() if m["k"] == "X" and m["pos"] == [5, 5, 0])
        check(p.cmd(f"mk_mov,{sid},{x5['id']},10,5,0")["ok"], "使用停止 moved from (5,5) to (10,5)")
        r = p.cmd(f"set,{rid}")
        check(not r["ok"] and r["error"] == "out of use (magnet)", "the route S1 -> platform 1 is still blocked (S1 and (4,5) still have one)")
        check(p.cmd(f"mk_mov,{sid},{x5['id']},5,5,0")["ok"], "and back")

        # the numbers are shared by stations, routes and magnets: after 65535 they start again, skipping those in use
        p.request("debug_next_id 65534")
        for _ in range(4):
            check(p.cmd(f"mk_add,{sid},6,5,0,M,0,wrap")["ok"], "a magnet near the end of the numbers")
        st0 = p.status()
        ids = [s["id"] for s in st0["stations"]] + [r["id"] for r in st0["routes"]] + [m["id"] for s in st0["stations"] for m in s["marks"]]
        wrapped = sorted(m["id"] for m in st0["stations"][0]["marks"] if m["s"] == "wrap")
        check(len(ids) == len(set(ids)) and 0 not in ids and wrapped[0] < 100 and 65535 in wrapped, f"no number twice after the wrap (magnets {wrapped}, all {sorted(ids)})")
        for m in st0["stations"][0]["marks"]:
            if m["s"] == "wrap":
                p.cmd(f"mk_del,{sid},{m['id']}")

        print("[3] removed")
        for m in ms:
            if m["k"] == "X":
                check(p.cmd(f"mk_del,{sid},{m['id']}")["ok"], f"magnet at {m['pos']} removed")
        check(not p.cmd(f"mk_del,{sid},9999")["ok"], "an unknown magnet cannot be removed")
        r = p.cmd(f"set,{rid}")
        check(r["ok"], f"the route can be set again ({r.get('error')})")
        check(p.cmd(f"cancel,{rid}")["ok"], "cancelled")

        print("[3b] tags and memos anywhere on the panel (not on a tile)")
        # height -128: on the track plan, x, y in quarters of a tile; -127: on the custom panel, in quarters of a grid step
        check(p.cmd(f"mk_add,{sid},2,90,-128,M,2,%E5%9B%9B%E9%9A%85")["ok"], "a tag at a corner of the track plan (no track there)")
        check(p.cmd(f"mk_add,{sid},8,4,-127,O,0,free")["ok"], "a memo anywhere on the custom panel")
        r = p.cmd(f"mk_add,{sid},3,3,-128,X,0")
        check(not r["ok"] and r["error"] == "out of use only on track", f"out of use only on track ({r.get('error')})")
        free_tag = next(m for m in marks() if m["pos"] == [2, 90, -128])
        check(p.cmd(f"mk_mov,{sid},{free_tag['id']},6,5,0")["ok"] and p.cmd(f"mk_mov,{sid},{free_tag['id']},40,60,-128")["ok"], "moved onto a tile and back to a free place")
        check(p.cmd(f"mk_add,{sid},5,5,0,X,0")["ok"], "an out of use on the track again")
        x_on = next(m for m in marks() if m["k"] == "X")
        check(not p.cmd(f"mk_mov,{sid},{x_on['id']},40,60,-128")["ok"], "out of use cannot be moved to a free place")
        check(p.cmd(f"mk_del,{sid},{x_on['id']}")["ok"], "removed again")
        check(p.cmd(f"st_rescan,{sid}")["ok"] and sum(1 for m in marks() if m["pos"][2] < -100) == 2, "re-reading the track keeps those not on a tile")

        print("[4] turned with the map, kept in the savegame")
        before = marks()
        rot = simple_tool_id("TOOL_ROTATE90")
        size = json.loads(urllib.request.urlopen(f"http://127.0.0.1:{PORT}/api/info").read())["map"]
        p.request(f"debug_tool {rot} ")
        p.wait_event(lambda e: e["type"] == "rotated", 30)
        check([m["pos"] for m in marks()] != [m["pos"] for m in before], "the magnets turn with the map")
        turned = {m["id"]: m["pos"] for m in marks()}
        check(turned[free_tag["id"]] == [4 * size[1] - 60, 40, -128], f"one on the track plan turns as a point of the map ({turned[free_tag['id']]}, map {size})")
        memo_free = next(m for m in before if m["pos"] == [8, 4, -127])
        check(turned[memo_free["id"]] == [8, 4, -127], "one on the custom panel stays (the drawing does not turn)")
        for _ in range(3):
            p.request(f"debug_tool {rot} ")
            p.wait_event(lambda e: e["type"] == "rotated", 30)
        check(marks() == before, "four rotations restore them")
        p.request("debug_save il_marks")
        time.sleep(2)
    finally:
        game.terminate()
        try:
            game.wait(10)
        except subprocess.TimeoutExpired:
            game.kill()
    time.sleep(1)
    game = start_game(args, ["-load", "il_marks"])
    try:
        p = Panel(PORT)
        loaded = wait_until(lambda: (lambda s: s if s["stations"] else None)(p.status()), 60, "loaded")
        check(loaded["stations"][0]["marks"] == before, "magnets and memos restored from the savegame")
        check(loaded.get("date") and loaded.get("month", 0) > 0, f"the game date for the clock: {loaded.get('date')}")
    finally:
        game.terminate()
        try:
            game.wait(10)
        except subprocess.TimeoutExpired:
            game.kill()
    print("MARKS TEST DONE")


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--sim", required=True)
    ap.add_argument("--workdir", required=True)
    try:
        run(ap.parse_args())
    except AssertionError as e:
        print("TEST FAILED:", e)
        sys.exit(1)
