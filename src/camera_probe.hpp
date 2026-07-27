#pragma once

#include "probe_result.hpp"

#include <string>
#include <vector>

namespace camcore::detail {

// 一个 video4linux 节点的只读快照，由 collector 从 sysfs 收集。
// node 仅用于定位当前的 /dev/videoN 入口；该编号会变化，不能作为设备身份。
struct VideoNodeObservation final {
    const std::string node;
    // sysfs 中的设备名称，只作诊断显示，不能用名称推断设备身份。
    const std::string name;
    // 视频设备驱动名称，例如 uvcvideo。
    const std::string driver;
    // 从 USB 父设备读取的 idVendor 和 idProduct，是匹配摄像头的主要依据。
    const std::string vendor_id;
    const std::string product_id;
    // USB 设备序列号；部分设备可能没有提供该字段。
    const std::string serial;
};

struct UsbIdentityObservation final {
    const std::string vendor_id;
    const std::string product_id;
    const std::string serial;
};

// 调用方根据真实设备 inventory 提供的待验证摄像头身份。
// 此处不内置任何 VID/PID，避免把猜测的硬件信息当作事实。
struct CameraTarget final {
    const std::string vendor_id;
    const std::string product_id;
    const std::string product_name;
};

// 一次 /sys/class/video4linux 枚举的完整只读结果。
struct CameraInventoryObservation final {
    // false 表示枚举本身失败，decision 应返回 camera_enumeration_failed。
    const bool enumeration_succeeded;
    // 仅当枚举成功时，这些节点才代表当前可观察到的视频设备。
    const std::vector<VideoNodeObservation> video_nodes;
    // 枚举失败时保存的 errno；成功时应为 0，便于结果保留诊断证据。
    const int error_number;
};

// 可替换的枚举入口：测试传入 fake reader，生产代码使用真实 sysfs reader。
using CameraInventoryReader = CameraInventoryObservation (*)();

[[nodiscard]] UsbIdentityObservation
  select_nearest_complete_usb_identity(
      const std::vector<UsbIdentityObservation>& ancestors
);

// 纯 decision：只比较 observation 与 target，不读取 sysfs、/dev 或其他系统状态。
[[nodiscard]] ProbeResult decide_camera_probe(
    const CameraInventoryObservation& observation,
    const CameraTarget& target
);

// 可测试的 collector：调用 reader 取得观察值后，再交给纯 decision 判断。
[[nodiscard]] ProbeResult collect_camera_probe(
    const CameraTarget& target,
    CameraInventoryReader reader
);

// 生产 collector：读取 /sys/class/video4linux 并向 USB 父目录查找身份字段。
[[nodiscard]] ProbeResult collect_camera_probe(const CameraTarget& target);

} // namespace camcore::detail
