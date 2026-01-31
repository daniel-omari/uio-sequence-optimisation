#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <queue>
#include <map>

struct Transition {
    int next_state;
    std::string output;

    bool defined = false;
};

class FSM {
public:
    int id;
    int num_states;
    int num_inputs;

    // Mapping letters to indices ("a" is 0, "b" is one etc)
    std::map<std::string, int> input_map;
    std::vector<std::string> input_reverse_map;
    
    // Transition table ( transitionTable[state][input] )
    std::vector<std::vector<Transition>> transitionTable;

    FSM(int fsm_id, int states, int inputs) {
        id = fsm_id;
        num_states = states;
        num_inputs = inputs;

        transitionTable.resize(states);
        for (int s = 0; s < states; s++) {
            transitionTable[s].resize(inputs);
        }

        for (int i = 0; i < num_inputs; i++) {
            char symbol = 'a' + i;
            std::string sym(1, symbol);
            input_map[sym] = i;
            input_reverse_map.push_back(sym);
        }
    }

    int getInputIndex(std::string input_str) {
        return input_map[input_str];
    }

    void addTransition(int src, int next, std::string in_str, std::string out_str) {
        // SAFETY CHECK: Ensure state exists
        if (src < 0 || src >= num_states) {
            std::cerr << " [Error] State " << (src+1) << " out of bounds for FSM " << id << std::endl;
            return;
        }

        int in_idx = getInputIndex(in_str);
        
        if (in_idx >= num_inputs) {
            std::cerr << "[Error] Input index overflow in FSM" << id << std::endl;
            return;
        }

        Transition t;
        t.next_state = next;
        t.output = out_str;
        t.defined = true;

        transitionTable[src][in_idx] = t;
    }

    std::string getOutputSequence(int startNode, const std::vector<int>& inputSeq) {
        int curr = startNode;
        std::string totalOutput = "";
        
        for (int inputIdx : inputSeq) {
            
            // validate input index
            if (inputIdx < 0 || inputIdx >= num_inputs) return "INVALID";
            
            Transition t = transitionTable[curr][inputIdx];
            
            // stop if undefined
            if (!t.defined) return "INVALID";

            totalOutput += t.output;
            curr = t.next_state;
        }
        return totalOutput;
    }
};

// Check if input sequence produces a unique output from the current state
bool checkUIO(FSM& machine, int targetState, const std::vector<int>& inputSeq) {
    std::string targetOutput = machine.getOutputSequence(targetState, inputSeq);
    if (targetOutput == "INVALID") return false;

    // Compare target state's output to every other output (ideal result should return true, meaning the output is unique)
    for (int otherState = 0; otherState < machine.num_states; otherState++) {
        if (otherState == targetState) continue;
        std::string otherOutput = machine.getOutputSequence(otherState, inputSeq);
        
        if (otherOutput == targetOutput || otherOutput == "INVALID") { // if output isn't unique, or is not valid, check fails
            return false; 
        }
    }
    return true;
}

std::pair<std::string, std::string> findShortestUIO(FSM& machine, int targetState) {
    std::queue<std::vector<int>> q;
    
    for (int i = 0; i < machine.num_inputs; i++) {
        q.push({i});
    }

    // Default size, careful with performance on massive files
    int max_depth = 7; 
    
    while (!q.empty()) {
        std::vector<int> currentSeq = q.front();
        q.pop();

        if (currentSeq.size() > max_depth) return { "Max Depth Exceeded", "" };

        if (checkUIO(machine, targetState, currentSeq)) {
            // Build input string
            std::string inputStr = "";
            for (int idx : currentSeq) {
                inputStr += machine.input_reverse_map[idx] + " ";
            }
            
            // Build output string
            std::string rawOutput = machine.getOutputSequence(targetState, currentSeq);
            std::string outputStr = "";
            for (char c : rawOutput) { // spaces to improve readability
                outputStr += c;
                outputStr += " ";
            }

            return {inputStr, outputStr};
        }

        if (currentSeq.size() < max_depth) {
            for (int i = 0; i < machine.num_inputs; i++) {
                std::vector<int> nextSeq = currentSeq;
                nextSeq.push_back(i);
                q.push(nextSeq);
            }
        }
    }

    return {"None Found", ""};
}

int main() {
    std::string filename = "benchmark_files/easy_fsms.txt"; // file containing the FSMs
    std::ifstream infile(filename);
    std::ofstream outfile("results/string_bruteForce_results.txt");

    if (!infile.is_open()) {
        std::cerr << "Error: Could not open " << filename << std::endl;
        return 1;
    }

    std::cout << "Processing Brute Force Algorithm... (Press Ctrl+C to stop if it takes too long)" << std::endl;

    int id, numStates, numTransitions, numInputs, numOutputs, unused;
    
    // Reads the header: 0 10 60 6 6 0
    while (infile >> id >> numStates >> numTransitions >> numInputs >> numOutputs >> unused) {
        
        FSM fsm(id, numStates, numInputs);

        for (int i = 0; i < numTransitions; i++) {
            int src, next;
            std::string in_sym, out_sym;
            
            infile >> src >> next >> in_sym >> out_sym;

            // adjust to 0-based indexing
            fsm.addTransition(src - 1, next - 1, in_sym, out_sym);
        }

        outfile << "--- FSM ID: " << id << " (" << numStates << " states) ---\n";
        
        for (int s = 0; s < numStates; s++) {
            std::pair<std::string, std::string> result = findShortestUIO(fsm, s); // capture pair
            
            // Print: State 1: a a  [Output: 0 4]
            outfile << "State " << (s + 1) << ": " << result.first << " -> Output: [" << result.second << "]\n";
        }
        outfile << "\n";
        
        // Console feedback every 10 FSMs to avoid spamming
        if (id % 10 == 0) std::cout << "Processed FSM ID: " << id << "\r" << std::flush;
    }

    std::cout << "\nDone! Check uio_results.txt" << std::endl;
    infile.close();
    outfile.close();
    return 0;
}