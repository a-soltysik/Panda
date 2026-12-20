#include <gtest/gtest.h>

#include <fstream>
#include <iostream>
#include <panda/diagnostics/log/Logger.hpp>
#include <sstream>
#include <utility>

#include "TemporaryDirectory.hpp"

TEST(Logger, StartsWithoutSinksAndWritesOnlyToApplicationSelectedSink)
{
    const auto directory = panda::test::TemporaryDirectory {};
    const auto path = directory.getPath() / "output.log";
    auto fileSink = panda::log::FileSink::open(path);
    ASSERT_TRUE(fileSink);
    auto logger = panda::log::Logger {};

    auto consoleOutput = std::ostringstream {};
    auto* originalBuffer = std::cerr.rdbuf(consoleOutput.rdbuf());
    logger.write(panda::log::Level::Info, "without sink");
    const auto sinkId = logger.addSink(std::move(*fileSink));
    logger.write(panda::log::Level::Info, "file entry");
    const auto sinkRemoved = logger.removeSink(sinkId);
    logger.write(panda::log::Level::Info, "after removal");
    std::cerr.rdbuf(originalBuffer);

    auto input = std::ifstream {path};
    const auto fileOpened = static_cast<bool>(input);
    auto fileContents = std::ostringstream {};
    fileContents << input.rdbuf();
    const auto contents = fileContents.str();
    EXPECT_TRUE(fileOpened);
    EXPECT_TRUE(sinkRemoved);
    EXPECT_TRUE(consoleOutput.str().empty());
    EXPECT_TRUE(contents.contains("file entry"));
    EXPECT_FALSE(contents.contains("without sink"));
    EXPECT_FALSE(contents.contains("after removal"));
}
