/**
 * Self-check for dirt bike reader ride uploads (moonshot G18): parseRide on the
 * firmware's own golden body, POST /reader/rides behind its Bearer token
 * (OMNI_READER_TOKEN, fail closed), idempotent repeats, bad and oversize bodies,
 * and GET /api/rides behind the page's Basic credential. All values are
 * fabricated. Nothing touches the network.
 *   node --no-warnings test-rides.mjs
 */
import assert from 'node:assert';
import { execFileSync } from 'node:child_process';
import { mkdtempSync, readFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import path from 'node:path';

// Re-exec of ourselves with no OMNI_READER_TOKEN, to prove the upload route fails closed.
const NOTOKEN = process.env.OMNI_TEST_NOTOKEN === '1';

process.env.OMNI_DB_PATH = path.join(mkdtempSync(path.join(tmpdir(), 'omni-')), 'rides.db');
process.env.OMNI_WEB = '1';
process.env.OMNI_UNITS = 'mmol';
process.env.OMNI_HTTP_PORT = NOTOKEN ? '38039' : '38038';
process.env.OMNI_HTTP_HOST = '127.0.0.1';
process.env.OMNI_HTTP_TOKEN = 'test-token';
process.env.OMNI_MYDATA_BASIC = 'mcp:s3cret';
if (NOTOKEN) delete process.env.OMNI_READER_TOKEN;
else process.env.OMNI_READER_TOKEN = 'reader-t0ken';
for (const k of ['GLOOKO_EMAIL', 'GLOOKO_PASSWORD', 'OMNI_GHEALTH_CLIENT_ID', 'OMNI_GHEALTH_CLIENT_SECRET', 'OMNI_GHEALTH_REFRESH_TOKEN'])
  delete process.env[k];

// The exact body the firmware's ridelog_json writes (host_test checks its output against this file).
const FIXTURE = readFileSync(new URL('./firmware/dirtbike-reader/host_test/ride_upload.fixture.json', import.meta.url), 'utf8');
const BODY = JSON.parse(FIXTURE);

await import('./src/http.js');
await new Promise((r) => setTimeout(r, 300));
const base = `http://127.0.0.1:${process.env.OMNI_HTTP_PORT}`;
const READER = { Authorization: 'Bearer reader-t0ken' };
const BASIC = { Authorization: 'Basic ' + Buffer.from('mcp:s3cret').toString('base64') };
const post = (body, h = READER) =>
  fetch(base + '/reader/rides', { method: 'POST', headers: { 'Content-Type': 'application/json', ...h }, body });

if (NOTOKEN) {
  const r = await post(FIXTURE, { Authorization: 'Bearer ' });
  assert.strictEqual(r.status, 503);
  assert.match((await r.json()).error, /no token set/);
  assert.strictEqual((await post(FIXTURE, {})).status, 503);
  console.log('OK: /reader/rides fails closed without OMNI_READER_TOKEN');
  setTimeout(() => process.exit(0), 100);
} else {
  // 1. parseRide on the firmware's golden body: pump clock to ISO, LO flagged, span, link %.
  const { parseRide } = await import('./src/rides.js');
  const ride = parseRide(BODY, new Date('2026-06-01T12:00:00Z'));
  assert.deepStrictEqual(ride, {
    id: '0f1f2f3f4f5f6f7f',
    device: 'a1b2c3d4e5f6',
    fw: 'v1.2-3-gabcx',
    receivedAt: '2026-06-01T12:00:00.000Z',
    start: '2026-06-01T10:00:00.000Z',
    end: '2026-06-01T10:15:00.000Z',
    stats: {
      rideMs: 7200000, linkUpMs: 6900000, longestGapMs: 120000, connects: 2, drops: 1, readings: 4, lowAlerts: 1,
      resets: 0, powerLost: 0, rssiMin: -88, rssiAvg: -71, rssiLast: -70, rssiN: 3, vbatMinMv: 3870, airMinC: -2,
      linkUpPct: 96,
    },
    glucose: [
      { t: '2026-06-01T10:00:00.000Z', mgdl: 112 },
      { t: '2026-06-01T10:05:00.000Z', mgdl: 98 },
      { t: '2026-06-01T10:10:00.000Z', mgdl: 72 },
      { t: '2026-06-01T10:15:00.000Z', mgdl: 39, lo: true },
    ],
    power: [
      { t: '2026-06-01T10:00:00.000Z', mv: 3990, airC: 18 },
      { t: null, mv: 3870, airC: -2 },
    ],
  });
  // A ride with no pump clock at all (the link never came up) still parses, with no span.
  const dark = parseRide({ ...BODY, glucose: [], power: [[0, 3900, 20]], stats: { ...BODY.stats, rideMs: 0, linkUpMs: 0 } });
  assert.deepStrictEqual([dark.start, dark.end, dark.stats.linkUpPct], [null, null, null]);
  const bad = (patch, re) => assert.throws(() => parseRide({ ...BODY, ...patch }), (e) => e.badRide && re.test(e.message));
  bad({ v: 2 }, /^v must be 1/);
  bad({ id: '0F1F2F3F4F5F6F7F' }, /^id /);
  bad({ device: 'a1b2c3d4e5f' }, /^device /);
  bad({ fw: 'v1 "x"' }, /^fw /);
  bad({ stats: { ...BODY.stats, drops: -1 } }, /^stats\.drops /);
  bad({ stats: { ...BODY.stats, rssiMin: 5 } }, /^stats\.rssiMin /);
  bad({ stats: { ...BODY.stats, linkUpMs: 7200001 } }, /longer than the ride/);
  bad({ glucose: [[581162400, 500]] }, /^glucose\[0\]/);
  bad({ glucose: [[0, 100]] }, /^glucose\[0\]/);
  bad({ glucose: Array(1001).fill([581162400, 100]) }, /^glucose must be/);
  bad({ power: [[1, 3900]] }, /^power\[0\]/);
  assert.throws(() => parseRide([]), /JSON object/);
  console.log('OK: parseRide');

  // 2. Auth: no header, the wrong token, the MCP Bearer and the page's Basic are all refused.
  for (const h of [{}, { Authorization: 'Bearer reader-t0keN' }, { Authorization: 'Bearer test-token' }, BASIC]) {
    assert.strictEqual((await post(FIXTURE, h)).status, 401, JSON.stringify(h));
  }
  assert.strictEqual((await fetch(base + '/reader/rides', { headers: READER })).status, 404, 'GET is not a route');

  // 3. Upload, then the same ride again: stored once, and both answers carry the id the
  // firmware looks for before it erases the ride (src/upload.c).
  let r = await post(FIXTURE);
  assert.strictEqual(r.status, 201);
  let text = await r.text();
  assert.ok(text.includes('"id":"0f1f2f3f4f5f6f7f"'), text);
  assert.deepStrictEqual(JSON.parse(text), { id: '0f1f2f3f4f5f6f7f', stored: true });
  r = await post(FIXTURE);
  assert.strictEqual(r.status, 200);
  text = await r.text();
  assert.ok(text.includes('"id":"0f1f2f3f4f5f6f7f"'), text);
  assert.strictEqual(JSON.parse(text).stored, false);
  // A second ride from the same reader.
  assert.strictEqual((await post(JSON.stringify({ ...BODY, id: '00000000000000aa' }))).status, 201);

  // 4. Bad and oversize bodies: refused, nothing stored.
  r = await post(JSON.stringify({ ...BODY, id: 'nope' }));
  assert.strictEqual(r.status, 400);
  assert.match((await r.json()).error, /^id must be/);
  assert.strictEqual((await post('{nope')).status, 400);
  assert.strictEqual((await post(JSON.stringify({ ...BODY, pad: 'x'.repeat(40 * 1024) }))).status, 413);

  // 5. The page's view: Basic only, newest upload first.
  for (const h of [{}, READER]) assert.strictEqual((await fetch(base + '/api/rides', { headers: h })).status, 401);
  r = await fetch(base + '/api/rides', { headers: BASIC });
  assert.strictEqual(r.status, 200);
  const { rides } = await r.json();
  assert.deepStrictEqual(rides.map((x) => x.id), ['00000000000000aa', '0f1f2f3f4f5f6f7f']);
  assert.strictEqual(rides[1].glucose[3].lo, true);
  assert.strictEqual(rides[1].stats.linkUpPct, 96);
  console.log('OK: POST /reader/rides and GET /api/rides');

  execFileSync(process.execPath, ['--no-warnings', import.meta.filename], {
    env: { ...process.env, OMNI_TEST_NOTOKEN: '1' },
    stdio: ['ignore', 'inherit', 'ignore'],
  });
  setTimeout(() => process.exit(0), 100);
}
