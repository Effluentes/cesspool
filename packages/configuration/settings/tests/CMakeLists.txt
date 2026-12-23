cesspool_add_tests(
  SettingsTests
  LEVEL ut
  SOURCES ConfigurationCodecTests.cc ConfigurationTests.cc
  LIBRARIES configuration::settings)
