cesspool_add_tests(
  DeviceIdentityTests
  LEVEL ut
  SOURCES DeviceCredentialGeneratorTests.cc DeviceIdTests.cc
  LIBRARIES device::identity)
