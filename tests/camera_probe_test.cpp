#include <gtest/gtest.h>

#include "../src/camera_probe.hpp"

#include <cerrno>
#include <string>
#include <vector>

namespace {

const camcore::detail::CameraTarget k_target{
    "1234",
    "abcd",
    "Inventory camera"
};

const camcore::detail::CameraTarget k_astra_pro_target{
    "2bc5",
    "0501",
    "Astra Pro HD Camera: Astra Pro "
};

camcore::detail::CameraInventoryObservation astra_pro_inventory_without_serial() {
    return {
        true,
        {
            {
                "/dev/video7",
                "Astra Pro HD Camera: Astra Pro ",
                "uvcvideo",
                "2bc5",
                "0501",
                ""//设备没有提供序列号，所以这里iSerial是0
            }
        },
        0
    };
}

camcore::detail::CameraInventoryObservation matching_camera_inventory() {
    return {
        true,
        {
            {
                "/dev/video0",
                "Inventory camera",
                "uvcvideo",
                "1234",
                "abcd",
                "test-serial-001"
            }
        },
        0
    };
}

camcore::detail::CameraInventoryObservation inventory_without_video_nodes() {
    return {true, {}, 0};
}

camcore::detail::CameraInventoryObservation inventory_with_incomplete_identity() {
    return {
        true,
        {
            {
                "/dev/video0",
                "Unknown USB camera",
                "uvcvideo",
                "",
                "",
                ""
            }
        },
        0
    };
}

camcore::detail::CameraInventoryObservation inventory_with_name_only_match() {
    return {
        true,
        {
            {
                "/dev/video0",
                k_target.product_name,
                "uvcvideo",
                {},
                {},
                {}
            }
        },
        0
    };
}

camcore::detail::CameraInventoryObservation inventory_with_misleading_name() {
    return {
        true,
        {
            {
                "/dev/video0",
                "Inventory camera",
                "uvcvideo",
                "beef",
                "cafe",
                "different-camera"
            }
        },
        0
    };
}

camcore::detail::CameraInventoryObservation failed_camera_inventory() {
    return {false, {}, EACCES};
}

} // namespace

TEST(
    CameraUsbIdentitySelectionTest,
    DoesNotBorrowSerialFromHigherUsbAncestor
) {
    const std::vector<camcore::detail::UsbIdentityObservation> ancestors{
        {"", "", ""},
        {"2bc5", "0501", ""},
        {"1d6b", "0002", "fc800000.usb"}
    };

    const auto identity =
        camcore::detail::select_nearest_complete_usb_identity(ancestors);

    EXPECT_EQ(identity.vendor_id, "2bc5");
    EXPECT_EQ(identity.product_id, "0501");
    EXPECT_TRUE(identity.serial.empty());
}

TEST(CameraProbeDecisionTest, VerifiesMatchingUvcVideoNodeIdentity) {
    const auto result = camcore::detail::decide_camera_probe(
        matching_camera_inventory(),
        k_target
    );

    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::verified);
}

TEST(CameraProbeDecisionTest, VerifiesAstraProWithoutSerial) {
    const auto result = camcore::detail::decide_camera_probe(
        astra_pro_inventory_without_serial(),
        k_astra_pro_target
    );

    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::verified);
    EXPECT_EQ(result.reason, "camera_identity_verified");

    ASSERT_EQ(result.evidence.size(), 3U);
    EXPECT_EQ(result.evidence.at(0), "node=/dev/video7");
    EXPECT_EQ(result.evidence.at(1), "driver=uvcvideo");
    EXPECT_EQ(result.evidence.at(2), "usb_id=2bc5:0501");
}

TEST(CameraProbeDecisionTest, ReportsCameraNotFoundWhenNoVideoNodesExist) {
    const auto result = camcore::detail::decide_camera_probe(
        inventory_without_video_nodes(),
        k_target
    );

    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::unknown);
    EXPECT_EQ(result.reason, "camera_not_found");
}

TEST(CameraProbeDecisionTest, RejectsVideoNodeWithIncompleteUsbIdentity) {
    const auto result = camcore::detail::decide_camera_probe(
        inventory_with_incomplete_identity(),
        k_target
    );

    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::unknown);
    EXPECT_EQ(result.reason, "camera_identity_incomplete");
}

TEST(CameraProbeDecisionTest, DoesNotVerifyNameOnlyTargetMatch) {
    const auto result = camcore::detail::decide_camera_probe(
        inventory_with_name_only_match(),
        k_target
    );

    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::unknown);
    EXPECT_EQ(result.reason, "camera_identity_unverified");
}

TEST(CameraProbeDecisionTest, DoesNotTrustMatchingDeviceNameWithoutMatchingIdentity) {
    const auto result = camcore::detail::decide_camera_probe(
        inventory_with_misleading_name(),
        k_target
    );

    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::unknown);
    EXPECT_EQ(result.reason, "camera_identity_unverified");
}

TEST(CameraProbeDecisionTest, ReportsEnumerationFailure) {
    const auto result = camcore::detail::decide_camera_probe(
        failed_camera_inventory(),
        k_target
    );

    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::unknown);
    EXPECT_EQ(result.reason, "camera_enumeration_failed");
}

TEST(CameraProbeCollectorTest, UsesInjectedInventoryReader) {
    const auto result = camcore::detail::collect_camera_probe(
        k_target,
        matching_camera_inventory
    );

    EXPECT_EQ(result.status, camcore::detail::ProbeStatus::verified);
    EXPECT_EQ(result.reason, "camera_identity_verified");
}
