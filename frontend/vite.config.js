import { defineConfig } from 'vite';
import react from '@vitejs/plugin-react';

// Keep browser requests same-origin while forwarding API calls to the local gateway.
export default defineConfig({
  plugins: [react()],
  server: {
    proxy: {
      '/api': 'http://127.0.0.1:8080',
    },
  },
});
