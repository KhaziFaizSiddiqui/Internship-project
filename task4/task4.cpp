#include <iostream>
#include <string>
using namespace std;

// =======================
// Simple Compiler - Parser
// for Arithmetic Expressions
// Supports: + - * / and ( )
// =======================

string expr;
int pos = 0;

// Forward declarations
double parseExpression();
double parseTerm();
double parseFactor();

// Skip spaces
void skipSpaces() {
    while (pos < expr.size() && expr[pos] == ' ')
        pos++;
}

// Parse numbers or parenthesis
double parseFactor() {
    skipSpaces();

    // If '(' then evaluate inside bracket
    if (expr[pos] == '(') {
        pos++;
        double value = parseExpression();
        skipSpaces();
        if (expr[pos] == ')') pos++;
        return value;
    }

    // Parse number
    double num = 0;
    bool decimal = false;
    double place = 0.1;

    while (pos < expr.size() && (isdigit(expr[pos]) || expr[pos] == '.')) {
        if (expr[pos] == '.') {
            decimal = true;
            pos++;
            continue;
        }

        if (!decimal)
            num = num * 10 + (expr[pos] - '0');
        else {
            num += (expr[pos] - '0') * place;
            place /= 10;
        }

        pos++;
    }

    return num;
}

// Parse * and /
double parseTerm() {
    double value = parseFactor();

    while (true) {
        skipSpaces();
        if (pos >= expr.size()) break;

        char op = expr[pos];
        if (op == '*' || op == '/') {
            pos++;
            double next = parseFactor();
            if (op == '*') value *= next;
            else value /= next;
        } else break;
    }

    return value;
}

// Parse + and -
double parseExpression() {
    double value = parseTerm();

    while (true) {
        skipSpaces();
        if (pos >= expr.size()) break;

        char op = expr[pos];
        if (op == '+' || op == '-') {
            pos++;
            double next = parseTerm();
            if (op == '+') value += next;
            else value -= next;
        } else break;
    }

    return value;
}

// =======================
// MAIN FUNCTION
// =======================
int main() {
    cout << "===== SIMPLE COMPILER: Expression Evaluator =====\n";
    cout << "Enter expression (type 'exit' to quit)\n\n";

    while (true) {
        cout << ">> ";
        getline(cin, expr);

        if (expr == "exit") break;

        pos = 0;
        double result = parseExpression();
        cout << "RESULT = " << result << "\n\n";
    }

    return 0;
}
