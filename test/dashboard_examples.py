"""Exercise all example dashboards on temporary cards with only loopback HTTP."""
import argparse
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import threading


EXAMPLES = Path(__file__).resolve().parents[1] / "examples/dashboards"
# Each case includes a missing or unknown value. Keep the provider response shapes.
CASES = {
    "weather": (
        {"outside": {"current": {"temperature_2m": -2.5}},
         "low": {"daily": {"temperature_2m_min": [-6]}},
         "high": {}, "precip": {"daily": {"precipitation_probability_max": [0]}}},
        ["18.5 C", "65%"], ["-2.5 C", "Low -6 C", "High --", "0%"]),
    "watchlist": (
        {"first": {"price": "218.23"}, "second": {"status": "error"}, "third": {"price": "119.73"}},
        ["$213.49", "$424.10", "$132.65"], ["$218.23", "Microsoft | --", "$119.73"]),
    "home": (
        {"room": {"state": "19.4"}, "humidity": {"state": "unknown"},
         "door": {"state": "unavailable"}, "porch": {"state": "off"}},
        ["21.5 C", "46% RH", "Closed"], ["19.4 C", " /    --", "Front door | Unknown", "Porch light | Off"]),
}


def check(program, name, demo, shots):
    folder = EXAMPLES / name
    responses, sample, live = CASES[name]
    calls = []

    class Feeds(BaseHTTPRequestHandler):
        def do_GET(self):
            key = self.path[1:]
            calls.append(key)
            body = json.dumps(responses[key]).encode()
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

    with tempfile.TemporaryDirectory() as tmp, HTTPServer(("127.0.0.1", 0), Feeds) as server:
        root = Path(tmp)
        sd = root / "fs_"
        config = sd / ".crosspoint"
        config.mkdir(parents=True)
        (config / "settings.json").write_text('{"sleepScreen":9,"dashboardEnabled":1}')
        shutil.copytree(folder / "dashboard", sd / "dashboard")
        lua = sd / "dashboard/main.lua"
        if not demo:
            lua.write_text(lua.read_text().replace("local demo = true", "local demo = false"))
        feeds = json.loads((folder / "dashboard.example.json").read_text())
        assert feeds.keys() == responses.keys()
        for key, feed in feeds.items():
            assert feed["url"].startswith("https://")
            feed.pop("token", None)
            feed["url"] = f"http://127.0.0.1:{server.server_port}/{key}"
        (config / "dashboard.json").write_text(json.dumps(feeds))
        env = dict(os.environ, CROSSPOINT_SIM_SD=str(sd), SDL_VIDEODRIVER="offscreen",
                   LIBGL_ALWAYS_SOFTWARE="1", CROSSPOINT_SIM_SCREEN_TEXT="1",
                   CROSSPOINT_SIM_INPUT_SCRIPT="1300:POWER:1200;5400:POWER:500;7300:QUIT",
                   CROSSPOINT_SIM_INPUT_SCRIPT_AFTER_WAKE="1000:QUIT")
        if shots and demo:
            env["CROSSPOINT_SIM_SCREENSHOTS"] = f"4300:{shots.resolve()}/{name}.bmp"
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        try:
            sim = subprocess.run([str(program.resolve())], cwd=root, env=env, stdout=subprocess.PIPE,
                                 stderr=subprocess.STDOUT, text=True, errors="replace", timeout=20)
        finally:
            server.shutdown()
            thread.join()
        print(name, "demo" if demo else "mock feeds", flush=True)
        for line in sim.stdout.splitlines():
            if "[DASH]" in line or "SCREEN:" in line or "screenshot" in line:
                print(line, flush=True)
        assert sim.returncode == 0 and "Stopped wake=1" in sim.stdout, sim.stdout[-1000:]
        assert calls == ([] if demo else list(feeds)), calls
        assert "Refresh ok=1" in sim.stdout
        assert ("DEMO" in sim.stdout) == demo
        assert ("Data unavailable" in sim.stdout) == (not demo and name != "home")
        for expected in sample if demo else live:
            assert expected in sim.stdout, expected


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("program", type=Path)
    parser.add_argument("--shots", type=Path)
    args = parser.parse_args()
    if args.shots:
        args.shots.mkdir(parents=True, exist_ok=True)
    for demo in (True, False):
        for name in CASES:
            check(args.program, name, demo, args.shots)
    print("All dashboard examples passed")
