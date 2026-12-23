cesspool_add_tests(
  ConfigurationTests
  LEVEL ut
  SOURCES ConfigurationCodecTests.cc ConfigurationTests.cc DeviceCredentialGeneratorTests.cc
  LIBRARIES configuration::configuration)
