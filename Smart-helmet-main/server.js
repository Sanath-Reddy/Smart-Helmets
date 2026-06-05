require('dotenv').config();
const express = require('express');
const http = require('http');
const WebSocket = require('ws');


// Twilio setup with error handling
let twilioEnabled = true;
let client = null;
let TWILIO_ACCOUNT_SID = process.env.TWILIO_ACCOUNT_SID;
let TWILIO_AUTH_TOKEN = process.env.TWILIO_AUTH_TOKEN;
let TWILIO_PHONE_NUMBER = process.env.TWILIO_PHONE_NUMBER;
let EMERGENCY_CONTACT = process.env.EMERGENCY_CONTACT; // fallback contact
try {
  if (!TWILIO_ACCOUNT_SID || !TWILIO_AUTH_TOKEN || !TWILIO_PHONE_NUMBER) {
    throw new Error('Twilio environment variables missing. SMS sending will be disabled.');
  }
  const twilio = require('twilio');
  client = twilio(TWILIO_ACCOUNT_SID, TWILIO_AUTH_TOKEN);
} catch (err) {
  twilioEnabled = false;
  console.warn('[WARNING] Twilio not configured:', err.message);
}

const app = express();
const port = process.env.PORT || 3000;

app.use(express.static('public'));

// Serve Google Maps API key to frontend (keeps it out of HTML source)
app.get('/api/config', (req, res) => {
  res.json({ googleMapsApiKey: process.env.GOOGLE_MAPS_API_KEY || '' });
});

const server = http.createServer(app);
const wss = new WebSocket.Server({ server });

function rand(min, max){ return Math.floor(min + Math.random() * (max - min + 1)); }


let lastRealAt = 0;
const REAL_TIMEOUT = 5000;

// Store latest emergency contact from web dashboard
let latestEmergencyContact = EMERGENCY_CONTACT;

// Store last known location from web dashboard (fallback for accident detection)
let lastKnownLocation = null;

// Rate limiting for SMS (prevent spam)
let lastAccidentSmsTime = 0;
let lastSosSmsTime = 0;
const SMS_RATE_LIMIT_MS = 30000; // 30 seconds between SMS


app.post('/telemetry', express.json(), (req, res) => {
  const payload = req.body || {};
  payload.source = 'esp';
  payload.lastPing = new Date().toLocaleTimeString();
  lastRealAt = Date.now();
  const msg = JSON.stringify(payload);
  wss.clients.forEach((c) => { if(c.readyState === WebSocket.OPEN) c.send(msg); });
  console.log('Received telemetry from device, forwarded to clients');
  res.sendStatus(204);
});


setInterval(()=>{

  if(Date.now() - lastRealAt < REAL_TIMEOUT) return;
  const payload = {
    sos: false,
    lastPing: new Date().toLocaleTimeString(),
    source: 'sim'
  };
  const msg = JSON.stringify(payload);
  wss.clients.forEach((c) => { if(c.readyState === WebSocket.OPEN) c.send(msg); });
}, 2000);

wss.on('connection', (ws, req) => {
  console.log('Client connected:', req.socket.remoteAddress);
  ws.isAlive = true;
  ws.on('pong', ()=> ws.isAlive = true);

  ws.on('message', (m)=>{
    try{ 
      const parsed = JSON.parse(m.toString()); 
      console.log('Received from client:', parsed);
      
      // Handle emergency contact messages
      if(parsed.type === 'setEmergencyContact') {
        console.log('Emergency contact update:', parsed.phone);
        // Broadcast emergency contact to all connected clients (including ESP32)
        wss.clients.forEach((client) => {
          if(client !== ws && client.readyState === WebSocket.OPEN) {
            client.send(JSON.stringify({
              type: 'emergencyContact',
              phone: parsed.phone
            }));
          }
        });
        // Update backend emergency contact
        if (parsed.phone) {
          latestEmergencyContact = parsed.phone;
        }
      }
      // Handle SOS button from web dashboard
      else if(parsed.type === 'sosTrigger') {
        console.log('SOS triggered from web dashboard');
        // Broadcast to ESP32 and all clients
        wss.clients.forEach((client) => {
          if(client.readyState === WebSocket.OPEN) {
            client.send(JSON.stringify({
              type: 'sosCommand',
              active: parsed.active
            }));
          }
        });

        // Send SMS via Twilio if SOS is active
        if (parsed.active && twilioEnabled) {
          // Store location for accident detection fallback
          if (parsed.lat !== undefined && parsed.lon !== undefined) {
            lastKnownLocation = { lat: parsed.lat, lng: parsed.lon };
            console.log('Updated last known location from SOS:', lastKnownLocation);
          }

          const now = Date.now();
          const toPhone = latestEmergencyContact || EMERGENCY_CONTACT;
          let locationText = '';
          let locationUrl = '';
          if (parsed.lat !== undefined && parsed.lon !== undefined) {
            locationText = ` Location: https://maps.google.com/?q=${parsed.lat},${parsed.lon}`;
            locationUrl = `https://maps.google.com/?q=${parsed.lat},${parsed.lon}`;
          }
          
          // Send SMS
          if(now - lastSosSmsTime > SMS_RATE_LIMIT_MS) {
            if (toPhone) {
              const smsBody = `🚨 Accident happened! Immediate assistance required.${locationText}.`;
              lastSosSmsTime = now;
              client.messages.create({
                body: smsBody,
                from: TWILIO_PHONE_NUMBER,
                to: toPhone
              })
              .then(message => console.log('Twilio SMS sent for SOS:', message.sid))
              .catch(err => console.error('Twilio SMS error (SOS):', err.message));
            } else {
              console.warn('No emergency contact phone number set for SOS SMS.');
            }
          } else {
            console.log('SOS SMS rate limited (last sent ' + Math.round((now - lastSosSmsTime)/1000) + 's ago)');
          }
        } else if (parsed.active && !twilioEnabled) {
          console.warn('Twilio not enabled. SMS not sent.');
        }
      }
      // Handle telemetry from ESP32 (if it has fields like lat or lon)
      else if(parsed.lat !== undefined) {
        // This is telemetry from ESP32
        parsed.source = 'esp';
        parsed.lastPing = new Date().toLocaleTimeString();
        lastRealAt = Date.now();
        
        // Check for accident detection and send SMS via Twilio
        if(parsed.accident === true && twilioEnabled) {
          const now = Date.now();
          const toPhone = latestEmergencyContact || EMERGENCY_CONTACT;
          let locationText = '';
          let locationUrl = '';
          
          // Use ESP32 location if available, otherwise use last known location from web dashboard
          let locationLat, locationLon;
          if(parsed.lat !== undefined && parsed.lon !== undefined && parsed.lat !== 0 && parsed.lon !== 0) {
            locationLat = parsed.lat;
            locationLon = parsed.lon;
            console.log('Using ESP32 location for accident SMS');
          } else if(lastKnownLocation) {
            locationLat = lastKnownLocation.lat;
            locationLon = lastKnownLocation.lng;
            console.log('Using fallback location from web dashboard for accident SMS');
          }
          
          if(locationLat !== undefined && locationLon !== undefined) {
            locationText = ` Location: https://maps.google.com/?q=${locationLat},${locationLon}`;
            locationUrl = `https://maps.google.com/?q=${locationLat},${locationLon}`;
          }
          
          // Send SMS
          if(now - lastAccidentSmsTime > SMS_RATE_LIMIT_MS) {
            if(toPhone) {
              const smsBody = `🚨 ACCIDENT DETECTED! Immediate assistance required.${locationText}`;
              lastAccidentSmsTime = now;
              client.messages.create({
                body: smsBody,
                from: TWILIO_PHONE_NUMBER,
                to: toPhone
              })
              .then(message => {
                console.log('Twilio SMS sent for accident detection:', message.sid);
              })
              .catch(err => {
                console.error('Twilio SMS error (accident):', err.message);
              });
            } else {
              console.warn('No emergency contact phone number set for accident SMS.');
            }
          } else {
            console.log('Accident SMS rate limited (last sent ' + Math.round((now - lastAccidentSmsTime)/1000) + 's ago)');
          }
        }
        
        // Also check for SOS flag
        if(parsed.sos === true && twilioEnabled && !parsed.accident) {
          const now = Date.now();
          // Rate limit: only send SMS if last one was more than 30 seconds ago
          if(now - lastSosSmsTime > SMS_RATE_LIMIT_MS) {
            const toPhone = latestEmergencyContact || EMERGENCY_CONTACT;
            let locationText = '';
            if(parsed.lat !== undefined && parsed.lon !== undefined && parsed.lat !== 0 && parsed.lon !== 0) {
              locationText = ` Location: https://maps.google.com/?q=${parsed.lat},${parsed.lon}`;
            }
            const smsBody = `🚨 Accident happened! Immediate assistance required.${locationText}`;
            
            if(toPhone) {
              lastSosSmsTime = now;
              client.messages.create({
                body: smsBody,
                from: TWILIO_PHONE_NUMBER,
                to: toPhone
              })
              .then(message => {
                console.log('Twilio SMS sent for SOS:', message.sid);
              })
              .catch(err => {
                console.error('Twilio SMS error (SOS):', err.message);
              });
            } else {
              console.warn('No emergency contact phone number set for SOS SMS.');
            }
          } else {
            console.log('SOS SMS rate limited (last sent ' + Math.round((now - lastSosSmsTime)/1000) + 's ago)');
          }
        }
        
        const msg = JSON.stringify(parsed);
        // Forward to all OTHER connected clients (not back to sender)
        let forwardedCount = 0;
        wss.clients.forEach((client) => {
          if(client !== ws && client.readyState === WebSocket.OPEN) {
            client.send(msg);
            forwardedCount++;
          }
        });
        console.log(`ESP32 telemetry received via WebSocket, forwarded to ${forwardedCount} client(s)`, parsed);
      }
    }
    catch(e){ console.log('Invalid client msg:', e.message); }
  });
});

const interval = setInterval(function ping(){
  wss.clients.forEach(function each(ws){
    if (ws.isAlive === false) return ws.terminate();
    ws.isAlive = false;
    ws.ping(()=>{});
  });
}, 30000);

server.listen(port, ()=>{
  console.log(`Server listening on http://localhost:${port}`);
  console.log('Serving static files from /public and WebSocket on same port');
});

process.on('SIGTERM', ()=>{ clearInterval(interval); server.close(); process.exit(0); });
