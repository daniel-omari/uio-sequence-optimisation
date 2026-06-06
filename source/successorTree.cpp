#include <iostream>
#include <fstream>
#include <vector>
#include <queue>
#include <algorithm>
#include <map>
#include <string>
#include <chrono>

static constexpr size_t POOL_SIZE = 500000;
static constexpr int MAX_DEPTH = 10;

// --- STRUCTURES ---

// Same metric set as brute force, with prunedBranches added for convergence pruning
struct SearchStats {
    unsigned long long nodesExpanded = 0;
    unsigned long long sequencesTested = 0;
    unsigned long long rivalComparisons = 0;
    unsigned long long prunedBranches = 0;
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
    std::vector<std::string> input_reverse_map;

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

    // Map output symbol to a unique int
    int mapOutput(const std::string& out_sym) {
        auto it = output_map.find(out_sym);
        if (it != output_map.end()) {
            return it->second;
        }
        int idx = next_output_idx++;
        output_map[out_sym] = idx;
        return idx;
    }

    const Transition& get(int state, int input) const {
        return transitions[size_t(state) * num_inputs + input];
    }
};

// Successor tree node
struct Node {
    int parentIdx = -1;
    int inputChar = -1;
    int currTarget = -1;
    int depth = 0;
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
    if (s.empty() == false) {
        s.pop_back();
    }
    return s;
}

// --- CORE LOGIC ---

void solveUIO(const FSM& fsm, int startTarget, std::vector<Node>& nodePool, std::queue<int>& q, std::ofstream& csvFile) {
    nodePool.clear();
    std::queue<int> empty;
    std::swap(q, empty);

    SearchStats stats;
    auto startTime = std::chrono::high_resolution_clock::now();

    // Root = empty sequence with all other states as rivals
    Node root;
    root.parentIdx = -1;
    root.inputChar = -1;
    root.currTarget = startTarget;
    root.depth = 0;
    root.currentRivals.reserve(fsm.num_states);

    for (int i = 0; i < fsm.num_states; ++i) {
        if (i != startTarget) {
            root.currentRivals.push_back(i);
        }
    }

    nodePool.push_back(std::move(root));
    q.push(0);

    while (q.empty() == false) {
        int currIdx = q.front();
        q.pop();
        stats.nodesExpanded++;

        int currentTarget = nodePool[currIdx].currTarget;
        int currentDepth = nodePool[currIdx].depth;

        if (currentDepth > stats.maxInputSequenceLength) {
            stats.maxInputSequenceLength = currentDepth;
        }

        if (currentDepth >= MAX_DEPTH) continue;

        // Copy rivals locally, subsequent push_back into nodePool would invalidate references
        std::vector<int> currentRivals = nodePool[currIdx].currentRivals;

        for (int input = 0; input < fsm.num_inputs; ++input) {
            const Transition& tTrans = fsm.get(currentTarget, input);
            if (tTrans.defined == false) continue;

            int nextTarget = tTrans.next_state;
            int targetOut = tTrans.output;

            stats.sequencesTested++;

            // Build the next rival set incrementally instead of re-simulating from scratch
            std::vector<int> nextRivals;
            nextRivals.reserve(currentRivals.size());
            bool nonDistinguishable = false;

            for (int rival : currentRivals) {
                stats.rivalComparisons++;

                const Transition& rTrans = fsm.get(rival, input);
                if (rTrans.defined == false) continue; // rival crash = distinguished

                if (rTrans.output == targetOut) {

                    // Same next state + same output = convergence (branch won't ever distinguish)
                    if (rTrans.next_state == nextTarget) {
                        nonDistinguishable = true;
                        break;
                    }
                    nextRivals.push_back(rTrans.next_state);
                }
            }

            if (nonDistinguishable) {
                stats.prunedBranches++;
                continue;
            }

            // All rivals eliminated = UIO found
            if (nextRivals.empty()) {
                Node finalNode;
                finalNode.parentIdx = currIdx;
                finalNode.inputChar = input;
                finalNode.depth = currentDepth + 1;

                if (finalNode.depth > stats.maxInputSequenceLength) {
                    stats.maxInputSequenceLength = finalNode.depth;
                }

                nodePool.push_back(finalNode);

                std::vector<int> seq = rebuildPath(nodePool, (int)nodePool.size() - 1);

                auto endTime = std::chrono::high_resolution_clock::now();
                double elapsedMs = std::chrono::duration<double, std::milli>(endTime - startTime).count();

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

            // Memory safety guard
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

    // No UIO found within depth bound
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

    std::string inputPath  = "data/high_diversity_fsms.txt";
    std::string outputPath = "results/successorTree_analytics.csv";

    if (argc >= 2) inputPath  = argv[1];
    if (argc >= 3) outputPath = argv[2];

    std::ifstream infile(inputPath);
    std::ofstream outfile(outputPath);

    if (infile.is_open() == false) {
        std::cerr << "Error opening input file: " << inputPath << "\n";
        return 1;
    }

    outfile << "FSM_ID,State,Outcome,SeqLength,NodesExpanded,SequencesTested,RivalComparisons,PrunedBranches,TimeMs,UIO_Sequence\n";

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
            int out_val = fsm.mapOutput(out_sym);
            fsm.addTransition(src - 1, next - 1, in_idx, out_val);
        }

        for (int s = 0; s < numStates; ++s) {
            solveUIO(fsm, s, sharedPool, sharedQueue, outfile);
        }
    }

    return 0;
}
