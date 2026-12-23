cesspool_add_library(
  actors::wifi_ao
  SOURCES src/WiFiAO.cc
  PUBLIC actors::messaging foundation::core security::entropy)
