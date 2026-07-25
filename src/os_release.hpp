#pragma once

#include "probe_result.hpp"
#include <string_view>
#include <string.h>


namespace camcore::detail {

    struct OsReleaseReadResult final {
        const bool success;
        const std::string content;
        const std::string reason;
    };

    using OsReleaseReader = OsReleaseReadResult (*)();

    [[nodiscard]] ProbeResult parse_os_release(std::string_view content);

    [[nodiscard]] ProbeResult collect_os_probe(OsReleaseReader reader);

    [[nodiscard]] ProbeResult collect_os_probe();
  
} // namespace camcore::detail