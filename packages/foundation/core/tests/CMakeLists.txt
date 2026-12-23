cesspool_add_tests(
  FoundationTests
  LEVEL ut
  SOURCES AllDistinctTests.cc Crc32Tests.cc FixedStringTests.cc SpscQueueTests.cc
  LIBRARIES foundation::core)
