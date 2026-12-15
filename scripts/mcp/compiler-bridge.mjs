// One request per process: import the existing Knumatic implementation unchanged.
import { pathToFileURL } from 'node:url';
import { resolve } from 'node:path';
import { createRequire } from 'node:module';

try {
  const runtime = await import(pathToFileURL(resolve(process.argv[2], 'base44/shared/compiler-runtime.ts')).href);
  const require = createRequire(pathToFileURL(resolve(process.argv[2], 'package.json')));
  const ts = require('typescript');
  let input = '';
  for await (const chunk of process.stdin) input += chunk;
  const { operation, args } = JSON.parse(input);
  const result = operation === 'capabilities'
    ? { status: 'OK', version: runtime.COMPILER_RUNTIME_VERSION, operations: runtime.TOOL_REGISTRY }
    : operation === 'compile'
      ? (() => {
          const compiled = ts.transpileModule(args?.source ?? '', {
            fileName: args?.file ?? 'virtual.ts',
            compilerOptions: { target: ts.ScriptTarget.ES2022, module: ts.ModuleKind.ES2022, sourceMap: false },
            reportDiagnostics: true,
          });
          return { status: 'OK', output: compiled.outputText, diagnostics: compiled.diagnostics.map(d => ({
            code: String(d.code), message: ts.flattenDiagnosticMessageText(d.messageText, '\n'), start: d.start ?? 0,
          })), source_map: null, executed: false };
        })()
    : runtime.TOOL_REGISTRY.includes(`ts.${operation}`)
      ? runtime.execute(`ts.${operation}`, args)
      : { status: 'REFUSED', reason: 'Unknown compiler operation.' };
  process.stdout.write(JSON.stringify(result));
} catch (error) {
  process.stderr.write(error.message);
  process.exitCode = 1;
}
