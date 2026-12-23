cesspool_add_tests(
  LogsTests
  LEVEL ut
  SOURCES LogExportTests.cc LoggerTests.cc LogRecordTests.cc LogUploadQueueTests.cc RingSinkTests.cc
  LIBRARIES observability::logs)
