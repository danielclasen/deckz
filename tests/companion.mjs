// Load only the pinned Companion wire codec, cache and bitmap rendering path.
// No running Companion, extension registry or private configuration is needed.
import assert from 'node:assert/strict'
import { spawn } from 'node:child_process'
import { createHash } from 'node:crypto'
import { once } from 'node:events'
import { readFileSync } from 'node:fs'
import { stripTypeScriptTypes } from 'node:module'
import { join } from 'node:path'
import { createInterface } from 'node:readline'

function source(file, expected) {
  const input = readFileSync(join(process.argv[2], file), 'utf8')
  assert.equal(createHash('sha256').update(input).digest('hex'), expected, 'Unexpected Companion revision in ' + file)
  return stripTypeScriptTypes(input)
}

const library = 'companion/lib/Service/Satellite/'
const protocol = 'satellite-protocol/lib/'
const constants = source(protocol + 'constants.ts', '6acb3da35d925935040ee0176d2cfd23cb2ce1f8fb6d6b98d7b1702a9097aaa0')
const codec = source(protocol + 'codec.ts', '18b4b4c3be80b6e8942aa1e42a76c2ddb5f45f7e08c2ee84946016156dbab2e2')
const cache = source(library + 'SatelliteBitmapCache.ts', '35634b52cfb43350cb8eb2099abe12aa7bdc831ae16a49802d3f3ad49c7b9f02')
const render = source(library + 'SatelliteRenderUtil.ts', 'd3e43444942ef9d1a993a4f19911dbe34112f959b6ad063b139dbd34b831e0f7')

// Keep the Node builtin import. The only other runtime dependencies are
// supplied here or used exclusively for LED and text styles we don't request.
const code = [constants, codec, cache, render].join('\n').replace(/^import (?!.*node:crypto)[^'"]*from ['"][^'"]+['"].*$/gm, '')
const api = await import('data:text/javascript;base64,' + Buffer.from(code).toString('base64'))
const peer = spawn(process.argv[3], [], { stdio: ['pipe', 'pipe', 'inherit'] })
const exit = once(peer, 'exit')
const stdout = createInterface({ input: peer.stdout })[Symbol.asyncIterator]()
let hits = 0, evictions = 0
async function exchange(line) {
  peer.stdin.write(line)
  const replies = []
  for (;;) {
    const { value, done } = await stdout.next()
    assert(!done, 'deckz rejected a server message')
    if (value.startsWith('. ')) {
      ;[, hits, evictions] = value.split(' ').map(Number)
      return replies
    }
    const { command, body } = api.splitSatelliteCommand(value)
    replies.push({ command, ...api.parseLineParameters(body) })
  }
}

const send = (...args) => exchange(api.formatSatelliteMessage(...args))
try {
  assert.deepEqual(await send('BEGIN', null, null, { ApiVersion: api.API_VERSION }), [])
  const [budget, device] = await send('CAPS', null, null, {
    BITMAP_FORMATS: api.SATELLITE_BITMAP_FORMATS.join(','), BITMAP_CACHE: true,
  })
  assert.equal(budget.command, 'BITMAP-CACHE')
  assert.equal(device.command, 'ADD-DEVICE')
  assert.equal(device.BITMAP_FORMAT, 'webp')
  assert.equal(device.PINCODE_LOCK, 'FULL')
  assert.equal(device.BRIGHTNESS, '1')
  for (const field of ['CONFIG_FIELDS', 'VARIABLES']) {
    assert(JSON.parse(Buffer.from(device[field], 'base64')).length > 0)
  }
  const fields = JSON.parse(Buffer.from(device.CONFIG_FIELDS, 'base64'))
  assert.deepEqual(fields.filter(f => f.id.startsWith('idle')).map(
    f => [f.id, f.type, f.default, f.min, f.max]), [
    ['idleDimAfter', 'number', 120, 0, 86400],
    ['idleDimLevel', 'number', 15, 1, 100],
    ['idleSleepAfter', 'number', 300, 0, 86400],
    ['idleSleepLevel', 'number', 0, 0, 100],
    ['idleWakeOnly', 'checkbox', true, undefined, undefined],
    ['idleFadeMs', 'number', 500, 0, 10000],
  ])
  const queue = []
  const server = {
    bitmapCache: new api.SatelliteBitmapCache(Number(budget.BYTES)),
    sendMessage(...args) { queue.push(api.formatSatelliteMessage(...args)) },
  }
  await send('BITMAP-CACHE', 'OK', null, { BYTES: Number(budget.BYTES) })
  await send('ADD-DEVICE', 'OK', device.DEVICEID, {})
  let costs = 0
  async function draw(k, frames = 1) {
    const image = {
      cacheKey: 'fixture-' + k, cycleRenderCount: frames,
      drawNativeEncoded: () => 'data:image/webp;base64,' + Buffer.from('payload-' + k).toString('base64'),
    }
    await api.sendSatelliteStyleMessage(server, 'KEY-STATE', device.DEVICEID, { KEY: k % 15 },
      image, { bitmap: { w: 72, h: 72 } }, 0, device.BITMAP_FORMAT)
    while (queue.length) {
      for (const response of await exchange(queue.shift())) {
        assert.equal(response.command, 'BITMAP-COST')
        assert(Number(response.BYTES) >= 72 * 72 * 4)
        const evicted = server.bitmapCache.setCost(response.BITMAP_ID, Number(response.BYTES))
        api.sendBitmapEvictions(server, evicted)
        costs++
      }
    }
  }
  for (let k = 0; k < 100; ++k) {
    await draw(k)
    await draw(k)
  }
  assert.equal(hits, 100)
  assert.equal(costs, 100)
  assert.equal(evictions, costs - server.bitmapCache.entryCount)
  await draw(0) // previously evicted
  assert.equal(costs, 101)
  await draw(101, 1000) // upstream leaves oversized animation cycles uncached
  assert.equal(costs, 101)
  await send('BITMAP-EVICT', null, null, { ALL: true })
  assert.equal(evictions, costs)
  peer.stdin.end()
  assert.equal((await exit)[0], 0)
  console.log('Companion API', api.API_VERSION, 'passed with', hits, 'references and', evictions, 'evictions')
} finally {
  if (peer.exitCode === null) peer.kill()
}
