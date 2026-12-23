cesspool_add_library(
  actors::cloud_sync_ao
  SOURCES src/CloudSyncAO.cc
  PUBLIC actors::messaging configuration::rnd_flags foundation::core security::entropy)
