// test_flows.js: unit tests for the JavaScript inside the Node-RED function nodes (backend/nodered/flows.json).
// Runs the real code from flows.json with a tiny stand-in for Node-RED (node, context, flow, env), so the
// rules can be checked on any laptop without Docker:   node backend/tests/test_flows.js
// Plain Node.js `assert`, no test framework. Prints "ok" per node, or stops at the first failing check.
const fs = require("fs");
const assert = require("assert");
const path = require("path");
const flowsFile = process.argv[2] || path.join(__dirname, "..", "nodered", "flows.json");
const flows = JSON.parse(fs.readFileSync(flowsFile, "utf8"));
const byId = Object.fromEntries(flows.filter(n => n.type === "function").map(n => [n.id, n]));

const ENV = { FAN_HOT_C: "28.0", FAN_HOT_OFF_C: "27.0", BUSY_FRACTION: "0.8", OFFLINE_ALERT_S: "0.05",
              DASHBOARD_LAB: "sim/sim01" };
function makeStore() { const s = {}; return { get: k => s[k], set: (k, v) => { s[k] = v; } }; }
const flowStore = makeStore();
function instance(id) {
  const code = byId[id].func;
  const ctx = makeStore();
  const sent = [], warns = [];
  const node = { warn: m => warns.push(m), status: () => {}, send: m => sent.push(m) };
  const env = { get: k => ENV[k] };
  const f = new Function("msg", "node", "context", "flow", "global", "env", code);
  return { run: msg => f(JSON.parse(JSON.stringify(msg)), node, ctx, flowStore, makeStore(), env), sent, warns };
}

const v = instance("validate");
const mk = (t, p) => ({ topic: t, payload: typeof p === "string" ? p : JSON.stringify(p) });
let r;
r = v.run(mk("cse464/sim/sim01/occupancy", { count: 3, capacity: 25, status: "available", ts: 1796988051545 }));
assert(r[0] && r[0].kind === "occupancy" && r[0].lab.key === "sim/sim01");
r = v.run(mk("cse464/sim/sim01/occupancy", { status: "occupied", ts: 1796988051545 }));
assert(r[0], "presence-only occupancy accepted");
r = v.run(mk("cse464/sim/sim01/occupancy", { status: "weird" })); assert(!r[0] && r[1].reason.includes("status"));
r = v.run(mk("cse464/sim/sim01/env", "{not json")); assert(r[1].reason === "not JSON");
r = v.run(mk("cse464/sim/sim01/env", { t: 200 })); assert(r[1].reason.includes("range"));
r = v.run(mk("cse464/sim/sim01/env", { t: 24, ts: 1764680123 })); assert(r[1].reason.includes("milliseconds"), "seconds ts rejected");
r = v.run(mk("cse464/sim/sim01/cmd/fan", { fan: "on" })); assert(r === null, "own commands ignored");
r = v.run(mk("cse464/sim/sim01/door/event", { seq: 7, dir: "in", count: 1 })); assert(r[0]);
r = v.run(mk("cse464/sim/sim01/door/event", { seq: 7, dir: "in", count: 1 })); assert(!r[0] && r[1].reason.includes("duplicate"));
r = v.run(mk("cse464/eng2/lab301/door/event", { seq: 7, dir: "in", count: 1 })); assert(r[0], "same seq other lab ok");
console.log("validate: ok");

const ti = instance("to_influx");
r = ti.run({ kind: "occupancy", lab: { building: "sim", lab: "sim01" }, payload: { count: 0, capacity: 25, status: "available", ts: 5 } });
assert.deepStrictEqual(r.payload, [{ status: "available", count: 0, capacity: 25, occupied: 0, time: 5 }, { building: "sim", lab: "sim01" }]);
assert.strictEqual(r.measurement, "occupancy");
r = ti.run({ kind: "occupancy", lab: { building: "sim", lab: "sim01" }, payload: { status: "occupied" } });
assert.deepStrictEqual(r.payload[0], { status: "occupied", occupied: 1 });
r = ti.run({ kind: "actuator/state", lab: { building: "sim", lab: "sim01" }, payload: { fan: true } });
assert.strictEqual(r.measurement, "actuator");
console.log("to_influx: ok");

const vent = instance("ventilation");
const lab = { building: "sim", lab: "sim01", key: "sim/sim01" };
assert.strictEqual(vent.run({ kind: "env", lab, payload: { t: 29 } }), null, "hot but empty: no fan");
r = vent.run({ kind: "occupancy", lab, payload: { count: 21, capacity: 25, status: "almost_full" } });
assert.strictEqual(r.topic, "cse464/sim/sim01/cmd/fan"); assert.strictEqual(JSON.parse(r.payload).fan, "on");
assert.strictEqual(vent.run({ kind: "env", lab, payload: { t: 27.5 } }), null, "hysteresis: stays on at 27.5");
r = vent.run({ kind: "env", lab, payload: { t: 26.9 } }); assert.strictEqual(JSON.parse(r.payload).fan, "off");
r = vent.run({ kind: "env", lab, payload: { t: 30 } }); assert.strictEqual(JSON.parse(r.payload).fan, "on");
r = vent.run({ kind: "occupancy", lab, payload: { count: 20, capacity: 25, status: "almost_full" } });
assert.strictEqual(JSON.parse(r.payload).fan, "off", "20/25 = 80% is not > 80%");
// presence-only sensor
r = vent.run({ kind: "occupancy", lab, payload: { status: "occupied" } }); assert.strictEqual(JSON.parse(r.payload).fan, "on");
r = vent.run({ kind: "occupancy", lab, payload: { status: "vacant" } }); assert.strictEqual(JSON.parse(r.payload).fan, "off");
// manual mode
r = vent.run({ kind: "fan/mode", lab, payload: "on" }); assert.deepStrictEqual(JSON.parse(r.payload), { fan: "on", source: "dashboard" });
assert.strictEqual(vent.run({ kind: "env", lab, payload: { t: 20 } }), null, "rule quiet in manual mode");
assert.strictEqual(vent.run({ kind: "fan/mode", lab, payload: "auto" }), null);
r = vent.run({ kind: "env", lab, payload: { t: 20 } }); assert.strictEqual(JSON.parse(r.payload).fan, "off", "auto takes over");
// A stale fan report (sent by the node before our command reached it) must not cause a second command.
const vent2 = instance("ventilation");
const lab2 = { building: "sim", lab: "sim02", key: "sim/sim02" };
vent2.run({ kind: "env", lab: lab2, payload: { t: 29 } });
r = vent2.run({ kind: "occupancy", lab: lab2, payload: { count: 3, capacity: 3, status: "full" } });
assert.strictEqual(JSON.parse(r.payload).fan, "on");
assert.strictEqual(vent2.run({ kind: "actuator/state", lab: lab2, payload: { fan: false } }), null, "report never sends");
assert.strictEqual(vent2.run({ kind: "env", lab: lab2, payload: { t: 29.1 } }), null, "stale report ignored: no second ON");
console.log("ventilation: ok");

const pick = instance("pick_lab");
r = pick.run({ kind: "occupancy", lab, payload: { count: 3, capacity: 25, status: "available" } });
assert.strictEqual(r[0].payload, "3 / 25"); assert.strictEqual(r[1].payload, "Available");
r = pick.run({ kind: "occupancy", lab, payload: { status: "vacant" } }); assert.strictEqual(r[1].payload, "Vacant");
assert.strictEqual(pick.run({ kind: "env", lab: { key: "eng2/lab301" }, payload: { t: 1 } }), null);
console.log("pick_lab: ok");

const cap = instance("capacity_cmd");
assert.strictEqual(JSON.parse(cap.run({ payload: 30 }).payload).capacity, 30);
assert.strictEqual(cap.run({ payload: 0 }), null);
console.log("capacity_cmd: ok");

// sim01 stays offline (alert expected); lab301 comes back before the delay (no alert).
const off = instance("offline");
off.run({ kind: "node/status", lab, payload: { state: "offline" } });
off.run({ kind: "node/status", lab: { key: "eng2/lab301" }, payload: { state: "offline" } });
off.run({ kind: "node/status", lab: { key: "eng2/lab301" }, payload: { state: "online" } });
setTimeout(() => {
  assert.strictEqual(off.sent.length, 1, "exactly one alert (the lab that stayed offline)");
  assert(off.sent[0].payload.includes("sim/sim01"));
  console.log("offline: ok");
}, 150);
