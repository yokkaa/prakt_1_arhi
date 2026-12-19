// Test-only raylib boundary: no window or GL driver. Never linked into the engine.
#include "raylib.h"
#include "rlgl.h"
#include "rlImGui.h"
void BeginDrawing(void) {}
void BeginMode3D(Camera3D camera) {}
void ClearBackground(Color color) {}
void CloseWindow(void) {}
void DrawCubeWiresV(Vector3 position, Vector3 size, Color color) {}
void DrawRectangle(int posX, int posY, int width, int height, Color color) {}
void DrawSphereWires(Vector3 centerPos, float radius, int rings, int slices, Color color) {}
void DrawText(const char *text, int posX, int posY, int fontSize, Color color) {}
void DrawTriangle(Vector2 v1, Vector2 v2, Vector2 v3, Color color) {}
void EndDrawing(void) {}
void EndMode3D(void) {}
void InitWindow(int width, int height, const char *title) {}
void SetExitKey(int key) {}
void SetTargetFPS(int fps) {}
void TraceLog(int logLevel, const char *text, ...) {}
bool WindowShouldClose(void) {return {};}
void rlDisableBackfaceCulling(void) {}
#ifndef MATERIAL_REAL_GL
void rlDisableVertexArray(void) {}
#endif
void rlDrawRenderBatchActive(void) {}
void rlEnableBackfaceCulling(void) {}
#ifndef MATERIAL_REAL_GL
bool rlEnableVertexArray(unsigned int vaoId) {return {};}
#endif
void rlEnableVertexAttribute(unsigned int index) {}
void rlImGuiBegin(void) {}
void rlImGuiEnd(void) {}
void rlImGuiSetup(bool darkTheme) {}
void rlImGuiShutdown(void) {}
unsigned int rlLoadVertexArray(void) {return {};}
unsigned int rlLoadVertexBuffer(const void *buffer, int size, bool dynamic) {return {};}
unsigned int rlLoadVertexBufferElement(const void *buffer, int size, bool dynamic) {return {};}
void rlSetBlendMode(int mode) {}
void rlSetLineWidth(float width) {}
#ifndef MATERIAL_REAL_GL
void rlSetUniformMatrix(int locIndex, Matrix mat) {}
#endif
void rlSetVertexAttribute(unsigned int index, int compSize, int type, bool normalized, int stride, int offset) {}
void rlUnloadVertexArray(unsigned int vaoId) {}
void rlUnloadVertexBuffer(unsigned int vboId) {}

// Window controls are platform-only in the headless material tests.
void SetConfigFlags(unsigned int) {}
void SetWindowMinSize(int,int) {}
void ToggleBorderlessWindowed() {}
bool IsKeyPressed(int) {return false;}

bool IsWindowReady(){return true;}
void TakeScreenshot(const char*){}
