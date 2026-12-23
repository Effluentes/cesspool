set(NAME ${PACKAGE_NAME}_${MODULE_NAME})

add_library(${NAME} INTERFACE)
add_library(${PACKAGE_NAME}::${MODULE_NAME} ALIAS ${NAME})
set_target_properties(
  ${NAME}
  PROPERTIES OUTPUT_NAME "${PACKAGE_NAME}-${MODULE_NAME}"
             CXX_STANDARD 26
             CXX_EXTENSIONS OFF
             CXX_STANDARD_REQUIRED ON)

target_include_directories(${NAME} INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/../include/)
