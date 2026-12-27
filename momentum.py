"""
Momentum ranking: of last year's best performers, which look most like past winners that kept going?

Five models score each winner, using 48 price signals and 6 market conditions:
  1. LambdaMART            learning-to-rank trees
  2. Gradient boosting     trees predicting each company's place in the ranking
  3. Extra trees           a randomised forest
  4. Winner specialist     boosting trained only on past winners
  5. Attention network     a small transformer that compares the winners with one another
Their average is blended half-and-half with plain 12-month momentum.

IMPORTANT: in the final tests this did not reliably beat holding every company equally.
See TESTS below. It is a research tool, not a list of things to buy.
"""
import sys
import warnings
from datetime import datetime
from pathlib import Path

import numpy as np
import pandas as pd
from scipy.special import erf

import portfolio as pf
import swing_model as sm

MODELS = Path(getattr(sys, "_MEIPASS", Path(__file__).parent)) / "models" / "momentum"
MONTH, YEAR, AHEAD = 21, 252, 126
NEED = YEAR + MONTH + 32          # daily rows needed per company
FEWEST = 10                       # companies needed for a ranking to mean anything
LABELS = {"lambdamart": "LambdaMART", "boost": "Gradient boosting", "trees": "Extra trees",
          "winner specialist": "Winner specialist", "attention": "Attention network"}

# Final tests, each run once after the design was fixed on 1990-1999. Yearly figures, in percent.
# (test, picks, holding all, picks minus all, low, high) - low/high is the 95% range.
TESTS = [
    ("S&P 500 members at the time, 2000-2015", 10, 12.9, -3.9, -13.4, 7.6),
    ("S&P 500 members, 2015-2016, including companies that later vanished", 10, 4.1, -0.2, -4.5, 4.3),
    ("1,000 most-traded US companies, 2015-2016, including ones that vanished", 10, 0.9, -22.1, -44.5, -5.3),
    ("S&P 500 members, 2016-2017", 10, 16.1, 8.6, 2.1, 12.6),
    ("UK companies, 2003-2015 (today's survivors)", 5, 15.4, 4.3, -3.0, 12.1),
    ("Euro-area companies, 2003-2015 (today's survivors)", 5, 13.7, 0.7, -3.1, 5.2),
    ("Hong Kong companies, 2003-2015 (today's survivors)", 5, 22.8, 11.3, 2.1, 25.8),
]
# From the 2000-2015 test: 186 monthly lists of 10 picks, each followed for six months.
HIT, ROSE = 0.45, 0.57
HIT_MARKET_UP, HIT_MARKET_DOWN = 0.47, 0.33
RANGE_LOW, RANGE_MID, RANGE_HIGH = -1.266, 0.140, 1.196    # six-month return / expected spread


def roll(x, w, least=None):
    return pd.DataFrame(x).rolling(w, min_periods=least or int(w * .9))


def quiet(f):
    def g(*a, **k):
        with warnings.catch_warnings(), np.errstate(all="ignore"):
            warnings.simplefilter("ignore")
            return f(*a, **k)
    return g


@quiet
def build(prices, sector=None):
    """Signals for every company at 21-day steps, ending on the last day. Nothing looks ahead."""
    lp = np.log(prices.ffill(limit=5)).values.astype(float)
    T, N = lp.shape
    r = np.diff(lp, axis=0, prepend=lp[:1] * np.nan)
    r = np.where(np.isfinite(r), r, np.nan)
    count = np.isfinite(r).sum(1)
    average = np.where(count > 0, np.nansum(np.expm1(r), 1) / np.maximum(count, 1), 0)
    mkt = np.log1p(np.clip(average, -.5, .5))
    cum = np.cumsum(mkt)
    ts = np.arange(T - 1, YEAR + MONTH + 30, -MONTH)[::-1]
    past = lambda k: np.where(ts[:, None] - k >= 0, lp[np.maximum(ts - k, 0)], np.nan)
    market = lambda k: np.where(ts - k >= 0, cum[np.maximum(ts - k, 0)], np.nan)[:, None]
    ret = lambda a, b=0: past(b) - past(a)
    now, F = past(0), {}

    momentum = ret(YEAR, MONTH)
    s12, s3, s1 = (roll(r, w).std().values[ts] for w in (YEAR, 63, 21))
    F["return 12-1m"], F["return 12m"], F["return 6m"] = momentum, ret(YEAR), ret(126)
    F["return 3m"], F["return 1m"], F["return 1w"] = ret(63), ret(MONTH), ret(5)
    F["return 12-7m"], F["return 6-1m"] = ret(YEAR, 126), ret(126, MONTH)
    F["return 24-12m"], F["return 36-12m"] = ret(2 * YEAR, YEAR), ret(3 * YEAR, YEAR)
    F["risk-adjusted 12-1m"] = momentum / s12
    F["risk-adjusted 6m"], F["risk-adjusted 3m"] = ret(126) / s3, ret(63) / s3
    F["acceleration"] = ret(126) - (past(126) - past(YEAR))
    F["nearness to 52w high"] = now - roll(lp, YEAR).max().values[ts]
    F["distance from 52w low"] = now - roll(lp, YEAR).min().values[ts]
    year = np.stack([lp[t - YEAR + 1:t + 1] for t in ts])
    F["days since 52w high"] = np.where(np.isfinite(year), year, -9e9)[:, ::-1].argmax(1).astype(float)
    ups = roll((r > 0).astype(float), YEAR).mean().values[ts]
    downs = roll((r < 0).astype(float), YEAR).mean().values[ts]
    F["steadiness (frog in pan)"] = np.sign(momentum) * (ups - downs)

    # Strip out what the whole market did
    m = np.where(np.isfinite(r), mkt[:, None], np.nan)
    cov = roll(r * m, YEAR).mean().values - roll(r, YEAR).mean().values * roll(m, YEAR).mean().values
    var = roll(m, YEAR).std().values ** 2
    beta = np.clip((cov / var)[ts], -1, 4)
    own = momentum - beta * (market(MONTH) - market(YEAR))
    own_vol = np.sqrt(np.maximum(s12 ** 2 - beta ** 2 * var[ts], 1e-7))
    F["beta"], F["market-adjusted momentum"], F["own volatility"] = beta, own, own_vol
    F["market-adjusted, per unit risk"] = own / own_vol
    F["market-adjusted 6m"] = (ret(126) - beta * (market(0) - market(126))) / own_vol
    F["volatility 12m"], F["volatility 3m vs 12m"], F["volatility 1m vs 3m"] = s12, s3 / s12, s1 / s3
    F["biggest day 1m"] = roll(r, 21).max().values[ts] / s12
    F["worst day 3m"] = roll(r, 63).min().values[ts] / s12
    falls = np.where(r < 0, r * r, np.where(np.isfinite(r), 0, np.nan))
    F["downside share"] = roll(falls, 126).mean().values[ts] / s12 ** 2
    F["skew 12m"] = roll(r, YEAR).skew().values[ts]

    # Straight-line trend: how steep and how straight
    for w, name in ((90, "90d"), (YEAR, "12m")):
        k = np.arange(w) - (w - 1) / 2
        window = np.stack([lp[t - w + 1:t + 1] for t in ts])
        slope = np.einsum("i,tin->tn", k, window) / (k @ k)
        F["trend slope " + name] = slope
        F["trend straightness " + name] = slope * np.sqrt((k ** 2).mean()) / np.maximum(window.std(1), 1e-9)
    P = pd.DataFrame(np.exp(lp))
    half = lambda a: np.log(.5) / np.log(1 - 1 / a)
    for a, c in ((8, 24), (16, 48), (32, 96)):
        q = (P.ewm(halflife=half(a)).mean() - P.ewm(halflife=half(c)).mean()) / P.rolling(63).std()
        F[f"MACD {a}/{c}"] = (q / q.rolling(YEAR, min_periods=120).std()).values[ts]
    F["price vs 200d average"] = (lp - np.log(roll(np.exp(lp), 200).mean().values))[ts]
    drop = lp - roll(lp, 126).max().values
    F["worst fall 6m"] = roll(drop, 126, 60).min().values[ts] / s12

    # The high and low lines: steepest line back to a past peak and to a past dip
    for w in (63, YEAR):
        d = np.arange(1, w + 1)
        S = (lp[ts[:, None] - d] - now[:, None]) / d[None, :, None]
        high, low = np.where(np.isfinite(S), S, -9e9), np.where(np.isfinite(S), S, 9e9)
        i, j = high.argmax(1), low.argmin(1)
        h = np.maximum(np.take_along_axis(high, i[:, None], 1)[:, 0], 0)
        l = np.maximum(-np.take_along_axis(low, j[:, None], 1)[:, 0], 0)
        F[f"tilt {w}d"] = (l - h) / np.maximum(l + h, 1e-12)
        F[f"memory {w}d"] = np.log((np.where(h > 0, i, w - 1) + 1) / (np.where(l > 0, j, w - 1) + 1))
    F["same month last years"] = np.nanmean([past(YEAR * q - MONTH) - past(YEAR * q) for q in (1, 2, 3)], 0)

    still = roll(np.where(np.isfinite(r), (r == 0) * 1., 1.), YEAR).mean().values[ts]
    live = np.isfinite(momentum) & np.isfinite(now) & np.isfinite(s12) & (still < .35)
    for name, src in (("6m", "return 6m"), ("12m", "return 12-1m")):
        strength = np.full(now.shape, np.nan)
        x = np.where(live, F[src], np.nan)
        for s in ([] if sector is None else np.unique(sector)):
            strength[:, sector == s] = np.nanmean(x[:, sector == s], 1, keepdims=True)
        F["sector strength " + name], F["vs own sector " + name] = strength, x - strength

    # Market conditions
    alive = np.where(live, momentum, np.nan)
    payoff = np.full(len(ts), np.nan)
    for q in range(6, len(ts)):
        before, since = alive[q - 6], now[q] - now[q - 6]
        ok = np.isfinite(before) & np.isfinite(since)
        if ok.sum() > 10:
            payoff[q] = since[ok & (before >= np.quantile(before[ok], .8))].mean() - since[ok].mean()
    C = {"market 12m": (market(0) - market(YEAR))[:, 0], "market 3m": (market(0) - market(63))[:, 0],
         "market volatility": pd.Series(mkt).rolling(63).std().values[ts],
         "share of stocks rising": np.nanmean(np.where(live, momentum > 0, np.nan), 1),
         "spread of returns": np.nanstd(alive, 1), "momentum payoff last 6m": payoff}
    raw = np.stack(list(F.values()), 2)
    raw[~live] = np.nan
    return dict(ts=ts, date=prices.index[ts], live=live, raw=raw, names=list(F), context=np.column_stack(list(C.values())),
                context_names=list(C), momentum=alive, volatility=s12, columns=list(prices.columns))


def ranked(values, live):
    """Each signal as a rank from -0.5 (lowest in the list) to +0.5 (highest). Missing is neutral."""
    out = np.zeros_like(values)
    if live.sum() > 2:
        out[live] = pd.DataFrame(values[live]).rank(pct=True).fillna(.5).values - .5
    return out


def conditions(D):
    """Market conditions measured against their own past only."""
    c = pd.DataFrame(D["context"])
    return np.clip(((c - c.expanding(24).mean()) / c.expanding(24).std()).fillna(0).values, -3, 3)


def winners(D, t, share):
    m, live = D["momentum"][t], D["live"][t]
    return live & (np.nan_to_num(m, nan=-9e9) >= np.nanquantile(m[live], 1 - share))


class Attention:
    """Runs the trained attention network with numpy, so the app needs no deep-learning library."""

    def __init__(self, weights):
        self.w = weights

    def __call__(self, x):
        w = self.w
        gelu = lambda v: v * (1 + erf(v / np.sqrt(2))) / 2
        line = lambda v, n: v @ w[n + ".weight"].T + w[n + ".bias"]

        def norm(v, n):
            s = (v - v.mean(-1, keepdims=True)) / np.sqrt(v.var(-1, keepdims=True) + 1e-5)
            return s * w[n + ".weight"] + w[n + ".bias"]
        h = gelu(line(x, "i"))
        z = norm(h, "l1")
        q, k, v = np.split(z @ w["a.in_proj_weight"].T + w["a.in_proj_bias"], 3, axis=-1)
        heads = lambda a: a.reshape(len(a), 4, -1).transpose(1, 0, 2)
        q, k, v = heads(q), heads(k), heads(v)
        s = q @ k.transpose(0, 2, 1) / np.sqrt(q.shape[-1])
        s = np.exp(s - s.max(-1, keepdims=True))
        mixed = ((s / s.sum(-1, keepdims=True)) @ v).transpose(1, 0, 2).reshape(len(x), -1)
        h = h + line(mixed, "a.out_proj")
        h = h + line(gelu(line(norm(h, "l2"), "ff.0")), "ff.3")
        return line(h, "o")[:, 0]


def load_models():
    import joblib
    import lightgbm
    M = {k: [lightgbm.Booster(model_str=p.read_text(encoding="utf-8")) for p in sorted(MODELS.glob(k.replace(" ", "_") + "_*.txt"))]
         for k in ("lambdamart", "boost", "winner specialist")}
    M["trees"] = [joblib.load(MODELS / "trees.joblib")]
    nets = np.load(MODELS / "attention.npz")
    M["attention"] = [Attention({k.split("|")[1]: nets[k] for k in nets.files if k.startswith(f"{i}|")}) for i in range(3)]
    return M


def standard(v):
    return (v - v.mean()) / (v.std() + 1e-9)


def score(M, D, t, share):
    """Score the winners at step t. Returns (index of winners, scores per model, reasons)."""
    w = winners(D, t, share)
    context = np.repeat(conditions(D)[t][None], w.sum(), 0)
    everyone = ranked(D["raw"][t], D["live"][t])[w]
    a = np.c_[everyone, context].astype(np.float32)
    b = np.c_[everyone, ranked(np.where(w[:, None], D["raw"][t], np.nan), w)[w], context].astype(np.float32)
    S = {k: standard(np.mean([m.predict(b if k == "winner specialist" else a) for m in M[k]], 0))
         for k in ("lambdamart", "boost", "trees", "winner specialist")}
    S["attention"] = standard(np.mean([standard(n(b)) for n in M["attention"]], 0))
    blend = np.mean(list(S.values()), 0)
    S["models"] = blend
    S["final"] = .5 * blend / (blend.std() + 1e-9) + .5 * standard(D["momentum"][t][w])
    reasons = sum(standard_reasons(np.mean([m.predict(a, pred_contrib=True) for m in M[k]], 0))
                  for k in ("lambdamart", "boost"))
    return np.where(w)[0], S, reasons


def standard_reasons(c):
    c = c[:, :-1]                       # the last column is the starting value
    return c / (c.sum(1).std() + 1e-9) / 2


def read_table(path):
    """CSV: date, then one column of prices per company. A 'market' column is allowed but not used here."""
    d = sm._table(path)
    names = [str(c).strip() for c in pd.read_csv(path, nrows=0).columns]
    out = pd.DataFrame({n: sm._numbers(d[n.lower()]).values for n in names if n.lower() not in pf.RESERVED})
    out.index = pd.DatetimeIndex(d["date"])
    out = out[out.index.notna()].sort_index()
    return out[~out.index.duplicated()].where(lambda x: x > 0).dropna(how="all")


def example_table():
    return sm.training_data()[0]


def analyse(M, prices, source="your file"):
    last, skipped, keep = prices.index[-1], [], []
    if pd.Series(prices.index).diff().dt.days.median() > 2:
        raise ValueError("These don't look like daily prices.")
    for c in prices.columns:
        s = prices[c].dropna()
        if len(s) < NEED:
            skipped.append((c, f"needs {NEED} daily prices, has {len(s)}"))
        elif (last - s.index[-1]).days > pf.MAX_GAP_DAYS:
            skipped.append((c, f"prices stop on {s.index[-1]:%d %b %Y}"))
        else:
            keep.append(c)
    if len(keep) < FEWEST:
        raise ValueError(f"Include at least {FEWEST} companies with {NEED} daily prices each; found {len(keep)}.")
    D = build(prices[keep])
    live = D["live"][-1]
    skipped += [(c, "too many days without a price change") for c, ok in zip(keep, live) if not ok]
    if live.sum() < FEWEST:
        raise ValueError(f"Fewer than {FEWEST} companies have usable prices.")
    # The tests used the top fifth of large lists. Short lists use the top half, or there is nothing to rank.
    share = .2 if live.sum() >= 50 else .3 if live.sum() >= 25 else .5
    who, S, reasons = score(M, D, len(D["ts"]) - 1, share)
    order = np.argsort(-S["final"])
    spread = D["volatility"][-1][who] * np.sqrt(AHEAD)
    T = pd.DataFrame({k: v for k, v in S.items()}, index=[keep[i] for i in who])
    T.insert(0, "past year", np.expm1(D["raw"][-1][who, D["names"].index("return 12m")]))
    T["agree"] = sum((S[k] > 0).astype(int) for k in LABELS)
    T["low"], T["middle"], T["high"] = (np.expm1(z * spread) for z in (RANGE_LOW, RANGE_MID, RANGE_HIGH))
    T = T.iloc[order]
    T.insert(0, "rank", range(1, len(T) + 1))
    return dict(table=T, reasons=pd.DataFrame(reasons, [keep[i] for i in who], D["names"] + D["context_names"]).iloc[order],
                data=D, companies=keep, share=share, skipped=skipped, date=last, source=source,
                market_up=bool(D["context"][-1][0] > 0))


def why(result, name, n=3):
    s = result["reasons"].loc[name].sort_values()
    return [k for k in s.index[::-1][:n] if s[k] > 0], [k for k in s.index[:n] if s[k] < 0]


pct = lambda x: "n/a" if not np.isfinite(x) else f"{100 * x:+.0f}%"


def show_value(name, v):
    if not np.isfinite(v):
        return "n/a"
    if name.startswith(("return", "vs own", "sector", "nearness", "distance", "price vs", "acceleration", "same month",
                        "market-adjusted momentum", "market 12m", "market 3m", "spread")):
        return f"{100 * np.expm1(v):+.1f}%"
    if name in ("volatility 12m", "own volatility", "market volatility"):
        return f"{100 * v:.2f}% a day"
    if name == "momentum payoff last 6m":
        return f"{100 * v:+.1f}%"
    if name == "share of stocks rising":
        return f"{100 * v:.0f}%"
    return f"{v:.0f}" if name.startswith("days") else f"{v:.4f}" if name.startswith("trend slope") else f"{v:.2f}"


def markdown(result):
    """Every prediction and how it was reached, as one Markdown document."""
    T, D, R = result["table"], result["data"], result["reasons"]
    safe = lambda s: str(s).replace("|", "\\|").replace("\n", " ")
    live = int(D["live"][-1].sum())
    L = ["# Momentum ranking report", "",
         f"- **Prices up to:** {result['date']:%d %B %Y}",
         f"- **Source:** {safe(result['source'])}",
         f"- **Companies ranked:** {len(T)} winners out of {live} usable companies "
         f"(the top {result['share']:.0%} by 12-month return, skipping the latest month)",
         f"- **Outlook:** the next {AHEAD} trading days (about six months)",
         f"- **Report made:** {datetime.now():%d %B %Y, %H:%M}", "",
         "## Read this first", "",
         "**This ranking did not reliably beat simply holding every company equally.** In its main test, "
         f"S&P 500 members from 2000 to 2015, the top 10 picks returned {abs(TESTS[0][3])} percentage points a year *less* "
         f"than holding everything, and only {HIT:.0%} of picks beat the average company. "
         "That gap is small enough to be luck, but there was no sign of skill: companies ranked first did no better than winners ranked last.", "",
         "Treat it as a description of which recent winners look most like past winners. "
         "It is not financial advice or a list of things to buy.", ""]
    if live < 50:
        L += [f"> Your list has {live} companies. The main test used lists of about 240 to 500, so this ranking is even "
              "less certain than the test results suggest.", ""]
    if not result["market_up"]:
        L += [f"> The companies in this list have fallen on average over the past year. In conditions like that, only "
              f"{HIT_MARKET_DOWN:.0%} of picks beat the average, against {HIT_MARKET_UP:.0%} otherwise.", ""]
    L += ["## Ranking", "",
          "| Rank | Company | Past year | Final score | Models in favour | Six-month range (8 in 10) |",
          "|---:|---|---:|---:|---:|---|"]
    L += [f"| {r['rank']:.0f} | {safe(n)} | {pct(r['past year'])} | {r.final:+.2f} | {r.agree:.0f} of 5 | {pct(r.low)} to {pct(r.high)} |"
          for n, r in T.iterrows()]
    L += ["", "- **Final score:** 0 is the average winner in this list. Half comes from the five models, half from plain momentum.",
          "- **Models in favour:** how many of the five put it above the average winner.",
          "- **Range:** where 8 in 10 past picks with this volatility ended up after six months. "
          f"{ROSE:.0%} of past picks rose at all.", "",
          "## What each model said", "",
          "| Company | " + " | ".join(LABELS.values()) + " | Models' average | Plain momentum rank |",
          "|---|" + "---:|" * (len(LABELS) + 2)]
    m = D["momentum"][-1]
    own = {n: m[result["companies"].index(n)] for n in T.index}
    place = {n: i + 1 for i, n in enumerate(sorted(own, key=own.get, reverse=True))}
    L += [f"| {safe(n)} | " + " | ".join(f"{r[k]:+.2f}" for k in LABELS) + f" | {r.models:+.2f} | {place[n]} |" for n, r in T.iterrows()]
    L += ["", "## Market conditions", "", "| Condition | Now |", "|---|---:|"]
    L += [f"| {n} | {show_value(n, v)} |" for n, v in zip(D["context_names"], D["context"][-1])]
    L += ["", "\"Market\" here means the average of the companies in your list.", "", "## Workings for each company", ""]
    for n, r in T.iterrows():
        up, down = why(result, n, 5)
        i = result["companies"].index(n)
        L += [f"### {r['rank']:.0f}. {safe(n)}", "",
              f"Raised its score: {', '.join(up) or 'nothing much'}.  ",
              f"Lowered its score: {', '.join(down) or 'nothing much'}.", "",
              "| Signal | Value | Position in list | Effect on score |", "|---|---:|---:|---:|"]
        position = ranked(D["raw"][-1], D["live"][-1])[i] + .5
        for name in R.columns[R.loc[n].abs().argsort()[::-1]]:
            if name in D["names"]:
                k = D["names"].index(name)
                v = D["raw"][-1][i, k]
                where = f"{100 * position[k]:.0f} of 100" if np.isfinite(v) else "n/a"
                L.append(f"| {name} | {show_value(name, v)} | {where} | {R.loc[n, name]:+.3f} |")
        L.append("")
    L += ["\"Effect on score\" comes from the two boosted-tree models (SHAP values). The other three models can't be split up this way.",
          "", "## Companies that weren't ranked", ""]
    rest = [(c, m[i]) for i, c in enumerate(result["companies"]) if D["live"][-1][i] and c not in T.index]
    L += ["These had enough history but weren't among the past year's best performers.", "",
          "| Company | 12-month return, skipping the latest month |", "|---|---:|"]
    L += [f"| {safe(c)} | {pct(np.expm1(v))} |" for c, v in sorted(rest, key=lambda x: -x[1])]
    if result["skipped"]:
        L += ["", "These were left out:", ""] + [f"- {safe(c)}: {why_}" for c, why_ in result["skipped"]]
    L += ["", "## How it works", "",
          "1. **Find the winners.** Rank companies by their return from 12 months ago to 1 month ago and keep the best.",
          "2. **Measure them.** Work out 48 signals per company, such as trend straightness, nearness to the 52-week high, "
          "steadiness and return after removing the market's own move. Each becomes a rank within the list.",
          "3. **Score them.** Five models score each winner for the next six months:",
          "   - LambdaMART, a learning-to-rank model",
          "   - gradient boosting and extra trees, two different kinds of tree model",
          "   - a specialist trained only on past winners",
          "   - an attention network, a small transformer that compares the winners with one another",
          "4. **Blend.** Average the five, then mix half-and-half with plain momentum.", "",
          "The models were trained on up to 505 large US companies, using rankings from 1982 to 2015. They have learned nothing from later years, "
          "and they don't use news, profits, debt or valuation.", "",
          "## How it did in testing", "",
          "Picks were chosen every 21 trading days and held for six months, with a 0.2% cost. All figures are per year.", "",
          "| Test | Picks held | Holding everything | Picks compared with that | 95% range |", "|---|---:|---:|---:|---|"]
    L += [f"| {a} | {n} | {b:.1f}% | {c:+.1f} points | {d:+.1f} to {e:+.1f} |" for a, n, b, c, d, e in TESTS]
    L += ["", "- A range that includes zero means the difference could easily be luck.",
          "- The two 2015-2016 tests are the fairest, because they include companies that later vanished, but they cover only 20 start dates.",
          "- The UK, Euro-area and Hong Kong lists contain only companies that did well enough to still be in the index later, "
          "which flatters every figure in those rows.",
          "- The 2000-2015 list is also missing some companies that failed or were bought.", "",
          "## Research behind it", "",
          "- [Building Cross-Sectional Systematic Strategies by Learning to Rank](https://arxiv.org/abs/2012.07149): LambdaMART for momentum",
          "- [Enhancing Cross-Sectional Currency Strategies by Context-Aware Learning to Rank](https://arxiv.org/abs/2105.10019): "
          "attention that compares candidates with one another",
          "- Da, Gurun and Warachka (2014), *Frog in the Pan*: steady gains tend to last longer than sudden ones",
          "- [Re(Visiting) Time Series Foundation Models in Finance](https://arxiv.org/abs/2511.18578): "
          "why large pretrained forecasting models were left out", "",
          "The first paper reports large gains from this approach. The tests here did not reproduce them.", ""]
    return "\n".join(L)
