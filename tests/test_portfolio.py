import sys
from pathlib import Path

import numpy as np
import pytest

sys.path.insert(0, str(Path(__file__).parents[1]))
import portfolio as pf
import swing_model as sm


@pytest.fixture(scope="module")
def table():
    return pf.example_table()


@pytest.fixture(scope="module")
def result(table):
    return pf.analyse(sm.load_model(), table)


def test_shares_add_up(result):
    t, daily = pf.split_risk(result, {n: 1000 for n in result["forecasts"].index})
    assert t[["money", "risk", "even"]].sum().values == pytest.approx([1, 1, 1])
    assert 0 < daily < t["daily"].max()


def test_one_holding_is_all_the_risk(result):
    t, daily = pf.split_risk(result, {"KO": 500})
    assert t.risk["KO"] == pytest.approx(1)
    assert daily == pytest.approx(t.daily["KO"])


def test_needs_an_amount(result):
    with pytest.raises(ValueError, match="amount"):
        pf.split_risk(result, {})


def test_file_matches_example_and_reports_gaps(tmp_path, table, result):
    d = table.tail(900).copy()
    d["NEWCO"] = np.where(np.arange(len(d)) > 700, 10.0, np.nan)
    d["GONE"] = np.where(np.arange(len(d)) < 800, 10.0 + np.arange(len(d)) % 3, np.nan)
    d.index.name = "date"
    d.to_csv(tmp_path / "p.csv")
    r = pf.analyse(sm.load_model(), pf.read_table(tmp_path / "p.csv"))
    assert list(r["forecasts"].index) == list(result["forecasts"].index)
    assert len(r["skipped"]) == 2
    assert r["forecasts"]["daily"].values.astype(float) == pytest.approx(
        result["forecasts"]["daily"].values.astype(float), rel=0.02)
