import assert from 'node:assert/strict';
import { mkdir, mkdtemp, readFile, readdir, rename, rm, writeFile } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { after, test } from 'node:test';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { build } from 'vite';
import { loadCore } from '../../src/core.ts';

const configFile = fileURLToPath(new URL('../../vite.config.ts', import.meta.url));
const folder = await mkdtemp(join(tmpdir(), 'under-rubble-'));
after(() => rm(folder, { recursive: true }));

const wasmIn = async (where: string) => (await readdir(where, { recursive: true })).filter(name => name.endsWith('.wasm'));

test('the game is built with one core.wasm', async () => {
  const outDir = join(folder, 'game');
  await build({ configFile, logLevel: 'error', build: { outDir } });
  const found = await wasmIn(outDir);
  assert.equal(found.length, 1);
  const { start } = await loadCore(await readFile(join(outDir, found[0])));
  assert.equal(start(1n).now(), 0);
});

test('a script that imports core.wasm finds it from whatever folder it is put in', async () => {
  const input = join(folder, 'entry.js');
  await writeFile(input, 'import url from \'core.wasm\'; globalThis.coreUrl = url;');
  const outDir = join(folder, 'script');
  await build({ configFile, logLevel: 'error', build: { outDir, rolldownOptions: { input } } });
  assert.equal((await wasmIn(outDir)).length, 1);

  const site = join(folder, 'site', 'some', 'games');
  await mkdir(site, { recursive: true });
  const moved = join(site, 'dig');
  await rename(outDir, moved);
  await import(pathToFileURL(join(moved, 'under-rubble.js')).href);
  const { coreUrl } = globalThis as unknown as { coreUrl: string };
  assert.ok(coreUrl.startsWith(pathToFileURL(site).href), coreUrl);
  const { start } = await loadCore(await readFile(new URL(coreUrl)));
  assert.equal(start(1n).now(), 0);
});
