# ba-click-fx native

在自己的应用内绘制全窗口点击、溶解双环、碎片、按住拖尾与 Bloom。宿主管理时间、窗口、输入、焦点和最终合成。实现以网页的 `browser-overlay + screen + dom-backdrop` 预设为基准。C++20 核心提供独立时钟、主题、缩放、采样频率、随机种子和离屏绘制。另提供 [C ABI](include/ba_clickfx.h)，可从 C、Rust、Python ctypes 或其他 FFI 客户端调用。

This optional CMake subproject renders clicks and trails inside a host application. It takes local pointer samples and produces a premultiplied RGBA8 Screen layer. It has no browser runtime, global mouse hooks, desktop capture or windowing framework dependency. The existing JavaScript library and npm build remain independent.

## Build / 构建

在本目录运行。需要 CMake 3.21+、C++20 编译器及标准库，测试还需 C 编译器。仓库构建用 Node 24 从相邻的 `../src` 生成曲线、网格、纹理和着色器，不需要 npm install。预生成资源的独立源码包可离线构建，运行时均不依赖 Node。

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBAFX_TESTS=ON -DBAFX_SHARED=ON
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
cmake --install build --config Release --prefix ./sdk
```

`ba_snapshot output.ppm` 用 CPU 生成一帧，见 [C 示例](examples/snapshot.c)。单配置生成器的可执行文件在 build 目录，多配置生成器在 build/Release。Windows 另加 `-DBAFX_DEMO=ON` 可编译 [Win32 示例](examples/win32.cpp)，需要同时开启两种 GPU 后端。F1、F2、F3 分别试用 D3D11、WGL、WARP，1、2、3 切换背景，空格开关反馈，Esc 清除。

| 选项 | 默认 | 用途 |
| --- | --- | --- |
| BAFX_D3D11 | 仅 Windows 开启 | D3D11 硬件、外部设备及 WARP |
| BAFX_OPENGL | ON | 宿主 GL / GLES 加载器，Windows 另支持 WGL |
| BAFX_SHARED | OFF | 额外构建仅导出 C ABI 的共享库 |
| BAFX_TESTS / BAFX_DEMO | OFF | 测试、回放工具、示例 |

纯 CPU 构建同时关闭 BAFX_D3D11 与 BAFX_OPENGL。交叉编译时用宿主的 Node 和目标平台的 CMake 工具链，保留 C++ 异常支持。Android NDK、Apple 移动平台等需在目标设备测试，未提供系统窗口适配器或预编译移动 SDK。

## Integration / 接入

使用 `add_subdirectory(native)` 或安装后以 `CMAKE_PREFIX_PATH` 指向 sdk 并调用 `find_package(BA_ClickFX CONFIG REQUIRED)`。静态库使用 `target_link_libraries(app PRIVATE BA::ClickFX)`，C 共享库使用 `BA::ClickFX_C`。静态链接的 C 宿主还需 C++ 运行库。

```cpp
#include <Engine.hpp>
#include <vector>

int main() {
  ba::Engine fx;
  auto renderer = ba::makeSoftware();
  fx.resize(640, 360);
  fx.down(270, 170, 1, 0.0);
  fx.move(360, 190, 1, 24.0);
  fx.up(1);
  std::vector<uint8_t> pixels(640 * 360 * 4);
  renderer->render(fx.frame(80.0), pixels);
  // ba::screen(opaqueBackground, pixels);
}
```

- 一个独立绘制表面持有一个 Engine。传左上原点的逻辑坐标，在输入与绘制间共用单调毫秒时钟。仅接受一个活动指针，过滤系统生成的重复鼠标事件。不要截断业务输入。异常使用 cancel(id)，失焦使用 blur()，隐藏时 clear()。同步 setEnabled 和 setReducedMotion。每次输入请求重绘，active() 为真时继续绘制，在结束或关闭时重绘一帧清空残留。
- 默认 maxDpr 为 1。高分屏按需设置 `ba::Options{.maxDpr=4}`，再向 resize 传入 DPR。物理尺寸为 round(frame.width × frame.dpr) 与对应高度，渲染倍率限定为 1–4。以相同尺寸合成。独立弹窗或视频表面需映射坐标并在目标表面上方绘制，避免重复触发。
- [C 接口](include/ba_clickfx.h) 使用独立句柄与错误码。AUTO 创建时优先硬件 D3D11，再试 Windows WGL，最后使用 CPU。其他平台的 C 接口默认用 CPU。显式指定的后端失败会报错。bafx_pixel_size 查询尺寸，bafx_render_rgba8 支持行跨度，bafx_screen_rgba8 将结果混合到单独的、不透明的 sRGB RGBA8 缓冲。
- [C++ 接口](include/ClickFX.hpp) 的 frame 引用随下一帧复用。各实例在同一线程上创建、使用和销毁，初始化与渲染异常由宿主处理。设备丢失后重建渲染器，可保留模拟状态。渲染结果用 Screen 叠到干净的底图，纯白底无法继续加亮。普通 source-over 会改变颜色。
- **CPU** 使用 `makeSoftware()`，无需窗口或驱动。顶行在前的 RGBA8 传给 `ba::screen`。texture() 返回借用的像素地址，下一次绘制或析构后失效。CPU 渲染不接受裸目标指针 composite。
- **OpenGL 3.3+ / OpenGL ES 3.0+** 使用 `makeGLFrom(getProc)`。传入 `void*(const char*)` 加载器，须能解析核心函数，必要时对 eglGetProcAddress 补充系统库符号解析。要求可渲染 RGBA16F。创建、绘制、合成、析构期间保持同一上下文为当前上下文。Windows 的 `makeGL(true)` 使用当前 WGL，`makeGL()` 创建独立离屏上下文供读回。
- **Windows D3D11** 使用 `makeD3D(false, device)` 借用支持延迟上下文的 11_0+ 设备，禁用 SINGLETHREADED 创建标志。也可用 `makeD3D()` 独立设备或 `makeD3D(true)` 软件 WARP。
- **GPU 直出** 在 UI 渲染结束后用 `renderer->render(fx.frame(ms), {})` 跳过读回，再 `renderer->composite(target)`。目标须与宿主共用设备或上下文。GL 传同尺寸不透明单颜色附件的 FBO 名，D3D11 传转换为 uintptr_t 的单采样 RGBA8、BGRA8 或 BGRX8 UNORM RTV 指针。目标存放已编码 sRGB，避免二次编码。自行采样时，texture() 为借用的 GL 纹理名或 D3D11 SRV 指针，RGB 使用 ONE 与 INV_SRC_COLOR 混合并保留目标 Alpha。

## Verification / 验证

CTest 覆盖指针生命周期、软件绘制、C ABI、缓冲区边界、可用 GPU 的读回和合成。无可用 EGL 时相应测试返回 77 并标记跳过。Windows 上测试 GLES 需把 BAFX_EGL_DIR 指向可信 ANGLE 库所在的绝对目录。Linux 可使用 Mesa 无窗口 EGL。

逐帧比较工具另需 Python、NumPy、Playwright 和 Edge，也可指定 Playwright 已安装的 Chromium。用干净输出目录，每个后端约需 0.8 GB。以下为 Windows 单配置构建示例。

```sh
python tests/reference.py ../src reference
python tests/compare.py build/ba_replay.exe reference results --backends d3d gl gles
```

Linux 可改为 `build/ba_replay` 并选择 `--backends cpu egl gles`。测试固定时钟与随机序列，原版记录顶点、索引和合成前的 RGBA8。原生程序只读取事件和配置。严格逐字节比较有任何差异时返回非零并在 report.json 记录误差。GPU 驱动、纹理采样、FP16 舍入和溶解边界均会影响像素。软件光栅化、Mesa、WARP 与其他 GPU 的结果可能有差异。

范围限于上述 Screen 预设。网页的 DOM、Canvas2D / WebGPU 后端、任意参数补丁和其他输出模式未纳入。原生实现遵循仓库 MIT 许可，分发时保留 LICENSE 和 THIRD_PARTY_NOTICES.md。
