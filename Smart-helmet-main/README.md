# Smart Helmet IoT System

An IoT-based accident prevention and detection system for motorcycle riders featuring real-time telemetry, GPS tracking, accident detection, alcohol monitoring, emergency SOS alerts, and automatic nearby hospital/police lookup via Google Places API.

---

## Table of Contents

- [Features](#features)
- [System Architecture](#system-architecture)
- [Hardware Requirements](#hardware-requirements)
- [Hardware Connections](#hardware-connections)
- [Software Prerequisites](#software-prerequisites)
- [Installation](#installation)
- [Configuration](#configuration)
- [Running the System](#running-the-system)
- [Usage](#usage)
- [API Endpoints](#api-endpoints)
- [Project Structure](#project-structure)
- [Troubleshooting](#troubleshooting)

---

## Features

- **Accident Detection** — MPU6050 accelerometer/gyroscope detects sudden impacts and falls using configurable thresholds (~2.3g acceleration, hysteresis-based latching)
- **GPS Tracking** — Real-time location monitoring via Neo-6M GPS module with fix validation
- **Accident Detection** — detects sudden impacts and falls with the MPU6050 IMU
- **Emergency SOS** — Web-based SOS button gets browser geolocation and auto-finds nearby hospitals and police stations
- **Automatic Hospital & Police Finder** — Google Places API searches within 5 km radius, showing ratings, open status, phone numbers, and directions
- **SMS Alerts (Twilio)** — Server-side SMS alerts sent automatically when an accident or SOS is detected
- **Live Dashboard** — Real-time sensor data visualization with WebSocket streaming
- **Offline Buffering** — Circular buffer on ESP32 stores telemetry when connectivity is lost and retransmits on reconnect
- **WiFi Auto-Reconnect** — Exponential backoff strategy for WiFi and WebSocket reconnection

---

## System Architecture

```
┌──────────────────┐        WebSocket        ┌──────────────────┐
│     ESP32         │ ◄────────────────────► │   Node.js Server  │
│  (Helmet Unit)    │                         │   (server.js)     │
│                   │  HTTP POST /telemetry   │                   │
│  - Neo-6M GPS     │ ─────────────────────► │  - Express        │
│  - MPU6050 IMU    │                         │  - WebSocket      │
│                  │                         │  - Twilio SMS     │
└──────────────────┘                         └────────┬──────────┘
                                                      │
                                             Serves   │  WebSocket
                                                      ▼
                                             ┌──────────────────┐
                                             │  Web Dashboard    │
                                             │  (index.html)     │
                                             │                   │
                                             │  - Live telemetry │
                                             │  - Google Maps    │
                                             │  - SOS button     │
                                             │  - Places API     │
                                             └──────────────────┘
```

**Data Flow:**
1. ESP32 reads sensors (GPS, IMU, gas) and streams telemetry to the Node.js server via WebSocket
2. Server forwards data to all connected web dashboard clients in real-time
3. On accident detection or SOS, the server sends an SMS to the emergency contact via Twilio
4. The web dashboard displays live data and uses Google Places API to find nearby hospitals/police

---

## Hardware Requirements

| Component | Qty | Purpose |
|-----------|-----|---------|
| ESP32 DevKit | 1 | Main microcontroller |
| Neo-6M GPS Module | 1 | Location tracking |
| MPU6050 | 1 | Accelerometer/Gyroscope for accident detection |
| - | - | - |
| Micro USB cable | 1 | ESP32 programming and power |
| Jumper wires | ~15 | Connections |
| Breadboard | 1 | Prototyping |

---

## Hardware Connections

### Pin Mapping

```
ESP32 Pin    Component        Connection
─────────    ─────────        ──────────
GPIO 16      Neo-6M GPS       RX (GPS TX → ESP32 RX)
GPIO 17      Neo-6M GPS       TX (ESP32 TX → GPS RX)
GPIO 21      MPU6050          SDA (I2C Data)
GPIO 22      MPU6050          SCL (I2C Clock)
3.3V         MPU6050, GPS     VCC
GND          All modules      GND
```

### Wiring Diagram

```
┌─────────────────────────────────────────────┐
│               ESP32 DEVKIT                   │
├─────────────────────────────────────────────┤
│                                              │
│  [GPS Neo-6M]                               │
│  ├─ VCC  → 3.3V                             │
│  ├─ GND  → GND                              │
│  ├─ TX   → GPIO 16 (RX2)                    │
│  └─ RX   → GPIO 17 (TX2)                    │
│                                              │
│  [MPU6050 (Accelerometer/Gyroscope)]        │
│  ├─ VCC  → 3.3V                             │
│  ├─ GND  → GND                              │
│  ├─ SDA  → GPIO 21                          │
│  └─ SCL  → GPIO 22                          │
│                                              │
└─────────────────────────────────────────────┘
```

> Always connect common GND between all modules. GPS needs a clear sky view for satellite fix.

---

## Software Prerequisites

- **Node.js** v16+
- **npm** (comes with Node.js)
- **Arduino IDE** 2.x (for ESP32 firmware)
- **Google Cloud** account with Maps JavaScript API and Places API enabled
- **Twilio** account (optional — for SMS alerts)

### Arduino Libraries

Install these via Arduino IDE Library Manager (`Tools → Manage Libraries`):

| Library | Author | Purpose |
|---------|--------|---------|
| ArduinoWebsockets | Gil Maimon | WebSocket client for ESP32 |
| TinyGPSPlus | Mikal Hart | GPS NMEA parsing |
| MPU6050 | Electronic Cats | IMU driver |
| - | - | - |

### ESP32 Board Support

1. In Arduino IDE go to `File → Preferences`
2. Add to "Additional Board Manager URLs":
   ```
   https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json
   ```
3. Go to `Tools → Board → Boards Manager`, search "esp32", install **esp32 by Espressif Systems**

---

## Installation

### 1. Clone the repository

```bash
git clone <repository-url>
cd smart-helmet
```

### 2. Install Node.js dependencies

```bash
npm install
```

Installs: `express`, `ws`, `dotenv`, `twilio`

### 3. Create the `.env` file

Create a file named `.env` in the project root:

```env
TWILIO_ACCOUNT_SID=your_account_sid
TWILIO_AUTH_TOKEN=your_auth_token
TWILIO_PHONE_NUMBER=+1XXXXXXXXXX
EMERGENCY_CONTACT=+91XXXXXXXXXX
GOOGLE_MAPS_API_KEY=your_google_maps_api_key
```

### 4. Flash ESP32 firmware

1. Open `firmware/smart_helmet_esp32.ino` in Arduino IDE
2. Update the WiFi and server settings at the top of the file (see [Configuration](#configuration))
3. Select board: `Tools → Board → ESP32 Dev Module`
4. Select the correct COM port
5. Click Upload

---

## Configuration

### Environment Variables (`.env`)

| Variable | Required | Description |
|----------|----------|-------------|
| `GOOGLE_MAPS_API_KEY` | Yes | Google Maps & Places API key |
| `TWILIO_ACCOUNT_SID` | No | Twilio Account SID (for SMS) |
| `TWILIO_AUTH_TOKEN` | No | Twilio Auth Token |
| `TWILIO_PHONE_NUMBER` | No | Twilio sender phone number |
| `EMERGENCY_CONTACT` | No | Default emergency contact number |
| `PORT` | No | Server port (default: 3000) |

> If Twilio variables are not set, the server runs normally but skips SMS sending.

### Google Maps API Key Setup

1. Go to [Google Cloud Console](https://console.cloud.google.com/)
2. Create a project or select an existing one
3. Enable **Maps JavaScript API** and **Places API**
4. Go to `Credentials → Create Credentials → API Key`
5. Copy the key into `GOOGLE_MAPS_API_KEY` in `.env`
6. (Recommended) Restrict the key to your domain under Application restrictions

### Twilio Setup (Optional)

1. Sign up at [twilio.com](https://www.twilio.com/)
2. Get your Account SID, Auth Token, and a phone number from the console
3. Add them to `.env`
4. Free trial accounts can only send SMS to verified numbers — verify the recipient in Twilio console

### ESP32 Firmware Settings

Edit these constants at the top of `firmware/smart_helmet_esp32.ino`:

| Constant | Description | Default |
|----------|-------------|---------|
| `SSID` | WiFi network name | `"YOUR_WIFI"` |
| `PASSWORD` | WiFi password | `"YOUR_PASSWORD"` |
| `WS_SERVER` | WebSocket server URL | `"ws://192.168.1.5:3000"` |
| `ACCEL_THRESHOLD` | Accident acceleration threshold | `19000` (~2.3g) |
| `GYRO_THRESHOLD` | Accident gyro threshold | `14000` |
| `TELEMETRY_INTERVAL_MS` | Telemetry send interval | `5000` (5s) |

To find your server IP:
```powershell
ipconfig
```
Look for "IPv4 Address" under your WiFi adapter.

---

## Running the System

### 1. Start the server

```bash
npm start
```

Output:
```
Server listening on http://localhost:3000
Serving static files from /public and WebSocket on same port
```

### 2. Open the dashboard

Navigate to `http://localhost:3000` in your browser.

### 3. Connect ESP32

1. Power on the ESP32 (with sensors wired)
2. It auto-connects to WiFi and the WebSocket server
3. Dashboard shows "Connected" when real data arrives
4. Open Arduino Serial Monitor (115200 baud) to see connection logs

> **Without ESP32:** The dashboard runs in simulation mode with generated data and uses browser geolocation for map features.

---

## Usage

### Dashboard Sections

| Card | Description |
|------|-------------|
| **Helmet Sensor Status** | Live telemetry status updates |
| **Location Tracker** | Current latitude/longitude (browser or ESP32 GPS) |
| **Emergency Contact** | Save/remove a phone number for SMS alerts |
| **SOS Control** | Manual emergency button |

### SOS Button

1. Click **SOS** on the dashboard
2. Browser requests your location
3. Nearby hospitals and police stations are found via Google Places API (5 km radius)
4. Results displayed on map with markers, distance, ratings, phone numbers
5. SMS sent to saved emergency contact (if Twilio is configured)

### Find Emergency Services

1. Click **Find Emergency Services** in the Hospitals section
2. Allow browser location access
3. Results sorted by distance appear on the map and side panel
4. Click any result for Google Maps directions

### Accident Detection

When ESP32 detects an impact (acceleration spike above threshold):
1. Dashboard shows "ACCIDENT DETECTED!" alert
2. Nearby hospitals/police are automatically found and displayed
3. SMS sent to emergency contact via Twilio
4. Accident latch holds for 8 seconds before auto-resetting

---

## API Endpoints

| Method | Endpoint | Description |
|--------|----------|-------------|
| `GET` | `/` | Serves the web dashboard |
| `GET` | `/api/config` | Returns Google Maps API key for frontend |
| `POST` | `/telemetry` | Accepts JSON sensor data from ESP32 (HTTP fallback) |
| `WS` | `ws://host:port` | WebSocket for real-time bidirectional communication |

### WebSocket Message Types

| Direction | Type | Payload |
|-----------|------|---------|
| Client → Server | `setEmergencyContact` | `{ type, phone }` |
| Client → Server | `sosTrigger` | `{ type, active, lat?, lon? }` |
| Server → Client | `emergencyContact` | `{ type, phone }` |
| Server → Client | `sosCommand` | `{ type, active }` |
| ESP32 → Server | Telemetry | `{ lat, lon, sos, accident, ax, ay, az, ... }` |

---

## Project Structure

```
smart-helmet/
├── .env                           # Environment variables (API keys, credentials)
├── package.json                   # Node.js dependencies and scripts
├── server.js                      # Express + WebSocket server, Twilio SMS
├── README.md                      # This file
├── public/
│   └── index.html                 # Web dashboard (single-page app)
└── firmware/
    └── smart_helmet_esp32.ino     # ESP32 Arduino firmware
```

---

## Troubleshooting

### Server won't start

- Run `node --version` to verify Node.js is installed (v16+)
- Run `npm install` to install dependencies
- Check `.env` exists with valid values
- If port 3000 is busy: set `PORT=3001` in `.env`

### Google Maps not loading

- Verify `GOOGLE_MAPS_API_KEY` is set in `.env`
- Ensure **Maps JavaScript API** and **Places API** are enabled in Google Cloud Console
- Check that billing is enabled on the Google Cloud project
- Dashboard shows a red error banner with details if the API fails


### ESP32 not connecting

- Verify WiFi SSID and password in the firmware
- `WS_SERVER` must point to the correct server IP and port
- ESP32 and server must be on the same network
- ESP32 only supports 2.4 GHz WiFi (not 5 GHz)
- Open Serial Monitor (115200 baud) for debug logs

### GPS not getting a fix

- GPS needs a clear sky view — works poorly indoors
- Wait 2–5 minutes for initial satellite lock
- Check TX/RX wiring (GPS TX → ESP32 GPIO 16)

### SMS not sending

- Verify all three Twilio env variables are set
- Free Twilio accounts can only send to verified numbers
- SMS is rate-limited to once every 30 seconds

### Dashboard shows simulation banner

- Normal when no ESP32 is connected
- Banner disappears when real device data is received
- Click "Retry" or "Reconnect" to reattempt connection
