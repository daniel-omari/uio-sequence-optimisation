"""
FSM benchmark generator.
Dataset 1 (low-diversity): only 2 outputs, forces longer UIOs.
Dataset 2 (convergent): every state has an equivalent partner, so none of them has a UIO.
Both are seeded for reproducibility.
"""

import os
import random

# Fixed seed so re-runs produce identical FSMs
SEED = 42

# Full input alphabet used by the random dataset
INPUTS = ['a', 'b', 'c', 'd', 'e', 'f']
NUM_INPUTS = 6

BASE_DIR = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
DATA_DIR = os.path.join(BASE_DIR, "data")


def write_fsm(file, fsm_id, transitions, num_states, num_outputs,
              initial_state=0, num_inputs=None, input_symbols=None):
    """Write one FSM in the format expected by the C++ solvers."""

    # Default to the full input alphabet if the caller didn't override
    if num_inputs is None:
        num_inputs = NUM_INPUTS
    if input_symbols is None:
        input_symbols = INPUTS[:num_inputs]

    num_transitions = num_states * num_inputs

    # Header line: id, |Q|, |delta|, |X|, |Y|, initial state
    file.write(f"{fsm_id} {num_states} {num_transitions} {num_inputs} {num_outputs} {initial_state}\n")

    # One line per transition (1-indexed states to match the supervisor's format)
    for state in range(num_states):
        for inp in input_symbols:
            ns, o = transitions[(state, inp)]
            file.write(f"{state + 1} {ns + 1} {inp} {o}\n")
    file.write("\n")


# DATASET 1: LOW-DIVERSITY

def generate_low_diversity(filename, sizes, fsms_per_size, num_outputs=2):
    """Random FSMs with only 2 outputs, producing longer UIOs on average."""

    rng = random.Random(SEED)
    fsm_id = 0

    with open(filename, "w", newline="\n") as f:  # same bytes on every platform
        for num_states in sizes:
            for _ in range(fsms_per_size):

                # Random next-state and output for every (state, input) pair
                transitions = {}
                for s in range(num_states):
                    for inp in INPUTS:
                        ns = rng.randint(0, num_states - 1)
                        o = rng.randint(0, num_outputs - 1)
                        transitions[(s, inp)] = (ns, o)

                write_fsm(f, fsm_id, transitions, num_states, num_outputs)
                fsm_id += 1

    total = len(sizes) * fsms_per_size
    print(f"  {filename}: {total} FSMs, sizes {sizes[0]}-{sizes[-1]}, {num_outputs} outputs")


# DATASET 2: CONVERGENT

def generate_convergent(filename, sizes, fsms_per_size, num_inputs=3, num_outputs=4):
    """
    FSMs with guaranteed equivalent state pairs (states 2k and 2k+1 share a class).
    So no state has a UIO, which stresses ST's convergence pruning vs BF's blind search.
    Limited to 3 inputs to keep BF tractable at MAX_DEPTH=10.
    """

    # Different seed from low-diversity so the two streams are independent
    rng = random.Random(SEED + 1)
    fsm_id = 0
    input_symbols = INPUTS[:num_inputs]

    with open(filename, "w", newline="\n") as f:  # same bytes on every platform
        for num_states in sizes:
            for _ in range(fsms_per_size):

                # Force even state count so every state has a partner
                if num_states % 2 == 0:
                    n = num_states
                else:
                    n = num_states + 1
                num_classes = n // 2

                # Step 1: class-level transitions, each class maps (input) -> (dest class, output)
                class_transitions = {}
                for c in range(num_classes):
                    for inp in input_symbols:
                        dest_class = rng.randint(0, num_classes - 1)
                        output = rng.randint(0, num_outputs - 1)
                        class_transitions[(c, inp)] = (dest_class, output)

                # Step 2: pick a single member of the destination class for each (class, input)
                # Both states in the source class must land on the SAME destination state (so later transitions would not distinguish them)
                class_dest_member = {}
                for c in range(num_classes):
                    for inp in input_symbols:
                        dest_class, _ = class_transitions[(c, inp)]
                        member = dest_class * 2 + rng.randint(0, 1)
                        class_dest_member[(c, inp)] = member

                # Step 3: expand to per-state transitions using the class-level decisions
                transitions = {}
                for s in range(n):
                    my_class = s // 2
                    for inp in input_symbols:
                        dest_state = class_dest_member[(my_class, inp)]
                        _, output = class_transitions[(my_class, inp)]
                        transitions[(s, inp)] = (dest_state, output)

                write_fsm(f, fsm_id, transitions, n, num_outputs,
                          num_inputs=num_inputs, input_symbols=input_symbols)
                fsm_id += 1

    total = len(sizes) * fsms_per_size
    print(f"  {filename}: {total} FSMs, sizes {sizes[0]}-{sizes[-1]}, "
          f"{num_inputs} inputs, {num_outputs} outputs, every state in an equivalent pair")


# MAIN

def main():
    os.makedirs(DATA_DIR, exist_ok=True)

    # Same size range as the high_diversity set for direct comparison
    LD_SIZES = list(range(10, 201, 5))
    LD_PER_SIZE = 50

    # Smaller sizes for convergent so BF stays feasible at MAX_DEPTH=10
    CONV_SIZES = list(range(4, 31, 2))
    CONV_PER_SIZE = 50

    print("Generating benchmark FSM datasets...\n")

    print(f"Low-Diversity: sizes {LD_SIZES[0]}-{LD_SIZES[-1]} (step 5), "
          f"{len(LD_SIZES)} groups x {LD_PER_SIZE} = {len(LD_SIZES)*LD_PER_SIZE} FSMs")
    generate_low_diversity(
        os.path.join(DATA_DIR, "low_diversity_fsms.txt"),
        LD_SIZES, LD_PER_SIZE, num_outputs=2
    )

    print()
    print(f"Convergent: sizes {CONV_SIZES[0]}-{CONV_SIZES[-1]} (step 2), "
          f"{len(CONV_SIZES)} groups x {CONV_PER_SIZE} = {len(CONV_SIZES)*CONV_PER_SIZE} FSMs")
    generate_convergent(
        os.path.join(DATA_DIR, "convergent_fsms.txt"),
        CONV_SIZES, CONV_PER_SIZE, num_inputs=3, num_outputs=4
    )

    print("\nDone! Generated datasets:")
    print("  - low_diversity_fsms.txt  (6 inputs, 2 outputs)")
    print("  - convergent_fsms.txt     (3 inputs, 4 outputs, every state in an equivalent pair)")


if __name__ == "__main__":
    main()
