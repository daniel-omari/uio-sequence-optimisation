#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <queue>
#include <map>

static constexpr int MAX_DEPTH = 10;

// --- STRUCTURES ---

struct SearchStats {
    
    // Number of candidate input sequences evaluated
    unsigned long long sequencesTested = 0;
    
    // Maximum input sequence length tested
    int maxInputSequenceLength = 0;

    std::string resultStatus = "None Found";
};

struct Transition {
    int next_state;
    int output;
    bool defined = false;
};

class FSM {
public:
    int id;
    int num_states;
    int num_inputs;

    // Maps to print results later
    std::vector<std::string> input_reverse_map;

    // Flattened 1D array for cache locality
    std::vector<Transition> transitions;

    FSM(int fsm_id, int states, int inputs) : id(fsm_id), num_states(states), num_inputs(inputs) {
        transitions.resize(states * inputs);
    }

    void addTransition(int src, int next, int input_idx, int output_val) {
        transitions[(src * num_inputs) + input_idx] = { next, output_val, true };
    }

    // Fast inline access
    inline const Transition& get(int state, int input) const {
        return transitions[state * num_inputs + input];
    }
};

// --- BRUTE FORCE LOGIC ---

// Helper: Run a sequence and return the output as a vector of ints
// Returns empty vector if undefined/crashed
std::vector<int> getOutputSequence(const FSM& machine, int startNode, const std::vector<int>& inputSeq) {
    int curr = startNode;
    std::vector<int> outputs;
    outputs.reserve(inputSeq.size());

    for (int inputIdx : inputSeq) {
        const Transition& t = machine.get(curr, inputIdx);
        if (!t.defined) return {}; // Crashed / Invalid

        outputs.push_back(t.output);
        curr = t.next_state;
    }
    return outputs;
}

// Logic: Check if the sequence distinguishes target from ALL other states
bool checkUIO(const FSM& machine, int targetState, const std::vector<int>& inputSeq) {
    // 1. Get Target Signature
    std::vector<int> targetOutput = getOutputSequence(machine, targetState, inputSeq);
    if (targetOutput.empty()) return false; // Target crashed, not a valid UIO

    // 2. Compare against every other state (The Brute Force Part)
    for (int otherState = 0; otherState < machine.num_states; otherState++) {
        if (otherState == targetState) continue;

        std::vector<int> otherOutput = getOutputSequence(machine, otherState, inputSeq);

        // If other state crashes, it is distinguished (output is different/null).
        // If other state matches exactly, we failed.
        if (!otherOutput.empty() && otherOutput == targetOutput) {
            return false;
        }
    }
    return true;
}

std::string formatOutput(const std::vector<int>& outs) {
    std::string s = "";
    for (int i : outs) s += std::to_string(i) + " ";
    return s;
}

void findShortestUIO(const FSM& machine, int targetState, std::ofstream& outfile) {
    std::queue<std::vector<int>> q;
    SearchStats stats;

    q.push({});

    // Depth bound to prevent combinatorial explosion in brute-force search
    while (!q.empty()) {
        std::vector<int> currentSeq = q.front();
        q.pop();

        stats.sequencesTested++;

        // Track maximum input sequence length explored
        stats.maxInputSequenceLength = std::max(stats.maxInputSequenceLength, (int)currentSeq.size());

        if (!currentSeq.empty()) {
            if (checkUIO(machine, targetState, currentSeq)) {
                // Print result
                outfile << "State " << (targetState + 1) << ": ";
                for (int idx : currentSeq) outfile << machine.input_reverse_map[idx] << " ";

                // Re-run one last time to get output string
                std::vector<int> out = getOutputSequence(machine, targetState, currentSeq);
                outfile << " -> Output: [";
                for (int o : out) outfile << o << " ";
                outfile << "] | Stats: [" << stats.sequencesTested << " sequences, MaxLength: " << stats.maxInputSequenceLength << ", Result: Found]\n";
                return;
            }
        }

        // Generate next depth
        if (currentSeq.size() < MAX_DEPTH) {
            for (int i = 0; i < machine.num_inputs; i++) {
                std::vector<int> nextSeq = currentSeq;
                nextSeq.push_back(i);
                q.push(nextSeq);
            }
        }
    }
    outfile << "State " << (targetState + 1) << ": None Found | Stats: [" << stats.sequencesTested << " sequences, MaxLength: " << stats.maxInputSequenceLength << ", Result: " << stats.resultStatus << "]\n";
}

int main() {
    std::ios_base::sync_with_stdio(false);
    std::cin.tie(NULL);

    std::ifstream infile("benchmark_files/fsms.txt");
    std::ofstream outfile("results/vector_bruteForce_results.txt");

    if (!infile.is_open()) return 1;

    std::cout << "Processing Brute Force (Integer Optimized)..." << std::endl;

    int id, numStates, numTransitions, numInputs, numOutputs, unused;

    while (infile >> id >> numStates >> numTransitions >> numInputs >> numOutputs >> unused) {
        FSM fsm(id, numStates, numInputs);
        std::map<std::string, int> local_input_map;

        for (int i = 0; i < numTransitions; i++) {
            int src, next;
            std::string in_sym, out_sym;
            infile >> src >> next >> in_sym >> out_sym;

            if (local_input_map.find(in_sym) == local_input_map.end()) {
                int idx = local_input_map.size();
                local_input_map[in_sym] = idx;
                fsm.input_reverse_map.push_back(in_sym);
            }

            int out_val = -1;
            try { out_val = std::stoi(out_sym); }
            catch (...) { out_val = (int)out_sym[0]; }

            fsm.addTransition(src - 1, next - 1, local_input_map[in_sym], out_val);
        }

        outfile << "--- FSM ID: " << id << " (" << numStates << " states) ---\n";
        for (int s = 0; s < numStates; s++) {
            findShortestUIO(fsm, s, outfile);
        }
        outfile << "\n";

        if (id % 10 == 0) std::cout << "Processed " << id << "\r" << std::flush;
    }

    return 0;
}