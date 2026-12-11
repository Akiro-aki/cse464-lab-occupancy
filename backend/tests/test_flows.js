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
// Adjustable rule: temperature only (busy_pct 0) with a 25 °C threshold.
const vent3 = instance("ventilation");
const lab3 = { building: "sim", lab: "sim03", key: "sim/sim03" };
assert.strictEqual(vent3.run({ kind: "env", lab: lab3, payload: { t: 26 } }), null, "default rule: 26 °C is not hot");
r = vent3.run({ kind: "fan/rule", lab: lab3, payload: { on_c: 25, busy_pct: 0 } });
assert.strictEqual(JSON.parse(r.payload).fan, "on", "new rule applies at once: 26 > 25, nobody needed");
assert.strictEqual(vent3.run({ kind: "env", lab: lab3, payload: { t: 24.5 } }), null, "hysteresis: off only below 24");
r = vent3.run({ kind: "env", lab: lab3, payload: { t: 23.9 } }); assert.strictEqual(JSON.parse(r.payload).fan, "off");
// A custom occupancy percentage: on above 28 °C when more than 50% full.
vent3.run({ kind: "fan/rule", lab: lab3, payload: { on_c: 28, busy_pct: 50 } });
vent3.run({ kind: "env", lab: lab3, payload: { t: 29 } });
assert.strictEqual(vent3.run({ kind: "occupancy", lab: lab3, payload: { count: 12, capacity: 25, status: "available" } }),
                   null, "12/25 = 48% is not over 50%");
r = vent3.run({ kind: "occupancy", lab: lab3, payload: { count: 13, capacity: 25, status: "available" } });
assert.strictEqual(JSON.parse(r.payload).fan, "on", "13/25 = 52% is over 50%");
console.log("ventilation: ok");

const readRule = instance("read_fan_rule");
r = readRule.run({ topic: "cse464/sim/sim03/cmd/fan_rule", payload: '{"on_c":29.5,"busy_pct":0}' });
assert.strictEqual(r[0].kind, "fan/rule"); assert.strictEqual(r[0].lab.key, "sim/sim03");
assert.deepStrictEqual(r[0].payload, { on_c: 29.5, busy_pct: 0 }); assert.strictEqual(r[1], r[0]);
assert.strictEqual(readRule.run({ topic: "cse464/sim/sim03/cmd/fan_rule", payload: '{"on_c":55,"busy_pct":0}' }), null);
assert.strictEqual(readRule.run({ topic: "cse464/sim/sim03/cmd/fan_rule", payload: '{"on_c":28,"busy_pct":7.5}' }), null);
assert.strictEqual(readRule.run({ topic: "cse464/sim/sim03/cmd/fan_rule", payload: "nope" }), null);
assert.strictEqual(readRule.run({ topic: "cse464/sim/sim03/cmd/fan_rule", payload: "" }), null, "cleared retained");
assert.strictEqual(readRule.warns.length, 3);
console.log("read_fan_rule: ok");

const ruleCmd = instance("fan_rule_cmd");
r = ruleCmd.run({ payload: { on_c: 29.5 } });  // from the dashboard box: lab = DASHBOARD_LAB, keeps busy_pct
assert.strictEqual(r.topic, "cse464/sim/sim01/cmd/fan_rule"); assert.strictEqual(r.retain, true);
assert.deepStrictEqual(JSON.parse(r.payload), { on_c: 29.5, busy_pct: 80 });
r = ruleCmd.run({ payload: { busy_pct: 0 } });
assert.deepStrictEqual(JSON.parse(r.payload), { on_c: 28, busy_pct: 0 }, "the other field keeps the current value");
r = ruleCmd.run({ payload: { lab: "eng2/lab301", on_c: 26, busy_pct: 50 } });  // from the editor's inject node
assert.strictEqual(r.topic, "cse464/eng2/lab301/cmd/fan_rule");
assert.strictEqual(ruleCmd.run({ payload: { on_c: 99 } }), null, "out of range");
assert.strictEqual(ruleCmd.run({ payload: { busy_pct: 33.3 } }), null, "not a whole number");
assert.strictEqual(ruleCmd.run({ payload: { lab: "lab301", on_c: 26 } }), null, "lab needs building/lab");
console.log("fan_rule_cmd: ok");

const box = instance("fan_rule_from_dash");
assert.deepStrictEqual(box.run({ topic: "on_c", payload: 27.5 }).payload, { on_c: 27.5 });
const show = instance("show_fan_rule");
r = show.run({ topic: "startup" });
assert.strictEqual(r[0].payload, 28); assert.strictEqual(r[1].payload, 80);
assert(r[2].payload.includes("above 28 °C") && r[2].payload.includes("80% full") && r[2].payload.includes("27.0"));
r = show.run({ kind: "fan/rule", lab: { key: "sim/sim01" }, payload: { on_c: 25, busy_pct: 0 } });
assert(r[2].payload.includes("any number of people") && r[2].payload.includes("24.0"));
assert.strictEqual(show.run({ topic: "startup" }), null, "defaults not shown once a setting arrived");
assert.strictEqual(show.run({ kind: "fan/rule", lab: { key: "eng2/lab301" }, payload: { on_c: 25, busy_pct: 0 } }), null);
console.log("show_fan_rule: ok");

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

// Nightly reset: only labs that still report people get cmd/reset; presence-only labs are skipped.
const night = instance("nightly_reset");
night.run({ kind: "occupancy", lab, payload: { count: 4, capacity: 25, status: "available" } });
night.run({ kind: "occupancy", lab: { key: "eng2/lab301" }, payload: { count: 0, capacity: 25, status: "available" } });
night.run({ kind: "occupancy", lab: { key: "eng2/lab302" }, payload: { status: "occupied" } });
assert.strictEqual(night.run({ kind: "env", lab, payload: { t: 24 } }), null);
assert.strictEqual(night.sent.length, 0, "nothing sent before 23:00");
night.run({ topic: "nightly", payload: 0 });
assert.strictEqual(night.sent.length, 1, "only the lab with people is reset");
assert.strictEqual(night.sent[0].topic, "cse464/sim/sim01/cmd/reset");
assert.deepStrictEqual(JSON.parse(night.sent[0].payload), { count: 0 });
assert.strictEqual(night.sent[0].retain, false);
console.log("nightly_reset: ok");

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
