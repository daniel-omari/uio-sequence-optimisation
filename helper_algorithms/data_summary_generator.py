import csv
import os
from collections import defaultdict

# --- CONFIGURATION ---
BENCHMARK_FILE = "C:/Users/armag/Desktop/Final Project/benchmark_files/fsms.txt"
ST_FILE = "C:/Users/armag/Desktop/Final Project/results/successorTree_analytics.csv"
BF_FILE = "C:/Users/armag/Desktop/Final Project/results/bruteforce_analytics.csv"
OUTPUT_FILE = "C:/Users/armag/Desktop/Final Project/results/csv_files/summary.csv"

def get_tokens(filename):
    """Generator to read tokens one by one (ignores newlines)."""
    with open(filename, 'r') as f:
        for line in f:
            for token in line.split():
                yield token

def get_ordered_fsm_sizes():
    """
    Returns a LIST of sizes in the exact order they appear in the file.
    e.g., [10, 10, ..., 10, 15, ..., 200, 200]
    """
    print("Reading FSM sizes sequentially...")
    sizes = []
    tokens = get_tokens(BENCHMARK_FILE)

    try:
        while True:
            # Header: ID States Transitions Inputs Outputs Initial
            _ = next(tokens) # ID (Ignore, since it duplicates)
            num_states = int(next(tokens))
            num_transitions = int(next(tokens))
            _ = next(tokens)
            _ = next(tokens)
            _ = next(tokens)

            sizes.append(num_states)

            # Skip transitions
            for _ in range(num_transitions * 4):
                next(tokens)

    except StopIteration:
        pass

    print(f"Found {len(sizes)} FSMs in total.")
    return sizes

def parse_csv_sequential(filename, ordered_sizes):
    """
    Parse CSV with the new unified column format:
    FSM_ID,State,Outcome,SeqLength,NodesExpanded,SequencesTested,RivalComparisons,PrunedBranches,TimeMs,UIO_Sequence

    Returns stats keyed by (NumStates, SeqLength) with all metrics accumulated.
    """
    stats = defaultdict(lambda: {
        'total_nodes': 0,
        'total_sequences': 0,
        'total_rivals': 0,
        'total_pruned': 0,
        'total_time_ms': 0.0,
        'count': 0
    })

    print(f"Processing {filename}...")

    current_fsm_index = -1
    last_seen_id = -999 # Impossible ID to start

    with open(filename, 'r') as f:
        reader = csv.DictReader(f)

        for row in reader:
            try:
                row_id = int(row['FSM_ID'])

                # DETECT NEW FSM:
                if row_id != last_seen_id:
                    current_fsm_index += 1
                    last_seen_id = row_id

                    # Safety check
                    if current_fsm_index >= len(ordered_sizes):
                        print("Warning: More FSMs in CSV than in text file?")
                        break

                # Get the correct size from our ordered list
                num_states = ordered_sizes[current_fsm_index]
                seq_len = int(row['SeqLength'])

                nodes = int(row['NodesExpanded'])
                sequences = int(row['SequencesTested'])

                # RivalComparisons and TimeMs may be '-' for old data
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

            except (ValueError, IndexError, KeyError):
                continue

    return stats

def main():
    # 1. Get the list of sizes (e.g. [10, 10, ... 200, 200])
    ordered_sizes = get_ordered_fsm_sizes()

    if not ordered_sizes:
        print("Error: No FSMs found.")
        return

    # 2. Process Data
    st_data = parse_csv_sequential(ST_FILE, ordered_sizes)
    bf_data = parse_csv_sequential(BF_FILE, ordered_sizes)

    # 3. Export
    print(f"Writing corrected data to {OUTPUT_FILE}...")

    all_keys = sorted(set(st_data.keys()) | set(bf_data.keys()))

    with open(OUTPUT_FILE, 'w', newline='') as f:
        writer = csv.writer(f)

        writer.writerow([
            "FSM_Size_States",
            "Sequence_Length",
            # Nodes expanded (popped from queue) — directly comparable
            "ST_Avg_Nodes",
            "BF_Avg_Nodes",
            "Node_Efficiency_Ratio",
            # Sequences tested (child branches evaluated) — directly comparable
            "ST_Avg_Sequences",
            "BF_Avg_Sequences",
            "Sequence_Efficiency_Ratio",
            # Rival comparisons — most granular comparable metric
            "ST_Avg_Rivals",
            "BF_Avg_Rivals",
            "Rival_Efficiency_Ratio",
            # Pruning (successor tree only)
            "ST_Avg_Pruned",
            # Timing
            "ST_Avg_TimeMs",
            "BF_Avg_TimeMs",
            "Time_Speedup",
            # Sample size
            "Sample_Count"
        ])

        for num_states, seq_len in all_keys:
            key = (num_states, seq_len)

            st = st_data.get(key, {'total_nodes': 0, 'total_sequences': 0, 'total_rivals': 0, 'total_pruned': 0, 'total_time_ms': 0.0, 'count': 0})
            bf = bf_data.get(key, {'total_nodes': 0, 'total_sequences': 0, 'total_rivals': 0, 'total_pruned': 0, 'total_time_ms': 0.0, 'count': 0})

            if st['count'] == 0 and bf['count'] == 0:
                continue

            st_avg_nodes = st['total_nodes'] / st['count'] if st['count'] > 0 else 0
            bf_avg_nodes = bf['total_nodes'] / bf['count'] if bf['count'] > 0 else 0
            node_ratio = bf_avg_nodes / st_avg_nodes if st_avg_nodes > 0 else 0

            st_avg_seqs = st['total_sequences'] / st['count'] if st['count'] > 0 else 0
            bf_avg_seqs = bf['total_sequences'] / bf['count'] if bf['count'] > 0 else 0
            seq_ratio = bf_avg_seqs / st_avg_seqs if st_avg_seqs > 0 else 0

            st_avg_rivals = st['total_rivals'] / st['count'] if st['count'] > 0 else 0
            bf_avg_rivals = bf['total_rivals'] / bf['count'] if bf['count'] > 0 else 0
            rival_ratio = bf_avg_rivals / st_avg_rivals if st_avg_rivals > 0 else 0

            st_avg_pruned = st['total_pruned'] / st['count'] if st['count'] > 0 else 0

            st_avg_time = st['total_time_ms'] / st['count'] if st['count'] > 0 else 0
            bf_avg_time = bf['total_time_ms'] / bf['count'] if bf['count'] > 0 else 0
            time_speedup = bf_avg_time / st_avg_time if st_avg_time > 0 else 0

            writer.writerow([
                num_states,
                seq_len,
                f"{st_avg_nodes:.2f}",
                f"{bf_avg_nodes:.2f}",
                f"{node_ratio:.2f}",
                f"{st_avg_seqs:.2f}",
                f"{bf_avg_seqs:.2f}",
                f"{seq_ratio:.2f}",
                f"{st_avg_rivals:.2f}",
                f"{bf_avg_rivals:.2f}",
                f"{rival_ratio:.2f}",
                f"{st_avg_pruned:.2f}",
                f"{st_avg_time:.4f}",
                f"{bf_avg_time:.4f}",
                f"{time_speedup:.2f}",
                max(st['count'], bf['count'])
            ])

    print("Done! This data should now have rows for 10, 15, ..., 200 states.")

if __name__ == "__main__":
    main()
