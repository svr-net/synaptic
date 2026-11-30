// The little of WASI (preview1) the engine asks of its host in a browser: no files (the store's files are seeded into
// its memory), no environment, a clock, and stdout/stderr to the console. Anything else is answered "bad descriptor".
export function wasiImports(getMemory) {
  const EBADF = 8, ENOSYS = 52;
  const view = () => new DataView(getMemory().buffer);
  const dec = new TextDecoder();
  const pending = { 1: '', 2: '' };
  return {
    environ_sizes_get: (count, size) => { view().setUint32(count, 0, true); view().setUint32(size, 0, true); return 0; },
    environ_get: () => 0,
    clock_time_get: (_id, _precision, out) => {
      const ns = BigInt(Math.round((performance.timeOrigin + performance.now()) * 1e6));
      view().setBigUint64(out, ns, true);
      return 0;
    },
    fd_write: (fd, iovs, n, written) => {
      const v = view(), mem = new Uint8Array(getMemory().buffer);
      let total = 0, text = '';
      for (let i = 0; i < n; i++) {
        const p = v.getUint32(iovs + 8 * i, true), len = v.getUint32(iovs + 8 * i + 4, true);
        text += dec.decode(mem.subarray(p, p + len));
        total += len;
      }
      v.setUint32(written, total, true);
      if (fd === 1 || fd === 2) {
        const lines = (pending[fd] + text).split('\n');
        pending[fd] = lines.pop();
        for (const l of lines) (fd === 2 ? console.warn : console.log)('[engine] ' + l);
        return 0;
      }
      return EBADF;
    },
    fd_fdstat_get: (fd, out) => {
      if (fd > 2) return EBADF;
      const v = view();
      v.setUint8(out, 2);              // a character device
      v.setUint16(out + 2, 0, true);
      v.setBigUint64(out + 8, 0xffffffffn, true);
      v.setBigUint64(out + 16, 0xffffffffn, true);
      return 0;
    },
    fd_fdstat_set_flags: () => ENOSYS,
    fd_prestat_get: () => EBADF,       // nothing preopened: the engine opens no file
    fd_prestat_dir_name: () => EBADF,
    fd_close: () => 0,
    fd_read: () => EBADF,
    fd_seek: () => EBADF,
    path_open: () => EBADF,
    proc_exit: (code) => { throw new Error('the engine exited (' + code + ')'); },
  };
}
