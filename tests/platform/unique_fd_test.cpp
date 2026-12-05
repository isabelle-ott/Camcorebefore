#include <cstddef>
#include <gtest/gtest.h>

#include "platform/unique_fd.hpp"

#include <cerrno>
#include <fcntl.h>
#include <unistd.h>

#include <utility>

#include <type_traits>

#include <stdexcept>



static_assert(!std::is_copy_constructible_v<camcore::detail::UniqueFd>);
static_assert(!std::is_copy_assignable_v<camcore::detail::UniqueFd>);
static_assert(
    std::is_nothrow_destructible_v<camcore::detail::UniqueFd>
);

static_assert(
    std::is_nothrow_move_constructible_v<camcore::detail::UniqueFd>
);

static_assert(
    std::is_nothrow_move_assignable_v<camcore::detail::UniqueFd>
);

namespace {

void acquireFdThenThrow(const int fd) {

    const camcore::detail::UniqueFd owner{fd};
    throw std::runtime_error{"simulated failure"};

}

int close_call_count = 0;
int cleanup_failure_count = 0;
int reported_failure_fd = -1;
int reported_error_number = 0;

int counting_close(const int fd) noexcept {
    ++close_call_count;
    return ::close(fd);
}

int failing_close_after_release(const int fd) noexcept {
    ++close_call_count;
    (void)::close(fd);
    errno = EIO;
    return -1;
}

void record_cleanup_failure(
    const int fd,
    const int error_number
) noexcept {
    ++cleanup_failure_count;
    reported_failure_fd = fd;
    reported_error_number = error_number;
}

} // namespace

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

TEST(UniqueFdTest, MoveAssignmentReleasesOldOwnerAndTransfersNewFd) {
    int source_pipe[2]{-1, -1};
    int destination_pipe[2]{-1, -1};

    ASSERT_EQ(::pipe(source_pipe), 0);
    ASSERT_EQ(::pipe(destination_pipe), 0);

    const int source_fd = source_pipe[0];
    const int old_destination_fd = destination_pipe[0];

    {
        camcore::detail::UniqueFd source{source_fd};
        camcore::detail::UniqueFd destination{old_destination_fd};

        destination = std::move(source);
        EXPECT_EQ(destination.get(), source_fd);

        errno = 0;
        const int old_fd_result = ::fcntl(old_destination_fd, F_GETFD);
        const int old_fd_errno = errno;
        EXPECT_EQ(old_fd_result, -1);
        EXPECT_EQ(old_fd_errno, EBADF);
    }

    errno = 0;
    const int source_result = ::fcntl(source_fd, F_GETFD);
    const int source_errno = errno;

    (void)::close(source_pipe[1]);
    (void)::close(destination_pipe[1]);

    EXPECT_EQ(source_result, -1);
    EXPECT_EQ(source_errno, EBADF);
}

TEST(UniqueFdTest, DefaultObjectIsInvalid) {
    const camcore::detail::UniqueFd fd{};

    EXPECT_FALSE(fd.valid());
    EXPECT_EQ(fd.get(), -1);
}

TEST(UniqueFdTest, ReleaseTransfersRawFdWithoutClosingIt) {
    int pipe_fds[2]{-1, -1};
    ASSERT_EQ(::pipe(pipe_fds), 0);

    const int original_fd = pipe_fds[0];
    int released_fd = -1;

    {
        camcore::detail::UniqueFd owner{original_fd};

        released_fd = owner.release();

        EXPECT_EQ(released_fd, original_fd);
        EXPECT_FALSE(owner.valid());

        errno = 0;
        const int result = ::fcntl(released_fd, F_GETFD);
        const int saved_errno = errno;

        EXPECT_GE(result, 0);
        EXPECT_EQ(saved_errno, 0);
    }

    // release 后由测试重新接管裸 fd。
    (void)::close(released_fd);
    (void)::close(pipe_fds[1]);
}

TEST(UniqueFdTest, ResetClosesOldFdAndTakesNewFd) {
    int old_pipe[2]{-1, -1};
    int new_pipe[2]{-1, -1};

    ASSERT_EQ(::pipe(old_pipe), 0);
    ASSERT_EQ(::pipe(new_pipe), 0);

    const int old_fd = old_pipe[0];
    const int new_fd = new_pipe[0];

    {
        camcore::detail::UniqueFd owner{old_fd};
        owner.reset(new_fd);

        EXPECT_TRUE(owner.valid());
        EXPECT_EQ(owner.get(), new_fd);

        errno = 0;
        const int old_result = ::fcntl(old_fd, F_GETFD);
        const int old_errno = errno;

        if (old_result >= 0) {
            (void)::close(old_fd);
        }

        EXPECT_EQ(old_result, -1);
        EXPECT_EQ(old_errno, EBADF);
    }

    errno = 0;
    const int new_result = ::fcntl(new_fd, F_GETFD);
    const int new_errno = errno;

    (void)::close(old_pipe[1]);
    (void)::close(new_pipe[1]);

    EXPECT_EQ(new_result, -1);
    EXPECT_EQ(new_errno, EBADF);
}

TEST(UniqueFdTest, ResetWithoutArgumentMakesOwnerInvalid) {
    int pipe_fds[2]{-1, -1};
    ASSERT_EQ(::pipe(pipe_fds), 0);

    const int owned_fd = pipe_fds[0];

    {
        camcore::detail::UniqueFd owner{owned_fd};
        owner.reset();

        EXPECT_FALSE(owner.valid());
        EXPECT_EQ(owner.get(), -1);
    }

    errno = 0;
    const int result = ::fcntl(owned_fd, F_GETFD);
    const int saved_errno = errno;

    (void)::close(pipe_fds[1]);

    EXPECT_EQ(result, -1);
    EXPECT_EQ(saved_errno, EBADF);
}

TEST(UniqueFdTest, ExplicitInvalidFdIsNotOwned) {
    const camcore::detail::UniqueFd owner{-1};

    EXPECT_FALSE(owner.valid());
    EXPECT_EQ(owner.get(), -1);
}

TEST(UniqueFdTest, MoveConstructionClosesFdOnlyOnce) {
    int pipe_fds[2]{-1, -1};
    ASSERT_EQ(::pipe(pipe_fds), 0);

    const int owned_fd = pipe_fds[0];

    {
        camcore::detail::UniqueFd source{owned_fd};

        {
            camcore::detail::UniqueFd destination{std::move(source)};
        }

        const int replacement_fd = ::dup2(pipe_fds[1], owned_fd);
        ASSERT_EQ(replacement_fd, owned_fd);
    }

    errno = 0;
    const int result = ::fcntl(owned_fd, F_GETFD);
    const int saved_errno = errno;

    if (result >= 0) {
        (void)::close(owned_fd);
    }
    (void)::close(pipe_fds[1]);

    EXPECT_GE(result, 0);
    EXPECT_EQ(saved_errno, 0);
}

TEST(UniqueFdTest, UnwindClosesOwnedFd) {
    int pipe_fds[2]{-1, -1};
    ASSERT_EQ(::pipe(pipe_fds), 0);

    const int owned_fd = pipe_fds[0];

    try {
        acquireFdThenThrow(owned_fd);
        FAIL() << "expected exception";
    } catch (const std::runtime_error& error) {
        EXPECT_STREQ(error.what(), "simulated failure");
    }

    errno = 0;
    const int result = ::fcntl(owned_fd, F_GETFD);
    const int saved_errno = errno;

    (void)::close(pipe_fds[1]);

    EXPECT_EQ(result, -1);
    EXPECT_EQ(saved_errno, EBADF);
}

TEST(UniqueFdTest, DestructorCallsCloseExactlyOnce) {
    int pipe_fds[2]{-1, -1};
    ASSERT_EQ(::pipe(pipe_fds), 0);

    close_call_count = 0;

    {
        const camcore::detail::UniqueFd owner{
            pipe_fds[0],
            &counting_close
        };
    }

    EXPECT_EQ(close_call_count, 1);

    (void)::close(pipe_fds[1]);
}

TEST(UniqueFdTest, MoveTransfersCleanupPolicyAndClosesExactlyOnce) {
    int pipe_fds[2]{-1, -1};
    ASSERT_EQ(::pipe(pipe_fds), 0);

    close_call_count = 0;

    {
        camcore::detail::UniqueFd source{
            pipe_fds[0],
            &counting_close
        };
        const camcore::detail::UniqueFd destination{std::move(source)};

        EXPECT_FALSE(source.valid());
        EXPECT_TRUE(destination.valid());
    }

    EXPECT_EQ(close_call_count, 1);

    (void)::close(pipe_fds[1]);
}

TEST(UniqueFdTest, CloseFailureIsReportedOnceWithoutLeaking) {
    int pipe_fds[2]{-1, -1};
    ASSERT_EQ(::pipe(pipe_fds), 0);

    const int owned_fd = pipe_fds[0];
    close_call_count = 0;
    cleanup_failure_count = 0;
    reported_failure_fd = -1;
    reported_error_number = 0;

    {
        const camcore::detail::UniqueFd owner{
            owned_fd,
            &failing_close_after_release,
            &record_cleanup_failure
        };
    }

    errno = 0;
    const int result = ::fcntl(owned_fd, F_GETFD);
    const int saved_errno = errno;

    (void)::close(pipe_fds[1]);

    EXPECT_EQ(close_call_count, 1);
    EXPECT_EQ(cleanup_failure_count, 1);
    EXPECT_EQ(reported_failure_fd, owned_fd);
    EXPECT_EQ(reported_error_number, EIO);
    EXPECT_EQ(result, -1);
    EXPECT_EQ(saved_errno, EBADF);
}

TEST(UniqueFdTest, MoveAssignmentReportsOldFdCloseFailureAndTakesNewFd) {
    int source_pipe[2]{-1, -1};
    int destination_pipe[2]{-1, -1};
    ASSERT_EQ(::pipe(source_pipe), 0);
    ASSERT_EQ(::pipe(destination_pipe), 0);

    const int source_fd = source_pipe[0];
    const int old_destination_fd = destination_pipe[0];
    close_call_count = 0;
    cleanup_failure_count = 0;
    reported_failure_fd = -1;
    reported_error_number = 0;

    {
        camcore::detail::UniqueFd source{source_fd, &counting_close};
        camcore::detail::UniqueFd destination{
            old_destination_fd,
            &failing_close_after_release,
            &record_cleanup_failure
        };

        destination = std::move(source);

        EXPECT_FALSE(source.valid());
        EXPECT_EQ(destination.get(), source_fd);
        EXPECT_EQ(close_call_count, 1);
        EXPECT_EQ(cleanup_failure_count, 1);
        EXPECT_EQ(reported_failure_fd, old_destination_fd);
        EXPECT_EQ(reported_error_number, EIO);
    }

    errno = 0;
    const int old_result = ::fcntl(old_destination_fd, F_GETFD);
    const int old_errno = errno;
    errno = 0;
    const int source_result = ::fcntl(source_fd, F_GETFD);
    const int source_errno = errno;

    (void)::close(source_pipe[1]);
    (void)::close(destination_pipe[1]);

    EXPECT_EQ(close_call_count, 2);
    EXPECT_EQ(cleanup_failure_count, 1);
    EXPECT_EQ(old_result, -1);
    EXPECT_EQ(old_errno, EBADF);
    EXPECT_EQ(source_result, -1);
    EXPECT_EQ(source_errno, EBADF);
}

TEST(UniqueFdTest, ResetReportsCloseFailureAndTakesNewFd) {
    int old_pipe[2]{-1, -1};
    int new_pipe[2]{-1, -1};
    ASSERT_EQ(::pipe(old_pipe), 0);
    ASSERT_EQ(::pipe(new_pipe), 0);

    const int old_fd = old_pipe[0];
    const int new_fd = new_pipe[0];
    close_call_count = 0;
    cleanup_failure_count = 0;
    reported_failure_fd = -1;
    reported_error_number = 0;

    {
        camcore::detail::UniqueFd owner{
            old_fd,
            &failing_close_after_release,
            &record_cleanup_failure
        };

        owner.reset(new_fd);

        EXPECT_EQ(owner.get(), new_fd);
        EXPECT_EQ(close_call_count, 1);
        EXPECT_EQ(cleanup_failure_count, 1);
        EXPECT_EQ(reported_failure_fd, old_fd);
        EXPECT_EQ(reported_error_number, EIO);
    }

    errno = 0;
    const int old_result = ::fcntl(old_fd, F_GETFD);
    const int old_errno = errno;
    errno = 0;
    const int new_result = ::fcntl(new_fd, F_GETFD);
    const int new_errno = errno;

    (void)::close(old_pipe[1]);
    (void)::close(new_pipe[1]);

    EXPECT_EQ(close_call_count, 2);
    EXPECT_EQ(cleanup_failure_count, 2);
    EXPECT_EQ(reported_failure_fd, new_fd);
    EXPECT_EQ(reported_error_number, EIO);
    EXPECT_EQ(old_result, -1);
    EXPECT_EQ(old_errno, EBADF);
    EXPECT_EQ(new_result, -1);
    EXPECT_EQ(new_errno, EBADF);
}

TEST(UniqueFdTest, ResetToSameFdIsNoOp) {
    int pipe_fds[2]{-1, -1};
    ASSERT_EQ(::pipe(pipe_fds), 0);

    const int owned_fd = pipe_fds[0];
    close_call_count = 0;

    {
        camcore::detail::UniqueFd owner{
            owned_fd,
            &counting_close
        };

        owner.reset(owned_fd);

        EXPECT_TRUE(owner.valid());
        EXPECT_EQ(owner.get(), owned_fd);
        EXPECT_EQ(close_call_count, 0);
    }

    EXPECT_EQ(close_call_count, 1);
    (void)::close(pipe_fds[1]);
}

TEST(UniqueFdTest,
SelfMoveAssignmentPreservesOwnership) {
    int pipe_fds[2]{-1, -1};
    ASSERT_EQ(::pipe(pipe_fds), 0);

    const int owned_fd = pipe_fds[0];
    close_call_count = 0;

    {
        camcore::detail::UniqueFd owner{
            owned_fd,
            &counting_close
        };

        auto& same_owner = owner;
        owner = std::move(same_owner);

        EXPECT_TRUE(owner.valid());
        EXPECT_EQ(owner.get(), owned_fd);
        EXPECT_EQ(close_call_count, 0);
    }

    EXPECT_EQ(close_call_count, 1);
    (void)::close(pipe_fds[1]);
}