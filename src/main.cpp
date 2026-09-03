#include "camcore/doctor.hpp"

#include <iostream>
#include <string_view>

namespace {

void print_usage() {
    std::cerr << "Usage: camcore doctor --json\n";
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

    print_usage();
    return 2;
}
