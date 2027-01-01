cmake_minimum_required(VERSION 3.20)
project(polyglot_forge VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(FORGE_BUILD_TESTS "Build unit tests" ON)
option(FORGE_BUILD_FUZZ "Build libFuzzer target" OFF)
option(FORGE_WITH_LLAMA "Link llama.cpp for in-process inference" ON)
option(FORGE_WERROR "Treat warnings as errors" OFF)
option(FORGE_SANITIZE "Enable ASan and UBSan" OFF)
option(FORGE_COVERAGE "Enable coverage flags" OFF)
option(FORGE_BUILD_GUI "Build the desktop GUI" ON)

if(MSVC)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
  # llama.cpp v1.3.0 still passes u8 string literals to const char* APIs.
  # MSVC C++20 otherwise types those literals as char8_t and the dependency fails to compile.
  add_compile_options(/Zc:char8_t-)
endif()

function(forge_strict target)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /utf-8)
    if(FORGE_WERROR)
      target_compile_options(${target} PRIVATE /WX)
    endif()
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    if(FORGE_WERROR)
      target_compile_options(${target} PRIVATE -Werror)
    endif()
    if(FORGE_SANITIZE)
      target_compile_options(${target} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
      target_link_options(${target} PRIVATE -fsanitize=address,undefined)
    endif()
    if(FORGE_COVERAGE)
      target_compile_options(${target} PRIVATE -O0 -g --coverage)
      target_link_options(${target} PRIVATE --coverage)
    endif()
  endif()
endfunction()

# Vendored OSS: nlohmann/json and the tree-sitter C runtime.
add_library(tree_sitter STATIC
  third_party/tree-sitter/src/lib.c
)
target_include_directories(tree_sitter PUBLIC
  third_party/tree-sitter/include
  third_party/tree-sitter/src
)
if(NOT MSVC)
  target_compile_options(tree_sitter PRIVATE -w)
endif()

function(forge_add_grammar name symbol)
  set(dir ${CMAKE_SOURCE_DIR}/third_party/grammars/${name})
  if(NOT EXISTS ${dir}/parser.c)
    return()
  endif()
  set(srcs ${dir}/parser.c)
  if(EXISTS ${dir}/scanner.c)
    list(APPEND srcs ${dir}/scanner.c)
  endif()
  add_library(ts_${name} STATIC ${srcs})
  target_include_directories(ts_${name} PUBLIC ${dir} third_party/tree-sitter/include)
  if(NOT MSVC)
    target_compile_options(ts_${name} PRIVATE -w)
  endif()
  set(FORGE_GRAMMAR_LIBS ${FORGE_GRAMMAR_LIBS} ts_${name} PARENT_SCOPE)
  set(FORGE_GRAMMAR_DEFS ${FORGE_GRAMMAR_DEFS} FORGE_TS_${symbol} PARENT_SCOPE)
endfunction()

forge_add_grammar(java JAVA)
forge_add_grammar(javascript JAVASCRIPT)
forge_add_grammar(python PYTHON)
forge_add_grammar(c C)
forge_add_grammar(go GO)
forge_add_grammar(json JSON)
forge_add_grammar(rust RUST)

add_library(forge_lib
  src/fsutil.cpp
  src/registry.cpp
  src/detect.cpp
  src/symbols.cpp
  src/scan.cpp
  src/javaee.cpp
  src/json_out.cpp
  src/plan.cpp
  src/generate.cpp
  src/verify.cpp
  src/ai.cpp
  src/migrate.cpp
  src/transforms.cpp
  src/gui_model.cpp
)
target_include_directories(forge_lib PUBLIC include third_party)
target_link_libraries(forge_lib PUBLIC tree_sitter ${FORGE_GRAMMAR_LIBS})
target_compile_definitions(forge_lib PUBLIC ${FORGE_GRAMMAR_DEFS})
if(WIN32)
  target_compile_definitions(forge_lib PUBLIC _CRT_SECURE_NO_WARNINGS)
endif()
forge_strict(forge_lib)

if(FORGE_WITH_LLAMA)
  include(FetchContent)
  set(LLAMA_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  set(LLAMA_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(LLAMA_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
  set(LLAMA_BUILD_SERVER OFF CACHE BOOL "" FORCE)
  set(LLAMA_BUILD_COMMON OFF CACHE BOOL "" FORCE)
  set(LLAMA_BUILD_APP OFF CACHE BOOL "" FORCE)
  # Portable release: do not bake the CI CPU into the binary. ggml loads the
  # best CPU backend at runtime (x64, sse42, haswell/AVX2, and AVX-512 variants).
  set(GGML_NATIVE OFF CACHE BOOL "" FORCE)
  set(GGML_BACKEND_DL ON CACHE BOOL "" FORCE)
  set(GGML_CPU_ALL_VARIANTS ON CACHE BOOL "" FORCE)
  set(GGML_AVX512 OFF CACHE BOOL "" FORCE)
  set(BUILD_SHARED_LIBS ON CACHE BOOL "" FORCE)
  set(GGML_CCACHE OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(
    llama
    GIT_REPOSITORY https://github.com/ggml-org/llama.cpp.git
    GIT_TAG v1.3.0
    GIT_SHALLOW TRUE
  )
  FetchContent_MakeAvailable(llama)
  set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
  add_library(forge_llama SHARED src/llama_plugin.cpp)
  target_include_directories(forge_llama PRIVATE include)
  target_link_libraries(forge_llama PRIVATE llama)
  set_target_properties(forge_llama PROPERTIES
    OUTPUT_NAME forge_llama
    BUILD_RPATH "$ORIGIN"
    INSTALL_RPATH "$ORIGIN")
  target_compile_definitions(forge_lib PUBLIC FORGE_WITH_LLAMA=1)

  # llama.cpp writes shared backends to <build>/bin. The loader looks beside the executable.
  set(FORGE_LLAMA_RUNTIME_DIR "${CMAKE_BINARY_DIR}/bin")
  if(MSVC)
    set(FORGE_LLAMA_RUNTIME_DIR "${CMAKE_BINARY_DIR}/bin/$<CONFIG>")
  endif()
  add_custom_command(TARGET forge_llama POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${FORGE_LLAMA_RUNTIME_DIR}" "$<TARGET_FILE_DIR:forge_llama>"
    COMMENT "Copy ggml CPU backends next to forge_llama")
endif()

add_executable(forge src/main.cpp)
target_link_libraries(forge PRIVATE forge_lib)
set_target_properties(forge PROPERTIES OUTPUT_NAME forge BUILD_RPATH "$ORIGIN" INSTALL_RPATH "$ORIGIN")
forge_strict(forge)
if(FORGE_WITH_LLAMA)
  add_dependencies(forge forge_llama)
endif()

if(FORGE_BUILD_GUI)
  include(FetchContent)
  set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
  set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(GLFW_BUILD_WAYLAND OFF CACHE BOOL "" FORCE)
  set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(
    glfw
    GIT_REPOSITORY https://github.com/glfw/glfw.git
    GIT_TAG 3.4
    GIT_SHALLOW TRUE
  )
  FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.91.8
    GIT_SHALLOW TRUE
  )
  FetchContent_MakeAvailable(glfw imgui)

  add_library(forge_gui_lib
    src/gui_app.cpp
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp
  )
  target_include_directories(forge_gui_lib PUBLIC
    include
    third_party/stb
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends
  )
  target_link_libraries(forge_gui_lib PUBLIC glfw)
  target_sources(forge_gui_lib PRIVATE src/gui_model_client.cpp)

  add_library(forge_engine SHARED src/engine_exports.cpp)
  target_link_libraries(forge_engine PRIVATE forge_lib)
  set_target_properties(forge_engine PROPERTIES OUTPUT_NAME forge_engine)
  if(APPLE)
    target_link_libraries(forge_gui_lib PUBLIC "-framework OpenGL" "-framework Cocoa" "-framework IOKit" "-framework CoreVideo")
  elseif(UNIX)
    find_package(OpenGL REQUIRED)
    target_link_libraries(forge_gui_lib PUBLIC OpenGL::GL)
  elseif(WIN32)
    target_link_libraries(forge_gui_lib PUBLIC opengl32)
  endif()

  target_compile_definitions(forge PRIVATE FORGE_BUILD_GUI=1)
  add_dependencies(forge forge-gui)

  add_executable(forge-gui WIN32 src/gui_main.cpp)
  target_link_libraries(forge-gui PRIVATE forge_gui_lib)
  set_target_properties(forge-gui PROPERTIES OUTPUT_NAME forge-gui BUILD_RPATH "$ORIGIN" INSTALL_RPATH "$ORIGIN")
  if(UNIX AND NOT APPLE)
    target_link_libraries(forge-gui PRIVATE dl)
    target_link_libraries(forge_lib PUBLIC dl)
  endif()
endif()

if(FORGE_BUILD_TESTS)
  include(FetchContent)
  FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.tar.gz
  )
  set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(googletest)
  enable_testing()
  add_executable(forge_tests
    tests/test_detect.cpp
    tests/test_javaee.cpp
    tests/test_rules.cpp
    tests/test_ai.cpp
    tests/test_robust.cpp
    tests/test_gui.cpp
  )
  target_link_libraries(forge_tests PRIVATE forge_lib GTest::gtest_main)
  if(FORGE_WITH_LLAMA)
    add_dependencies(forge_tests forge_llama)
  endif()
  if(FORGE_BUILD_GUI)
    target_link_libraries(forge_tests PRIVATE forge_gui_lib)
  endif()
  target_compile_definitions(forge_tests PRIVATE FORGE_SOURCE_DIR="${CMAKE_SOURCE_DIR}" FORGE_BINARY_DIR="$<TARGET_FILE_DIR:forge>")
  forge_strict(forge_tests)
  include(GoogleTest)
  gtest_discover_tests(forge_tests)

  add_executable(forge_bench bench/bench_scan.cpp)
  target_link_libraries(forge_bench PRIVATE forge_lib)
  forge_strict(forge_bench)
endif()

if(FORGE_BUILD_FUZZ)
  add_executable(forge_fuzz tests/fuzz_extract.cpp)
  target_link_libraries(forge_fuzz PRIVATE forge_lib)
  target_compile_options(forge_fuzz PRIVATE -fsanitize=fuzzer,address,undefined)
  target_link_options(forge_fuzz PRIVATE -fsanitize=fuzzer,address,undefined)
endif()
