// Copies the DOSBox build that docs/public/play/ runs on out of node_modules,
// so that the site serves it itself. Runs before `docs:dev` and `docs:build`.
import { copyFileSync, mkdirSync } from 'node:fs'

const from = new URL('../node_modules/emulators/', import.meta.url)
const to = new URL('../docs/public/play/emulators/', import.meta.url)

mkdirSync(to, { recursive: true })
for (const file of ['emulators.js', 'wdosbox.js', 'wdosbox.wasm', 'wlibzip.js', 'wlibzip.wasm']) {
  copyFileSync(new URL(`dist/${file}`, from), new URL(file, to))
}
copyFileSync(new URL('LICENSE', from), new URL('LICENSE.txt', to))
