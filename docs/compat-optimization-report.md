# 兼容优化对照报告

[English](./compat-optimization-report.en.md)

日期：2026-10-27。独立基线为 v1.3.15 的 `1c9dacb9b438b5aae5990abb0f8ad44fd7ec712f`。本轮保持版本号、公开 API、类型、默认配置、同步构造和单文件发布形式；未推送或发布。

## 完整版压缩与快速检查

完整版复用定制版的 Rolldown 压缩配置，保留函数、类及属性名称。主入口压缩后复制为 Worker 入口；配置入口不变，压缩错误使构建失败。精简版及六种后端的 DOM/Worker 定制构建保持原有字节。

| 单个自包含 JS 原始字节 | 原版 | 本轮 | 差值 |
|---|---:|---:|---:|
| 完整主入口 / 独立 Worker 入口（每份） | 496391 | 426782 | -69609（-14.02%）|
| WebGL2 128² 精简版 | 202100 | 202100 | 0 |
| 配置入口 | 27137 | 27137 | 0 |

完整入口 SHA-256：

- 原版：`449b3f44b453b5e2f9699956af61bba4e56ade15b7616ce296a18649a32fdf3d`。
- 本轮：`b1b25fa3b68f286bb177692c5b9751ca595d560b2ac57d9ee9cb0ec35ca6a9fa`。

主入口与 Worker 逐字节相同；公开导出、完整原型链方法与构造类名、默认值和类型保持一致。独立对照通过 55 组画面，涵盖六种后端、DPR=1/2、主题、透明度、溶解方向、合成参考、默认及频繁回读 Canvas、真实 Worker，以及 13 种精简/定制产物。许可证与定制 JS 逐字节核对。

本机独立对照中，HDR DOM 与定制 HDR Worker 使用 Extended 输出；完整版 Worker 的 WebGPU/HDR 请求仍按原实现回退到 WebGL2，两版实际路径一致。

`check:fast` 使用当前源码；默认 `npm test` 与发布检查仍使用构建产物，两种入口复用 smoke 断言。Node v24.16.0 下，移走整个 `dist` 后快速检查通过且没有生成新 `dist`；向旧入口注入报错标记后快速检查仍通过，而默认 smoke 正确报错。恢复产物后的默认 smoke 通过，未知入口参数被拒绝。

## 未合入的圆环色标实验

实验仅压缩同帧已成功准备的色标缓存：连续三个 CSS 颜色相同且位置严格递增时移除中间点，保留端点和同位置的全部色标。首次颜色求值和写入交错顺序、失败行为及 900 组原采样黄金数据均保留；不调整 Shader、采样密度或软件 Bloom 金字塔。

固定频繁回读上下文的前四组 Native 对照一致，但默认 Canvas 栅格路径出现稳定像素差异。随后对 Native/Software 各做三轮交替复测，旧版对旧版、候选对候选的所有采样哈希分别完全一致。320×240、DPR=1、两个同时出生的点击，在 120 ms 处：

| 后端 | 改变像素 | 改变通道 | 最大通道差（0..255）|
|---|---:|---:|---:|
| Native | 28 | 35 | 4 |
| Software | 16 | 19 | 3 |

三轮得到相同差异。因此撤回实现和实验专用测试，不改变黄金数据、阈值或默认 Canvas 上下文。候选未通过像素门槛，没有进入五轮性能验收，也没有宣称运行时提速。高分辨率与剩余场景的候选测试在像素失败后停止；不能将它们写成通过。

## 验证记录

验证环境为 Windows、Node v24.16.0、Chromium 内核浏览器 149.0.4022.69。独立构建/哈希对照、55 组画面对照、压缩成功及失败合同、资源编码字节检查和缺失/过期产物检查全部通过。

| 最终检查 | 结果 |
|---|---|
| `npm run check:fast` | 通过，smoke 加载当前源码 |
| `npm run check:release` | 12 个阶段全部通过，630.28 秒；定制构建 79 次、复用 35 次 |
| `npm run release:prepare` | 从干净本地提交生成实际附件，版本仍为 1.3.15 |
| 实际附件核验 | 10 个文件附件及 `SHA256SUMS` 的字节数/哈希通过；两个 ZIP 解包内容、类型、许可证通过 |
| `node test/browser/slim-runtime.mjs --release-assets` | 实际精简 JS 的四组精确像素、输入、生命周期、多实例及故障恢复通过 |
| `node test/browser/zopfli-release.mjs --release-assets` | 实际完整/精简 JS 各四组画面与独立校验的 v1.3.11 附件一致 |

发布检查保留原黄金数据与阈值，覆盖同步重入、多实例、暂停恢复、销毁、回读失败、GPU 到 Canvas 回退及真实 Worker。最终完整/精简 JS 与本轮已通过独立对照的快照哈希相同，主入口与 Worker 字节一致。此处耗时是检查执行时间，不是运行时性能收益；本轮唯一量化优化收益为单文件原始体积减少。

所有独立快照、配置及 SHA-256 保存在本地 `test-results/compat-update-20261027/`：`baseline/manifest.json`、`compact/manifest.json`、`compare-baseline-compact.json`、`source-check.json`。未合入候选保留在 `ring/`、`ring-rejected.patch`、`ring-pixels.json`、`ring-control.json`，不进入发布产物。

最终验收记录为同目录下的 `final-check-fast.log`、`check-release.log`、`release-gate.json`、`asset-verification.json`、`asset-pixels.json`、`asset-slim.log` 和 `asset-zopfli.log`；本地待发布附件位于 `dist-release/assets/`。
