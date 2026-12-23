include_guard(GLOBAL)

# cesspool::warnings carries the warning flags of project code. Link it PRIVATE, so third-party
# code and users of a library are not affected.
option(CESSPOOL_STRICT_WARNINGS "Enable the full warning set used for firmware" ON)

set(flags -Wall -Wextra -Wpedantic -Werror)
if(CESSPOOL_STRICT_WARNINGS)
  list(
    APPEND
    flags
    -Wcast-align
    -Wconversion
    -Wdouble-promotion
    -Wduplicated-branches
    -Wduplicated-cond
    -Weffc++
    -Wformat=2
    -Wlogical-op
    -Wmisleading-indentation
    -Wnon-virtual-dtor
    -Wnull-dereference
    -Wold-style-cast
    -Woverloaded-virtual
    -Wpointer-arith
    -Wshadow
    -Wsign-conversion
    -Wstrict-overflow=2
    -Wswitch-default
    -Wswitch-enum
    -Wundef
    -Wunreachable-code
    -Wunused
    -Wuseless-cast)
endif()

add_library(cesspool_warnings INTERFACE)
add_library(cesspool::warnings ALIAS cesspool_warnings)
target_compile_options(cesspool_warnings INTERFACE "$<$<COMPILE_LANG_AND_ID:CXX,GNU>:${flags}>")
unset(flags)
