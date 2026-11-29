panda_add_test(panda_integration_base integration
    SOURCES FileLogging.cpp HostInfo.cpp Logger.cpp
    LIBRARIES panda_base PandaTest::TemporaryDirectory)
