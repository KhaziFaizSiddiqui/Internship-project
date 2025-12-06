#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <thread>
#include <mutex>

using namespace std;

// ===============================
// GLOBAL MUTEX FOR THREAD SAFETY
// ===============================
mutex mtx;

// ===============================
// RLE COMPRESSION
// ===============================
string rle_compress(const string &s) {
    string out;
    int n = s.size();
    for (int i = 0; i < n; ) {
        char c = s[i];
        int count = 0;
        while (i < n && s[i] == c) {
            count++;
            i++;
        }
        out += to_string(count) + c;
    }
    return out;
}

// ===============================
// RLE DECOMPRESSION
// ===============================
string rle_decompress(const string &s) {
    string out;
    int n = s.size();
    for (int i = 0; i < n; ) {
        int count = 0;
        while (i < n && isdigit(s[i])) {
            count = count * 10 + (s[i] - '0');
            i++;
        }
        if (i < n) {
            char c = s[i];
            out.append(count, c);
            i++;
        }
    }
    return out;
}

// ===============================
// THREAD WORKERS
// ===============================
void worker_compress(const vector<string> &blocks, vector<string> &results, int index) {
    string output = rle_compress(blocks[index]);

    lock_guard<mutex> lock(mtx);
    results[index] = output;
}

void worker_decompress(const vector<string> &blocks, vector<string> &results, int index) {
    string output = rle_decompress(blocks[index]);

    lock_guard<mutex> lock(mtx);
    results[index] = output;
}

// ===============================
// READ FILE
// ===============================
string read_file(const string &path) {
    ifstream fin(path, ios::binary);
    if (!fin) return "";
    string data((istreambuf_iterator<char>(fin)), istreambuf_iterator<char>());
    return data;
}

// ===============================
// SPLIT INTO BLOCKS
// ===============================
vector<string> split_into_blocks(const string &data, int blocksize) {
    vector<string> blocks;
    for (int i = 0; i < (int)data.size(); i += blocksize) {
        blocks.push_back(data.substr(i, blocksize));
    }
    return blocks;
}

// ===============================
// JOIN BLOCKS
// ===============================
string join_blocks(const vector<string> &blocks) {
    string out;
    for (auto &b : blocks) out += b;
    return out;
}

// ===============================
// MAIN PROGRAM
// ===============================
int main(int argc, char* argv[]) {

    if (argc != 5) {
        cout << "Usage:\n";
        cout << "  Compression:   task2.exe -cmt <input> <output> <blocksize>\n";
        cout << "  Decompression: task2.exe -dst <input> <output> <blocksize>\n";
        return 1;
    }

    string mode = argv[1];
    string inputFile = argv[2];
    string outputFile = argv[3];
    int blocksize = stoi(argv[4]);

    // read input file
    string data = read_file(inputFile);
    if (data.empty()) {
        cout << "ERROR: Cannot read input file -> " << inputFile << "\n";
        return 1;
    }

    // split into blocks
    vector<string> blocks = split_into_blocks(data, blocksize);
    vector<string> results(blocks.size());

    // create threads
    vector<thread> workers;

    for (int i = 0; i < (int)blocks.size(); i++) {
        if (mode == "-cmt") {
            workers.emplace_back(worker_compress, cref(blocks), ref(results), i);
        } 
        else if (mode == "-dst") {
            workers.emplace_back(worker_decompress, cref(blocks), ref(results), i);
        }
        else {
            cout << "ERROR: Invalid mode\n";
            return 1;
        }
    }

    // wait for all threads
    for (auto &t : workers) t.join();

    // join all output blocks
    string final_output = join_blocks(results);

    // write output
    ofstream fout(outputFile, ios::binary);
    if (!fout) {
        cout << "ERROR: Cannot write output file -> " << outputFile << "\n";
        return 1;
    }

    fout << final_output;
    fout.close();

    cout << "SUCCESS: Created file -> " << outputFile << "\n";
    return 0;
}
