import tkinter as tk
import json
import os
import sys
from datetime import datetime, date

DATA_FILE = os.path.join(
    os.path.dirname(os.path.abspath(sys.argv[0] if getattr(sys, "frozen", False) else __file__)),
    "data.json",
)

BG = "#1e1e1e"
FG = "#d4d4d4"
ROW_BG = "#252525"
PLUS_BG = "#2ea043"
MINUS_BG = "#d73a49"

ITEMS = ["Мороз", "Тень"]


class MiniTable:
    def __init__(self, root: tk.Tk):
        self.root = root
        self.root.title("MiniTable")
        self.root.attributes("-topmost", True)
        self.root.configure(bg=BG)
        self.root.resizable(False, False)

        self.counts = self._load()
        self.labels: dict[str, tk.Label] = {}

        for name in ITEMS:
            f = tk.Frame(root, bg=ROW_BG, pady=4, padx=6)
            f.pack(fill=tk.X, padx=6, pady=3)

            tk.Label(
                f, text=name, bg=ROW_BG, fg=FG,
                font=("Segoe UI", 12), anchor="w", width=8,
            ).pack(side=tk.LEFT)

            count_lbl = tk.Label(
                f, text=str(self.counts[name]), bg=ROW_BG, fg="#ffffff",
                font=("Segoe UI", 12, "bold"), width=4, anchor="center",
            )
            count_lbl.pack(side=tk.LEFT, padx=(4, 0))
            self.labels[name] = count_lbl

            tk.Button(
                f, text="-", bg=MINUS_BG, fg="#ffffff", relief="flat",
                font=("Segoe UI", 10, "bold"), width=2, cursor="hand2",
                command=lambda n=name: self._inc(n, -1),
            ).pack(side=tk.LEFT, padx=(6, 0))

            tk.Button(
                f, text="+", bg=PLUS_BG, fg="#ffffff", relief="flat",
                font=("Segoe UI", 10, "bold"), width=2, cursor="hand2",
                command=lambda n=name: self._inc(n, 1),
            ).pack(side=tk.LEFT, padx=(4, 0))

    def _load(self) -> dict:
        default = {name: 0 for name in ITEMS}
        self.last_reset = date.today().isoformat()
        if os.path.isfile(DATA_FILE):
            try:
                with open(DATA_FILE, "r", encoding="utf-8") as f:
                    data = json.load(f)
                if isinstance(data, dict):
                    for name in ITEMS:
                        default[name] = int(data.get(name, 0))
                    self.last_reset = data.get("last_reset", self.last_reset)
            except Exception:
                pass
        if self._should_reset():
            default = {name: 0 for name in ITEMS}
            self.last_reset = date.today().isoformat()
        return default

    def _should_reset(self) -> bool:
        now = datetime.now()
        if now.hour < 7:
            return False
        return date.fromisoformat(self.last_reset) < now.date()

    def _check_reset(self):
        if self._should_reset():
            for name in ITEMS:
                self.counts[name] = 0
                self.labels[name].config(text="0")
            self.last_reset = date.today().isoformat()
            self._save()
        self.root.after(60_000, self._check_reset)

    def _save(self):
        data = dict(self.counts)
        data["last_reset"] = self.last_reset
        with open(DATA_FILE, "w", encoding="utf-8") as f:
            json.dump(data, f, ensure_ascii=False, indent=2)

    def _inc(self, name: str, delta: int):
        self.counts[name] += delta
        self.labels[name].config(text=str(self.counts[name]))
        self._save()


if __name__ == "__main__":
    root = tk.Tk()
    app = MiniTable(root)
    app._check_reset()
    root.mainloop()
