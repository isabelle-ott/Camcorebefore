#include "cpu_probe.hpp"
#include <array>
#include <cerrno>
#include <cstddef>
#include <fstream>
#include <ios>
#include <string>
#include <string_view>
#include <sys/utsname.h>
#include <utility>
#include <vector>

namespace {

constexpr std::string_view k_cpuinfo_path = "/proc/cpuinfo";
constexpr std::string_view k_device_tree_model_path = "/proc/device-tree/model";
constexpr std::size_t k_cpuinfo_limit = 1024U * 1024U;
constexpr std::size_t k_device_tree_model_limit = 4096U;

struct BoundedFileRead final {
    const bool success;
    const std::string content;
    const int error_number;
};

[[nodiscard]] BoundedFileRead read_bounded_file(
    const std::string_view path,
    const std::size_t limit
) {
    std::ifstream input{
        std::string{path},
        std::ios::in | std::ios::binary
    };

    if (!input.is_open()) {
        const int error_number = errno == 0 ? EIO : errno;
        return {false, {}, error_number};
    }

    std::string content;
    std::array<char, 4096> buffer{};

    while (input) {
        input.read(
            buffer.data(),
            static_cast<std::streamsize>(buffer.size())
        );
        const std::streamsize bytes_read = input.gcount();

        if (bytes_read <= 0) {
            continue;
        }

        const std::size_t count = static_cast<std::size_t>(bytes_read);
        if (content.size() > limit || count > limit - content.size()) {
            return {false, {}, EFBIG};
        }

        content.append(buffer.data(), count);
    }

    if (!input.eof()) {
        const int error_number = errno == 0 ? EIO : errno;
        return {false, {}, error_number};
    }

    return {true, std::move(content), 0};
}

[[nodiscard]] camcore::detail::CpuObservation
read_cpu_information_from_system() {
    const BoundedFileRead cpuinfo =
        read_bounded_file(k_cpuinfo_path, k_cpuinfo_limit);
    if (!cpuinfo.success) {
        return {false, {}, {}, {}, cpuinfo.error_number};
    }

    struct utsname system_info{};
    if (::uname(&system_info) != 0) {
        const int error_number = errno == 0 ? EIO : errno;
        return {false, {}, {}, {}, error_number};
    }

    // device-tree/model is optional; x86 and other non-DT systems can still
    // be identified from cpuinfo and uname.
    const BoundedFileRead device_tree_model = read_bounded_file(
        k_device_tree_model_path,
        k_device_tree_model_limit
    );

    return {
        true,
        cpuinfo.content,
        std::string{system_info.machine},
        device_tree_model.success ? device_tree_model.content : std::string{},
        0
    };
}

//用于判断是否要去除两端没有意义的字符
[[nodiscard]] bool is_trim_character(const char character)
noexcept {
    return character == '\0' ||
           character == ' ' || 
           character == '\t' || 
           character == '\n' ||
           character == '\r';

}

[[nodiscard]] std::string_view trim_text(std::string_view text)
noexcept {
    while (!text.empty() && is_trim_character(text.front())) {
        text.remove_prefix(1);
    }
    while (!text.empty() && is_trim_character(text.back())) {
        text.remove_suffix(1);
    }
    return text;
}

[[nodiscard]] std::string_view find_cpuinfo_field(
    const std::string_view cpuinfo,
    const std::string_view expected_field
) noexcept {
    std::size_t line_begin = 0;
    while (line_begin < cpuinfo.size()){
        //找到换行
        const std::size_t line_end = cpuinfo.find('\n', line_begin);
        //计算这一行多少个字符，如果没有找到就是第一个，如果找到了就是end-begin
        const std::size_t line_length = line_end == std::string_view::npos ? cpuinfo.size() - line_begin : line_end - line_begin;
        //截取一行，从begin开始截取length个字符
        const std::string_view line = cpuinfo.substr(line_begin,line_length);
        //找到冒号 
        const std::size_t separator = line.find(':');
        //如果找到
        if (separator != std::string_view::npos) {
            const std::string_view key =trim_text(line.substr(0, separator));

            if(key == expected_field) {
                return trim_text(line.substr(separator + 1));
            }
        }
        
        if(line_end == std::string_view::npos) {
            break;
        }
        line_begin = line_end + 1;
    }
    return std::string_view{};//啥都没有找到就返回一个空的

}

[[nodiscard]] bool has_cpuinfo_metadata(
    const std::string_view cpuinfo
) noexcept {
    return !find_cpuinfo_field(cpuinfo, "processor").empty() ||
             !find_cpuinfo_field(cpuinfo, "Processor").empty() ||
             !find_cpuinfo_field(cpuinfo, "model name").empty() ||
             !find_cpuinfo_field(cpuinfo, "Model name").empty() ||
             !find_cpuinfo_field(cpuinfo, "Hardware").empty() ||
             !find_cpuinfo_field(cpuinfo, "CPUarchitecture").empty();
}

[[nodiscard]] std::string_view find_cpu_model(
    const std::string_view cpuinfo
) noexcept {
    for(const std::string_view key :
    {
        std::string_view("model name"),
        std::string_view("Model name"),
        std::string_view("Hardware"),
        std::string_view("Processor")
    }){
        const std::string_view model = find_cpuinfo_field(cpuinfo, key);

        if(!model.empty()) {
            return model;
        }
    }
    return std::string_view{};
}

}


namespace camcore::detail {

    ProbeResult parse_cpu_information(
        const std::string_view cpu_info,
        const std::string_view architecture_info,
        const std::string_view device_tree_model
    ) {
        const std::string_view architecture =
        trim_text(architecture_info);
        const std::string_view board_model =
        trim_text(device_tree_model);
        const std::string_view cpu_model = find_cpu_model(cpu_info);
  
        if (architecture.empty() ||
            (!has_cpuinfo_metadata(cpu_info) && board_model.empty()))
            {
            return {
                ProbeStatus::unknown,
                "cpu metadata incomplete",
                {},
                "cpu_metadata_incomplete"
            };
        }
  
        const std::string_view model =
            board_model.empty() ? cpu_model : board_model;
  
        if (model.empty()) {
            return {
                ProbeStatus::unknown,
                "cpu model missing",
                {},
                "model_missing"
            };
        }
  
        return {
            ProbeStatus::verified,
            "cpu identity verified",
            {
                std::string{architecture},
                std::string{model}
            },
            "cpu_identity_present"
        };
    }

    ProbeResult collect_cpu_information(const CpuInfoReader reader) {
        if (reader == nullptr) {
            return {
                ProbeStatus::unknown,
                "unable to read CPU metadata",
                {},
                "cpu_reader_missing"
            };
        }

        const CpuObservation observation = reader();
        if (!observation.success) {
            return {
                ProbeStatus::unknown,
                "unable to read CPU metadata",
                {
                    std::string{"errno="} +
                    std::to_string(observation.error_number)
                },
                "cpu_metadata_read_failed"
            };
        }

        return parse_cpu_information(
            observation.cpuinfo,
            observation.architecture,
            observation.device_tree_model
        );
    }

    ProbeResult collect_cpu_information() {
        return collect_cpu_information(read_cpu_information_from_system);
    }
  
    } // namespace camcore::detail
