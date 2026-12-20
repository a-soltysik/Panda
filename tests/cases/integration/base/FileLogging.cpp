#include <gtest/gtest.h>

#include <cstddef>
#include <format>
#include <fstream>
#include <panda/diagnostics/log/Logger.hpp>
#include <sstream>

#include "TemporaryDirectory.hpp"

TEST(FileLoggingIntegration, AppendsEntriesAndReportsOpenFailure)
{
    const auto directory = panda::test::TemporaryDirectory {};
    const auto path = directory.getPath() / "output.log";
    for (auto iteration = std::size_t {0}; iteration < 2; ++iteration)
    {
        auto sink = panda::log::FileSink::open(path);
        ASSERT_TRUE(sink.has_value());
        const auto entry =
            panda::log::Entry {.message = std::format("entry {}", iteration), .location = {}, .time = {}};
        ASSERT_TRUE((*sink)->write(entry).has_value());
        ASSERT_TRUE((*sink)->flush().has_value());
    }
    const auto input = std::ifstream {path};
    auto contents = std::stringstream {};
    contents << input.rdbuf();
    EXPECT_TRUE(contents.str().contains("entry 0"));
    EXPECT_TRUE(contents.str().contains("entry 1"));
    const auto missing = directory.getPath() / "missing" / "output.log";
    const auto failure = panda::log::FileSink::open(missing);
    ASSERT_FALSE(failure.has_value());
    EXPECT_TRUE(failure.error().contains(missing.string()));
}
