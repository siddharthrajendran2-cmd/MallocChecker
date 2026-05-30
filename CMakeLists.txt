cmake_minimum_required(VERSION 3.13)
project(MallocChecker)

set(CMAKE_CXX_STANDARD 17)

find_package(LLVM REQUIRED CONFIG
  PATHS /usr/lib/llvm-18/lib/cmake/llvm NO_DEFAULT_PATH)

find_package(Clang REQUIRED CONFIG
  PATHS /usr/lib/llvm-18/lib/cmake/clang NO_DEFAULT_PATH)

include_directories(
  ${LLVM_INCLUDE_DIRS}
  ${CLANG_INCLUDE_DIRS}
)

add_definitions(${LLVM_DEFINITIONS})

add_library(MallocChecker SHARED MallocChecker.cpp)

target_link_libraries(MallocChecker
  PRIVATE
  clangTooling
  clangASTMatchers
  clangBasic
  clangAST
  clangFrontend
)

set_target_properties(MallocChecker PROPERTIES
  CXX_VISIBILITY_PRESET hidden
)
