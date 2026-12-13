"""Run the X4 Classic simulator against two local dashboard feeds."""

import argparse
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import threading


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("program", type=Path)
    parser.add_argument("--quick", action="store_true")
    args = parser.parse_args()
    calls = []

    class Feeds(BaseHTTPRequestHandler):
        def do_GET(self):
            calls.append(self.path)
            if self.path == "/temperature":
                fixture = {"state": "21.5"}
            elif self.path == "/quote":
                fixture = {"prices": [{"last": 130 if len(calls) < 6 else 131}]}
            else:
                self.send_error(404)
                return
            body = json.dumps(fixture).encode()
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

    with tempfile.TemporaryDirectory() as tmp, HTTPServer(("127.0.0.1", 0), Feeds) as server:
        host = f"http://127.0.0.1:{server.server_port}"
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        root = Path(tmp)
        sd = root / "fs_"
        config = sd / ".crosspoint"
        config.mkdir(parents=True)
        shutil.copytree(Path(__file__).resolve().parents[1] / "dashboard", sd / "dashboard")
        if not args.quick:
            # Isolate feed changes from minute boundaries on the simulator clock.
            script_file = sd / "dashboard/main.lua"
            script_file.write_text(script_file.read_text().replace("function on_dashboard(ctx)",
                                                                   "function on_dashboard(ctx) ctx.time = nil"))
        (config / "settings.json").write_text(json.dumps({
            "sleepScreen": 9, "dashboardEnabled": 1, "dashboardInterval": 0,
            "sleepMessage": "Battery sleep",
        }))
        # A broken optional CA must not disable independent HTTP feeds.
        (config / "dashboard.pem").write_text("")
        (config / "dashboard.json").write_text(json.dumps({
            "temperature": {"url": host + "/temperature", "path": "state"},
            "quote": {"url": host + "/quote", "path": "prices.0.last"},
        }))
        wake = 5500 if args.quick else 69000
        script = f"1300:POWER:1200;{wake}:POWER:500;{wake+1800}:QUIT"
        env = dict(os.environ, CROSSPOINT_SIM_SD=str(sd), SDL_VIDEODRIVER="offscreen",
                   LIBGL_ALWAYS_SOFTWARE="1", CROSSPOINT_SIM_SCREEN_TEXT="1",
                   CROSSPOINT_SIM_INPUT_SCRIPT=script, CROSSPOINT_SIM_INPUT_SCRIPT_AFTER_WAKE="1000:QUIT")
        try:
            sim = subprocess.run([str(args.program.resolve())], cwd=root, env=env, stdout=subprocess.PIPE,
                                 stderr=subprocess.STDOUT, text=True, errors="replace", timeout=wake/1000 + 12)
        finally:
            server.shutdown()
            thread.join()
        for line in sim.stdout.splitlines():
            if "[DASH]" in line or "SCREEN:" in line or "error" in line.lower():
                print(line[:240])
        assert sim.returncode == 0, sim.stdout[-1500:]
        assert "21.5 C" in sim.stdout and "WATCHLIST | 130" in sim.stdout
        assert "Stopped wake=1" in sim.stdout
        assert calls == ["/temperature", "/quote"] * (1 if args.quick else 3), calls
        if not args.quick:
            assert sim.stdout.count("Refresh ok=1 missing=0 changed=1") == 2
            assert "Refresh ok=1 missing=0 changed=0" in sim.stdout and "WATCHLIST | 131" in sim.stdout
        print("Powered dashboard simulator checks passed")


if __name__ == "__main__":
    main()
