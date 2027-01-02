// Runs SKIP.EXE in DOSBox (the js-dos build, in a web worker) and connects it
// to the page: picture, sound, keys, touch and the high score file.
'use strict'

const $ = (id) => document.getElementById(id)
const stage = $('stage'), start = $('start'), label = $('start-label')
const SCORES = 'skipstone.hi'

// 26,000 cycles are close to a fast 386. The game holds 70 frames per second with them.
// Esc on the title ends the program, and the loop starts it again.
const CONF = `
[dosbox]
machine=svga_s3
memsize=16
[cpu]
core=auto
cputype=auto
cycles=fixed 26000
[mixer]
rate=44100
[sblaster]
sbtype=sb16
oplmode=auto
[autoexec]
@echo off
mount c .
c:
RUN.BAT
`
const RUN = '@echo off\r\n:again\r\nSKIP\r\ngoto again\r\n'

let ci = null // the running machine
let audio = null, gain = null, port = null
let muted = false

// ---- Picture -------------------------------------------------------------
// The newest frame is drawn at whole multiples of its pixels, 4 across and 6
// down for 320x200, and the browser scales that to 4:3. Pixels stay sharp and even.
const screen = $('screen'), view = screen.getContext('2d', { alpha: false })
const small = document.createElement('canvas'), smallView = small.getContext('2d')
let image = null, fresh = false

function setSize(width, height) {
  if (!width || !height) return
  small.width = width
  small.height = height
  image = smallView.createImageData(width, height)
  image.data.fill(255)
}

function takeFrame(rgb, rgba) {
  if (!image) return
  const to = image.data
  if (rgba) {
    if (rgba.length !== to.length) return
    for (let i = 0; i < to.length; i += 4) {
      to[i] = rgba[i]; to[i + 1] = rgba[i + 1]; to[i + 2] = rgba[i + 2]
    }
  } else {
    if (rgb.length !== to.length / 4 * 3) return
    for (let i = 0, k = 0; i < to.length; i += 4, k += 3) {
      to[i] = rgb[k]; to[i + 1] = rgb[k + 1]; to[i + 2] = rgb[k + 2]
    }
  }
  fresh = true
}

function draw() {
  requestAnimationFrame(draw)
  // DOS text while the game loads is not shown
  if (!fresh || small.width !== 320) return
  fresh = false
  smallView.putImageData(image, 0, 0)
  view.imageSmoothingEnabled = false
  view.drawImage(small, 0, 0, screen.width, screen.height)
  if (!start.hidden) {
    start.hidden = true
    if (document.activeElement === start || document.activeElement === document.body) start.blur()
  }
}

// ---- Sound ---------------------------------------------------------------
// A short queue between the machine and the sound card. Their clocks differ a
// little, so the queue is read very slightly faster or slower to stay half full.
const WORKLET = `
registerProcessor('queue', class extends AudioWorkletProcessor {
  constructor() {
    super()
    this.ring = new Float32Array(32768)
    this.write = 0; this.read = 0; this.playing = false; this.level = 0; this.last = 0
    this.port.onmessage = ({ data }) => {
      for (const s of data) this.ring[this.write++ & 32767] = s
      if (this.write - this.read > 13230) this.read = this.write - 3528
    }
  }
  process(_, [[out, ...rest]]) {
    const step0 = 44100 / sampleRate
    let have = this.write - this.read
    if (!this.playing && have >= 3528) { this.playing = true; this.level = have }
    this.level += (have - this.level) * 0.01
    const step = step0 * (1 + Math.max(-0.004, Math.min(0.004, (this.level - 3528) / 3528 * 0.01)))
    for (let i = 0; i < out.length; i++) {
      if (this.playing && this.write - this.read < 2) this.playing = false
      if (this.playing) {
        const at = Math.floor(this.read), part = this.read - at
        const a = this.ring[at & 32767], b = this.ring[(at + 1) & 32767]
        this.last = a + (b - a) * part
        this.read += step
      } else this.last *= 0.995
      out[i] = this.last
    }
    for (const c of rest) c.set(out)
    return true
  }
})`

// Called from the click on Play, because browsers only allow sound after one.
function openSound() {
  const Context = window.AudioContext || window.webkitAudioContext
  if (!Context) return
  audio = new Context({ latencyHint: 'interactive' })
  gain = audio.createGain()
  gain.connect(audio.destination)
  applyMute()
  audio.resume()
  const url = URL.createObjectURL(new Blob([WORKLET], { type: 'text/javascript' }))
  audio.audioWorklet.addModule(url).then(() => {
    const node = new AudioWorkletNode(audio, 'queue', { numberOfInputs: 0, outputChannelCount: [2] })
    node.connect(gain)
    port = node.port
  }).catch((e) => console.warn('No sound:', e))
}

function applyMute() {
  if (gain) gain.gain.value = muted ? 0 : 1
  $('mute').textContent = muted ? 'Unmute' : 'Mute'
  $('mute').setAttribute('aria-pressed', muted)
}

// ---- Keys ----------------------------------------------------------------
const NAMED = { ArrowRight: 262, ArrowLeft: 263, ArrowDown: 264, ArrowUp: 265, Enter: 257, Escape: 256, ' ': 32, Control: 341 }
const held = new Map() // physical key or touch button -> DOS key

function dosKey(key) {
  if (NAMED[key]) return NAMED[key]
  return /^[a-z0-9]$/i.test(key) ? key.toUpperCase().charCodeAt(0) : 0
}

function press(id, code) {
  if (!ci || held.get(id) === code) return
  release(id)
  if (![...held.values()].includes(code)) ci.sendKeyEvent(code, true)
  held.set(id, code)
}

function release(id) {
  const code = held.get(id)
  if (code === undefined) return
  held.delete(id)
  if (ci && ![...held.values()].includes(code)) ci.sendKeyEvent(code, false)
}

const releaseAll = () => [...held.keys()].forEach(release)

addEventListener('keydown', (e) => {
  if (!ci || !start.hidden || e.metaKey || e.altKey) return
  // The page's own buttons and links keep Enter and Space
  if (/^(BUTTON|A)$/.test(e.target.tagName) && (e.key === 'Enter' || e.key === ' ')) return
  const code = dosKey(e.key)
  if (!code || (e.ctrlKey && e.key !== 'Control' && !NAMED[e.key] && !/^[zxc]$/i.test(e.key))) return
  e.preventDefault()
  if (!e.repeat) press(e.code || e.key, code)
})
addEventListener('keyup', (e) => release(e.code || e.key))
addEventListener('blur', releaseAll)

// ---- Touch ---------------------------------------------------------------
if (matchMedia('(pointer: coarse)').matches) document.body.classList.add('touched')

const pad = $('pad'), knob = pad.firstElementChild
function steer(e) {
  const box = pad.getBoundingClientRect(), r = box.width / 2
  let x = (e.clientX - box.left) / r - 1, y = (e.clientY - box.top) / r - 1
  const far = Math.hypot(x, y)
  if (far > 1) { x /= far; y /= far }
  knob.style.transform = `translate(${x * r * 0.6}px, ${y * r * 0.6}px)`
  const set = (id, on, code) => on ? press(id, code) : release(id)
  set('pad-l', x < -0.3, 263); set('pad-r', x > 0.3, 262)
  set('pad-u', y < -0.3, 265); set('pad-d', y > 0.3, 264)
}
pad.addEventListener('pointerdown', (e) => { pad.setPointerCapture(e.pointerId); steer(e) })
pad.addEventListener('pointermove', (e) => { if (pad.hasPointerCapture(e.pointerId)) steer(e) })
pad.addEventListener('lostpointercapture', () => {
  knob.style.transform = ''
  for (const id of ['pad-l', 'pad-r', 'pad-u', 'pad-d']) release(id)
})
for (const b of document.querySelectorAll('#buttons b')) {
  b.addEventListener('pointerdown', (e) => {
    b.setPointerCapture(e.pointerId); b.classList.add('on'); press('touch-' + b.dataset.key, dosKey(b.dataset.key))
  })
  b.addEventListener('lostpointercapture', () => { b.classList.remove('on'); release('touch-' + b.dataset.key) })
}
stage.addEventListener('contextmenu', (e) => e.preventDefault())

// ---- High scores ---------------------------------------------------------
// The game writes SKIP.HI after a good run. It is copied to the browser's storage
// and put back on the next visit. The file is the same as on a real PC.
function savedScores() {
  try {
    const text = localStorage.getItem(SCORES)
    return text ? Uint8Array.from(atob(text), (c) => c.charCodeAt(0)) : null
  } catch { return null }
}

async function saveScores() {
  if (!ci || document.hidden) return
  try {
    // Reading a file that does not exist breaks the emulator's file calls, so look first
    const inside = (node) => node.name === 'SKIP.HI' || (node.nodes || []).some(inside)
    if (!inside(await ci.fsTree())) return
    const file = await ci.fsReadFile('SKIP.HI')
    if (file && file.length) localStorage.setItem(SCORES, btoa(String.fromCharCode(...file)))
  } catch (e) { console.warn('High scores not saved:', e) }
}

// ---- Start ---------------------------------------------------------------
async function download(url) {
  const answer = await fetch(url)
  if (!answer.ok) throw new Error(`${url}: ${answer.status}`)
  return new Uint8Array(await answer.arrayBuffer())
}

start.addEventListener('click', async () => {
  start.disabled = true
  label.textContent = 'Loading…'
  if (!audio) openSound()
  try {
    emulators.pathPrefix = new URL('emulators/', location.href).href
    const files = [
      { dosboxConf: CONF, jsdosConf: { version: '8' } },
      { path: 'SKIP.EXE', contents: await download('skip.exe') },
      { path: 'RUN.BAT', contents: new TextEncoder().encode(RUN) }
    ]
    const scores = savedScores()
    if (scores) files.push({ path: 'SKIP.HI', contents: scores })
    const machine = await emulators.dosboxWorker(files)
    setSize(machine.width(), machine.height())
    machine.events().onFrameSize(setSize)
    machine.events().onFrame(takeFrame)
    machine.events().onSoundPush((samples) => { if (port && audio.state === 'running') port.postMessage(samples) })
    ci = machine
    if (document.hidden) ci.pause()
    setInterval(saveScores, 3000)
  } catch (e) {
    console.error(e)
    label.textContent = 'It did not start. Try again'
    start.disabled = false
  }
})
requestAnimationFrame(draw)

document.addEventListener('visibilitychange', () => {
  if (!ci) return
  releaseAll()
  if (document.hidden) { ci.pause(); audio?.suspend() } else { ci.resume(); audio?.resume() }
})

$('mute').addEventListener('click', (e) => { muted = !muted; applyMute(); e.currentTarget.blur() })
if (!stage.requestFullscreen) $('full').hidden = true
$('full').addEventListener('click', async (e) => {
  e.currentTarget.blur()
  try {
    await stage.requestFullscreen()
    // Where the browser allows it, Esc goes to the game and a long press leaves full screen
    await navigator.keyboard?.lock?.(['Escape'])
  } catch { /* stays in the page */ }
})
