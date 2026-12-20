#include <expected>
#include <memory>
#include <panda/DeviceUuid.hpp>
#include <panda/Error.hpp>
#include <panda/cuda/Session.hpp>
#include <panda/cuda/SharedBuffer.hpp>
#include <panda/interop/ExternalBuffer.hpp>
#include <utility>

#include "CudaAdapter.hpp"
#include "CudaInterop.hpp"
#include "CudaSessionState.hpp"
#include "SharedCudaBufferState.hpp"

namespace panda::cuda
{
auto Session::create(const DeviceUuid& deviceUuid) -> Result<Session>
{
    auto state = std::make_shared<detail::CudaSessionState>(deviceUuid);
    auto native = detail::createInteropSession(deviceUuid);
    if (native.status != detail::NativeInteropStatus::Success)
    {
        return std::unexpected {detail::interopError(native.status,
                                                     native.nativeCode,
                                                     "Could not create a CUDA session",
                                                     native.cleanupCode)};
    }
    if (!native.session)
    {
        return std::unexpected {panda::makeError(ErrorCode::BackendFailure, "CUDA returned an empty session")};
    }
    state->setNativeSession(std::move(native.session));
    return Session {std::move(state)};
}

Session::Session(std::shared_ptr<detail::CudaSessionState> state)
    : _state {std::move(state)}
{
}

Session::Session(Session&&) noexcept = default;

auto Session::operator=(Session&&) noexcept -> Session& = default;

Session::~Session() = default;

auto Session::importBuffer(panda::interop::ExternalBuffer buffer) -> Result<SharedBuffer>
{
    if (_state == nullptr)
    {
        return std::unexpected {panda::makeError(ErrorCode::InvalidArgument, "CUDA session is closed")};
    }
    if (const auto valid = detail::validateExternalBuffer(buffer, _state->getDeviceUuid()); !valid)
    {
        return std::unexpected {valid.error()};
    }
    auto resource = std::make_shared<detail::SharedCudaBufferState>(std::move(buffer), _state);
    return resource->import().transform([&resource] {
        return SharedBuffer {std::move(resource)};
    });
}

auto Session::close() -> Result<void>
{
    if (_state != nullptr && _state.use_count() != 1)
    {
        return std::unexpected {
            panda::makeError(ErrorCode::ResourcesInUse, "Shared CUDA buffers still retain this session")};
    }
    _state.reset();
    return {};
}
}
