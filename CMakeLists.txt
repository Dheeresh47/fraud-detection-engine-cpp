cmake_minimum_required(VERSION 3.24)
project(fraud_detection LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
if(MINGW)
  add_link_options(-static) # the executables then run without MinGW's DLLs on PATH
endif()

# Some Windows CMake builds ship without a certificate list, so downloads fail. Borrow the one
# from Git for Windows; certificate checking stays on.
set(GIT_CA_BUNDLE "C:/Program Files/Git/mingw64/etc/ssl/certs/ca-bundle.crt")
if(WIN32 AND NOT CMAKE_TLS_CAINFO AND EXISTS "${GIT_CA_BUNDLE}")
  set(CMAKE_TLS_CAINFO "${GIT_CA_BUNDLE}")
endif()

include(FetchContent)
FetchContent_Declare(json
  URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
  URL_HASH SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_Declare(httplib
  URL https://github.com/yhirose/cpp-httplib/archive/refs/tags/v0.20.1.tar.gz
  URL_HASH SHA256=b74b1c2c150be2841eba80192f64d93e9a6711985b3ae8aaa1a9cec4863d1dd9
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  SOURCE_SUBDIR none) # header only: skip its own build files
FetchContent_Declare(sqlite
  URL https://sqlite.org/2025/sqlite-amalgamation-3500400.zip
  URL_HASH SHA256=1d3049dd0f830a025a53105fc79fd2ab9431aea99e137809d064d8ee8356b032
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(json httplib sqlite)

find_package(Threads REQUIRED)

add_library(sqlite3 STATIC ${sqlite_SOURCE_DIR}/sqlite3.c)
target_include_directories(sqlite3 SYSTEM PUBLIC ${sqlite_SOURCE_DIR})
target_link_libraries(sqlite3 PUBLIC Threads::Threads ${CMAKE_DL_LIBS})

add_library(engine STATIC src/engine/fraud_engine.cpp src/engine/csv_reader.cpp)
target_include_directories(engine PUBLIC src/engine)
if(NOT MSVC)
  target_compile_options(engine PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(fraud_cli src/main.cpp)
target_link_libraries(fraud_cli PRIVATE engine)

add_executable(fraud_server src/server/server_main.cpp src/server/service.cpp)
target_include_directories(fraud_server SYSTEM PRIVATE ${httplib_SOURCE_DIR})
target_link_libraries(fraud_server PRIVATE engine sqlite3 nlohmann_json::nlohmann_json)
if(WIN32)
  target_compile_definitions(fraud_server PRIVATE _WIN32_WINNT=0x0A00)
  target_link_libraries(fraud_server PRIVATE ws2_32 crypt32)
endif()

add_executable(features tools/features.cpp)
target_link_libraries(features PRIVATE engine)
add_executable(bench tools/bench.cpp)
target_link_libraries(bench PRIVATE engine)

enable_testing()
add_executable(engine_tests tests/engine_tests.cpp)
target_link_libraries(engine_tests PRIVATE engine)
add_test(NAME engine COMMAND engine_tests)
