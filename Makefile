# CamCore 构建入口。
# CMake 生成构建文件，Ninja 负责编译。

# 可在调用时指定构建目录和 CMake 可执行文件的路径，例如：
#   make BUILD_DIR=build-asan build
#   make CMAKE=/path/to/cmake build
BUILD_DIR ?= build-ninja
CMAKE ?= cmake

# 测试驱动开发（TDD）目标使用 Bash 的 pipefail、PIPESTATUS 等功能。
SHELL := /bin/bash

# 同一目标的所有命令都在同一个 Bash 进程中执行。
.ONESHELL:

# 每轮测试的验证记录都保存在以时间戳命名的独立目录中。
TDD_EVIDENCE_ROOT ?= evidence/w1/tdd
TDD_STATE_FILE ?= $(BUILD_DIR)/.tdd-current

# 以下伪目标代表操作，即使存在同名文件也要执行。
.PHONY: all configure build test tdd clean help runID tdd-red tdd-green

# 默认目标：先配置工程，再编译。
all: build

# 配置 CMake 并启用测试目标。
configure:
	$(CMAKE) -S . -B $(BUILD_DIR) -G Ninja \
		-DBUILD_TESTING=ON \
		-DCMAKE_EXPORT_COMPILE_COMMANDS=ON

# 配置完成后编译工程。
build: configure
	$(CMAKE) --build $(BUILD_DIR)

# 编译工程并运行所有已注册的 CTest 测试。
test: build
	ctest --test-dir $(BUILD_DIR) --output-on-failure

# 执行完整的测试驱动开发回归测试。
tdd: test

# 清理编译目标，保留 CMake 构建目录和依赖。
clean:
	$(CMAKE) --build $(BUILD_DIR) --target clean

# 创建本次验证记录的目录，保存 Git 信息和时间戳。
runID:
	@set -eu
	timestamp="$$(date '+%Y%m%dT%H%M%S%z')"
	short_commit="$$(git rev-parse --short=12 HEAD)"
	run_id="$${timestamp}_$${short_commit}"
	run_dir="evidence/w1/gate/$$run_id"
	git_branch="$$(git branch --show-current)"
	git_commit="$$(git rev-parse HEAD)"
	git_status="$$(git status --porcelain=v1)"
	local_time="$$(date '+%Y-%m-%dT%H:%M:%S%z')"
	utc_time="$$(date -u '+%Y-%m-%dT%H:%M:%SZ')"

	if test -n "$$git_status"; then
		git_dirty=true
	else
		git_dirty=false
	fi

	printf '%s\n' "$$run_id"
	if ! mkdir "$$run_dir"; then
		if test -e "$$run_dir"; then
			echo "错误：run 已存在，必须生成新的 RUN_ID：$$run_dir" >&2
		else
			echo "错误：无法创建 run 目录：$$run_dir" >&2
		fi
		exit 1
	fi

	printf '%s\n' "$$git_branch" >"$$run_dir/git-branch.txt"
	printf '%s\n' "$$git_commit" >"$$run_dir/git-commit.txt"
	printf '%s\n' "$$git_dirty" >"$$run_dir/git-dirty.txt"
	printf '%s\n' "$$git_status" >"$$run_dir/git-status.txt"
	printf '%s\n' "$$local_time" >"$$run_dir/started-local.txt"
	printf '%s\n' "$$utc_time" >"$$run_dir/started-utc.txt"
	printf '%s\n' '. (repository root)' >"$$run_dir/cwd.txt"

# 列出常用命令。
help:
	@echo "make              - configure and build the project"
	@echo "make test         - build and run all tests"
	@echo "make tdd          - run the complete TDD regression"
	@echo "make clean        - remove compiled targets"
	@echo "make runID        - create gate evidence and Git metadata"
	@echo "make tdd-red CASE=os_collector"
	@echo "make tdd-green CASE=os_collector TEST_FILTER=..."

# 对单个测试用例启动预期失败的测试阶段（RED）。
# 示例：
#   make tdd-red CASE=os_collector
tdd-red:
	@set -eu
	set -o pipefail

	# 用 CASE 的值作为验证记录目录名的后缀。
	if test -z "$(CASE)"; then
		echo "用法：make tdd-red CASE=os_collector" >&2
		exit 2
	fi

	# 防止新的 RED 测试覆盖尚未完成的 RED 和 GREEN 两阶段记录。
	if test -e "$(TDD_STATE_FILE)"; then
		echo "已有未完成的 TDD run，请先执行 GREEN" >&2
		exit 2
	fi

	mkdir -p "$(BUILD_DIR)"
	run_id="$$(date '+%Y%m%dT%H%M%S%z')_$(CASE)"
	evidence_dir="$(TDD_EVIDENCE_ROOT)/$$run_id"
	mkdir -p "$$evidence_dir"
	# 记下目录路径，供后续的 GREEN 阶段复用。
	printf '%s\n' "$$evidence_dir" >"$(TDD_STATE_FILE)"

	# RED 阶段预期会失败，暂时关闭遇错即退出的选项。
	set +e
	$(CMAKE) --build "$(BUILD_DIR)" --target camcore_unit_test 2>&1 \
		| tee "$$evidence_dir/red-build.txt"
	red_status="$${PIPESTATUS[0]}"
	set -e

	printf 'RED build exit code: %s\n' "$$red_status"
	# 如果构建成功，本次结果就不能作为有效的 RED 记录。
	if test "$$red_status" -eq 0; then
		echo "错误：RED 阶段预期失败，但构建成功了" >&2
		rm -f "$(TDD_STATE_FILE)"
		exit 1
	fi

# 实现完成后，运行预期通过的测试阶段（GREEN）。
# 示例：
#   make tdd-green CASE=os_collector \
#       TEST_FILTER='^OsReleaseCollectorTest\.'
tdd-green:
	@set -eu
	set -o pipefail

	if test -z "$(CASE)" || test -z "$(TEST_FILTER)"; then
		echo "用法：make tdd-green CASE=os_collector TEST_FILTER=..." >&2
		exit 2
	fi

	# GREEN 阶段必须复用 RED 阶段创建的验证记录目录。
	if test ! -s "$(TDD_STATE_FILE)"; then
		echo "请先执行 tdd-red" >&2
		exit 2
	fi
	evidence_dir="$$(cat "$(TDD_STATE_FILE)")"

	# 保存构建结果，确保写入日志前不会因构建失败而退出。
	set +e
	$(CMAKE) --build "$(BUILD_DIR)" --target camcore_unit_test 2>&1 \
		| tee "$$evidence_dir/green-build.txt"
	build_status="$${PIPESTATUS[0]}"

	# 如果本次构建失败，禁止用旧的可执行文件运行 CTest。
	if test "$$build_status" -eq 0; then
		ctest --test-dir "$(BUILD_DIR)" \
			-R "$(TEST_FILTER)" \
			--output-on-failure 2>&1 \
			| tee "$$evidence_dir/green-ctest.txt"
		test_status="$${PIPESTATUS[0]}"
	else
		printf '%s\n' 'CTest skipped because the GREEN build failed.' \
			| tee "$$evidence_dir/green-ctest.txt"
		test_status=1
	fi
	set -e

	printf 'GREEN build exit code: %s\n' "$$build_status"
	printf 'GREEN test exit code: %s\n' "$$test_status"

	# 只有编译和所选测试都通过，GREEN 阶段才算成功。
	if test "$$build_status" -ne 0 || test "$$test_status" -ne 0; then
		exit 1
	fi

	# 仅在 GREEN 阶段全部成功后，才删除记录目录路径的文件。
	rm -f "$(TDD_STATE_FILE)"
