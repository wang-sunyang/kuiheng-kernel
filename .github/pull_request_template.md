## 这个 PR 做了什么

<!-- 一句话主题。若为 G2，必须与 BUILD_LOG.md 的 Build 契约主题一致。 -->

## 改动分级

- [ ] G0 治理类（仅 docs / .github / scripts / README / CONTRIBUTING / BUILD_POLICY）
- [ ] G1 内部改动（不改变对外可观察行为）
- [ ] G2 Build 改动（已绑定 Build 号：____）
- [ ] G3 破坏性改动（ABI / 内存布局 / 镜像规格 / 引导协议 / 工具链，已附 ADR：`docs/adr/000N-*.md`）

分级依据见 `docs/engineering/change-policy.md`；判不准按 G3 处理。

## 维护者确认（仅 `no-build: <理由>` 时必填）

<!-- 由维护者本人在 PR 正文追加一行 no-build-approved-by 记录（冒号后填姓名或评论链接）。
     提交者自填不构成批准；scripts/check-changeset.sh 会校验该行非空，缺失即阻断。
     本注释内的文字不计入校验。 -->

## 验收（贴真实命令与结果）

```bash
./tools/ci/check-build-contract.sh --no-build
make
python3 tools/verify/boot_verify.py
```

| 门禁 | 结果 | 备注 |
|---|---|---|
| Build 契约与命名层 |  |  |
| 可重现构建（`tools/ci/repro_debian12.sh`） |  |  |
| QEMU BIOS 启动 |  |  |
| QEMU UEFI 启动（触及 `uefi/**` 时必填） |  |  |
| 键盘对照（触及键盘/控制台时必填） |  |  |
| 真机验证（公开 Build 必填） |  |  |

未运行的门禁必须写明原因，不得留空。

## 影响面

- [ ] BIOS 引导路径
- [ ] UEFI 引导路径
- [ ] `int 0x80` ABI（`src/syscall.h`）
- [ ] 内存布局（`0x10000` / `0x90000` / `0xB0000`）
- [ ] 镜像规格（66048 B / 128 扇区 / `kernel.bin` ≤ 65536 B）
- [ ] 生成物（`tools/fbgen`、`tools/gfxfont`）
- [ ] 仅文档

## 回滚

<!-- 出问题怎么撤：撤回提交 / 撤回 Build 号 / 切回上一条引导路径。G3 必须写迁移与回滚。 -->

## 已知限制

<!-- 本次不覆盖什么。不要写「暂无」。 -->

## 自查

- [ ] 未修改或删除既有门禁、未跳过失败用例、未使用 `--no-verify`
- [ ] 未包含凭据、绝对路径、个人可定位信息
- [ ] 若触及 `README*.md`，双语已同步
