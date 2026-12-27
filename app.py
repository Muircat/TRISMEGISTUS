"""Swing Forecast: a small window around swing_model.py."""
import json
import queue
import sys
import threading
import tkinter as tk
from pathlib import Path
from tkinter import filedialog, ttk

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
        root.geometry("760x680")
        root.minsize(640, 600)
        style = ttk.Style()
        style.configure("TFrame", background=BG)
        style.configure("TLabel", background=BG, foreground=INK, font=("Segoe UI", 10))
        style.configure("Dim.TLabel", foreground=DIM)
        style.configure("Big.TLabel", font=("Segoe UI", 26, "bold"))
        style.configure("Head.TLabel", font=("Segoe UI", 15, "bold"))
        style.configure("TButton", font=("Segoe UI", 10), padding=6)

        page = ttk.Frame(root, padding=20)
        page.pack(fill="both", expand=True)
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
        self.status = ttk.Label(page, text="", style="Dim.TLabel")
        self.status.pack(anchor="w", pady=(10, 0))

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
                self.clear()
                self.headline.config(text="That didn't work")
                self.detail.config(text=value)
                self.status.config(text="")
            else:
                self.status.config(text="Done.")
                done(value)
        self.root.after(80, self.poll)

    def _load(self):
        import swing_model
        self.sm = swing_model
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


def smoke(app, out, csv):
    """Drive the real window without a person: used by the build to check the .exe."""
    steps = []

    def wait(then):
        app.root.after(200, lambda: wait(then) if app.busy or not app.jobs.empty() else then())

    def record():
        steps.append({"headline": app.headline.cget("text"), "detail": app.detail.cget("text")})

    def finish():
        record()
        Path(out).write_text(json.dumps(steps, indent=1), encoding="utf-8")
        app.example()
        wait(lambda: app.root.after(6000, app.root.destroy))

    def own_file():
        record()
        app.stock = csv
        app.forecast()
        wait(finish)
    wait(lambda: (app.example(), wait(own_file)))


def main():
    root = tk.Tk()
    app = App(root)
    if len(sys.argv) == 4 and sys.argv[1] == "--smoke":
        smoke(app, sys.argv[2], sys.argv[3])
    root.mainloop()


if __name__ == "__main__":
    main()
