message(STATUS "Cesspool runtime")
add_compile_options("$<$<COMPILE_LANG_AND_ID:CXX,GNU>:${GCC_FLAGS}>")

# qpcpp's ESP-IDF port pulls esp_libc/stdio.h before ssize_t exists unless sys/types.h
# was included first (LogRecord.hh is too late when headers include qpcpp before Logger).
if(DEFINED ENV{IDF_PATH})
  add_compile_options("$<$<COMPILE_LANG_AND_ID:CXX,GNU>:-include;sys/types.h>")
endif()

add_subdirectory(actors)
add_subdirectory(composite_root)
