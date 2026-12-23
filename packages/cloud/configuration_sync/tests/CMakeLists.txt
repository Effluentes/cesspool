cesspool_add_tests(
  ConfigurationSyncTests
  LEVEL ut
  SOURCES BinaryPayloadCodecTests.cc DeviceIdentityTests.cc PayloadCodecDecoratorTests.cc ServerAddressTests.cc
  LIBRARIES cloud::configuration_sync)
