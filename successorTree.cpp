#include <iostream>
#include <fstream>
#include <vector>
#include <queue>
#include <algorithm>
#include <map>
#include <string>

// --- CONFIGURATION ---
static constexpr size_t POOL_SIZE = 500000;
static constexpr int MAX_DEPTH = 10;

// --- STRUCTURES ---

struct SearchStats { 

    // Number of successor-tree nodes expanded (symbolic execution prefixes)
    unsigned long long treeNodesExpanded = 0; 
    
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
    std::vector<Transition> transitions;

    FSM(int fsm_id, int states, int inputs)
        : id(fsm_id), num_states(states), num_inputs(inputs) {
        transitions.resize(size_t(states) * size_t(inputs));
    }

    inline void addTransition(int src, int next, int input_idx, int output_val) {
        transitions[size_t(src) * num_inputs + input_idx] = { next, output_val, true };
    }

    inline const Transition& get(int state, int input) const {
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

void solveUIO(const FSM& fsm, int startTarget, std::vector<Node>& nodePool, std::queue<int>& q, std::ofstream& csvFile) {
    
    // 1. Reset Memory (Fast)
    nodePool.clear();
    std::queue<int> empty;
    std::swap(q, empty);

    SearchStats stats; // track metrics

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

    nodePool.push_back(root);
    q.push(0);

    while (!q.empty()) {
        int currIdx = q.front();
        q.pop();

        // METRIC: Nodes expanded
        stats.treeNodesExpanded++;

        int currentTarget = nodePool[currIdx].currTarget;
        int currentDepth = nodePool[currIdx].depth;

        // METRIC: Track max depth reached
        if (currentDepth > stats.maxInputSequenceLength)
            stats.maxInputSequenceLength = currentDepth;

        if (currentDepth >= MAX_DEPTH) continue;

        const std::vector<int>& currentRivals = nodePool[currIdx].currentRivals;

        for (int input = 0; input < fsm.num_inputs; ++input) {
            const Transition& tTrans = fsm.get(currentTarget, input);
            if (!tTrans.defined) continue;

            int nextTarget = tTrans.next_state;
            int targetOut = tTrans.output;

            // Pruning
            std::vector<int> nextRivals;
            nextRivals.reserve(currentRivals.size());
            bool nonDistinguishable = false;

            for (int rival : currentRivals) {
                const Transition& rTrans = fsm.get(rival, input);
                if (!rTrans.defined) continue; // rival crash = distinguished

                if (rTrans.output == targetOut) {
                    // Convergence = impossible to distinguish later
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

                // CSV OUTPUT: FSM_ID, State, Outcome, Length, Nodes, Pruned, Sequence
                csvFile << fsm.id << ","
                        << (startTarget + 1) << ","
                        << "Found,"
                        << finalNode.depth << ","
                        << stats.treeNodesExpanded << ","
                        << stats.prunedBranches << ","
                        << getSequenceString(fsm, seq) << "\n";
                return;
            }

            // Mem Check
            if (nodePool.size() >= POOL_SIZE) {
                csvFile << fsm.id << "," << (startTarget + 1) << ",MemLimit,"
                    << stats.maxInputSequenceLength << ","
                    << stats.treeNodesExpanded << ","
                    << stats.prunedBranches << ",-\n";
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
    csvFile << fsm.id << "," << (startTarget + 1) << ",NotFound,"
        << stats.maxInputSequenceLength << ","
        << stats.treeNodesExpanded << ","
        << stats.prunedBranches << ",-\n";
}

// --- MAIN ---

int main() {
    std::ios_base::sync_with_stdio(false);
    std::cin.tie(nullptr);

    std::ifstream infile("benchmark_files/fsms.txt");
    std::ofstream outfile("results/successorTree_analytics.csv"); // CSV file used for easier logging into excel

    if (!infile.is_open()) {
        std::cerr << "Error opening input file.\n";
        return 1;
    }

    // CSV HEADER
    outfile << "FSM_ID,State,Outcome,SeqLength,NodesExpanded,PrunedBranches,UIO_Sequence\n";

    // Global memory pool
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