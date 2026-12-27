# Swing Forecast

Forecasts **how much** a stock is likely to swing over the next 20 trading days.
It does not predict whether the price will go up or down, and it is not financial advice.

## Use it on Windows

1. Open [Releases](../../releases) and download `SwingForecast.exe`.
2. Double-click it. There is nothing to install. The first start can take a little while.
3. Press **Show example** to see it work, or choose your own prices and press **Forecast**.

The app isn't code-signed, so Windows may show a "Windows protected your PC" message.
Choose **More info**, then **Run anyway** if you downloaded it from this repository.

## Your price files

Use CSV files with daily prices and at least 531 rows (just over two years). Either:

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
