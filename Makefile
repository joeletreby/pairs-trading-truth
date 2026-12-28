# ffp-contract=off keeps the arithmetic identical in both languages.
CXXFLAGS ?= -O3 -std=c++20 -Wall -Wextra -Wpedantic -ffp-contract=off

all: pairs_trading_truth_cpp pairs_trading_truth_rs
pairs_trading_truth_cpp: $(wildcard cpp/*)
	$(CXX) $(CXXFLAGS) cpp/main.cpp -o $@
pairs_trading_truth_rs: $(wildcard rust/src/*)
	cd rust && cargo build --release -q && cp target/release/pairs-trading-truth ../pairs_trading_truth_rs
results: pairs_trading_truth_cpp
	./pairs_trading_truth_cpp run results
	python3 scripts/plot.py
# Unit tests in each language, then both programs must print exactly the same numbers.
test: all
	./pairs_trading_truth_cpp test
	cd rust && cargo test --release -q
	./pairs_trading_truth_cpp check > /tmp/pairs_trading_truth_cpp.txt
	./pairs_trading_truth_rs check > /tmp/pairs_trading_truth_rs.txt
	diff /tmp/pairs_trading_truth_cpp.txt /tmp/pairs_trading_truth_rs.txt && echo "C++ and Rust agree"
clean:
	rm -rf pairs_trading_truth_cpp pairs_trading_truth_rs rust/target
.PHONY: all results test clean
