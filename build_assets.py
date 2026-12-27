"""Copy the training prices out of skfolio and train the model that ships in the app."""
import shutil
from pathlib import Path

import joblib
import skfolio.datasets

import swing_model

if __name__ == "__main__":
    out = Path(__file__).parent / "assets"
    out.mkdir(exist_ok=True)
    data = Path(skfolio.datasets.__file__).parent / "data"
    shutil.copy(data / "sp500_dataset.csv.gz", out / "prices.csv.gz")
    shutil.copy(data / "sp500_index.csv.gz", out / "index.csv.gz")
    _, _, rows = swing_model.training_data()
    joblib.dump(swing_model.train(rows), out / "model.joblib", compress=3)
    print("Built", [p.name for p in sorted(out.iterdir())])
