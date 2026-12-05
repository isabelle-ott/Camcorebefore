#include <gtest/gtest.h>

#include "capture/v4l2_syscalls.hpp"

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>

TEST(V4l2SystemCallsTest, ExposesWorkingLinuxOperations) {
  const auto &syscalls = camcore::detail::system_v4l2_syscalls();

  ASSERT_NE(syscalls.lstat_path, nullptr);
  ASSERT_NE(syscalls.realpath_path, nullptr);
  ASSERT_NE(syscalls.fstat_fd, nullptr);
  ASSERT_NE(syscalls.open_device, nullptr);
  ASSERT_NE(syscalls.close_fd, nullptr);
  ASSERT_NE(syscalls.ioctl_device, nullptr);
  ASSERT_NE(syscalls.map_region, nullptr);
  ASSERT_NE(syscalls.unmap_region, nullptr);

  struct stat metadata {};
  ASSERT_EQ(syscalls.lstat_path("/dev/null", &metadata), 0);

  const int fd = syscalls.open_device("/dev/null", O_RDONLY | O_CLOEXEC);
  ASSERT_GE(fd, 0);
  EXPECT_EQ(syscalls.fstat_fd(fd, &metadata), 0);
  EXPECT_EQ(syscalls.close_fd(fd), 0);

  constexpr std::size_t mapping_length = 4096U;
  void *const address =
      syscalls.map_region(nullptr, mapping_length, PROT_READ | PROT_WRITE,
                          MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  ASSERT_NE(address, MAP_FAILED);
  EXPECT_EQ(syscalls.unmap_region(address, mapping_length), 0);
}
