cesspool_add_library(
  actors::provisioning_ao
  SOURCES src/ProvisioningAO.cc
  PUBLIC actors::messaging security::entropy)
