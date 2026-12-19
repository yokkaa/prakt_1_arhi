#!/usr/bin/env bash
set -euo pipefail
project_root="$(cd "$(dirname "$0")/../.." && pwd)"
build_dir="$project_root/build-material-gl"
mkdir -p "$build_dir"
g++ -std=c++17 -O0 -shared -fPIC -DMATERIAL_REAL_GL -DIMGUI_ENABLE_TEST_ENGINE -pthread \
 "$project_root/EngineLab1/tests/MaterialRealGL.cpp" \
 "$project_root/EngineLab1/tests/MaterialRaylibStubs.cpp" \
 "$project_root/EngineLab1/tests/MaterialStb.cpp" \
 "$project_root/EngineLab1/tests/MaterialEditorTests.cpp" \
 "$project_root/external/imgui/imgui.cpp" "$project_root/external/imgui/imgui_draw.cpp" \
 "$project_root/external/imgui/imgui_widgets.cpp" "$project_root/external/imgui/imgui_tables.cpp" \
 "$project_root/EngineLab1/MaterialLoader.cpp" "$project_root/EngineLab1/ShaderLoader.cpp" \
 "$project_root/EngineLab1/RenderCapture.cpp" "$project_root/EngineLab1/TextureLoader.cpp" "$project_root/EngineLab1/RaylibRenderAdapter.cpp" \
 -I "$project_root/EngineLab1" -I "$project_root/external/json" -I "$project_root/external/stb" \
 -I "$project_root/external/glm" -I "$project_root/external/tracy/public" \
 -I "$project_root/external/imgui" -I "$project_root/external/rlImGui" \
 -I "$project_root/packages/raylib.5.5.0/build/native/include" \
 -Wl,-l:libGL.so.1 -ldl -o "$build_dir/material_gl.so"
cd "$project_root/EngineLab1"
python3 tests/run_material_egl.py "$build_dir/material_gl.so" "$@"
