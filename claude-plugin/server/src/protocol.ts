// The shapes of everything that crosses a pipe. What arrives is only known to be a JSON object
// (lines.ts), so a reader checks each field it uses; these types are for what this side sends.
export type JsonObject = Record<string, unknown>;

const GAME_STATES = ['waiting', 'allowed', 'refused', 'replaced'] as const;
// The state in the game's hello line.
export type GameState = (typeof GAME_STATES)[number];

export function isGameState(value: unknown): value is GameState {
  return (GAME_STATES as readonly unknown[]).includes(value);
}

export interface AssistantPost {
  type: 'post';
  role: 'assistant';
  text: string;
  options?: string[];
}
export interface StatusPost {
  type: 'post';
  role: 'status';
  text: string;
  ackId?: number;
}
// A line this server sends to the game (LinkProtocol.h has the plugin's side).
export type ToGame = { type: 'hello'; protocol: 1; name: string } | AssistantPost | StatusPost | { type: 'bye' };

export interface MessageEvent {
  event: 'message';
  id: number;
  text: string;
  choice?: true;
}
// A line the watcher prints for the session.
export type WatchEvent =
  | { event: GameState }
  | MessageEvent
  | { event: 'game-closed'; how: 'closing' | 'lost' }
  | { event: 'game-not-found' }
  | { event: 'not-the-game'; text: string }
  | { event: 'error'; text: string };

// Hands one event to a watcher; throws when the watcher is gone.
export type WriteEvent = (event: WatchEvent) => void;

// The `code` of a Node or Windows error, or undefined.
export function codeOf(error: unknown): unknown {
  return (error as { code?: unknown } | null | undefined)?.code;
}

export function messageOf(error: unknown): string {
  return error instanceof Error ? error.message : String(error);
}
