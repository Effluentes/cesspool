# Which pin is connected to what: esp32/board/Pins.hh, generated from rnd_flags.yaml.
idf_component_register(REQUIRES esp_driver_gpio)

include("${CESSPOOL_ROOT_DIR}/cmake/GeneratedHeader.cmake")
idf_build_get_property(python PYTHON)
idf_build_get_property(chip IDF_TARGET)
cesspool_generate_header(${COMPONENT_LIB} generate_pins.py esp32/board/Pins.hh "${python}" "${chip}")
