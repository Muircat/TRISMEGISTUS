"""
The swing forecast model: how much will a stock move over the next 20 trading days?

It forecasts the SIZE of daily moves (volatility), never the direction.

1. A ridge regression makes a baseline forecast from the recent volatility of
   the stock and the market (the "HAR" idea, a standard approach).
2. Two boosted-tree models learn what the baseline gets wrong, using 23 extra
   signals. Their average correction is added to the baseline.
"""
import sys
import warnings
from pathlib import Path

import numpy as np
import pandas as pd
from sklearn.ensemble import HistGradientBoostingRegressor
from sklearn.linear_model import Ridge

# Inside the .exe, PyInstaller unpacks bundled files to sys._MEIPASS.
ASSETS = Path(getattr(sys, "_MEIPASS", Path(__file__).parent)) / "assets"

HORIZON = 20      # trading days ahead
STEP = 5          # one training example per stock every 5 days
WARMUP = 530      # days of history needed before the first forecast
FLOOR = 0.002     # keeps the logarithm sensible when a price barely moves
QUARTERS = (63, 126, 189, 252)   # the same point 1-4 quarters earlier

# Middle 80% of forecast errors (log scale), from the 2011-2022 test.
ERR_LOW, ERR_HIGH = -0.3569, 0.3569


def log_vol(mean_square):
    return np.log(np.sqrt(np.maximum(mean_square, 0)) + FLOOR)


def roll(x, window):
    return pd.Series(x).rolling(window).mean().values


def make_features(price, market, days=None):
    """Signals known at the close of each day in `days`. No future data is used."""
    p = np.log(np.asarray(price, float))
    m = np.diff(np.log(np.asarray(market, float)), prepend=np.nan)
    m[0] = 0
    r = np.diff(p, prepend=p[0])
    r2, m2 = r * r, m * m
    if days is None:
        days = np.arange(WARMUP, len(p), STEP)
    t = np.asarray(days)

    # Baseline: recent volatility of the stock and of the market
    base = [log_vol(roll(r2, w))[t] for w in (5, 20, 60, 250)]
    base += [log_vol(roll(m2, w))[t] for w in (5, 20, 60)]

    size60 = np.maximum(np.sqrt(roll(r2, 60)), 1e-3)
    biggest = pd.Series(np.abs(r)).rolling(20).max().values / size60
    extra = []
    # Volatility that gives the most recent days extra weight
    extra += [log_vol(pd.Series(r2).ewm(halflife=h).mean().values)[t] for h in (3, 10, 40)]
    # Average absolute move (less sensitive to single shocks)
    extra += [np.log(roll(np.abs(r), w) + FLOOR)[t] for w in (5, 20, 60)]
    # Are falls bigger than rises? Stock, then market
    extra += [(log_vol(roll(np.where(r < 0, r2, 0) * 2, w)) - log_vol(roll(r2, w)))[t] for w in (5, 20, 60)]
    extra += [(log_vol(roll(np.where(m < 0, m2, 0) * 2, w)) - log_vol(roll(m2, w)))[t] for w in (5, 20)]
    # Recent trend, measured in units of the stock's own volatility
    extra += [(p[t] - p[t - w]) / size60[t] / np.sqrt(w) for w in (5, 20, 60)]
    # Biggest one-day move in the last month
    extra += [np.log(biggest[t] + 0.1)]
    # Long-run normal levels
    extra += [log_vol(roll(r2, 500))[t], log_vol(roll(m2, 250))[t]]
    # Quarterly echo: what happened at this point in earlier quarters
    month = log_vol(roll(r2, 20))
    year = log_vol(roll(r2, 250))[t]
    echoes = [month[t - q + 20] for q in QUARTERS]
    extra += [e - year for e in echoes]
    extra += [np.mean(echoes, axis=0) - year]
    max20 = pd.Series(np.abs(r)).rolling(20).max().values
    extra += [np.mean([np.log(max20[t - q + 20] / size60[t] + 0.1) for q in QUARTERS], axis=0)]

    clean = lambda cols: np.clip(np.nan_to_num(np.column_stack(cols)), -9, 9)
    return clean(base), clean(base + extra), t


def make_target(price, t):
    """What actually happened over the following 20 days (blank if unknown)."""
    p = np.log(np.asarray(price, float))
    r = np.diff(p, prepend=p[0])
    ahead = roll(r * r, HORIZON)
    y = np.full(len(t), np.nan)
    known = t + HORIZON < len(p)
    y[known] = log_vol(ahead[t[known] + HORIZON])
    return y


class SwingModel:
    def fit(self, base, full, y):
        self.ridge = Ridge(alpha=1).fit(base, y)
        missed = y - self.ridge.predict(base)
        self.mean, self.sd = full.mean(0), full.std(0) + 1e-9
        z = (full - self.mean) / self.sd
        self.trees = [
            HistGradientBoostingRegressor(
                max_iter=150, learning_rate=0.03, max_leaf_nodes=12,
                min_samples_leaf=200, l2_regularization=20, max_features=0.3,
                random_state=seed).fit(z, missed)
            for seed in (0, 1)]
        return self

    def predict(self, base, full):
        z = (full - self.mean) / self.sd
        return self.ridge.predict(base) + np.mean([m.predict(z) for m in self.trees], axis=0)


def training_data():
    """20 large US companies and the S&P 500, daily, 1990-2022."""
    load = lambda name: pd.read_csv(ASSETS / name, index_col=0, parse_dates=True)
    prices = load("prices.csv.gz")
    index = load("index.csv.gz").iloc[:, 0].reindex(prices.index)
    rows = []
    for name in prices.columns:
        base, full, t = make_features(prices[name], index)
        rows.append(dict(name=name, base=base, full=full, y=make_target(prices[name], t),
                         day=prices.index.values[t],
                         end=prices.index.values[np.minimum(t + HORIZON, len(prices) - 1)]))
    return prices, index, rows


def train(rows, before=None):
    """Fit using only examples whose outcome was already known on `before`."""
    keep = [~np.isnan(r["y"]) & (True if before is None else r["end"] < before) for r in rows]
    pick = lambda key: np.concatenate([r[key][k] for r, k in zip(rows, keep)])
    return SwingModel().fit(pick("base"), pick("full"), pick("y"))


def forecast(model, price, market):
    base, full, _ = make_features(price, market, days=[len(price) - 1])
    guess = model.predict(base, full)[0]
    daily = lambda v: max(np.exp(v) - FLOOR, 0)
    r = np.diff(np.log(np.asarray(price, float)))[-HORIZON:]
    return dict(daily=daily(guess), low=daily(guess + ERR_LOW), high=daily(guess + ERR_HIGH),
                last_month=float(np.sqrt(np.mean(r ** 2))))


def recent_moves(price, days=250):
    """Typical daily move over each 20-day window, for the chart."""
    r = np.diff(np.log(np.asarray(price, float)))
    return np.sqrt(roll(r * r, HORIZON))[-days:]


def example(name="AAPL"):
    """Forecast a month that has already happened, using only data before it."""
    prices, index, rows = training_data()
    cut = len(prices) - HORIZON - 1
    model = train(rows, before=prices.index.values[cut])
    p = prices[name]
    f = forecast(model, p.iloc[:cut + 1], index.iloc[:cut + 1])
    actual = float(np.sqrt(np.mean(np.diff(np.log(p.values))[-HORIZON:] ** 2)))
    note = f"Example: Apple on {prices.index[cut]:%d %B %Y}, using only data up to that day."
    return f, recent_moves(p.iloc[:cut + 1]), note, [], actual


PRICE_NAMES = ("price", "adj close", "adj_close", "adjusted close", "adjclose", "close", "close/last")


def _table(path):
    d = pd.read_csv(path, thousands=",")
    d.columns = [str(c).strip().lower() for c in d.columns]
    if "date" not in d.columns:
        raise ValueError(f"{Path(path).name} needs a 'date' column.")
    # Try month-first and day-first dates and keep whichever reads more rows.
    with warnings.catch_warnings():
        warnings.simplefilter("ignore")
        tries = [pd.to_datetime(d["date"], errors="coerce", utc=True, dayfirst=f) for f in (False, True)]
    d["date"] = min(tries, key=lambda t: t.isna().sum()).dt.tz_localize(None).dt.normalize()
    return d


def _numbers(col):
    return pd.to_numeric(col.astype(str).str.replace(r"[$,\s]", "", regex=True), errors="coerce")


def _price(d, path):
    for name in PRICE_NAMES:
        if name in d.columns:
            return _numbers(d[name])
    raise ValueError(f"{Path(path).name} needs a 'price', 'adj close' or 'close' column.")


def read_prices(stock_path, market_path=None):
    """One file with date, price, market - or a stock file and a market file."""
    d = _table(stock_path)
    out = pd.DataFrame({"date": d["date"], "price": _price(d, stock_path)})
    if market_path:
        m = _table(market_path)
        m = pd.DataFrame({"date": m["date"], "market": _price(m, market_path)}).dropna().drop_duplicates("date")
        out = out.merge(m, on="date", how="inner")
    elif "market" in d.columns:
        out["market"] = _numbers(d["market"])
    else:
        raise ValueError("This file has no 'market' column. Choose a market file too, such as the S&P 500.")
    out = out.dropna().sort_values("date").drop_duplicates("date").reset_index(drop=True)
    if (out[["price", "market"]] <= 0).any().any():
        raise ValueError("Prices must all be above zero.")
    if len(out) <= WARMUP:
        raise ValueError(f"Need at least {WARMUP + 1} daily rows (just over two years); found {len(out)}.")
    return out


def warnings_for(d):
    notes = []
    if np.abs(np.diff(np.log(d["price"]))).max() > 0.5:
        notes.append("One day moved by more than 50%. Check the prices are adjusted for splits.")
    if d["date"].diff().dt.days.median() > 2:
        notes.append("These don't look like daily prices, so the forecast won't be reliable.")
    return notes


def load_model():
    import joblib
    return joblib.load(ASSETS / "model.joblib")


def run_test(progress=lambda text: None):
    """Refit every year on the past only, then score the following year."""
    _, _, rows = training_data()
    err = {"last_month": [], "standard": [], "model": []}
    for year in range(2011, 2023):
        progress(f"Testing {year}...")
        a, b = np.datetime64(f"{year}-01-01"), np.datetime64(f"{year + 1}-01-01")
        model = train(rows, before=a)
        for r in rows:
            k = (r["day"] >= a) & (r["day"] < b) & ~np.isnan(r["y"])
            if k.any():
                y = r["y"][k]
                err["last_month"].append(y - r["base"][k][:, 1])
                err["standard"].append(y - model.ridge.predict(r["base"][k]))
                err["model"].append(y - model.predict(r["base"][k], r["full"][k]))
    return {k: float(np.mean(np.concatenate(v) ** 2)) for k, v in err.items()}
