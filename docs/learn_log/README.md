# Learn Log

本文档主要说明哪些项目经验适合写入学习日志，以及如何记录问题、诊断过程和可复用的验证方法。

这个目录用于记录 CamCore 项目学习过程中值得长期保留的内容，例如：

- C++、CMake、Ninja 和 GoogleTest 的知识点。
- 调试过程中发现的原因、解决方法和验证命令。
- 项目结构、关键设计决策和容易踩坑的地方。
- 对后续开发有帮助的经验和参考资料。

## 按主题阅读

- 构建与测试：[构建环境](2026-07-23-1.md)、[验证 Sanitizer](2026-07-24-1.md)、[Doctor 命令的构建与测试排障](2026-07-24-2.md)、[GoogleTest 常用断言](googletest.md)。
- 开发板排障：[Orange Pi 网络直连](2026-07-27_orangepi_ssh_network.md)、[摄像头帧率不匹配](2026-09-09_day1_frame_rate_mismatch.md)。
- W1 实操：[六类探测器的测试](W1_8.4_step3_probe_tdd.md)、[命令行测试](W1_8.4_step5_cli_tdd.md)、[冻结环境基线](W1_9_E1_environment_freeze_tdd.md)。
- 学习复盘：[W1 阅读笔记](w1_summary_readafter.md)、[模块自查问题](rules.md)、[待学习知识点](后续需要了解的知识点.md)。

## 记录原则

只记录具有复用价值的内容，不完整转录聊天过程，也不记录一次性、无关紧要的操作。

推荐使用日期作为标题，例如：

```markdown
## 2026-07-23 - CMake、Ninja 与 Makefile
```

学习日志与 `docs/archive/agent_snapshots/` 的职责不同：

- `learn_log/`：记录项目学习知识和长期经验。
- `agent_snapshots/`：记录智能体交接时的已完成工作和待办任务。
