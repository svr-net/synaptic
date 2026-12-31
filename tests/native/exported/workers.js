// Has workers.conforma, a WebAssembly library, do what its loader adds: run in workers, answer
// with Promises, and keep files from one visit to the next. tests/native.sh runs it in Node.js
// (workers.wasm.expected), which keeps no files; the page tests/browser.sh makes runs it in a
// browser (workers.browser.expected), which does. `load` loads the library again with options.
const inNode = typeof window === 'undefined';

async function calls(lib, put, load) {
  const line = (text) => put(text + '\n');
  const about = (its) => 'async ' + its.async + ', workers ' + its.workers + ', kept ' + its.kept;
  const text = (bytes) => bytes === null ? 'nothing' : new TextDecoder().decode(bytes);
  const wrong = async (call) => { try { await call(); return 'nothing went wrong'; } catch (error) { return error.message.trim(); } };

  // As it was loaded: on this thread, each function gives its result.
  line('here: ' + about(lib));
  line('total: ' + lib.total([1, 2, 3]));
  lib.files.put('/in/a.txt', 'one line');
  lib.write_down('/in/b.txt', 'written by the program');
  line('files: ' + lib.files.list('/in').join(' ') + '; ' + lib.part_of('/in/a.txt', 4, 4) + '; ' + text(lib.files.get('/in/b.txt')));
  lib.files.remove('/in/a.txt');
  line('left: ' + lib.files.list('/in').join(' ') + '; ' + text(lib.files.get('/in/a.txt')));

  // In a worker: Promises, answered in the order of the calls; what the program prints is printed here.
  const one = await load({ workers: 1 });
  line('one worker: ' + about(one));
  line('turns: ' + (await Promise.all([one.turn(), one.turn(), one.turn()])).join(' '));
  await one.say('hello');
  line('third: ' + await wrong(() => one.third([1, 2])));
  const bytes = new Uint8Array(1000).fill(1);
  line('a part of a list: ' + await one.total(bytes.subarray(10, 20)) + ', ' + bytes.length + ' as before');
  await one.files.put('/in/c.txt', new Blob(['a Blob']));
  line('files: ' + await one.part_of('/in/c.txt', 2, 4) + '; ' + text(await one.files.get('/in/c.txt')));
  line('a function as an argument: ' + (await wrong(() => one.total(() => 1)) !== 'nothing went wrong') + ', and after it ' + await one.total([1]));
  line('no backend: ' + await wrong(() => load({ workers: 1, math: 'none' })));

  // Several: a program each, begun by `start`; a call goes to the one with the fewest waiting.
  const several = await load({ workers: 2, start: (its) => its.turn() });
  line('several: ' + about(several) + ', files ' + several.files);
  const four = () => Promise.all([several.turn(), several.turn(), several.turn(), several.turn()]);
  line('turns: ' + (await four()).join(' '));
  await several.close();
  line('after close: ' + (await four()).join(' '));
  await several.close();
  line('both: ' + await wrong(() => load({ workers: 2, keep: '/tmp' })));

  // Kept from one visit to the next, in a worker and without one: the second program finds the
  // files of the first, the state of its actor among them.
  const long = 'line of text\n'.repeat(80000);
  for (const workers of [1, 0]) {
    const visit = () => load({ workers, keep: '/tmp/conforma-workers' });
    const at = '/tmp/conforma-workers/of ' + workers + '/';
    let its = await visit();
    line('kept: ' + about(its));
    await its.files.put(at + 'long', long);
    await its.write_down(at + 'note', 'first');
    await its.write_down('/tmp/elsewhere', 'not kept');
    await its.turn();
    await its.close();
    its = await visit();
    line('found: ' + (await its.files.list('/tmp')).join(' '));
    line('read: ' + await its.part_of(at + 'long', 999999, 12) + '; ' + await its.part_of(at + 'note', 0, 9));
    line('turn: ' + await its.turn());
    await its.files.put(at + 'note', 'first');
    await its.add_to(at + 'note', ', then second');
    await its.move_to(at + 'note', at + 'moved');
    await its.files.remove(at + 'long');
    await its.close();
    its = await visit();
    line('found: ' + (await its.files.list('/tmp')).join(' ') + '; ' + text(await its.files.get(at + 'moved')));
    await its.files.remove('/tmp/conforma-workers');
    await its.close();
    its = await visit();
    line('removed: ' + (await its.files.list('/tmp')).length);
    // A call that does not wait for the end of the program before it has what that one kept.
    await its.turn();
    const ended = its.close();
    line('turn after the end: ' + await its.turn());
    await ended;
    await its.close();
    await its.files.remove('/tmp/conforma-workers');
    await its.close();
  }

  // A browser that has no room: the call that wrote fails, the others go on, and the next that writes keeps both files.
  if (!inNode) {
    const its = await load({ keep: '/tmp/conforma-workers' });
    const kept = IDBObjectStore.prototype.put;
    IDBObjectStore.prototype.put = function () { this.transaction.abort(); };
    line('no room: ' + await wrong(() => its.write_down('/tmp/conforma-workers/one', '1')));
    line('read: ' + await its.part_of('/tmp/conforma-workers/one', 0, 1));
    IDBObjectStore.prototype.put = kept;
    await its.write_down('/tmp/conforma-workers/two', '2');
    await its.close();
    line('found: ' + (await its.files.list('/tmp')).join(' '));
    await its.files.remove('/tmp/conforma-workers');
    await its.close();
  }

  // Where no worker starts, the program runs on this thread, and its functions still give Promises.
  if (!inNode) {
    window.Worker = function () { throw new Error('no workers here'); };
    const none = await load({ workers: 4 });
    line('no workers: ' + about(none) + ', turn ' + await none.turn());
  }
}

if (inNode) {
  const conformaLoad = require(process.argv[2]);
  conformaLoad().then((lib) => calls(lib, (text) => process.stdout.write(text), conformaLoad));
}
