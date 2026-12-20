#include <cstddef>
#include <exception>
#include <iostream>
#include <memory>
#include <panda/diagnostics/Assert.hpp>
#include <panda/diagnostics/log/Logger.hpp>
#include <span>
#include <tuple>

#include "Application.hpp"

auto main(int argc, char** argv) -> int
{
    try
    {
        std::ignore = panda::log::Logger::instance().addSink(std::make_unique<panda::log::StreamSink>(std::clog));
        return panda::application::run(std::span {argv, static_cast<std::size_t>(argc)});
    }
    catch (const std::exception& error)
    {
        panda::panic(error.what());
    }
}
