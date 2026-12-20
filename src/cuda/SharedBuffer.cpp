#include <cstdint>
#include <expected>
#include <memory>
#include <panda/Error.hpp>
#include <panda/cuda/SharedBuffer.hpp>
#include <panda/interop/ExternalBufferRelease.hpp>
#include <panda/resources/Buffer.hpp>
#include <utility>

#include "SharedCudaBufferState.hpp"

namespace panda::cuda
{
SharedBuffer::SharedBuffer() = default;

SharedBuffer::SharedBuffer(const SharedBuffer&) = default;

auto SharedBuffer::operator=(const SharedBuffer&) -> SharedBuffer& = default;

SharedBuffer::SharedBuffer(SharedBuffer&&) noexcept = default;

auto SharedBuffer::operator=(SharedBuffer&&) noexcept -> SharedBuffer& = default;

SharedBuffer::~SharedBuffer() = default;

SharedBuffer::SharedBuffer(std::shared_ptr<detail::SharedCudaBufferState> state)
    : _state {std::move(state)}
{
}

auto SharedBuffer::getBuffer() const -> panda::resources::Buffer
{
    return _state != nullptr ? _state->getBuffer() : panda::resources::Buffer {};
}

auto SharedBuffer::getSizeBytes() const noexcept -> std::uint64_t
{
    return _state != nullptr ? _state->getSizeBytes() : 0;
}

auto SharedBuffer::isValid() const noexcept -> bool
{
    return _state != nullptr;
}

auto SharedBuffer::submitWork(panda::interop::ExternalBufferRelease& release, const CudaWorkCallback& work)
    -> panda::Result<CudaWorkSubmission>
{
    auto state = _state;
    if (state == nullptr)
    {
        return std::unexpected {panda::makeError(panda::ErrorCode::InvalidArgument, "Shared CUDA buffer is empty")};
    }
    return state->submitWork(release, work);
}
}
