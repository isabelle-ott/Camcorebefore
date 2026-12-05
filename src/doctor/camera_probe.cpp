#include "camera_probe.hpp"

#include <cerrno>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace {

namespace fs = std::filesystem;

constexpr char k_sysfs_video_class[] = "/sys/class/video4linux";
constexpr char k_sysfs_root[] = "/sys";

[[nodiscard]] std::string read_first_line(const fs::path& path) {
    std::ifstream input{path};
    std::string value;
    std::getline(input, value);
    return value;
}

[[nodiscard]] std::string read_driver_name(const fs::path& directory) {
    std::error_code error;
    const fs::path driver_link{fs::read_symlink(directory / "driver", error)};
    if (error) {
        return {};
    }

    return driver_link.filename().string();
}

[[nodiscard]] camcore::detail::VideoNodeObservation observe_video_node(
    const fs::directory_entry& entry,
    const fs::path& resolved_node_path
) {
    std::vector<camcore::detail::UsbIdentityObservation> usb_ancestors;
    std::string driver;

    for (fs::path directory{resolved_node_path}; !directory.empty();
         directory = directory.parent_path()) {
        usb_ancestors.push_back({
            read_first_line(directory / "idVendor"),
            read_first_line(directory / "idProduct"),
            read_first_line(directory / "serial")
        });

        if (driver.empty()) {
            driver = read_driver_name(directory);
        }

        if (directory == fs::path{k_sysfs_root} ||
            directory == directory.root_path()) {
            break;
        }
    }

    const auto usb_identity =
        camcore::detail::select_nearest_complete_usb_identity(
            usb_ancestors
        );

    return {
        std::string{"/dev/"} + entry.path().filename().string(),
        read_first_line(resolved_node_path / "name"),
        std::move(driver),
        usb_identity.vendor_id,
        usb_identity.product_id,
        usb_identity.serial
    };
}


[[nodiscard]] camcore::detail::CameraInventoryObservation
read_camera_inventory_from_system() {
    std::error_code error;
    fs::directory_iterator iterator{fs::path{k_sysfs_video_class}, error};
    const fs::directory_iterator end;
    std::vector<camcore::detail::VideoNodeObservation> video_nodes;

    // 枚举 video4linux 节点，只保留名为 videoN 的入口。
    while (!error && iterator != end) {
        const fs::directory_entry entry{*iterator};
        const std::string node_name{entry.path().filename().string()};

        if (node_name.rfind("video", 0) == 0) {
            const fs::path resolved_node_path{fs::canonical(entry.path(), error)};
            if (!error) {
                video_nodes.push_back(observe_video_node(entry, resolved_node_path));
            }
        }

        iterator.increment(error);
    }

    if (error) {
        return {false, {}, error.value()};
    }

    return {true, std::move(video_nodes), 0};
}

[[nodiscard]] bool has_complete_usb_identity(
    const camcore::detail::VideoNodeObservation& node
) {
    return !node.vendor_id.empty() && !node.product_id.empty();
}

[[nodiscard]] bool matches_camera_target(
    const camcore::detail::VideoNodeObservation& node,
    const camcore::detail::CameraTarget& target
) {
    // 设备名称只用于诊断；身份只依赖驱动和 USB VID/PID。
    return node.driver == "uvcvideo" &&
           node.vendor_id == target.vendor_id &&
           node.product_id == target.product_id;
}

[[nodiscard]] std::vector<std::string> node_identity_evidence(
    const camcore::detail::VideoNodeObservation& node
) {
    std::vector<std::string> evidence{
        std::string{"node="} + node.node,
        std::string{"driver="} + node.driver,
        std::string{"usb_id="} + node.vendor_id + ":" + node.product_id
    };

    if (!node.serial.empty()) {
        evidence.push_back(std::string{"serial="} + node.serial);
    }

    return evidence;
}

} // namespace

namespace camcore::detail {
//===============================================================
UsbIdentityObservation select_nearest_complete_usb_identity(
    const std::vector<UsbIdentityObservation>& ancestors
) {
    for (const UsbIdentityObservation& ancestor : ancestors) {
        if (!ancestor.vendor_id.empty() &&
            !ancestor.product_id.empty()) {
            return {
                ancestor.vendor_id,
                ancestor.product_id,
                ancestor.serial
            };
        }
    }

    return {"", "", ""};
}
//=============================注意bug==============================
ProbeResult decide_camera_probe(
    const CameraInventoryObservation& observation,
    const CameraTarget& target
) {
    // 保持决策逻辑纯净，使测试能够传入固定的设备快照。
    if (!observation.enumeration_succeeded) {
        return {
            ProbeStatus::unknown,
            "unable to enumerate camera devices",
            {std::string{"errno="} + std::to_string(observation.error_number)},
            "camera_enumeration_failed"
        };
    }

    if (observation.video_nodes.empty()) {
        return {
            ProbeStatus::unknown,
            "camera not found",
            {},
            "camera_not_found"
        };
    }

    // USB 身份不完整时，无法做出可信的匹配判断。
    bool has_incomplete_identity{false};
    bool has_name_only_match{false};
    for (const VideoNodeObservation& node : observation.video_nodes) {
        if (!has_complete_usb_identity(node)) {
            if (!target.product_name.empty() &&
                node.name == target.product_name) {
                has_name_only_match = true;
            }
            has_incomplete_identity = true;
            continue;
        }

        if (matches_camera_target(node, target)) {
            return {
                ProbeStatus::verified,
                "camera identity verified",
                node_identity_evidence(node),
                "camera_identity_verified"
            };
        }
    }

    // A matching display name is only a hint; report it separately from a
    // node whose USB identity is absent but whose name is unrelated.
    if (has_name_only_match) {
        return {
            ProbeStatus::unknown,
            "camera identity unverified",
            {},
            "camera_identity_unverified"
        };
    }

    if (has_incomplete_identity) {
        return {
            ProbeStatus::unknown,
            "camera USB identity incomplete",
            {},
            "camera_identity_incomplete"
        };
    }

    return {
        ProbeStatus::unknown,
        "camera identity unverified",
        {},
        "camera_identity_unverified"
    };
}

ProbeResult collect_camera_probe(
    const CameraTarget& target,
    const CameraInventoryReader reader
) {
    // 缺少 reader 时，按设备枚举失败处理。
    if (reader == nullptr) {
        return decide_camera_probe({false, {}, EINVAL}, target);
    }

    return decide_camera_probe(reader(), target);
}

ProbeResult collect_camera_probe(const CameraTarget& target) {
    return collect_camera_probe(target, read_camera_inventory_from_system);
}

//这里两个参数的是用于测试时候的，reader是可替换的数据

} // namespace camcore::detail
