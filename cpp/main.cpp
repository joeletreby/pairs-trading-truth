// Pairs trading when you search thousands of pairs: how many "discoveries" are luck?
#include "rng.hpp"
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

constexpr int TRAIN = 500, TEST = 250, DAYS = TRAIN + TEST;
constexpr double USUAL_BAR = -3.34;   // the textbook 5% bar for a single pair
constexpr double STRICT_BAR = -5.40;  // about 5% for a search of 1,770 pairs, from this program's `null` command

struct Pair { int a, b; double t, hedge, mean, sd; };

// log prices of n stocks. The first 2 * real stocks form pairs whose gap always closes in the end.
static std::vector<std::vector<double>> market(Rng& g, int n, int real) {
    std::vector<std::vector<double>> p(n, std::vector<double>(DAYS));
    std::vector<double> x(n, 0), gap(n, 0);
    for (int t = 0; t < DAYS; ++t) {
        const double common = 0.008 * g.normal();
        for (int i = 0; i < n; ++i) x[i] += common + 0.015 * g.normal();
        for (int i = 0; i < n; ++i) {
            p[i][t] = x[i];
            if (i < 2 * real && i % 2) { gap[i] = 0.85 * gap[i] + 0.012 * g.normal(); p[i][t] = p[i - 1][t] + gap[i]; }
        }
    }
    return p;
}

// Engle-Granger: fit a = hedge * b + gap, then test whether the gap tends to close (Dickey-Fuller).
static Pair examine(const std::vector<double>& a, const std::vector<double>& b, int ia, int ib) {
    double ma = 0, mb = 0, sab = 0, sbb = 0;
    for (int t = 0; t < TRAIN; ++t) { ma += a[t] / TRAIN; mb += b[t] / TRAIN; }
    for (int t = 0; t < TRAIN; ++t) { sab += (a[t] - ma) * (b[t] - mb); sbb += (b[t] - mb) * (b[t] - mb); }
    const double h = sab / sbb, mean = ma - h * mb;
    double xx = 0, xy = 0, yy = 0, var = 0, prev = 0;
    for (int t = 0; t < TRAIN; ++t) {
        const double e = a[t] - h * b[t] - mean;
        var += e * e / TRAIN;
        if (t) { const double d = e - prev; xx += prev * prev; xy += prev * d; yy += d * d; }
        prev = e;
    }
    const double rho = xy / xx, err = std::sqrt((yy - rho * xy) / (TRAIN - 2) / xx);
    return {ia, ib, rho / err, h, mean, std::sqrt(var)};
}

struct Money { double sum = 0, squares = 0; int days = 0; void add(double x) { sum += x; squares += x * x; ++days; }
    double sharpe() const { const double m = sum / days, v = squares / days - m * m; return v > 0 ? m / std::sqrt(v) * std::sqrt(252.0) : 0; } };

// Bet on the gap closing: enter beyond two standard deviations, leave when it closes. Returns daily profit.
static std::vector<double> trade(const std::vector<double>& a, const std::vector<double>& b, const Pair& p, int from, int to, double cost) {
    std::vector<double> out;
    int side = 0;
    const double size = 1 + std::abs(p.hedge);
    for (int t = from; t < to; ++t) {
        const double z = (a[t - 1] - p.hedge * b[t - 1] - p.mean) / p.sd; // yesterday's gap decides today's position
        const int want = side == 0 ? (z > 2 ? -1 : z < -2 ? 1 : 0) : (side * z >= 0 ? 0 : side);
        const double move = (a[t] - a[t - 1]) - p.hedge * (b[t] - b[t - 1]);
        out.push_back((want * move) / size - cost * std::abs(want - side));
        side = want;
    }
    return out;
}

struct Study { double found = 0, truly = 0, in_sharpe = 0, out_sharpe = 0, out_net = 0; int traded = 0; };

static Study run_world(int stocks, int real, double bar, int top, int worlds, double cost, std::uint64_t seed) {
    Study s;
    for (int w = 0; w < worlds; ++w) {
        Rng g(seed + std::uint64_t(w));
        const auto p = market(g, stocks, real);
        std::vector<Pair> found;
        for (int i = 0; i < stocks; ++i) for (int j = i + 1; j < stocks; ++j) {
            const Pair x = examine(p[i], p[j], i, j);
            if (x.t < bar) found.push_back(x);
        }
        s.found += double(found.size()) / worlds;
        for (const Pair& x : found) s.truly += (x.b < 2 * real && x.a % 2 == 0 && x.b == x.a + 1) / double(worlds);
        std::sort(found.begin(), found.end(), [](const Pair& x, const Pair& y) { return x.t < y.t; });
        if (int(found.size()) > top) found.resize(top);
        if (found.empty()) continue;
        // An equal-weight portfolio of the best-looking pairs.
        Money in, gross, net;
        std::vector<double> d[3] = {std::vector<double>(TRAIN - 1, 0), std::vector<double>(TEST, 0), std::vector<double>(TEST, 0)};
        for (const Pair& x : found) {
            const std::vector<double> r[3] = {trade(p[x.a], p[x.b], x, 1, TRAIN, 0), trade(p[x.a], p[x.b], x, TRAIN, DAYS, 0), trade(p[x.a], p[x.b], x, TRAIN, DAYS, cost)};
            for (int k = 0; k < 3; ++k) for (std::size_t t = 0; t < r[k].size(); ++t) d[k][t] += r[k][t] / double(found.size());
        }
        for (double x : d[0]) in.add(x);
        for (double x : d[1]) gross.add(x);
        for (double x : d[2]) net.add(x);
        s.in_sharpe += in.sharpe(); s.out_sharpe += gross.sharpe(); s.out_net += net.sharpe();
        ++s.traded;
    }
    if (s.traded) { s.in_sharpe /= s.traded; s.out_sharpe /= s.traded; s.out_net /= s.traded; }
    return s;
}

static void table(std::FILE* f, int worlds) {
    std::fprintf(f, "market,bar,found,truly_paired,backtest_sharpe,later_sharpe,later_sharpe_after_costs,worlds_traded\n");
    for (int real : {0, 10})
        for (double bar : {USUAL_BAR, STRICT_BAR}) {
            const Study s = run_world(60, real, bar, 10, worlds, 0.001, 1);
            std::fprintf(f, "%s,%s,%.4f,%.4f,%.4f,%.4f,%.4f,%d\n", real ? "10 real pairs" : "no real pairs", bar == USUAL_BAR ? "usual" : "strict", s.found, s.truly, s.in_sharpe, s.out_sharpe, s.out_net, s.traded);
        }
}
static void searches(std::FILE* f, int worlds) {
    std::fprintf(f, "stocks,pairs,backtest_sharpe,later_sharpe\n");
    for (int n : {4, 8, 15, 30, 60, 100}) {
        const Study s = run_world(n, 0, 1e9, 1, worlds, 0, 77); // always trade the single best-looking pair
        std::fprintf(f, "%d,%d,%.4f,%.4f\n", n, n * (n - 1) / 2, s.in_sharpe, s.out_sharpe);
    }
}
// The bar that only 5% of searches over `pairs` unrelated pairs would pass by luck.
static void null_bar(int worlds) {
    std::vector<double> all, best;
    for (int w = 0; w < worlds; ++w) {
        Rng g(900000 + std::uint64_t(w));
        const auto p = market(g, 60, 0);
        double lowest = 0;
        for (int i = 0; i < 60; ++i) for (int j = i + 1; j < 60; ++j) { const double t = examine(p[i], p[j], i, j).t; all.push_back(t); lowest = std::min(lowest, t); }
        best.push_back(lowest);
    }
    std::sort(all.begin(), all.end()); std::sort(best.begin(), best.end());
    std::printf("5%% bar for one pair %.2f, for the best of 1,770 pairs %.2f\n", all[all.size() / 20], best[best.size() / 20]);
}

static int test() {
    int bad = 0;
    auto check = [&](bool ok, const char* what) { std::printf("%s %s\n", ok ? "ok " : "BAD", what); bad += !ok; };
    const Study none = run_world(40, 0, USUAL_BAR, 10, 40, 0, 5), some = run_world(40, 5, STRICT_BAR, 10, 40, 0, 5);
    const double rate = none.found / 780;
    check(rate > 0.03 && rate < 0.08, "about one unrelated pair in twenty passes the usual 5% bar");
    check(some.truly > 3 && some.found - some.truly < 1, "the strict bar keeps most real pairs and drops nearly all false ones");
    check(none.in_sharpe > 1 && std::abs(none.out_sharpe) < 0.5, "lucky pairs look good in the backtest and earn nothing later");
    check(some.out_sharpe > 1, "real pairs keep working");
    return bad;
}

int main(int argc, char** argv) {
    const std::string cmd = argc > 1 ? argv[1] : "";
    if (cmd == "test") return test();
    if (cmd == "null") return null_bar(400), 0;
    if (cmd == "check") return table(stdout, 3), searches(stdout, 3), 0;
    if (cmd == "run" && argc > 2) {
        for (const char* name : {"/study.csv", "/searches.csv"}) {
            std::FILE* f = std::fopen((std::string(argv[2]) + name).c_str(), "w");
            if (!f) return std::puts("cannot write results"), 1;
            (name[2] == 't' ? table : searches)(f, 300);
            std::fclose(f);
        }
        return 0;
    }
    return std::puts("usage: test | check | null | run DIR"), 1;
}
