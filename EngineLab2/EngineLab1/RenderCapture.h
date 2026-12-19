#pragma once

// Keep platform headers out of renderer translation units: Win32 and raylib
// expose conflicting names (CloseWindow, ShowCursor, Rectangle and DrawText).
namespace RenderCapture {
void NextFrame();
}
