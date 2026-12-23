cesspool_add_tests(
  ProvisioningTests
  LEVEL ut
  SOURCES PairingPasskeyTests.cc ProvisioningProtocolTests.cc
  LIBRARIES connectivity::provisioning)
