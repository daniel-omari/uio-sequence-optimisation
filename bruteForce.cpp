#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <queue>
#include <algorithm>
#include <map>

static constexpr int MAX_DEPTH = 10;
static constexpr size_t POOL_SIZE = 500000;

// --- STRUCTURES ---

struct SearchStats {
    
    // Number of candidate input sequences evaluated
    unsigned long long sequencesTested = 0;
    
    // Maximum input sequence length tested
    int maxInputSequenceLength = 0;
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
        transitions.resize(size_t(states) * size_t(inputs));
    }

    inline void addTransition(int src, int next, int input_idx, int output_val) {
        transitions[size_t(src) * num_inputs + input_idx] = { next, output_val, true };
    }

    // Fast inline access
    inline const Transition& get(int state, int input) const {
        return transitions[size_t(state) * num_inputs + input];
    }
};

// We use the Node system for the Queue to avoid copying Vectors (Speed Optimization)
struct Node {
    int parentIdx;
    int inputChar;
    int depth;
};

// --- BRUTE FORCE LOGIC ---

// Reconstructs the input sequence from the node pool
std::vector<int> rebuildPath(const std::vector<Node>& nodePool, int endNodeIdx) {
    std::vector<int> path;
    int curr = endNodeIdx;
    while (nodePool[curr].parentIdx != -1) {
        path.push_back(nodePool[curr].inputChar);
        curr = nodePool[curr].parentIdx;
    }
    std::reverse(path.begin(), path.end());
    return path;
}

// Helper to get string representation (e.g. "a b a")
std::string getSequenceString(const FSM& fsm, const std::vector<int>& seq) {
    std::string s = "";

    for (int in : seq) {
        s += fsm.input_reverse_map[in] + " ";
    }
    if (!s.empty()) s.pop_back();
    return s;
}

// --- CORE LOGIC ---

// Logic: Check if the sequence distinguishes target from ALL other states
bool checkUIO(const FSM& machine, int targetState, const std::vector<int>& inputSeq) {

    // 1. Calculate target signature
    std::vector<int> targetOutput;
    targetOutput.reserve(inputSeq.size());

    int curr = targetState;
    for (int input : inputSeq) {
        const Transition& t = machine.get(curr, input);
        if (!t.defined) return false; // target crashed = invalid UIO
        targetOutput.push_back(t.output);
        curr = t.next_state;
    }

    // 2. Compare against every other state
    for (int otherState = 0; otherState < machine.num_states; otherState++) {
        if (otherState == targetState) continue;

        int otherCurr = otherState;
        bool distinguished = false;

        for (size_t i = 0; i < inputSeq.size(); i++) {
            const Transition& t = machine.get(otherCurr, inputSeq[i]);

            // Case A: Other state crashes. It is distinguished.
            if (!t.defined) {
                distinguished = true;
                break;
            }

            // Case B: Output mismatch. It is distinguished.
            if (t.output != targetOutput[i]) {
                distinguished = true;
                break;
            }

            // Case C: Matches so far... continue
            otherCurr = t.next_state;
        }

        // If we finished the sequence and it was NEVER distinguished, it's a fail.
        if (!distinguished) {
            return false;
        }
    }
    return true;
}

void solveUIO(const FSM& fsm, int startTarget, std::vector<Node>& nodePool, std::queue<int>& q, std::ofstream& csvFile) {
    
    // Reset Memory
    nodePool.clear();
    std::queue<int> empty;
    std::swap(q, empty);

    SearchStats stats;

    // Root Node (Empty Sequence)
    Node root;
    root.parentIdx = -1;
    root.inputChar = -1;
    root.depth = 0;

    nodePool.push_back(root);
    q.push(0);


    // Depth bound to prevent combinatorial explosion in brute-force search
    while (!q.empty()) {
        int currIdx = q.front();
        q.pop();

        int currentDepth = nodePool[currIdx].depth;

        // Depth limit
        if (currentDepth >= MAX_DEPTH) continue;

        // Try all inputs
        for (int input = 0; input < fsm.num_inputs; ++input) {

            // Create candidate node
            Node child;
            child.parentIdx = currIdx;
            child.inputChar = input;
            child.depth = currentDepth + 1;

            // METRICS
            stats.sequencesTested++;
            if (child.depth > stats.maxInputSequenceLength)
                stats.maxInputSequenceLength = child.depth;

            // RECONSTRUCT SEQUENCE (Needed for Brute Force check)
            // Note: We reconstruct it temporarily just to check it.
            // This is efficient because 'rebuildPath' only walks parent pointers.
            // We append to nodePool temporarily to allow rebuildPath to work, or logic it out.

            // Trick: We push child to pool so we can link it, then check.
            nodePool.push_back(child);
            int childIdx = (int)nodePool.size() - 1;

            std::vector<int> seq = rebuildPath(nodePool, childIdx);

            // Check UIO
            if (checkUIO(fsm, startTarget, seq)) {
                // FOUND!
                csvFile << fsm.id << ","
                    << (startTarget + 1) << ","
                    << "Found,"
                    << seq.size() << ","
                    << stats.sequencesTested << ","
                    << "-" << "," // No Pruning in Brute Force
                    << getSequenceString(fsm, seq) << "\n";
                return;
            }

            // Memory Limit Check
            if (nodePool.size() >= POOL_SIZE) {
                csvFile << fsm.id << "," << (startTarget + 1) << ",MemLimit,"
                    << stats.maxInputSequenceLength << ","
                    << stats.sequencesTested << ",-,-\n";
                return;
            }

            // Add to Queue for next depth
            q.push(childIdx);
        }
    }
    // Not found
    csvFile << fsm.id << "," << (startTarget + 1) << ",NotFound,"
        << stats.maxInputSequenceLength << ","
        << stats.sequencesTested << ",-,-\n";
}

// --- MAIN ---

int main() {
    std::ios_base::sync_with_stdio(false);
    std::cin.tie(nullptr);

    std::ifstream infile("benchmark_files/fsms.txt");
    std::ofstream outfile("results/bruteforce_analytics.csv");

    if (!infile.is_open()) return 1;

    // CSV Header
    outfile << "FSM_ID,State,Outcome,SeqLength,SequencesTested,PrunedBranches,UIO_Sequence\n";

    // Global Memory Pool
    std::vector<Node> sharedPool;
    sharedPool.reserve(POOL_SIZE);
    std::queue<int> sharedQueue;

    int id, numStates, numTransitions, numInputs, numOutputs, unused;

    while (infile >> id >> numStates >> numTransitions >> numInputs >> numOutputs >> unused) {
        FSM fsm(id, numStates, numInputs);
        std::map<std::string, int> local_input_map;

        for (int i = 0; i < numTransitions; ++i) {
            int src, next;
            std::string in_sym, out_sym;
            infile >> src >> next >> in_sym >> out_sym;

            if (local_input_map.find(in_sym) == local_input_map.end()) {
                int idx = (int)local_input_map.size();
                local_input_map[in_sym] = idx;
                fsm.input_reverse_map.push_back(in_sym);
            }

            int in_idx = local_input_map[in_sym];

            // Fast Parsing
            int out_val;
            if (isdigit(out_sym[0]) || (out_sym.size() > 1 && out_sym[0] == '-')) {
                out_val = std::stoi(out_sym);
            }
            else {
                out_val = (int)out_sym[0];
            }

            fsm.addTransition(src - 1, next - 1, in_idx, out_val);
        }

        for (int s = 0; s < numStates; ++s) {
            solveUIO(fsm, s, sharedPool, sharedQueue, outfile);
        }
    }

    return 0;
}