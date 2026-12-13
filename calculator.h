#ifndef CALCULATOR_H
#define CALCULATOR_H

#include <stdbool.h>
#include <stddef.h>

#define MAX_DIGITS 15

typedef struct {
    double current;
    double accumulator;
    char op;
    bool waitingOperand;
    char input[MAX_DIGITS + 3];
    bool entering;
    char lastOp;
    double lastOperand;
    double memory;
    bool hasMemory;
    bool hasError;
    char error[32];
    char expr[64];
} Calc;

void calculatorInit(void);
Calc *calculatorState(void);
void calculatorPressKey(char action);
void calculatorSetUnicode(bool enabled);
void calculatorFormatNumber(double value, char *buffer, size_t size);

#endif
