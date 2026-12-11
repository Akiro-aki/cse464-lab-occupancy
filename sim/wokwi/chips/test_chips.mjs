// Host-side tests for the Wokwi custom chips: `node sim/wokwi/chips/test_chips.mjs`
// (or `python sim/wokwi/wokwi_tool.py test-chips`).
//
// Loads each compiled .chip.wasm with a fake Wokwi runtime, then drives it with the same I2C
// transactions the real driver sends (Adafruit BME280). The BME280 readings are decoded
// with the Adafruit library's own integer formulas, so a pass means the real library will read back
// the slider values. This is NOT a test of Wokwi itself; that still has to be checked in the simulator.
import { readFileSync } from "node:fs";
import { fileURLToPath } from "node:url";
import { dirname, join } from "node:path";

const DIR = dirname(fileURLToPath(import.meta.url));
let failures = 0;
function check(label, ok, detail = "") {
  console.log(`  ${ok ? "PASS" : "FAIL"}  ${label}${detail ? "  (" + detail + ")" : ""}`);
  if (!ok) failures++;
}

// ---------- fake Wokwi runtime ----------
async function loadChip(name, attrOverrides = {}) {
  const memory = new WebAssembly.Memory({ initial: 32 });
  const str = (ptr) => {
    const bytes = new Uint8Array(memory.buffer);
    let end = ptr;
    while (bytes[end]) end++;
    return new TextDecoder().decode(bytes.subarray(ptr, end));
  };
  const u32 = (ptr) => new DataView(memory.buffer).getUint32(ptr, true);
  const sim = { attrs: [], attrByName: {}, pins: [], i2c: null, timers: [], dac: {} };

  const env = {
    memory,
    pinInit: (namePtr, mode) => { sim.pins.push({ name: str(namePtr), mode }); return sim.pins.length - 1; },
    pinRead: (pin) => (sim.pins[pin].mode === 2 ? 1 : 0),  // INPUT_PULLUP reads HIGH when unconnected
    pinWrite: () => {}, pinMode: () => {}, pinWatch: () => false, pinWatchStop: () => {},
    pinADCRead: () => 0,
    pinDACWrite: (pin, volts) => { sim.dac[sim.pins[pin].name] = volts; },
    attrInit: (namePtr, def) => newAttr(str(namePtr), def),
    attrInitFloat: (namePtr, def) => newAttr(str(namePtr), def),
    attrRead: (h) => sim.attrs[h].value >>> 0,
    attrReadFloat: (h) => sim.attrs[h].value,
    i2cInit: (cfg) => {
      sim.i2c = { user: u32(cfg), address: u32(cfg + 4), connect: u32(cfg + 16), read: u32(cfg + 20),
                  write: u32(cfg + 24), disconnect: u32(cfg + 28) };
      return 1;
    },
    timerInit: (cfg) => { sim.timers.push({ user: u32(cfg), callback: u32(cfg + 4), running: false, micros: 0 }); return sim.timers.length - 1; },
    timerStart: (t, micros, repeat) => { Object.assign(sim.timers[t], { running: true, micros, repeat }); },
    timerStop: (t) => { sim.timers[t].running = false; },
  };
  function newAttr(name, def) {
    const value = name in attrOverrides ? attrOverrides[name] : def;
    sim.attrs.push({ name, value });
    sim.attrByName[name] = sim.attrs.length - 1;
    return sim.attrs.length - 1;
  }

  const bytes = readFileSync(join(DIR, `${name}.chip.wasm`));
  const { instance } = await WebAssembly.instantiate(bytes, { env });
  const table = instance.exports.__indirect_function_table;
  check(`${name}: exports chipInit + function table`, !!instance.exports.chipInit && !!table);
  instance.exports.chipInit();

  const call = (idx, ...args) => table.get(idx)(...args);
  const bus = {
    // Mirrors Wire: start (write or read), bytes, stop. Returns false on NACK.
    write(bytesOut) {
      if (!call(sim.i2c.connect, sim.i2c.user, sim.i2c.address, 0)) return false;
      for (const b of bytesOut) call(sim.i2c.write, sim.i2c.user, b);
      call(sim.i2c.disconnect, sim.i2c.user);
      return true;
    },
    read(n) {
      if (!call(sim.i2c.connect, sim.i2c.user, sim.i2c.address, 1)) return null;
      const out = [];
      for (let i = 0; i < n; i++) out.push(call(sim.i2c.read, sim.i2c.user));
      call(sim.i2c.disconnect, sim.i2c.user);
      return out;
    },
  };
  const fireTimer = (t = 0) => call(sim.timers[t].callback, sim.timers[t].user);
  const setAttr = (name, value) => { sim.attrs[sim.attrByName[name]].value = value; };
  return { sim, bus, fireTimer, setAttr };
}

// ---------- BME280, decoded with Adafruit's integer code ----------
async function testBme280() {
  console.log("BME280");
  const { sim, bus, setAttr } = await loadChip("bme280");
  const rd = (reg, n) => { bus.write([reg]); return bus.read(n); };
  const u16le = (reg) => { const b = rd(reg, 2); return b[0] | (b[1] << 8); };
  const s16le = (reg) => { const v = u16le(reg); return v > 32767 ? v - 65536 : v; };
  const s8 = (v) => (v > 127 ? v - 256 : v);
  const idiv = (a, b) => Math.trunc(a / b);

  check("answers at 0x76", sim.i2c.address === 0x76);
  check("chip ID 0x60", rd(0xd0, 1)[0] === 0x60);

  // readCoefficients(), as in Adafruit_BME280.cpp
  const c = {
    T1: u16le(0x88), T2: s16le(0x8a), T3: s16le(0x8c),
    P1: u16le(0x8e), P2: s16le(0x90), P3: s16le(0x92), P4: s16le(0x94), P5: s16le(0x96),
    P6: s16le(0x98), P7: s16le(0x9a), P8: s16le(0x9c), P9: s16le(0x9e),
    H1: rd(0xa1, 1)[0], H2: s16le(0xe1), H3: rd(0xe3, 1)[0],
    H4: (s8(rd(0xe4, 1)[0]) << 4) | (rd(0xe5, 1)[0] & 0xf),
    H5: (s8(rd(0xe6, 1)[0]) << 4) | (rd(0xe5, 1)[0] >> 4),
    H6: s8(rd(0xe7, 1)[0]),
  };
  check("calibration coefficients round-trip", c.T1 === 27504 && c.P9 === 6000 && c.H4 === 313 && c.H5 === 50 && c.H6 === 30,
        JSON.stringify(c));

  function readAll() {
    bus.write([0xf2, 0x01]);                         // humidity x1
    bus.write([0xf4, (1 << 5) | (1 << 2) | 0x01]);   // temp x1, pressure x1, forced mode
    const busy = rd(0xf3, 1)[0] & 0x08;
    const d = rd(0xf7, 8);
    const adcP = ((d[0] << 16) | (d[1] << 8) | d[2]) >> 4;
    const adcT = ((d[3] << 16) | (d[4] << 8) | d[5]) >> 4;
    const adcH = (d[6] << 8) | d[7];

    let v1 = idiv((idiv(adcT, 8) - c.T1 * 2) * c.T2, 2048);
    let v2 = idiv(idiv((idiv(adcT, 16) - c.T1) ** 2, 4096) * c.T3, 16384);
    const tFine = v1 + v2;
    const T = idiv(tFine * 5 + 128, 256) / 100;

    let p1 = BigInt(tFine) - 128000n;
    let p2 = p1 * p1 * BigInt(c.P6);
    p2 = p2 + p1 * BigInt(c.P5) * 131072n;
    p2 = p2 + BigInt(c.P4) * 34359738368n;
    p1 = (p1 * p1 * BigInt(c.P3)) / 256n + p1 * BigInt(c.P2) * 4096n;
    p1 = ((140737488355328n + p1) * BigInt(c.P1)) / 8589934592n;
    let p4 = 1048576n - BigInt(adcP);
    p4 = ((p4 * 2147483648n - p2) * 3125n) / p1;
    p1 = (BigInt(c.P9) * (p4 / 8192n) * (p4 / 8192n)) / 33554432n;
    p2 = (BigInt(c.P8) * p4) / 524288n;
    p4 = (p4 + p1 + p2) / 256n + BigInt(c.P7) * 16n;
    const P = Number(p4) / 256 / 100;  // hPa

    let h1 = tFine - 76800;
    let h2 = adcH * 16384, h3 = c.H4 * 1048576, h4 = c.H5 * h1;
    let h5 = idiv(h2 - h3 - h4 + 16384, 32768);
    h2 = idiv(h1 * c.H6, 1024);
    h3 = idiv(h1 * c.H3, 2048);
    h4 = idiv(h2 * (h3 + 32768), 1024) + 2097152;
    h2 = idiv(h4 * c.H2 + 8192, 16384);
    h3 = h5 * h2;
    h4 = idiv(idiv(h3, 32768) * idiv(h3, 32768), 128);
    h5 = h3 - idiv(h4 * c.H1, 16);
    h5 = Math.min(Math.max(h5, 0), 419430400);
    const H = Math.trunc(h5 / 4096) / 1024;
    return { T, P, H, busy, mode: rd(0xf4, 1)[0] & 3 };
  }

  for (const [t, rh, p] of [[24, 45, 1009], [-10, 90, 950], [35.5, 20, 1030.5], [28.2, 60, 1012.8]]) {
    setAttr("temperature", t); setAttr("humidity", rh); setAttr("pressure", p);
    const r = readAll();
    const ok = Math.abs(r.T - t) <= 0.02 && Math.abs(r.P - p) <= 0.05 && Math.abs(r.H - rh) <= 0.1;
    check(`sliders T=${t} RH=${rh} P=${p} read back`, ok, `T=${r.T.toFixed(2)} RH=${r.H.toFixed(2)} P=${r.P.toFixed(2)}`);
  }
  const r = readAll();
  check("forced mode returns to sleep, never busy", r.mode === 0 && r.busy === 0);
}

// ---------- MQ-135: output voltage vs the firmware's own formula ----------
async function testMq135() {
  console.log("MQ-135");
  const { sim, fireTimer, setAttr } = await loadChip("mq135");
  const A = 116.6020682, B = -2.769034857, RL = 1.0, R0 = 20.0;
  for (const ppm of [420, 800, 1000, 2000, 4000]) {
    setAttr("ppm", ppm);
    fireTimer();
    const vPin = sim.dac.AOUT;
    // Forward direction exactly like AirQuality.cpp + the mq135 sketch:
    const vAo = vPin * 1.5;
    const rs = RL * (5.0 - vAo) / vAo;
    const back = A * Math.pow(rs / R0, B);
    check(`ppm ${ppm} -> pin ${(vPin * 1000).toFixed(0)} mV -> firmware reads ${back.toFixed(1)}`, Math.abs(back - ppm) / ppm < 0.001);
  }
  check("timer re-reads slider every 100 ms", sim.timers[0].running && sim.timers[0].micros === 100000);
}

await testBme280();
await testMq135();
console.log(failures ? `\n${failures} check(s) FAILED` : "\nall chip checks passed");
process.exit(failures ? 1 : 0);
