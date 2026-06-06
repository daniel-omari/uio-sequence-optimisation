#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <queue>
#include <algorithm>
#include <map>
#include <chrono>

// Cap how deep the BFS will search before giving up on a state
static constexpr int MAX_DEPTH = 10;

// Hard cap on total nodes in the BFS pool (memory safety guard)
static constexpr size_t POOL_SIZE = 500000;

// --- STRUCTURES ---

// Counters recorded per (FSM, state) run, dumped to the CSV at the end
struct SearchStats {
    unsigned long long sequencesTested = 0;
    unsigned long long nodesExpanded = 0;
    unsigned long long rivalComparisons = 0;
    int maxInputSequenceLength = 0;
};

// One entry of the FSM transition table for a (state, input) pair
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

    // Maps an input index back to its symbol string (used when printing the UIO)
    std::vector<std::string> input_reverse_map;

    // Maps an output symbol string to a unique int (so "97" and "a" don't collide)
    std::map<std::string, int> output_map;
    int next_output_idx = 0;

    // Flat 1D array, indexed as state * num_inputs + input, for cache locality
    std::vector<Transition> transitions;

    FSM(int fsm_id, int states, int inputs) : id(fsm_id), num_states(states), num_inputs(inputs) {
        transitions.resize(size_t(states) * size_t(inputs));
    }

    // Insert a transition into the table
    void addTransition(int src, int next, int input_idx, int output_val) {
        transitions[size_t(src) * num_inputs + input_idx] = { next, output_val, true };
    }

    // Return existing index for the symbol, or assign it a new one
    int mapOutput(const std::string& out_sym) {
        auto it = output_map.find(out_sym);
        if (it != output_map.end()) {
            return it->second;
        }
        int idx = next_output_idx++;
        output_map[out_sym] = idx;
        return idx;
    }

    // Look up the transition for (state, input)
    const Transition& get(int state, int input) const {
        return transitions[size_t(state) * num_inputs + input];
    }
};

// One BFS node, only stores parent index + last input so no need to copy whole sequences
struct Node {
    int parentIdx = -1;
    int inputChar = -1;
    int depth = 0;
};

// --- HELPERS ---

// Walk parent pointers from a node back to the root and return the input sequence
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

// Convert an input sequence (vector of indices) into a space-separated string
std::string getSequenceString(const FSM& fsm, const std::vector<int>& seq) {
    std::string s = "";
    for (int in : seq) {
        s += fsm.input_reverse_map[in] + " ";
    }
    if (s.empty() == false) {
        s.pop_back(); // strip the trailing space
    }
    return s;
}

// --- CORE LOGIC ---

// Returns true if inputSeq is a UIO for targetState (distinguishes it from every other state)
bool checkUIO(const FSM& machine, int targetState, const std::vector<int>& inputSeq, SearchStats& stats) {

    // Simulate the target state to capture the reference output trace
    std::vector<int> targetOutput;
    targetOutput.reserve(inputSeq.size());

    int curr = targetState;
    for (int input : inputSeq) {
        const Transition& t = machine.get(curr, input);
        if (t.defined == false) {
            return false; // target can't follow this sequence, invalid UIO
        }
        targetOutput.push_back(t.output);
        curr = t.next_state;
    }

    // Now compare the target trace against every other state
    for (int otherState = 0; otherState < machine.num_states; otherState++) {
        if (otherState == targetState) continue;

        int otherCurr = otherState;
        bool distinguished = false;

        // Walk the rival through the same sequence step by step
        for (size_t i = 0; i < inputSeq.size(); i++) {
            const Transition& t = machine.get(otherCurr, inputSeq[i]);
            stats.rivalComparisons++;

            // Rival has an undefined transition, treat as distinguished
            if (t.defined == false) {
                distinguished = true;
                break;
            }

            // Output mismatch at this step, distinguished
            if (t.output != targetOutput[i]) {
                distinguished = true;
                break;
            }

            otherCurr = t.next_state;
        }

        // If even one rival can't be distinguished, this isn't a UIO
        if (distinguished == false) {
            return false;
        }
    }
    return true;
}

// BFS for the shortest UIO of startTarget
void solveUIO(const FSM& fsm, int startTarget, std::vector<Node>& nodePool, std::queue<int>& q, std::ofstream& csvFile) {

    // Reset the shared pool/queue between runs
    nodePool.clear();
    std::queue<int> empty;
    std::swap(q, empty);

    SearchStats stats;
    auto startTime = std::chrono::high_resolution_clock::now();

    // Root node = empty input sequence
    Node root;
    root.parentIdx = -1;
    root.inputChar = -1;
    root.depth = 0;
    nodePool.push_back(root);
    q.push(0);

    while (q.empty() == false) {
        int currIdx = q.front();
        q.pop();
        stats.nodesExpanded++;

        int currentDepth = nodePool[currIdx].depth;
        if (currentDepth >= MAX_DEPTH) continue;

        if (currentDepth > stats.maxInputSequenceLength) {
            stats.maxInputSequenceLength = currentDepth;
        }

        // Try every possible next input
        for (int input = 0; input < fsm.num_inputs; ++input) {
            Node child;
            child.parentIdx = currIdx;
            child.inputChar = input;
            child.depth = currentDepth + 1;

            stats.sequencesTested++;
            if (child.depth > stats.maxInputSequenceLength) {
                stats.maxInputSequenceLength = child.depth;
            }

            // Push child first so rebuildPath can walk back via parentIdx
            nodePool.push_back(child);
            int childIdx = (int)nodePool.size() - 1;

            // Rebuild the full input sequence and test it
            std::vector<int> seq = rebuildPath(nodePool, childIdx);

            if (checkUIO(fsm, startTarget, seq, stats)) {
                
                // UIO found, write a Found row and stop
                auto endTime = std::chrono::high_resolution_clock::now();
                double elapsedMs = std::chrono::duration<double, std::milli>(endTime - startTime).count();

                csvFile << fsm.id << ","
                    << (startTarget + 1) << ","
                    << "Found,"
                    << seq.size() << ","
                    << stats.nodesExpanded << ","
                    << stats.sequencesTested << ","
                    << stats.rivalComparisons << ","
                    << "-" << ","
                    << elapsedMs << ","
                    << getSequenceString(fsm, seq) << "\n";
                return;
            }

            // If pool gets too big, log MemLimit and stop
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

            // Queue child for further expansion
            q.push(childIdx);
        }
    }

    // Queue ran out before depth bound, log "NotFound"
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

    // Faster IO
    std::ios_base::sync_with_stdio(false);
    std::cin.tie(nullptr);

    // Default paths
    std::string inputPath  = "data/high_diversity_fsms.txt";
    std::string outputPath = "results/bruteforce_analytics.csv";

    if (argc >= 2) inputPath  = argv[1];
    if (argc >= 3) outputPath = argv[2];

    std::ifstream infile(inputPath);
    std::ofstream outfile(outputPath);

    if (infile.is_open() == false) {
        std::cerr << "Error opening input file: " << inputPath << "\n";
        return 1;
    }

    // CSV header
    outfile << "FSM_ID,State,Outcome,SeqLength,NodesExpanded,SequencesTested,RivalComparisons,PrunedBranches,TimeMs,UIO_Sequence\n";

    // Reuse one pool/queue across all FSMs to avoid repeated allocations
    std::vector<Node> sharedPool;
    sharedPool.reserve(POOL_SIZE);
    std::queue<int> sharedQueue;

    int id, numStates, numTransitions, numInputs, numOutputs, unused;

    // Parse one FSM at a time
    while (infile >> id >> numStates >> numTransitions >> numInputs >> numOutputs >> unused) {
        FSM fsm(id, numStates, numInputs);
        std::map<std::string, int> local_input_map;

        // Read transitions and build the table
        for (int i = 0; i < numTransitions; ++i) {
            int src, next;
            std::string in_sym, out_sym;
            infile >> src >> next >> in_sym >> out_sym;

            // Assign new input symbols an index on first sight
            if (local_input_map.find(in_sym) == local_input_map.end()) {
                int idx = (int)local_input_map.size();
                local_input_map[in_sym] = idx;
                fsm.input_reverse_map.push_back(in_sym);
            }

            int in_idx = local_input_map[in_sym];
            int out_val = fsm.mapOutput(out_sym);
            fsm.addTransition(src - 1, next - 1, in_idx, out_val); // input file is 1-indexed
        }

        // Search for a UIO from every state
        for (int s = 0; s < numStates; ++s) {
            solveUIO(fsm, s, sharedPool, sharedQueue, outfile);
        }
    }

    return 0;
}
