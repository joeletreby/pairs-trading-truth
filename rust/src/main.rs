//! Pairs trading when you search thousands of pairs: how many "discoveries" are luck?
mod rng;
use rng::Rng;

const TRAIN: usize = 500;
const TEST: usize = 250;
const DAYS: usize = TRAIN + TEST;
const USUAL_BAR: f64 = -3.34; // the textbook 5% bar for a single pair
const STRICT_BAR: f64 = -5.40; // about 5% for a search of 1,770 pairs, from the C++ version's `null` command

#[derive(Clone, Copy)]
struct Pair {
    a: usize,
    b: usize,
    t: f64,
    hedge: f64,
    mean: f64,
    sd: f64,
}

/// Log prices of `n` stocks. The first 2 * `real` stocks form pairs whose gap always closes in the end.
fn market(g: &mut Rng, n: usize, real: usize) -> Vec<Vec<f64>> {
    let mut p = vec![vec![0.0; DAYS]; n];
    let (mut x, mut gap) = (vec![0.0; n], vec![0.0; n]);
    for t in 0..DAYS {
        let common = 0.008 * g.normal();
        for v in &mut x {
            *v += common + 0.015 * g.normal();
        }
        for i in 0..n {
            p[i][t] = x[i];
            if i < 2 * real && i % 2 == 1 {
                gap[i] = 0.85 * gap[i] + 0.012 * g.normal();
                p[i][t] = p[i - 1][t] + gap[i];
            }
        }
    }
    p
}

/// Engle-Granger: fit a = hedge * b + gap, then test whether the gap tends to close (Dickey-Fuller).
fn examine(p: &[Vec<f64>], a: usize, b: usize) -> Pair {
    let (x, y, n) = (&p[a][..TRAIN], &p[b][..TRAIN], TRAIN as f64);
    let (mut ma, mut mb, mut sab, mut sbb) = (0.0, 0.0, 0.0, 0.0);
    for (u, v) in x.iter().zip(y) {
        ma += u / n;
        mb += v / n;
    }
    for (u, v) in x.iter().zip(y) {
        sab += (u - ma) * (v - mb);
        sbb += (v - mb) * (v - mb);
    }
    let hedge = sab / sbb;
    let mean = ma - hedge * mb;
    let (mut xx, mut xy, mut yy, mut var, mut prev) = (0.0, 0.0, 0.0, 0.0, 0.0);
    for (t, (u, v)) in x.iter().zip(y).enumerate() {
        let e = u - hedge * v - mean;
        var += e * e / n;
        if t > 0 {
            let d = e - prev;
            xx += prev * prev;
            xy += prev * d;
            yy += d * d;
        }
        prev = e;
    }
    let rho: f64 = xy / xx;
    let err = f64::sqrt((yy - rho * xy) / (n - 2.0) / xx);
    Pair { a, b, t: rho / err, hedge, mean, sd: f64::sqrt(var) }
}

fn sharpe(r: &[f64]) -> f64 {
    let (mut sum, mut squares, n) = (0.0, 0.0, r.len() as f64);
    for x in r {
        sum += x;
        squares += x * x;
    }
    let m = sum / n;
    let v = squares / n - m * m;
    if v > 0.0 { m / v.sqrt() * 252f64.sqrt() } else { 0.0 }
}

/// Bet on the gap closing: enter beyond two standard deviations, leave when it closes. Adds daily profit to `out`.
fn trade(p: &[Vec<f64>], pair: &Pair, from: usize, cost: f64, weight: f64, out: &mut [f64]) {
    let (a, b) = (&p[pair.a], &p[pair.b]);
    let size = 1.0 + pair.hedge.abs();
    let mut side = 0.0;
    for (i, total) in out.iter_mut().enumerate() {
        let t = from + i;
        let z = (a[t - 1] - pair.hedge * b[t - 1] - pair.mean) / pair.sd; // yesterday's gap decides today's position
        let want = if side == 0.0 {
            if z > 2.0 { -1.0 } else if z < -2.0 { 1.0 } else { 0.0 }
        } else if side * z >= 0.0 {
            0.0
        } else {
            side
        };
        let change = (a[t] - a[t - 1]) - pair.hedge * (b[t] - b[t - 1]);
        *total += ((want * change) / size - cost * f64::abs(want - side)) / weight;
        side = want;
    }
}

#[derive(Default)]
struct Study {
    found: f64,
    truly: f64,
    in_sharpe: f64,
    out_sharpe: f64,
    out_net: f64,
    traded: u32,
}

fn run_world(stocks: usize, real: usize, bar: f64, top: usize, worlds: usize, cost: f64, seed: u64) -> Study {
    let mut s = Study::default();
    let n = worlds as f64;
    for w in 0..worlds {
        let p = market(&mut Rng::new(seed + w as u64), stocks, real);
        let pairs = (0..stocks).flat_map(|i| (i + 1..stocks).map(move |j| (i, j)));
        let mut found: Vec<Pair> = pairs.map(|(i, j)| examine(&p, i, j)).filter(|x| x.t < bar).collect();
        s.found += found.len() as f64 / n;
        for x in &found {
            s.truly += (x.b < 2 * real && x.a % 2 == 0 && x.b == x.a + 1) as u8 as f64 / n;
        }
        found.sort_by(|x, y| x.t.total_cmp(&y.t));
        found.truncate(top);
        if found.is_empty() {
            continue;
        }
        // An equal-weight portfolio of the best-looking pairs.
        let mut d = [vec![0.0; TRAIN - 1], vec![0.0; TEST], vec![0.0; TEST]];
        for x in &found {
            for (days, (from, c)) in d.iter_mut().zip([(1, 0.0), (TRAIN, 0.0), (TRAIN, cost)]) {
                trade(&p, x, from, c, found.len() as f64, days);
            }
        }
        s.in_sharpe += sharpe(&d[0]);
        s.out_sharpe += sharpe(&d[1]);
        s.out_net += sharpe(&d[2]);
        s.traded += 1;
    }
    if s.traded > 0 {
        let k = s.traded as f64;
        s.in_sharpe /= k;
        s.out_sharpe /= k;
        s.out_net /= k;
    }
    s
}

fn table(worlds: usize) {
    println!("market,bar,found,truly_paired,backtest_sharpe,later_sharpe,later_sharpe_after_costs,worlds_traded");
    for (real, market) in [(0, "no real pairs"), (10, "10 real pairs")] {
        for (bar, name) in [(USUAL_BAR, "usual"), (STRICT_BAR, "strict")] {
            let s = run_world(60, real, bar, 10, worlds, 0.001, 1);
            println!("{market},{name},{:.4},{:.4},{:.4},{:.4},{:.4},{}", s.found, s.truly, s.in_sharpe, s.out_sharpe, s.out_net, s.traded);
        }
    }
}

fn searches(worlds: usize) {
    println!("stocks,pairs,backtest_sharpe,later_sharpe");
    for n in [4, 8, 15, 30, 60, 100] {
        let s = run_world(n, 0, 1e9, 1, worlds, 0.0, 77); // always trade the single best-looking pair
        println!("{n},{},{:.4},{:.4}", n * (n - 1) / 2, s.in_sharpe, s.out_sharpe);
    }
}

fn main() {
    let worlds = match std::env::args().nth(1).as_deref() {
        Some("check") => 3,
        Some("run") => 300,
        _ => return eprintln!("usage: check | run"),
    };
    table(worlds);
    searches(worlds);
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn lucky_pairs_earn_nothing_later() {
        let s = run_world(40, 0, USUAL_BAR, 10, 40, 0.0, 5);
        assert!(s.in_sharpe > 1.0 && s.out_sharpe.abs() < 0.5);
    }

    #[test]
    fn a_strict_bar_leaves_mostly_real_pairs() {
        let s = run_world(40, 5, STRICT_BAR, 10, 40, 0.0, 5);
        assert!(s.truly > 3.0 && s.found - s.truly < 1.0);
    }
}
