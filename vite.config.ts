import { defineConfig } from 'vite';
import { core } from './core/vite.ts';

export default defineConfig({
  root: './src',
  base: './',
  plugins: [core()],
  build: {
    outDir: '../dist',
    emptyOutDir: true,
    rolldownOptions: {
      output: {
        entryFileNames: 'under-rubble.js'
      }
    }
  }
});
