import sys
from pathlib import Path

import numpy as np
import pytest

sys.path.insert(0, str(Path(__file__).parents[1]))
import momentum as mo


@pytest.fixture(scope="module")
def prices():
    return mo.example_table().iloc[-1500:]


@pytest.fixture(scope="module")
def models():
    return mo.load_models()


@pytest.fixture(scope="module")
def result(models, prices):
    return mo.analyse(models, prices, "test")


def test_ranking(result):
    t = result["table"]
    assert len(t) == 10 and list(t["rank"]) == list(range(1, 11))
    assert t["final"].is_monotonic_decreasing
    assert (t["low"] < t["middle"]).all() and (t["middle"] < t["high"]).all()


def test_signals_ignore_the_future(prices):
    changed = prices.copy()
    changed.iloc[-21:] *= 3
    a, b = mo.build(prices), mo.build(changed)
    assert a["ts"][-2] == len(prices) - 22
    np.testing.assert_allclose(a["raw"][-2], b["raw"][-2], rtol=1e-9, atol=1e-12)
    np.testing.assert_array_equal(mo.ranked(a["raw"][-2], a["live"][-2]), mo.ranked(b["raw"][-2], b["live"][-2]))
    np.testing.assert_allclose(mo.conditions(a)[-2], mo.conditions(b)[-2], atol=1e-9)


def test_report_has_every_company_and_the_test_results(result):
    text = mo.markdown(result)
    for name in result["companies"]:
        assert name in text
    for name in result["table"].index:
        assert f". {name}\n" in text
    assert "did not reliably beat" in text
    assert all(row[0] in text for row in mo.TESTS)
    assert all(text.count(f"| {n} |") >= len(result["table"]) for n in result["data"]["names"])


def test_left_out_companies_are_explained(models, prices):
    p = prices.copy()
    p.iloc[:-100, 0] = np.nan
    p.iloc[-60:, 1] = np.nan
    r = mo.analyse(models, p)
    assert {c for c, _ in r["skipped"]} == set(p.columns[:2])


def test_too_few_companies(models, prices):
    with pytest.raises(ValueError, match="at least 10"):
        mo.analyse(models, prices.iloc[:, :5])


def test_reads_csv(tmp_path, prices):
    prices.rename_axis("Date").to_csv(tmp_path / "p.csv")
    back = mo.read_table(tmp_path / "p.csv")
    assert list(back.columns) == list(prices.columns)
    np.testing.assert_allclose(back.values, prices.values)
