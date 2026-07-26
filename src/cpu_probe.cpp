#include "cpu_probe.hpp"
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace {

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
  
    } // namespace camcore::detail