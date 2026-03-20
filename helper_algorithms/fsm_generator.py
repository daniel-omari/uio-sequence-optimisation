"""
FSM Benchmark Generator for UIO Dissertation
=============================================
Generates two supplementary benchmark datasets to complement the supervisor's
random-6-output dataset (fsms.txt). Each dataset is designed to stress a different
aspect of the Brute Force vs Successor Tree comparison.

Dataset 1: LOW-DIVERSITY (2 outputs)
    Random fully-connected FSMs with only 2 distinct outputs (vs 6 in the supervisor's set).
    Fewer outputs → harder to distinguish states → longer UIOs → deeper BFS searches.
    This amplifies the wall-clock speedup from ST's incremental rival tracking because
    the per-node cost saving compounds over more BFS levels.

Dataset 2: CONVERGENT (guaranteed no-UIO states)
    FSMs where states are organised into equivalence classes — all states within a class
    share identical transition structure and outputs (modulo remapping within the class).
    This guarantees that states within the same class have no UIO, forcing both algorithms
    to do an exhaustive search (up to MAX_DEPTH). This is the scenario where ST's convergence
    pruning should provide a measurable advantage — it can detect equivalent branches early
    and prune them, while BF must blindly exhaust the entire search space.

Both datasets use the same size scaling as the supervisor's set (10–200, step 5) for
direct comparison, but with fewer FSMs per size (50) to keep runtimes manageable.

Reproducibility: All datasets use seed 42.
"""

import random

SEED = 42
INPUTS = ['a', 'b', 'c', 'd', 'e', 'f']
NUM_INPUTS = 6


def write_fsm(file, fsm_id, transitions, num_states, num_outputs,
              initial_state=0, num_inputs=None, input_symbols=None):
    """Write a single FSM in the format expected by the C++ solvers."""
    if num_inputs is None:
        num_inputs = NUM_INPUTS
    if input_symbols is None:
        input_symbols = INPUTS[:num_inputs]
    num_transitions = num_states * num_inputs
    file.write(f"{fsm_id} {num_states} {num_transitions} {num_inputs} {num_outputs} {initial_state}\n")
    for state in range(num_states):
        for inp in input_symbols:
            ns, o = transitions[(state, inp)]
            file.write(f"{state + 1} {ns + 1} {inp} {o}\n")
    file.write("\n")


# =============================================================================
# DATASET 1: LOW-DIVERSITY — Random FSMs with 2 outputs
# =============================================================================
def generate_low_diversity(filename, sizes, fsms_per_size, num_outputs=2):
    """
    Random fully-connected FSMs with reduced output alphabet.

    With only 2 outputs vs. 6, the probability of two states producing the same
    output on a given input rises from 1/6 to 1/2. This means:
      - Length-1 UIOs become rare (only ~50% chance of unique output per input)
      - Length-2 and length-3 UIOs become common
      - Some states may require length 4+ or even have no UIO at depth 10

    This creates a much harder search problem that amplifies algorithmic differences.
    """
    rng = random.Random(SEED)
    fsm_id = 0

    with open(filename, "w") as f:
        for num_states in sizes:
            for _ in range(fsms_per_size):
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


# =============================================================================
# DATASET 2: CONVERGENT — FSMs with guaranteed equivalent state pairs
# =============================================================================
def generate_convergent(filename, sizes, fsms_per_size, num_inputs=3, num_outputs=4):
    """
    FSMs where half the states are guaranteed to have no UIO.

    Construction: For an FSM with N states, we create N/2 equivalence classes.
    States (2k) and (2k+1) belong to class k. All transitions and outputs are
    defined at the class level — both states in a class behave identically
    (they go to the same classes with the same outputs). Since the two states
    in each class produce identical output sequences for all possible inputs,
    no finite input sequence can distinguish them, so no UIO exists.

    The other half of the states (those that are the sole representative
    distinguishable from their partner's class) may or may not have UIOs with
    respect to states in OTHER classes.

    This is the ideal scenario for ST's convergence pruning: when expanding a
    branch for state 2k, the rival state 2k+1 will always converge (land on
    the same next-state with the same output), allowing ST to prune that branch
    immediately. BF has no such mechanism — it must exhaustively try all input
    sequences up to MAX_DEPTH before concluding "not found."

    NOTE: Uses 3 inputs (not 6) to keep BF runtimes feasible. With 6 inputs,
    BF explores 6^10 ≈ 73M nodes per no-UIO state — infeasible for benchmarking.
    With 3 inputs, this drops to 3^10 ≈ 59K — a 1000x reduction. The structural
    insight (convergence pruning advantage) is independent of input count.
    """
    rng = random.Random(SEED + 1)  # Different seed from low-diversity for independence
    fsm_id = 0
    input_symbols = INPUTS[:num_inputs]  # Use first num_inputs symbols (e.g. ['a','b','c'])

    with open(filename, "w") as f:
        for num_states in sizes:
            for _ in range(fsms_per_size):
                # Ensure even number of states for clean pairing
                n = num_states if num_states % 2 == 0 else num_states + 1
                num_classes = n // 2

                # Step 1: Define class-level transitions and outputs
                # Each class maps to a destination CLASS for each input, plus an output
                class_transitions = {}
                for c in range(num_classes):
                    for inp in input_symbols:
                        dest_class = rng.randint(0, num_classes - 1)
                        output = rng.randint(0, num_outputs - 1)
                        class_transitions[(c, inp)] = (dest_class, output)

                # Step 2: Expand classes to state-level transitions
                # State 2k and 2k+1 are in class k
                # When a class transition says "go to class c", we pick a random
                # member of class c as the actual next state. CRUCIALLY, both states
                # in the source class must go to the SAME destination state — otherwise
                # they'd be distinguishable by subsequent transitions.
                transitions = {}

                # Pre-decide: for each (class, input), which member of the dest class do we go to?
                class_dest_member = {}
                for c in range(num_classes):
                    for inp in input_symbols:
                        dest_class, _ = class_transitions[(c, inp)]
                        member = dest_class * 2 + rng.randint(0, 1)
                        class_dest_member[(c, inp)] = member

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
          f"{num_inputs} inputs, {num_outputs} outputs, 50% equivalent pairs")


# =============================================================================
# MAIN
# =============================================================================
if __name__ == "__main__":
    # ---- LOW-DIVERSITY DATASET ----
    # Same size range as supervisor's set for direct comparison
    LD_SIZES = list(range(10, 201, 5))   # [10, 15, 20, ..., 200]
    LD_PER_SIZE = 50                      # 50 per size (vs 300 in supervisor's set)

    # ---- CONVERGENT DATASET ----
    # Smaller sizes + fewer inputs to keep BF runtimes feasible.
    # With 3 inputs and MAX_DEPTH=10, BF explores ~88K nodes per no-UIO state
    # (vs ~73M with 6 inputs). Sizes 4-30 give enough range to show scaling.
    CONV_SIZES = list(range(4, 31, 2))   # [4, 6, 8, ..., 30]
    CONV_PER_SIZE = 50

    print("Generating benchmark FSM datasets...")
    print()

    print(f"  Low-Diversity: sizes {LD_SIZES[0]}-{LD_SIZES[-1]} (step 5), "
          f"{len(LD_SIZES)} groups × {LD_PER_SIZE} = {len(LD_SIZES)*LD_PER_SIZE} FSMs")
    generate_low_diversity(
        "../benchmark_files/low_diversity_fsms.txt",
        LD_SIZES, LD_PER_SIZE, num_outputs=2
    )

    print()
    print(f"  Convergent: sizes {CONV_SIZES[0]}-{CONV_SIZES[-1]} (step 2), "
          f"{len(CONV_SIZES)} groups × {CONV_PER_SIZE} = {len(CONV_SIZES)*CONV_PER_SIZE} FSMs")
    generate_convergent(
        "../benchmark_files/convergent_fsms.txt",
        CONV_SIZES, CONV_PER_SIZE, num_inputs=3, num_outputs=4
    )

    print("\nDone! Generated datasets:")
    print("  - low_diversity_fsms.txt  (6 inputs, 2 outputs — forces longer UIOs)")
    print("  - convergent_fsms.txt     (3 inputs, 4 outputs, 50% equivalent pairs — tests pruning)")
