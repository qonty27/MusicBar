#pragma once
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

namespace media_session {
class CoverArt {
    using Pixels = std::vector<uint32_t>;
    std::shared_ptr<const Pixels> data;

  public:
    CoverArt() = default;

    explicit CoverArt(Pixels pixels) {
        if (!pixels.empty())
            data = std::make_shared<const Pixels>(std::move(pixels));
    }

    const Pixels& pixels() const {
        static const Pixels empty;
        return data ? *data : empty;
    }

    bool empty() const {
        return !data;
    }

    bool operator==(const CoverArt& other) const {
        return data == other.data || pixels() == other.pixels();
    }
};
}
