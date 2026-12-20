#pragma once

#include <memory>
#include <panda/DeviceUuid.hpp>
#include <panda/Error.hpp>
#include <panda/cuda/SharedBuffer.hpp>
#include <panda/interop/ExternalBuffer.hpp>

namespace panda::cuda
{
namespace detail
{
class CudaSessionState;
}

/// @brief Move-only CUDA session matched to a generic device identity.
/// The session owns a copied UUID and CUDA stream, independently of Engine. The
/// originating Engine must outlive every imported SharedBuffer and its copies.
class Session final
{
public:
    /// @brief Copies a device UUID, matches the CUDA device and creates a non-blocking stream.
    /// @param deviceUuid UUID from Engine::getDeviceInfo().deviceUuid.
    /// @return A session, or an actionable Unsupported/initialization error.
    [[nodiscard]] static auto create(const DeviceUuid& deviceUuid) -> Result<Session>;

    Session(const Session&) = delete;
    auto operator=(const Session&) -> Session& = delete;
    /// @brief Transfers ownership of the session facade.
    Session(Session&& other) noexcept;
    /// @brief Closes this facade and takes ownership from other.
    auto operator=(Session&& other) noexcept -> Session&;
    ~Session();

    /// @brief Imports one Panda-owned dedicated external buffer and its optional paired semaphore.
    /// @return A shared owner, or an error. Unsupported usages and memory/semaphore handle
    /// combinations are reported; no CPU copy is used. Importing the semaphore does not
    /// synchronize with Vulkan.
    [[nodiscard]] auto importBuffer(panda::interop::ExternalBuffer buffer) -> Result<SharedBuffer>;

    /// @brief Closes this facade when no SharedBuffer retains the session.
    /// @return `ResourcesInUse` while any shared buffer still needs its mapping or stream.
    [[nodiscard]] auto close() -> Result<void>;

private:
    explicit Session(std::shared_ptr<detail::CudaSessionState> state);

    std::shared_ptr<detail::CudaSessionState> _state;
};
}
