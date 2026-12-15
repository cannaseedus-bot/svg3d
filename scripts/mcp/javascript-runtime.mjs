import vm from 'node:vm';

const base = process.argv[2];
if (!/^http:\/\/127\.0\.0\.1:\d+$/.test(base ?? '')) throw new Error('Invalid local API base');
let input = '';
for await (const chunk of process.stdin) input += chunk;
const request = JSON.parse(input);
if (!request || typeof request.source !== 'string' || request.source.length > 32000 || !Array.isArray(request.bindings))
  throw new TypeError('Invalid JavaScript runtime request');

const registered = {
  'runtime.health': {
    uri: 'https://mcp.local/api/health', method: 'GET', path: '/health',
    invoke: async () => {
      const response = await fetch(base + '/health', { signal: AbortSignal.timeout(3000) });
      if (!response.ok) throw new Error(`runtime.health returned HTTP ${response.status}`);
      return response.json();
    },
  },
  'compiler.capabilities': {
    uri: 'https://mcp.local/api/compiler/{language}/capabilities', method: 'GET',
    invoke: async language => {
      if (!['typescript', 'python', 'csharp'].includes(language)) throw new Error('Unsupported compiler language');
      const response = await fetch(`${base}/api/compiler/${language}/capabilities`, { signal: AbortSignal.timeout(3000) });
      if (!response.ok) throw new Error(`compiler.capabilities returned HTTP ${response.status}`);
      return response.json();
    },
  },
  'compiler.typescript.compile': {
    uri: 'tool://compiler/typescript/compile', method: 'POST', path: '/api/compiler/typescript/compile',
    invoke: async args => {
      if (!args || typeof args !== 'object' || Array.isArray(args) || typeof args.source !== 'string' || args.source.length > 256000)
        throw new Error('TypeScript compile expects source text up to 256,000 characters');
      const response = await fetch(base + '/api/compiler/typescript/compile', {
        method: 'POST', headers: { 'content-type': 'application/json' }, body: JSON.stringify(args), signal: AbortSignal.timeout(8000),
      });
      const data = await response.json();
      if (!response.ok) throw new Error(data.error || `compiler.compile returned HTTP ${response.status}`);
      return data;
    },
  },
  'compiler.typescript.diagnostics': {
    uri: 'tool://compiler/typescript/diagnostics', method: 'POST', path: '/api/compiler/typescript/diagnostics',
    invoke: async args => {
      if (!args || typeof args !== 'object' || Array.isArray(args) || typeof args.source !== 'string' || args.source.length > 256000)
        throw new Error('TypeScript diagnostics expects source text up to 256,000 characters');
      const response = await fetch(base + '/api/compiler/typescript/diagnostics', {
        method: 'POST', headers: { 'content-type': 'application/json' }, body: JSON.stringify(args), signal: AbortSignal.timeout(8000),
      });
      const data = await response.json();
      if (!response.ok) throw new Error(data.error || `compiler.diagnostics returned HTTP ${response.status}`);
      return data;
    },
  },
  'mcp.bot.chat': {
    uri: 'tool://mcp/bot/chat', method: 'POST', path: '/api/bot/chat',
    invoke: async args => {
      if (!args || typeof args !== 'object' || Array.isArray(args) || typeof args.question !== 'string' || !args.question.trim() || args.question.length > 8000)
        throw new Error('mcp.bot.chat expects a non-empty question up to 8,000 characters');
      const request = { question: args.question, topK: Number.isInteger(args.top_k) ? Math.max(1, Math.min(args.top_k, 20)) : 5, scene: typeof args.scene === 'string' ? args.scene.slice(0, 80) : 'kuhul_bot' };
      const response = await fetch(base + '/api/bot/chat', { method: 'POST', headers: { 'content-type': 'application/json' }, body: JSON.stringify(request), signal: AbortSignal.timeout(15000) });
      const data = await response.json();
      if (!response.ok) throw new Error(data.error || `mcp.bot.chat returned HTTP ${response.status}`);
      return data;
    },
  },
  'mcp.tile.search': {
    uri: 'tool://mcp/tile/search', method: 'POST', path: '/api/tile/search',
    invoke: async args => {
      if (!args || typeof args !== 'object' || Array.isArray(args) || typeof args.query !== 'string' || !args.query.trim() || args.query.length > 8000)
        throw new Error('mcp.tile.search expects a non-empty query up to 8,000 characters');
      const request = { query: args.query, topK: Number.isInteger(args.top_k) ? Math.max(1, Math.min(args.top_k, 50)) : 10 };
      const response = await fetch(base + '/api/tile/search', { method: 'POST', headers: { 'content-type': 'application/json' }, body: JSON.stringify(request), signal: AbortSignal.timeout(15000) });
      const data = await response.json();
      if (!response.ok) throw new Error(data.error || `mcp.tile.search returned HTTP ${response.status}`);
      return data;
    },
  },
};

const api = Object.create(null);
for (const name of request.bindings) {
  if (!Object.hasOwn(registered, name)) throw new Error(`URI binding is not registered: ${name}`);
  const route = registered[name];
  Object.defineProperty(api, name, { enumerable: true, value: async (...args) => route.invoke(...args) });
}
Object.freeze(api);

const sandbox = Object.create(null);
sandbox.api = api;
sandbox.args = Object.freeze(request.args && typeof request.args === 'object' ? request.args : Object.create(null));
sandbox.result = undefined;
sandbox.console = Object.freeze({
  log: (...values) => { sandbox.__logs.push(values.map(String).join(' ')); },
  warn: (...values) => { sandbox.__logs.push(values.map(String).join(' ')); },
  error: (...values) => { sandbox.__logs.push(values.map(String).join(' ')); },
});
sandbox.__logs = [];
const context = vm.createContext(sandbox, {
  name: 'JavaScript.Runtime.v1',
  codeGeneration: { strings: false, wasm: false },
});
const script = new vm.Script(`(async () => {\n${request.source}\n})()`, { filename: 'sandbox-user-script.js' });
const value = await script.runInContext(context, { timeout: 1000, breakOnSigint: true });
const result = { value: value === undefined ? null : value, logs: sandbox.__logs };
const encoded = JSON.stringify(result);
if (encoded.length > 65536) throw new Error('JavaScript result exceeds 64 KiB');
process.stdout.write(encoded);
