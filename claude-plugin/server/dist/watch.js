import { createRequire as __createRequire } from 'node:module'; const require = __createRequire(import.meta.url);

// src/watch.ts
import net from "node:net";

// src/lines.ts
var MAX_LINE = 65536;
function attachLines(socket, onObject, onBad) {
  let pending = Buffer.alloc(0);
  let dead = false;
  const fail2 = (reason) => {
    if (dead) return;
    dead = true;
    pending = Buffer.alloc(0);
    try {
      onBad?.(reason);
    } finally {
      socket.destroy();
    }
  };
  socket.on("data", (chunk) => {
    if (dead) return;
    pending = pending.length ? Buffer.concat([pending, chunk]) : chunk;
    let start = 0;
    for (; ; ) {
      const nl = pending.indexOf(10, start);
      if (nl < 0) break;
      if (nl - start > MAX_LINE) return fail2("too long");
      const text = pending.toString("utf8", start, nl);
      start = nl + 1;
      let obj;
      try {
        obj = JSON.parse(text);
      } catch {
        return fail2("not json");
      }
      if (obj === null || typeof obj !== "object" || Array.isArray(obj)) return fail2("not an object");
      onObject(obj);
      if (dead) return;
    }
    pending = pending.subarray(start);
    if (pending.length > MAX_LINE) fail2("too long");
  });
}
function sendLine(socket, object) {
  if (socket.destroyed || !socket.writable) return false;
  socket.write(JSON.stringify(object) + "\n");
  return true;
}

// src/watch.ts
var TERMINAL = /* @__PURE__ */ new Set([
  "game-closed",
  "refused",
  "replaced",
  "disconnected",
  "game-not-found",
  "not-the-game"
]);
var args = process.argv.slice(2);
var once = args[0] === "--once" ? (args.shift(), true) : false;
var [pipe, token] = args;
var PREFIX = "\\\\.\\pipe\\";
var finished = false;
function finish(code, socket) {
  if (finished) return;
  finished = true;
  process.exitCode = code;
  socket?.destroy();
}
var print = (event) => process.stdout.write(JSON.stringify(event) + "\n");
var fail = (text, socket) => {
  if (finished) return;
  print({ event: "error", text });
  finish(1, socket);
};
if (!pipe || !token) {
  fail("usage: node watch.ts [--once] <attach pipe name> <token>");
} else {
  const socket = net.connect(pipe.startsWith(PREFIX) ? pipe : PREFIX + pipe);
  socket.on("error", (e) => fail(`cannot reach the link server: ${e.message}`, socket));
  socket.on("connect", () => {
    sendLine(socket, once ? { token, once: true } : { token });
    attachLines(
      socket,
      (obj) => {
        if (finished) return;
        if (obj.bye === true) return finish(0, socket);
        print(obj);
        if (once || TERMINAL.has(obj.event)) finish(0, socket);
      },
      () => fail("the link server sent bad data", socket)
    );
  });
  socket.on("close", () => fail("the link server closed the connection", socket));
}
