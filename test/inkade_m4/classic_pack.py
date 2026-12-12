"""Drive the shipped cartridges through the actual Classic simulator launcher."""

from pathlib import Path
import json
import os
import shutil
import subprocess
import sys
import tempfile

program = Path(sys.argv[1]).resolve()
pack = Path(__file__).resolve().parents[2] / "cartridges/m4/apps"


def run(sd, actions):
    steps = ["0:WAIT:Entering activity: Home"]
    delay = 500
    for action in actions:
        steps.append(f"{delay}:{action}")
        delay = 350 if action.startswith("WAIT:") else delay + 300
    steps.append("500:QUIT" if actions[-1].startswith("WAIT:") else f"{delay + 500}:QUIT")
    env = dict(os.environ, SDL_VIDEODRIVER="dummy", CROSSPOINT_SIM_SD=str(sd),
               CROSSPOINT_SIM_HTTP_ROUTES=str(sd.parent / "routes.json"),
               CROSSPOINT_SIM_SCREEN_TEXT="1", CROSSPOINT_SIM_WAIT_TIMEOUT_MS="5000",
               CROSSPOINT_SIM_INPUT_SCRIPT=";".join(steps))
    try:
        result = subprocess.run([program], env=env, cwd=sd.parent, stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT, text=True, errors="replace", timeout=17)
    except subprocess.TimeoutExpired as error:
        print(error.output.decode(errors="replace")[-3000:])
        raise SystemExit("Timed out waiting for simulator input")
    if result.returncode or "[APPHOST]" in result.stdout:
        print(result.stdout[-3400:])
        raise SystemExit("Simulator failure")
    return result.stdout


with tempfile.TemporaryDirectory(prefix="inkade-m4-") as temp:
    sd = Path(temp) / "sd"
    shutil.copytree(pack, sd / "apps")
    route = {"url": "https://api.open-meteo.com/v1/forecast?latitude=40.71&longitude=-74.01&*",
             "method": "GET", "body": {"current": {"time": "2026-01-01T10:00",
                                                   "temperature_2m": -3.4, "wind_speed_10m": 9}}}
    (sd.parent / "routes.json").write_text(json.dumps({"unmatched": "fail", "routes": [route]}))
    tests = [
        ("Flashcards ready", ["ENTER", "RIGHT", "WAIT:Review graded"]),
        ("Fold ready", ["RIGHT", "DOWN", "ENTER"]),
        ("Mine Atlas ready", ["RIGHT", "ENTER", "DOWN"]),
        ("Quick-Jot ready", ["ENTER", "ENTER",
                             "UP", "UP", "LEFT", "ENTER", "RIGHT",
                             "ENTER", "WAIT:Markdown exported"]),
        ("Sudoku ready", ["ENTER", "LEFT", "LEFT", "ENTER", "WAIT:Hint placed"]),
        ("Weather Desk ready", ["RIGHT", "ENTER", "WAIT:Weather unavailable"]),
    ]
    for index, (ready, actions) in enumerate(tests):
        run(sd, ["DOWN", "DOWN", "ENTER", "WAIT:Entering activity: AppLauncher"] +
            ["DOWN"] * index + ["ENTER", "WAIT:" + ready] + actions +
            ["BACK", "WAIT:Entering activity: AppLauncher"])
        print("PASS:", ready)
    run(sd, ["DOWN", "DOWN", "ENTER", "WAIT:Entering activity: AppLauncher",
             "DOWN", "DOWN", "DOWN", "ENTER", "WAIT:Quick-Jot ready", "ENTER", "BACK:1750",
             "WAIT:SCREEN:.*Resume App", "ENTER", "BACK", "WAIT:Entering activity: AppLauncher"])
    print("PASS: held Back inside the keyboard")
    notes = list((sd / "notes").glob("*.md"))
    assert len(notes) == 1 and notes[0].read_text() == "# Quick-Jot\n\nq\n"
    print("PASS: Markdown export")
    reviews = sd / ".crosspoint/appdata/com.inkade.cards/kv.json"
    assert '"reviews"' in reviews.read_text()
    print("PASS: review persistence")
    (sd / ".crosspoint/wifi.json").write_text(json.dumps({"credentials": [{"ssid": "Test", "password": ""}]}))
    run(sd, ["DOWN", "DOWN", "ENTER", "WAIT:Entering activity: AppLauncher"] +
        ["DOWN"] * 5 + ["ENTER", "WAIT:Weather Desk ready", "ENTER", "WAIT:Weather received",
                        "BACK", "WAIT:Entering activity: AppLauncher"])
    print("PASS: simulated weather response")
    run(sd, ["ENTER", "WAIT:Entering activity: FileBrowser", "DOWN", "ENTER",
             "WAIT:SCREEN:.*Inkade-.*md", "ENTER", "WAIT:SCREEN:.* q .*Quick-Jot.*1/1"])
    print("PASS: native Markdown reader")
