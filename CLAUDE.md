# 给 Claude Code 的说明

- 先读 `HANDOFF.md`，从任务清单里第一个未勾选项继续；每完成一步，更新 HANDOFF.md 的勾选和结论。
- 用户用中文交流，人在野外做 Safari 拍摄，网络不稳、时间紧：先做能用的最小版本。
- 会影响手机正常使用的操作（改 SELinux、禁用系统应用、重新挂载分区、刷模块）先问用户。
- 索尼 SDK 不能提交进仓库。
- 改了 `src/af_core.hpp` 后跑 `build/test_tracker` 和 `build/af_assist_stub` 回归。
