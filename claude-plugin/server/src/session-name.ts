// The name the game shows for this session: the folder and the title of the Claude Code tab, so that two
// sessions in one folder can be told apart. Claude Code keeps the title in sessions/<its process id>.json in
// its settings folder. That file is not documented, so whatever is wrong with it only means "no title".
import { existsSync, readFileSync } from 'node:fs';
import { homedir } from 'node:os';
import path from 'node:path';

const MAX_BYTES = 60; // the game cuts a longer name (kMaxName in LinkGate.cpp)
const MAX_FOLDER_BYTES = 24; // only when the whole name does not fit
const POLL_MS = 100;

// Claude Code starts this server itself, so the parent process is Claude Code.
export const sessionFile = (): string =>
  path.join(process.env.CLAUDE_CONFIG_DIR || path.join(homedir(), '.claude'), 'sessions', `${process.ppid}.json`);

function shorten(text: string, maxBytes: number): string {
  if (Buffer.byteLength(text) <= maxBytes) return text;
  let out = '';
  for (const char of text) {
    if (Buffer.byteLength(out + char) > maxBytes - 3) break;
    out += char;
  }
  return `${out.trimEnd()}...`;
}

export function displayName(folder: string, title: string | null): string {
  if (!title) return `${folder} (Claude Code)`;
  const full = `${folder} "${title}"`;
  if (Buffer.byteLength(full) <= MAX_BYTES) return full;
  const start = shorten(folder, MAX_FOLDER_BYTES);
  return `${start} "${shorten(title, MAX_BYTES - Buffer.byteLength(start) - 3)}"`;
}

export function readTitle(file: string): string | null {
  try {
    const { name } = JSON.parse(readFileSync(file, 'utf8')) as { name?: unknown };
    return typeof name === 'string' ? name.replace(/\s+/g, ' ').trim() || null : null;
  } catch {
    return null; // missing, or read while it was being written
  }
}

// A new session gets its title a few seconds after its first message, which may be the connect command.
export async function waitForTitle(file: string, ms: number): Promise<string | null> {
  const end = Date.now() + ms;
  for (;;) {
    const title = readTitle(file);
    if (title || !existsSync(file) || Date.now() >= end) return title;
    await new Promise((resolve) => setTimeout(resolve, POLL_MS));
  }
}
