"""
Retrain the momentum models. Only needed if you want to change them: the trained files are in models/momentum.

    pip install -r requirements.txt torch
    python training/train_momentum.py prices.csv sectors.csv

prices.csv   date, then one column of daily adjusted prices per company
sectors.csv  company,sector (optional)

The shipped models were trained on SP500_const from the R package 'qrmdata' (505 companies, 1962-2015).
"""
import sys
from pathlib import Path

import joblib
import lightgbm as lgb
import numpy as np
import pandas as pd
import torch
from sklearn.ensemble import ExtraTreesRegressor

sys.path.insert(0, str(Path(__file__).parents[1]))
import momentum as mo

SHARE = .2
TREE = dict(learning_rate=.03, num_leaves=15, min_child_samples=100, subsample=.7, subsample_freq=1,
            colsample_bytree=.3, reg_lambda=20, n_jobs=2, verbose=-1)


class Net(torch.nn.Module):
    """Each winner attends to every other winner on the same date."""

    def __init__(self, inputs, d=32):
        super().__init__()
        n = torch.nn
        self.i, self.o = n.Linear(inputs, d), n.Linear(d, 1)
        self.a = n.MultiheadAttention(d, 4, dropout=.1, batch_first=True)
        self.l1, self.l2, self.dr = n.LayerNorm(d), n.LayerNorm(d), n.Dropout(.3)
        self.ff = n.Sequential(n.Linear(d, 48), n.GELU(), n.Dropout(.3), n.Linear(48, d))

    def forward(self, x, pad):
        h = self.dr(torch.nn.functional.gelu(self.i(x)))
        z = self.l1(h)
        h = h + self.a(z, z, z, key_padding_mask=pad, need_weights=False)[0]
        h = h + self.ff(self.l2(h))
        return self.o(h)[..., 0].masked_fill(pad, -1e4)


def examples(prices, sector):
    """One group per date: signals, six-month returns that followed, and which companies were winners."""
    D = mo.build(prices, sector)
    lp = np.log(prices.ffill(limit=5)).values
    conditions, groups = mo.conditions(D), []
    for t, day in enumerate(D["ts"]):
        live = D["live"][t]
        if live.sum() < 40 or day + mo.AHEAD >= len(lp):
            continue
        y = np.expm1(lp[day + mo.AHEAD] - lp[day])
        win = mo.winners(D, t, SHARE)
        everyone = mo.ranked(D["raw"][t], live)
        among = mo.ranked(np.where(win[:, None], D["raw"][t], np.nan), win)
        a, w = live & np.isfinite(y), win & np.isfinite(y)
        c = lambda k: np.repeat(conditions[t][None], k.sum(), 0)
        place = lambda k: pd.Series(y[k]).rank(pct=True).values
        groups.append(dict(A=np.c_[everyone[a], c(a)], qa=place(a), W=np.c_[everyone[w], among[w], c(w)], qw=place(w)))
    return groups


def train_net(groups, seed, rounds=12):
    torch.manual_seed(seed)
    order = np.random.default_rng(seed)
    X = [g["W"].astype(np.float32) for g in groups]
    aims = [np.exp(1.5 * (g["qw"] - g["qw"].mean()) / g["qw"].std()) for g in groups]
    net = Net(X[0].shape[1])
    step = torch.optim.AdamW(net.parameters(), 1e-3, weight_decay=.1)
    for _ in range(rounds):
        o = order.permutation(len(X))
        for k in range(0, len(o), 16):
            batch = o[k:k + 16]
            size = max(len(X[i]) for i in batch)
            x, pad = torch.zeros(len(batch), size, X[0].shape[1]), torch.ones(len(batch), size, dtype=torch.bool)
            aim = torch.zeros(len(batch), size)
            for j, i in enumerate(batch):
                n = len(X[i])
                x[j, :n], pad[j, :n] = torch.tensor(X[i]), False
                aim[j, :n] = torch.tensor(aims[i] / aims[i].sum(), dtype=torch.float32)
            net.train()
            loss = -(aim * torch.log_softmax(net(x, pad), 1)).sum(1).mean()
            step.zero_grad()
            loss.backward()
            torch.nn.utils.clip_grad_norm_(net.parameters(), 1.)
            step.step()
    return net.eval()


def main():
    prices = pd.read_csv(sys.argv[1], index_col=0, parse_dates=True).sort_index()
    sector = None
    if len(sys.argv) > 2:
        lookup = pd.read_csv(sys.argv[2], index_col=0).iloc[:, 0]
        sector = np.array([str(lookup.get(c, "?")) for c in prices.columns])
    G = examples(prices.where(prices > 0), sector)
    size = [len(g["qa"]) for g in G]
    A, qa = np.concatenate([g["A"] for g in G]).astype(np.float32), np.concatenate([g["qa"] for g in G])
    W, qw = np.concatenate([g["W"] for g in G]).astype(np.float32), np.concatenate([g["qw"] for g in G])
    even = np.repeat(1 / np.sqrt(size), size)
    out = mo.MODELS
    out.mkdir(parents=True, exist_ok=True)
    for s in (0, 1):
        rank = lgb.LGBMRanker(n_estimators=150, random_state=s, lambdarank_truncation_level=30, **TREE)
        rank.fit(A, np.minimum((qa * 8).astype(int), 7), group=size).booster_.save_model(str(out / f"lambdamart_{s}.txt"))
        boost = lgb.LGBMRegressor(n_estimators=200, random_state=s, **TREE)
        boost.fit(A, qa, sample_weight=even).booster_.save_model(str(out / f"boost_{s}.txt"))
        special = lgb.LGBMRegressor(n_estimators=150, random_state=s, **{**TREE, "min_child_samples": 60, "num_leaves": 8})
        special.fit(W, qw).booster_.save_model(str(out / f"winner_specialist_{s}.txt"))
    trees = ExtraTreesRegressor(150, min_samples_leaf=80, max_features=.3, max_samples=.5, bootstrap=True, n_jobs=2, random_state=0)
    joblib.dump(trees.fit(A, qa), out / "trees.joblib", compress=9)
    nets = [train_net(G, s) for s in range(3)]
    np.savez_compressed(out / "attention.npz", **{f"{i}|{k}": v.numpy() for i, n in enumerate(nets) for k, v in n.state_dict().items()})
    print(f"Trained on {len(A):,} examples from {len(G)} dates")


if __name__ == "__main__":
    main()
