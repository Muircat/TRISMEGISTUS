"""
Portfolio risk: which holdings are carrying the risk?

This describes risk. It does not say what to buy or sell: a separate, larger model
built to pick winning companies showed no skill at it when tested on 2011-2022.
"""
import numpy as np
import pandas as pd

import swing_model as sm

RESERVED = {"date", "market"}
MAX_GAP_DAYS = 7


def read_table(path):
    """One CSV: date, market, then one column of prices per company."""
    d = sm._table(path)
    raw = pd.read_csv(path, nrows=0).columns
    names = {str(c).strip().lower(): str(c).strip() for c in raw}
    if "market" not in d.columns:
        raise ValueError("This file needs a 'market' column, such as the S&P 500, as well as 'date'.")
    companies = [c for c in d.columns if c not in RESERVED]
    if len(companies) < 2:
        raise ValueError("Include at least two companies, one column of prices each.")
    out = pd.DataFrame({names[c]: sm._numbers(d[c]) for c in ["market"] + companies})
    out.columns = ["market"] + [names[c] for c in companies]
    out.index = pd.DatetimeIndex(d["date"])
    out = out[out.index.notna()].sort_index()
    out = out[~out.index.duplicated()]
    return out.where(out > 0).dropna(subset=["market"])


def example_table():
    prices, index, _ = sm.training_data()
    out = prices[["AAPL", "AMD", "JNJ", "JPM", "KO", "XOM"]].copy()
    out.insert(0, "market", index)
    return out


def analyse(model, table):
    """Forecast every company, and how they have moved together over the past year."""
    rows, skipped = {}, []
    for name in table.columns.drop("market"):
        d = table[["market", name]].dropna()
        if len(d) <= sm.WARMUP:
            skipped.append(f"{name}: needs {sm.WARMUP + 1} daily prices, has {len(d)}")
        elif (table.index[-1] - d.index[-1]).days > MAX_GAP_DAYS:
            skipped.append(f"{name}: prices stop on {d.index[-1]:%d %b %Y}")
        else:
            rows[name] = sm.forecast(model, d[name], d["market"])
    if len(rows) < 2:
        raise ValueError("Fewer than two companies have enough history.\n" + "\n".join(skipped))
    moves = np.log(table[list(rows)]).diff().iloc[-250:]
    together = moves.corr(min_periods=100).fillna(0).to_numpy(copy=True)
    np.fill_diagonal(together, 1)
    return dict(forecasts=pd.DataFrame(rows).T, together=together, skipped=skipped, date=table.index[-1])


def split_risk(result, amounts):
    """Each holding's share of the money and of the portfolio's forecast risk."""
    f = result["forecasts"]
    money = np.array([max(float(amounts.get(n, 0)), 0) for n in f.index])
    if money.sum() <= 0:
        raise ValueError("Enter an amount for at least one company.")
    weight = money / money.sum()
    swing = weight * f["daily"].values.astype(float)
    pull = result["together"] @ swing
    daily = float(np.sqrt(max(swing @ pull, 1e-18)))
    even = 1 / np.maximum(f["daily"].values.astype(float), 1e-4)
    table = pd.DataFrame({"amount": money, "money": weight, "daily": f["daily"], "low": f["low"], "high": f["high"],
                          "risk": swing * pull / daily ** 2, "even": even / even.sum()}, index=f.index)
    return table, daily
