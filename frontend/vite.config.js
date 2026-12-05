import fs from 'fs'
import { defineConfig } from 'vite'
import react from '@vitejs/plugin-react'

const hasLocalCert = fs.existsSync('./localhost+2-key.pem') && fs.existsSync('./localhost+2.pem')

export default defineConfig({
  plugins: [react()],
  server: {
    ...(hasLocalCert
      ? {
          https: {
            key: fs.readFileSync('./localhost+2-key.pem'),
            cert: fs.readFileSync('./localhost+2.pem'),
          },
        }
      : {}),
    host: true,
    proxy: {
      '/api': {
        target: 'http://127.0.0.1:8000',
        changeOrigin: true,
        rewrite: (path) => path.replace(/^\/api/, ''),
      },
    },
  },
})