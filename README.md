# UIO Sequences for Finite State Machines

[![CI](https://github.com/daniel-omari/uio-sequence-optimisation/actions/workflows/ci.yml/badge.svg)](https://github.com/daniel-omari/uio-sequence-optimisation/actions/workflows/ci.yml)

Source code and benchmark data accompanying the Lancaster University year 3 dissertation project on computing Unique Input/Output (UIO) sequences for deterministic finite state machines. Two algorithms are implemented and compared: a Brute-Force breadth-first search (`bruteForce.cpp`) and a Successor Tree search with incremental rival tracking and convergence pruning (`successorTree.cpp`).

A UIO sequence is an input sequence whose outputs only one state of the machine can produce. Testers use them to check which state a system is in when they can't look inside it.

## Key results

Both algorithms searched for the shortest UIO of every state, up to 10 inputs long:

| Dataset | Searches | Brute force | Successor tree | Speedup | Fewer rival comparisons |
|---|---|---|---|---|---|
| High diversity (6 outputs) | 1,228,500 | 8.59 s | 5.24 s | 1.6x | 20.2% |
| Low diversity (2 outputs) | 204,750 | 119.31 s | 13.45 s | 8.9x | 94.2% |
| Convergent (worst case) | 11,900 | 174.80 s | 0.029 s | about 6,000x | 99.998% |

- **Up to 6,000x faster.** On the convergent dataset the mean speedup per state was around
  81,000x. Brute force has to try every sequence, and the successor tree can tell after the
  first input that none of them will work.
- **It settles cases brute force can't.** In the low-diversity dataset, brute force ran out
  of its 500,000-node memory pool on 752 states. The successor tree proved that no UIO
  exists for any of them, each in a single search node.
- **Same answers.** Wherever brute force finished, both algorithms found the same UIOs.

## Contents

```
.
├── README.md
├── Project Proposal.pdf            initial project proposal
├── UIO Generation for FSMs Project Report.pdf   full dissertation report
├── FSM Comparison Datasheet.xlsx   aggregated results and charts
├── source/
│   ├── bruteForce.cpp             brute-force BFS
│   ├── successorTree.cpp          successor tree search
│   └── helper_algorithms/
│       ├── fsm_generator.py           regenerates the two supplementary datasets
│       └── data_summary_generator.py  aggregates per-state CSVs by (size, seq length)
├── data/                          FSM input datasets
│   ├── high_diversity_fsms.txt    supervisor's dataset, 6 outputs, sizes 10..200 (step 5)
│   ├── low_diversity_fsms.txt     2 outputs, sizes 10..200 (step 5)
│   └── convergent_fsms.txt        equivalent-pair FSMs, sizes 4..30 (step 2)
├── results/                       per-run CSVs are written here
│   └── csv_files/                 aggregated summaries go here
├── tests/                         checks on the solvers, generator and published results
└── timings.txt                    wall-clock time of each of the six benchmark runs
```

All file paths used in the code are relative to the project root, so every command below is meant to be run from this directory.

## Requirements

- A C++17 compiler (tested with `g++` 11+ on both Linux and MinGW on Windows).
- Python 3.8+ (standard library only, no third-party packages).

## Build

```
g++ -O3 -DNDEBUG -march=native -std=c++17 source/bruteForce.cpp -o bruteForce
g++ -O3 -DNDEBUG -march=native -std=c++17 source/successorTree.cpp -o successorTree
```

The three flags used for benchmarking are `-O3` (full optimisation), `-DNDEBUG` (disables assertions), and `-march=native` (enables all instruction-set extensions supported by the host CPU). All measurements reported in the dissertation were taken from binaries built with these exact flags.

## Reproducing the benchmarks

There are three datasets. The supervisor's `high_diversity_fsms.txt` is shipped as-is; the other two are regenerated from a fixed seed.

### Step 1 (optional): regenerate the two supplementary datasets

```
cd source/helper_algorithms
python fsm_generator.py
cd ../..
```

`fsm_generator.py` uses two deterministic seeds:

- **SEED = 42** for `low_diversity_fsms.txt` (1,950 FSMs, 50 per size, 2 outputs).
- **SEED + 1 = 43** for `convergent_fsms.txt` (700 FSMs, 50 per size, 3 inputs, 4 outputs). Every state has a partner that behaves identically, so no state has a UIO..

Running the script on any platform with Python 3 will produce byte-identical files to the ones shipped in `data/`.

### Step 2: run both algorithms on each dataset

```
mkdir -p results/csv_files

./bruteForce    data/high_diversity_fsms.txt                results/bruteforce_analytics.csv
./successorTree data/high_diversity_fsms.txt                results/successorTree_analytics.csv

./bruteForce    data/low_diversity_fsms.txt  results/low_diversity_bf_analytics.csv
./successorTree data/low_diversity_fsms.txt  results/low_diversity_st_analytics.csv

./bruteForce    data/convergent_fsms.txt     results/convergent_bf_analytics.csv
./successorTree data/convergent_fsms.txt     results/convergent_st_analytics.csv
```

If the two CLI arguments are omitted the algorithms default to `data/high_diversity_fsms.txt` and write to `results/bruteforce_analytics.csv` or `results/successorTree_analytics.csv` respectively.

Run order does not matter. The six runs are independent.

### Step 3: build the aggregated summaries

```
cd source/helper_algorithms
python data_summary_generator.py
cd ../..
```

This parses every CSV in `results/` and writes the aggregated summaries into `results/csv_files/`.

## Expected outputs

After step 2, `results/` should contain six CSVs, one per (algorithm, dataset) pair:

```
results/
├── bruteforce_analytics.csv             supervisor's dataset, BF
├── successorTree_analytics.csv          supervisor's dataset, ST
├── low_diversity_bf_analytics.csv
├── low_diversity_st_analytics.csv
├── convergent_bf_analytics.csv
└── convergent_st_analytics.csv
```

Each row corresponds to one (FSM, state) pair with the columns:

```
FSM_ID, State, Outcome, SeqLength, NodesExpanded, SequencesTested,
RivalComparisons, PrunedBranches, TimeMs, UIO_Sequence
```

`Outcome` is one of `Found`, `NotFound`, or `MemLimit`. `PrunedBranches` is only populated by the Successor Tree; it appears as `-` in Brute-Force rows.

After step 3, `results/csv_files/` should contain four aggregated summary CSVs:

```
results/csv_files/
├── summary.csv                     supervisor's dataset
├── low_diversity_summary.csv
├── convergent_summary.csv
└── all_summaries.csv               all three datasets concatenated with a Dataset column
```

Each summary row is keyed by (`FSM_Size_States`, `Sequence_Length`) and reports mean nodes, sequences, rival comparisons, pruned branches, and wall-clock time for both algorithms, along with the BF/ST efficiency ratios.

The ratios compare rows with the same sequence length. Where the two algorithms stop at different depths, as on the convergent dataset, each gets its own row and the ratio is 0. Use the per-run CSVs to compare those.

## Tests

```
pip install pytest
python -m pytest
```

The tests build both solvers and rerun part of each dataset. Every column except the timings has to match the published CSVs, and every sequence found is checked by a separate UIO checker written in Python. They also compare both solvers with an exhaustive search on small random machines, and check that the generator still produces the shipped datasets byte for byte.

## Parameters

Two tunable constants live at the top of both C++ files:

- `MAX_DEPTH` (default 10): maximum input-sequence length the search will consider before giving up.
- `POOL_SIZE` (default 500,000): upper bound on the BFS node pool; when reached, the search exits with an outcome of `MemLimit`.

Both values were chosen to keep runs tractable on commodity hardware while still pushing brute force to its limits. Changing either constant requires rebuilding.

## Notes on reproducibility

- Exact timings vary between machines and runs. The relative trends reported in the dissertation (Brute-Force grows combinatorially, Successor Tree grows polynomially on the random set and stays near-constant on the convergent set) are stable across reasonable hardware.
- The FSM generator is fully deterministic for a given seed. Re-running `fsm_generator.py` always produces the same datasets.
- The C++ code is single-threaded and has no dependence on wall-clock time, OS scheduling, or RNG, so the per-run CSVs are identical across machines in every column except `TimeMs`.

## License

Released under the MIT License. See `LICENSE`.
