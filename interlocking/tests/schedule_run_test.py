"""Wrapper of panel_schedule_test.py (used by run_all.sh). Starts a disposable headless game (scenario il-test) with the bridge and MCP, sends a train out of the depot on a
schedule between two stations, then runs interlocking/tests/panel_schedule_test.py against it."""
import argparse, json, os, socket, subprocess, sys, time, urllib.request
from pathlib import Path
a = argparse.ArgumentParser(); a.add_argument("--sim", required=True); a.add_argument("--workdir", required=True)
args = a.parse_args()
repo = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(repo / "interlocking/tests"))
from run_test import simple_tool_id
PORT, MCP = 13371, 13372
def line(text, want):
    with socket.create_connection(("127.0.0.1", PORT), timeout=10) as s:
        s.sendall((text + "\n").encode())
        for l in s.makefile("r", encoding="utf-8"):
            m = json.loads(l)
            if m["type"] in want: return m
env = dict(os.environ, TID_IL_PORT=str(PORT), TID_IL_DEBUG="1", TID_IL_PANEL_DIR=str(repo / "interlocking/panel"))
game = subprocess.Popen([str(Path(args.sim).resolve()), "-set_workdir", args.workdir, "-singleuser", "-objects", "pak64/", "-lang", "en",
    "-nosound", "-nomidi", "-fps", "25", "-scenario", "il-test", "-mcp-port", str(MCP)], cwd=args.workdir, env=env,
    stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
try:
    for _ in range(240):
        try: urllib.request.urlopen(f"http://127.0.0.1:{PORT}/api/info", timeout=2); break
        except Exception: time.sleep(0.5)
    time.sleep(4)
    cid = line("debug_convoys", ["convoys"])["convoys"][0]["id"]
    sched = "0|0|0|2|0|7,5,0,0,0,0,0,0,0,0,0,100,0,0|14,5,0,0,0,0,0,0,0,0,0,100,0,0|"
    line(f"debug_tool {simple_tool_id('TOOL_CHANGE_CONVOI')} g,{cid},{sched}", ["debug_tool", "error"])
    time.sleep(1)
    line(f"debug_tool {simple_tool_id('TOOL_CHANGE_DEPOT')} b,1,5,0,{cid}", ["debug_tool", "error"])
    r = subprocess.run([sys.executable, str(repo / "interlocking/tests/panel_schedule_test.py"), "--port", str(PORT), "--mcp-port", str(MCP),
        "--seed", "7", "5", "0", "--convoy", str(cid)])
    sys.exit(r.returncode)
finally:
    game.terminate()
    try: game.wait(10)
    except Exception: game.kill()
