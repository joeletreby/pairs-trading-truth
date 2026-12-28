from pathlib import Path

import pandas as pd
from style import BLUE, GREY, ORANGE, plt

R = Path(__file__).parents[1] / "results"
d = pd.read_csv(R / "searches.csv")
fig, ax = plt.subplots(figsize=(7.4, 4))
ax.plot(d.pairs, d.backtest_sharpe, color=ORANGE, marker="o", ms=5, label="In the backtest")
ax.plot(d.pairs, d.later_sharpe, color=BLUE, marker="o", ms=5, label="In the following year")
ax.set_xscale("log"); ax.set_xticks(d.pairs, [f"{x:,}" for x in d.pairs]); ax.minorticks_off(); ax.axhline(0, color=GREY, lw=.8)
ax.set_ylim(-0.3, 2.8); ax.set_title("The best pair among stocks that have nothing to do with each other")
ax.set_xlabel("Pairs searched"); ax.set_ylabel("Sharpe ratio"); ax.legend(loc="center right")
fig.tight_layout(); fig.savefig(R / "searches.png")
