import csv
import os
from collections import defaultdict

# --- CONFIGURATION ---
BENCHMARK_FILE = "C:/Users/armag/Desktop/Final Project/benchmark_files/fsms.txt"
ST_FILE = "C:/Users/armag/Desktop/Final Project/results/csv_files/successorTree_analytics.csv"
BF_FILE = "C:/Users/armag/Desktop/Final Project/results/csv_files/bruteforce_analytics.csv"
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

def parse_csv_sequential(filename, ordered_sizes, mode="ST"):
    # Key = (NumStates, SeqLength)
    stats = defaultdict(lambda: {'total_cost': 0, 'count': 0})
    
    print(f"Processing {filename}...")
    
    current_fsm_index = -1
    last_seen_id = -999 # Impossible ID to start
    
    with open(filename, 'r') as f:
        reader = csv.DictReader(f)
        
        for row in reader:
            try:
                row_id = int(row['FSM_ID'])
                
                # DETECT NEW FSM:
                # If the ID changes (e.g. 0 -> 1, or 99 -> 0), we move to next size in list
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
                
                if mode == "ST":
                    cost = int(row['NodesExpanded'])
                else:
                    cost = int(row['SequencesTested'])
                
                key = (num_states, seq_len)
                stats[key]['total_cost'] += cost
                stats[key]['count'] += 1
                
            except (ValueError, IndexError):
                continue
                
    return stats

def main():
    # 1. Get the list of sizes (e.g. [10, 10, ... 200, 200])
    ordered_sizes = get_ordered_fsm_sizes()
    
    if not ordered_sizes:
        print("Error: No FSMs found.")
        return

    # 2. Process Data
    st_data = parse_csv_sequential(ST_FILE, ordered_sizes, mode="ST")
    bf_data = parse_csv_sequential(BF_FILE, ordered_sizes, mode="BF")
    
    # 3. Export
    print(f"Writing corrected data to {OUTPUT_FILE}...")
    
    all_keys = sorted(set(st_data.keys()) | set(bf_data.keys()))
    
    with open(OUTPUT_FILE, 'w', newline='') as f:
        writer = csv.writer(f)
        
        writer.writerow([
            "FSM_Size_States", 
            "Sequence_Length", 
            "ST_Avg_Nodes", 
            "BF_Avg_Sequences", 
            "Efficiency_Ratio",
            "Sample_Count"
        ])
        
        for num_states, seq_len in all_keys:
            key = (num_states, seq_len)
            
            st = st_data.get(key, {'total_cost': 0, 'count': 0})
            bf = bf_data.get(key, {'total_cost': 0, 'count': 0})
            
            st_avg = st['total_cost'] / st['count'] if st['count'] > 0 else 0
            bf_avg = bf['total_cost'] / bf['count'] if bf['count'] > 0 else 0
            
            ratio = bf_avg / st_avg if st_avg > 0 else 0
            
            if st['count'] > 0 or bf['count'] > 0:
                writer.writerow([
                    num_states,
                    seq_len,
                    f"{st_avg:.2f}",
                    f"{bf_avg:.2f}",
                    f"{ratio:.2f}",
                    max(st['count'], bf['count'])
                ])

    print("Done! This data should now have rows for 10, 15, ..., 200 states.")

if __name__ == "__main__":
    main()