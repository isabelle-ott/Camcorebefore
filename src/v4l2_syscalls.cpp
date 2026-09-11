#include "v4l2_syscalls.hpp"

#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/eventfd.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdlib>

namespace {

int linux_lstat(const char *const path, struct stat *const metadata) noexcept {
  return ::lstat(path, metadata);
}

char *linux_realpath(const char *const path, char *const resolved) noexcept {
  return ::realpath(path, resolved);
}

int linux_fstat(const int fd, struct stat *const metadata) noexcept {
  return ::fstat(fd, metadata);
}

int linux_open(const char *const path, const int flags) noexcept {
  return ::open(path, flags);
}

int linux_close(const int fd) noexcept { return ::close(fd); }

int linux_ioctl(const int fd, const unsigned long request,
                void *const argument) noexcept {
  return ::ioctl(fd, request, argument);
}

void *linux_mmap(void *const address, const std::size_t length,
                 const int protection, const int flags, const int fd,
                 const off_t offset) noexcept {
  return ::mmap(address, length, protection, flags, fd, offset);
}

int linux_munmap(void *const address, const std::size_t length) noexcept {
  return ::munmap(address, length);
}

int linux_poll(struct pollfd *const descriptors, const nfds_t count,
               const int timeout_ms) noexcept {
  return ::poll(descriptors, count, timeout_ms);
}

int linux_eventfd(const unsigned int initial_value, const int flags) noexcept {
  return ::eventfd(initial_value, flags);
}

ssize_t linux_write(const int fd, const void *const data,
                    const std::size_t size) noexcept {
  return ::write(fd, data, size);
}

} // namespace

namespace camcore::detail {

const V4l2Syscalls &system_v4l2_syscalls() noexcept {
  static const V4l2Syscalls syscalls{
      &linux_lstat, &linux_realpath, &linux_fstat, &linux_open,
      &linux_close, &linux_ioctl,    &linux_mmap,  &linux_munmap,
      &linux_poll,  &linux_eventfd,  &linux_write,
  };
  return syscalls;
}

} // namespace camcore::detail
