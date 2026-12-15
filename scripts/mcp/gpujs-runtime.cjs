// Bounded GPU.js bridge for the shared MCP. It exposes registered numerical
// kernels only; callers cannot submit JavaScript or shader source.
const fs = require('fs');
const path = require('path');

function loadGpu() {
  const root = process.env.GPUJS_ROOT || 'C:\\Users\\canna\\node_modules\\gpu.js';
  return require(path.join(root, 'dist', 'index.js'));
}

function finiteArray(value, name, max = 262144) {
  if (!Array.isArray(value) || value.length > max || value.some(v => !Number.isFinite(Number(v))))
    throw new Error(`${name} must be a finite numeric array of length <= ${max}`);
  return value.map(Number);
}

function run(request) {
  const started = Date.now();
  const kernelName = request.kernel;
  const input = request.inputs || {};
  if (!['gravity_activate', 'distance3', 'vector_add', 'mse_gradient', 'sgd_step'].includes(kernelName))
    throw new Error('unsupported GPU.js kernel');

  const GPU = loadGpu();
  const requested = request.backend || 'auto';
  const mode = requested === 'cpu' ? 'cpu' : requested === 'webgl2' ? 'webgl2' : undefined;
  let gpu;
  let actualBackend = 'gpujs_cpu';
  try {
    gpu = mode ? new GPU({ mode }) : new GPU();
    actualBackend = requested === 'webgl2' ? 'gpujs_webgl2' : requested === 'auto' ? 'gpujs_auto' : 'gpujs_cpu';
  } catch (_) {
    gpu = new GPU({ mode: 'cpu' });
  }

  let result;
  if (kernelName === 'mse_gradient') {
    const predictions = finiteArray(input.predictions, 'predictions');
    const targets = finiteArray(input.targets, 'targets', predictions.length);
    if (predictions.length !== targets.length) throw new Error('mse_gradient inputs must have equal length');
    const scale = Number(input.scale ?? (2 / predictions.length));
    if (!Number.isFinite(scale)) throw new Error('mse_gradient scale must be finite');
    const kernel = gpu.createKernel(function(p, t, s) { return s * (p[this.thread.x] - t[this.thread.x]); }).setOutput([predictions.length]);
    result = Array.from(kernel(predictions, targets, scale));
  } else if (kernelName === 'sgd_step') {
    const parameters = finiteArray(input.parameters, 'parameters');
    const gradients = finiteArray(input.gradients, 'gradients', parameters.length);
    const learningRate = Number(input.learning_rate);
    const clip = Number(input.clip_norm ?? 1.0);
    if (parameters.length !== gradients.length || !(learningRate > 0) || !(clip > 0)) throw new Error('sgd_step requires equal parameters/gradients and positive learning_rate/clip_norm');
    const kernel = gpu.createKernel(function(p, g, lr, limit) { const value = g[this.thread.x]; const bounded = value > limit ? limit : (value < -limit ? -limit : value); return p[this.thread.x] - lr * bounded; }).setOutput([parameters.length]);
    result = Array.from(kernel(parameters, gradients, learningRate, clip));
  } else if (kernelName === 'distance3') {
    const vectors = finiteArray(input.vectors, 'vectors');
    const center = finiteArray(input.center, 'center', 3);
    if (center.length !== 3 || vectors.length % 3 !== 0) throw new Error('distance3 requires [x,y,z] vectors and a 3-element center');
    const count = vectors.length / 3;
    const kernel = gpu.createKernel(function(v, c) {
      const dx = v[this.thread.x * 3] - c[0];
      const dy = v[this.thread.x * 3 + 1] - c[1];
      const dz = v[this.thread.x * 3 + 2] - c[2];
      return Math.sqrt(dx * dx + dy * dy + dz * dz);
    }).setOutput([count]);
    result = Array.from(kernel(vectors, center));
  } else if (kernelName === 'vector_add') {
    const left = finiteArray(input.left, 'left');
    const right = finiteArray(input.right, 'right', left.length);
    if (left.length !== right.length) throw new Error('vector_add inputs must have equal length');
    const kernel = gpu.createKernel(function(a, b) { return a[this.thread.x] + b[this.thread.x]; }).setOutput([left.length]);
    result = Array.from(kernel(left, right));
  } else {
    const vectors = finiteArray(input.vectors, 'vectors');
    const center = finiteArray(input.center, 'center', 3);
    const weights = finiteArray(input.weights, 'weights');
    const bandwidth = Number(input.bandwidth);
    if (center.length !== 3 || vectors.length % 3 !== 0 || weights.length !== vectors.length / 3 || !(bandwidth > 0))
      throw new Error('gravity_activate requires vectors, center[3], weights, and positive bandwidth');
    const count = weights.length;
    const kernel = gpu.createKernel(function(v, c, w, sigma) {
      const dx = v[this.thread.x * 3] - c[0];
      const dy = v[this.thread.x * 3 + 1] - c[1];
      const dz = v[this.thread.x * 3 + 2] - c[2];
      const r2 = dx * dx + dy * dy + dz * dz;
      return w[this.thread.x] * Math.exp(-r2 / (2.0 * sigma * sigma));
    }).setOutput([count]);
    result = Array.from(kernel(vectors, center, weights, bandwidth));
  }
  gpu.destroy();
  return { schema: 'kuhul.gpujs.compute.v1', status: 'ok', requested_backend: requested, backend: actualBackend, kernel: kernelName, precision: 'float32', elapsed_ms: Date.now() - started, result, authority: kernelName === 'mse_gradient' || kernelName === 'sgd_step' ? 'training_candidate_only' : 'registered_kernel_only', promoted: false, committed: false };
}

let input = '';
process.stdin.setEncoding('utf8');
process.stdin.on('data', chunk => input += chunk);
process.stdin.on('end', () => {
  try { process.stdout.write(JSON.stringify(run(JSON.parse(input)))); }
  catch (error) { process.stdout.write(JSON.stringify({ status: 'error', error: String(error.message || error) })); process.exitCode = 1; }
});
