# CMake 负责项目配置，Ninja 负责实际编译。
BUILD_DIR ?= build-ninja
CMAKE ?= cmake

.PHONY: all configure build test clean help

# 默认执行：配置项目并编译。
all: build

# 第一次执行时会自动下载 GoogleTest（由 CMake FetchContent 负责）。
configure:
	$(CMAKE) -S . -B $(BUILD_DIR) -G Ninja \
		-DBUILD_TESTING=ON \
		-DCMAKE_EXPORT_COMPILE_COMMANDS=ON

# 编译项目。
build: configure
	$(CMAKE) --build $(BUILD_DIR)

# 编译后运行全部测试。
test: build
	ctest --test-dir $(BUILD_DIR) --output-on-failure

# 清理编译生成的目标文件，但保留 CMake 配置和已下载的依赖。
clean:
	$(CMAKE) --build $(BUILD_DIR) --target clean

# 显示常用命令。
help:
	@echo "make         - 配置并编译项目"
	@echo "make test    - 编译项目并运行测试"
	@echo "make clean   - 清理编译目标"
	@echo "make help    - 显示帮助"
