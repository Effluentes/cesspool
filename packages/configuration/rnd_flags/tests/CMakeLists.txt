cesspool_add_tests(
  RndFlagsTests
  LEVEL ut
  SOURCES DeviceFlagsTests.cc FlagStoreTests.cc
  LIBRARIES configuration::rnd_flags)
