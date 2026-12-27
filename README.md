# Swing Forecast

Forecasts **how much** a stock is likely to swing over the next 20 trading days.
It can also show where a portfolio's risk comes from, and rank last year's best performers.
None of this is financial advice.

## Use it on Windows

1. Open [Releases](../../releases) and download `SwingForecast.exe`. If there's no release yet, open the latest
   build under [Actions](../../actions) and download `SwingForecast` (you need to be signed in to GitHub).
2. Double-click it. There is nothing to install. The first start can take a little while.
3. Press **Show example** to see it work, or choose your own prices and press **Forecast**.

The app isn't code-signed, so Windows may show a "Windows protected your PC" message.
Choose **More info**, then **Run anyway** if you downloaded it from this repository.

## Portfolio risk

The **Portfolio risk** tab takes one CSV with the columns `date`, `market`, then one column of prices per company.
Double-click a company to enter how much is held. It shows:

- each company's forecast swing, and the whole portfolio's
- each company's share of the money next to its share of the risk
- an **even-risk split**, a standard comparison that gives calmer companies a bigger share

It doesn't recommend companies to buy or sell. A separate, larger model was built to pick winners from the same
20 companies and showed no skill when tested on 2011-2022: its picks returned 15.2% a year against 16.5% for holding all 20 companies equally.

In backtests that reset the split every 20 trading days, with 0.1% trading costs:

| Tested on | Yearly swing: equal amounts | Yearly swing: even-risk | Yearly return: equal amounts | Yearly return: even-risk |
|---|---|---|---|---|
| 20 companies, 2000-2010 | 21.4% | 19.0% | 9.2% | 6.9% |
| 20 companies, 2011-2022 | 17.4% | 15.8% | 16.7% | 15.6% |
| 10 unseen companies, 2006-2017 | 24.6% | 22.8% | 15.4% | 16.0% |

Even-risk was smoother each time, but usually returned less. Using last month's swings instead of the forecast
gave the same smoothness with over twice the trading. Most of these companies are known survivors, which flatters the returns.

## Momentum

The **Momentum** tab takes last year's best performers and ranks which ones look most like past winners that kept going.
**Save report (.md)** writes a Markdown file with every prediction, each model's score, all 48 signals for each ranked
company, and the test results.

It takes one CSV with `date`, then one column of prices per company: at least 10 companies and 305 daily rows.
50 or more companies is better. A `market` column is allowed but not used.

Five models score each winner: LambdaMART learning-to-rank, gradient boosting, extra trees, a specialist trained only on
winners, and a small attention network. Their average is blended half-and-half with plain 12-month momentum.

**It did not reliably beat holding every company equally.** Picks were held for six months, with a 0.2% cost:

| Test (per year) | Holding everything | Picks compared with that | 95% range |
|---|---|---|---|
| S&P 500 members at the time, 2000-2015 | 12.9% | -3.9 points | -13.4 to +7.6 |
| S&P 500 members, 2015-2016, including companies that later vanished | 4.1% | -0.2 points | -4.5 to +4.3 |
| 1,000 most-traded US companies, 2015-2016, including ones that vanished | 0.9% | -22.1 points | -44.5 to -5.3 |
| S&P 500 members, 2016-2017 | 16.1% | +8.6 points | +2.1 to +12.6 |
| UK companies, 2003-2015 (today's survivors) | 15.4% | +4.3 points | -3.0 to +12.1 |
| Euro-area companies, 2003-2015 (today's survivors) | 13.7% | +0.7 points | -3.1 to +5.2 |
| Hong Kong companies, 2003-2015 (today's survivors) | 22.8% | +11.3 points | +2.1 to +25.8 |

In the 2000-2015 test, 45% of picks beat the average company. The survivor-only rows are flattered by hindsight.
The trained models are in `models/momentum`; `training/train_momentum.py` retrains them.

## Your price files

For the **One stock** tab, use CSV files with daily prices and at least 531 rows (just over two years). Either:

- **one file** with the columns `date`, `price` and `market`, or
- **two files**, one for the stock and one for a market index such as the S&P 500, each with `date` and `close` (or `adj close`).

Use prices adjusted for splits and dividends.

## How it works

1. A ridge regression makes a baseline forecast from the recent volatility of the stock and the market.
2. Two boosted-tree models use 23 more signals to correct the baseline's mistakes.

It was trained on 20 large US companies, 1990-2022.

## How accurate it is

How much lower its error was (mean squared error of log volatility):

| Tested on | vs "same as last month" | vs a standard (HAR) model |
|---|---|---|
| The 20 training companies, 2011-2022, forecasting each year from earlier data | 35% | 8% |
| 10 US companies it had never seen, 2006-2018 | 40% | 11% |

- **Run accuracy test** in the app repeats the first row. The second was a one-off test, and its data isn't in this repository.
- Its likely range should hold about 8 times in 10. On the unseen companies it held 79% of the time.
- Expect it to be less reliable on very small companies, crypto, or conditions unlike 1990-2022.

## Run or build from source

Needs Python 3.13.

```
pip install -r requirements-build.txt
python build_assets.py
python app.py
```

`python -m pytest` runs the tests. GitHub Actions builds the `.exe` on every push to `main`;
pushing a tag such as `v1.0.1` publishes it as a release.
