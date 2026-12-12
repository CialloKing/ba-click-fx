import { execFileSync } from 'node:child_process';
import {
  cpSync,
  existsSync,
  mkdirSync,
  mkdtempSync,
  readFileSync,
  rmSync,
  writeFileSync,
} from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join, relative, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const rootDir = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const packageJson = JSON.parse(readFileSync(resolve(rootDir, 'package.json'), 'utf8'));
const npmCli = process.env.npm_execpath;
const typescriptCompiler = resolve(rootDir, 'node_modules', 'typescript', 'bin', 'tsc');
const temporaryRoot = resolve(tmpdir());
const temporaryDirectory = mkdtempSync(join(temporaryRoot, 'ba-click-fx-'));
const expectedPackageFiles = [
  'LICENSE',
  'README.en.md',
  'README.md',
  'THIRD_PARTY_NOTICES.md',
  'dist/ba-click-fx.d.ts',
  'dist/ba-click-fx.js',
  'dist/config.d.ts',
  'dist/config.js',
  'dist/worker.d.ts',
  'dist/worker.js',
  'package.json',
].sort();
const requiredRuntimeMethods = [
  'boom',
  'pointerDown',
  'pointerMove',
  'pointerUp',
  'pointerCancel',
  'setPaused',
  'setCompositingReference',
  'getEffectiveHostCompositing',
  'updateConfig',
  'setThemeColor',
  'setThemeColorMode',
  'setInputSamplingRate',
  'setFxParam',
  'setTriangleRoundness',
  'setFxParams',
  'getFxConfig',
  'resetFxConfig',
  'clearTrail',
  'clear',
  'getConfig',
  'destroy',
];

function verify(condition, message)
{
  if (!condition)
  {
    throw new Error(`[verify-tarball] ${message}`);
  }
}

function runNpm(args, cwd)
{
  return execFileSync(process.execPath, [npmCli, ...args], {
    cwd,
    encoding: 'utf8',
    maxBuffer: 1024 * 1024,
    stdio: ['ignore', 'pipe', 'pipe'],
  });
}

function runtimeContractSource(entryPoint)
{
  return `
import BAClickFXDefault, * as moduleExports from '${entryPoint}';

const requiredRuntimeMethods = ${JSON.stringify(requiredRuntimeMethods)};

if (
  typeof moduleExports.BAClickFX !== 'function' ||
  BAClickFXDefault !== moduleExports.BAClickFX ||
  moduleExports.DEFAULT_THEME_COLOR !== '#4ca7ff' ||
  moduleExports.DEFAULT_THEME_COLOR_MODE !== 'relative-oklch' ||
  moduleExports.CONFIG?.effectBackend !== 'webgl2' ||
  moduleExports.CONFIG?.bloomBackend !== 'webgl2' ||
  moduleExports.CONFIG?.themeColorMode !== 'relative-oklch' ||
  moduleExports.FX_PARAM_SCHEMA_VERSION !== 2 ||
  !Array.isArray(moduleExports.FX_PARAM_SCHEMA) ||
  moduleExports.FX_PARAM_SCHEMA.length !== 66 ||
  !Array.isArray(moduleExports.FX_PARAM_MIGRATIONS) ||
  moduleExports.FX_PARAM_MIGRATIONS.length < 1 ||
  typeof moduleExports.applyFxParamPatch !== 'function'
)
{
  throw new Error('${entryPoint} exports are incomplete');
}

for (const methodName of requiredRuntimeMethods)
{
  if (typeof moduleExports.BAClickFX.prototype[methodName] !== 'function')
  {
    throw new Error('${entryPoint} is missing BAClickFX.prototype.' + methodName + '()');
  }
}

const patchResult = moduleExports.applyFxParamPatch(
  { 'bloom.scatter': 7 },
  { schemaVersion: 0, strict: true },
);

if (
  patchResult.committed !== true ||
  patchResult.applied[0]?.path !== 'bloom.diffusion' ||
  patchResult.applied[0]?.value !== 7 ||
  'nextConfig' in patchResult
)
{
  throw new Error('${entryPoint} applyFxParamPatch() contract is invalid');
}
`;
}

function configContractSource()
{
  return `
import * as config from 'ba-click-fx/config';

if (
  config.DEFAULT_THEME_COLOR_MODE !== 'relative-oklch' ||
  config.CONFIG?.themeColorMode !== 'relative-oklch' ||
  typeof config.createConfig !== 'function' ||
  typeof config.normalizeThemeColorMode !== 'function'
)
{
  throw new Error('config subpath exports are incomplete');
}

if ('BAClickFX' in config || 'applyFxParamPatch' in config)
{
  throw new Error('config subpath must not expose the runtime engine');
}
console.log(JSON.stringify(Object.keys(config)));
`;
}

try
{
  verify(
    npmCli,
    'npm CLI path is unavailable; run this check through npm run verify:tarball',
  );

  const packOutput = runNpm([
    'pack',
    '--json',
    '--ignore-scripts',
    '--pack-destination',
    temporaryDirectory,
  ], rootDir);
  const packResult = JSON.parse(packOutput);

  verify(Array.isArray(packResult) && packResult.length === 1, 'npm pack returned an invalid result');

  const packageResult = packResult[0];
  // 同一次真实打包同时验证清单与消费行为，避免另跑 dry-run。
  const packedFiles = packageResult.files.map((file) => file.path).sort();

  verify(packageResult.name === packageJson.name, 'packed package name is incorrect');
  verify(packageResult.version === packageJson.version, 'packed package version is incorrect');
  verify(
    packageResult.entryCount === expectedPackageFiles.length,
    `packed package must contain exactly ${expectedPackageFiles.length} files`,
  );
  verify(
    JSON.stringify(packedFiles) === JSON.stringify(expectedPackageFiles),
    `packed file list differs from the expected list:\n${packedFiles.join('\n')}`,
  );

  const tarballPath = resolve(temporaryDirectory, packageResult.filename);
  const consumerDirectory = join(temporaryDirectory, 'consumer');

  verify(existsSync(tarballPath), 'npm pack did not create the expected tarball');

  mkdirSync(consumerDirectory);
  writeFileSync(
    join(consumerDirectory, 'package.json'),
    `${JSON.stringify({ private: true, type: 'module' }, null, 2)}\n`,
  );

  runNpm([
    'install',
    '--ignore-scripts',
    '--no-audit',
    '--no-fund',
    '--package-lock=false',
    '--offline',
    tarballPath,
  ], consumerDirectory);

  for (const entryPoint of ['ba-click-fx', 'ba-click-fx/worker'])
  {
    execFileSync(
      process.execPath,
      ['--input-type=module', '--eval', runtimeContractSource(entryPoint)],
      { cwd: consumerDirectory, stdio: 'pipe' },
    );
  }
  const configValueExports = JSON.parse(execFileSync(
    process.execPath,
    ['--input-type=module', '--eval', configContractSource()],
    { cwd: consumerDirectory, encoding: 'utf8', stdio: 'pipe' },
  ));

  const installedRoot = join(consumerDirectory, 'node_modules', 'ba-click-fx');
  verify(
    !existsSync(join(installedRoot, 'dist', 'ba-click-fx.cjs')) &&
      !existsSync(join(installedRoot, 'dist', 'ba-click-fx.iife.js')),
    'installed package must not contain CommonJS or IIFE entry files',
  );
  verify(
    existsSync(join(installedRoot, 'dist', 'ba-click-fx.d.ts')) &&
      existsSync(join(installedRoot, 'dist', 'config.d.ts')) &&
      existsSync(join(installedRoot, 'dist', 'worker.d.ts')),
    'installed package is missing an ESM TypeScript declaration',
  );

  verify(
    existsSync(typescriptCompiler),
    'TypeScript compiler is unavailable; install the root development dependencies',
  );

  const typeConsumerSource = `import BAClickFXDefault,
{
  BAClickFX,
  CONFIG,
  DEFAULT_THEME_COLOR,
  DEFAULT_THEME_COLOR_MODE,
  FX_PARAM_SCHEMA_VERSION,
  createConfig,
  type BAClickFXConfig,
  type BAClickFXOptions,
  type BAClickFXThemeColorMode,
} from 'ba-click-fx';
import {
  normalizeThemeColorMode,
  type BAClickFX as ConfigInstance,
} from 'ba-click-fx/config';
import * as configEntry from 'ba-click-fx/config';
import {
  BAClickFX as WorkerBAClickFX,
} from 'ba-click-fx/worker';

const options: BAClickFXOptions =
{
  target: '#fx',
  themeColorMode: 'relative-oklch',
  effectBackend: 'webgpu',
  bloomBackend: 'webgl2',
};
const instance = new BAClickFX(options);
const configInstance: ConfigInstance = instance;
const workerInstance: WorkerBAClickFX = instance;
const defaultInstance: BAClickFXDefault = new BAClickFXDefault();
const config: BAClickFXConfig = instance.getConfig();
const defaults: BAClickFXConfig = createConfig({ effectBackend: 'auto' });
const themeMode: BAClickFXThemeColorMode = DEFAULT_THEME_COLOR_MODE;
const normalizedMode: BAClickFXThemeColorMode = normalizeThemeColorMode('relative-oklch');
const version: 2 = FX_PARAM_SCHEMA_VERSION;
const color: string = DEFAULT_THEME_COLOR;
const defaultConfigColor: string = CONFIG.themeColor;

void [workerInstance, defaultInstance, config, defaults, themeMode, normalizedMode, version, color, defaultConfigColor];
// 实际运行时导出必须全部可作为值使用，避免只覆盖一个辅助函数。
void [${configValueExports.map(name => `configEntry.${name}`).join(', ')}];
void configInstance;
// @ts-expect-error 配置入口只复用构造器的类型，不提供构造器值。
void configEntry.BAClickFX;
// @ts-expect-error 独立补丁 API 仅由主入口和 Worker 提供。
void configEntry.applyFxParamPatch;
instance.destroy();
`;
  const typeScriptConfig =
  {
    compilerOptions:
    {
      target: 'ES2020',
      module: 'NodeNext',
      moduleResolution: 'NodeNext',
      lib: ['ES2020', 'DOM'],
      strict: true,
      exactOptionalPropertyTypes: true,
      noEmit: true,
      skipLibCheck: false,
      verbatimModuleSyntax: true,
    },
    include: ['consumer.ts', '../standalone/consumer.mts'],
  };

  // 独立下载目录与 node_modules 分离，复用同一次 tsc 检查两种导入方式。
  const standalone = join(temporaryDirectory, 'standalone');
  cpSync(join(installedRoot, 'dist'), standalone, { recursive: true });
  writeFileSync(join(standalone, 'package.json'), '{"type":"module"}');
  writeFileSync(join(standalone, 'consumer.mts'), typeConsumerSource
    .replaceAll("'ba-click-fx'", "'./ba-click-fx.js'")
    .replaceAll("'ba-click-fx/config'", "'./config.js'")
    .replaceAll("'ba-click-fx/worker'", "'./worker.js'"));
  writeFileSync(join(consumerDirectory, 'consumer.ts'), typeConsumerSource);
  writeFileSync(
    join(consumerDirectory, 'tsconfig.json'),
    `${JSON.stringify(typeScriptConfig, null, 2)}\n`,
  );

  execFileSync(
    process.execPath,
    [typescriptCompiler, '--project', consumerDirectory, '--pretty', 'false'],
    {
      cwd: consumerDirectory,
      stdio: 'inherit',
    },
  );

  const notice = readFileSync(join(installedRoot, 'THIRD_PARTY_NOTICES.md'), 'utf8');
  verify(notice.match(/^## fflate$/gm)?.length === 1 &&
    notice.replaceAll('\r\n', '\n').includes(readFileSync(join(rootDir, 'node_modules/fflate/LICENSE'), 'utf8').trim()),
    'installed package must include the complete fflate license once');

  console.log('\u2714 local tarball exposes ESM root/config/worker entries and strict TypeScript types');
}
finally
{
  const relativeTemporaryPath = relative(temporaryRoot, temporaryDirectory);

  // 删除前验证目标确实是本脚本在系统临时目录下创建的子目录。
  if (
    relativeTemporaryPath &&
    relativeTemporaryPath !== '..' &&
    !relativeTemporaryPath.startsWith('..\\') &&
    !relativeTemporaryPath.startsWith('../')
  )
  {
    rmSync(temporaryDirectory, { recursive: true, force: true });
  }
}
