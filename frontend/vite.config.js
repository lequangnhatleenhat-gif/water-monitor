import { defineConfig } from 'vite'
import react from '@vitejs/plugin-react'
import { readFileSync, writeFileSync, readdirSync } from 'node:fs'
import { resolve, dirname } from 'node:path'
import { fileURLToPath } from 'node:url'
import { createHash } from 'node:crypto'

function offlineShell() {
  return {
    name: 'water-monitor-offline-shell',
    apply: 'build',
    closeBundle() {
      const base = dirname(fileURLToPath(import.meta.url))
      const out = resolve(base, '../src/main/resources/static')
      const files = readdirSync(out, { recursive: true })
        .map(file => file.replaceAll('\\', '/'))
        .filter(file => /\.(html|js|css|json|svg)$/.test(file) && file !== 'sw.js').sort()
      const hash = createHash('sha256')
      for (const file of files) hash.update(readFileSync(resolve(out, file)))
      const template = readFileSync(resolve(base, 'public/sw.js'), 'utf8')
      writeFileSync(resolve(out, 'sw.js'), template
        .replace('__BUILD_VERSION__', hash.digest('hex').slice(0, 16))
        .replace('/* __PRECACHE_FILES__ */ []', JSON.stringify(files.map(file => '/' + file))))
    }
  }
}

export default defineConfig({
  plugins: [react(), offlineShell()],
  build: {
    outDir: '../src/main/resources/static',
    emptyOutDir: true
  },
  server: {
    proxy: {
      '/api': 'http://localhost:8080'
    }
  }
})
