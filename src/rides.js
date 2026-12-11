/**
 * rides.js — post-ride logs from the dirt bike reader (moonshot G18).
 *
 * The reader uploads one JSON body per finished ride from its setup mode, over
 * home Wi-Fi (firmware/dirtbike-reader/components/core/ridelog.c writes it;
 * firmware/dirtbike-reader/host_test/ride_upload.fixture.json is the contract
 * both sides test against). This module checks that body field by field and
 * turns it into the stored shape. Pump times arrive as the pump's own clock,
 * seconds since 2008-01-01 00:00 pump-local, and leave as ISO strings written
 * with a Z, the same "pump clock" convention as every other time on the page.
 *
 * Display only: the log describes the link, battery and glucose seen on the
 * bike. Nothing here computes or suggests a treatment.
 */

const PUMP_EPOCH_MS = Date.UTC(2008, 0, 1);
const U32 = 0xffffffff;
const U16 = 0xffff;
// The reader keeps 144 glucose points and 48 power samples per ride; these caps
// leave room for a later firmware without accepting an unbounded body.
const GLUCOSE_MAX = 1000;
const POWER_MAX = 500;
const LO_MGDL = 39; // the reader plots LO at 39 and HI at 401 (view.h RIDE_LO_MGDL / RIDE_HI_MGDL)
const HI_MGDL = 401;

export const RIDE_BODY_MAX_BYTES = 32 * 1024;

export const pumpIso = (t) => (t ? new Date(PUMP_EPOCH_MS + t * 1000).toISOString() : null);

const isInt = (v, lo, hi) => Number.isInteger(v) && v >= lo && v <= hi;

function fail(message) {
  throw Object.assign(new Error(message), { badRide: true });
}

const STAT_COUNTS = { rideMs: U32, linkUpMs: U32, longestGapMs: U32, connects: U16, drops: U16, readings: U16, lowAlerts: U16, resets: 255, powerLost: 255 };
const STAT_OPTIONAL = { rssiMin: [-127, 0], rssiAvg: [-127, 0], rssiLast: [-127, 0], rssiN: [0, U16], vbatMinMv: [0, U16], airMinC: [-100, 127] };

/**
 * Check an uploaded ride body and return the stored shape. Throws an Error with
 * `badRide: true` and a message naming the first bad field.
 */
export function parseRide(body, receivedAt = new Date()) {
  if (!body || typeof body !== 'object' || Array.isArray(body)) fail('body must be a JSON object');
  if (body.v !== 1) fail('v must be 1');
  if (typeof body.id !== 'string' || !/^[0-9a-f]{16}$/.test(body.id)) fail('id must be 16 lowercase hex digits');
  if (typeof body.device !== 'string' || !/^[0-9a-f]{12}$/.test(body.device)) fail('device must be 12 lowercase hex digits');
  if (typeof body.fw !== 'string' || !/^[0-9A-Za-z._+-]{0,32}$/.test(body.fw)) fail('fw must be up to 32 of [0-9A-Za-z._+-]');

  const s = body.stats;
  if (!s || typeof s !== 'object' || Array.isArray(s)) fail('stats must be an object');
  const stats = {};
  for (const [k, max] of Object.entries(STAT_COUNTS)) {
    if (!isInt(s[k], 0, max)) fail(`stats.${k} must be an integer 0 to ${max}`);
    stats[k] = s[k];
  }
  for (const [k, [lo, hi]] of Object.entries(STAT_OPTIONAL)) {
    if (s[k] === undefined) continue;
    if (!isInt(s[k], lo, hi)) fail(`stats.${k} must be an integer ${lo} to ${hi}`);
    stats[k] = s[k];
  }
  if (stats.linkUpMs > stats.rideMs) fail('stats.linkUpMs is longer than the ride');

  if (!Array.isArray(body.glucose) || body.glucose.length > GLUCOSE_MAX) fail(`glucose must be an array of at most ${GLUCOSE_MAX} points`);
  const glucose = body.glucose.map((p, i) => {
    if (!Array.isArray(p) || p.length !== 2 || !isInt(p[0], 1, U32) || !isInt(p[1], LO_MGDL, HI_MGDL)) {
      fail(`glucose[${i}] must be [pump seconds, mg/dL ${LO_MGDL}-${HI_MGDL}]`);
    }
    return { t: pumpIso(p[0]), mgdl: p[1], ...(p[1] === LO_MGDL ? { lo: true } : p[1] === HI_MGDL ? { hi: true } : {}) };
  });

  if (!Array.isArray(body.power) || body.power.length > POWER_MAX) fail(`power must be an array of at most ${POWER_MAX} samples`);
  const power = body.power.map((p, i) => {
    if (!Array.isArray(p) || p.length !== 3 || !isInt(p[0], 0, U32) || !isInt(p[1], 0, U16) || !isInt(p[2], -100, 127)) {
      fail(`power[${i}] must be [pump seconds or 0, mV, air C]`);
    }
    return { t: pumpIso(p[0]), mv: p[1] || null, airC: p[2] };
  });

  // The ride's span on the pump clock, from whatever carries a pump time.
  const times = [...body.glucose.map((p) => p[0]), ...body.power.map((p) => p[0])].filter((t) => t > 0);
  return {
    id: body.id,
    device: body.device,
    fw: body.fw,
    receivedAt: receivedAt.toISOString(),
    start: times.length ? pumpIso(Math.min(...times)) : null,
    end: times.length ? pumpIso(Math.max(...times)) : null,
    stats: { ...stats, linkUpPct: stats.rideMs ? Math.round((stats.linkUpMs * 100) / stats.rideMs) : null },
    glucose,
    power,
  };
}
