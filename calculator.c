#include "calculator.h"

#include <ctype.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Calc calc;
static bool gUnicode = false;

/* ---------- helpers ---------- */
static const char *opText(char op) {
    switch (op) {
        case '*': return gUnicode ? "\u00d7" : "*";
        case '/': return gUnicode ? "\u00f7" : "/";
        case '-': return gUnicode ? "\u2212" : "-";
        default:  return "+";
    }
}

static void formatNumber(double v, char *buf, size_t n) {
    if (v == 0) v = 0;  /* drop negative zero */
    if (fabs(v) >= 1e15 || (fabs(v) > 0 && fabs(v) < 1e-10))
        snprintf(buf, n, "%.10g", v);
    else
        snprintf(buf, n, "%.15g", v);
}

static void showError(const char *msg) {
    calc.hasError = true;
    snprintf(calc.error, sizeof calc.error, "%s", msg);
    calc.expr[0] = 0;
}

static void clearAll(void) {
    double mem = calc.memory;
    bool hasMem = calc.hasMemory;
    memset(&calc, 0, sizeof calc);
    calc.memory = mem;          /* memory survives "C", like Windows */
    calc.hasMemory = hasMem;
    strcpy(calc.input, "0");
}

static double displayValue(void) {
    return calc.entering ? strtod(calc.input, NULL) : calc.current;
}

static void commitInput(void) {
    if (calc.entering) {
        calc.current = strtod(calc.input, NULL);
        calc.entering = false;
    }
}

static void updateExpr(void) {
    char a[32];
    formatNumber(calc.accumulator, a, sizeof a);
    snprintf(calc.expr, sizeof calc.expr, "%s %s", a, opText(calc.op));
}

static bool applyOp(char op, double a, double b, double *out) {
    switch (op) {
        case '+': *out = a + b; break;
        case '-': *out = a - b; break;
        case '*': *out = a * b; break;
        case '/':
            if (b == 0) {
                showError(a == 0 ? "Result is undefined" : "Cannot divide by zero");
                return false;
            }
            *out = a / b;
            break;
        default:  *out = b; break;
    }
    if (!isfinite(*out)) {
        showError("Overflow");
        return false;
    }
    return true;
}

/* ---------- input handlers ---------- */
static void inputDigit(char d) {
    if (!calc.entering) {
        calc.input[0] = 0;
        calc.entering = true;
        if (!calc.op) calc.expr[0] = 0;   /* a fresh number after "=" */
    }
    calc.waitingOperand = false;

    size_t len = strlen(calc.input);
    if (len >= MAX_DIGITS) return;

    if (strcmp(calc.input, "0") == 0) {
        calc.input[0] = d;
        calc.input[1] = 0;
    } else if (strcmp(calc.input, "-0") == 0) {
        calc.input[1] = d;
        calc.input[2] = 0;
    } else {
        calc.input[len] = d;
        calc.input[len + 1] = 0;
    }
}

static void inputDecimal(void) {
    if (!calc.entering) {
        strcpy(calc.input, "0");
        calc.entering = true;
        calc.waitingOperand = false;
    }
    if (strchr(calc.input, '.')) return;
    size_t len = strlen(calc.input);
    if (len >= MAX_DIGITS) return;
    calc.input[len] = '.';
    calc.input[len + 1] = 0;
}

static void pressOperator(char op) {
    if (calc.op && calc.waitingOperand) {   /* user changed their mind */
        calc.op = op;
        updateExpr();
        return;
    }
    commitInput();
    if (calc.op) {
        double r;
        if (!applyOp(calc.op, calc.accumulator, calc.current, &r)) return;
        calc.current = r;
    }
    calc.accumulator = calc.current;
    calc.op = op;
    calc.waitingOperand = true;
    calc.lastOp = 0;
    updateExpr();
}

static void pressEquals(void) {
    commitInput();
    double r = 0;
    char a[32], b[32];

    if (calc.op) {
        formatNumber(calc.accumulator, a, sizeof a);
        formatNumber(calc.current, b, sizeof b);
        if (!applyOp(calc.op, calc.accumulator, calc.current, &r)) return;
        calc.lastOp = calc.op;
        calc.lastOperand = calc.current;
        snprintf(calc.expr, sizeof calc.expr, "%s %s %s =", a, opText(calc.op), b);
        calc.op = 0;
    } else if (calc.lastOp) {          /* repeat last operation */
        formatNumber(calc.current, a, sizeof a);
        formatNumber(calc.lastOperand, b, sizeof b);
        if (!applyOp(calc.lastOp, calc.current, calc.lastOperand, &r)) return;
        snprintf(calc.expr, sizeof calc.expr, "%s %s %s =", a, opText(calc.lastOp), b);
    } else {
        return;
    }
    calc.current = r;
    calc.waitingOperand = false;
}

static void applyUnary(char a) {
    /* +/- while typing: flip the sign of the input text */
    if (a == 'n' && calc.entering) {
        size_t len = strlen(calc.input);
        if (calc.input[0] == '-') {
            memmove(calc.input, calc.input + 1, len);
        } else if (len < MAX_DIGITS + 1) {
            memmove(calc.input + 1, calc.input, len + 1);
            calc.input[0] = '-';
        }
        return;
    }

    double v = displayValue();
    double r = 0;
    switch (a) {
        case 'n': r = -v; break;
        case '%': r = calc.op ? calc.accumulator * v / 100.0 : v / 100.0; break;
        case 'q': r = v * v; break;
        case 'r':
            if (v < 0) { showError("Invalid input"); return; }
            r = sqrt(v);
            break;
        case 'i':
            if (v == 0) { showError("Cannot divide by zero"); return; }
            r = 1.0 / v;
            break;
    }
    if (!isfinite(r)) { showError("Overflow"); return; }

    calc.current = r;
    calc.entering = false;
    calc.waitingOperand = false;
}

static void clearEntry(void) {
    strcpy(calc.input, "0");
    calc.entering = false;
    calc.current = 0;
}

static void backspace(void) {
    if (!calc.entering) return;
    size_t len = strlen(calc.input);
    if (len > 1) calc.input[len - 1] = 0;
    else strcpy(calc.input, "0");
    if (strcmp(calc.input, "-") == 0) strcpy(calc.input, "0");
}

static void pressKey(char a) {
    if (calc.hasError) {                 /* any key dismisses an error */
        bool clearing = (a == 'C' || a == 'E');
        clearAll();
        if (clearing) return;
    }

    if (isdigit((unsigned char)a)) { inputDigit(a); return; }

    switch (a) {
        case '.':                          inputDecimal(); break;
        case '+': case '-':
        case '*': case '/':                pressOperator(a); break;
        case '=':                          pressEquals(); break;
        case 'C':                          clearAll(); break;
        case 'E':                          clearEntry(); break;
        case 'b':                          backspace(); break;
        case 'n': case '%':
        case 'q': case 'r': case 'i':      applyUnary(a); break;

        case 'M': calc.memory = 0; calc.hasMemory = false; break;
        case 'R':
            if (calc.hasMemory) {
                calc.current = calc.memory;
                calc.entering = false;
                calc.waitingOperand = false;
            }
            break;
        case 'S': calc.memory = displayValue(); calc.hasMemory = true; break;
        case 'P': calc.memory += displayValue(); calc.hasMemory = true; break;
        case 'm': calc.memory -= displayValue(); calc.hasMemory = true; break;
        default: break;
    }
}


Calc *calculatorState(void) {
    return &calc;
}

void calculatorInit(void) {
    clearAll();
}

void calculatorPressKey(char action) {
    pressKey(action);
}

void calculatorSetUnicode(bool enabled) {
    gUnicode = enabled;
}

void calculatorFormatNumber(double value, char *buffer, size_t size) {
    formatNumber(value, buffer, size);
}
