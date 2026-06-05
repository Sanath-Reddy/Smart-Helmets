# Smart Helmet for Riders — Project Details

## Overview

`Smart-Helmet-For-Riders-` is an IoT-based smart helmet system built around an ESP32 microcontroller, a Node.js backend, and a browser dashboard. It is designed to detect accidents, monitor rider telemetry, locate nearby emergency services, and optionally send SMS alerts via Twilio.

The repository contains:

- `firmware/smart_helmet_esp32.ino` — ESP32 firmware for GPS, IMU, and WebSocket telemetry.
- `server.js` — Node.js application that serves the dashboard, receives telemetry, forwards WebSocket data, and sends SMS alerts.
- `public/index.html` — Static dashboard user interface with live telemetry, Google Maps integration, and SOS support.
- `package.json` — Node.js dependencies and runtime configuration.

---

## Project Goals

- Monitor rider status using an ESP32 helmet unit.
- Detect accident-level motion events using an MPU6050 accelerometer/gyroscope.
- Track GPS location with a Neo-6M module.
- Provide a browser dashboard showing live telemetry and map-based emergency services.
- Trigger emergency alerts automatically when an accident or SOS event occurs.
- Send SMS notifications through Twilio.

---

## Core Components

### 1. ESP32 Firmware (`firmware/smart_helmet_esp32.ino`)

The firmware uses:

- `WiFi.h` — connect ESP32 to local WiFi.
- `ArduinoWebsockets.h` — connect to the backend with WebSockets.
- `TinyGPSPlus.h` — parse GPS NMEA data.
- `Wire.h` and `MPU6050.h` — read IMU sensor data.

Key behaviors:

- Connects to WiFi using `SSID` and `PASSWORD`.
- Opens a serial GPS stream on pins `16` and `17`.
- Reads MPU6050 accelerometer and gyroscope data.
- Detects accident-like motion when sensor values exceed configured thresholds.
- Maintains an open WebSocket connection to `WS_SERVER`.
- Sends telemetry every 5 seconds or immediately when SOS/accident is active.
- Buffers telemetry locally in a circular buffer if the WebSocket connection fails.
- Implements exponential backoff for WiFi reconnects.

Important configuration values in the firmware:

- `SSID` / `PASSWORD`
- `WS_SERVER` (e.g. `ws://192.168.1.5:3000`)
- `GPS_RX` / `GPS_TX`
- `ACCEL_THRESHOLD`, `GYRO_THRESHOLD`, and `ACCIDENT_LATCH_MS`

### 2. Backend Server (`server.js`)

The Node.js server does the following:

- Serves static files from `public/`.
- Provides `/api/config` for the frontend to fetch the Google Maps API key.
- Accepts POST telemetry at `/telemetry` from the ESP32 device.
- Maintains a WebSocket server using `ws`.
- Broadcasts incoming telemetry to all connected browser clients.
- Accepts dashboard-originated WebSocket messages for SOS and emergency contact updates.
- Sends SMS alerts using Twilio when an accident or SOS event is detected.

Environment variables supported by the server:

- `PORT` — optional Node server port (default `3000`).
- `GOOGLE_MAPS_API_KEY` — required to load Google Maps in the dashboard.
- `TWILIO_ACCOUNT_SID`, `TWILIO_AUTH_TOKEN`, `TWILIO_PHONE_NUMBER` — Twilio SMS credentials.
- `EMERGENCY_CONTACT` — default emergency phone number.

HTTP / WebSocket flow:

- ESP32 sends telemetry to `/telemetry`.
- Server tags payload with `source: 'esp'`, `lastPing`, and forwards it to all WS clients.
- If the dashboard triggers SOS, the server broadcasts a `sosCommand` message to all clients and optionally sends SMS.
- If the ESP32 telemetry reports `accident: true` or `sos: true`, the backend can send SMS alerts.

SMS rate limiting:

- The server limits SMS messages to one per 30 seconds for accident or SOS events.
- If Twilio is not configured, SMS sending is disabled and a warning is logged.

### 3. Web Dashboard (`public/index.html`)

The dashboard provides:

- Live connection state for the ESP32.
- Real-time telemetry values.
- An SOS button.
- A map view powered by Google Maps and the Places API.
- A notification banner when simulated data is active.

Notable behaviors:

- Loads the Google Maps API key from `/api/config`.
- Dynamically injects the Maps JavaScript API script.
- Displays an error message if the Maps API key is missing or fails to load.
- Can connect to telemetry via WebSocket and show simulated data if no device is present.
- Shows a hospital/police finder section using Google Places.

---

## Installation and Setup

### Prerequisites

- Node.js v16+ and npm
- Arduino IDE with ESP32 board support
- Google Cloud API key with Maps JavaScript API and Places API enabled
- Twilio account for SMS alerts

### Steps

1. Clone the repository.
2. Run `npm install` in the project root.
3. Create a `.env` file with the following values:

```env
TWILIO_ACCOUNT_SID=your_account_sid
TWILIO_AUTH_TOKEN=your_auth_token
TWILIO_PHONE_NUMBER=+1XXXXXXXXXX
EMERGENCY_CONTACT=+91XXXXXXXXXX
GOOGLE_MAPS_API_KEY=your_google_maps_api_key
```

4. Update the ESP32 firmware configuration in `firmware/smart_helmet_esp32.ino`:

- `SSID`
- `PASSWORD`
- `WS_SERVER`

5. Upload `firmware/smart_helmet_esp32.ino` to the ESP32 via Arduino IDE.
6. Start the backend server:

```bash
npm start
```

7. Open the dashboard at `http://localhost:3000`.

---

## Runtime and Usage

### Starting the server

Run:

```bash
npm start
```

Then open `http://localhost:3000` in a browser.

### Sending telemetry

- The ESP32 firmware sends telemetry to the server automatically.
- If the ESP32 is not connected, the dashboard will show simulated telemetry.

### Triggering SOS

- Use the dashboard SOS button to request help from the browser interface.
- The server can broadcast a WebSocket SOS command back to the ESP32.
- The server can also send an SMS alert to the configured emergency contact.

### Accident detection

- The ESP32 firmware detects extreme motion with configured IMU thresholds.
- When an accident is detected, the firmware sets `accident` and `sos` flags in telemetry.
- The backend can then send an SMS alert with location, if available.

---

## File Structure

- `package.json` — Node project metadata and dependencies.
- `package-lock.json` — exact dependency versions.
- `server.js` — Express + WebSocket server and Twilio integration.
- `public/index.html` — browser dashboard UI and Google Maps client logic.
- `firmware/smart_helmet_esp32.ino` — ESP32 firmware for sensors, telemetry, and accident detection.
- `README.md` — existing project overview and installation guide.

---

## Implementation Notes

- The firmware no longer includes MQ135 gas sensor support, and telemetry is limited to GPS, IMU, SOS, and accident data.
- The dashboard uses a client-side configuration endpoint to avoid exposing the Google Maps key directly in HTML.
- The server includes simulated telemetry generation when no real ESP32 data arrives for more than 5 seconds.
- The WebSocket server also accepts emergency contact updates and forwards them to connected clients.

---

## Extending the Project

Possible improvements:

- Remove gas sensor support from the firmware and focus on GPS/IMU accident detection.
- Implement a hardware SOS button on the ESP32.
- Add persistent storage for telemetry history in the backend.
- Add user authentication for dashboard access.
- Support multiple rider devices with unique identifiers.
- Add more robust accident classification using machine learning or angular velocity patterns.

---

## Troubleshooting

- If the dashboard fails to load Google Maps, verify `GOOGLE_MAPS_API_KEY` and server connectivity.
- If SMS alerts do not send, confirm Twilio credentials and phone configuration.
- If the ESP32 cannot connect, verify WiFi SSID/PASSWORD and `WS_SERVER` URL.
- If telemetry is not visible, check that `server.js` is running and the browser is connected to the same network.

---

## Summary

This repository combines hardware telemetry and web-based monitoring into a smart rider assistance system. It is designed as a working prototype with a browser dashboard, WebSocket streaming, accident detection, location awareness, and emergency alert support. The structure supports further upgrades and real-world helmet integration.
