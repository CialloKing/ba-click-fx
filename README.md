# ba-click-fx — 蔚蓝档案网页点击特效与光标拖尾

[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![Build](https://github.com/CialloKing/ba-click-fx/actions/workflows/build.yml/badge.svg)](https://github.com/CialloKing/ba-click-fx/actions)
[![GitHub Stars](https://img.shields.io/github/stars/CialloKing/ba-click-fx.svg)](https://github.com/CialloKing/ba-click-fx/stargazers)
[![npm version](https://img.shields.io/npm/v/ba-click-fx.svg)](https://www.npmjs.com/package/ba-click-fx)
[![npm lifetime downloads](https://img.shields.io/endpoint?url=https%3A%2F%2Fraw.githubusercontent.com%2FCialloKing%2Fba-click-fx%2Fstats%2Fnpm-downloads.json&logo=npm)](https://www.npmjs.com/package/ba-click-fx)
[![Chrome Web Store](https://img.shields.io/badge/Chrome_Web_Store-安装-4285F4?logo=googlechrome&logoColor=white)](https://chromewebstore.google.com/detail/clphaaacolnifhgmeblfeofapccgoami) [![Edge Add-on](https://img.shields.io/badge/Edge_Add--on-安装-0078D7?logo=microsoftedge&logoColor=white)](https://microsoftedge.microsoft.com/addons/detail/ba-click-fx/gocfepocmghimclocjafcihcplnpjpkc) [![Firefox Add-on](https://img.shields.io/badge/Firefox_Add--on-安装-FF7139?logo=firefoxbrowser&logoColor=white)](https://addons.mozilla.org/zh-CN/firefox/addon/ba-click-fx/)

> 📖 [English version](./README.en.md)

**为网页添加《蔚蓝档案》风格的点击圆环、碎片和光标拖尾。** 默认参数来自游戏 Unity 资源，支持主题色与运行时调参，零外部运行时依赖。默认使用 WebGL2；可选 WebGPU，GPU 不可用时使用 Canvas 2D 与原生辉光。

**在线演示：** [ba-click-fx.cialloking.top](https://ba-click-fx.cialloking.top)

点击、拖拽或移动鼠标即可预览。历史 GIF 用于效果参考，当前功能以在线演示为准。

<p align="center">
  <img src="https://github.com/CialloKing/ba-click-fx/releases/download/v1.2.12/ba-click-fx-demo.gif" alt="demo（历史录制）" width="45%">
  &nbsp;&nbsp;
  <img src="https://raw.githubusercontent.com/CialloKing/ba-click-fx/main/docs/assets/blue-archive-reference.gif" alt="game reference" width="45%">
</p>
<p align="center"><sub>ba-click-fx 项目演示（左，v1.2.12 历史录制） · 游戏内效果参考（右，仅用于效果对比）</sub></p>

## 嵌入原生应用

[可选 C++20 库与 C 接口](native/README.md) 可把点击与拖尾绘制到现有应用。支持 CPU、OpenGL / OpenGL ES 与 Windows D3D11。由宿主传入窗口内的指针事件，独立使用 CMake 构建。

## 桌面版（Windows 测试版）

[ba-click-fx-desktop](https://github.com/CialloKing/ba-click-fx-desktop) 是独立实现的 Windows 10/11 x64 原生桌面版，提供点击特效、鼠标拖尾、Control Center、背景感知和 OBS 透明特效输出。

通过 Control Center 或通知区域菜单控制特效启停；全局快捷键默认未绑定，可在控制中心配置。当前人工特效审核以单主屏 SDR 为准，背景捕获与 OBS 输出需满足相应环境要求。

桌面版不复用本项目的 JavaScript / WebGL / WebGPU 运行时。安装包、使用方式和最新支持范围请以[桌面仓库](https://github.com/CialloKing/ba-click-fx-desktop)为准。

## 目录

- [桌面版（Windows 测试版）](#桌面版windows-测试版)
- [特性](#特性)
- [使用方式](#使用方式)
- [从源码自行构建](#从源码自行构建)
- [网页集成建议](#网页集成建议未知背景输出合成)
- [常见用法](#常见用法)
- [API 文档](#api-文档)
- [专题文档](#专题文档)
- [常见问题](#常见问题)
- [开发说明](#开发说明)
- [和其他项目的区别](#和其他项目的区别)
- [Star 历史](#star-历史)
- [致谢与许可](#致谢与第三方许可)

## 特性

- 点击溶解圆环、中心光盘、碎片爆发与连续拖尾。
- 默认参数来自 Unity 资源，支持主题色与运行时调参。
- WebGL2 默认后端，WebGPU 与实验性 HDR 输出可选。
- GPU 能力不足时回退 Canvas 2D 与原生辉光。
- 支持容器挂载、手动输入及 Dedicated Worker。
- 支持从源码自行构建固定参数版本，按需选择后端、接入方式和功能。
- 无活跃特效时自动停止动画调度。

## 使用方式

可以通过 npm、CDN、直接下载使用完整版，也可以[从源码自行构建](#从源码自行构建)。以下接入示例已包含普通网页推荐的覆盖层配置。点击页面或按住指针拖动即可看到效果；无需按下的拖尾见[常见用法](#拖尾主题色和开关)。

### npm

```bash
npm install ba-click-fx
```

```js
import { BAClickFX } from 'ba-click-fx';

const fx = new BAClickFX(
{
  outputCompositing: 'browser-overlay',
  hostCompositing: 'screen',
  hostCompositingSurface: 'dom-backdrop',
});
```

将代码放入 Vite 等构建工具的客户端入口；组件框架中在挂载后创建实例，卸载时调用 `fx.destroy()`。

### CDN

```html
<script type="module">
  import { BAClickFX } from 'https://cdn.jsdelivr.net/npm/ba-click-fx@1.3.15/dist/ba-click-fx.js';

  const fx = new BAClickFX(
  {
    outputCompositing: 'browser-overlay',
    hostCompositing: 'screen',
    hostCompositingSurface: 'dom-backdrop',
  });
</script>
```

将这段代码放在页面的 `</body>` 前。

### 直接下载

从 [GitHub Releases](https://github.com/CialloKing/ba-click-fx/releases) 下载所需的 ESM 入口。普通网页只需主入口 `ba-click-fx.js`；类型声明的使用方式见表后说明。

| 入口 | JavaScript | 类型声明 |
|---|---|---|
| 主入口 | [ba-click-fx.js](https://github.com/CialloKing/ba-click-fx/releases/download/v1.3.15/ba-click-fx.js) | [ba-click-fx.d.ts](https://github.com/CialloKing/ba-click-fx/releases/download/v1.3.15/ba-click-fx.d.ts) |
| 配置 | [config.js](https://github.com/CialloKing/ba-click-fx/releases/download/v1.3.15/config.js) | [config.d.ts](https://github.com/CialloKing/ba-click-fx/releases/download/v1.3.15/config.d.ts) |
| Worker | [worker.js](https://github.com/CialloKing/ba-click-fx/releases/download/v1.3.15/worker.js) | [worker.d.ts](https://github.com/CialloKing/ba-click-fx/releases/download/v1.3.15/worker.d.ts) |
| 固定配置 WebGL2 / 128² DOM 精简版 | [ba-click-fx.slim-webgl2-128.js](https://github.com/CialloKing/ba-click-fx/releases/download/v1.3.15/ba-click-fx.slim-webgl2-128.js) | [ba-click-fx.slim-webgl2-128.d.ts](https://github.com/CialloKing/ba-click-fx/releases/download/v1.3.15/ba-click-fx.slim-webgl2-128.d.ts) |

也可以下载附带使用说明和许可证的[完整版 ZIP](https://github.com/CialloKing/ba-click-fx/releases/download/v1.3.15/ba-click-fx-v1.3.15-full.zip) 或[精简版 ZIP](https://github.com/CialloKing/ba-click-fx/releases/download/v1.3.15/ba-click-fx-v1.3.15-slim-webgl2-128.zip)，使用 [SHA256SUMS](https://github.com/CialloKing/ba-click-fx/releases/download/v1.3.15/SHA256SUMS) 校验附件。

精简版主 JS 约 192.1 KiB，保留点击、拖尾、碎片、Bloom 与合成参考，仅提供 WebGL2 / DOM。已在构建时固定普通网页推荐的 `browser-overlay + screen + dom-backdrop`，无需在构造时传入合成参数。主题、scale、DPR 上限和特效参数固定，构造时只接受 `target`、`onError`、`inputFilter`；不支持动态调参或其他后端回退。其声明支持相对 ESM 导入：

```js
import BAClickFX from './ba-click-fx.slim-webgl2-128.js';
const fx = new BAClickFX({ target: '#fx-host', onError: error => console.error(error) });
```

**完整版 TypeScript：** [npm 安装](#npm)后可直接从 `ba-click-fx` 导入。使用当前源码构建的文件时，把同名 `.js` 和 `.d.ts` 放在一起即可 `import BAClickFX from './ba-click-fx.js'`；配置和 Worker 声明还需同目录的 `ba-click-fx.d.ts`。使用 NodeNext 时，项目的 `package.json` 需设置 `"type": "module"`。上方 v1.3.15 下载附件的声明仍需通过包名导入。

本包和 CDN 构建仅提供 ESM。以下是浏览器 JavaScript 示例：使用 `type="module"` 和 `import`，将下载文件与页面一起通过 HTTP(S) 服务访问；不提供 IIFE 或 UMD 全局脚本。

```html
<div id="fx-host"></div>
<style>#fx-host { position: relative; min-height: 240px; }</style>
<script type="module">
  import { BAClickFX } from './ba-click-fx.js';

  const fx = new BAClickFX(
  {
    target: '#fx-host',
    outputCompositing: 'browser-overlay',
    hostCompositing: 'screen',
    hostCompositingSurface: 'dom-backdrop',
  });
</script>
```

将 `ba-click-fx.js` 放在页面同目录，在容器内点击或拖动即可预览。

省略 `target` 会创建全屏覆盖层；普通网页容器应使用定位元素。已有 `HTMLCanvasElement` 适合需要自行管理单张 Canvas 的宿主，但会关闭多层 DOM 合成并使完整 GPU/Bloom 路径安全降级。

完整版、精简版和普通定制构建默认使用 Zopfli（15 次迭代）无损压缩纹理，运行时内嵌 fflate 同步解压，保持现有画面、API 和同步构造。WASM 仅用于构建；Zopfli 会增加构建时间，同轮构建共享临时缓存。可在定制配置中显式选择 `original` 或 `deflate`；详见[定制构建说明](./docs/custom-build.md)。

源码构建还会精简静态 Shader 的普通注释和空白，保留标识符、表达式、预处理指令及许可证注释；完整版、精简版和启用压缩的定制版共用处理，开发源码与 `original` 编码对照保持原样。[体积与兼容性记录](./docs/shader-transparent-report.md)。

### 从源码自行构建

需要 Node.js `>=24.0.0`。获取源码并安装构建依赖后，运行以下命令生成完整版与演示页，产物位于 `dist`：

```bash
git clone https://github.com/CialloKing/ba-click-fx.git
cd ba-click-fx
npm ci
npm run build
```

如需轻量版本，可以通过 JSON 配置选择一种渲染模式、DOM / 手动 Canvas / Worker 接入方式，以及需要的点击、拖尾、碎片、Bloom 和合成参考功能。参数在构建时固定，未选后端、关闭功能的资源及运行时调参接口会被裁剪。

例如，直接构建保留点击与原生辉光的 [Native 点击版](https://github.com/CialloKing/ba-click-fx/blob/main/examples/build-profiles/native-click-dom.json)：

```bash
npm run build -- --profile examples/build-profiles/native-click-dom.json
```

也可以复制 [Worker 配置示例](https://github.com/CialloKing/ba-click-fx/blob/main/examples/build-profiles/webgl2-worker.json)为自己的 `ba-click-fx.build.json`，修改所需功能和固定参数，再运行 `npm run build -- --profile ba-click-fx.build.json`。


官方 WebGL2 / 128² 精简预设可直接构建：

```bash
npm run build -- --profile examples/build-profiles/slim-webgl2-128.json
```

定制产物位于 `dist-custom`，包含自包含 ESM、对应类型声明、构建信息及许可证，不覆盖完整版。默认导出与 `BAClickFX` 命名导出均保留；构造时只接受宿主资源和必要回调。配置字段、裁剪后的接口及接入示例见[定制构建指南](https://github.com/CialloKing/ba-click-fx/blob/main/docs/custom-build.md)。

### 浏览器插件

不想写代码？直接安装浏览器扩展，即可为所有网页添加蔚蓝档案风格点击特效和光标拖尾：

| 商店 | 安装链接 |
|------|----------|
| **Chrome** | [Chrome Web Store](https://chromewebstore.google.com/detail/clphaaacolnifhgmeblfeofapccgoami) |
| **Edge** | [Edge Add-ons](https://microsoftedge.microsoft.com/addons/detail/ba-click-fx/gocfepocmghimclocjafcihcplnpjpkc) |
| **Firefox** | [Firefox Add-ons](https://addons.mozilla.org/zh-CN/firefox/addon/ba-click-fx/) |

源代码：[ba-click-fx-extension](https://github.com/CialloKing/ba-click-fx-extension)

## 网页集成建议：未知背景输出合成

上方示例已使用普通网页推荐的 `browser-overlay + screen + dom-backdrop`，无需追加配置。库默认值仍是 `scene + source-over`，也不会自动读取网页背景。

可在在线演示中按下表选择对应选项：

| 展示页选项 | API 配置 | 适用情况 |
|---|---|---|
| 输出合成：**透明覆盖层** | `outputCompositing: 'browser-overlay'` | 输出独立覆盖层，由网页完成最终合成 |
| 特效背景参考：**未知透明背景（兼容）** | 不提供参考，或 `setCompositingReference(null)` | 无法持续提供逐像素匹配的页面背景时使用 |
| 宿主合成：**DOM Add（近似）** | `hostCompositing: 'screen'` | 普通网页推荐，适合未知、中灰、浅色或变化的背景 |
| 宿主合成：**Plus-lighter（原始加色）** | `hostCompositing: 'plus-lighter'` | 仅在已知黑色或暗色背景上考虑；亮底容易提前饱和 |

`screen` 与 `plus-lighter` 二选一。纯白背景没有继续增亮的空间，`screen` 也不能保证白底上的颜色对比；先检查背景与混合方式，再调整辉光强度。

新实例默认没有背景参考；复用曾设置参考的实例时，调用 `fx.setCompositingReference(null)` 清除旧参考。推荐配置属于浏览器/DOM 的 SDR 视觉近似；严格 Unity Scene RGB 需要匹配的已知背景或宿主线性 HDR 合成。

[宿主表面与状态诊断](https://github.com/CialloKing/ba-click-fx/blob/main/docs/rendering-guide.md#输出与宿主合成)介绍已有 Canvas、透明窗口、实际生效模式和 Alpha 选项的边界；[合成参考与线性合成](https://github.com/CialloKing/ba-click-fx/blob/main/docs/rendering-guide.md#合成参考与线性合成)说明已知背景的接入方式。

## 常见用法

### 拖尾、主题色和开关

以下示例沿用上面的 `fx` 实例。默认拖尾需要按住指针，开启 `trailAlways` 后移动即可显示：

```js
fx.updateConfig({ trailAlways: true });
fx.setThemeColor('#ff80b5');
fx.updateConfig({ scale: 0.8, opacity: 0.7 });
// 调弱辉光；默认强度为 1.7。
fx.setFxParam('bloom.intensity', 1.2);
```

在当前画布中心触发一次点击：

```js
fx.boom();
```

按需关闭点击，并保留拖尾：

```js
fx.updateConfig({ clickEnabled: false, trailEnabled: true });
```

两个开关分别控制对应效果，设回 `true` 即可重新开启。`boom()` 使用 Canvas 局部 CSS 像素坐标。主题色只接受六位十六进制值；非法值恢复默认游戏蓝。主题色仅更新当前实例；刷新后恢复需要宿主自行保存、读取并应用。

### 采样率与播放速度

```js
fx.updateConfig({ inputSamplingRate: 30 });
fx.updateConfig({ clickTimeScale: 1.5, trailTimeScale: 0.8 });
```

采样率接受 `0`（不限频）或 `1..1000` Hz，仅限制移动输入，不限制渲染帧率。时间倍率 `1` 为原速，`2` 为两倍速；暂停请使用 `setPaused()`。

### 暂停与卸载清理

按实际需要选择操作。需要暂停并清屏时：

```js
fx.setPaused(true, { clear: true });
```

需要恢复输入与动画时：

```js
fx.setPaused(false);
```

仅清除拖尾时调用 `fx.clearTrail()`；清空全部效果时调用 `fx.clear()`。这两个操作不会暂停实例。

仅在组件卸载或不再使用该实例时：

```js
fx.destroy();
```

`clearTrail()` 保留点击特效与点击碎片。`destroy()` 释放实例资源及其监听，只移除库创建的 Canvas。SPA 或组件框架应在客户端挂载时创建实例，并在卸载时调用它；重新挂载时创建新实例。

## API 文档

常用 API 速查如下。完整的[构造选项与默认值](https://github.com/CialloKing/ba-click-fx/blob/main/docs/api-reference.md#构造函数)、[方法签名与返回值](https://github.com/CialloKing/ba-click-fx/blob/main/docs/api-reference.md#实例方法)集中在 API 参考中。

| API | 用途 |
|---|---|
| `new BAClickFX(options?)` | 创建实例；省略 `target` 时使用全屏覆盖层 |
| `updateConfig(patch)` | 更新基础选项并返回快照；`target` 与 `inputFilter` 仅在构造时设置 |
| `setThemeColor(color)` | 设置六位十六进制主题色；非法值恢复默认游戏蓝 |
| `setFxParam(path, value)` | 调整一个特效参数；成功返回 `true`，拒绝返回 `false` |
| `boom(x?, y?)` | 触发单次点击；使用画布局部 CSS 像素坐标，省略时取中心 |
| `setPaused(paused, options?)` | 暂停或恢复；`{ clear: true }` 可在暂停时清屏 |
| `clear()` / `clearTrail()` | 清空全部效果 / 仅清空拖尾及其碎片；不暂停实例 |
| `getConfig()` | 查询当前配置、实际后端和宿主合成状态 |
| `destroy()` | 卸载时释放资源与监听，仅移除库创建的 Canvas |

后端延迟探测期间可能为 `pending`；从 `getConfig()` 的 `resolvedEffectBackend` / `resolvedBloomBackend` 读取实际结果。手动输入、批量调参、配置重置及状态事件见下方专题文档。

## 专题文档

### API 与参数

[构造、方法与返回值](https://github.com/CialloKing/ba-click-fx/blob/main/docs/api-reference.md) · [手动输入](https://github.com/CialloKing/ba-click-fx/blob/main/docs/api-reference.md#宿主输入与指针生命周期) · [Schema 与持久化](https://github.com/CialloKing/ba-click-fx/blob/main/docs/api-reference.md#参数-schema-与批量写入) · [主题色](https://github.com/CialloKing/ba-click-fx/blob/main/docs/api-reference.md#主题颜色)

### 渲染与合成

[后端、HDR 与背景合成](https://github.com/CialloKing/ba-click-fx/blob/main/docs/rendering-guide.md) · [点击与拖尾](https://github.com/CialloKing/ba-click-fx/blob/main/docs/rendering-guide.md#效果说明) · [项目架构](https://github.com/CialloKing/ba-click-fx/blob/main/docs/rendering-guide.md#项目结构)

### Worker 接入

[完整接入示例](https://github.com/CialloKing/ba-click-fx/blob/main/docs/worker-guide.md)：主线程与 Worker、尺寸和坐标同步、销毁与能力边界。

### 定制构建

[README 构建步骤](#从源码自行构建) · [定制构建指南](https://github.com/CialloKing/ba-click-fx/blob/main/docs/custom-build.md)：完整配置字段、功能与接口裁剪、宿主接入及故障处理。


[双版本发布指南](https://github.com/CialloKing/ba-click-fx/blob/main/docs/releases.md)：附件、校验、验收与标签发布步骤。

## 常见问题

### 常见接入

#### 为什么只移动鼠标没有拖尾？

设置 `fx.updateConfig({ trailAlways: true })`，并确认 `trailEnabled` 为 `true`。默认拖尾需要按住指针；仅移动时不会显示。见[拖尾、主题色和开关](#拖尾主题色和开关)。

#### 移动端浏览器滑动时为什么没有轨迹拖尾？

需要全方向拖尾时设置 `touchAction: 'none'`，展示页对应“触摸行为：禁止默认手势”。默认 `auto` 保留原生滚动，浏览器接管手势后会发送 `pointercancel` 并中止拖尾；仍需单轴滚动时选择 `pan-x` 或 `pan-y`，被接管的方向仍会中止拖尾。该设置会改变页面滚动与缩放手势。见[触摸策略](https://github.com/CialloKing/ba-click-fx/blob/main/docs/api-reference.md#构造函数)。

#### 容器里的特效尺寸或位置不对怎么办？

为目标容器设置 `position: relative` 和可见的非零宽高，例如 `min-height: 240px`；`target` 指向该容器。隐藏容器显示后可调用 `fx.resize()` 重新同步尺寸。见[容器接入示例](#直接下载)与[尺寸 API](https://github.com/CialloKing/ba-click-fx/blob/main/docs/api-reference.md#实例方法)。

#### 组件挂载和卸载时如何管理实例？

在客户端挂载后创建一次实例，在卸载时调用 `fx.destroy()`；重新挂载时创建新实例，避免重复初始化。SSR 不应在服务端创建实例。见[暂停与卸载清理](#暂停与卸载清理)。

### 渲染与兼容

#### 为什么纯白背景上的颜色变淡？

普通未知背景网页先使用[推荐配置](#网页集成建议未知背景输出合成)。白底没有继续增亮的通道空间；若保留 `scene` 输出且需要非游戏的颜色保留，可显式启用隔离合成。见[输出与宿主合成](https://github.com/CialloKing/ba-click-fx/blob/main/docs/rendering-guide.md#输出与宿主合成)。

#### WebGPU 模式一定会显示真实 HDR 吗？

先检查 `fx.getConfig().resolvedWebGPUOutputMode === 'extended'`。仅选择 WebGPU 不保证真实 HDR，还需要显示器、系统和浏览器支持；普通 SDR 模式使用 `webgpuPreferHdr: false`。见[WebGPU 与 HDR](https://github.com/CialloKing/ba-click-fx/blob/main/docs/rendering-guide.md#webgpu-与-hdr)。

#### 隔离合成能否替代合成参考？

不能。需要严格已知 Scene 计算时，应提供实际匹配的背景参考；隔离只改变 DOM 图层的合成边界。见[合成参考与线性合成](https://github.com/CialloKing/ba-click-fx/blob/main/docs/rendering-guide.md#合成参考与线性合成)。

#### 未知背景上能否同时得到严格 Unity 加色、纯 Coverage Alpha，并保证白底绝不变暗？

不能同时保证。需要严格 Unity 加色时，使用 `scene` 并提供逐像素匹配的已知背景参考；未知背景网页使用推荐覆盖层配置。原理见[输出与宿主合成](https://github.com/CialloKing/ba-click-fx/blob/main/docs/rendering-guide.md#输出与宿主合成)。

#### 透明桌面宿主应该使用什么配置？

设置 `outputCompositing: 'browser-overlay'`、`hostCompositingSurface: 'transparent-window'` 和 `hostCompositing: 'source-over'`。CSS 混合不能跨越操作系统窗口边界。见[透明窗口配置与能力边界](https://github.com/CialloKing/ba-click-fx/blob/main/docs/rendering-guide.md#输出与宿主合成)。

## 开发说明

本项目主要通过 AI 生成和迭代完成（**绝无手写代码**），并经过实际运行测试、参数调校和效果校准。

需要 Node.js `>=24.0.0`，CI 使用 `24.19.0`。浏览器直接使用已构建 ESM 不需要 Node.js。

```bash
git clone https://github.com/CialloKing/ba-click-fx.git
cd ba-click-fx
npm ci
npm run dev
```

日常检查可独立运行，无需先启动开发服务器：

```bash
npm run check:fast
```

`check:fast` 直接检查源码，不需要 `dist`。轻量单元、模块边界和 Worker 检查最多并行 4 个进程，随后运行源码 smoke。改动纹理、Shader 或内部缓存时可加跑 `npm run test:source-contract`。`npm test` 验证构建产物并执行完整源码合同；`npm run check` 先重新构建，还会检查文档、类型和打包安装。只测运行时用 `npm run test:runtime -- --source`，核心像素与 Worker 浏览器验证用 `npm run test:browser`。

发布前运行 `npm run check:release` 完成全部浏览器及定制构建验收，并确认当前提交的 CI 通过。`npm pack` 和 `npm publish` 的打包钩子只运行快速的 `check`，构建一次，不再重复完整浏览器验收。性能测量独立运行 `npm run benchmark:custom`；默认验收保留全部配置和像素精度，省去性能压测。

核心入口保留构造、公开方法和帧调度，内部职责与资源所有权见[核心模块说明](https://github.com/CialloKing/ba-click-fx/blob/main/docs/core-modules.md)。模块拆分不改变公开接口、同步构造或单文件发布形式。

浏览器检查需要 Chrome / Edge，可用 `BACLICKFX_CHROMIUM_PATH` 指定路径。

下载量徽章每天按自然年重新累计首次发布至 UTC 昨日的 npm 下载量；手动更新与统计规则见[下载量统计说明](https://github.com/CialloKing/ba-click-fx/blob/main/badges/README.md)。

## 和其他项目的区别

`ba-click-fx` 更关注《蔚蓝档案》游戏内点击反馈的细节还原，v1.2.0 起改为从游戏 Unity Prefab 逐参数移植。参数与渲染依据来自 Unity 工程；最终像素是否一致仍取决于后端、已知场景背景、色彩管理与宿主合成链。

相比通用 cursor effects，本项目重点实现：

- 游戏风格的溶解圆环、中心光盘和碎片爆发
- 参数级还原 Unity ParticleSystem 颜色/大小/旋转曲线
- 旧轨迹点先消失，拖尾沿路径连续缩短，而不是整条轨迹同时淡出
- 粒子尺寸随画布高度持续缩放，保持 Unity UI 相对比例
- 数十项可调参数与自定义主题色，适合微调偏好

相关项目：

- [VanillaNahida/BA-Spark-Cursor](https://github.com/VanillaNahida/BA-Spark-Cursor)
- [DoomVoss/BASpark](https://github.com/DoomVoss/BASpark)
- [ZM-Kimu/Blue-Archive-Touch-Effect](https://github.com/ZM-Kimu/Blue-Archive-Touch-Effect)

## Star 历史

本仓库在独立的 `star-history` 分支维护 Star 数量历史，并由定时任务每天更新一次。

<p align="center">
  <a href="https://github.com/CialloKing/ba-click-fx/blob/star-history/stars.csv">
    <img src="https://raw.githubusercontent.com/CialloKing/ba-click-fx/refs/heads/star-history/star-history.svg" alt="ba-click-fx Star 数量历史图" width="960">
  </a>
</p>

[查看 CSV 原始数据](https://github.com/CialloKing/ba-click-fx/blob/star-history/stars.csv)。漏跑日期保持缺失，不使用插值或伪造快照补齐。

---

## 致谢与第三方许可

本项目早期的 Canvas 2D 点击特效实现曾参考以下 MIT 许可项目的实现方式、参数设计和视觉表现：

- [DoomVoss/BASpark](https://github.com/DoomVoss/BASpark)
- [VanillaNahida/BA-Spark-Cursor](https://github.com/VanillaNahida/BA-Spark-Cursor)

当前版本已经过大幅重构，包括独立的拖尾采样、速度响应、曲线重建、长度控制和消散系统。

相关版权声明和 MIT 许可文本请参阅 [THIRD_PARTY_NOTICES.md](./THIRD_PARTY_NOTICES.md)。

---

## 许可

MIT
