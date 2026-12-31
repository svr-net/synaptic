// Synaptic - the WebAssembly target of `synaptic build`. See wasm.hpp.
#include "wasm.hpp"

namespace synaptic::wasm {

namespace {

/// The value of a setting written as a number (the checker has accepted it): the
/// arithmetic the engine itself does when it reads `system { }`.
double setting(const ast::Expr& e) {
  using Kind = ast::Expr::Kind;
  switch (e.kind) {
    case Kind::Int: return static_cast<double>(e.integer);
    case Kind::Float: return e.number;
    case Kind::Unary:
      if (e.text == "-" && e.args.size() == 1) return -setting(*e.args[0]);
      break;
    case Kind::Binary: {
      if (e.args.size() != 2) break;
      const double a = setting(*e.args[0]);
      const double b = setting(*e.args[1]);
      if (e.text == "+") return a + b;
      if (e.text == "-") return a - b;
      if (e.text == "*") return a * b;
      if (e.text == "/") return a / b;
      break;
    }
    default: break;
  }
  return 0.0;
}

}  // namespace

std::vector<Diagnostic> refusals(const ast::Program& program) {
  std::vector<Diagnostic> out;
  for (const ast::Item& item : program.items) {
    if (item.kind != ast::Item::Kind::Config || item.config->section != "system") continue;
    for (const ast::KeyValue& kv : item.config->props) {
      if (kv.key != "threads" || !kv.value) continue;
      const bool all = kv.value->kind == ast::Expr::Kind::Ident && kv.value->text == "all";
      const double threads = setting(*kv.value);
      if (!all && !(threads >= 1.0)) continue;
      Diagnostic d;
      d.code = "E0801";
      d.message = "`threads: " + (all ? "all" : std::to_string(static_cast<unsigned>(threads))) +
                  "`: a WebAssembly program has no pool of threads";
      d.span = kv.span;
      d.hint = "with `threads: 0` the actors run on one thread, in the order the seed gives; "
               "a native build (without `--target wasm`) has the pool";
      out.push_back(std::move(d));
    }
  }
  return out;
}

std::string_view compile_options() {
  // -fwasm-exceptions: a run-time error and a `try` inside an expression leave through C++
  //   exceptions; WebAssembly's own are the ones that cost nothing until one is thrown.
  // The two -Wno: clang's remarks on the form of generated code.
  return "-fwasm-exceptions -Wno-unused-value -Wno-parentheses-equality";
}

std::string_view link_options() {
  // -O1: no pass of Emscripten's optimiser over the linked module. Measured on the programs
  //   of bench/: the build takes less than half the time, the module is an eighth larger.
  // NODERAWFS: paths, files and the three standard streams are the machine's, byte for byte.
  // WASM_ASYNC_COMPILATION=0: the module is read and started in one step, from its file.
  // MODULARIZE: the module starts when the loader (the end of program.js) says so.
  // TOTAL_STACK: the stack of a native program's main thread, 8 MiB (native::enter measures it).
  // EXPORTED_RUNTIME_METHODS=ENV: the loader gives the module the process's environment.
  return "-O1 -fwasm-exceptions "
         "-sENVIRONMENT=node -sNODERAWFS=1 -sWASM_ASYNC_COMPILATION=0 "
         "-sMODULARIZE=1 -sEXPORT_NAME=synapticProgram -sEXPORTED_RUNTIME_METHODS=ENV "
         "-sEXIT_RUNTIME=1 -sALLOW_MEMORY_GROWTH=1 -sTOTAL_STACK=8388608";
}

std::string library_link_options(const std::vector<std::string>& exports) {
  // ENVIRONMENT: a page, a worker or Node.js; no NODERAWFS, which only Node.js has: the
  //   library's files are Emscripten's, in memory.
  // --no-entry: nothing starts the module; the first call of an exported function starts
  //   the program (native::ExportCall).
  // WASM_BIGINT: an Int crosses as a BigInt, all 64 bits of it. Emscripten 3 has to be told, a newer one does it by itself and
  // warns of the setting: -Wno-deprecated keeps it quiet, in this step, which links and compiles nothing of the program.
  // EXPORTED_RUNTIME_METHODS=HEAPU8,FS: the loader reads and writes the module's memory and its files.
  // -O2: Emscripten's optimiser over the linked module and its JavaScript. A library is downloaded each time a page
  //   opens it: the module is about a seventh smaller and the JavaScript half, for a longer link.
  std::string names = "_malloc,_free,_synaptic_error,_synaptic_result,_synaptic_close,_synaptic_math_choose";
  for (const std::string& name : exports) names += ",_" + name;
  return "-O2 -fwasm-exceptions -sENVIRONMENT=web,worker,node -sMODULARIZE=1 -sEXPORT_NAME=synapticProgram "
         "-sEXPORTED_FUNCTIONS=" + names + " -sEXPORTED_RUNTIME_METHODS=HEAPU8,FS -sWASM_BIGINT=1 -Wno-deprecated --no-entry "
         "-sALLOW_MEMORY_GROWTH=1 -sTOTAL_STACK=8388608";
}

std::string_view loader() {
  return R"js(
// The loader of a Synaptic program compiled to WebAssembly: `node program.js [arguments]`.
(function () {
  var threads = require('worker_threads');
  var fs = require('fs');
  if (threads.isMainThread) {
    // The program runs on a thread of its own, because only there the stack of the
    // JavaScript engine can be asked for: large enough that calls nested as deep as the
    // module's own 8 MiB stack allows are stopped by the module (an error with its line),
    // not by the engine. The module reads and writes the process's standard streams itself.
    var worker = new threads.Worker(__filename, {
      argv: process.argv.slice(2),
      stdout: true,
      stderr: true,
      resourceLimits: { stackSizeMb: 128 }
    });
    worker.on('error', function (error) {
      fs.writeSync(2, 'error: ' + error + '\n');
      process.exitCode = 1;
    });
    worker.on('exit', function (status) {
      if (!process.exitCode) process.exitCode = status;
    });
    return;
  }
  var program = {
    // The environment the process was started with, as a native program has it, in place of
    // Emscripten's own (USER, LOGNAME, PATH, PWD, HOME, LANG and _ hold made-up values there).
    preRun: function () {
      ['USER', 'LOGNAME', 'PATH', 'PWD', 'HOME', 'LANG', '_'].forEach(function (name) { program.ENV[name] = undefined; });
      Object.keys(process.env).forEach(function (name) { program.ENV[name] = process.env[name]; });
    },
    print: function (text) { fs.writeSync(1, text + '\n'); },
    printErr: function (text) { fs.writeSync(2, text + '\n'); },
    // The end of the program: its exit status, or what stopped it.
    quit: function (status, reason) {
      if (reason instanceof RangeError && /call stack/.test(reason.message)) {
        // The engine's stack ended before the module's: the same error, without the line.
        program._synaptic_stack_used_up();
        status = 1;
      } else if (reason && reason.name !== 'ExitStatus') {
        fs.writeSync(2, 'error: ' + reason + '\n');
        status = status || 1;
      }
      process.exit(status);
    }
  };
  synapticProgram(program);
})();
)js";
}

std::string_view library_loader() {
  return R"js(const inNode = typeof process === 'object' && process.versions && process.versions.node;
const threads = inNode ? require('worker_threads') : null;
const WORKER = 'synaptic ' + MODULE;  // what a worker of this library is called
// Where this file came from: the module lies beside it, and a worker runs it.
const script = typeof document === 'object' && document.currentScript ? document.currentScript.src
  : typeof self === 'object' && self.location ? self.location.href : '';

// The module, compiled once for this thread and the workers it starts. What follows `?` in this file's address goes with the
// module's too, so that a page that names a new version of the one gets the other's.
const beside = (name, options) => options.locateFile ? options.locateFile(name, script.slice(0, script.lastIndexOf('/') + 1))
  : new URL(name + new URL(script).search, script).href;
let compiled = null;
const compile = (options) => options.wasmBinary ? WebAssembly.compile(options.wasmBinary) : compiled = compiled || (async () => {
  if (inNode) return WebAssembly.compile(require('fs').readFileSync(require('path').join(__dirname, MODULE)));
  const response = await fetch(beside(MODULE, options));
  if (!response.ok) throw new Error('cannot fetch the module: ' + response.status);
  return /^application\/wasm/.test(response.headers.get('Content-Type')) ? WebAssembly.compileStreaming(response)
    : WebAssembly.compile(await response.arrayBuffer());
})().catch((error) => { compiled = null; throw error; });

// The browser's WebGPU device, with the shader of the level `gpu (WebGPU)` compiled; null when
// there is none.
function webgpu() {
  if (typeof navigator !== 'object' || !navigator.gpu || typeof WebAssembly.Suspending !== 'function' ||
      typeof WebAssembly.promising !== 'function') {
    return Promise.resolve(null);
  }
  var adapter = null;
  var device = null;
  return navigator.gpu.requestAdapter().then(function (found) {
    adapter = found;
    if (!adapter) return null;
    var limits = adapter.limits;
    return adapter.requestDevice({ requiredLimits: { maxStorageBufferBindingSize: limits.maxStorageBufferBindingSize,
                                                     maxBufferSize: limits.maxBufferSize } });
  }).then(function (found) {
    device = found;
    if (!device) return null;
    var shader = device.createShaderModule({ code: SHADER });
    return device.createComputePipelineAsync({ layout: 'auto', compute: { module: shader, entryPoint: 'main' } });
  }).then(function (pipeline) {
    if (!pipeline) return null;
    var info = adapter.info || {};
    var name = info.description || [info.vendor, info.architecture].filter(Boolean).join(' ') || 'an adapter';
    var gpu = { memory: null };
    // The buffers of each binding, kept from one kernel to the next: each grows to the next
    // power of two that holds what a kernel gives it.
    var buffers = {};
    function buffer(key, bytes, usage) {
      var size = 256;
      while (size < bytes) size *= 2;
      var held = buffers[key];
      if (held && held.size >= size) return held;
      if (held) held.destroy();
      return (buffers[key] = device.createBuffer({ size: size, usage: usage }));
    }
    var put = GPUBufferUsage.STORAGE | GPUBufferUsage.COPY_DST;
    // synaptic_webgpu_device: the adapter's name, in UTF-8, at `at`.
    gpu.name = function (at, capacity) {
      var bytes = new TextEncoder().encode(name).subarray(0, capacity);
      new Uint8Array(gpu.memory.buffer, at >>> 0, bytes.length).set(bytes);
      return bytes.length;
    };
    // synaptic_webgpu_run: the kernel math_webgpu.cpp laid out, in the module's memory; 1 once
    // the `work` doubles the shader wrote are at `out`, 0 when the device refuses it.
    gpu.run = function (code, codeWords, data, dataCount, meta, metaWords, scalars, scalarCount,
                        shape, n, cols, blocks, work, out) {
      code >>>= 0; data >>>= 0; meta >>>= 0; scalars >>>= 0; out >>>= 0; work >>>= 0;
      var limit = device.limits.maxStorageBufferBindingSize;
      var outBytes = work * 8;
      if (dataCount * 8 > limit || outBytes > limit) return Promise.resolve(0);
      try {
        var memory = gpu.memory.buffer;
        var bCode = buffer('code', codeWords * 4, put);
        device.queue.writeBuffer(bCode, 0, memory, code, codeWords * 4);
        var bData = buffer('data', dataCount * 8, put);
        if (dataCount > 0) device.queue.writeBuffer(bData, 0, memory, data, dataCount * 8);
        var bMeta = buffer('meta', metaWords * 4, put);
        if (metaWords > 0) device.queue.writeBuffer(bMeta, 0, memory, meta, metaWords * 4);
        var bScalars = buffer('scalars', scalarCount * 8, put);
        if (scalarCount > 0) device.queue.writeBuffer(bScalars, 0, memory, scalars, scalarCount * 8);
        var bOut = buffer('out', outBytes, GPUBufferUsage.STORAGE | GPUBufferUsage.COPY_SRC);
        var bRead = buffer('read', outBytes, GPUBufferUsage.MAP_READ | GPUBufferUsage.COPY_DST);
        // Dispatches of at most 65,535 groups of 64 invocations, each with its parameters in
        // 256 bytes of its own.
        var per = 65535 * 64;
        var dispatches = Math.ceil(work / per);
        var bParams = buffer('params', dispatches * 256, GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST);
        var params = new Uint32Array(dispatches * 64);
        for (var d = 0; d < dispatches; d++) params.set([shape, codeWords, n, cols, blocks, d * per, work, 0], d * 64);
        device.queue.writeBuffer(bParams, 0, params);
        var encoder = device.createCommandEncoder();
        var pass = encoder.beginComputePass();
        pass.setPipeline(pipeline);
        for (var e = 0; e < dispatches; e++) {
          var bindings = [bCode, bData, bMeta, bScalars, bOut].map(function (b, i) { return { binding: i, resource: { buffer: b } }; });
          bindings.push({ binding: 5, resource: { buffer: bParams, offset: e * 256, size: 32 } });
          pass.setBindGroup(0, device.createBindGroup({ layout: pipeline.getBindGroupLayout(0), entries: bindings }));
          pass.dispatchWorkgroups(Math.ceil(Math.min(per, work - e * per) / 64));
        }
        pass.end();
        encoder.copyBufferToBuffer(bOut, 0, bRead, 0, outBytes);
        device.queue.submit([encoder.finish()]);
        return bRead.mapAsync(GPUMapMode.READ, 0, outBytes).then(function () {
          new Uint8Array(gpu.memory.buffer, out, outBytes).set(new Uint8Array(bRead.getMappedRange(0, outBytes)));
          bRead.unmap();
          return 1;
        }, function () { return 0; });
      } catch (error) {
        return Promise.resolve(0);
      }
    };
    return gpu;
  }).catch(function () { return null; });
}

// The program on this thread: { library, FS }, the object JavaScript gets and Emscripten's files.
async function begin(options, module) {
  const wants = options.math !== undefined && options.math !== null ? String(options.math) : BACKEND;
  const gpu = (wants === 'gpu' || wants === 'qpu') && options.webgpu !== false ? await webgpu() : null;
  const m = await new Promise((resolve, reject) => {
    synapticProgram({
      ...options,
      // With WebGPU the two imports of math_webgpu.cpp are the device's, one of them suspending the module, and the functions
      // that may wait give Promises.
      instantiateWasm(imports, done) {
        if (gpu) {
          imports.env.synaptic_webgpu_device = gpu.name;
          imports.env.synaptic_webgpu_run = new WebAssembly.Suspending(gpu.run);
        }
        WebAssembly.instantiate(module, imports).then((instance) => {
          const exports = { ...instance.exports };
          if (gpu) {
            gpu.memory = exports.memory;
            for (const name of NAMES) exports[name] = WebAssembly.promising(exports[name]);
          }
          done({ exports }, module);
        }).catch(reject);
        return {};
      },
    }).then(resolve, reject);
  });
  const encoder = new TextEncoder(), decoder = new TextDecoder();
  // What crosses: arguments are placed in the module's memory and let go once the call has ended; what a call gave is copied out.
  let held = [];
  const place = (array) => {
    const at = m._malloc(array.byteLength || 1);
    m.HEAPU8.set(new Uint8Array(array.buffer, array.byteOffset, array.byteLength), at);
    held.push(at);
    return [at, array.length];
  };
  const given = (n) => { const at = m._synaptic_result(); return m.HEAPU8.slice(at, at + n); };
  const x = {
    text: (s) => place(encoder.encode(String(s))),
    items: (Kind, values) => place(values instanceof Kind ? values
      : Kind === BigInt64Array || Kind === BigUint64Array ? Kind.from(values, BigInt) : Kind.from(values)),
    string: (n) => decoder.decode(given(n)),
    list: (Kind, n) => new Kind(given(n * Kind.BYTES_PER_ELEMENT).buffer),
  };
  const free = () => { for (const at of held) m._free(at); held = []; };
  const check = () => {
    const at = m._synaptic_error();
    if (at) throw new Error(decoder.decode(m.HEAPU8.slice(at, m.HEAPU8.indexOf(0, at))));
  };
  let last = Promise.resolve();  // with WebGPU each call starts once the one before has ended
  const later = async (call, give, of) => { try { const r = await call(...of); check(); return give(r); } finally { free(); } };
  const invoke = (call, give, of) => {
    if (gpu) return (last = last.catch(() => {}).then(() => later(call, give, of)));
    try { const r = call(...of); check(); return give(r); } finally { free(); }
  };
  if (options.math !== undefined && options.math !== null) {
    const chosen = m._synaptic_math_choose(x.text(options.math + '\0')[0]);
    free();
    if (!chosen) throw new Error('no math backend named `' + options.math + '` is registered');
  }
  const library = { async: gpu !== null, workers: 0, kept: false, files: filesOf(m.FS) };
  for (const [name, [call, give]] of Object.entries(CALLS(m, x))) library[name] = (...of) => invoke(call, give, of);
  return { library, FS: m.FS };
}

// The program's files, which are in memory. A Blob put as a file stays where the browser has it, in a worker: what the program
// reads of it is read then, NEAR bytes at a time, never the whole of it.
const NEAR = 1 << 18;
const byParts = typeof FileReaderSync === 'function';
const bytesOf = (blob) => new Uint8Array(new FileReaderSync().readAsArrayBuffer(blob));
function filesOf(FS) {
  const nodeAt = (path) => { try { return FS.lookupPath(path).node; } catch (error) { return null; } };
  const namesIn = (path) => { try { return FS.readdir(path).filter((name) => name !== '.' && name !== '..'); } catch (error) { return []; } };
  const files = {
    put(path, data) {
      const blob = typeof Blob === 'function' && data instanceof Blob;
      if (blob && !byParts) return data.arrayBuffer().then((bytes) => files.put(path, new Uint8Array(bytes)));
      FS.mkdirTree(path.slice(0, path.lastIndexOf('/')) || '/');
      FS.writeFile(path, blob ? '' : data);
      if (blob) lend(nodeAt(path), data);
    },
    get(path) {
      const node = nodeAt(path);
      return node && FS.isFile(node.mode) ? FS.readFile(path) : null;
    },
    list(path) {
      const node = nodeAt(path);
      if (node && FS.isFile(node.mode)) return [FS.getPath(node)];
      return namesIn(path).flatMap((name) => files.list(path.replace(/\/$/, '') + '/' + name)).sort();
    },
    remove(path) { for (const file of files.list(path)) FS.unlink(file); },
  };
  return files;
}
// The file `node` of Emscripten's files made to hold `blob`, until it is written.
function lend(node, blob) {
  node.contents = blob;
  node.usedBytes = blob.size;
  const ops = node.stream_ops;
  if (ops.lent) return;
  node.stream_ops = {
    ...ops,
    lent: true,
    read(stream, buffer, offset, length, position) {
      const lent = stream.node.contents;
      if (!(lent instanceof Blob)) return ops.read(stream, buffer, offset, length, position);
      const end = Math.min(position + length, lent.size);
      let near = stream.near;
      if (!near || near.of !== lent || position < near.at || end > near.at + near.bytes.length) {
        near = stream.near = { of: lent, at: position, bytes: bytesOf(lent.slice(position, position + Math.max(length, NEAR))) };
      }
      const part = near.bytes.subarray(position - near.at, end - near.at);
      buffer.set(part, offset);
      return part.length;
    },
    write(stream, ...of) {
      if (stream.node.contents instanceof Blob) stream.node.contents = bytesOf(stream.node.contents);
      return ops.write(stream, ...of);
    },
  };
}

// The files beneath `dir` kept in the browser (IndexedDB) from one visit to the next: those kept are put back, and what this
// gives keeps the files written, and lets go those removed, since it was last called.
async function keeping({ library, FS }, dir) {
  const beneath = dir.replace(/\/*$/, '/');
  const from = (path) => IDBKeyRange.bound(path, path + '\uffff');
  const kept = (mode, work) => new Promise((resolve, reject) => {
    // (the language's name until 6.1.1, so that what a page kept then is still there)
    const opening = indexedDB.open('conforma ' + MODULE.replace(/\.wasm$/, ''), 1);
    opening.onupgradeneeded = () => opening.result.createObjectStore('files');
    opening.onerror = () => reject(opening.error);
    opening.onsuccess = () => {
      const steps = opening.result.transaction('files', mode), asked = work(steps.objectStore('files'));
      steps.oncomplete = () => { opening.result.close(); resolve(asked); };
      steps.onabort = () => {
        opening.result.close();
        reject(new Error('the browser did not keep the files: ' + (steps.error ? steps.error.message : 'it gives no reason')));
      };
    };
  });
  const [paths, files] = await kept('readonly', (all) => [all.getAllKeys(from(beneath)), all.getAll(from(beneath))]);
  for (let i = 0; i < paths.result.length; i++) await library.files.put(paths.result[i], files.result[i]);
  const changed = new Set();
  const mark = (path) => {
    const parent = FS.getPath(FS.lookupPath(path, { parent: true }).node);
    const at = parent.replace(/\/$/, '') + '/' + path.slice(path.lastIndexOf('/') + 1);
    if (at.startsWith(beneath)) changed.add(at);
  };
  const watch = (name, of) => {
    const was = FS[name];
    FS[name] = (...given) => { const made = was.apply(FS, given); of(made, ...given).forEach(mark); return made; };
  };
  watch('open', (stream) => stream.flags & 3 ? [stream.path] : []);  // to be written
  watch('write', (n, stream) => [stream.path]);
  watch('unlink', (n, path) => [path]);
  watch('rename', (n, path, to) => [path, to]);
  let owed = [];  // what the browser refused to keep: the next call that writes tries it again
  return async () => {
    if (changed.size === 0) return;
    owed = [...new Set([...owed, ...changed])];
    changed.clear();
    const now = owed.flatMap(library.files.list).map((path) => {
      const node = FS.lookupPath(path).node;
      return [path, node, node.contents instanceof Blob ? node.contents : new Blob([library.files.get(path)])];
    });
    await kept('readwrite', (all) => {
      for (const path of owed) { all.delete(path); all.delete(from(path + '/')); }
      for (const [path, , blob] of now) all.put(blob, path);
    });
    owed = [];
    // What is kept need not stay in memory, once no one has it open.
    if (byParts) for (const [, node, blob] of now) if (!FS.streams.some((stream) => stream && stream.node === node)) lend(node, blob);
  };
}

// The program on this thread for whoever does not wait for it: { kept, call(name, of), end() }, its calls Promises, answered one
// after another, each once the files it wrote are kept.
async function here(options, module) {
  const program = await begin(options, module), { library } = program;
  const keep = options.keep && typeof indexedDB === 'object' ? await keeping(program, options.keep).catch(() => null) : null;
  let last = Promise.resolve();
  const answer = async (name, of) => {
    try { return await (name.startsWith('files.') ? library.files[name.slice(6)] : library[name])(...of); } finally { if (keep) await keep(); }
  };
  return { kept: keep !== null, call: (name, of) => (last = last.catch(() => {}).then(() => answer(name, of))), end() {} };
}

// The same in a worker, which runs this file, or null where none starts: each call a message, [its number, the name, the
// arguments], and each answer one, [the number, what it gave, the error]; what the program prints comes as ['print', a line].
const listen = (port, got, failed) => {
  if (port.on) { port.on('message', got); if (failed) port.on('error', failed); } else { port.onmessage = (event) => got(event.data); port.onerror = failed; }
};
const buffers = (values) => values.filter(ArrayBuffer.isView).map((value) => value.buffer);
async function apart(options, module) {
  let worker, dead = null, n = 0;
  try {
    if (inNode) {
      worker = new threads.Worker(__filename, { workerData: WORKER });
    } else {
      // A worker runs a file of the page's own site; of another, one that loads it. In a worker of the page's this file's address
      // is not known, only that it lies beside the module.
      const file = typeof document === 'object' ? script : beside(MODULE.replace(/\.wasm$/, '.js'), options);
      worker = new Worker(file.startsWith(location.origin + '/') ? file
        : URL.createObjectURL(new Blob(['importScripts(' + JSON.stringify(file) + ')'])), { name: WORKER });
    }
  } catch (error) { return null; }
  const asked = new Map();
  listen(worker, ([id, gave, wrong]) => {
    if (id === 'print' || id === 'printErr') return (options[id] || (id === 'print' ? console.log : console.warn))(gave);
    const { resolve, reject } = asked.get(id);
    asked.delete(id);
    if (inNode && asked.size === 0) worker.unref();  // a worker that waits does not keep Node.js running
    if (wrong === undefined) resolve(gave); else reject(new Error(wrong));
  }, (error) => {
    dead = new Error(error.message || 'the worker did not start');
    for (const { reject } of asked.values()) reject(dead);
    asked.clear();
  });
  const call = (name, of) => new Promise((resolve, reject) => {
    if (dead) return reject(dead);
    // A part of a larger array goes as a copy of the part: a message would take all of what the part lies in.
    const parts = of.map((value) => !ArrayBuffer.isView(value) || value.byteLength === value.buffer.byteLength ? value
      : new (value instanceof Uint8Array ? Uint8Array : value.constructor)(value));
    worker.postMessage([++n, name, parts], buffers(parts.filter((value, i) => value !== of[i])));
    asked.set(n, { resolve, reject });
    if (inNode) worker.ref();
  });
  try {
    const { kept } = await call({ math: options.math, webgpu: options.webgpu, keep: options.keep }, [module]);
    return { apart: true, kept, call, end: () => worker.terminate(), dead: () => dead !== null };
  } catch (error) {
    worker.terminate();
    if (!dead) throw error;
    return null;
  }
}
function serve(port) {
  let program = null;
  listen(port, async ([id, name, of]) => {
    try {
      let gave;
      if (program === null) {
        const say = (kind) => (text) => port.postMessage([kind, text]);
        program = here({ ...name, print: say('print'), printErr: say('printErr') }, of[0]);
        gave = { kept: (await program).kept };
      } else {
        gave = await (await program).call(name, of);
      }
      port.postMessage([id, gave], buffers([gave]));
    } catch (error) {
      port.postMessage([id, null, String(error && error.message || error)]);
    }
  });
}
if (inNode ? threads.workerData === WORKER : typeof importScripts === 'function' && self.name === WORKER) serve(inNode ? threads.parentPort : self);

// The functions of a library whose calls are Promises, each handed to `call`.
const functions = (call) => {
  const library = { async: true, workers: 0, kept: false, files: {} };
  for (const name of ['put', 'get', 'list', 'remove']) library.files[name] = (...of) => call('files.' + name, of);
  for (const name of Object.keys(CALLS())) library[name] = (...of) => call(name, of);
  return library;
};

async function synapticLoad(options = {}) {
  const module = await compile(options);
  if (!options.workers && !options.keep) return (await begin(options, module)).library;
  let most = options.workers || 1;
  if (options.keep && most > 1) throw new Error('`keep` goes with one worker: each of several has files of its own');
  let programs = [], ended = Promise.resolve();
  const more = () => {
    const one = { busy: 0, wrong: null, dead: () => false }, alone = programs.length === 0;
    one.ready = ended.catch(() => {}).then(async () => {  // what a program that ends still keeps is there for the next
      const program = options.workers && await apart(options, module) || (alone ? await here(options, module) : null);
      if (program === null) throw new Error('no worker starts');
      Object.assign(one, program);
      if (options.start) await options.start(functions(one.call));
    });
    one.ready.catch((error) => { one.wrong = error; });
    programs.push(one);
    return one;
  };
  const leave = (one) => { programs = programs.filter((other) => other !== one); };
  const ask = (one, name, of) => one.ready.then(() => one.call(name, of));
  // A call goes to the program that has the fewest waiting; one more is started when each has some.
  const call = async (name, of) => {
    let one = programs.reduce((a, b) => b.busy < a.busy ? b : a, programs[0]);
    if (!one || one.busy > 0 && programs.length < most) one = more();
    one.busy++;
    try {
      return await ask(one, name, of);
    } catch (error) {
      if (!one.wrong) throw error;
      leave(one);  // there is no room for one more: those there are answer
      if (programs.length === 0) throw error;
      most = programs.length;
      return call(name, of);
    } finally {
      one.busy--;
      if (one.dead()) { leave(one); one.end(); }
    }
  };
  const first = more();
  await first.ready;
  const library = functions(call);
  library.kept = first.kept;
  library.workers = first.apart ? most : 0;
  if (most > 1) delete library.files;
  // The end of every program, and of its worker; a call after it starts one again.
  library.close = () => {
    ended = Promise.all(programs.map((one) => ask(one, 'close', []).finally(() => one.end()))).then(() => undefined);
    programs = [];
    return ended;
  };
  return library;
}
)js";
}

}  // namespace synaptic::wasm
