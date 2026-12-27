import sys
from pathlib import Path

import numpy as np
import pandas as pd
import pytest

sys.path.insert(0, str(Path(__file__).parents[1]))
import swing_model as sm


@pytest.fixture(scope="module")
def data():
    return sm.training_data()


def write(path, data, name="KO", fmt="%Y-%m-%d", market=True, column="price"):
    prices, index, _ = data
    d = pd.DataFrame({"date": prices.index.strftime(fmt), column: prices[name].values})
    if market:
        d["market"] = index.values
    d.tail(900).to_csv(path, index=False)
    return path


def test_accuracy_matches_published_result():
    e = sm.run_test()
    assert e["model"] == pytest.approx(0.0902, abs=0.0005)
    assert e["standard"] == pytest.approx(0.0983, abs=0.0005)
    assert e["last_month"] == pytest.approx(0.1383, abs=0.0005)


def test_example_matches_published_result():
    f, _, _, _, actual = sm.example()
    assert f["daily"] == pytest.approx(0.0195, abs=0.0003)
    assert actual == pytest.approx(0.0212, abs=0.0001)


def test_features_ignore_the_future(data):
    prices, index, _ = data
    p, m = prices["KO"].values[:900].copy(), index.values[:900].copy()
    before = sm.make_features(p, m, days=[700])[1]
    p[701:] *= 3
    m[701:] *= 2
    assert np.array_equal(before, sm.make_features(p, m, days=[700])[1])


def test_file_formats_agree(tmp_path, data):
    a = sm.read_prices(write(tmp_path / "a.csv", data))
    uk = sm.read_prices(write(tmp_path / "b.csv", data, fmt="%d/%m/%Y"))
    prices, index, _ = data
    stock = write(tmp_path / "c.csv", data, market=False, column="Adj Close")
    pd.DataFrame({"Date": prices.index, "Close": index.values}).to_csv(tmp_path / "m.csv", index=False)
    two = sm.read_prices(stock, tmp_path / "m.csv")
    for other in (uk, two):
        pd.testing.assert_frame_equal(a, other, check_dtype=False)
    model = sm.load_model()
    f = sm.forecast(model, a["price"], a["market"])
    assert 0 < f["low"] < f["daily"] < f["high"] < 0.2


def test_clear_errors(tmp_path, data):
    with pytest.raises(ValueError, match="market"):
        sm.read_prices(write(tmp_path / "a.csv", data, market=False))
    d = pd.read_csv(write(tmp_path / "b.csv", data)).tail(99)
    d.to_csv(tmp_path / "b.csv", index=False)
    with pytest.raises(ValueError, match="found 99"):
        sm.read_prices(tmp_path / "b.csv")
