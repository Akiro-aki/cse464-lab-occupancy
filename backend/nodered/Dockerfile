# Node-RED image with our two extra node packages baked in, at pinned versions, so every laptop that
# builds this gets exactly the same nodes (nobody has to click "Manage palette" before the demo).
FROM nodered/node-red:4.1.18-22

# Installed next to Node-RED itself (not in /data), so the mounted backend/nodered folder only holds
# our own files. Versions are listed in docs/CITATIONS.md.
RUN npm install --no-fund --no-update-notifier --omit=dev \
      @flowfuse/node-red-dashboard@1.38.0 \
      node-red-contrib-influxdb@0.7.0
