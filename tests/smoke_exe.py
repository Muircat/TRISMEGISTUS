"""Open the built .exe, run a forecast through its real window, and take a screenshot."""
import json
import subprocess
import sys
import time
from pathlib import Path

import pandas as pd
from PIL import ImageGrab

root = Path(__file__).parents[1]
dist, out, csv = root / "dist", root / "dist" / "smoke.json", root / "dist" / "smoke.csv"
prices = pd.read_csv(root / "assets" / "prices.csv.gz", index_col=0)
index = pd.read_csv(root / "assets" / "index.csv.gz", index_col=0).iloc[:, 0]
pd.DataFrame({"date": prices.index, "price": prices["KO"].values, "market": index.values}).tail(900).to_csv(csv, index=False)

start = time.time()
app = subprocess.Popen([str(dist / "SwingForecast.exe"), "--smoke", str(out), str(csv)])
while not out.exists() and time.time() - start < 240 and app.poll() is None:
    time.sleep(0.5)
print(f"Result after {time.time() - start:.0f}s")
time.sleep(2)  # the window stays open for 6 seconds after the last step
ImageGrab.grab().save(dist / "screenshot.png")
while app.poll() is None and time.time() - start < 300:
    time.sleep(1)
if app.poll() is None:
    app.kill()
    sys.exit("The app did not close.")
steps = json.loads(out.read_text(encoding="utf-8"))
print(json.dumps(steps, indent=1))
assert steps[0]["headline"] == "1.95% a day", steps[0]
assert steps[1]["headline"].endswith("% a day"), steps[1]
assert len(steps[2]["rows"]) == 6, steps[2]
assert len(steps[3]["rows"]) == 10, steps[3]
assert "# Momentum ranking report" in (dist / "example-report.md").read_text(encoding="utf-8")
