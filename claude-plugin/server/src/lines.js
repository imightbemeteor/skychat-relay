// Line framing for both pipes: UTF-8 JSON, one object per line, "\n" terminated.
export const MAX_LINE = 65536;

// Calls onObject(obj) for each line. A line over MAX_LINE bytes, or one that is not a JSON object (a blank
// line included), calls onBad(reason) once and destroys the socket.
export function attachLines(socket, onObject, onBad) {
  let pending = Buffer.alloc(0);
  let dead = false;
  const fail = (reason) => {
    if (dead) return;
    dead = true;
    pending = Buffer.alloc(0);
    try {
      onBad?.(reason);
    } finally {
      socket.destroy();
    }
  };
  socket.on('data', (chunk) => {
    if (dead) return;
    pending = pending.length ? Buffer.concat([pending, chunk]) : chunk;
    let start = 0;
    for (;;) {
      const nl = pending.indexOf(0x0a, start);
      if (nl < 0) break;
      if (nl - start > MAX_LINE) return fail('too long');
      const text = pending.toString('utf8', start, nl);
      start = nl + 1;
      let obj;
      try {
        obj = JSON.parse(text);
      } catch {
        return fail('not json');
      }
      if (obj === null || typeof obj !== 'object' || Array.isArray(obj)) return fail('not an object');
      onObject(obj);
      if (dead) return;
    }
    pending = pending.subarray(start);
    if (pending.length > MAX_LINE) fail('too long');
  });
}

// One JSON object as exactly one line. False if the socket cannot be written to.
export function sendLine(socket, object) {
  if (!socket || socket.destroyed || !socket.writable) return false;
  socket.write(JSON.stringify(object) + '\n');
  return true;
}
