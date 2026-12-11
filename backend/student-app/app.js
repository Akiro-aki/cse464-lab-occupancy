// app.js: the student web app (plan §8.5). Connects straight to Mosquitto over WebSockets as the
// read-only 'student' user, listens to every lab's public topics, and keeps one card per lab up to date.
// Plain browser JavaScript: no framework and no build step, so every line can be read as it runs.
"use strict";

var config = window.LAB_CONFIG;

// Latest known data per lab, keyed by "<building>/<lab>", e.g. "eng2/lab301".
// Each entry: { occupancy: {...} | null, env: {...} | null, node: {...} | null, envAt: ms | null }
var labs = {};

// ---------------------------------------------------------------------------------------------
// Turning messages into words. These two functions are the ONLY places that know what the sensor
// can measure, so if the counting sensor changes (plan §4.6) only they need to change.
// ---------------------------------------------------------------------------------------------

// The occupancy message always has 'status'. 'count' and 'capacity' are optional: a presence-only sensor
// (e.g. a single room PIR) can say "occupied" or "vacant" but not how many people are inside (plan §7.2).
function describeOccupancy(occ) {
  if (!occ) {
    return { css: "unknown", status: "No data yet", people: "" };
  }

  var result;
  if (occ.status === "available")        { result = { css: "free", status: "Free" }; }
  else if (occ.status === "almost_full") { result = { css: "busy", status: "Almost full" }; }
  else if (occ.status === "full")        { result = { css: "full", status: "Full" }; }
  else if (occ.status === "vacant")      { result = { css: "free", status: "Empty" }; }
  else if (occ.status === "occupied")    { result = { css: "busy", status: "In use" }; }
  else                                   { result = { css: "unknown", status: "Unknown" }; }

  // How many people: only if the node actually sent a number.
  if (typeof occ.count === "number") {
    var noun = occ.count === 1 ? "student" : "students";
    result.people = occ.count + " " + noun + " inside";
    if (typeof occ.capacity === "number") {
      result.people += " (room for " + occ.capacity + ")";
    }
  } else if (occ.status === "occupied") {
    result.people = "Someone is in the lab";
  } else if (occ.status === "vacant") {
    result.people = "Nobody is in the lab";
  } else {
    result.people = "";
  }
  return result;
}

// Air-quality words for the MQ-135 index. Bands follow the German Environment Agency (UBA) guidance
// for CO2 in indoor air: below 1000 ppm harmless, 1000-2000 elevated, above 2000 unacceptable
// (cited in docs/CITATIONS.md). Our sensor only gives an approximate CO2-equivalent, hence "approx.".
function describeAir(ppm) {
  if (typeof ppm !== "number") { return "–"; }
  if (ppm < 1000) { return "Good"; }
  if (ppm <= 2000) { return "Fair"; }
  return "Poor";
}

// ---------------------------------------------------------------------------------------------
// Drawing the cards
// ---------------------------------------------------------------------------------------------

function labTitle(key) {
  if (config.labNames && config.labNames[key]) { return config.labNames[key]; }
  return key.split("/")[1];  // fall back to the lab id from the topic
}

// "12 s ago", "3 min ago", ...
function ageText(ms) {
  var seconds = Math.max(0, Math.round((Date.now() - ms) / 1000));
  if (seconds < 60) { return seconds + " s ago"; }
  var minutes = Math.round(seconds / 60);
  if (minutes < 60) { return minutes + " min ago"; }
  return Math.round(minutes / 60) + " h ago";
}

// Messages carry 'ts' in epoch milliseconds from the node's NTP clock (plan §7.2). A retained message
// can be old, so its own ts is more honest than the time it reached us. Fall back if ts looks wrong.
function messageTime(payload) {
  var year2020 = 1577836800000;
  if (payload && typeof payload.ts === "number" && payload.ts > year2020 && payload.ts < Date.now() + 60000) {
    return payload.ts;
  }
  return Date.now();
}

// Why the numbers on a card might not be trustworthy right now ("" = they are fine).
function warningFor(lab) {
  var state = lab.node ? lab.node.state : null;
  if (state === "offline") {
    return "The door sensor is offline, so these numbers may be out of date.";
  }
  if (state === "sleep") {
    // The node only sleeps when the lab is empty and nobody has moved for 10 minutes (plan §6.2).
    return "The door sensor is asleep because the lab was empty. It wakes up when someone arrives.";
  }
  if (lab.envAt !== null && Date.now() - lab.envAt > config.staleAfterSeconds * 1000) {
    return "No fresh data from this lab since " + ageText(lab.envAt) + ".";
  }
  return "";
}

// Build the empty card once; render() fills it in. textContent (never innerHTML) is used everywhere,
// so nothing inside a message can inject HTML or scripts into the page.
function createCard(key) {
  var card = document.createElement("section");
  card.className = "card unknown";
  card.id = "lab-" + key.replace("/", "-");

  var title = document.createElement("h2");
  title.textContent = labTitle(key);
  if (key.split("/")[0] === "sim") {
    var tag = document.createElement("span");
    tag.className = "tag";
    tag.textContent = "SIMULATED";
    title.appendChild(tag);
  }
  card.appendChild(title);

  card.appendChild(makeElement("p", "status"));
  card.appendChild(makeElement("p", "people"));

  var comfort = document.createElement("dl");
  comfort.className = "comfort";
  comfort.appendChild(makeFact("Temperature", "temp"));
  comfort.appendChild(makeFact("Humidity", "rh"));
  comfort.appendChild(makeFact("Air (approx.)", "air"));
  card.appendChild(comfort);

  card.appendChild(makeElement("p", "warning"));
  card.appendChild(makeElement("p", "updated"));

  document.getElementById("labs").appendChild(card);
  document.getElementById("empty").style.display = "none";
  return card;
}

function makeElement(tag, className) {
  var el = document.createElement(tag);
  el.className = className;
  return el;
}

function makeFact(label, className) {
  var wrap = document.createElement("div");
  var dt = document.createElement("dt");
  dt.textContent = label;
  var dd = makeElement("dd", className);
  dd.textContent = "–";
  wrap.appendChild(dt);
  wrap.appendChild(dd);
  return wrap;
}

function render(key) {
  var lab = labs[key];
  var card = document.getElementById("lab-" + key.replace("/", "-")) || createCard(key);

  var occ = describeOccupancy(lab.occupancy);
  card.className = "card " + occ.css;
  card.querySelector(".status").textContent = occ.status;
  card.querySelector(".people").textContent = occ.people;

  var env = lab.env;
  card.querySelector(".temp").textContent = env && typeof env.t === "number" ? env.t.toFixed(1) + " °C" : "–";
  card.querySelector(".rh").textContent = env && typeof env.rh === "number" ? Math.round(env.rh) + " %" : "–";
  card.querySelector(".air").textContent = describeAir(env ? env.aq_ppm : null);

  card.querySelector(".warning").textContent = warningFor(lab);

  var times = [];
  if (lab.occupancy) { times.push(messageTime(lab.occupancy)); }
  if (lab.envAt !== null) { times.push(lab.envAt); }
  card.querySelector(".updated").textContent = times.length ? "Updated " + ageText(Math.max.apply(null, times)) : "";
}

// ---------------------------------------------------------------------------------------------
// MQTT
// ---------------------------------------------------------------------------------------------

function setConnection(text, css) {
  var el = document.getElementById("connection");
  el.textContent = text;
  el.className = "conn " + css;
}

// Topic layout (plan §7.2): cse464/<building>/<lab>/occupancy | env | node/status
function handleMessage(topic, payloadBytes) {
  var parts = topic.split("/");
  if (parts.length < 4 || parts[0] !== "cse464") { return; }
  var key = parts[1] + "/" + parts[2];
  var kind = parts.slice(3).join("/");

  var payload;
  try {
    payload = JSON.parse(payloadBytes.toString());
  } catch (e) {
    console.warn("Ignoring a message that is not JSON on", topic);
    return;
  }
  if (payload === null || typeof payload !== "object") { return; }

  if (!labs[key]) {
    labs[key] = { occupancy: null, env: null, node: null, envAt: null };
  }
  var lab = labs[key];
  if (kind === "occupancy") {
    lab.occupancy = payload;
  } else if (kind === "env") {
    lab.env = payload;
    lab.envAt = messageTime(payload);
  } else if (kind === "node/status") {
    lab.node = payload;
  } else {
    return;
  }
  render(key);
}

function start() {
  if (!config) {
    setConnection("Missing config.js: run backend/setup.sh", "conn-down");
    return;
  }
  var host = config.brokerHost || window.location.hostname;
  var url = "ws://" + host + ":" + config.brokerPort;

  // A random client id, so two open tabs don't kick each other off the broker.
  var client = mqtt.connect(url, {
    username: config.username,
    password: config.password,
    clientId: "student-" + Math.random().toString(16).slice(2, 10),
    reconnectPeriod: 3000,
    connectTimeout: 10000,
    clean: true
  });

  client.on("connect", function () {
    setConnection("Live", "conn-live");
    // '+' = any building, any lab. Retained messages arrive right away, so the page fills in at once.
    client.subscribe(["cse464/+/+/occupancy", "cse464/+/+/env", "cse464/+/+/node/status"], { qos: 0 });
  });
  client.on("reconnect", function () { setConnection("Reconnecting…", "conn-wait"); });
  client.on("offline", function () { setConnection("No connection to the server", "conn-down"); });
  client.on("error", function (err) { console.warn("MQTT error:", err.message); });
  client.on("message", handleMessage);

  // Redraw every 5 s so "Updated … ago" and the stale warning keep moving even when no message comes.
  setInterval(function () {
    for (var key in labs) { render(key); }
  }, 5000);
}

start();
