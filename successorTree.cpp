#include <iostream>
#include <fstream>
#include <vector>
#include <queue>
#include <algorithm>
#include <map>
#include <string>
#include <chrono>

// --- CONFIGURATION ---
static constexpr size_t POOL_SIZE = 500000;
static constexpr int MAX_DEPTH = 10;

// --- STRUCTURES ---

struct SearchStats {

    // Number of successor-tree nodes expanded (popped from queue)
    // — equivalent metric to brute force's nodesExpanded
    unsigned long long nodesExpanded = 0;

    // Number of candidate child branches evaluated (one per input per node expansion)
    // — equivalent metric to brute force's sequencesTested
    unsigned long long sequencesTested = 0;

    // Total individual rival state comparisons across all expansions
    // — the most granular and directly comparable work metric
    unsigned long long rivalComparisons = 0;

    // Number of branches pruned due to non-distinguishable convergence
    unsigned long long prunedBranches = 0;

    // Max input sequence length reached during search
    int maxInputSequenceLength = 0;
};

struct Transition {
    int next_state;
    int output;
    bool defined = false;
};

class FSM {
public:
    int id; // stores ID inside class for easy logging
    int num_states;
    int num_inputs;
    std::vector<std::string> input_reverse_map;

    // Output mapping: symbol string -> unique integer index (avoids collisions
    // between e.g. numeric "97" and character "a" which both map to ASCII 97)
    std::map<std::string, int> output_map;
    int next_output_idx = 0;

    std::vector<Transition> transitions;

    FSM(int fsm_id, int states, int inputs)
        : id(fsm_id), num_states(states), num_inputs(inputs) {
        transitions.resize(size_t(states) * size_t(inputs));
    }

    void addTransition(int src, int next, int input_idx, int output_val) {
        transitions[size_t(src) * num_inputs + input_idx] = { next, output_val, true };
    }

    // Maps an output symbol string to a unique integer index.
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

// --- SUCCESSOR TREE NODE ---

struct Node {
    int parentIdx;
    int inputChar;
    int currTarget;
    int depth;
    std::vector<int> currentRivals;
};

// --- HELPERS ---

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

std::string getSequenceString(const FSM& fsm, const std::vector<int>& seq) {
    std::string s = "";
    for (int in : seq) {
        s += fsm.input_reverse_map[in] + " ";
    }
    if (!s.empty()) s.pop_back(); // remove trailing space
    return s;
}

// --- CORE ALGORITHM (ANALYTICS) ---
//
// UIO Semantics for undefined transitions:
// If the TARGET state has an undefined transition for a given input, that input
// branch is skipped (the target must be able to follow the entire sequence).
// If a RIVAL state has an undefined transition, it is considered "distinguished" —
// the rival cannot follow the sequence, making it trivially distinguishable.
// This matches the standard UIO definition used in the brute force algorithm.

void solveUIO(const FSM& fsm, int startTarget, std::vector<Node>& nodePool, std::queue<int>& q, std::ofstream& csvFile) {

    // 1. Reset Memory (Fast)
    nodePool.clear();
    std::queue<int> empty;
    std::swap(q, empty);

    SearchStats stats; // track metrics

    // Start timing
    auto startTime = std::chrono::high_resolution_clock::now();

    // 2. Setup Root
    Node root;
    root.parentIdx = -1;
    root.inputChar = -1;
    root.currTarget = startTarget;
    root.depth = 0;
    root.currentRivals.reserve(fsm.num_states);

    for (int i = 0; i < fsm.num_states; ++i) {
        if (i != startTarget) root.currentRivals.push_back(i);
    }

    nodePool.push_back(std::move(root));
    q.push(0);

    while (!q.empty()) {
        int currIdx = q.front();
        q.pop();

        // METRIC: Nodes expanded (popped from queue)
        stats.nodesExpanded++;

        int currentTarget = nodePool[currIdx].currTarget;
        int currentDepth = nodePool[currIdx].depth;

        // METRIC: Track max depth reached
        if (currentDepth > stats.maxInputSequenceLength)
            stats.maxInputSequenceLength = currentDepth;

        if (currentDepth >= MAX_DEPTH) continue;

        // SAFETY NOTE: This reference into nodePool is safe despite push_back calls
        // below, because nodePool was pre-reserved to POOL_SIZE in main() and the
        // memory-limit guard (nodePool.size() >= POOL_SIZE) ensures capacity is never
        // exceeded. No reallocation can occur, so this reference stays valid for the
        // full lifetime of the inner for-loop. Do NOT remove the reserve() or the
        // memory guard without replacing this with a copy.
        const std::vector<int>& currentRivals = nodePool[currIdx].currentRivals;

        for (int input = 0; input < fsm.num_inputs; ++input) {
            const Transition& tTrans = fsm.get(currentTarget, input);
            if (!tTrans.defined) continue;

            int nextTarget = tTrans.next_state;
            int targetOut = tTrans.output;

            // METRIC: Sequences tested (one per child/candidate branch)
            stats.sequencesTested++;

            // Pruning
            std::vector<int> nextRivals;
            nextRivals.reserve(currentRivals.size());
            bool nonDistinguishable = false;

            for (int rival : currentRivals) {
                // METRIC: Count each rival comparison
                stats.rivalComparisons++;

                const Transition& rTrans = fsm.get(rival, input);
                if (!rTrans.defined) continue; // rival crash = distinguished

                if (rTrans.output == targetOut) {
                    // Convergence = impossible to distinguish later.
                    // If a rival lands on the same next-state as the target with
                    // the same output, all future outputs will be identical, so no
                    // extension of this prefix can ever distinguish them. Since a
                    // UIO must distinguish ALL rivals, this branch is pruned.
                    if (rTrans.next_state == nextTarget) {
                        nonDistinguishable = true;
                        break;
                    }
                    nextRivals.push_back(rTrans.next_state);
                }
            }

            if (nonDistinguishable) {
                stats.prunedBranches++; // METRIC: Pruning
                continue;
            }

            // Success
            if (nextRivals.empty()) {
                Node finalNode;
                finalNode.parentIdx = currIdx;
                finalNode.inputChar = input;
                finalNode.depth = currentDepth + 1;

                if (finalNode.depth > stats.maxInputSequenceLength)
                    stats.maxInputSequenceLength = finalNode.depth;

                nodePool.push_back(finalNode);

                std::vector<int> seq = rebuildPath(nodePool, (int)nodePool.size() - 1);

                auto endTime = std::chrono::high_resolution_clock::now();
                double elapsedMs = std::chrono::duration<double, std::milli>(endTime - startTime).count();

                // CSV: FSM_ID, State, Outcome, Length, NodesExpanded, SequencesTested, RivalComparisons, Pruned, TimeMs, Sequence
                csvFile << fsm.id << ","
                        << (startTarget + 1) << ","
                        << "Found,"
                        << finalNode.depth << ","
                        << stats.nodesExpanded << ","
                        << stats.sequencesTested << ","
                        << stats.rivalComparisons << ","
                        << stats.prunedBranches << ","
                        << elapsedMs << ","
                        << getSequenceString(fsm, seq) << "\n";
                return;
            }

            // Mem Check
            if (nodePool.size() >= POOL_SIZE) {
                auto endTime = std::chrono::high_resolution_clock::now();
                double elapsedMs = std::chrono::duration<double, std::milli>(endTime - startTime).count();

                csvFile << fsm.id << "," << (startTarget + 1) << ",MemLimit,"
                    << stats.maxInputSequenceLength << ","
                    << stats.nodesExpanded << ","
                    << stats.sequencesTested << ","
                    << stats.rivalComparisons << ","
                    << stats.prunedBranches << ","
                    << elapsedMs << ",-\n";
                return;
            }

            // Queue next
            Node child;
            child.parentIdx = currIdx;
            child.inputChar = input;
            child.currTarget = nextTarget;
            child.depth = currentDepth + 1;
            child.currentRivals = std::move(nextRivals);

            nodePool.push_back(std::move(child));
            q.push((int)nodePool.size() - 1);
        }
    }

    // Impossible case
    auto endTime = std::chrono::high_resolution_clock::now();
    double elapsedMs = std::chrono::duration<double, std::milli>(endTime - startTime).count();

    csvFile << fsm.id << "," << (startTarget + 1) << ",NotFound,"
        << stats.maxInputSequenceLength << ","
        << stats.nodesExpanded << ","
        << stats.sequencesTested << ","
        << stats.rivalComparisons << ","
        << stats.prunedBranches << ","
        << elapsedMs << ",-\n";
}

// --- MAIN ---

int main(int argc, char* argv[]) {
    std::ios_base::sync_with_stdio(false);
    std::cin.tie(nullptr);

    // Default paths (original behaviour if no arguments given)
    std::string inputPath  = "benchmark_files/fsms.txt";
    std::string outputPath = "results/successorTree_analytics.csv";

    // Optional: pass custom input/output paths via command line
    // Usage: ./successorTree [input_file] [output_csv]
    if (argc >= 2) inputPath  = argv[1];
    if (argc >= 3) outputPath = argv[2];

    std::ifstream infile(inputPath);
    std::ofstream outfile(outputPath);

    if (!infile.is_open()) {
        std::cerr << "Error opening input file: " << inputPath << "\n";
        return 1;
    }

    // CSV HEADER — aligned with brute force columns for direct comparison
    outfile << "FSM_ID,State,Outcome,SeqLength,NodesExpanded,SequencesTested,RivalComparisons,PrunedBranches,TimeMs,UIO_Sequence\n";

    // Global memory pool
    // NOTE: The pool is reserved to POOL_SIZE upfront and the memory-limit guard
    // prevents exceeding this capacity. This guarantees no reallocation occurs
    // during the BFS loop, which is important because we copy rival lists from
    // pool nodes before pushing new children.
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
