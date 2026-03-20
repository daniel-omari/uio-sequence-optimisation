#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <queue>
#include <algorithm>
#include <map>
#include <chrono>

static constexpr int MAX_DEPTH = 10;
static constexpr size_t POOL_SIZE = 500000;

// --- STRUCTURES ---

struct SearchStats {

    // Number of candidate input sequences evaluated (one per child node created)
    unsigned long long sequencesTested = 0;

    // Number of BFS nodes popped from the queue (equivalent to successor tree's nodesExpanded)
    unsigned long long nodesExpanded = 0;

    // Total individual rival state comparisons performed across all checkUIO calls
    unsigned long long rivalComparisons = 0;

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

    // Output mapping: symbol string -> unique integer index (avoids collisions
    // between e.g. numeric "97" and character "a" which both map to ASCII 97)
    std::map<std::string, int> output_map;
    int next_output_idx = 0;

    // Flattened 1D array for cache locality
    std::vector<Transition> transitions;

    FSM(int fsm_id, int states, int inputs) : id(fsm_id), num_states(states), num_inputs(inputs) {
        transitions.resize(size_t(states) * size_t(inputs));
    }

    void addTransition(int src, int next, int input_idx, int output_val) {
        transitions[size_t(src) * num_inputs + input_idx] = { next, output_val, true };
    }

    // Maps an output symbol string to a unique integer index.
    // This avoids collisions between numeric outputs (e.g. "97") and
    // character outputs (e.g. "a" -> ASCII 97) that the old raw parsing caused.
    int mapOutput(const std::string& out_sym) {
        auto it = output_map.find(out_sym);
        if (it != output_map.end()) return it->second;
        int idx = next_output_idx++;
        output_map[out_sym] = idx;
        return idx;
    }

    const Transition& get(int state, int input) const {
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

// Check if the sequence distinguishes target from ALL other states.
// Undefined transitions on a rival state count as "distinguished" — the rival
// cannot follow the sequence, so it is trivially distinguishable from the target.
// (This matches the standard UIO definition used in the successor tree algorithm.)
bool checkUIO(const FSM& machine, int targetState, const std::vector<int>& inputSeq, SearchStats& stats) {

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

        // METRIC: Count each rival comparison
        stats.rivalComparisons++;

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

    // Start timing
    auto startTime = std::chrono::high_resolution_clock::now();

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

        // METRIC: Nodes expanded (popped from queue) — equivalent to successor tree metric
        stats.nodesExpanded++;

        int currentDepth = nodePool[currIdx].depth;

        // Depth limit
        if (currentDepth >= MAX_DEPTH) continue;

        // Track max depth reached
        if (currentDepth > stats.maxInputSequenceLength)
            stats.maxInputSequenceLength = currentDepth;

        // Try all inputs
        for (int input = 0; input < fsm.num_inputs; ++input) {

            // Create candidate node
            Node child;
            child.parentIdx = currIdx;
            child.inputChar = input;
            child.depth = currentDepth + 1;

            // METRIC: Sequences tested (one per child/candidate)
            stats.sequencesTested++;
            if (child.depth > stats.maxInputSequenceLength)
                stats.maxInputSequenceLength = child.depth;

            // RECONSTRUCT SEQUENCE (Needed for Brute Force check)
            // Trick: We push child to pool so we can link it, then check.
            nodePool.push_back(child);
            int childIdx = (int)nodePool.size() - 1;

            std::vector<int> seq = rebuildPath(nodePool, childIdx);

            // Check UIO (also accumulates rivalComparisons inside)
            if (checkUIO(fsm, startTarget, seq, stats)) {
                // FOUND!
                auto endTime = std::chrono::high_resolution_clock::now();
                double elapsedMs = std::chrono::duration<double, std::milli>(endTime - startTime).count();

                csvFile << fsm.id << ","
                    << (startTarget + 1) << ","
                    << "Found,"
                    << seq.size() << ","
                    << stats.nodesExpanded << ","
                    << stats.sequencesTested << ","
                    << stats.rivalComparisons << ","
                    << "-" << "," // No Pruning in Brute Force
                    << elapsedMs << ","
                    << getSequenceString(fsm, seq) << "\n";
                return;
            }

            // Memory Limit Check
            if (nodePool.size() >= POOL_SIZE) {
                auto endTime = std::chrono::high_resolution_clock::now();
                double elapsedMs = std::chrono::duration<double, std::milli>(endTime - startTime).count();

                csvFile << fsm.id << "," << (startTarget + 1) << ",MemLimit,"
                    << stats.maxInputSequenceLength << ","
                    << stats.nodesExpanded << ","
                    << stats.sequencesTested << ","
                    << stats.rivalComparisons << ","
                    << "-,"
                    << elapsedMs << ",-\n";
                return;
            }

            // Add to Queue for next depth
            q.push(childIdx);
        }
    }

    // Not found
    auto endTime = std::chrono::high_resolution_clock::now();
    double elapsedMs = std::chrono::duration<double, std::milli>(endTime - startTime).count();

    csvFile << fsm.id << "," << (startTarget + 1) << ",NotFound,"
        << stats.maxInputSequenceLength << ","
        << stats.nodesExpanded << ","
        << stats.sequencesTested << ","
        << stats.rivalComparisons << ","
        << "-,"
        << elapsedMs << ",-\n";
}

// --- MAIN ---

int main(int argc, char* argv[]) {
    std::ios_base::sync_with_stdio(false);
    std::cin.tie(nullptr);

    // Default paths (original behaviour if no arguments given)
    std::string inputPath  = "benchmark_files/fsms.txt";
    std::string outputPath = "results/bruteforce_analytics.csv";

    // Optional: pass custom input/output paths via command line
    // Usage: ./bruteForce [input_file] [output_csv]
    if (argc >= 2) inputPath  = argv[1];
    if (argc >= 3) outputPath = argv[2];

    std::ifstream infile(inputPath);
    std::ofstream outfile(outputPath);

    if (!infile.is_open()) {
        std::cerr << "Error opening input file: " << inputPath << "\n";
        return 1;
    }

    // CSV Header — aligned with successor tree columns for direct comparison
    outfile << "FSM_ID,State,Outcome,SeqLength,NodesExpanded,SequencesTested,RivalComparisons,PrunedBranches,TimeMs,UIO_Sequence\n";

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

            // Safe output mapping — uses index-based map to avoid collisions
            int out_val = fsm.mapOutput(out_sym);

            fsm.addTransition(src - 1, next - 1, in_idx, out_val);
        }

        for (int s = 0; s < numStates; ++s) {
            solveUIO(fsm, s, sharedPool, sharedQueue, outfile);
        }
    }

    return 0;
}
