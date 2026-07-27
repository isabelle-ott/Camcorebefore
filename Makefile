# CamCore build entry points.
# CMake generates the build files; Ninja performs the actual compilation.

# Allow callers to override the build directory and CMake executable:
#   make BUILD_DIR=build-asan build
#   make CMAKE=/path/to/cmake build
BUILD_DIR ?= build-ninja
CMAKE ?= cmake

# The TDD targets use Bash features such as pipefail and PIPESTATUS.
SHELL := /bin/bash

# Run all recipe lines of one target in the same Bash process.
.ONESHELL:

# TDD evidence is grouped by one timestamped run directory.
TDD_EVIDENCE_ROOT ?= evidence/w1/tdd
TDD_STATE_FILE ?= $(BUILD_DIR)/.tdd-current

# These targets represent actions, not files that should be considered up to date.
.PHONY: all configure build test tdd clean help runID tdd-red tdd-green

# Default target: configure the project and build it.
all: build

# Configure CMake and enable the test target.
configure:
	$(CMAKE) -S . -B $(BUILD_DIR) -G Ninja \
		-DBUILD_TESTING=ON \
		-DCMAKE_EXPORT_COMPILE_COMMANDS=ON

# Build the project after configuration.
build: configure
	$(CMAKE) --build $(BUILD_DIR)

# Build the project and run every registered CTest test.
test: build
	ctest --test-dir $(BUILD_DIR) --output-on-failure

# Convenience target for a complete TDD regression run.
tdd: test

# Remove compiled targets while keeping the CMake directory and dependencies.
clean:
	$(CMAKE) --build $(BUILD_DIR) --target clean

# Create a gate evidence directory with Git and timestamp metadata.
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

# Print the most common entry points.
help:
	@echo "make              - configure and build the project"
	@echo "make test         - build and run all tests"
	@echo "make tdd          - run the complete TDD regression"
	@echo "make clean        - remove compiled targets"
	@echo "make runID        - create gate evidence and Git metadata"
	@echo "make tdd-red CASE=os_collector"
	@echo "make tdd-green CASE=os_collector TEST_FILTER=..."

# Start a TDD RED run for one test case.
# Example:
#   make tdd-red CASE=os_collector
tdd-red:
	@set -eu
	set -o pipefail

	# CASE becomes the suffix of the evidence directory.
	if test -z "$(CASE)"; then
		echo "用法：make tdd-red CASE=os_collector" >&2
		exit 2
	fi

	# Prevent a new RED run from overwriting an unfinished RED/GREEN pair.
	if test -e "$(TDD_STATE_FILE)"; then
		echo "已有未完成的 TDD run，请先执行 GREEN" >&2
		exit 2
	fi

	mkdir -p "$(BUILD_DIR)"
	run_id="$$(date '+%Y%m%dT%H%M%S%z')_$(CASE)"
	evidence_dir="$(TDD_EVIDENCE_ROOT)/$$run_id"
	mkdir -p "$$evidence_dir"
	# Save the directory so the later GREEN invocation uses the same run.
	printf '%s\n' "$$evidence_dir" >"$(TDD_STATE_FILE)"

	# RED is expected to fail, so temporarily disable errexit.
	set +e
	$(CMAKE) --build "$(BUILD_DIR)" --target camcore_unit_test 2>&1 \
		| tee "$$evidence_dir/red-build.txt"
	red_status="$${PIPESTATUS[0]}"
	set -e

	printf 'RED build exit code: %s\n' "$$red_status"
	# A successful build means this is not a valid RED result.
	if test "$$red_status" -eq 0; then
		echo "错误：RED 阶段预期失败，但构建成功了" >&2
		rm -f "$(TDD_STATE_FILE)"
		exit 1
	fi

# Finish the TDD run after the implementation is complete.
# Example:
#   make tdd-green CASE=os_collector \
#       TEST_FILTER='^OsReleaseCollectorTest\.'
tdd-green:
	@set -eu
	set -o pipefail

	if test -z "$(CASE)" || test -z "$(TEST_FILTER)"; then
		echo "用法：make tdd-green CASE=os_collector TEST_FILTER=..." >&2
		exit 2
	fi

	# GREEN must reuse the evidence directory created by RED.
	if test ! -s "$(TDD_STATE_FILE)"; then
		echo "请先执行 tdd-red" >&2
		exit 2
	fi
	evidence_dir="$$(cat "$(TDD_STATE_FILE)")"

	# Capture the build result without stopping before the log is written.
	set +e
	$(CMAKE) --build "$(BUILD_DIR)" --target camcore_unit_test 2>&1 \
		| tee "$$evidence_dir/green-build.txt"
	build_status="$${PIPESTATUS[0]}"

	# Do not run CTest against an old executable if this build failed.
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

	# GREEN is valid only when both compilation and the selected tests pass.
	if test "$$build_status" -ne 0 || test "$$test_status" -ne 0; then
		exit 1
	fi

	# Remove the pointer only after a complete successful GREEN run.
	rm -f "$(TDD_STATE_FILE)"
