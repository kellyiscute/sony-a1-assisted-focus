cmake_minimum_required(VERSION 3.22)
project(afbridge C)
add_library(afbridge SHARED bridge.c)
target_compile_options(afbridge PRIVATE -Wall -Wextra -Werror)
