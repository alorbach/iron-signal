// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
// Loads a large file over a bad line. Phones cut connections when they change the network or put the browser aside, and
// sometimes a connection just falls silent. A classic script, because js/engine.js needs it right away.
'use strict';

// Returns { stream, isUnpacked }. The stream goes on where it was when the connection breaks, and only fails when the server
// refuses the file. The content behind the address must never change.
//   size            bytes of the file as it lies on the server
//   kept            an answer from the store of the browser, used first
//   keptIsBroken()  it was not complete
//   pause(ms)       waits that long, or without a time until somebody wants another try
//   changed(state)  '' it comes, 'stalled' it is trying again, 'failed' it waits for pause() without a time
//   patience        ms without a single byte until the connection counts as dead
//   pauses          ms before each new try
window.steadyDownload = async function steadyDownload(address, size, { kept, keptIsBroken, pause, changed, patience = 20000, pauses = [500, 1000, 2000, 4000, 8000] }) {
  let at = 0, skip = 0, misses = 0, state = '';
  let isUnpacked = null; // A server may have announced the packing, then the browser has unpacked it already.
  let reader = null, control = null, isKept = false;

  const tell = now => { if (now !== state) changed(state = now); };
  const inTime = work => {
    let timer = 0;
    return Promise.race([work, new Promise((_, failed) => { timer = setTimeout(() => failed(new Error('silence')), patience); })]).finally(() => clearTimeout(timer));
  };
  const refused = text => Object.assign(new Error(`${text} ${address}`), { isFinal: true });

  async function connect() {
    let answer = kept;
    isKept = Boolean(kept);
    kept = null;
    skip = at;
    if (!isKept) {
      control = new AbortController();
      const headers = at && !isUnpacked ? { Range: `bytes=${at}-` } : {}; // Places in an unpacked file mean nothing to the server.
      answer = await inTime(fetch(address, { headers, signal: control.signal }));
      if (!answer.ok) throw answer.status >= 500 || [408, 429].includes(answer.status) ? new Error(answer.status) : refused(answer.status);
      if (answer.status === 206) {
        if (!answer.headers.get('Content-Range')?.startsWith(`bytes ${at}-`)) throw refused('wrong part of');
        skip = 0;
      }
    }
    const unpacked = Boolean(answer.headers.get('Content-Encoding'));
    if (at && unpacked !== isUnpacked) throw refused('other packing of');
    isUnpacked = unpacked;
    reader = answer.body.getReader();
  }

  function drop() {
    reader?.cancel().catch(() => {});
    control?.abort();
    reader = control = null;
  }

  // The next piece, or null at the end.
  async function next() {
    for (;;) {
      try {
        if (!reader) await connect();
        const { done, value } = await inTime(reader.read());
        if (done) {
          if (at < size) throw new Error('not complete');
          return null;
        }
        const part = value.subarray(Math.min(skip, value.length));
        skip -= value.length - part.length;
        if (!part.length) continue;
        at += part.length;
        misses = 0;
        tell('');
        return part;
      } catch (error) {
        drop();
        if (error.isFinal) throw error;
        console.warn('Download:', address, at, error);
        if (isKept) {
          keptIsBroken?.();
          continue;
        }
        const isLast = misses >= pauses.length;
        tell(isLast ? 'failed' : 'stalled');
        await pause(isLast ? undefined : pauses[misses]);
        misses = isLast ? 0 : misses + 1;
        tell('stalled');
      }
    }
  }

  let first = await next(); // Only now is it known whether it is packed.
  return {
    isUnpacked,
    stream: new ReadableStream({
      async pull(out) {
        const part = first || await next();
        first = null;
        if (part) out.enqueue(part);
        else out.close();
      },
      cancel: drop,
    }),
  };
};
