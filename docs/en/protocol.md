# Protocol between home automation and display, version 3

The display knows no rooms. It receives a **plan** (floors, rooms, elements), builds its pages from it and shows the **states**. `<p>` is the topic prefix, for example `wall-display`. All field names and values are English, the texts on the display are German or English (`lang`). JSON in UTF-8, at most 2048 bytes per message.

## Topics

| Topic | Direction | Content |
|---|---|---|
| `<p>/hello` | display to home | `all`: please send plan and all states. `state`: only all states |
| `<p>/plan` | home to display | overview: language, floors, rooms |
| `<p>/plan/<room>` | home to display | elements of one room, one message per room |
| `<p>/state/<room>` | home to display | states of one room |
| `<p>/state/weather` | home to display | weather for the home page |
| `<p>/theme` | home to display | colours of the pages, see below. Since firmware 0.14.0 |
| `<p>/reboot` | home to display | restarts the display, see below. Since firmware 0.15.0 |
| `<p>/alive` | home to display | sign of life, any content, every 60 seconds |
| `<p>/command` | display to home | list of commands |
| `<p>/info` | display to home | address, firmware version, debug state, see below |
| `<p>/debug` | home to display | switches the debug access on or off, see below |
| `<p>/test` | home to display | starts the self test or presses one key, see below |
| `<p>/test_report` | display to home | results of the self test |
| `<p>/status` | display to home | `online` / `offline` (last will) |

Nothing has to be retained. Order after `hello` = `all`: theme, overview, all rooms of the plan, then all states, weather and one `alive`. If the plan changes, the home sends it again on its own. States are sent on every change.

## Plan

`<p>/plan`
```json
{"v":3,"rev":"7f3a","lang":"de","start":"study","monitor":true,
 "floors":[{"id":"ground","name":{"de":"Erdgeschoss","en":"Ground floor"}},{"id":"first","name":{"de":"1. Stock","en":"First floor"}}],
 "rooms":[{"id":"study","name":{"de":"Arbeitszimmer","en":"Study"},"floor":"first"},{"id":"bedroom","name":{"de":"Schlafzimmer","en":"Bedroom"},"floor":"first"}]}
```
`<p>/plan/bedroom`
```json
{"v":3,"rev":"7f3a","elements":[
 {"type":"light","name":{"de":"Decke","en":"Ceiling"},"field":"ceiling","device":"Bedroom_Light"},
 {"type":"climate","name":{"de":"Klima","en":"Climate"},"field":"climate","device":"Bedroom_Climate"},
 {"type":"shutter","name":{"de":"Rollade","en":"Shutter"},"field":"shutter","device":"Bedroom_Shutter"}]}
```

| Field | Meaning |
|---|---|
| `v` | protocol version, here 3 |
| `rev` | id of the plan content, 1 to 16 characters, e.g. a checksum. Same in all messages of one plan. Must change when the content changes, `lang` included |
| `lang` | `de` or `en`, language of all texts on the display |
| `start` | optional. Ignored since firmware 0.3.2, rooms are chosen from the list |
| `monitor` | `true`: there is also `<p>/plan/monitor` and `<p>/state/monitor`, a read-only page. Optional |
| `id` | `a-z`, `0-9`, `_`, at most 12 characters. Not allowed for rooms: `monitor`, `weather` |
| `name` | label, at most 20 characters per language. Either text or `{"de":"..","en":".."}`. If one language is missing, the other one is shown |
| `floors` | may be empty or missing since firmware 0.10.0, then the rooms are shown in one list and need no `floor` |
| `floor` | floor of the room. A floor with only one room opens it directly. If the whole plan has only one room (without `monitor`), there is no list of rooms |
| `dim` | optional, `{"after":60,"to":10}`: seconds without a touch, then percent of the backlight, 0 = off. `after` 0 or missing: always bright. Since firmware 0.10.0, older ones ignore it |
| `colors` | in the overview, optional: up to 9 colors `RRGGBB` for the color keys of all lamps. Since firmware 0.13.0, older ones ignore it and all other fields of colors |
| `control` | in the overview, optional: `sliders` opens the page of a lamp with sliders instead of keys. The key at the top right changes between them |
| `type` | see below |
| `field` | field name in the state, characters like `id`, at most 16 |
| `device` | name in the command, `A-Z a-z 0-9 _ . -`, at most 40 characters. Not needed for read-only types |
| `min`, `max`, `step`, `modes`, `fans` | only `climate`: limits of the device, e.g. `"min":18,"max":30,"step":0.5,"modes":["auto","cool","heat","dry","fan"],"fans":["auto","1","2","3","4"]`. These are also the values used when a field is missing. The display offers only what is listed, unknown modes are left out |
| `color` | only `light`, optional: `true` if the lamp can show colors |
| `colors` | only `light` with `color`, optional: color keys of its own instead of those in the overview |
| `ct`, `whites` | only `light`, optional: range of the white in kelvin, e.g. `"ct":[2200,6500]`, and up to 4 keys inside it, e.g. `"whites":[2200,2800,3900,6500]` |
| `effects` | only `light`, optional: names of up to 12 effects, at most 80 bytes each, e.g. `"effects":["Xmas tree","Sunset"]`. Since firmware 0.16.0, older ones ignore it |
| `sleep`, `wake` | only `light`, optional: `"sleep":30` offers a sleep light of that many minutes, `"wake":true` also a wake-up light. Since firmware 0.17.0, older ones ignore it |
| `lamp` | only `switch` and `guarded_switch`, optional: `true` counts it as a light in the overview of the house, otherwise it is counted as a device. Since firmware 0.8.0, older ones ignore it |
| `max_age` | read-only types: seconds after which a value is shown in grey. Optional, 0 or missing: never |

Limits: 10 floors, 24 rooms, 16 elements per room, 128 elements in total. The order in the plan is the order on the display: lights and switches, then climate, then shutters. Climate and shutters start a page of their own.

## Theme

`<p>/theme`
```json
{"name":"light","colors":{"lamp":"#FF8800","background":"#101010"}}
```
At most 1000 bytes, both fields are optional. Without `name` or with an unknown one it is `dark`. `colors` changes single colours of the theme, always as `#RRGGBB`: `background`, `text`, `dim`, `key`, `key_text`, `lamp`, `lamp_text`, `on`, `on_text`, `nav`, `nav_text`, `accent`, `good`, `bad`, see `firmware/parts/themes.h`. Unknown names and wrong values are ignored. The display changes at once. The ESP32 stores the theme, the other chips get it after every start. It has nothing to do with the plan or its `rev`.

## Types and states

In every state `<field>` is the state itself, further values have a suffix.

| `type` | State | Commands |
|---|---|---|
| `light` | `"<f>":"on\|off\|offline"`, `"<f>_pct":0..100`, lamps with white or colors also `"<f>_ct":2800` or `"<f>_rgb":"FF7000"` or `"<f>_effect":0`, with routines `"<f>_sleep":23`, `"<f>_wake":"Mon 06:30"`, `"<f>_wake_on":1` | `"set":"on\|off"`, `"pct":1..100`, `"ct":2800`, `"rgb":"FF7000"`, `"effect":0`, `"sleep":"on\|off"`, `"wake":"on\|off"` or `"save"`, see below |
| `switch` | `"<f>":"on\|off\|offline"` | `"set":"on\|off"` |
| `guarded_switch` | like `switch` | like `switch`. A tap only switches on, off needs a long press |
| `shutter` | `"<f>":"open\|closed\|opening\|closing\|stopped\|offline"`, `"<f>_pct":0..100` (100 = open) | `"set":"open\|stop\|close"` |
| `shutter_estimated` | like `shutter`, position is only calculated | like `shutter` |
| `climate` | `"<f>":"on\|off\|offline"`, `"<f>_mode":"auto\|cool\|heat\|dry\|fan"`, `"<f>_target":21.5`, `"<f>_temp":21.5`, `"<f>_fan":"auto"` (one of `fans`) | `"set":"on\|off"`, `"mode"`, `"target"`, `"fan"`, alone or together |
| `contact` | `"<f>":"open\|closed\|moving\|offline"`, `"<f>_ts"`, for doors and gates | read-only |
| `motion` | `"<f>":"on\|off\|offline"`, `"<f>_ts"` | read-only |
| `power` | `"<f>":120.5` (watts), `"<f>_ts"` | read-only |

- `_ts` is the Unix time in seconds of the last report from the device. With `max_age` it decides about grey.
- Unknown: empty text, `null`, a missing field, or `-1` for `_pct`. Numbers are JSON numbers with a point, never text.
- A lamp sends one of `_ct`, `_rgb` and `_effect`, whichever it shows now. All missing: unknown, or an effect that is not in `effects`. `_effect` is the place in `effects`, counted from 0. `_rgb` is always the color at full brightness, the brightness is in `_pct`.
- A state always contains all fields of the room, except `_ct`, `_rgb`, `_effect` and `_sleep`.
- `_sleep` are the minutes left, it is only there while the sleep light is running. `_wake` is the next time as a text of at most 11 bytes, `_wake_on` is 0 off, 1 on or 2 running.
- Read-only types belong to `monitor`, the other types to rooms.

Example `<p>/state/bedroom`
```json
{"ceiling":"on","ceiling_pct":60,"climate":"on","climate_mode":"heat","climate_target":21.5,"climate_temp":22.5,"climate_fan":"auto","shutter":"closed","shutter_pct":0}
```
Example `<p>/state/monitor`
```json
{"front_door":"closed","front_door_ts":1798495200,"power_kitchen":120.5,"power_kitchen_ts":1798495200}
```

`<p>/state/weather`
```json
{"weather":"cloudy","outdoor_temp":7.5}
```
`weather` is one of `sunny`, `clear_night`, `partly_cloudy`, `cloudy`, `rain`, `snow`, `thunderstorm`, `fog`. Without a value or with an unknown one the display shows only the temperature.

## Commands

`<p>/command` is always a list, even with a single command:
```json
[{"device":"Study_Light","pct":80},{"device":"Study_Shutter","set":"open"},{"device":"Bedroom_Climate","set":"on","mode":"heat","target":21.5}]
```
- Each entry has `device` (name from the plan). `light` takes exactly one of `set`, `pct`, `ct`, `rgb`, `effect`, `sleep` or `wake`, `climate` one or more of `set`, `mode`, `target`, `fan`, all others exactly `set`. No further fields, each device at most once.
- `pct` is an integer from 1 to 100 and also switches the light on. `target` is a number between `min` and `max` in steps of `step`. `fan` is always text.
- `ct` is an integer inside the range of the lamp, `rgb` six digits `0-9 A-F`. Both keep the brightness. `effect` is the place in the list `effects` of the lamp, counted from 0.
- `{"device":"Sofa","save":2,"rgb":"99FFFF"}` switches nothing. It asks the home to put this color on the third color key (counted from 0), with `ct` instead of `rgb` on a white key. The home then sends a new plan.
- `mode`, `target` and `fan` do not switch the climate device on.
- At most 20 entries and 2048 bytes.
- If one entry is invalid, the home rejects the whole message and switches nothing. This is only logged at home, the display gets no answer.
- The display currently sends a list with one entry per key press.

## Behaviour of the display

- **Taking over a plan:** only when the overview and all rooms (and `monitor`, if announced) with the same `rev` have arrived. If something is missing after 15 seconds, the display requests everything again with `hello` = `all`, at most three times, then it drops the new plan and keeps the old one.
- **Same `rev` as the active plan:** ignored.
- **After taking over:** store the plan in flash (only if `rev` changed), then send `hello` = `state`.
- **Start without home:** the stored plan is shown, all states are "?".
- **Unknown `type`:** only this element is left out. Unknown extra fields are ignored.
- **Other `v`, invalid or too large values:** the whole plan is rejected, the old one stays. The status page shows the reason.
- **Lights, switches and climate** send nothing while the state is unknown or offline. The display changes only with the next state.
- **Lamps with white or colors:** a tap on the name opens a page of their own. A slider sends one command, when the finger lifts, and keeps its place for 3 seconds until the state follows. A long press on a color or white key asks whether the color shown now should be saved there.
- **Climate** shows "…" for a changed value until the state reports it, at most 30 seconds. Quick taps on the target temperature are collected and sent once.
- **Home alive:** if no `alive` arrives for 150 seconds, the status page shows the home as not responding. This is separate from the MQTT connection.

## Debug access

Optional and compiled in only if the configuration allows it (`remote_test`). Allowed does not mean switched on.

`<p>/debug`
```json
{"on":true,"minutes":15}
```
`{"on":false}` switches it off. `minutes` is 15 if missing, the display itself limits it to 60. Afterwards and after every restart debug is off. Never send it retained. While it is off, the web server on the display does not run.

`<p>/info`, sent after connecting, on every change and once a minute while debug is on
```json
{"ip":"192.0.2.10","version":"0.11.0","board":"waveshare-esp32-c6-touch-lcd-1.47","debug":true,"minutes_left":15,"theme":"light","themes":"dark,light,night,navy"}
```
The ESP8266 adds `dimmable` since firmware 0.14.2: `false` if its backlight is not connected to a pin and always on. Then it ignores `dim`. `theme` is the active theme, `themes` lists those in the firmware, both since firmware 0.14.0. `board` is the name of the board file, since firmware 0.11.0. FHEM uses it to pick the right file for an update. The ESP32 adds `memory_min` (least free memory since the start, bytes), `memory_block` (largest free block now), `stack_min` and `start_reason` (number of `esp_reset_reason()`, 1 = power, 3 = restart by software such as an update, 4 = crash).

`boot` and `uptime` come since firmware 0.15.0: an id that changes with every start, and the seconds since then.

The test program reads the address from here and fetches the pictures itself. The display never sends anything to an address it was given from outside.

- Every request is signed with a password (HMAC-SHA256 with a one-time value). The password is stored on the display and never travels over MQTT or the network.
- Simulated taps, pictures and texts need the **test mode**, which ends by itself after 5 minutes and shows a red frame with "TEST". In test mode commands are only noted, nothing is switched. This also holds for real touches.
- The home page shows the guest password and its QR code. The display itself refuses pictures and texts of it.

## Restart

`<p>/reboot` with the current value of `boot` from `<p>/info` as plain text, for example `b1a2b3c4d`, restarts the display, since firmware 0.15.0. Any other content restarts nothing, the display then sends `<p>/info` again. So a message that arrives late or was retained by mistake cannot restart it again and again. Afterwards `<p>/info` arrives with a new `boot` and a small `uptime`. Do not send it within 90 seconds after an update, the ESP32 would return to the old firmware.

## Self test

Only while debug is on and with firmware 0.4.0 or newer. The home starts it over `<p>/test`:
```json
{"id":"a1b2"}
```
The display opens every room, presses every key with a simulated finger and reports each element over `<p>/test_report`. Commands are only reported, nothing is sent to `<p>/command`. A red frame with "TEST" is shown meanwhile.
```json
{"id":"a1b2","room":"office","field":"study_light","state":{"set":"on","pct":100},"device":"Study_Light","shown":"Decke: 100 %","keys":[{"key":"toggle","commands":[{"device":"Study_Light","set":"off"}]}]}
{"id":"a1b2","done":true,"count":58,"ms":41000}
```
The home compares state, text and commands with its own values. `error` in a report or at the end says what the display itself noticed.

One real key press, the command is sent as usual. Guarded switches are refused:
```json
{"id":"a1b3","press":"Kitchen_Coffee","key":"toggle"}
```
`key` is `up`, `toggle`, `down` (light), `white1` to `white4`, `color1` to `color9`, `effect1` to `effect12`, `sleep`, `wake` (lamps with white, colors, effects or routines), `toggle` (switch), `up`, `stop`, `down` (shutter), `power`, `minus`, `plus`, `mode`, `fan` (climate). The home page with the guest password is never opened by a test.

## Security

The plan is only presentation. **What is really switched is decided by the fixed list of commands at home alone:** it checks device, command and range and rejects everything else. In FHEM both come from the same attributes, see 98_WallDisplay.pm. Credentials are never part of the plan.

**Garage door:** its state may be shown on the read-only page as a `contact`, but there is no key and no command for it. Opening it would give access to the house, and the display hangs on the wall without a lock. The home must reject commands for it. If its controller does not answer reliably, the home sends an empty text and the display shows "unknown" instead of an old state.

## Versions

- **3** (2026-12-28): everything in English, states under `<p>/state/`, `lang` and names in two languages, climate, read-only page, weather, sign of life.
- 1 and 2 were never published.
