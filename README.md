# d1singleled
Use a Wemos D1 mini to switch a single LED (or a small LED group) over MQTT
through a relay. At the moment, no effects or such are implemented.

## Hardware
The board, schematic, parts list and wiring are documented in
[HARDWARE.md](HARDWARE.md).

Per default (see the `config.h` file), the following pins are used:

| Pin | Connected to | Comment |
|-----|--------------|---------|
| D8  | Relay driver | Digital output switching the relay through an NPN transistor. Output is 3.3V. |

Remember that you also have to supply power to your D1 Mini.

## Building
The project uses [PlatformIO](https://platformio.org/).

1. Copy `src/config.h.example` to `src/config.h` and fill in WiFi and MQTT settings.
2. Build and upload: `pio run -t upload`
3. Optional serial output: uncomment `#define DEBUG` in `config.h`, then `pio device monitor`.

An older `config.h` without the new settings still builds. It uses the default
connection timings and does not restore the state after a reboot.

## Configuration
See the `config.h.example` file, which has to be copied to `config.h` to be used.

| Setting | Default | Meaning |
|---------|---------|---------|
| `LED_PIN` | `D8` | Output pin |
| `RESTORE_STATE` | enabled | Restore the last state from the retained state topic after a reboot |
| `STATE_RESTORE_TIMEOUT` | 3000 ms | How long to wait for that retained state |
| `MQTT_RECONNECT_INTERVAL` | 5000 ms | Time between MQTT reconnect attempts |
| `MQTT_WIFI_RESET_AFTER` | 5 min | Force a WiFi reconnect after this long without MQTT |
| `MQTT_RESTART_AFTER` | 15 min | Restart the ESP after this long without MQTT |

## MQTT interface
`MAC` is the device's MAC address, e.g. `AA:BB:CC:DD:EE:FF`.

### Discovery
On every (re)connect it publishes the current firmware version to
`/d1singleled/discovery/MAC` (retained).

### Last will
It sets its last will to `/d1singleled/lastwill/MAC` with the MAC as message.
This message is retained and cleared again when the device connects.

### Control the LED
It subscribes to two topics and listens for the payloads `on` and `off`
(not case-sensitive):
* `/d1singleled/all`
* `/d1singleled/MAC`

Sending the state the output already has does nothing, so the relay only
clicks on a real change.

### State
After every change, and after every reconnect, it publishes `on` or `off` to
`/d1singleled/state/MAC` (retained). Use this to check whether a command
actually arrived.

With `RESTORE_STATE` enabled, the device reads this retained message once after
booting and restores the output. If a command arrives first, the command wins.
If no retained state arrives within `STATE_RESTORE_TIMEOUT`, the output stays
off.

## Connection handling
* MQTT reconnects are attempted every 5 seconds instead of in a tight loop.
* If a publish is only partly sent, the connection is dropped and rebuilt
  cleanly. Otherwise the broker sees a malformed packet.
* After 5 minutes without MQTT, WiFi is reconnected. After 15 minutes, the ESP
  restarts.
* Reconnecting never changes the output. Only a reboot does, and with
  `RESTORE_STATE` the output comes back as it was.

## Changelog
### 0.2
* Fixed topic buffer overflows (uninitialised and too-short topic buffers).
* Fixed writing a terminator past the end of the MQTT payload buffer.
* Ported the connection handling from
  [d1doorbellmqtt](https://github.com/oxivanisher/d1doorbellmqtt): publish error
  handling, throttled reconnects, keepalive, WiFi reset and restart fallback.
* Added the state topic and optional restore after reboot.
* The output only switches on a real change.
* Hardware revision 2, see [HARDWARE.md](HARDWARE.md).

### 0.1
* Initial version.
