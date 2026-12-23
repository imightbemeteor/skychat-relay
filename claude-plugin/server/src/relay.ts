// Relay decisions for the game pipe: connection state, statuses shown in the game, the held-message
// queue and the delivery rules. No I/O of its own: the pipe is opened through the injected openGame,
// and time comes from now() and tick().
import type { GameConnection } from './gamepipe.ts';
import type { OpenGame } from './owner.ts';
import {
  codeOf,
  isGameState,
  messageOf,
  type AssistantPost,
  type GameState,
  type JsonObject,
  type MessageEvent,
  type ToGame,
  type WatchEvent,
  type WriteEvent,
} from './protocol.ts';

// 'opening' is before the game's hello.
export type RelayState = 'none' | 'searching' | 'opening' | GameState | 'closed';
export type ConnectState = RelayState | 'not-the-game';
export type ReplyResult = { ok: true } | { ok: false; error: string };
export type Relay = ReturnType<typeof createRelay>;

const NO_REPLY_MS = 5 * 60_000;
const NOT_LISTENING_MS = 10_000;
const SEARCH_MS = 60_000;
const HELLO_MS = 10_000;
const MAX_REPLY_BYTES = 8000; // the window cuts a longer entry off (kMaxEntryBytes in ChatModel.h)
const STATE_EVENTS = new Set<WatchEvent['event']>([
  'waiting',
  'allowed',
  'refused',
  'replaced',
  'disconnected',
  'game-closed',
  'game-not-found',
  'not-the-game',
]);

const REPLY_ERRORS: Record<Exclude<RelayState, 'allowed'>, string> = {
  none: 'not connected',
  opening: 'not connected',
  searching: 'not connected',
  waiting: 'waiting for Allow in the game',
  refused: 'refused in the game',
  replaced: 'replaced by another session',
  disconnected: 'disconnected by the player in the game',
  closed: 'the game is not running',
};

export function createRelay({ now, openGame, name }: { now: () => number; openGame: OpenGame; name: string }) {
  let state: RelayState = 'none';
  let conn: GameConnection | null = null; // the current pipe
  let shownName = name; // the name in the current pipe's hello, which the game shows
  let token = 0; // identifies the current pipe, so a late line or close from an old one is ignored
  let connecting: Promise<{ state: ConnectState }> | null = null; // the promise connect() returned, until it settles or disconnect() abandons it
  let opening: ReturnType<typeof attempt> | null = null; // the attempt behind it
  let firstHello: ((state: RelayState) => void) | null = null; // resolves connect() with the state of the game's first hello
  let searchSince: number | null = null;
  let openedAt: number | null = null; // when the pipe opened, until the game's first hello
  let highestId = 0;
  let workingSince: number | null = null;
  let watcher: WriteEvent | null = null;
  let watcherOnce = false; // the watcher takes one event, then is detached
  let noWatcherSince: number | null = null;
  let queue: WatchEvent[] = [];

  // For after an await that may have changed it, which the compiler does not see.
  const currentState = (): RelayState => state;

  function status(): string {
    if (state !== 'allowed') return 'ready';
    if (watcher === null && noWatcherSince !== null && now() - noWatcherSince >= NOT_LISTENING_MS) {
      return 'session is not listening';
    }
    if (workingSince !== null) {
      return now() - workingSince >= NO_REPLY_MS ? 'no reply yet; check Claude Code' : 'Claude is working';
    }
    return 'ready';
  }

  // True only if the line was handed to the pipe.
  function post(object: ToGame): boolean {
    try {
      return conn?.send(object) === true;
    } catch {
      return false;
    }
  }

  function startWork(event: WatchEvent): void {
    if (event.event === 'message') workingSince = now();
  }

  // A watcher whose write throws is gone: forget it, so the event stays queued for the next one.
  function watcherFailed(write: WriteEvent): void {
    if (watcher !== write) return;
    watcher = null;
    if (state === 'allowed') noWatcherSince = now();
  }

  function detachWatcher(write: WriteEvent): void {
    if (watcher !== write) return;
    watcher = null;
    if (state === 'allowed') noWatcherSince = now();
  }

  // Hands one event to the watcher. False if its write threw: the caller keeps the event.
  function deliver(write: WriteEvent, event: WatchEvent): boolean {
    startWork(event);
    try {
      write(event);
    } catch {
      watcherFailed(write);
      return false;
    }
    if (watcherOnce) detachWatcher(write);
    return true;
  }

  function emit(event: WatchEvent): void {
    if (watcher && deliver(watcher, event)) return;
    if (STATE_EVENTS.has(event.event)) queue = queue.filter((held) => !STATE_EVENTS.has(held.event));
    queue.push(event);
  }

  function drop(): void {
    token += 1; // late lines and the close of this pipe are ignored from here on
    const old = conn;
    conn = null;
    try {
      old?.close();
    } catch {
      /* already gone */
    }
  }

  function setState(next: GameState): void {
    if (next === state) return;
    state = next;
    if (next === 'allowed') noWatcherSince = watcher ? null : now();
    if (next === 'disconnected') queue = queue.filter((held) => held.event !== 'message'); // as in disconnect()
    emit({ event: next });
    if (next === 'allowed') post({ type: 'post', role: 'status', text: status() }); // the window shows it at once
    if (next === 'refused' || next === 'replaced' || next === 'disconnected') {
      workingSince = null;
      drop();
    }
  }

  function onLine(mine: number, line: JsonObject): void {
    if (mine !== token) return;
    if (line.type === 'hello') {
      if (!isGameState(line.state)) return;
      openedAt = null;
      setState(line.state);
      if (firstHello) {
        firstHello(state);
        firstHello = null;
      }
    } else if (line.type === 'message') {
      const { id, text } = line;
      if (typeof id !== 'number' || !Number.isInteger(id) || typeof text !== 'string' || id <= highestId) return;
      highestId = id;
      const event: MessageEvent = { event: 'message', id, text };
      if (line.choice === true) event.choice = true;
      emit(event); // handed over now if a watcher is attached, which starts "Claude is working"
      if (state === 'allowed') post({ type: 'post', role: 'status', text: status(), ackId: id });
    }
  }

  function end(mine: number): void {
    if (mine !== token) return;
    drop();
    openedAt = null;
    state = 'closed';
    workingSince = null;
    if (firstHello) {
      firstHello(state);
      firstHello = null;
    }
    emit({ event: 'game-closed' });
  }

  // Settles once the pipe is open and our hello is sent, or could not be. Its `hello` is the state, or a
  // promise of it while the game has not answered; wrapped, so awaiting the attempt does not await that.
  async function attempt(): Promise<{ hello: ConnectState | Promise<ConnectState> }> {
    const mine = ++token;
    let opened: GameConnection;
    try {
      opened = await openGame({
        onLine: (line) => {
          try {
            onLine(mine, line);
          } catch {
            /* never throw into the socket */
          }
        },
        onClose: () => {
          try {
            end(mine);
          } catch {
            /* never throw into the socket */
          }
        },
      });
    } catch (e) {
      if (mine !== token) return { hello: state };
      if (codeOf(e) === 'NOT_THE_GAME') {
        // the pipe is not Skyrim's: say so once and do not try again
        state = 'none';
        searchSince = null;
        emit({ event: 'not-the-game', text: messageOf(e) });
        return { hello: 'not-the-game' };
      }
      if (codeOf(e) !== 'GAME_NOT_FOUND') emit({ event: 'error', text: messageOf(e) });
      state = 'searching';
      return { hello: state };
    }
    if (mine !== token) {
      try {
        opened.close();
      } catch {
        /* ignore */
      }
      return { hello: state };
    }
    conn = opened;
    searchSince = null;
    openedAt = now();
    highestId = 0;
    workingSince = null;
    state = 'opening'; // the game's hello sets the state, and emits its event
    const hello = new Promise<ConnectState>((resolve) => {
      firstHello = resolve;
    });
    shownName = name;
    if (!post({ type: 'hello', protocol: 1, name })) {
      end(mine);
      return { hello: state };
    }
    return { hello };
  }

  // Resolves { state }: 'waiting' | 'allowed' | 'searching' (game not found, retrying), 'not-the-game', or 'refused' |
  // 'replaced' | 'closed' when the game's first answer says so, the pipe breaks first, or disconnect() intervenes.
  // A non-empty `nextName` is the name for this and later hellos.
  function connect(nextName?: string): Promise<{ state: ConnectState }> {
    if (nextName) name = nextName;
    if (connecting) return connecting;
    if (conn) return Promise.resolve({ state });
    if (state !== 'searching') {
      searchSince = now();
      queue = queue.filter((held) => !STATE_EVENTS.has(held.event)); // news of the last connection would end the new watcher
    }
    opening = attempt();
    const mine = opening
      .then(async ({ hello }) => ({ state: await hello }))
      .finally(() => {
        if (connecting === mine) connecting = null;
      });
    connecting = mine;
    return mine;
  }

  function disconnect(): void {
    if (conn) post({ type: 'bye' });
    drop();
    connecting = null; // a connect from here on starts its own attempt
    openedAt = null;
    state = 'none';
    searchSince = null;
    workingSince = null;
    queue = queue.filter((held) => held.event !== 'message');
    if (firstHello) {
      firstHello('closed');
      firstHello = null;
    }
  }

  function reply(text: string, { done = true, options }: { done?: boolean; options?: string[] } = {}): ReplyResult {
    if (state !== 'allowed') return { ok: false, error: REPLY_ERRORS[state] };
    const bytes = Buffer.byteLength(text);
    if (bytes > MAX_REPLY_BYTES) {
      return {
        ok: false,
        error: `the reply is too long (${bytes} bytes; the window shows up to ${MAX_REPLY_BYTES}). Send it as several replies, with done set to false on all but the last`,
      };
    }
    const object: AssistantPost = { type: 'post', role: 'assistant', text };
    if (options !== undefined) object.options = options;
    if (!post(object)) return { ok: false, error: REPLY_ERRORS.closed };
    workingSince = done ? null : now();
    post({ type: 'post', role: 'status', text: status() }); // the working line goes with the reply, not at the next tick
    return { ok: true };
  }

  async function tick(): Promise<void> {
    if (state === 'opening' && openedAt !== null && now() - openedAt >= HELLO_MS) end(token); // no hello: treat as a lost pipe
    if (state === 'allowed') post({ type: 'post', role: 'status', text: status() });
    if (state === 'searching' && searchSince !== null && !connecting) {
      if (now() - searchSince >= SEARCH_MS) {
        state = 'none';
        searchSince = null;
        emit({ event: 'game-not-found' });
      } else {
        const connected = connect();
        await opening;
        if (currentState() !== 'opening') await connected; // not for the hello: the next ticks time that out
      }
    }
  }

  // A once watcher gets exactly one event, the first held one or the next new one, and is then
  // detached here, so everything else stays held for the next watcher.
  function attachWatcher(write: WriteEvent, { once = false }: { once?: boolean } = {}): () => void {
    watcher = write;
    watcherOnce = once;
    noWatcherSince = null;
    while (watcher === write) {
      const event = queue.shift();
      if (!event) break;
      if (!deliver(write, event)) {
        queue.unshift(event);
        break;
      }
    }
    return () => detachWatcher(write);
  }

  // The name the game shows for this session, or will show once a pipe is open.
  const gameName = (): string => (conn ? shownName : name);

  return { connect, disconnect, reply, tick, attachWatcher, status, gameName };
}
