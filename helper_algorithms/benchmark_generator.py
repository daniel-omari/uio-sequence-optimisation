"""
benchmark_generator.py

Generates the main scaling benchmark: fsms.txt
Structure: 39 size groups (10 → 200 states, step 5), 100 FSMs per group.
FSM IDs cycle 0-99 within each group (the data_summary_generator uses file
order + the fsms.txt header sizes to pair IDs to sizes, so cycling is fine).
Total: 3,900 FSMs, ~1.2M state rows when benchmarked.

This recreates the original benchmark that was lost during testing.
"""

import random

# Fixed seed for reproducibility
SEED = 42
random.seed(SEED)

INPUTS = ['a', 'b', 'c', 'd', 'e', 'f']
NUM_INPUTS = 6
NUM_OUTPUTS = 6

SIZES = list(range(10, 201, 5))   # 10, 15, 20, ..., 200  (39 sizes)
FSMS_PER_SIZE = 100
OUTPUT_FILE = "../benchmark_files/fsms.txt"


def generate_random_fsm(fsm_id, num_states):
    """
    Generates a fully-connected random FSM (all transitions defined).
    Outputs are random integers 0..NUM_OUTPUTS-1.
    Returns a list of transition tuples: (src, next_state, input_sym, output).
    """
    transitions = {}
    for s in range(num_states):
        for inp in INPUTS:
            next_s = random.randint(0, num_states - 1)
            out = random.randint(0, NUM_OUTPUTS - 1)
            transitions[(s, inp)] = (next_s, out)
    return transitions


def write_fsm(f, fsm_id, transitions, num_states):
    num_transitions = num_states * NUM_INPUTS
    f.write(f"{fsm_id} {num_states} {num_transitions} {NUM_INPUTS} {NUM_OUTPUTS} 0\n")
    for s in range(num_states):
        for inp in INPUTS:
            ns, out = transitions[(s, inp)]
            # 1-indexed states to match C++ parser expectation
            f.write(f"{s + 1} {ns + 1} {inp} {out}\n")
    f.write("\n")  # FSM separator


def main():
    total_fsms = len(SIZES) * FSMS_PER_SIZE
    print(f"Generating {total_fsms} FSMs ({len(SIZES)} sizes × {FSMS_PER_SIZE} per size)...")
    print(f"Output: {OUTPUT_FILE}")

    with open(OUTPUT_FILE, "w") as f:
        for num_states in SIZES:
            for k in range(FSMS_PER_SIZE):
                fsm_id = k  # IDs cycle 0-99 within each size group
                transitions = generate_random_fsm(fsm_id, num_states)
                write_fsm(f, fsm_id, transitions, num_states)

    print(f"Done. {total_fsms} FSMs written to {OUTPUT_FILE}")


if __name__ == "__main__":
    main()
