cesspool_add_library(
  actors::wifi_ao
  SOURCES src/WiFiAO.cc
  PUBLIC actors::common connectivity::backoff security::entropy)
