#include "camcore/doctor.hpp"
#include "v4l2_capture_command.hpp"
#include "v4l2_probe_report.hpp"
#include "h264_record_command.hpp"

#include <iostream>
#include <string_view>

namespace {

void print_usage() {
    std::cerr << "Usage: camcore doctor --json\n";
    std::cerr << "       camcore probe --device PATH --json\n";
    std::cerr
        << "       camcore capture-one --device PATH --output PATH --json\n";
    std::cerr
        << "       camcore record-h264 --device PATH --output PATH --frames N --json\n";
}

void print_probe_usage() {
    std::cerr << "Usage: camcore probe --device PATH --json\n";
}

} // namespace

//这里argv[0]永远是你的程序名，所以这里要输入camcore doctor --json
int main(int argc, char* argv[]) {
    if (argc == 3 &&
        std::string_view(argv[1]) == "doctor" &&
        std::string_view(argv[2]) == "--json") {
        std::cout << camcore::doctor_report_json() << '\n';
        return 0;
    }

    if (argc == 3 &&
        std::string_view(argv[1]) == "probe" &&
        std::string_view(argv[2]) == "--json") {
        print_probe_usage();
        return 2;
    }

    if (argc == 5 &&
        std::string_view(argv[1]) == "probe" &&
        std::string_view(argv[2]) == "--device" &&
        std::string_view(argv[4]) == "--json") {
        const auto result = camcore::detail::probe_v4l2_device_report(argv[3]);
        std::cout << result.report.dump() << '\n';
        return result.exit_code;
    }

    if (argc == 7 &&
        std::string_view(argv[1]) == "capture-one" &&
        std::string_view(argv[2]) == "--device" &&
        std::string_view(argv[4]) == "--output" &&
        std::string_view(argv[6]) == "--json") {
        const auto result = camcore::detail::capture_one_v4l2_frame_report(
            argv[3],
            argv[5]
        );
        std::cout << result.report.dump() << '\n';
        return result.exit_code;
    }

    if (argc == 9 && std::string_view(argv[1]) == "record-h264" &&
        std::string_view(argv[2]) == "--device" &&
        std::string_view(argv[4]) == "--output" &&
        std::string_view(argv[6]) == "--frames" &&
        std::string_view(argv[8]) == "--json") {
        std::size_t frames = 0U;
        try {
            const std::string value{argv[7]};
            std::size_t parsed = 0U;
            const auto unsigned_value = std::stoull(value, &parsed, 10);
            if (parsed != value.size() || unsigned_value == 0U ||
                unsigned_value > 1000000ULL) {
                print_usage();
                return 2;
            }
            frames = static_cast<std::size_t>(unsigned_value);
        } catch (...) {
            print_usage();
            return 2;
        }
        const auto result = camcore::detail::record_h264_report(
            argv[3], argv[5], frames);
        std::cout << result.report.dump() << '\n';
        return result.exit_code;
    }

    print_usage();
    return 2;
}
