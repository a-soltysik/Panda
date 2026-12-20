#include <panda/interop/ExternalBufferRelease.hpp>
#include <panda/interop/ExternalTimelineValue.hpp>
#include <panda/resources/Buffer.hpp>
#include <utility>

namespace panda::interop
{
using resources::Buffer;

ExternalBufferRelease::ExternalBufferRelease() = default;

ExternalBufferRelease::ExternalBufferRelease(ExternalBufferRelease&& other) noexcept = default;

auto ExternalBufferRelease::operator=(ExternalBufferRelease&& other) noexcept -> ExternalBufferRelease& = default;

ExternalBufferRelease::~ExternalBufferRelease() = default;

ExternalBufferRelease::ExternalBufferRelease(panda::resources::Buffer buffer,
                                             ExternalTimelineValue waitValue,
                                             ExternalTimelineValue signalValue)
    : _buffer {std::move(buffer)},
      _waitValue {waitValue},
      _signalValue {signalValue}
{
}

auto ExternalBufferRelease::getWaitValue() const noexcept -> ExternalTimelineValue
{
    return _waitValue;
}

auto ExternalBufferRelease::getSignalValue() const noexcept -> ExternalTimelineValue
{
    return _signalValue;
}

auto ExternalBufferRelease::getBuffer() const noexcept -> const panda::resources::Buffer&
{
    return _buffer;
}

auto ExternalBufferRelease::isFaulted() const noexcept -> bool
{
    return _faulted;
}

void ExternalBufferRelease::markFaulted() noexcept
{
    _faulted = true;
}

auto ExternalBufferRelease::isFor(const panda::resources::Buffer& buffer) const noexcept -> bool
{
    return _buffer.isValid() && _buffer._resource == buffer._resource;
}

void ExternalBufferRelease::consume() noexcept
{
    _buffer = panda::resources::Buffer {};
}
}
