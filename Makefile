# CMake 负责项目配置，Ninja 负责实际编译。
BUILD_DIR ?= build-ninja
CMAKE ?= cmake

.PHONY: all configure build test clean help runID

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


runID:
	@set -eu; \
	timestamp="$$(date '+%Y%m%dT%H%M%S%z')"; \
	short_commit="$$(git rev-parse --short=12 HEAD)"; \
	RUN_ID="$${timestamp}_$${short_commit}"; \
	RUN_DIR="evidence/w1/gate/$$RUN_ID"; \
	GIT_BRANCH="$$(git branch --show-current)"; \
	GIT_COMMIT="$$(git rev-parse HEAD)"; \
	GIT_STATUS="$$(git status --porcelain=v1)"; \
	LOCAL_TIME="$$(date '+%Y-%m-%dT%H:%M:%S%z')"; \
	UTC_TIME="$$(date -u '+%Y-%m-%dT%H:%M:%SZ')"; \
	if test -n "$$GIT_STATUS"; then \
		GIT_DIRTY=true; \
	else \
		GIT_DIRTY=false; \
	fi; \
	printf '%s\n' "$$RUN_ID"; \
	if ! mkdir "$$RUN_DIR"; then \
		if test -e "$$RUN_DIR"; then \
			echo "错误：run 已存在，必须生成新的 RUN_ID：$$RUN_DIR" >&2; \
		else \
			echo "错误：无法创建 run 目录：$$RUN_DIR" >&2; \
		fi; \
		exit 1; \
	fi; \
	printf '%s\n' "$$GIT_BRANCH" >"$$RUN_DIR/git-branch.txt"; \
	printf '%s\n' "$$GIT_COMMIT" >"$$RUN_DIR/git-commit.txt"; \
	printf '%s\n' "$$GIT_DIRTY" >"$$RUN_DIR/git-dirty.txt"; \
	printf '%s\n' "$$GIT_STATUS" >"$$RUN_DIR/git-status.txt"; \
	printf '%s\n' "$$LOCAL_TIME" >"$$RUN_DIR/started-local.txt"; \
	printf '%s\n' "$$UTC_TIME" >"$$RUN_DIR/started-utc.txt"; \
	printf '%s\n' '. (repository root)' >"$$RUN_DIR/cwd.txt"

# 显示常用命令。
help:
	@echo "make         - 配置并编译项目"
	@echo "make test    - 编译项目并运行测试"
	@echo "make clean   - 清理编译目标"
	@echo "make help    - 显示帮助"
	@echo "make runID   - 生成 run ID"
