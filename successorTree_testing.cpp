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

struct Transition {
    int next_state;
    int output;
    bool defined = false;
};

class FSM {
public:
    int num_states;
    int num_inputs;
    std::vector<std::string> input_reverse_map;
    std::vector<Transition> transitions;

    FSM(int states, int inputs)
        : num_states(states), num_inputs(inputs) {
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

// --- PATH RECONSTRUCTION (ONLY USED ON SUCCESS) ---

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
    std::string out;
    for (int input : inputSeq) {
        const Transition& t = fsm.get(curr, input);
        out += std::to_string(t.output) + " ";
        curr = t.next_state;
    }
    return out;
}

// --- CORE ALGORITHM (BENCHMARK VERSION) ---

void solveUIO(const FSM& fsm, int startTarget, std::vector<Node>& nodePool, std::queue<int>& q, std::ofstream& outfile) {
    
    // 1. Reset Containers
    nodePool.clear();
    std::queue<int> empty;
    std::swap(q, empty);

    // 2. Setup Root
    Node root;
    root.parentIdx = -1;
    root.inputChar = -1;
    root.currTarget = startTarget;
    root.depth = 0;
    root.currentRivals.reserve(fsm.num_states);

    for (int i = 0; i < fsm.num_states; ++i) {
        if (i != startTarget)
            root.currentRivals.push_back(i);
    }

    nodePool.push_back(root);
    q.push(0);

    while (!q.empty()) {
        int currIdx = q.front();
        q.pop();

        // Copy scalar values
        int currentTarget = nodePool[currIdx].currTarget;
        int currentDepth = nodePool[currIdx].depth;

        // Stop where brute force stops (for fairness of testing/comparison)
        if (currentDepth >= MAX_DEPTH)
            continue;

        // 3. Access rivals
        const std::vector<int>& currentRivals = nodePool[currIdx].currentRivals;

        for (int input = 0; input < fsm.num_inputs; ++input) {
            const Transition& tTrans = fsm.get(currentTarget, input);
            if (!tTrans.defined) continue;

            int nextTarget = tTrans.next_state;
            int targetOut = tTrans.output;

            // Pruning logic
            std::vector<int> nextRivals;
            nextRivals.reserve(currentRivals.size());

            bool nonDistinguishable = false;

            for (int rival : currentRivals) {
                const Transition& rTrans = fsm.get(rival, input);
                
                if (!rTrans.defined) continue; // rival crashed = distinguished

                if (rTrans.output == targetOut) {
                    // Convergence check
                    if (rTrans.next_state == nextTarget) {
                        nonDistinguishable = true;
                        break;
                    }
                    nextRivals.push_back(rTrans.next_state);
                }
            }

            if (nonDistinguishable)
                continue;

            // Check success
            if (nextRivals.empty()) {
                Node finalNode;
                finalNode.parentIdx = currIdx;
                finalNode.inputChar = input;
                finalNode.depth = currentDepth + 1;
                nodePool.push_back(finalNode);

                std::vector<int> seq = rebuildPath(nodePool, (int)nodePool.size() - 1);

                outfile << "State " << (startTarget + 1) << ": ";
                for (int in : seq) outfile << fsm.input_reverse_map[in] << " ";
                outfile << " -> Output: [" << getOutputString(fsm, startTarget, seq) << "]\n";
                return;
            }

            // Memory check
            if (nodePool.size() >= POOL_SIZE) {
                outfile << "State " << (startTarget + 1) << ": Mem Limit\n";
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
    outfile << "State " << (startTarget + 1) << ": None Found\n";
}

// --- MAIN ---

int main() {
    std::ios_base::sync_with_stdio(false);
    std::cin.tie(nullptr);

    std::ifstream infile("benchmark_files/fsms.txt");
    std::ofstream outfile("results/successorTree_benchmark.txt");

    if (!infile.is_open())
        return 1;

    // Allocate 20MB once (requesting memory from the OS inside the loop has speed impact)
    std::vector<Node> sharedPool;
    sharedPool.reserve(POOL_SIZE);
    std::queue<int> sharedQueue;
    
    
    int id, numStates, numTransitions, numInputs, numOutputs, unused;

    while (infile >> id >> numStates >> numTransitions >> numInputs >> numOutputs >> unused) {
        FSM fsm(numStates, numInputs);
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

        outfile << "--- FSM ID: " << id << " (" << numStates << " states) ---\n"; // separates the FSMs (easier to read
        for (int s = 0; s < numStates; ++s) {
            solveUIO(fsm, s, sharedPool, sharedQueue, outfile);
        }
        outfile << "\n";
    }

    return 0;
}