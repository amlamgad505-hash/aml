import { defineConfig } from 'vite';
import react from '@vitejs/plugin-react';

// The client lives in client/; the production bundle is served by
// server/server.js, which also proxies /api to the C++ core.
export default defineConfig({
  root: 'client',
  plugins: [react()],
  build: {
    outDir: 'dist',
    emptyOutDir: true,
    sourcemap: false,
  },
  server: {
    port: 5173,
    proxy: {
      '/api': {
        target: 'http://127.0.0.1:8081',
        changeOrigin: true,
      },
    },
  },
});
