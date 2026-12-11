// Node-RED settings for the lab back end (plan §8, §9). Loaded once when the container starts.
// Every password comes from an environment variable (docker-compose.yml takes them from backend/.env),
// so this file holds no secrets and is safe in the public repo.
const crypto = require("crypto");

// Stop at start-up with a clear message instead of running with an empty password.
function requireEnv(name) {
  const value = process.env[name];
  if (!value) {
    throw new Error("Missing environment variable " + name + ": run backend/setup.sh and use docker compose");
  }
  return value;
}

const adminUser = requireEnv("NODERED_ADMIN_USER");
const adminPassword = requireEnv("NODERED_ADMIN_PASSWORD");
const dashboardUser = requireEnv("DASHBOARD_USER");
const dashboardPassword = requireEnv("DASHBOARD_PASSWORD");

// Compare two strings in constant time, so an attacker can't guess a password letter by letter from
// how long the check takes. Hashing first makes both sides the same length, which timingSafeEqual needs.
function sameText(a, b) {
  const ha = crypto.createHash("sha256").update(String(a)).digest();
  const hb = crypto.createHash("sha256").update(String(b)).digest();
  return crypto.timingSafeEqual(ha, hb);
}

// Check an HTTP "Authorization: Basic base64(user:password)" header against the staff login.
function isStaff(authHeader) {
  if (!authHeader || !authHeader.startsWith("Basic ")) {
    return false;
  }
  const decoded = Buffer.from(authHeader.slice(6), "base64").toString();
  const colon = decoded.indexOf(":");
  if (colon < 0) {
    return false;
  }
  const user = decoded.slice(0, colon);
  const password = decoded.slice(colon + 1);
  // Check both, always, so a wrong user name takes as long as a wrong password.
  const userOk = sameText(user, dashboardUser);
  const passwordOk = sameText(password, dashboardPassword);
  return userOk && passwordOk;
}

// Express middleware: let staff through, ask everyone else for the Basic login (the browser shows a
// user/password box).
function staffOnly(req, res, next) {
  if (isStaff(req.headers.authorization)) {
    next();
    return;
  }
  res.set("WWW-Authenticate", 'Basic realm="Lab staff dashboard"');
  res.status(401).send("Staff login required");
}

module.exports = {
  uiPort: 1880,
  flowFile: "flows.json",

  // Credentials (MQTT and InfluxDB passwords) in flows_cred.json are only ${ENV_VAR} references, never
  // real values, so the file is stored unencrypted and committed. Node-RED fills in the real values from
  // the environment when it starts. Never type a real password into a node's credentials in the editor.
  credentialSecret: false,

  // --- Editor login (lab admin). Node-RED calls these two functions instead of using a stored hash. ---
  adminAuth: {
    type: "credentials",
    users: function (username) {
      if (sameText(username, adminUser)) {
        return Promise.resolve({ username: adminUser, permissions: "*" });
      }
      return Promise.resolve(null);
    },
    authenticate: function (username, password) {
      const userOk = sameText(username, adminUser);
      const passwordOk = sameText(password, adminPassword);
      if (userOk && passwordOk) {
        return Promise.resolve({ username: adminUser, permissions: "*" });
      }
      return Promise.resolve(null);
    }
  },

  // Any future "http in" endpoint in our flows also needs the staff login.
  httpNodeMiddleware: staffOnly,

  dashboard: {
    // Staff dashboard login (plan §9: "the dashboard is behind a login"). Dashboard 2.0 runs this before
    // every page and file it serves. (Node-RED's own httpNodeMiddleware only covers "http in" nodes.)
    middleware: staffOnly,
    // Dashboard 2.0 sends button presses over a separate socket.io connection, which the HTTP check
    // above does NOT cover. Without this, anyone could open the socket and press "reset count" or
    // "fan on". The browser re-sends the Basic login it already used for the page.
    ioMiddleware: function (socket, next) {
      if (isStaff(socket.request.headers.authorization)) {
        next();
      } else {
        next(new Error("Staff login required"));
      }
    }
  },

  // Function nodes may not load extra npm modules: everything they do is visible in flows.json.
  functionExternalModules: false,
  exportGlobalContextKeys: false,

  logging: {
    console: { level: "info", metrics: false, audit: false }
  },

  editorTheme: {
    projects: { enabled: false },
    tours: false
  }
};
