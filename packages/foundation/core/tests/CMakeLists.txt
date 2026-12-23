cesspool_add_tests(
  FoundationTests
  LEVEL ut
  SOURCES Crc32Tests.cc ExponentialBackoffTests.cc FixedStringTests.cc SpscQueueTests.cc
  LIBRARIES foundation::core)
