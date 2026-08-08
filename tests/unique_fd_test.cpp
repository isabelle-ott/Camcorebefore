#include <gtest/gtest.h>

#include "../src/unique_fd.hpp"

#include <cerrno>
#include <fcntl.h>
#include <unistd.h>

#include <utility>


TEST(UniqueFdTest, ClosesOwnedFdWhenDestroyed) {
    int pipe_fds[2]{-1, -1};
    ASSERT_EQ(::pipe(pipe_fds), 0);

    const int owned_fd = pipe_fds[0];

    {
        const camcore::detail::UniqueFd fd{owned_fd};

        EXPECT_TRUE(fd.valid());
        EXPECT_EQ(fd.get(), owned_fd);
    }

    errno = 0;
    const int fcntl_result = ::fcntl(owned_fd, F_GETFD);
    const int saved_errno = errno;

    // 测试失败时也不能由测试本身泄漏 fd。
    if (fcntl_result != -1) {
        (void)::close(owned_fd);
    }
    (void)::close(pipe_fds[1]);

    EXPECT_EQ(fcntl_result, -1);
    EXPECT_EQ(saved_errno, EBADF);
}


TEST(UniqueFdTest, MoveConstructionTransfersOwnership) {
    int pipe_fds[2]{-1, -1};
    ASSERT_EQ(::pipe(pipe_fds), 0);

    const int owned_fd = pipe_fds[0];

    {
        camcore::detail::UniqueFd source{owned_fd};
        camcore::detail::UniqueFd destination{std::move(source)};

        EXPECT_FALSE(source.valid());
        EXPECT_EQ(destination.get(), owned_fd);
        EXPECT_TRUE(destination.valid());
    }

    errno = 0;
    const int fcntl_result = ::fcntl(owned_fd, F_GETFD);
    const int saved_errno = errno;

    if (fcntl_result != -1) {
        (void)::close(owned_fd);
    }
    (void)::close(pipe_fds[1]);

    EXPECT_EQ(fcntl_result, -1);
    EXPECT_EQ(saved_errno, EBADF);
}