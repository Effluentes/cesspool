message(STATUS "Cesspool runtime")
add_compile_options("$<$<COMPILE_LANG_AND_ID:CXX,GNU>:${GCC_FLAGS}>")

add_subdirectory(actors)
add_subdirectory(composite_root)
