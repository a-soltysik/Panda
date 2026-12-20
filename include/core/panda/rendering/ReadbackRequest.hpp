#pragma once

/// @file
/// Asynchronous offscreen image readback request.

#include <memory>
#include <optional>
#include <panda/Error.hpp>
#include <panda/image/Rgba8Image.hpp>
#include <panda/submission/CompletionPoint.hpp>

namespace panda::rendering
{
namespace detail
{
class ReadbackRequestImpl;
}

class OffscreenRenderer;

/// @brief Move-only readback request borrowing its Engine until received or abandoned.
/// Destruction does not wait; Engine retains the copy resources until GPU completion.
class ReadbackRequest final
{
public:
    ReadbackRequest(const ReadbackRequest&) = delete;
    auto operator=(const ReadbackRequest&) -> ReadbackRequest& = delete;
    /// @brief Transfers the request and its completion point.
    /// @param other Request to transfer from.
    ReadbackRequest(ReadbackRequest&& other) noexcept;
    /// @brief Abandons this request and takes the source request.
    /// @param other Request to transfer from.
    auto operator=(ReadbackRequest&& other) noexcept -> ReadbackRequest&;
    ~ReadbackRequest();

    /// @brief Returns the completion point for the submitted copy.
    [[nodiscard]] auto getCompletionPoint() const -> submission::CompletionPoint;

    /// @brief Receives the copied pixels if GPU work is complete, without waiting.
    /// @return Pixels and consumes the request when ready, an empty optional while pending, or InvalidArgument
    /// after the request has been consumed.
    [[nodiscard]] auto tryRead() -> Result<std::optional<image::Rgba8Image>>;

private:
    friend class OffscreenRenderer;
    ReadbackRequest(std::unique_ptr<detail::ReadbackRequestImpl> implementation,
                    submission::CompletionPoint completion);

    std::unique_ptr<detail::ReadbackRequestImpl> _implementation;
    submission::CompletionPoint _completion;
    bool _consumed {false};
};
}
