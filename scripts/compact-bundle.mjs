import { minifySync } from 'rolldown/experimental';
import { resolve } from 'node:path';
import { compactShaderModule } from './compact-shaders.mjs';

export function compactBundle(bundle)
{
  for (const item of Object.values(bundle))
  {
    if (item.type !== 'chunk') continue;
    // 只压缩局部绑定和代码；宿主、诊断及 Worker 依赖的名称保持原样。
    const result = minifySync(item.fileName, item.code, {
      module: true, mangle: true,
      compress: { keepNames: { function: true, class: true } },
      codegen: { removeWhitespace: true },
    });
    if (result.errors.length)
    {
      throw new Error(`Cannot compact ${item.fileName}: ${JSON.stringify(result.errors)}`);
    }
    item.code = result.code;
  }
}

export function compactVite(root = process.cwd())
{
  const prefix = resolve(root, 'src').replaceAll('\\', '/') + '/';
  return {
    name: 'ba-click-fx-compact',
    apply: 'build',
    transform(code, id)
    {
      return id.replaceAll('\\', '/').startsWith(prefix) ? compactShaderModule(code, id) : null;
    },
    generateBundle(_options, bundle)
    {
      compactBundle(bundle);
    },
  };
}
