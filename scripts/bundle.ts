// Builds what people install: the link server and its watcher as two files that need no npm packages,
// with the licences that have to go with them. The results are committed, so --check writes nothing and
// fails if any of them no longer matches the source. Run by `npm run bundle` and `npm run bundle:check`.
import { build } from 'esbuild';
import { existsSync, mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const repo = fileURLToPath(new URL('..', import.meta.url));
const plugin = join(repo, 'claude-plugin');
const server = join(plugin, 'server');

// The MCP SDK pulls in CommonJS packages, which call require, and an ES module has none.
const BANNER =
  "import { createRequire as __createRequire } from 'node:module'; const require = __createRequire(import.meta.url);";
const RULE = '-'.repeat(80);

const read = (path: string): string => readFileSync(path, 'utf8');

// The licence of every package that has bytes in the outputs.
function notices(folders: Set<string>): string {
  const sections = new Map<string, string>();
  for (const folder of folders) {
    const { name, version } = JSON.parse(read(join(server, folder, 'package.json'))) as {
      name: string;
      version: string;
    };
    const license = join(server, folder, 'LICENSE');
    if (!existsSync(license)) throw new Error(`${name} has no LICENSE file: ${license}`);
    sections.set(`${name} ${version}`, read(license).trim());
  }
  const header = `SkyChat Relay: third-party notices

The files in server/dist include the packages below.
`;
  const list = [...sections.keys()].sort().map((key) => `${RULE}\n${key}\n${RULE}\n\n${sections.get(key)}\n`);
  return [header, ...list].join('\n');
}

// Every generated file, by its path, with LF line ends.
async function generate(): Promise<Map<string, string>> {
  const { outputFiles, metafile } = await build({
    absWorkingDir: server,
    entryPoints: ['src/index.ts', 'src/watch.ts'],
    outdir: 'dist',
    bundle: true,
    platform: 'node',
    format: 'esm',
    target: 'node22',
    banner: { js: BANNER },
    legalComments: 'none',
    metafile: true,
    write: false,
  });
  const files = new Map(outputFiles.map((file) => [file.path, file.text]));

  const packages = new Set<string>();
  for (const output of Object.values(metafile.outputs)) {
    for (const [input, { bytesInOutput }] of Object.entries(output.inputs)) {
      const [folder] = input.match(/^(?:.*\/)?node_modules\/(?:@[^/]+\/)?[^/]+/) ?? [];
      if (folder && bytesInOutput > 0) packages.add(folder);
    }
  }
  files.set(join(plugin, 'THIRD-PARTY-NOTICES.txt'), notices(packages));
  // An install has only the plugin's folder, so the mod's own licence goes in it too.
  for (const name of ['LICENSE', 'LICENSE-EXCEPTIONS.md']) files.set(join(plugin, name), read(join(repo, name)));

  return new Map([...files].map(([path, text]) => [path, text.replaceAll('\r', '')]));
}

const files = await generate();
if (process.argv.includes('--check')) {
  // Git may have checked a file out with CRLF line ends.
  const stale = [...files].filter(([path, text]) => !existsSync(path) || read(path).replaceAll('\r', '') !== text);
  for (const [path] of stale) console.log(`out of date: ${path.slice(repo.length).replaceAll('\\', '/')}`);
  if (stale.length > 0) {
    console.log('Run npm run bundle, and commit what it writes.');
    process.exitCode = 1;
  }
} else {
  for (const [path, text] of files) {
    mkdirSync(dirname(path), { recursive: true });
    writeFileSync(path, text);
  }
}
