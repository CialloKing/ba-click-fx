// 内部职责边界；完整版与定制构建使用这些同一份方法。
import { BackendRuntime } from './engine-backends.js';
import { cancelRenderFrame, isOffscreenCanvas, resolvePositiveFinite } from './engine-shared.js';
import { BUILD_WORKER, CUSTOM_BUILD } from './build-capabilities.js';

export class LifecycleRuntime extends BackendRuntime
{
  _setCanvasStyle(name, value)
  {
    const style = this.canvas.style;
    if (!style || style[name] === value) return;
    if (this.ownsCanvas)
    {
      style[name] = value;
      return;
    }

    // 宿主可能在两次更新之间重新接管样式，只撤销本实例最后一次连续写入。
    const changes = this._canvasStyleChanges ??= new Map();
    const property = name.replace(/[A-Z]/g, letter => '-' + letter.toLowerCase());
    const priority = style.getPropertyPriority?.(property);
    if (!changes.has(name) || changes.get(name).applied !== style[name] || priority)
    {
      changes.set(name, { property, value: style[name], priority });
    }
    style[name] = value;
    changes.get(name).applied = style[name];
  }

  _restoreCanvasStyles()
  {
    // 先归还固有尺寸，避免移除临时 CSS 后再次挂载时重复乘 DPR。
    if (this._originalCanvasSize)
    {
      for (const [name, value] of Object.entries(this._originalCanvasSize))
      {
        if (this.canvas[name] !== Math.round(this[name] * this.dpr)) continue;
        if (value === null) this.canvas.removeAttribute(name);
        else this.canvas.setAttribute(name, value);
      }
    }
    for (const [name, change] of this._canvasStyleChanges ?? [])
    {
      const style = this.canvas.style;
      if (style[name] !== change.applied || style.getPropertyPriority?.(change.property)) continue;
      if (change.priority) style.setProperty(change.property, change.value, change.priority);
      else style[name] = change.value;
    }
    this._canvasStyleChanges = null;
  }

  resize(width, height, dpr)
  {
    this._invalidateCanvasBoundsScope();
    this._resize(width, height, dpr);
  }

  _resize(overrideWidth, overrideHeight, overrideDpr)
  {
    this._invalidateCanvasBoundsScope();
    if (this.destroyed)
    {
      return;
    }

    const rect = this._getCanvasRect();
    const defaultWidth = typeof window !== 'undefined' ? window.innerWidth : this.canvas?.width;
    const defaultHeight = typeof window !== 'undefined' ? window.innerHeight : this.canvas?.height;
    const offscreen = isOffscreenCanvas(this.canvas);
    const defaultDpr = offscreen
      ? this._offscreenDpr ?? 1
      : typeof window !== 'undefined' ? window.devicePixelRatio : 1;
    const measuredWidth = resolvePositiveFinite(rect.width, resolvePositiveFinite(defaultWidth, 1));
    const measuredHeight = resolvePositiveFinite(rect.height, resolvePositiveFinite(defaultHeight, 1));
    const width = resolvePositiveFinite(overrideWidth, measuredWidth);
    const height = resolvePositiveFinite(overrideHeight, measuredHeight);
    const requestedDpr = resolvePositiveFinite(overrideDpr, resolvePositiveFinite(defaultDpr, 1));
    if (offscreen)
    {
      // 保留宿主 DPR 而不是钳制结果，调整 maxDpr 后仍能恢复原显示密度。
      this._offscreenDpr = requestedDpr;
    }
    const dpr = Math.min(requestedDpr, this.config.maxDpr);
    const pixelWidth = Math.round(width * dpr);
    const pixelHeight = Math.round(height * dpr);
    const layers = [
      [this.canvas, this.context],
      [this.contrastCanvas, this.contrastContext],
    ];

    if (
      this.width === width && this.height === height && this.dpr === dpr &&
      layers.every(([canvas]) => !canvas ||
        (canvas.width === pixelWidth && canvas.height === pixelHeight))
    )
    {
      return;
    }

    this._releaseSoftwareBloomFrame();
    this.width = width;
    this.height = height;
    this.dpr = dpr;
    for (const [canvas, context] of layers)
    {
      if (!canvas)
      {
        continue;
      }
      // 没有独立 CSS 尺寸的外部 Canvas 会用像素缓冲反推布局。仅在写入确实
      // 改变布局时固定原 CSS 尺寸，避免把百分比宽高或 transform 写成内联像素。
      const css = !BUILD_WORKER && !this.ownsCanvas && !offscreen && rect.width > 0 && rect.height > 0 &&
        (canvas.width !== pixelWidth || canvas.height !== pixelHeight) &&
        canvas.ownerDocument?.defaultView?.getComputedStyle?.(canvas);
      const before = css && {
        width: css.width, height: css.height,
        ratio: `${canvas.width} / ${canvas.height}`,
        attributes: { width: canvas.getAttribute('width'), height: canvas.getAttribute('height') },
      };
      // 即使赋入相同值也会清空 Canvas；暂停时没有下一帧可以恢复像素。
      if (canvas.width !== pixelWidth)
      {
        canvas.width = pixelWidth;
      }
      if (canvas.height !== pixelHeight)
      {
        canvas.height = pixelHeight;
      }
      if (css && (css.width !== before.width || css.height !== before.height))
      {
        this._originalCanvasSize ??= before.attributes;
        // 单轴自适应时先保持固有比例，让百分比宽度和自动高度仍可随宿主变化。
        if (css.width === before.width || css.height === before.height)
        {
          this._setCanvasStyle('aspectRatio', before.ratio);
        }
        if (css.width !== before.width) this._setCanvasStyle('width', before.width);
        if (css.height !== before.height) this._setCanvasStyle('height', before.height);
      }
      // DPR 改变后物理尺寸可能仍相同，坐标变换必须独立更新。
      context?.setTransform(dpr, 0, 0, dpr, 0, 0);
    }

    // WebGL RenderTarget 可能很大，只在真正进入 WebGL 渲染帧时调整，
    // 避免 Software 或 Native 模式因窗口 resize 触发无用 GPU 分配。
    this._requestRender();
  }

  /** 暂停或恢复输入与动画调度；clear 仅在进入暂停时生效。 */
  setPaused(paused, options = {})
  {
    this._invalidateCanvasBoundsScope();
    if (this.destroyed)
    {
      return;
    }

    const nextPaused = paused === true;
    if (CUSTOM_BUILD && this.buildFailed && !nextPaused)
    {
      return;
    }

    if (nextPaused)
    {
      if (!this.paused)
      {
        const pauseTime = performance.now();

        // 先结算进入暂停前的有效时间，随后冻结两个虚拟时钟。
        this._advanceClickTime(pauseTime);
        this._advanceTrailTime(pauseTime);
        this.paused = true;

        // 暂停不能保留可继续追加的宿主指针，否则恢复后会连接跨环境轨迹。
        this.touchGestureStarts.clear();
        this.touchPointerFilterResults.length = 0;
        this.closedShadowPointerDecisions = new WeakMap();
        if (this.activePointerId !== null)
        {
          this._releaseActivePointer();
        }

        if (this.animationFrame !== null)
        {
          cancelRenderFrame(this.animationFrame);
          this.animationFrame = null;
        }

        // 点击与拖尾各自使用虚拟时钟；两者都会从恢复时重新计时。
        this.lastFrameTime = null;
        this.lastClickTimeSource = null;
        this.lastTrailTimeSource = null;
      }

      if (options?.clear === true)
      {
        this.clear();
      }

      this._syncCanvasTextureOwner();
      return;
    }

    if (!this.paused)
    {
      return;
    }

    const resumeTime = performance.now();

    this.paused = false;
    this.lastFrameTime = null;
    this.lastClickTimeSource = resumeTime;
    this.lastTrailTimeSource = resumeTime;

    if (this._hasVisibleEffects())
    {
      this._requestRender();
    }
    else
    {
      this._flushCompositingMountRefresh();
    }
  }

  /** 清除拖尾顶点和拖拽产生的碎片，不影响仍在播放的点击。 */
  clearTrail()
  {
    this._invalidateCanvasBoundsScope();
    this._clearTrailStrokes();
    this.currentTrailStroke = null;
    this.shards = this.shards.filter((shard) => shard.kind !== 'trail');
    this.trailShardCounts.clear();
    // 清轨迹后下一次合法 move 必须能立即重建，不能被旧采样相位挡住。
    this.lastInputSampleSourceTime = null;

    if (this.activeTrailOwnerId !== null)
    {
      this.trailShardCounts.set(this.activeTrailOwnerId, 0);
    }

    // 不在此处 clearRect；_requestRender 下一帧会完整重绘，不影响点击特效
    this._requestRender();
  }

  /** 立即清除所有视觉对象。 */
  clear()
  {
    this._invalidateCanvasBoundsScope();
    this._releaseSoftwareBloomFrame();
    this.waves.length = 0;
    this.shards.length = 0;
    this._clearTrailStrokes();
    this.currentTrailStroke = null;
    this.trailShardCounts.clear();
    this.lastInputSampleSourceTime = null;
    this._trimBloomRendererPool(0, 0);
    this._releaseSoftwareBloomResources();
    this._releaseCanvasTextureOwner();
    // 直接 WebGL2 OffscreenCanvas 不创建 2D context，由对应 Renderer 清屏。
    this.context?.clearRect(0, 0, this.width, this.height);
    this.contrastContext?.clearRect(0, 0, this.width, this.height);
    this.webglBloomRenderer?.clear();
    this.webgpuEffectRenderer?.clear();
    this.webglEffectRenderer?.clear();
    this.canvasSceneRenderer?.clear();
    this._scheduleGpuFrameRelease();
    this._flushCompositingMountRefresh();
  }

  destroy()
  {
    this._invalidateCanvasBoundsScope();
    if (this.destroyed)
    {
      return;
    }

    this.destroyed = true;
    this._cancelGpuFrameRelease();
    this._gradientEnergyCache = null;
    this._softwareBloomConfigSignature = null;
    if (typeof window !== 'undefined')
    {
      window.removeEventListener('resize', this._onResize);
    }
    this._detachDomPointerListeners();
    if (typeof window !== 'undefined')
    {
      window.removeEventListener('blur', this._onBlur);
    }
    this.resizeObserver?.disconnect();

    if (this.animationFrame !== null)
    {
      cancelRenderFrame(this.animationFrame);
      this.animationFrame = null;
    }

    this.clear();
    for (const renderer of this.bloomRenderers)
    {
      renderer.destroy();
    }

    this._destroyWebGLBloomRenderer();
    this._destroyWebGPUEffectRenderer();
    this._destroyWebGLEffectRenderer();
    this._destroyCanvasSceneRenderer();

    if (this.nativeTrailBloomSurface)
    {
      this.nativeTrailBloomSurface.canvas.width = 0;
      this.nativeTrailBloomSurface.canvas.height = 0;
      this.nativeTrailBloomSurface = null;
    }

    if (this.canvasBloomTransportCanvas)
    {
      this.canvasBloomTransportCanvas.width = 0;
      this.canvasBloomTransportCanvas.height = 0;
      this.canvasBloomTransportCanvas = null;
      this.canvasBloomTransportContext = null;
    }

    this.canvasNativeSceneAlphaSnapshot = null;

    if (!BUILD_WORKER && !this.ownsCanvas) this._restoreCanvasStyles();
    if (this.ownsCanvas)
    {
      this.webglBloomCanvas?.remove();
      this.contrastCanvas?.remove();
      this.canvas.remove();
      this.overlayRoot?.remove();
      this.canvas.width = 0;
      this.canvas.height = 0;
      if (this.contrastCanvas)
      {
        this.contrastCanvas.width = 0;
        this.contrastCanvas.height = 0;
      }
    }

    this.webglBloomCanvas = null;
    this.webglBloomVisible = false;
    this.canvasSceneCanvas = null;
    this.canvasSceneVisible = false;
    this.compositingReferenceSource = null;
    this.overlayParent = null;
    this.overlayMountParent = null;
    this.overlayRoot = null;
  }

  _reportBuildError(code, cause = null)
  {
    if (!CUSTOM_BUILD || this.destroyed || this.buildFailed)
    {
      return;
    }
    this.buildFailed = true;
    this.resolvedEffectBackend = 'unavailable';
    this.resolvedBloomBackend = 'unavailable';
    this.setPaused(true, { clear: true });
    this._setWebGPUEffectVisible(false);
    this._setWebGLEffectVisible(false);
    this._setCanvasSceneVisible(false);
    this._setCanvasOutputVisible(false);
    const error = new Error(`BAClickFX 定制版 ${code}`, { cause });
    error.code = code;
    // 通知前完成停止，允许宿主在回调中同步销毁实例。
    this.onError?.(error);
  }
}
