import { basename } from 'node:path';
import { parseAst } from 'rolldown/parseAst';

const shaderFiles = new Set(['webgl2-effect.js', 'webgl2-bloom.js', 'webgl2-canvas-scene.js', 'webgpu-shaders.js']);

export function compactShader(source, wgsl = false)
{
  if (source.includes('\0')) throw new Error('Unsupported NUL in Shader');
  if (/\r(?!\n)/.test(source)) throw new Error('Unsupported Shader line ending');
  const protectedText = [];
  const protect = text => `\0${protectedText.push(text) - 1}\0`;
  const legal = text => /^\/[/\*]!|@license|@preserve|copyright|SPDX-License-Identifier/i.test(text);
  let output = '', lineStart = 0;
  for (let index = 0; index < source.length;)
  {
    const start = index;
    if (source[index] === '#')
    {
      if (wgsl || source.slice(lineStart, index).trim()) throw new Error('Unsupported Shader directive');
      // 指令及反斜杠续行逐字保留，避免改变宏和 #version 的物理行边界。
      let end = index;
      do
      {
        end = source.indexOf('\n', end);
        if (end < 0) { end = source.length; break; }
        if (!/\\\r?$/.test(source.slice(index, end))) break;
        end++;
      } while (end < source.length);
      const directive = source.slice(lineStart, end);
      if (directive.lastIndexOf('/*') > directive.lastIndexOf('*/') || /\\$/.test(directive))
        throw new Error('Unsupported multiline Shader directive');
      output = output.slice(0, output.length - (index - lineStart)) + protect(directive);
      index = end;
      continue;
    }
    if (source.startsWith('//', index))
    {
      index = source.indexOf('\n', index);
      if (index < 0) index = source.length;
    }
    else if (source.startsWith('/*', index))
    {
      let depth = 1;
      index += 2;
      while (index < source.length && depth)
      {
        if (wgsl && source.startsWith('/*', index)) { depth++; index += 2; }
        else if (source.startsWith('*/', index)) { depth--; index += 2; }
        else index++;
      }
      if (depth) throw new Error('Unterminated Shader comment');
    }
    else
    {
      if ('\'"\\'.includes(source[index])) throw new Error('Unsupported Shader token');
      if (source[index] === '\n') lineStart = index + 1;
      output += source[index++];
      continue;
    }
    const comment = source.slice(start, index);
    // GLSL 注释内的续行也可能吞掉下一物理行，不能当作普通注释删去。
    if (!wgsl && /\\[ \t]*\r?\n/.test(comment + (source[index] === '\n' ? '\n' : '')))
      throw new Error('Unsupported Shader comment continuation');
    // 注释是词法分隔符；替换为空格，防止 +/*...*/+ 合并为 ++。
    output += legal(comment) ? protect(comment) : ' ' + (comment.match(/\n/g) ?? []).join('');
    const newline = source.lastIndexOf('\n', index - 1);
    if (newline >= start) lineStart = newline + 1;
  }
  // 行号宏会把删掉的空行变成可见行为，遇到时要求显式扩展处理方案。
  const locationMacro = /\b__(LINE|FILE)__\b/;
  if (locationMacro.test(output) || protectedText.some(text => /^\s*#/.test(text) && locationMacro.test(text)))
    throw new Error('Unsupported Shader location macro');
  return output.split('\n').map(line => line.trim()).filter(Boolean).join('\n')
    .replace(/\0(\d+)\0/g, (_, index) => protectedText[Number(index)]);
}

export function compactShaderModule(code, id)
{
  const filename = basename(id);
  if (!shaderFiles.has(filename)) return null;
  const edits = [];
  for (const statement of parseAst(code).body)
  {
    const declaration = statement.declaration ?? statement;
    if (declaration.type !== 'VariableDeclaration') continue;
    for (const binding of declaration.declarations)
    {
      if (binding.id.type !== 'Identifier' || !binding.id.name.endsWith('_SHADER')) continue;
      const value = binding.init;
      const source = value?.type === 'Literal' && typeof value.value === 'string' ? value.value
        : value?.type === 'TemplateLiteral' && value.expressions.length === 0 ? value.quasis[0].value.cooked : null;
      if (declaration.kind !== 'const' || typeof source !== 'string')
        throw new Error(`Unsupported static Shader: ${filename}/${binding.id.name}`);
      edits.push([value.start, value.end, JSON.stringify(compactShader(source, filename === 'webgpu-shaders.js'))]);
    }
  }
  if (!edits.length) return null;
  for (const [start, end, replacement] of edits.reverse()) code = code.slice(0, start) + replacement + code.slice(end);
  return { code, map: null };
}
