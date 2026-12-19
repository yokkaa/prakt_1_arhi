# Vendored scripting dependencies

- Lua 5.4.7: https://github.com/lua/lua/tree/v5.4.7
  Commit: 1ab3208a1fceb12fca8f24ba57d6e13c5bff15e3.
  Runtime .c/.h files; standalone interpreter, amalgamation and internal tests excluded.
  License: lua/LICENSE.txt (also in lua/lua.h).
- sol2 3.3.1: https://github.com/ThePhD/sol2/tree/v3.3.1
  Commit: dca62a0f02bb45f3de296de3ce00b1275eb34c25.
  Original include directory and LICENSE.txt.

Both are compiled from vendored sources; no system Lua lookup or download during build.
