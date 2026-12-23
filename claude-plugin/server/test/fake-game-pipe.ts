// A stand-in for the game plugin's pipe server, with the same gate rules the plugin's LinkGate has, and the
// same hello checks: protocol 1 and a string name (else the connection is closed as a bad line), cut to 60.
import net from 'node:net';
import { randomBytes } from 'node:crypto';
import { attachLines, sendLine } from '../src/lines.ts';
import type { GameState, JsonObject } from '../src/protocol.ts';

interface Session {
  socket: net.Socket;
  name: string;
}
interface Request extends Session {
  replaces: string;
}
// A post line as the session sent it; the fake game does not check its fields.
export interface ReceivedPost {
  type: 'post';
  role: string;
  text: string;
  ackId?: number;
  options?: string[];
}
export interface FakeGameOptions {
  path?: string;
  confirm?: boolean;
  pid?: number;
}
export type FakeGame = Awaited<ReturnType<typeof startFakeGame>>;

const MAX_NAME = 60;

export async function startFakeGame({ path: given, confirm = true, pid = 1000 }: FakeGameOptions = {}) {
  const path = given ?? `\\\\.\\pipe\\SkyChat.test.${randomBytes(6).toString('hex')}`;
  const sockets = new Set<net.Socket>();
  const posts: ReceivedPost[] = [];
  let allowed: Session | null = null;
  let pending: Request | null = null;
  let nextId = 1;

  const hello = (socket: net.Socket, state: GameState) =>
    sendLine(socket, { type: 'hello', protocol: 1, state, gamePid: pid });
  const end = (socket: net.Socket) => socket.end();

  function admit(entry: Session): void {
    if (allowed) {
      hello(allowed.socket, 'replaced');
      end(allowed.socket);
    }
    allowed = { socket: entry.socket, name: entry.name };
    hello(entry.socket, 'allowed');
  }

  function onHello(socket: net.Socket, msg: JsonObject): void {
    if (msg.protocol !== 1 || typeof msg.name !== 'string') return void socket.destroy(); // a bad line
    if (allowed?.socket === socket) return; // a second hello from the allowed connection
    if (pending?.socket === socket) return;
    const name = msg.name.slice(0, MAX_NAME);
    if (!confirm) return admit({ socket, name });
    if (pending) {
      hello(pending.socket, 'refused');
      end(pending.socket);
    }
    pending = { socket, name, replaces: allowed ? allowed.name : '' };
    hello(socket, 'waiting');
  }

  function onObject(socket: net.Socket, msg: JsonObject): void {
    if (msg.type === 'hello') onHello(socket, msg);
    else if (msg.type === 'post') {
      if (allowed?.socket === socket) posts.push(msg as unknown as ReceivedPost);
    } else if (msg.type === 'bye') end(socket);
  }

  const server = net.createServer((socket) => {
    sockets.add(socket);
    socket.on('error', () => {});
    socket.on('close', () => {
      sockets.delete(socket);
      if (allowed?.socket === socket) {
        allowed = null;
        if (pending) pending.replaces = ''; // nothing left to take over
      }
      if (pending?.socket === socket) pending = null;
    });
    attachLines(
      socket,
      (o) => onObject(socket, o),
      () => {},
    );
  });
  await new Promise<void>((resolve, reject) => {
    server.once('error', reject);
    server.listen(path, resolve);
  });

  return {
    path,
    posts,
    pending: () => (pending ? { name: pending.name, replaces: pending.replaces } : null),
    allow() {
      if (!pending) return;
      const p = pending;
      pending = null;
      admit(p);
    },
    refuse() {
      if (!pending) return;
      const p = pending;
      pending = null;
      hello(p.socket, 'refused');
      end(p.socket);
    },
    // The player's /disconnect. False when no session is allowed.
    disconnect(): boolean {
      if (!allowed) return false;
      const { socket } = allowed;
      allowed = null;
      if (pending) pending.replaces = '';
      hello(socket, 'disconnected');
      end(socket);
      return true;
    },
    emit(text: string, { choice }: { choice?: boolean } = {}): number {
      const id = nextId++;
      if (allowed)
        sendLine(allowed.socket, {
          type: 'message',
          id,
          text,
          sentAt: Date.now(),
          ...(choice ? { choice: true } : {}),
        });
      return id;
    },
    connections: () => sockets.size,
    crash() {
      for (const s of sockets) s.destroy();
      server.close();
    },
    async close() {
      for (const s of sockets) s.end();
      await new Promise<void>((r) => server.close(() => r()));
    },
  };
}
