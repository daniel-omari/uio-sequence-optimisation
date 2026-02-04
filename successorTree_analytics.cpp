#include <iostream>
#include <fstream>
#include <vector>
#include <queue>
#include <algorithm>
#include <map>
#include <string>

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
    int id;
    int num_states;
    int num_inputs;
    std::vector<std::string> input_reverse_map;
    std::vector<Transition> transitions;

    FSM(int fsm_id, int states, int inputs)
        : id(fsm_id), num_states(states), num_inputs(inputs) {
        transitions.resize(states * inputs);
    }

    void addTransition(int src, int next, int input_idx, int output_val) {

        // Defensive check: ensure input_idx is within declared range
        if (input_idx < 0 || input_idx >= num_inputs) {
            std::cerr << "[Warning] FSM " << id
                << " : input index " << input_idx
                << " out of range (num_inputs=" << num_inputs << "), skipping transition\n";
            return;
        }

        int idx = (src * num_inputs) + input_idx;
        transitions[idx] = { next, output_val, true };
    }

    inline const Transition& get(int state, int input) const {
        return transitions[state * num_inputs + input];
    }
};

// --- SUCCESSOR TREE LOGIC ---

struct Node {
    int parentIdx;
    int inputChar;
    int currTarget;
    int depth;
    std::vector<int> currentRivals;
};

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

std::string getOutputString(const FSM& fsm, int startState, const std::vector<int>& inputSeq) {
    int curr = startState;
    std::string out = "";
    for (int input : inputSeq) {
        const Transition& t = fsm.get(curr, input);
        out += std::to_string(t.output) + " ";
        curr = t.next_state;
    }
    return out;
}

void solveUIO(const FSM& fsm, int startTarget, std::ofstream& outfile) {
    std::vector<Node> nodePool;
    nodePool.reserve(200000);

    std::queue<int> q;

    SearchStats stats; // track metrics

    Node root;
    root.parentIdx = -1;
    root.inputChar = -1;
    root.currTarget = startTarget;
    root.depth = 0;
    root.currentRivals.reserve(fsm.num_states);

    for (int i = 0; i < fsm.num_states; i++) {
        if (i != startTarget) root.currentRivals.push_back(i);
    }

    nodePool.push_back(root);
    q.push(0);

    while (!q.empty()) {
        int currIdx = q.front();
        q.pop();

        stats.treeNodesExpanded++;

        // Depth for this node
        int currentDepth = nodePool[currIdx].depth;
        stats.maxInputSequenceLength = std::max(stats.maxInputSequenceLength, currentDepth);

        // Safety break
        if (nodePool.size() > 200000) {
            outfile << "State " << (startTarget + 1)
                << ": Max Depth/Mem Exceeded | Stats: ["
                << stats.treeNodesExpanded << " nodes, MaxLength: "
                << stats.maxInputSequenceLength
                << ", Pruned: " << stats.prunedBranches
                << ", Result: MemLimit]\n";
            return;
        }

        int currentTarget = nodePool[currIdx].currTarget;
        const std::vector<int>& currentRivals = nodePool[currIdx].currentRivals;

        for (int i = 0; i < fsm.num_inputs; i++) {
            const Transition& tTrans = fsm.get(currentTarget, i);
            if (!tTrans.defined) continue;

            int nextTarget = tTrans.next_state;
            int targetOut = tTrans.output;

            std::vector<int> nextRivals;
            nextRivals.reserve(currentRivals.size());

            bool nonDistinguishable = false;

            for (int rival : currentRivals) {
                const Transition& rTrans = fsm.get(rival, i);

                // Rival crash = considered distinguished
                if (!rTrans.defined) continue;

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
                stats.prunedBranches++;
                continue;
            }

            // All rivals eliminated = UIO found
            if (nextRivals.empty()) {
                Node finalNode;
                finalNode.parentIdx = currIdx;
                finalNode.inputChar = i;
                finalNode.depth = currentDepth + 1;

                stats.maxInputSequenceLength = std::max(stats.maxInputSequenceLength, finalNode.depth);

                nodePool.push_back(finalNode);

                std::vector<int> seq = rebuildPath(nodePool, nodePool.size() - 1);

                outfile << "State " << (startTarget + 1) << ": ";
                for (int in : seq) outfile << fsm.input_reverse_map[in] << " ";

                outfile << " -> Output: ["
                    << getOutputString(fsm, startTarget, seq)
                    << "] | Stats: ["
                    << stats.treeNodesExpanded << " nodes, MaxLength: "
                    << stats.maxInputSequenceLength
                    << ", Pruned: " << stats.prunedBranches
                    << ", Result: Found]\n";
                return;
            }

            // Continue search
            Node child;
            child.parentIdx = currIdx;
            child.inputChar = i;
            child.currTarget = nextTarget;
            child.depth = currentDepth + 1;
            child.currentRivals = std::move(nextRivals);

            nodePool.push_back(std::move(child));
            q.push((int)nodePool.size() - 1);
        }
    }
    // Impossible case
    outfile << "State " << (startTarget + 1) << ": None Found | Stats: ["
        << stats.treeNodesExpanded << " nodes, MaxLength: "
        << stats.maxInputSequenceLength
        << ", Pruned: " << stats.prunedBranches
        << ", Result: Impossible]\n";
}

int main() {
    std::ios_base::sync_with_stdio(false);
    std::cin.tie(NULL);

    std::ifstream infile("benchmark_files/fsms.txt");
    std::ofstream outfile("results/successorTree_results.txt");

    if (!infile.is_open()) {
        std::cerr << "Error: could not open benchmark_files/fsms.txt\n";
        return 1;
    }

    std::cout << "Processing Successor Tree (Integer Optimized)..." << std::endl;

    int id, numStates, numTransitions, numInputs, numOutputs, unused;

    while (infile >> id >> numStates >> numTransitions >> numInputs >> numOutputs >> unused) {

        // Check for non-positive sizes
        if (numStates <= 0 || numInputs <= 0) {
            std::cerr << "[Warning] FSM header had non-positive states/inputs for id " << id << ", skipping\n";
            // still try to skip transitions so stream stays aligned
            for (int t = 0; t < numTransitions; ++t) {
                int a, b; std::string x, y; infile >> a >> b >> x >> y;
            }
            continue;
        }

        FSM fsm(id, numStates, numInputs);
        std::map<std::string, int> local_input_map;

        bool mappingOverflow = false;
        for (int i = 0; i < numTransitions; ++i) {
            int src, next;
            std::string in_sym, out_sym;
            infile >> src >> next >> in_sym >> out_sym;

            if (local_input_map.find(in_sym) == local_input_map.end()) {
                int idx = (int)local_input_map.size();
                
                // Ensure declared numInputs are not exceeded
                if (idx >= fsm.num_inputs) {
                    std::cerr << "[Error] FSM " << id << " has more unique input symbols than declared numInputs ("
                        << fsm.num_inputs << "). Extra symbol: " << in_sym << "\n";
                    mappingOverflow = true;
                    // Keep parsing but skip adding the symbol to the FSM mapping
                }
                else {
                    local_input_map[in_sym] = idx;
                    fsm.input_reverse_map.push_back(in_sym);
                }
            }

            // If mapping overflow happened for this symbol, skip creating the transition
            if (local_input_map.find(in_sym) == local_input_map.end()) {
                continue;
            }

            int in_idx = local_input_map[in_sym];

            int out_val = -1;
            try { out_val = std::stoi(out_sym); }
            catch (...) { out_val = (int)out_sym[0]; }

            // addTransition will also check input_idx bounds defensively
            fsm.addTransition(src - 1, next - 1, in_idx, out_val);
        }

        if (mappingOverflow) {
            outfile << "--- FSM ID: " << id << " (" << numStates << " states) ---\n";
            outfile << "[Warning] Skipped transitions due to input symbol count mismatch with header. Check parsing.\n\n";
            continue; // skip solving this FSM to avoid wrong results
        }

        // If number of distinct symbols used in the file is less than declared numInputs,
        // that's fine, transitions for missing inputs remain undefined.
        outfile << "--- FSM ID: " << id << " (" << numStates << " states) ---\n";
        for (int s = 0; s < numStates; ++s) {
            solveUIO(fsm, s, outfile);
        }
        outfile << "\n";

        if (id % 10 == 0) std::cout << "Processed FSM ID: " << id << "\r" << std::flush;
    
    }

    return 0;
}