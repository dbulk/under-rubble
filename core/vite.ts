import { spawn } from 'node:child_process';
import { readFile } from 'node:fs/promises';
import { fileURLToPath } from 'node:url';
import type { Plugin } from 'vite';

const here = fileURLToPath(new URL('.', import.meta.url));

function build (): Promise<void> {
  return new Promise((resolve, reject) => {
    const run = spawn(`${here}run`, ['wasm'], { stdio: ['ignore', 'pipe', 'pipe'] });
    let output = '';
    run.stdout.on('data', data => { output += data; });
    run.stderr.on('data', data => { output += data; process.stderr.write(data); });
    run.on('error', reject);
    run.on('close', code => {
      // eslint-disable-next-line no-control-regex
      if (code) reject(new Error(output.replace(/\x1b\[[\d;]*[mK]/g, '')));
      else resolve();
    });
  });
}

/**
 * Makes `import url from 'core.wasm'` build the C++ first. While serving, saving a C++ file builds
 * it again and reloads the page, or shows the compiler's errors over it. A build always has
 * core.wasm in it, even while the game doesn't import it.
 */
export function core (): Plugin {
  let building: Promise<void> | undefined;
  const built = (): Promise<void> => building ??= build().finally(() => { building = undefined; });
  let serving = false;
  return {
    name: 'core',
    configResolved ({ command }) { serving = command === 'serve'; },
    async buildStart () {
      if (serving) return;
      await built();
      // The same file as an import gives, so there's only ever one
      this.emitFile({ type: 'asset', name: 'core.wasm', source: await readFile(`${here}build/wasm/core.wasm`) });
    },
    async resolveId (id) {
      if (id !== 'core.wasm') return;
      await built();
      return `${here}build/wasm/core.wasm?url&no-inline`;
    },
    configureServer (server) {
      const watched = ['src', 'wasm', 'CMakeLists.txt', 'CMakePresets.json'].map(name => here + name);
      server.watcher.add(watched);
      let running = false;
      let again = false;
      server.watcher.on('all', async (_, file) => {
        if (!watched.some(path => file === path || file.startsWith(`${path}/`))) return;
        again = true;
        if (running) return;
        running = true;
        while (again) {
          again = false;
          const start = performance.now();
          try {
            await build();
            server.config.logger.info(`core.wasm built in ${Math.round(performance.now() - start)} ms`, { timestamp: true });
            if (!again) server.ws.send({ type: 'full-reload' });
          } catch (error) {
            const message = (error as Error).message;
            server.config.logger.error(message, { timestamp: true });
            if (!again) server.ws.send({ type: 'error', err: { message, stack: '', plugin: 'core' } });
          }
        }
        running = false;
      });
    }
  };
}
