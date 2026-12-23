cesspool_add_library(
  actors::cloud_sync_ao
  SOURCES src/CloudSyncAO.cc
  PUBLIC actors::common configuration::rnd_flags connectivity::backoff security::entropy)
