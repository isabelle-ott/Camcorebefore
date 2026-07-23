# Repository Guidelines

## Project Structure & Module Organization

This repository is a native-code project scaffold. Put implementations in `src/`, public headers in `include/`, and mirrored tests in `tests/`. Use `tools/` for utilities, `docs/` for maintained documentation, and `evidence/` for reproducible validation artifacts. Keep generated output in ignored directories such as `build/`.

## Build, Test, and Development Commands

No build system or test runner is committed yet. Do not assume CMake, Make, or a particular framework; when introducing one, add its configuration and update this section in the same pull request. Useful repository checks today are:

- `git status --short` - show uncommitted changes.
- `git diff --check` - detect whitespace errors before review.
- `find src include tests -type f` - inspect the current code and test inventory.

Keep build output in `build/` so it remains outside version control.

## Coding Style & Naming Conventions

Follow nearby code once conventions emerge. Until then, use four-space indentation, no tabs, and one responsibility per file. Prefer `snake_case` for files and functions, `PascalCase` for C++ types, and `UPPER_SNAKE_CASE` for constants and macros. Add formatter or linter configuration before enforcing it in CI.

## Testing Guidelines

Add tests with every behavior change and bug fix. Name tests `*_test.cpp` and mirror production paths, for example `src/capture/device.cpp` to `tests/capture/device_test.cpp`. Cover success, boundary, and failure cases. When introducing the test framework, document its command and coverage setup.

## Commit & Pull Request Guidelines

The two-commit history is too small to establish a stable convention. Use Conventional Commit subjects such as `feat: add frame buffer` or `test: cover invalid device input`. Keep commits focused. Pull requests should explain the problem and solution, list verification commands and results, link relevant issues, and include logs or screenshots when behavior is externally visible.

## Security & Configuration

Never commit secrets, private keys, or local `.env` files. Add only sanitized placeholders to `.env.example`, validate external input at module boundaries, and avoid placing sensitive runtime data in `evidence/`.

## Project Knowledge & Conversation Notes

The authoritative project plan and related notes live in the Obsidian vault at `/home/luka/Documents/SELF-KNOWLEDGE-BASE/项目知识/低延迟相机采集与多媒体管线`; begin with `CamCore项目方案.md`. After substantive discussions, record durable decisions, assumptions, troubleshooting conclusions, and next steps there rather than transcribing the full chat. Use dated headings such as `## 2026-07-23 - Topic`, link related vault notes with `[[wikilinks]]`, and avoid duplicating documentation already maintained in this repository.
