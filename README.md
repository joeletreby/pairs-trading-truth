# pairs-trading-truth

I searched 1,770 pairs of random, unrelated stocks for a trading strategy. The backtest had a Sharpe ratio of 4.7. The next year it was 0.04.

![Best pair found by searching](results/searches.png)

## Results

300 simulated markets of 60 stocks. Pairs are picked on two years of data, and the ten best are traded for one more year:

| Market | Test used | Pairs found | Really linked | Sharpe in the backtest | Sharpe a year later |
| --- | --- | --- | --- | --- | --- |
| No linked pairs | Usual 5% test | 91 | 0 | 4.65 | 0.04 |
| No linked pairs | Strict test | 0.05 | 0 | almost never trades | almost never trades |
| 10 linked pairs | Usual 5% test | 134 | 10 | 8.1 | 7.0 |
| 10 linked pairs | Strict test | 9.9 | 9.8 | 8.1 | 7.1 |

- **Searching makes luck look like skill.** The usual test lets one unrelated pair in twenty through, and in a search that means dozens.
- **The backtest cannot warn you**, because it uses the same data that chose the pairs.
- **A stricter test fixes it.** Raising the bar for the number of pairs searched removed nearly all false pairs and kept nearly all real ones.

## How it works

Each pair gets an Engle-Granger cointegration test, which asks whether the gap between two prices tends to close. The strategy bets on that when the gap passes two standard deviations. The usual bar is a test value of -3.34. The strict bar of -5.40 is one that only about 5% of whole searches would pass by luck, found by simulating searches with `./pairs_trading_truth_cpp null`.

## Run it

Needs a C++20 compiler and Rust. Python is only for the charts.

```
make test
pip install -r requirements.txt
make results     # rebuilds the tables and charts
```

`cpp/` and `rust/` hold the same program. `make test` checks each one, then checks that both print exactly the same numbers.

## Limits

- The linked pairs are ideal: their gaps close in days and the link never breaks. Real Sharpe ratios of 7 do not exist, so read those rows as "the signal survived", not as a forecast.
- A real link can be too weak to pass the strict test.
- Costs are 0.1% of the position for each trade, with no borrowing fees.
- All data is simulated.

## References

- Engle, R. and Granger, C. (1987), "Co-Integration and Error Correction", *Econometrica*.
- Gatev, E., Goetzmann, W. and Rouwenhorst, K. (2006), "Pairs Trading: Performance of a Relative-Value Arbitrage Rule", *Review of Financial Studies*.

Built with Claude as a coding assistant.
