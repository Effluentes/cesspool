include_guard(GLOBAL)

# Generates a header from rnd_flags.yaml while configuring and adds it to the include path of a
# library. Editing the YAML file or the generator configures the build again.
#
#   cesspool_generate_header(<target> <generator in tools/> <header> <python> [<argument>...])
function(cesspool_generate_header target generator header python)
  set(definition "${CESSPOOL_ROOT_DIR}/rnd_flags.yaml")
  set(script "${CESSPOOL_ROOT_DIR}/tools/${generator}")
  set(include_dir "${CMAKE_CURRENT_BINARY_DIR}/generated")

  execute_process(
    COMMAND "${python}" "${script}" "${definition}" "${include_dir}/${header}" ${ARGN}
    RESULT_VARIABLE result
    ERROR_VARIABLE error)
  if(NOT result EQUAL 0)
    message(FATAL_ERROR "${header} was not generated: ${error}")
  endif()
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${definition}" "${script}")
  target_include_directories(${target} INTERFACE "${include_dir}")
endfunction()
