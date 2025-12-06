#include <iostream>
#include <fstream>
#include <string>
using namespace std;

void writeFile(const string &filename) {
    ofstream file(filename);  // Opens file in write mode (overwrites)
    if (!file) {
        cout << "Error opening file!\n";
        return;
    }

    string text;
    cout << "Enter text to WRITE into the file (type END to finish):\n";

    while (true) {
        getline(cin, text);
        if (text == "END") break;
        file << text << endl;
    }

    file.close();
    cout << "Data written successfully!\n";
}

void appendFile(const string &filename) {
    ofstream file(filename, ios::app); // Opens file in append mode
    if (!file) {
        cout << "Error opening file!\n";
        return;
    }

    string text;
    cout << "Enter text to APPEND to the file (type END to finish):\n";

    while (true) {
        getline(cin, text);
        if (text == "END") break;
        file << text << endl;
    }

    file.close();
    cout << "Data appended successfully!\n";
}

void readFile(const string &filename) {
    ifstream file(filename);
    if (!file) {
        cout << "Error opening file or file doesn't exist!\n";
        return;
    }

    string line;
    cout << "\n----- FILE CONTENT -----\n";
    while (getline(file, line)) {
        cout << line << endl;
    }
    cout << "-------------------------\n";

    file.close();
}

int main() {
    string filename = "data.txt";
    int choice;

    while (true) {
        cout << "\n===== FILE MANAGEMENT TOOL =====\n";
        cout << "1. Write to File\n";
        cout << "2. Append to File\n";
        cout << "3. Read File\n";
        cout << "4. Exit\n";
        cout << "Enter your choice: ";
        cin >> choice;
        cin.ignore(); // Clear input buffer

        if (choice == 1)
            writeFile(filename);
        else if (choice == 2)
            appendFile(filename);
        else if (choice == 3)
            readFile(filename);
        else if (choice == 4)
            break;
        else
            cout << "Invalid choice. Try again.\n";
    }

    return 0;
}
