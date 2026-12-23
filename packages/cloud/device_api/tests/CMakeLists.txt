cesspool_add_tests(
  DeviceApiTests
  LEVEL ut
  SOURCES BinaryPayloadCodecTests.cc PayloadCodecDecoratorTests.cc ServerAddressTests.cc
  LIBRARIES cloud::device_api)
