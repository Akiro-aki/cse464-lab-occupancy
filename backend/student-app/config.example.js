// config.example.js: template for config.js, which backend/setup.sh writes (config.js is git-ignored).
// These settings are sent to every browser that opens the page, so nothing here may be secret.
// The student MQTT password is deliberately public: the Mosquitto ACL only lets 'student' READ the
// occupancy, env and node/status topics (backend/mosquitto/config/acl, plan §9).
window.LAB_CONFIG = {
  // Where Mosquitto's WebSocket listener is. Empty string = the same host the page was loaded from.
  brokerHost: "__BROKER_HOST__",
  brokerPort: 9001,
  username: "student",
  password: "__STUDENT_PASSWORD__",

  // Friendly names for the cards, keyed by "<building>/<lab>" from the topic. Labs not listed here still
  // appear, under their topic name, so a new door node needs no change to the page.
  labNames: {
    "eng2/lab301": "Lab 301 (Engineering 2)",
    "sim/sim01": "Simulated lab"
  },

  // The node publishes env every 10 s (plan §6.2). No env for this long while the node claims to be
  // online means something is wrong, so the card warns that the numbers may be old.
  staleAfterSeconds: 60
};
