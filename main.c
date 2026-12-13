/* Build (Windows/MinGW): gcc main.c calculator.c interface.c -o calculator.exe -IC:/raylib/w64devkit/include -LC:/raylib/w64devkit/lib -lraylib -lopengl32 -lgdi32 -lwinmm */
#include "interface.h"
#include "raylib.h"

int main(void) {
    calculatorInit();
    interfaceInit();

    while (!WindowShouldClose()) {
        interfaceUpdate();

        BeginDrawing();
        interfaceDraw();
        EndDrawing();
    }

    interfaceShutdown();
    return 0;
}
