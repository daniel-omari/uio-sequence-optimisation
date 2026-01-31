#include <iostream>
#include <fstream>
#include <vector>
#include <queue>
#include <algorithm>
#include <map>
#include <string>

// --- SHARED STRUCTURES (SAME AS BRUTE FORCE) ---

struct Transition {
    int next_state;
    int output;
    bool defined;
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
    nodePool.reserve(10000);

    std::queue<int> q;

    Node root;
    root.parentIdx = -1;
    root.inputChar = -1;
    root.currTarget = startTarget;
    root.currentRivals.reserve(fsm.num_states);
    for (int i = 0; i < fsm.num_states; i++) {
        if (i != startTarget) root.currentRivals.push_back(i);
    }

    nodePool.push_back(root);
    q.push(0);

    int max_depth = 10;

    while (!q.empty()) {
        int currIdx = q.front();
        q.pop();

        int currentTarget = nodePool[currIdx].currTarget;
        std::vector<int> currentRivals = nodePool[currIdx].currentRivals;

        // Optimization: Depth check via pool size heuristic
        if (nodePool.size() > 200000) {
            outfile << "State " << (startTarget + 1) << ": Max Depth/Mem Exceeded\n";
            return;
        }

        for (int i = 0; i < fsm.num_inputs; i++) {
            const Transition& tTrans = fsm.get(currentTarget, i);
            if (!tTrans.defined) continue;

            int nextTarget = tTrans.next_state;
            int targetOut = tTrans.output;

            std::vector<int> nextRivals;
            nextRivals.reserve(currentRivals.size());
            bool rivalsCrashed = false;

            for (int rival : currentRivals) {
                const Transition& rTrans = fsm.get(rival, i);
                if (!rTrans.defined) continue;

                if (rTrans.output == targetOut) {
                    if (rTrans.next_state == nextTarget) {
                        rivalsCrashed = true;
                        break;
                    }
                    nextRivals.push_back(rTrans.next_state);
                }
            }

            if (rivalsCrashed) continue;

            if (nextRivals.empty()) {
                Node finalNode;
                finalNode.parentIdx = currIdx;
                finalNode.inputChar = i;
                nodePool.push_back(finalNode);

                std::vector<int> seq = rebuildPath(nodePool, nodePool.size() - 1);
                outfile << "State " << (startTarget + 1) << ": ";
                for (int in : seq) outfile << fsm.input_reverse_map[in] << " ";
                outfile << " -> Output: [" << getOutputString(fsm, startTarget, seq) << "]\n";
                return;
            }

            Node child;
            child.parentIdx = currIdx;
            child.inputChar = i;
            child.currTarget = nextTarget;
            child.currentRivals = nextRivals;

            nodePool.push_back(child);
            q.push(nodePool.size() - 1);
        }
    }
    outfile << "State " << (startTarget + 1) << ": None Found\n";
}

int main() {
    std::ios_base::sync_with_stdio(false);
    std::cin.tie(NULL);

    std::ifstream infile("benchmark_files/easy_fsms.txt");
    std::ofstream outfile("results/successorTree_results.txt");

    if (!infile.is_open()) return 1;

    std::cout << "Processing Successor Tree (Integer Optimized)..." << std::endl;

    int id, numStates, numTransitions, numInputs, numOutputs, unused;

    while (infile >> id >> numStates >> numTransitions >> numInputs >> numOutputs >> unused) {
        FSM fsm(id, numStates, numInputs);
        std::map<std::string, int> local_input_map;

        for (int i = 0; i < numTransitions; ++i) {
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
        for (int s = 0; s < numStates; ++s) {
            solveUIO(fsm, s, outfile);
        }
        outfile << "\n";

        if (id % 10 == 0) std::cout << "Processed " << id << "\r" << std::flush;
    }

    return 0;
}