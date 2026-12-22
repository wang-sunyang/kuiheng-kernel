# 需求卡（模板）

> 一个需求卡对应一个有闭合边界的主题。填不满「验收」与「已知限制」两项的，先不要开卡。

## 一、主题

- 标题：
- 一句话说明：这个改动让夔衡能做什么以前做不到的事

## 二、动机与边界

- 为什么现在做：
- 明确不包含（越界项直接写下来）：

## 三、影响面

| 维度 | 是否触及 | 说明 |
|---|---|---|
| BIOS 引导路径 |  |  |
| UEFI 引导路径 |  |  |
| `int 0x80` ABI |  | 触及则为 G3，需 ADR |
| 内存布局 |  |  |
| 镜像规格（66048 B / 128 扇区） |  |  |
| 构建工具链 |  |  |
| 生成物（`tools/fbgen`、`tools/gfxfont`） |  |  |

## 四、验收（必须可执行）

```bash
make
make run
python3 tools/verify/boot_verify.py
# 其他需要跑的脚本写在下面，逐条列出预期输出
```

- 预期串口出现：
- 预期画面：
- 若触及 UEFI：`python3 tools/verify/uefi_verify.py` 与 `tools/verify/efi_verify.py` 均 PASS

## 五、已知限制

- 本次不覆盖：
- 真机状态：未测 / 已按 `docs/REAL-HARDWARE-VERIFICATION.md` 测过（填日期与结论）

## 六、落地信息

- 改动分级（G0/G1/G2/G3，见 `docs/engineering/change-policy.md`）：
- 关联 Build 号（G2 必填）：
- 是否需 ADR（G3 必填）：
- 技术债登记（如有，追加到 `docs/tech-debt.md`）：
