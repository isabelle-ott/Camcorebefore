#include "os_release.hpp"
#include "doctor_status.hpp"
#include "probe_result.hpp"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <ios>
#include <sstream>
#include <string>
#include <array>
#include <fstream>
#include <utility>

namespace {

    constexpr std::string_view kOsReleasePath = "/etc/os-release";
    constexpr std::size_t kMaximumOsReleaseBytes = 64U * 1024U;

    camcore::detail::OsReleaseReadResult read_os_release_file() {
        std::ifstream input{
            std::string{kOsReleasePath},
            std::ios::in | std::ios::binary
        };

        if(!input.is_open()) {
            return {false, {}, "os_release_open_failed"};
        }

        std::string content;
        std::array<char, 4096> buffer{};

        while (input) {
            input.read(buffer.data(),
                       static_cast<std::streamsize>(buffer.size()));
            const std::streamsize bytes_read = input.gcount();

            if(bytes_read <= 0) {
                continue;
            }
            const auto count = static_cast<std::size_t>(bytes_read);
            if(content.size() > kMaximumOsReleaseBytes - count) {
                return {false, {}, "os_release_too_large"};
            }
            content.append(buffer.data(), count);
        }

        if(!input.eof()) {
            return {false, {}, "os_release_read_failed"};
        }

        return {true, std::move(content), "os_release_read_ok"};

    };

  [[nodiscard]] std::string_view trim(const std::string_view value) {
      std::size_t first = 0;
      while (first < value.size() &&
             std::isspace(static_cast<unsigned char>(value.at(first)))) {
          ++first;
      }

      std::size_t last = value.size();
      while (last > first &&
             std::isspace(static_cast<unsigned char>(value.at(last - 1)))) {
          --last;
      }

      return value.substr(first, last - first);
  }

  [[nodiscard]] std::string unquote(std::string_view value) {
      value = trim(value);

      if (value.size() >= 2 &&
          ((value.front() == '"' && value.back() == '"') ||
           (value.front() == '\'' && value.back() == '\''))) {
          value.remove_prefix(1);
          value.remove_suffix(1);
      }

      return std::string(value);
  }

  } // namespace

  namespace camcore::detail {

  ProbeResult parse_os_release(const std::string_view content) {
      std::string id;
      std::string version_id;
      std::istringstream input{std::string(content)};
      std::string line;

      while (std::getline(input, line)) {
          const std::string_view line_view{line};
          const std::size_t separator = line_view.find('=');

          if (separator == std::string_view::npos) {
              continue;
          }

          const std::string_view key = trim(line_view.substr(0, separator));
          const std::string value = unquote(line_view.substr(separator + 1));

          if (key == "ID") {
              id = value;
          } else if (key == "VERSION_ID") {
              version_id = value;
          }
      }

      if (id.empty() || version_id.empty()) {
          return {
              ProbeStatus::unknown,
              "os-release metadata incomplete",
              {},
              "missing_required_fields"
          };
      }

      return {
          ProbeStatus::verified,
          "os-release metadata verified",
          {
              std::string{"ID="} + id,
              std::string{"VERSION_ID="} + version_id
          },
          "required_fields_present"
      };
  }

  ProbeResult collect_os_probe(const OsReleaseReader reader) {
    if(reader == nullptr) {
        return {
            ProbeStatus::unknown,
            "unable to read os-release metadata",
            {},
            "os_release_reader_missing"
        };
    }

    const OsReleaseReadResult read_result = reader();
    if(!read_result.success) {
        return {
            ProbeStatus::unknown,
            "unable to read os-release metadata",
            {},
            read_result.reason.empty()
                ? "os_release_read_failed"
                : read_result.reason
        };
    }

    return parse_os_release(read_result.content);
  }

  ProbeResult collect_os_probe() {
      return collect_os_probe(read_os_release_file);
    }
} // namespace camcore::detail
