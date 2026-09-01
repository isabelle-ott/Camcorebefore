#pragma once

#include <cstddef>

namespace camcore::detail {

class MappedRegion {
public:
    MappedRegion() noexcept;
    MappedRegion(void* address, std::size_t length) noexcept;
    ~MappedRegion() noexcept;

    MappedRegion(const MappedRegion&) = delete;
    MappedRegion& operator=(const MappedRegion&) = delete;
    MappedRegion(MappedRegion&& other) noexcept;
    MappedRegion& operator=(MappedRegion&&other) noexcept;

    [[nodiscard]] void* data() const noexcept;
    [[nodiscard]] std::size_t size() const noexcept;
    [[nodiscard]] bool valid() const noexcept;
    void reset() noexcept;

private:
    void* address_{nullptr};
    std::size_t length_{0};
};

} // namespace camcore::detail