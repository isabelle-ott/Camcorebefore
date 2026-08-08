#pragma once

namespace camcore::detail {

    class UniqueFd {
    public:
        UniqueFd() noexcept;
        explicit UniqueFd(int fd) noexcept;
        ~UniqueFd() noexcept;
  
        UniqueFd(const UniqueFd&) = delete;
        UniqueFd& operator=(const UniqueFd&) = delete;
        //&是拷贝，这样子会导致双方有一个文件描述符，这样销毁的时候就会导致重复关闭


        UniqueFd(UniqueFd&& other) noexcept;
        UniqueFd& operator=(UniqueFd&& other) noexcept;
        //&&是过户，也就是新的拥有文件描述符
  
        [[nodiscard]] int get() const noexcept;
        [[nodiscard]] bool valid() const noexcept;
  
        [[nodiscard]] int release() noexcept;
        void reset(int new_fd = -1) noexcept;
  
    private:
        int fd_{-1};
    };
  
} // namespace camcore::detail
