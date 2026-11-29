#include <cstddef>
#include <exception>
#include <panda/diagnostics/Assert.hpp>
#include <span>

#include "Application.hpp"

auto main(int argc, char** argv) -> int
{
    try
    {
        return panda::application::run(std::span {argv, static_cast<std::size_t>(argc)});
    }
    catch (const std::exception& error)
    {
        panda::panic(error.what());
    }
}
