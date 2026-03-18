import random

# Fixed seed for reproducibility — ensures the same benchmark FSMs are generated
# every time, which is important for repeatable experiments in the dissertation.
# Change the seed to generate a different (but still reproducible) set of FSMs.
SEED = 42
random.seed(SEED)

INPUTS = ['a', 'b', 'c', 'd', 'e', 'f']
NUM_INPUTS = 6
NUM_OUTPUTS = 6

def write_fsm(file, fsm_id, transitions, num_states, initial_state=0):
    # Calculate total transitions
    num_transitions = num_states * NUM_INPUTS
    
    # Write Header
    header = f"{fsm_id} {num_states} {num_transitions} {NUM_INPUTS} {NUM_OUTPUTS} {initial_state}\n"
    file.write(header)

    # Write Transitions
    for state in range(num_states):
        for i in INPUTS:
            ns, o = transitions[(state, i)]
            # IMPORTANT: Added +1 here so output states are 1-10, 
            # matching what your C++ solver expects.
            file.write(f"{state + 1} {ns + 1} {i} {o}\n")

    file.write("\n")  # FSM separator


# -------------------------------------------------
# EASY FSMs (UIOs easy to find)
# -------------------------------------------------
def generate_easy_fsms(filename, count=10, start_id=0):
    with open(filename, "w") as f:
        for k in range(count):
            num_states = 8
            transitions = {}

            for s in range(num_states):
                for i in INPUTS:
                    ns = random.randint(0, num_states - 1)
                    # Output depends on State + Input (High diversity)
                    o = (s + INPUTS.index(i)) % NUM_OUTPUTS
                    transitions[(s, i)] = (ns, o)

            write_fsm(f, start_id + k, transitions, num_states)


# -------------------------------------------------
# HARD FSMs (deep UIOs)
# -------------------------------------------------
def generate_hard_fsms(filename, count=10, start_id=0):
    with open(filename, "w") as f:
        for k in range(count):
            num_states = 14
            transitions = {}

            # Chain of states that all output '0' (hard to distinguish)
            for s in range(10):
                for i in INPUTS:
                    # Point to next state in chain, or wrap to 10
                    next_s = s + 1 if s < 9 else 10
                    transitions[(s, i)] = (next_s, 0)

            # Random noise for the remaining states
            for s in range(10, num_states):
                for i in INPUTS:
                    ns = random.randint(10, num_states - 1)
                    o = random.randint(0, NUM_OUTPUTS - 1)
                    transitions[(s, i)] = (ns, o)

            write_fsm(f, start_id + k, transitions, num_states)


# -------------------------------------------------
# NO-UIO FSMs (State Convergence)
# -------------------------------------------------
# Two states go to the exact same Next State with same Output.
# Once they merge, they can never be distinguished.
def generate_no_uio_convergent_fsms(filename, count=10, start_id=0):
    with open(filename, "w") as f:
        for k in range(count):
            num_states = 8
            transitions = {}

            # State 0 and 1 behave identically and merge into State 2
            for i in INPUTS:
                transitions[(0, i)] = (2, 0)
                transitions[(1, i)] = (2, 0)

            # Random fill for the rest
            for s in range(2, num_states):
                for i in INPUTS:
                    ns = random.randint(2, num_states - 1)
                    o = random.randint(0, NUM_OUTPUTS - 1)
                    transitions[(s, i)] = (ns, o)

            write_fsm(f, start_id + k, transitions, num_states)


# -------------------------------------------------
# NO-UIO FSMs (Infinite Mimicry)
# -------------------------------------------------
# Two states swap places but produce identical outputs forever.
def generate_no_uio_mimicry_fsms(filename, count=10, start_id=0):
    with open(filename, "w") as f:
        for k in range(count):
            num_states = 8
            transitions = {}

            # State 0 and 1 mimic each other perfectly
            for i in INPUTS:
                if i in ['a', 'b']:
                    # Swap states, same output
                    transitions[(0, i)] = (1, 1)
                    transitions[(1, i)] = (0, 1)
                else:
                    # Stay put, same output
                    transitions[(0, i)] = (0, 1)
                    transitions[(1, i)] = (1, 1)

            # Random fill for the rest
            for s in range(2, num_states):
                for i in INPUTS:
                    ns = random.randint(2, num_states - 1)
                    o = random.randint(0, NUM_OUTPUTS - 1)
                    transitions[(s, i)] = (ns, o)

            write_fsm(f, start_id + k, transitions, num_states)


# -------------------------------------------------
# MAIN
# -------------------------------------------------
if __name__ == "__main__":
    generate_easy_fsms("easy_fsms.txt")
    generate_hard_fsms("hard_fsms.txt")
    generate_no_uio_convergent_fsms("no_uio_convergent_fsms.txt")
    generate_no_uio_mimicry_fsms("no_uio_mimicry_fsms.txt")

    print("FSM datasets generated:")
    print(" - easy_fsms.txt")
    print(" - hard_fsms.txt")
    print(" - no_uio_convergent_fsms.txt")
    print(" - no_uio_mimicry_fsms.txt")