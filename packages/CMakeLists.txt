message(STATUS "Cesspool packages")
add_compile_options("$<$<COMPILE_LANG_AND_ID:CXX,GNU>:${GCC_FLAGS}>")
# add_subdirectory(observability)
add_subdirectory(configuration)
add_subdirectory(connectivity)
add_subdirectory(human_machine_interface)

