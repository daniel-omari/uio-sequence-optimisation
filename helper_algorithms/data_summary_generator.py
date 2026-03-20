"""
Data Summary Generator — Multi-Dataset Version
================================================
Reads per-state CSV results from both algorithms and produces summary CSVs
aggregated by (FSM_Size, Sequence_Length).

Supports three datasets:
  1. Supervisor's random FSMs      (fsms.txt / 6 outputs)
  2. Low-diversity FSMs            (low_diversity_fsms.txt / 2 outputs)
  3. Convergent FSMs               (convergent_fsms.txt / equivalent pairs)

Each dataset produces its own summary CSV. A combined "all_summaries.csv" is also
generated with a Dataset column for easy cross-dataset comparison.

Usage:
    python data_summary_generator.py
"""

import csv
import os
from collections import defaultdict

# --- CONFIGURATION ---
# Base paths (update these if your directory structure differs)
BASE_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BENCHMARK_DIR = os.path.join(BASE_DIR, "benchmark_files")
RESULTS_DIR = os.path.join(BASE_DIR, "results")
OUTPUT_DIR = os.path.join(RESULTS_DIR, "csv_files")

# Dataset definitions: (label, benchmark_file, st_csv, bf_csv, output_csv)
DATASETS = [
    {
        "label": "Random-6out",
        "benchmark": os.path.join(BENCHMARK_DIR, "fsms.txt"),
        "st_csv": os.path.join(RESULTS_DIR, "successorTree_analytics.csv"),
        "bf_csv": os.path.join(RESULTS_DIR, "bruteforce_analytics.csv"),
        "output": os.path.join(OUTPUT_DIR, "summary.csv"),
    },
    {
        "label": "LowDiversity-2out",
        "benchmark": os.path.join(BENCHMARK_DIR, "low_diversity_fsms.txt"),
        "st_csv": os.path.join(RESULTS_DIR, "low_diversity_st_analytics.csv"),
        "bf_csv": os.path.join(RESULTS_DIR, "low_diversity_bf_analytics.csv"),
        "output": os.path.join(OUTPUT_DIR, "low_diversity_summary.csv"),
    },
    {
        "label": "Convergent",
        "benchmark": os.path.join(BENCHMARK_DIR, "convergent_fsms.txt"),
        "st_csv": os.path.join(RESULTS_DIR, "convergent_st_analytics.csv"),
        "bf_csv": os.path.join(RESULTS_DIR, "convergent_bf_analytics.csv"),
        "output": os.path.join(OUTPUT_DIR, "convergent_summary.csv"),
    },
]

COMBINED_OUTPUT = os.path.join(OUTPUT_DIR, "all_summaries.csv")

SUMMARY_HEADER = [
    "FSM_Size_States",
    "Sequence_Length",
    "ST_Avg_Nodes",
    "BF_Avg_Nodes",
    "Node_Efficiency_Ratio",
    "ST_Avg_Sequences",
    "BF_Avg_Sequences",
    "Sequence_Efficiency_Ratio",
    "ST_Avg_Rivals",
    "BF_Avg_Rivals",
    "Rival_Efficiency_Ratio",
    "ST_Avg_Pruned",
    "ST_Avg_TimeMs",
    "BF_Avg_TimeMs",
    "Time_Speedup",
    "Sample_Count",
    # Additional metrics for convergent analysis
    "Found_Count",
    "NotFound_Count",
    "MemLimit_Count",
]


def get_tokens(filename):
    """Generator to read tokens one by one."""
    with open(filename, 'r') as f:
        for line in f:
            for token in line.split():
                yield token


def get_ordered_fsm_sizes(filename):
    """Returns a list of FSM sizes in file order."""
    print(f"  Reading FSM sizes from {os.path.basename(filename)}...")
    sizes = []
    tokens = get_tokens(filename)
    try:
        while True:
            _ = next(tokens)            # ID
            num_states = int(next(tokens))
            num_transitions = int(next(tokens))
            _ = next(tokens)            # inputs
            _ = next(tokens)            # outputs
            _ = next(tokens)            # initial
            sizes.append(num_states)
            for _ in range(num_transitions * 4):
                next(tokens)
    except StopIteration:
        pass
    print(f"  Found {len(sizes)} FSMs.")
    return sizes


def parse_csv_sequential(filename, ordered_sizes):
    """
    Parse algorithm CSV results.
    Returns stats keyed by (NumStates, SeqLength) and outcome counts.
    """
    stats = defaultdict(lambda: {
        'total_nodes': 0,
        'total_sequences': 0,
        'total_rivals': 0,
        'total_pruned': 0,
        'total_time_ms': 0.0,
        'count': 0,
        'found': 0,
        'not_found': 0,
        'mem_limit': 0,
    })

    if not os.path.exists(filename):
        print(f"  WARNING: {os.path.basename(filename)} not found, skipping.")
        return stats

    print(f"  Processing {os.path.basename(filename)}...")

    current_fsm_index = -1
    last_seen_id = -999

    with open(filename, 'r') as f:
        reader = csv.DictReader(f)
        for row in reader:
            try:
                row_id = int(row['FSM_ID'])
                if row_id != last_seen_id:
                    current_fsm_index += 1
                    last_seen_id = row_id
                    if current_fsm_index >= len(ordered_sizes):
                        print("  Warning: More FSMs in CSV than in benchmark file.")
                        break

                num_states = ordered_sizes[current_fsm_index]
                seq_len = int(row['SeqLength'])
                outcome = row.get('Outcome', 'Found')

                nodes = int(row['NodesExpanded'])
                sequences = int(row['SequencesTested'])

                rivals_str = row.get('RivalComparisons', '0')
                rivals = int(rivals_str) if rivals_str not in ('-', '') else 0

                pruned_str = row.get('PrunedBranches', '0')
                pruned = int(pruned_str) if pruned_str not in ('-', '') else 0

                time_str = row.get('TimeMs', '0')
                time_ms = float(time_str) if time_str not in ('-', '') else 0.0

                key = (num_states, seq_len)
                stats[key]['total_nodes'] += nodes
                stats[key]['total_sequences'] += sequences
                stats[key]['total_rivals'] += rivals
                stats[key]['total_pruned'] += pruned
                stats[key]['total_time_ms'] += time_ms
                stats[key]['count'] += 1

                if outcome == 'Found':
                    stats[key]['found'] += 1
                elif outcome == 'NotFound':
                    stats[key]['not_found'] += 1
                elif outcome == 'MemLimit':
                    stats[key]['mem_limit'] += 1

            except (ValueError, IndexError, KeyError):
                continue

    return stats


def compute_summary_rows(st_data, bf_data):
    """Compute summary rows from ST and BF stats."""
    all_keys = sorted(set(st_data.keys()) | set(bf_data.keys()))
    rows = []

    for key in all_keys:
        num_states, seq_len = key
        st = st_data.get(key, {
            'total_nodes': 0, 'total_sequences': 0, 'total_rivals': 0,
            'total_pruned': 0, 'total_time_ms': 0.0, 'count': 0,
            'found': 0, 'not_found': 0, 'mem_limit': 0
        })
        bf = bf_data.get(key, {
            'total_nodes': 0, 'total_sequences': 0, 'total_rivals': 0,
            'total_pruned': 0, 'total_time_ms': 0.0, 'count': 0,
            'found': 0, 'not_found': 0, 'mem_limit': 0
        })

        if st['count'] == 0 and bf['count'] == 0:
            continue

        def safe_avg(total, count):
            return total / count if count > 0 else 0

        def safe_ratio(numerator, denominator):
            return numerator / denominator if denominator > 0 else 0

        st_avg_nodes = safe_avg(st['total_nodes'], st['count'])
        bf_avg_nodes = safe_avg(bf['total_nodes'], bf['count'])

        st_avg_seqs = safe_avg(st['total_sequences'], st['count'])
        bf_avg_seqs = safe_avg(bf['total_sequences'], bf['count'])

        st_avg_rivals = safe_avg(st['total_rivals'], st['count'])
        bf_avg_rivals = safe_avg(bf['total_rivals'], bf['count'])

        st_avg_pruned = safe_avg(st['total_pruned'], st['count'])

        st_avg_time = safe_avg(st['total_time_ms'], st['count'])
        bf_avg_time = safe_avg(bf['total_time_ms'], bf['count'])

        # Use max of both counts for outcome tracking
        total_count = max(st['count'], bf['count'])
        # Outcome counts — take from whichever has data (should be same for both)
        found = max(st.get('found', 0), bf.get('found', 0))
        not_found = max(st.get('not_found', 0), bf.get('not_found', 0))
        mem_limit = max(st.get('mem_limit', 0), bf.get('mem_limit', 0))

        rows.append([
            num_states,
            seq_len,
            f"{st_avg_nodes:.2f}",
            f"{bf_avg_nodes:.2f}",
            f"{safe_ratio(bf_avg_nodes, st_avg_nodes):.2f}",
            f"{st_avg_seqs:.2f}",
            f"{bf_avg_seqs:.2f}",
            f"{safe_ratio(bf_avg_seqs, st_avg_seqs):.2f}",
            f"{st_avg_rivals:.2f}",
            f"{bf_avg_rivals:.2f}",
            f"{safe_ratio(bf_avg_rivals, st_avg_rivals):.2f}",
            f"{st_avg_pruned:.2f}",
            f"{st_avg_time:.4f}",
            f"{bf_avg_time:.4f}",
            f"{safe_ratio(bf_avg_time, st_avg_time):.2f}",
            total_count,
            found,
            not_found,
            mem_limit,
        ])

    return rows


def write_summary(filename, rows):
    """Write a single summary CSV."""
    os.makedirs(os.path.dirname(filename), exist_ok=True)
    with open(filename, 'w', newline='') as f:
        writer = csv.writer(f)
        writer.writerow(SUMMARY_HEADER)
        writer.writerows(rows)


def main():
    os.makedirs(OUTPUT_DIR, exist_ok=True)
    combined_rows = []

    for ds in DATASETS:
        label = ds["label"]
        print(f"\n{'='*60}")
        print(f"Processing: {label}")
        print(f"{'='*60}")

        if not os.path.exists(ds["benchmark"]):
            print(f"  Benchmark file not found: {ds['benchmark']}")
            print(f"  Skipping {label}.")
            continue

        ordered_sizes = get_ordered_fsm_sizes(ds["benchmark"])
        if not ordered_sizes:
            print(f"  No FSMs found in benchmark file. Skipping.")
            continue

        st_data = parse_csv_sequential(ds["st_csv"], ordered_sizes)
        bf_data = parse_csv_sequential(ds["bf_csv"], ordered_sizes)

        if not st_data and not bf_data:
            print(f"  No CSV results found for {label}. Skipping summary.")
            continue

        rows = compute_summary_rows(st_data, bf_data)
        write_summary(ds["output"], rows)
        print(f"  Wrote {len(rows)} rows to {os.path.basename(ds['output'])}")

        # Add to combined with dataset label
        for row in rows:
            combined_rows.append([label] + row)

    # Write combined summary
    if combined_rows:
        with open(COMBINED_OUTPUT, 'w', newline='') as f:
            writer = csv.writer(f)
            writer.writerow(["Dataset"] + SUMMARY_HEADER)
            writer.writerows(combined_rows)
        print(f"\nCombined summary: {len(combined_rows)} rows → {os.path.basename(COMBINED_OUTPUT)}")

    print("\nDone!")


if __name__ == "__main__":
    main()
