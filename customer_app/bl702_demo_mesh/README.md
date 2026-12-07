# BL702 Mesh Demo

Run `./genromap` in this directory to build with Mesh Model support disabled, or `./genromap 1` to enable it. Use a fresh build directory when switching modes.

If the build fails with Mesh Model support enabled, contact Bouffalo Lab for assistance.

- An unprovisioned device advertises so a mobile app can discover it and provision it on the mesh network.
- A provisioned device starts Mesh, sends connectable advertisements, and scans for mesh messages. A mobile app can connect to and control the device.

## Models

When Mesh Model support is enabled, the demo includes the following models.

- Generic On/Off Server
- Generic On/Off Client
- Generic Level Server
- Light Lightness Server
- Light Control Server
- Time Server
- Scene Server
- Scheduler Server

The demo supports quick model configuration. When an AppKey is bound to the Generic On/Off model, the demo binds the same AppKey to the other models.
