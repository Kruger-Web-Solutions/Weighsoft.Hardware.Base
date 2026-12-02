# API Reference

## Overview

This document provides complete API contracts for all REST, WebSocket, and MQTT endpoints in the ESP8266-React framework. Use this as the authoritative reference when integrating with or extending the system.

## REST API Endpoints

**Base URL**: `/rest/`

**Authentication**: Bearer token in `Authorization` header (where required)

**Content-Type**: `application/json`

### Authentication Endpoints

#### POST /rest/signIn

Sign in and receive JWT token.

**Security**: None (public endpoint)

**Request**:

```json
{
  "username": "admin",
  "password": "admin"
}
```

**Response** (200 OK):

```json
{
  "access_token": "eyJ0eXAiOiJKV1QiLCJhbGciOiJIUzI1NiJ9...",
  "username": "admin",
  "admin": true
}
```

**Errors**:

- 401: Invalid credentials

#### GET /rest/verifyAuthorization

Verify JWT token validity.

**Security**: IS_AUTHENTICATED

**Response** (200 OK):

```json
{
  "username": "admin",
  "admin": true
}
```

**Errors**:

- 401: Invalid or expired token

### WiFi Management

#### GET /rest/wifiSettings

Get WiFi configuration.

**Security**: IS_ADMIN

**Response** (200 OK):

```json
{
  "ssid": "MyWiFi",
  "password": "secret",
  "hostname": "esp8266-device",
  "static_ip_config": false,
  "local_ip": "0.0.0.0",
  "gateway_ip": "0.0.0.0",
  "subnet_mask": "0.0.0.0",
  "dns_ip_1": "0.0.0.0",
  "dns_ip_2": "0.0.0.0"
}
```

#### POST /rest/wifiSettings

Update WiFi configuration.

**Security**: IS_ADMIN

**Request**:

```json
{
  "ssid": "NewWiFi",
  "password": "newsecret",
  "hostname": "my-device",
  "static_ip_config": true,
  "local_ip": "192.168.1.100",
  "gateway_ip": "192.168.1.1",
  "subnet_mask": "255.255.255.0",
  "dns_ip_1": "8.8.8.8",
  "dns_ip_2": "8.8.4.4"
}
```

**Response** (200 OK): Same as GET response

#### GET /rest/wifiStatus

Get current WiFi connection status.

**Security**: IS_AUTHENTICATED

**Response** (200 OK):

```json
{
  "status": "connected",
  "local_ip": "192.168.1.100",
  "mac_address": "AA:BB:CC:DD:EE:FF",
  "rssi": -45,
  "ssid": "MyWiFi",
  "bssid": "00:11:22:33:44:55",
  "channel": 6,
  "subnet_mask": "255.255.255.0",
  "gateway_ip": "192.168.1.1",
  "dns_ip_1": "8.8.8.8"
}
```

#### GET /rest/scanNetworks

Scan for available WiFi networks.

**Security**: IS_ADMIN

**Response** (200 OK):

```json
{
  "networks": [
    {
      "rssi": -45,
      "ssid": "MyWiFi",
      "bssid": "00:11:22:33:44:55",
      "channel": 6,
      "encryption_type": 3
    }
  ]
}
```

### Access Point

#### GET /rest/apSettings

Get Access Point configuration.

**Security**: IS_ADMIN

**Response** (200 OK):

```json
{
  "provision_mode": 1,
  "ssid": "ESP8266-React-abc123",
  "password": "esp-react",
  "channel": 1,
  "ssid_hidden": false,
  "max_clients": 4,
  "local_ip": "192.168.4.1",
  "gateway_ip": "192.168.4.1",
  "subnet_mask": "255.255.255.0"
}
```

#### POST /rest/apSettings

Update Access Point configuration.

**Security**: IS_ADMIN

**Request**: Same structure as GET response

#### GET /rest/apStatus

Get Access Point status.

**Security**: IS_AUTHENTICATED

**Response** (200 OK):

```json
{
  "active": true,
  "ip_address": "192.168.4.1",
  "mac_address": "AA:BB:CC:DD:EE:FF",
  "station_num": 2
}
```

### MQTT

#### GET /rest/mqttSettings

Get MQTT broker configuration.

**Security**: IS_ADMIN

**Response** (200 OK):

```json
{
  "enabled": true,
  "host": "192.168.1.50",
  "port": 1883,
  "username": "",
  "password": "",
  "client_id": "esp8266-abc123",
  "keep_alive": 60,
  "clean_session": true,
  "max_topic_length": 128
}
```

#### POST /rest/mqttSettings

Update MQTT broker configuration.

**Security**: IS_ADMIN

**Request**: Same structure as GET response

#### GET /rest/mqttStatus

Get MQTT connection status.

**Security**: IS_AUTHENTICATED

**Response** (200 OK):

```json
{
  "enabled": true,
  "connected": true,
  "client_id": "esp8266-abc123"
}
```

### NTP (Network Time Protocol)

#### GET /rest/ntpSettings

Get NTP configuration.

**Security**: IS_ADMIN

**Response** (200 OK):

```json
{
  "enabled": true,
  "server": "time.google.com",
  "tz_label": "Europe/London",
  "tz_format": "GMT0BST,M3.5.0/1,M10.5.0"
}
```

#### POST /rest/ntpSettings

Update NTP configuration.

**Security**: IS_ADMIN

**Request**: Same structure as GET response

#### GET /rest/ntpStatus

Get NTP synchronization status.

**Security**: IS_AUTHENTICATED

**Response** (200 OK):

```json
{
  "enabled": true,
  "synced": true,
  "utc_time": "2024-01-15T14:30:00Z",
  "local_time": "2024-01-15T14:30:00",
  "uptime": 3600
}
```

### BLE (Bluetooth Low Energy)

#### GET /rest/bleSettings

Get BLE configuration.

**Security**: IS_AUTHENTICATED

**Platform**: ESP32 only (returns 404 on ESP8266)

**Response** (200 OK):

```json
{
  "enabled": true,
  "device_name": "Weighsoft-a4e57cdb7928"
}
```

#### POST /rest/bleSettings

Update BLE configuration.

**Security**: IS_AUTHENTICATED

**Request**: Same structure as GET response

**Notes**:

- Changing `device_name` requires BLE restart
- Device name appears in BLE scans
- Changes take effect immediately

#### GET /rest/bleStatus

Get BLE connection status.

**Security**: IS_AUTHENTICATED

**Platform**: ESP32 only

**Response** (200 OK):

```json
{
  "enabled": true,
  "connected_devices": 1,
  "device_name": "Weighsoft-a4e57cdb7928",
  "mac_address": "A4:E5:7C:DB:79:28"
}
```

**Field Descriptions**:

- `enabled`: Whether BLE server is running
- `connected_devices`: Number of active BLE connections
- `device_name`: Current advertised device name
- `mac_address`: Bluetooth MAC address

### OTA (Over-The-Air Updates)

#### GET /rest/otaSettings

Get OTA configuration.

**Security**: IS_ADMIN

**Response** (200 OK):

```json
{
  "enabled": true,
  "port": 8266,
  "password": "esp-react"
}
```

#### POST /rest/otaSettings

Update OTA configuration.

**Security**: IS_ADMIN

**Request**: Same structure as GET response

### Security

#### GET /rest/securitySettings

Get security settings including users.

**Security**: IS_ADMIN

**Response** (200 OK):

```json
{
  "users": [
    {
      "username": "admin",
      "password": "$2y$10$...",
      "admin": true
    },
    {
      "username": "guest",
      "password": "$2y$10$...",
      "admin": false
    }
  ],
  "jwt_secret": "randomsecretstring"
}
```

#### POST /rest/securitySettings

Update security settings.

**Security**: IS_ADMIN

**Request**: Same structure as GET response

### System Management

#### GET /rest/systemStatus

Get system information.

**Security**: IS_AUTHENTICATED

**Response** (200 OK):

```json
{
  "esp_platform": "esp8266",
  "max_alloc_heap": 32768,
  "psram_size": 0,
  "free_psram": 0,
  "cpu_freq_mhz": 160,
  "sketch_size": 524288,
  "free_sketch_space": 3670016,
  "sdk_version": "2.2.2-dev(38a443e)",
  "flash_chip_size": 4194304,
  "flash_chip_speed": 40000000
}
```

#### POST /rest/restart

Restart the device.

**Security**: IS_ADMIN

**Request**: Empty body

**Response** (200 OK):

```json
{
  "message": "Restarting device..."
}
```

#### POST /rest/factoryReset

Perform factory reset.

**Security**: IS_ADMIN

**Request**: Empty body

**Response** (200 OK):

```json
{
  "message": "Factory reset complete"
}
```

#### POST /rest/uploadFirmware

Upload new firmware.

**Security**: IS_ADMIN

**Request**: `multipart/form-data` with firmware binary

**Response** (200 OK):

```json
{
  "message": "Firmware uploaded successfully"
}
```

### Features

#### GET /rest/features

Get enabled feature flags.

**Security**: None (public)

**Response** (200 OK):

```json
{
  "project": true,
  "security": true,
  "mqtt": true,
  "ntp": true,
  "ota": true,
  "upload_firmware": true
}
```

### Demo Project Endpoints

#### GET /rest/ledExample

Get LED state.

**Security**: IS_AUTHENTICATED

**Response** (200 OK):

```json
{
  "led_on": false
}
```

#### POST /rest/ledExample

Update LED state.

**Security**: IS_AUTHENTICATED

**Request**:

```json
{
  "led_on": true
}
```

**Response** (200 OK): Same as GET response

#### GET /rest/serial

Get last received serial line, extracted weight, and serial/regex configuration.

**Security**: IS_AUTHENTICATED

**Response** (200 OK):

```json
{
  "last_line": "Weight: 12.5 kg",
  "weight": "12.5",
  "timestamp": 12345678,
  "baud_rate": 115200,
  "data_bits": 8,
  "stop_bits": 1,
  "parity": 0,
  "regex_pattern": "(\\d+\\.\\d+)"
}
```

**Field Descriptions**:

- `last_line`: Most recently received complete line from Serial2
- `weight`: Extracted value from first regex capture group, or empty string
- `timestamp`: ESP32 millis() when line was received
- `baud_rate`, `data_bits`, `stop_bits`, `parity`, `regex_pattern`: Serial port and weight-extraction configuration

#### POST /rest/serial

Update serial port and regex configuration. **Request body must contain only config fields** (`baud_rate`, `data_bits`, `stop_bits`, `parity`, `regex_pattern`). Do not send `last_line`, `weight`, or `timestamp` (read-only; resending them can cause 400 Bad Request if they contain binary or invalid UTF-8 from the scale). Response same as GET.

#### GET /rest/diagnostics

Get current UART diagnostic test state (loopback, baud scan, signal quality).

**Security**: IS_AUTHENTICATED

**Response** (200 OK):

```json
{
  "loopback": {
    "enabled": true,
    "status": "pass",
    "tx_count": 142,
    "rx_count": 142,
    "error_count": 0,
    "success_rate": 100.0,
    "last_test": "TEST:142",
    "last_received": "TEST:142",
    "uptime_seconds": 14
  },
  "baud_scan": {
    "enabled": false,
    "status": "found",
    "detected_baud": 9600,
    "current_index": 3,
    "current_baud": 9600,
    "test_packets": 5
  },
  "signal_quality": {
    "enabled": false,
    "status": "complete",
    "quality_percent": 98,
    "total_packets": 1000,
    "sent_packets": 1000,
    "received_packets": 980,
    "avg_latency_ms": 0.52,
    "jitter_ms": 0.08,
    "error_count": 20,
    "progress": 100.0
  }
}
```

**Field Descriptions**:

**Loopback Test**:

- `enabled`: Test is currently running
- `status`: "idle", "running", "pass" (≥95% success), "fail" (<95%)
- `tx_count`, `rx_count`, `error_count`: Packet counters
- `success_rate`: (rx_count - error_count) / tx_count * 100
- `last_test`, `last_received`: Most recent test strings
- `uptime_seconds`: Test duration

**Baud Scan**:

- `enabled`: Scan is currently running
- `status`: "idle", "scanning", "found", "not_found"
- `detected_baud`: Detected baud rate (0 if not found)
- `current_index`: Index in baud rate array being tested (0-7)
- `current_baud`: Current baud rate being tested
- `test_packets`: Packets received at current baud

**Signal Quality**:

- `enabled`: Test is currently running
- `status`: "idle", "running", "complete"
- `quality_percent`: Success rate 0-100%
- `total_packets`, `sent_packets`, `received_packets`: Packet counters
- `avg_latency_ms`: Average round-trip latency
- `jitter_ms`: Latency standard deviation
- `error_count`: Corrupted/mismatched packets
- `progress`: Test completion percentage

#### POST /rest/diagnostics

Start/stop diagnostic tests and configure parameters.

**Security**: IS_AUTHENTICATED

**Start Loopback Test**:

```json
{
  "loopback_enabled": true
}
```

**Stop Loopback Test**:

```json
{
  "loopback_enabled": false
}
```

**Start Baud Scan**:

```json
{
  "baud_scan_enabled": true
}
```

**Stop Baud Scan**:

```json
{
  "baud_scan_enabled": false
}
```

**Start Signal Quality Test**:

```json
{
  "signal_test_enabled": true,
  "signal_total_packets": 1000
}
```

**Stop Signal Quality Test**:

```json
{
  "signal_test_enabled": false
}
```

**Response** (200 OK): Same as GET response

#### GET /rest/brokerSettings

Get MQTT topic configuration for light.

**Security**: IS_AUTHENTICATED

**Response** (200 OK):

```json
{
  "unique_id": "light-abc123",
  "name": "ESP Light",
  "mqtt_path": "homeassistant/light/esp_light"
}
```

#### POST /rest/brokerSettings

Update MQTT topic configuration.

**Security**: IS_AUTHENTICATED

**Request**: Same structure as GET response

#### GET /rest/weightForwarder

Get weight stream forwarder configuration and status.

**Security**: IS_AUTHENTICATED

**Response** (200 OK):

```json
{
  "protocol": 0,
  "target_url": "http://192.168.1.50:8080/weight",
  "ws_url": "ws://192.168.1.50:8080/ws",
  "mqtt_topic": "remote/device/weight",
  "ble_service_uuid": "12340000-e8f2-537e-4f6c-d104768a1234",
  "ble_char_uuid": "12340001-e8f2-537e-4f6c-d104768a1234",
  "enabled": true,
  "display_mode": false,
  "auth_username": "",
  "auth_password": "",
  "connected": true,
  "last_error": "",
  "last_forward_time": 1234567890
}
```

**Field Descriptions**:

- `protocol`: Forward protocol (0=HTTP POST, 1=WebSocket Client, 2=MQTT, 3=BLE Client)
- `target_url`: HTTP POST endpoint URL (e.g. `http://192.168.3.100/rest/display` for display device)
- `ws_url`: WebSocket client endpoint URL
- `mqtt_topic`: MQTT publish topic
- `ble_service_uuid`: Remote BLE service UUID to connect to
- `ble_char_uuid`: Remote BLE characteristic UUID to write to
- `enabled`: Master enable/disable toggle
- `display_mode`: Data format toggle (false=standard JSON, true=16-char LCD format)
- `auth_username`: Optional username for HTTP target when it requires login (e.g. display device returns 401)
- `auth_password`: Optional password for HTTP target; used to obtain JWT via target's `/rest/signIn`
- `connected`: Current connection status to remote device
- `last_error`: Most recent error message (empty if no error)
- `last_forward_time`: Timestamp of last successful forward (millis)

**HTTP target authentication**: When `target_url` points to a protected endpoint (e.g. a display device's `/rest/display`), set `auth_username` and `auth_password` to the target device's admin credentials. The forwarder will sign in to the target's `/rest/signIn`, obtain a JWT, and send `Authorization: Bearer <token>` with each POST. On 401 it re-logs in and retries once.

**Protocol Values**:

- `0` - HTTP POST: Posts JSON to `target_url` on each weight update
- `1` - WebSocket Client: Connects to `ws_url` and streams JSON
- `2` - MQTT: Publishes JSON to `mqtt_topic` (requires FT_MQTT=1)
- `3` - BLE Client: Connects to remote BLE device and writes JSON to characteristic (requires FT_BLE=1)

**Display Mode**:

- `false` (Standard): `{"last_line":"...", "weight":"...", "timestamp":123}`
- `true` (LCD): `{"line1":"Weight: 12.5 kg ", "line2":"..."}`  (16 chars per line, padded/truncated)

**Note**: Protocol availability is controlled by feature flags. If `FT_MQTT=0`, MQTT protocol is not selectable. If `FT_BLE=0`, BLE Client protocol is not selectable.

#### POST /rest/weightForwarder

Update weight forwarder configuration.

**Security**: IS_AUTHENTICATED

**Request**:

```json
{
  "protocol": 1,
  "ws_url": "ws://192.168.1.100:3000/weight",
  "enabled": true,
  "display_mode": true
}
```

**Response**: Same as GET

**Behavior**:

- Protocol switch is handled automatically (previous protocol resources cleaned up)
- Configuration persists to flash on update
- Automatic reconnection for WebSocket and BLE protocols
- Rate limited to max 10 forwards per second
- Skips forwarding if WiFi disconnected
- Errors are logged to `last_error` field and forwarding continues

### W-Soft: pack sizes from the Hub (Hub ADR 0012, 0013)

The other W-Soft board routes are listed on the board's Information tab and described in
`docs/WSOFT-WAVESHARE43.md`, `docs/WSOFT-CYD28.md` and `docs/READER-WRITER-SETUP.md`; their JSON is
mirrored in `interface/src/project/wsoft/types.ts`. This section covers the pack sizes a Hub sets for
one scale: up to 8 Hub products with their own limits, an auto switch, a steady time and who packs
there. The board picks the size for each load. A bag that stood still for the steady time counts, and is
saved by itself when it comes off the scale (Hub ADR 0013): inside a size as a pack, outside every size as
a miss. Off on every scale until an admin switches it on at the Hub. One part works with the switch off: a packer
set in "Who packs here" goes on the scale's saves (see Behavior). Every W-Soft board.

#### GET /rest/wsoftPacking

The pack sizes the Hub set for this scale, what the board does with them, and the packs it counted per
size and the misses since it started. Read-only: the sizes are set on the Hub's page for the scale. The Live tab's
Pack sizes card shows this.

**Security**: IS_AUTHENTICATED

**Response** (200 OK):

```json
{
  "active": true,
  "auto": true,
  "steady_s": 3,
  "sizes": [
    { "code": "BAG1KG", "name": "1 kg bag", "target_g": 1000, "low_g": 980, "high_g": 1050, "count": 120 },
    { "code": "BAG3KG", "name": "3 kg bag", "target_g": 3000, "low_g": 2970, "high_g": 3100, "count": 40 },
    { "code": "BAG5KG", "name": "5 kg bag", "target_g": 5000, "low_g": 4950, "high_g": 5150, "count": 7 }
  ],
  "misses": { "low": 2, "high": 1 },
  "packer": { "code": "P001", "name": "Thandi" },
  "current": "BAG1KG",
  "last_ok_s": 12,
  "hub_has_packing": true
}
```

**Field Descriptions**:

- `active`: auto pack mode now: `auto` is on and the board holds at least one size
- `auto`: the Hub's switch ("Count pack sizes automatically")
- `steady_s`: seconds (1 to 9) the weight must stand still before a bag counts. It is saved when it comes
  off (see Behavior)
- `sizes`: at most 8, in the Hub's order, limits in whole grams (`1 <= low_g <= target_g <= high_g <= 99999999`);
  no two ranges share a gram. `count` = packs this board saved in that size since it started, overrides
  included (RAM only; the Hub's reports keep every pack)
- `misses`: bags this board saved outside every size since it started (Hub ADR 0013): `low` too light,
  `high` too heavy against the nearest size. RAM only: a restart or a pairing change clears them. They stay
  when the Hub changes the sizes (a size that goes takes its `count` with it, not the misses). The Hub's
  Packers report counts them per packer per day. A board without lift-off saves does not send it
- `packer`: who packs here, set on the Hub; `null` = nobody. Used with `auto` off too (see Behavior)
- `current`: code of the size the board picked for the weight now; `null` when none
- `last_ok_s`: seconds since the last good fetch from the Hub; `null` when none since the board started
- `hub_has_packing`: `false` after the Hub answered 401, 403 or 404. A Hub without pack sizes answers 403
  (`MISSING_REQUEST_HEADER`). The board asks again after 10 minutes

**Behavior**:

- In auto pack mode each reading takes the first size whose `low_g`..`high_g` holds the net weight (limits
  included, the same exact maths as a Hi-Lo check). With none, it takes the size with the nearest target
  (a tie goes to the earlier size), which is then LOW or HIGH: the light shows orange or red. A bag that
  stands still there is saved as a miss when it comes off (below). A miss is judged against the nearest size
  only, so a bigger bag lifted before it is full can count as a heavy miss of a smaller size.
- A load outside every size can still be saved by hand. In auto pack mode a bag there gets the notice `OUTSIDE
  HI-LO LIMITS`, "Fix it or it counts as a miss" (on the screen and the web page; a load that is not a bag,
  below, gets no such notice because it never counts by itself). A second Save tap within 5 s on
  the same weight (on the board's screen, on its web page through `POST /rest/wsoftSave`, or on a Writer) still
  saves it as an operator override: a pack saved by force. It is stamped with the nearest size's code, `state`
  `LOW` or `HIGH` and `tolerance.operator_override: true`. This board's `count` and the Hub's reports (daily
  and packers) count it under that size, marked as an override.
- On this board the light, the relays, the screen, the Control room and the save all use that one pick.
- A Writer does not. It follows the feed's `product`, which stays the weigh board's Hi-Lo pick (or none). So in
  auto pack mode a Writer shows the Hi-Lo product, not the pack size. Its notice band still shows the weigh
  board's save messages (outside limits, no bags, no packer), and in auto pack mode those come from the pack
  sizes. For outside the limits it keeps the second-tap words (a Writer with no pack sizes of its own): two
  taps there still save an override. Do not use a Writer as the packer's light.
- The light and the relays show the weight zone only, not a stopped save. Green means the weight is in a size
  now, not that the bag counted: keep the bag on until it has stood still for `steady_s` (the screen says READY
  IN 3, 2, 1, then LIFT TO SAVE). A steady pack inside a size shows green but is not counted while its save is
  stopped by: no packer or no bags left (bag tracking on), 32 packs waiting to be sent (Wi-Fi or Hub down), no
  clock (a restart with no internet time and no Hub), or no 0 on the scale since the last save. The signs are
  the board's own screen (its notice band, on a board that has one), its web page (Live tab), the Hub's Control
  room while the board reaches the Hub, and the Hub's IDLE warning after 10 minutes with no weighing, once the
  scale has saved one (OFFLINE when the board cannot reach the Hub).
- Lift-off saves (Hub ADR 0013). A bag counts when it has stood still for `steady_s` (also with the Auto save
  switch off) with nothing stopping a save, but it is not saved then. The board keeps it in RAM and saves it
  when it comes off: the next live reading of 0 or less. The weighing carries the weight, the time, the size,
  the tare, the packer and the batch of the moment it counted, never those of the empty scale. A bag filled on
  that stands still again replaces it: the last steady weight wins, so a pause part way up no longer counts
  as a smaller bag. A bag that stays still counts once for that still spell. While a bag inside a size waits,
  the board says LIFT TO SAVE (save notice `LIFT`, an info: no notice band). The scale must read 0 between
  bags, as before. A Save tap saves the load on the scale at once, as before (also the second-tap override),
  and the bag that waited is then not saved again.
- While it stands still, a pack that waits stays a pack, as Auto save would have saved it at that moment. New
  limits from the Hub that put its weight outside the size do not undo it. A miss that waits is judged again
  when its Hi-Lo state changes while it stands still: a top-up inside the RS485 stable range, or new limits
  from the Hub. The new verdict replaces it at once (a pack or a miss, with the time of that moment). A lost
  poll or a short signal gap keeps the bag that waits (the same weight, time and stamp) when the weight
  comes back the same: within the RS485 stable range, or exactly the same on RS232, a load cell or a range
  of 0. A different weight is a new steady weight; "the same" is judged from where the scale settled, so one
  noisy reading near the old weight never makes a bag that moved the same bag. While the weight stays the same, a hold that started since
  then (no packer, no bags left, an alarm) never drops the bag that waits, also when it stops a new verdict
  from replacing it: the bag is saved as it counted, unless the hold clears first while it is still on.
- A bag outside every size (LOW or HIGH against the nearest size) that stood still is saved the same way, as
  a miss: an ordinary weighing whose `hi_lo` has `state` `LOW` or `HIGH`, the nearest size's code and
  limits, `tolerance.source` `"hub-packing-v1"` and no `operator_override`. A miss uses no bag. It counts in
  `misses` here; the Hub's Packers report counts it per packer per day. Fix a bag on the scale: a bag that
  stood still outside every size for `steady_s` and is then taken off to fix it counts as a miss, and the fixed
  bag counts again, as a pack, when it stands still.
- Not a bag: a load inside no size and lighter than half the nearest size's target (an empty bag, an empty
  scoop, a hand) never counts by itself, gets no `OUTSIDE HI-LO LIMITS` notice (the light still shows its zone), and
  never drops a bag that waits to come off. This is about a light load on
  its own, for example an empty scoop left on after the bag came off: the board then says TAKE THE LOAD OFF, a
  Save tap is refused, and the bag that waited is saved at the 0. Anything set down WITH a bag that waits is
  one load with it: if it stands still for `steady_s`, it is a new steady weight and replaces that bag, often
  as a miss. Lift the bag off before you put anything else on the scale. A load of half the nearest size or
  more (a full scoop, a tub of product, two small bags together) that stands still counts as a bag: it is
  saved when it comes off, as a miss unless its weight is inside a size.
- Dropped, never saved: when a newer steady weight (not the same weight as the bag that waits, see above)
  stands still but cannot be saved (no packer or no bags left with bag tracking on, no clock, an alarm, the
  RS485 setup's blanking or below Min; "not steady yet" only waits), when auto pack mode goes off (the Hub's
  switch, the sizes removed, a pairing change), when a Save tap saves the load, and at a restart (RAM only). A
  Writer never has a bag that waits. While the board runs, each drop but the tap's is logged:
  `WEIGH lift-off: the bag that waited was dropped, not saved (<why>)`. `<why>` is `auto pack mode is off or
  has no size for this weight`, `memory full`, or `the newer weight cannot be saved: <the save words>` (for
  example `Tap packer name`).
- A full outbox (32 weighings waiting) never loses a bag that waits: a bag only waits while there is room, and
  only a save adds to the outbox. The board still checks at the lift, as a guard (`memory full` above). What
  holds the scale at that 0 (a hold, the packer check, an alarm, the clock) does not stop the save: it was all
  checked when the bag counted. A 0 with no live signal is not a lift-off. A bag lifted while the signal was
  lost is saved at the first live 0 after the signal comes back, if the scale reads 0 then. The log says
  `LIFT-OFF PACK` or `LIFT-OFF MISS LOW` / `HIGH` on each such save.
- Known limits: a bag lifted before its last weight stood still is saved with the last weight that did (a
  quick lift after a pause at 1 kg still counts 1 kg; a pause just under a size and then a quick top-up counts
  a miss). With an RS485 stable range, a pack topped up inside that range keeps the weight it counted with. A
  counted bag lifted off until the scale reads 0 and put back counts again. With bag tracking on, each pack
  uses one of the packer's issued bags, so a bag counted twice makes the scale stop one bag early (NO BAGS
  LEFT) while the packer still holds an empty bag. The Hub's report does not flag it: check for a spare empty
  bag when a packer runs out early. A quick swap where the scale never reads 0 loses one of the two bags: a
  new bag within the RS485 stable range of the waiting bag's weight (exactly the same weight on a range of 0)
  is taken as that bag, so the weighing keeps the earlier time and packer; any other new bag replaces it. A
  signal gap in which the waiting bag comes off and a new bag goes on works the same way. A restart while a
  bag waits loses it. Misses take room among the 32 unsent weighings too.
- While it is on it wins over the picked Hi-Lo product and over the board's own Pack-Size Auto-Save (Settings).
  With it off, both work as before.
- The packer works with the switch off too. A packer set in "Who packs here" is stamped on every save
  (`packer_id` / `packer_name`). With bag tracking on, packers signed in on this scale come first (on the
  screen, or over USB with `PACKER IN`, also when the board checked the PIN itself because the Hub was
  away): while any is signed in here, the one selected on the strip gets the packs. With none selected (after
  a restart, or when the strip drops a packer after 5 minutes without a save, tap or sign-in by that packer)
  the save waits for "Tap packer name" as before. The Hub's packer stands in only while nobody is signed in
  on this scale, so those saves no longer stop for "Tap packer name".
- Signed in here stays true through a break and a restart: the board remembers every sign-in on this scale in
  flash (NVS `packers`, key `local`: a short form, a few dozen bytes for a few packers, with the pairing key id
  it was written under; at a start with another pairing, or none, the board forgets them, also when the wipe at
  the pairing change failed). It ends when the packer signs out on this scale, or when a pull of this scale
  shows them signed in on another scale (the Hub says so only while that session is still open) or no longer an
  active packer. So a packer who walks off without signing out stays signed in here (saves here wait for a tap)
  until they sign out here, or this scale pulls while they are signed in on another scale. It remembers every
  packer in the packer list: nobody is forgotten to make room, also when the 8-slot strip is full (round 6). A
  write of this list that fails (a full flash) is tried again at once, then 10 s later, the wait doubling up to
  10 minutes (not faster, to spare the flash), until one works. A packer the Hub makes a floor manager leaves
  the strip at the next pull (floor managers never pack). With a packer set in "Who packs here", the strip gets
  the remembered packers back (not selected) at each pull and when the packer is set (at a start, only once
  the board has checked the pairing they were written under: round 7). A screenless scale shows
  its strip only in the copy of its screen on the Live page (a tap there is a tap on the scale); over USB,
  `PACKER USE <code>` puts a remembered packer back and selects them (only while a packer is set in "Who packs
  here"; with nobody set, `PACKER IN` again), and `PACKER OUT <code>` signs them out here (once nobody is
  signed in here, the Hub's packer takes over).
- Only a sign-out on this scale hands it to the Hub's packer. When a pull takes the last packer signed in here
  away (signed in on another scale, or no longer an active packer) while a packer is set in "Who packs here",
  saves wait for "Tap packer name" (on a screenless scale: in the Live page's copy of its screen, or `PACKER IN`
  / `PACKER USE` over USB) until a packer signs in or is chosen here. That wait is kept in flash with the list (a restart keeps it) and stays when the Hub sets
  another packer. The Hub never hears a sign-in the board checked offline, so an older session of that packer on
  another scale would otherwise hand this scale's packs to the Hub's packer without anyone seeing it (round 6).
  It logs `PACKERS the Hub took the last packer signed in here away: saves wait for a packer to sign in here`.
- A sign-out on this scale (`PACKER OUT`, or SIGN OUT on the screen) counts at once, also while the Hub is away.
  The board sends it to the Hub as soon as it can, before it fetches the packer list again. Until a pull shows
  the Hub heard it, a Hub that still has that packer signed in here is not believed, and after a restart the
  board asks the Hub again. So the Hub coming back never signs the packer in here again. The board keeps every
  such sign-out (room for the whole packer list), however many packers sign out while the Hub is away. A
  sign-in on this scale that the board checks itself (the Hub away: `PACKER IN`, or the PIN pad) drops that
  packer's sign-out still waiting to be sent, so the Hub never signs out a packer who is signed in here again
  (round 7). The board checks again right before it sends a sign-out and drops it when that packer is signed
  in here again. One already on its way cannot be called back: the Hub then shows them signed out, as for any
  sign-in it never heard.
- Bags left: a pull's packer list counts only the weighings the Hub has. When the board takes the list it takes
  the bags of its saves not sent yet off again (stamped with that batch and counted: PASS, an override, or no
  Hi-Lo), and a save queues its weighing before its bag comes off, so a pull never gives back a bag a save here
  used (round 7). At worst the board counts a bag too few until the next pull after that weighing is sent (a
  save landing while a pull is taken, or a Hub answer lost on the way), never one too many.
- The Hub's packer is not on the strip or the PACKER tile (those show packers signed in on this scale only);
  the packer list marks the packer whose bags count ACTIVE (a tap on "NO BAGS LEFT" opens the list at its first
  page of 6: with more packers, page on to find it).

#### Hub pull: POST /api/v1/ingest/packing (contract P1)

How the board fetches its pack sizes. The board asks; the Hub never connects to the board.

- **When**: once the Hub is online after a start, then 60 s after a good answer, 15 s after a failure, and
  10 minutes after a 401, 403 or 404. A Hub without this route answers 403 `MISSING_REQUEST_HEADER` (its
  login wall wants a header that boards never send), so that is how the board learns the Hub has no pack
  sizes; it logs `HUB packing not on this Hub (status=403), retry in 10 min` once per back-off.
- **Request**: signed like every board request (prefix `scale-models-hub-v1`, headers `X-ScaleModels-Key-Id`,
  `X-ScaleModels-Timestamp`, `X-ScaleModels-Nonce`, `X-ScaleModels-Signature`), `Content-Type: application/json`,
  body exactly `{}`. The Hub refuses any other body (400 `INVALID_PACKING_REQUEST`).
- **Answer** (200): signed under `scale-models-hub-packing-v1` with the Hub's timestamp and the request's key id
  and nonce, `Content-Type: application/json`, keys in this order (one line on the wire):

```json
{"auto":true,"steady_s":3,
 "sizes":[{"code":"BAG1KG","name":"1 kg bag","target_g":1000,"low_g":980,"high_g":1050}],
 "packer":{"code":"P001","name":"Thandi"}}
```

  With nothing set for the scale: `{"auto":false,"steady_s":3,"sizes":[],"packer":null}`. The Hub re-checks the
  sizes at every pull: a size whose product or limits were deleted, or whose range now overlaps an earlier
  size, is left out; `packer` is `null` when nobody is set or the packer can no longer be sent (inactive, a floor
  manager, deleted).
- **Checks on the board**: the signature first, then a strict parse: exactly these four keys; `auto` true or false;
  `steady_s` a whole number 1 to 9; at most 8 sizes, each with the Hi-Lo product rules plus `1 <= low_g` and
  `high_g <= 99999999`; no code twice; no two ranges that share a gram; `packer` `null` or exactly `code`
  (`[A-Za-z0-9_.-]{1,32}`) and `name` (a long name is cut, never refused; a double quote, backslash or control
  character in it is stamped as a single quote, a slash or a space). Anything else and the whole answer is
  refused; the board keeps what it had.
- **Kept**: in NVS namespace `packing`, one key `cfg` that holds the version, the sizes and the pairing key id
  the answer was signed for, written when it changed, so the sizes keep working while the Hub is away. A write
  that failed is tried again 1, 2, 4 ... pulls later (at most about an hour apart: on a full flash each try
  erases a flash sector). A version, sizes and key id from two writes are never mixed. NVS writes the new value
  before the old one goes, so a write cut short (power) keeps the last copy; one that fails on a full flash
  usually does too, but ESP-IDF's clean-up after it can take the old copy with it, and the board then starts
  with no pack sizes (never wrong ones) until its Hub answers a pull. A pairing change
  wipes it, the Hub's packer, the counts and the packers this board remembers as signed in or out here too:
  Connect or Disconnect on the board's Hub page, `HUB SAVE` with a pairing code over USB, or `HUB CLEAR` over
  USB. The board restarts with nothing set until its Hub answers a pull. At every start the board also checks
  the stored key id against its pairing: sizes from another pairing (or none), or a copy that is not whole or
  not this build's, are cleared, so they never come back, even if a wipe failed or a `HUB PAIR` was not
  followed by `HUB SAVE`. An emptied namespace counts as nothing stored.
- **On the weighing**: no new keys. The size rides in the existing `hi_lo` block (`product_code` = the size's code,
  with its limits) and its `tolerance.source` is `"hub-packing-v1"` (a picked Hi-Lo product says `"hub-hilo-v1"`).
  A bag saved as it came off (Hub ADR 0013) has `committed_at` = the moment it counted and `auto_saved` true; a
  miss has `state` `LOW` or `HIGH` and no `operator_override`.
  The packer goes in the existing `packer_id` / `packer_name`: with bag tracking on, the packer selected on
  this scale wins (and with packers signed in here but none selected, or after a pull took the last one away,
  the save waits for a tap, or `PACKER IN` / `PACKER USE` over USB); otherwise the Hub's packer is used, also
  with `auto` off. With bag tracking on, the
  packer, their name and their open batch are taken in the same step as the bag check, and so is bag tracking
  on or off: a pull that changes the packer list or that switch just before the weighing is stored never
  changes or drops the stamp (round 7). The weighing is always stored. The board counts the bag off the stamped
  batch only: if a pull swapped in another batch for that packer meanwhile, this board counts it off neither
  (the new batch keeps its bags), and the Hub counts it on the stamped batch when the weighing arrives.
- **Golden vector**: `test/test_wsoft_packing/hub-packing-v1-fixtures.json`, byte-identical with the Hub's
  `server/test/fixtures/hub-packing-v1-fixtures.json`. Never regenerate it.
- **Old and new**: an old board never sends this request, and its other exchanges with the Hub did not change. A
  new board on an old Hub gets 403 (`MISSING_REQUEST_HEADER`) and asks again after 10 minutes. Lift-off saves
  (Hub ADR 0013) changed no exchange: a miss is an ordinary weighing, which a Hub without the Misses column
  stores and shows as a LOW or HIGH Hi-Lo check. A board before lift-off saves keeps saving at the steady moment
  and sends no misses.

## WebSocket Endpoints

**Base Path**: `/ws/`

**Protocol**: WebSocket (ws:// or wss://)

**Authentication**: Applied at connection time via filter

### Message Format

**Client ID Message** (Server → Client on connect):

```json
{
  "type": "id",
  "id": "websocket:12345"
}
```

**Payload Message** (Bidirectional):

```json
{
  "type": "payload",
  "origin_id": "http",
  "payload": {
    /* state data */
  }
}
```

### WebSocket Endpoints

#### /ws/ledExample

Real-time LED state synchronization.

**Security**: IS_AUTHENTICATED

**Payload Format**:

```json
{
  "led_on": true
}
```

**Behavior**: Bidirectional - changes from any source (REST, MQTT, BLE, WebSocket) are broadcast to all WebSocket clients.

#### /ws/serial

Real-time serial data streaming.

**Security**: IS_AUTHENTICATED

**Payload Format**:

```json
{
  "last_line": "Weight: 12.5 kg",
  "weight": "12.5",
  "timestamp": 12345678
}
```

**Behavior**: Server → Client only. New lines from Serial2 are automatically pushed to all connected clients.

**Flow**:

1. Client connects
2. Server sends client ID
3. Server sends current state
4. Client can send updates (bidirectional)
5. Server broadcasts changes to all clients

#### /ws/uartMode

Real-time UART mode change notifications.

**Security**: IS_AUTHENTICATED

**Message Format**:

```json
{
  "mode": "live"
}
```

**Direction**: Server → Client (broadcast on mode change)

#### /ws/weightForwarder

Real-time weight forwarder status and configuration streaming.

**Security**: IS_AUTHENTICATED

**Payload Format**:

```json
{
  "protocol": 1,
  "target_url": "http://192.168.1.50:8080/weight",
  "ws_url": "ws://192.168.1.50:8080/ws",
  "mqtt_topic": "remote/device/weight",
  "ble_service_uuid": "12340000-e8f2-537e-4f6c-d104768a1234",
  "ble_char_uuid": "12340001-e8f2-537e-4f6c-d104768a1234",
  "enabled": true,
  "display_mode": false,
  "connected": true,
  "last_error": "",
  "last_forward_time": 1234567890
}
```

**Behavior**: Bidirectional - client can update configuration, server broadcasts status updates (connection state, errors, last forward time).

**Usage**:

- **Client → Server**: Send configuration updates (same as POST /rest/weightForwarder)
- **Server → Client**: Automatic updates when connection status changes, errors occur, or configuration is modified
- **Frequency**: Updates pushed on every connection state change, error, or successful forward

#### /ws/diagnostics

Real-time UART diagnostic test updates.

**Security**: IS_AUTHENTICATED

**Payload Format**:

```json
{
  "loopback": {
    "enabled": true,
    "status": "pass",
    "tx_count": 142,
    "rx_count": 142,
    "error_count": 0,
    "success_rate": 100.0,
    "last_test": "TEST:142",
    "last_received": "TEST:142",
    "uptime_seconds": 14
  },
  "baud_scan": {
    "enabled": false,
    "status": "found",
    "detected_baud": 9600,
    "current_index": 3,
    "current_baud": 9600,
    "test_packets": 5
  },
  "signal_quality": {
    "enabled": false,
    "status": "complete",
    "quality_percent": 98,
    "total_packets": 1000,
    "sent_packets": 1000,
    "received_packets": 980,
    "avg_latency_ms": 0.52,
    "jitter_ms": 0.08,
    "error_count": 20,
    "progress": 100.0
  }
}
```

**Behavior**: Bidirectional - client can start/stop tests, server broadcasts real-time test updates.

**Usage**:

- **Client → Server**: Send `{"loopback_enabled": true}` to start loopback test
- **Server → Client**: Automatic updates every time test state changes (new packet sent/received)
- **Frequency**: Updates pushed on every test event (100ms for loopback, varies for other tests)

## MQTT Topics

### Topic Structure

Projects define their own MQTT topic structure. The framework provides two example patterns:

#### LED Example Topics (Bidirectional)

**Base Path**: Configured in project settings (e.g., `homeassistant/light/{unique_id}`)

**Topics**:

- `{mqtt_path}/config` - Home Assistant discovery
- `{mqtt_path}/state` - Device publishes state updates
- `{mqtt_path}/set` - Device subscribes to commands

#### Serial Example Topics (Publish-Only)

**Base Path**: `weighsoft/serial/{unique_id}`

**Topics**:

- `weighsoft/serial/{unique_id}/data` - Device publishes serial lines

**Example**:

```
Topic: weighsoft/serial/a4e57cdb7928/data
Payload: {"last_line":"Weight: 12.5 kg","weight":"12.5","timestamp":12345678}
```

### Home Assistant Discovery

**Topic**: `{mqtt_path}/config`

**Payload** (Published by device):

```json
{
  "name": "ESP Light",
  "unique_id": "light-abc123",
  "cmd_t": "homeassistant/light/esp_light/set",
  "stat_t": "homeassistant/light/esp_light/state",
  "schema": "json",
  "brightness": false
}
```

**Retention**: Retained message

**QoS**: 0

### State Topic

**Topic**: `{mqtt_path}/state`

**Payload** (Published by device):

```json
{
  "state": "ON"
}
```

**Retention**: Retained message

**QoS**: 0

**Frequency**: On state change

### Command Topic

**Topic**: `{mqtt_path}/set`

**Payload** (Subscribed by device):

```json
{
  "state": "OFF"
}
```

**QoS**: 2 (exactly once)

**Response**: Device publishes updated state to state topic

## BLE Characteristics

When BLE is enabled (`FT_BLE=1`), services expose characteristics for wireless communication.

### LED Example BLE Service

**Service UUID**: `19b10000-e8f2-537e-4f6c-d104768a1214`

**Characteristic UUID**: `19b10001-e8f2-537e-4f6c-d104768a1214`

**Properties**: READ | WRITE | NOTIFY

**Value Format**: UTF-8 JSON string

```json
{"led_on":true}
```

**Usage**:

- READ: Get current LED state
- WRITE: Change LED state (triggers notifications to all subscribers)
- NOTIFY: Receive updates when state changes from any source

### Serial Example BLE Service

**Service UUID**: `12340000-e8f2-537e-4f6c-d104768a1234`

**Characteristic UUID**: `12340001-e8f2-537e-4f6c-d104768a1234`

**Properties**: READ | NOTIFY

**Value Format**: UTF-8 JSON string

```json
{"last_line":"Weight: 12.5 kg","weight":"12.5","timestamp":12345678}
```

**Usage**:

- READ: Get last received serial line and extracted weight
- NOTIFY: Receive updates as new lines arrive from Serial2

**Note**: Read-only - no WRITE property (data flows from hardware only)

## HTTP Status Codes

| Code | Meaning | Usage |
|------|---------|-------|
| 200 | OK | Successful request |
| 400 | Bad Request | Invalid JSON or parameters |
| 401 | Unauthorized | Missing or invalid JWT token |
| 403 | Forbidden | Insufficient permissions |
| 404 | Not Found | Endpoint doesn't exist |
| 500 | Internal Server Error | Backend error |

## Security Headers

### JWT Token Format

**Header**:

```
Authorization: Bearer eyJ0eXAiOiJKV1QiLCJhbGciOiJIUzI1NiJ9...
```

**JWT Payload**:

```json
{
  "username": "admin",
  "admin": true,
  "exp": 1705334400
}
```

**Signature**: HMAC-SHA256 with JWT secret from security settings

### CORS Headers

When `ENABLE_CORS` is defined:

```
Access-Control-Allow-Origin: *
Access-Control-Allow-Headers: Accept, Content-Type, Authorization
Access-Control-Allow-Credentials: true
```

## Error Response Format

**Standard Error Response**:

```json
{
  "message": "Error description"
}
```

**Validation Error Example**:

```json
{
  "message": "Invalid SSID length"
}
```

## Rate Limiting

No built-in rate limiting. Consider network-level protection for production deployments.

## Best Practices

### For API Consumers

1. **Always check HTTP status codes**
2. **Handle 401 responses** by refreshing token or re-authenticating
3. **Include JWT token** in Authorization header for protected endpoints
4. **Use WebSocket for real-time data** instead of polling REST endpoints
5. **Validate input** before sending to API
6. **Handle network errors** gracefully with retry logic

### For API Implementers

1. **Return appropriate HTTP status codes**
2. **Use StateUpdateResult::ERROR** for validation failures
3. **Implement JsonStateReader/Updater** with validation
4. **Check origin ID** in update handlers to prevent loops
5. **Use authentication predicates** appropriately
6. **Document custom endpoints** following this format

## Next Steps

- [SEQUENCE-DIAGRAMS.md](SEQUENCE-DIAGRAMS.md) - See API flows
- [DATA-FLOWS.md](DATA-FLOWS.md) - Understand data movement
- [SECURITY.md](SECURITY.md) - Security implementation
- [EXTENSION-GUIDE.md](EXTENSION-GUIDE.md) - Add custom endpoints
