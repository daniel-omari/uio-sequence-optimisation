#include <iostream>
#include <fstream>
#include <vector>
#include <queue>
#include <algorithm>
#include <map>
#include <string>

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

void solveUIO(const FSM& fsm, int startTarget, std::ofstream& outfile) {
    std::vector<Node> nodePool;
    nodePool.reserve(200000);   // Critical for performance

    std::queue<int> q;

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

        const Node& currNode = nodePool[currIdx];

        // Depth cutoff (FAIR + FAST)
        if (currNode.depth >= MAX_DEPTH)
            continue;

        int currentTarget = nodePool[currIdx].currTarget;
        const std::vector<int>& currentRivals = nodePool[currIdx].currentRivals;

        for (int input = 0; input < fsm.num_inputs; ++input) {
            const Transition& tTrans = fsm.get(currentTarget, input);
            if (!tTrans.defined) continue;

            int nextTarget = tTrans.next_state;
            int targetOut = tTrans.output;

            std::vector<int> nextRivals;
            nextRivals.reserve(currentRivals.size());

            bool nonDistinguishable = false;

            for (int rival : currentRivals) {
                const Transition& rTrans = fsm.get(rival, input);
                if (!rTrans.defined) continue;

                if (rTrans.output == targetOut) {
                    if (rTrans.next_state == nextTarget) {
                        nonDistinguishable = true;
                        break;
                    }
                    nextRivals.push_back(rTrans.next_state);
                }
            }

            if (nonDistinguishable)
                continue;

            // Found UIO
            if (nextRivals.empty()) {
                Node finalNode;
                finalNode.parentIdx = currIdx;
                finalNode.inputChar = input;
                finalNode.depth = currNode.depth + 1;
                nodePool.push_back(finalNode);

                std::vector<int> seq = rebuildPath(nodePool, (int)nodePool.size() - 1);

                outfile << "State " << (startTarget + 1) << ": ";
                for (int in : seq)
                    outfile << fsm.input_reverse_map[in] << " ";

                outfile << " -> Output: ["
                    << getOutputString(fsm, startTarget, seq)
                    << "]\n";
                return;
            }

            Node child;
            child.parentIdx = currIdx;
            child.inputChar = input;
            child.currTarget = nextTarget;
            child.depth = currNode.depth + 1;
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

            int out_val;
            try { out_val = std::stoi(out_sym); }
            catch (...) { out_val = (int)out_sym[0]; }

            fsm.addTransition(src - 1, next - 1, local_input_map[in_sym], out_val);
        }

        for (int s = 0; s < numStates; ++s) {
            solveUIO(fsm, s, outfile);
        }
    }

    return 0;
}