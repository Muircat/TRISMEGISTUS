"""Swing Forecast: a small window around swing_model.py."""
import json
import queue
import sys
import threading
import tkinter as tk
from pathlib import Path
from tkinter import filedialog, simpledialog, ttk

BG, CARD, INK, DIM, ACCENT, PAST = "#f6f6f4", "#ffffff", "#1f1f1e", "#6b6b68", "#534ab7", "#8a8a86"


def percent(x):
    return f"{100 * x:.2f}%"


class App:
    def __init__(self, root):
        self.root, self.jobs, self.model, self.busy = root, queue.Queue(), None, False
        self.stock = self.market = None
        self.last = None
        root.title("Swing Forecast")
        root.configure(bg=BG)
        root.geometry("780x700")
        root.minsize(740, 620)
        style = ttk.Style()
        style.configure("TFrame", background=BG)
        style.configure("TLabel", background=BG, foreground=INK, font=("Segoe UI", 10))
        style.configure("Dim.TLabel", foreground=DIM)
        style.configure("Big.TLabel", font=("Segoe UI", 26, "bold"))
        style.configure("Head.TLabel", font=("Segoe UI", 15, "bold"))
        style.configure("TButton", font=("Segoe UI", 10), padding=6)

        self.status = ttk.Label(root, text="", style="Dim.TLabel", padding=(20, 6))
        self.status.pack(side="bottom", anchor="w")
        self.tabs = ttk.Notebook(root)
        self.tabs.pack(fill="both", expand=True)
        page = ttk.Frame(self.tabs, padding=20)
        self.tabs.add(page, text="  One stock  ")
        ttk.Label(page, text="How much will this stock swing?", style="Head.TLabel").pack(anchor="w")
        ttk.Label(page, text="Forecasts the size of daily moves over the next 20 trading days, not the direction.",
                  style="Dim.TLabel").pack(anchor="w", pady=(2, 14))

        files = ttk.Frame(page)
        files.pack(fill="x")
        files.columnconfigure(1, weight=1)
        self.buttons = []
        self.stock_label = self._file_row(files, 0, "Choose stock file", self.pick_stock, "CSV with date and price")
        self.market_label = self._file_row(files, 1, "Choose market file", self.pick_market,
                                           "Only needed if the stock file has no market column")
        bar = ttk.Frame(page)
        bar.pack(fill="x", pady=14)
        for text, command in (("Forecast", self.forecast), ("Show example", self.example),
                              ("Run accuracy test", self.test)):
            b = ttk.Button(bar, text=text, command=command)
            b.pack(side="left", padx=(0, 8))
            self.buttons.append(b)

        self.headline = ttk.Label(page, text="", style="Big.TLabel")
        self.headline.pack(anchor="w")
        self.detail = ttk.Label(page, text="", justify="left", wraplength=700)
        self.detail.pack(anchor="w", pady=(2, 10))
        self.chart = tk.Canvas(page, bg=CARD, height=240, highlightthickness=1, highlightbackground="#dddddb")
        self.chart.pack(fill="both", expand=True)
        self.chart.bind("<Configure>", lambda e: self.draw())
        self.portfolio = PortfolioTab(self)
        self.momentum = MomentumTab(self)

        self.run("Loading the model...", self._load, lambda _: self.status.config(text="Ready."))
        root.after(80, self.poll)

    def _file_row(self, parent, row, text, command, hint):
        b = ttk.Button(parent, text=text, command=command, width=20)
        b.grid(row=row, column=0, sticky="w", pady=3)
        self.buttons.append(b)
        label = ttk.Label(parent, text=hint, style="Dim.TLabel")
        label.grid(row=row, column=1, sticky="w", padx=10)
        return label

    # Background work: Tk may only be touched from the main thread.
    def run(self, text, work, done):
        if self.busy:
            return
        self.busy = True
        self.status.config(text=text)
        for b in self.buttons:
            b.config(state="disabled")

        def job():
            try:
                self.jobs.put(("done", done, work()))
            except Exception as error:
                self.jobs.put(("error", None, str(error) or type(error).__name__))
        threading.Thread(target=job, daemon=True).start()

    def poll(self):
        while not self.jobs.empty():
            kind, done, value = self.jobs.get()
            if kind == "progress":
                self.status.config(text=value)
                continue
            self.busy = False
            for b in self.buttons:
                b.config(state="normal")
            if kind == "error":
                self.status.config(text="")
                tab = self.tabs.index("current")
                if tab:
                    (self.portfolio if tab == 1 else self.momentum).fail(value)
                else:
                    self.clear()
                    self.headline.config(text="That didn't work")
                    self.detail.config(text=value)
            else:
                self.status.config(text="Done.")
                done(value)
        self.root.after(80, self.poll)

    def _load(self):
        import momentum
        import portfolio
        import swing_model
        self.sm, self.pf, self.mo = swing_model, portfolio, momentum
        self.model = swing_model.load_model()

    def pick(self, title):
        return filedialog.askopenfilename(title=title, filetypes=[("CSV files", "*.csv"), ("All files", "*.*")])

    def pick_stock(self):
        path = self.pick("Choose the stock's prices")
        if path:
            self.stock, self.market = path, None
            self.stock_label.config(text=Path(path).name)
            self.market_label.config(text="Only needed if the stock file has no market column")

    def pick_market(self):
        path = self.pick("Choose the market's prices, such as the S&P 500")
        if path:
            self.market = path
            self.market_label.config(text=Path(path).name)

    def forecast(self):
        if not self.stock:
            self.status.config(text="Choose a stock file first.")
            return

        def work():
            d = self.sm.read_prices(self.stock, self.market)
            f = self.sm.forecast(self.model, d["price"], d["market"])
            return f, self.sm.recent_moves(d["price"]), f"From prices up to {d['date'].iloc[-1]:%d %B %Y}.", \
                self.sm.warnings_for(d), None
        self.run("Working out the forecast...", work, self.show)

    def example(self):
        self.run("Training on data before the example date...", self.sm.example, self.show)

    def test(self):
        self.run("Starting the test...", lambda: self.sm.run_test(lambda t: self.jobs.put(("progress", None, t))),
                 self.show_test)

    def clear(self):
        self.last = None
        self.headline.config(text="")
        self.detail.config(text="")
        self.draw()

    def show(self, result):
        f, moves, note, notes, actual = result
        change = f["daily"] / max(f["last_month"], 1e-9) - 1
        word = "About the same as" if abs(change) < .1 else "Bumpier than" if change > 0 else "Calmer than"
        self.headline.config(text=f"{percent(f['daily'])} a day")
        lines = [f"{word} last month, which was {percent(f['last_month'])} a day.",
                 f"Likely range, right about 8 times in 10: {percent(f['low'])} to {percent(f['high'])}.", note]
        if actual is not None:
            lines.append(f"What actually happened: {percent(actual)} a day.")
        self.detail.config(text="\n".join(lines + ["Warning: " + n for n in notes]))
        self.last = (f, moves, actual)
        self.draw()

    def show_test(self, e):
        self.clear()
        self.headline.config(text=f"{100 * (1 - e['model'] / e['last_month']):.0f}% less error")
        self.detail.config(text="than assuming the next month will be like the last one.\n"
                                f"{100 * (1 - e['model'] / e['standard']):.0f}% less than a standard volatility model.\n"
                                "20 large US companies, 2011-2022. Each year was forecast using only earlier data.")

    def draw(self):
        c = self.chart
        c.delete("all")
        w, h = c.winfo_width(), c.winfo_height()
        font = ("Segoe UI", 9)
        if not self.last:
            c.create_text(w / 2, h / 2, text="The chart appears here after a forecast.", fill=DIM, font=font)
            return
        f, moves, actual = self.last
        top = 1.1 * max(list(moves) + [f["high"], actual or 0])
        left, right, base, roof = 56, w - 130, h - 34, 34
        y = lambda v: base - (base - roof) * v / top
        x = lambda i: left + (right - left) * i / (len(moves) - 1)
        for k in range(4):
            v = top * k / 3
            c.create_line(left, y(v), w - 20, y(v), fill="#e8e8e5")
            c.create_text(left - 8, y(v), text=f"{100 * v:.1f}%", anchor="e", fill=DIM, font=font)
        c.create_text(left, 16, text="Typical daily move over each 20 days, past year", anchor="w", fill=DIM, font=font)
        c.create_line([p for i, v in enumerate(moves) for p in (x(i), y(v))], fill=PAST, width=2)
        m = right + 45
        c.create_line(right, y(moves[-1]), m, y(f["daily"]), fill=ACCENT, width=2, dash=(5, 4))
        c.create_line(m, y(f["low"]), m, y(f["high"]), fill="#c9c5ee", width=12)
        c.create_oval(m - 6, y(f["daily"]) - 6, m + 6, y(f["daily"]) + 6, fill=ACCENT, outline="")
        c.create_text(right, base + 16, text="Now", fill=DIM, font=font)
        c.create_text(m + 14, base + 16, text="Next 20 days", fill=DIM, font=font)
        if actual is not None:
            c.create_line(m - 14, y(actual), m + 14, y(actual), fill="#d85a30", width=3)
            c.create_text(m + 18, y(actual), text="Actual", anchor="w", fill="#a8401b", font=font)


class PortfolioTab:
    COLUMNS = (("company", "Company", 90), ("amount", "Amount", 75), ("money", "Share of money", 100),
               ("risk", "Share of risk", 90), ("daily", "Daily swing", 80), ("range", "Likely range", 120),
               ("even", "Even-risk split", 100))

    def __init__(self, app):
        self.app, self.result, self.amounts = app, None, {}
        page = ttk.Frame(app.tabs, padding=20)
        app.tabs.add(page, text="  Portfolio risk  ")
        ttk.Label(page, text="Where is your portfolio's risk coming from?", style="Head.TLabel").pack(anchor="w")
        ttk.Label(page, text="Choose one CSV with date, market and a column of prices for each company.",
                  style="Dim.TLabel").pack(anchor="w", pady=(2, 12))
        bar = ttk.Frame(page)
        bar.pack(fill="x")
        for text, command in (("Choose prices file", self.pick), ("Show example", self.example),
                              ("Change amount", self.change)):
            b = ttk.Button(bar, text=text, command=command)
            b.pack(side="left", padx=(0, 8))
            app.buttons.append(b)
        self.headline = ttk.Label(page, text="", style="Big.TLabel")
        self.headline.pack(anchor="w", pady=(12, 0))
        self.detail = ttk.Label(page, text="", justify="left", wraplength=720)
        self.detail.pack(anchor="w", pady=(2, 10))
        ttk.Label(page, style="Dim.TLabel", justify="left", wraplength=720, text=(
            "Even-risk split is a comparison, not a recommendation: it gives calmer companies a bigger share so each "
            "carries similar risk. This model can't tell which companies will make money.")
        ).pack(side="bottom", anchor="w", pady=(10, 0))
        ttk.Style().configure("Treeview", rowheight=26, font=("Segoe UI", 10))
        ttk.Style().configure("Treeview.Heading", font=("Segoe UI", 9))
        self.table = ttk.Treeview(page, columns=[c[0] for c in self.COLUMNS], show="headings", height=8)
        for key, title, width in self.COLUMNS:
            side = "w" if key == "company" else "e"
            self.table.heading(key, text=title, anchor=side)
            self.table.column(key, width=width, anchor=side)
        scroll = ttk.Scrollbar(page, orient="vertical", command=self.table.yview)
        self.table.configure(yscrollcommand=scroll.set)
        scroll.pack(side="right", fill="y")
        self.table.pack(fill="both", expand=True)
        self.table.bind("<Double-1>", lambda e: self.change())

    def pick(self):
        path = self.app.pick("Choose your companies' prices")
        if path:
            self.load(lambda: self.app.pf.read_table(path))

    def example(self):
        self.load(lambda: self.app.pf.example_table())

    def load(self, get):
        self.app.run("Forecasting each company...", lambda: self.app.pf.analyse(self.app.model, get()), self.loaded)

    def loaded(self, result):
        self.result = result
        self.amounts = {n: 1000.0 for n in result["forecasts"].index}
        self.show()

    def change(self):
        chosen = self.table.selection()
        if self.app.busy or not chosen:
            self.app.status.config(text="Select a company in the table first.")
            return
        value = simpledialog.askfloat("Change amount", f"How much is held in {chosen[0]}?", minvalue=0,
                                      initialvalue=self.amounts[chosen[0]], parent=self.app.root)
        if value is not None:
            self.amounts[chosen[0]] = value
            self.show()

    def fail(self, text):
        self.result = None
        self.table.delete(*self.table.get_children())
        self.headline.config(text="That didn't work")
        self.detail.config(text=text)

    def show(self):
        try:
            t, daily = self.app.pf.split_risk(self.result, self.amounts)
        except ValueError as error:
            self.app.status.config(text=str(error))
            return
        self.table.delete(*self.table.get_children())
        for name, r in t.sort_values("risk", ascending=False).iterrows():
            self.table.insert("", "end", iid=name, values=(
                name, f"{r.amount:,.0f}", f"{r.money:.0%}", f"{r.risk:.0%}", percent(r.daily),
                f"{percent(r.low)} to {percent(r.high)}", f"{r.even:.0%}"))
        top = t["risk"].idxmax()
        self.headline.config(text=f"{percent(daily)} a day")
        lines = ["Forecast typical daily swing for the whole portfolio over the next 20 trading days.",
                 f"{top} is {t.money[top]:.0%} of the money and {t.risk[top]:.0%} of the risk.",
                 f"From prices up to {self.result['date']:%d %B %Y}. Amounts start equal: "
                 "double-click a company to enter yours."]
        lines += ["Left out: " + "; ".join(self.result["skipped"])] if self.result["skipped"] else []
        self.detail.config(text="\n".join(lines))


class MomentumTab:
    COLUMNS = (("rank", "Rank", 45), ("company", "Company", 85), ("past", "Past year", 75), ("score", "Score", 60),
               ("agree", "Models in favour", 110), ("range", "Six-month range", 125), ("why", "Main reasons", 190))

    def __init__(self, app):
        self.app, self.models, self.result = app, None, None
        page = ttk.Frame(app.tabs, padding=20)
        app.tabs.add(page, text="  Momentum  ")
        ttk.Label(page, text="Which recent winners look most like past winners?", style="Head.TLabel").pack(anchor="w")
        ttk.Label(page, text="Choose one CSV with date and a column of prices for each company. 50 or more companies is best.",
                  style="Dim.TLabel").pack(anchor="w", pady=(2, 12))
        bar = ttk.Frame(page)
        bar.pack(fill="x")
        for text, command in (("Choose prices file", self.pick), ("Show example", self.example),
                              ("Save report (.md)", self.save)):
            b = ttk.Button(bar, text=text, command=command)
            b.pack(side="left", padx=(0, 8))
            app.buttons.append(b)
        self.headline = ttk.Label(page, text="", style="Head.TLabel")
        self.headline.pack(anchor="w", pady=(14, 0))
        self.detail = ttk.Label(page, text="", justify="left", wraplength=720)
        self.detail.pack(anchor="w", pady=(2, 10))
        ttk.Label(page, justify="left", wraplength=720, foreground="#a8401b", text=(
            "In testing, this ranking did not reliably beat holding every company equally, and only 45% of its picks "
            "beat the average. It's a research tool, not a list of things to buy.")
        ).pack(side="bottom", anchor="w", pady=(10, 0))
        self.table = ttk.Treeview(page, columns=[c[0] for c in self.COLUMNS], show="headings", height=8)
        for key, title, width in self.COLUMNS:
            side = "w" if key in ("company", "why") else "e"
            self.table.heading(key, text=title, anchor=side)
            self.table.column(key, width=width, anchor=side)
        scroll = ttk.Scrollbar(page, orient="vertical", command=self.table.yview)
        self.table.configure(yscrollcommand=scroll.set)
        scroll.pack(side="right", fill="y")
        self.table.pack(fill="both", expand=True)

    def pick(self):
        path = self.app.pick("Choose your companies' prices")
        if path:
            self.load(lambda: self.app.mo.read_table(path), Path(path).name)

    def example(self):
        self.load(lambda: self.app.mo.example_table(), "Built-in example: 20 large US companies")

    def load(self, get, source):
        def work():
            if self.models is None:
                self.models = self.app.mo.load_models()
            return self.app.mo.analyse(self.models, get(), source)
        self.app.run("Scoring last year's winners...", work, self.show)

    def fail(self, text):
        self.result = None
        self.table.delete(*self.table.get_children())
        self.headline.config(text="That didn't work")
        self.detail.config(text=text)

    def show(self, result):
        self.result = result
        t, pct = result["table"], self.app.mo.pct
        self.table.delete(*self.table.get_children())
        for name, r in t.iterrows():
            self.table.insert("", "end", values=(
                f"{r['rank']:.0f}", name, pct(r["past year"]), f"{r.final:+.2f}", f"{r.agree:.0f} of 5",
                f"{pct(r.low)} to {pct(r.high)}", ", ".join(self.app.mo.why(result, name, 2)[0]) or "nothing stands out"))
        self.headline.config(text=f"{len(t)} winners ranked out of {int(result['data']['live'][-1].sum())} companies")
        lines = [f"Outlook: the next six months, from prices up to {result['date']:%d %B %Y}.",
                 "Save the report to see every score, signal and test result."]
        if result["skipped"]:
            lines.append(f"Left out: {len(result['skipped'])} companies. The report says why.")
        self.detail.config(text="\n".join(lines))

    def save(self):
        if not self.result:
            self.app.status.config(text="Rank some companies first.")
            return
        path = filedialog.asksaveasfilename(title="Save report", defaultextension=".md",
                                            initialfile=f"momentum-report-{self.result['date']:%Y-%m-%d}.md",
                                            filetypes=[("Markdown", "*.md")])
        if path:
            self.write(path)

    def write(self, path):
        try:
            Path(path).write_text(self.app.mo.markdown(self.result), encoding="utf-8")
            self.app.status.config(text=f"Saved {Path(path).name}")
        except OSError as error:
            self.app.status.config(text=f"Couldn't save the report: {error.strerror or error}")


def smoke(app, out, csv):
    """Drive the real window without a person: used by the build to check the .exe."""
    steps = []

    def wait(then):
        app.root.after(200, lambda: wait(then) if app.busy or not app.jobs.empty() else then())

    def record():
        steps.append({"headline": app.headline.cget("text"), "detail": app.detail.cget("text")})

    def portfolio():
        record()
        app.tabs.select(1)
        app.portfolio.example()
        wait(finish)

    def finish():
        p = app.portfolio
        steps.append({"headline": p.headline.cget("text"), "detail": p.detail.cget("text"),
                      "rows": [p.table.item(i, "values") for i in p.table.get_children()]})
        app.tabs.select(2)
        app.momentum.example()
        wait(report)

    def report():
        p = app.momentum
        steps.append({"headline": p.headline.cget("text"), "detail": p.detail.cget("text"),
                      "rows": [p.table.item(i, "values") for i in p.table.get_children()]})
        if p.result:
            p.write(Path(out).with_name("example-report.md"))
        Path(out).write_text(json.dumps(steps, indent=1), encoding="utf-8")
        wait(lambda: app.root.after(6000, app.root.destroy))

    def own_file():
        record()
        app.stock = csv
        app.forecast()
        wait(portfolio)
    wait(lambda: (app.example(), wait(own_file)))


def main():
    root = tk.Tk()
    app = App(root)
    if len(sys.argv) == 4 and sys.argv[1] == "--smoke":
        smoke(app, sys.argv[2], sys.argv[3])
    root.mainloop()


if __name__ == "__main__":
    main()
