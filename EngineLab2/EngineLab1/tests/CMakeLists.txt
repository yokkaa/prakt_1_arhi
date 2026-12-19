cmake_minimum_required(VERSION 3.16)
project(ScriptSystemTests LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../..")
file(GLOB LUA_SOURCES CONFIGURE_DEPENDS "${ROOT}/external/lua/*.c")
add_library(test_lua STATIC ${LUA_SOURCES})
target_include_directories(test_lua PUBLIC "${ROOT}/external/lua")
if(UNIX)
    target_compile_definitions(test_lua PRIVATE LUA_USE_POSIX)
    target_link_libraries(test_lua PUBLIC m)
endif()
add_executable(script_tests ScriptSystemTests.cpp
    ../ScriptSystem.cpp ../ScriptBindings.cpp ../ScriptWorldAPI.cpp ../Logger.cpp)
target_include_directories(script_tests PRIVATE ".." "${ROOT}/external/sol2/include" "${ROOT}/external/json")
target_link_libraries(script_tests PRIVATE test_lua)
find_package(Threads REQUIRED)
enable_testing()
add_test(NAME script_tests COMMAND script_tests
    "${CMAKE_CURRENT_BINARY_DIR}/fixtures" "${CMAKE_CURRENT_SOURCE_DIR}/../Scripts/bindings_demo.lua")

add_executable(gameplay_tests GameplayTests.cpp ../PhysicsSystem.cpp
    ../ScriptSystem.cpp ../ScriptBindings.cpp ../ScriptWorldAPI.cpp ../Logger.cpp)
target_include_directories(gameplay_tests PRIVATE ".." "${ROOT}/external/sol2/include" "${ROOT}/external/json")
target_link_libraries(gameplay_tests PRIVATE test_lua)
add_test(NAME gameplay_tests COMMAND gameplay_tests
    "${CMAKE_CURRENT_BINARY_DIR}/gameplay-fixtures" "${CMAKE_CURRENT_SOURCE_DIR}/../Scripts/bootstrap.lua")

add_executable(async_reload_tests AsyncReloadTests.cpp
    ../ScriptSystem.cpp ../ScriptBindings.cpp ../ScriptWorldAPI.cpp ../Logger.cpp)
target_include_directories(async_reload_tests PRIVATE ".." "${ROOT}/external/sol2/include" "${ROOT}/external/json")
target_link_libraries(async_reload_tests PRIVATE test_lua)
add_test(NAME async_reload_tests COMMAND async_reload_tests "${CMAKE_CURRENT_BINARY_DIR}/async-fixtures")
add_executable(behaviour_component_tests BehaviourComponentTests.cpp
    ../ScriptSystem.cpp ../ScriptBindings.cpp ../ScriptWorldAPI.cpp ../Logger.cpp)
target_include_directories(behaviour_component_tests PRIVATE ".." "${ROOT}/external/sol2/include" "${ROOT}/external/json")
target_link_libraries(behaviour_component_tests PRIVATE test_lua)
add_test(NAME behaviour_component_tests COMMAND behaviour_component_tests "${CMAKE_CURRENT_BINARY_DIR}/component-fixtures")
foreach(t script_tests gameplay_tests async_reload_tests behaviour_component_tests)
    target_sources(${t} PRIVATE "${ROOT}/external/tracy/public/TracyClient.cpp")
    target_include_directories(${t} PRIVATE "${ROOT}/external/tracy/public")
    target_link_libraries(${t} PRIVATE Threads::Threads)
endforeach()

# Data validation; actual GPU integration is run by run_material_gl.sh.
add_executable(material_tests MaterialSystemTests.cpp ../MaterialLoader.cpp)
target_include_directories(material_tests PRIVATE ".." "${ROOT}/external/json")
add_test(NAME material_tests COMMAND material_tests "${CMAKE_CURRENT_BINARY_DIR}/material-fixtures")
