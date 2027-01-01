# Guide

[Deutsch](../de/anleitung.md)

Tested with FHEM (feature level 6.5), Perl 5.34 and ESPHome 2026.12.2.

## 1. What you need

- FHEM with an `MQTT2_SERVER` that the display can reach over Wi-Fi. If the display is in a separate network for devices, the firewall must allow this one connection to FHEM.
- A [supported board](../../README.md#supported-hardware) and a USB cable with data lines
- A computer with Chrome or Edge. Only if you build the firmware yourself, you need Python and [ESPHome](https://esphome.io/guides/installing_esphome)

## 2. Prepare FHEM

Install the modules:
```
update all https://raw.githubusercontent.com/RaspiLED/fhem-walldisplay/main/controls_fhem-walldisplay.txt
reload 98_WallDisplay.pm
reload 98_LampRoutine.pm
```
With `update add` and the same address, they are included in every later `update`.

If there is no MQTT server yet:
```
define MQTT2_FHEM_Server MQTT2_SERVER 1883 global
define allowed_MQTT allowed MQTT2_FHEM_Server
set allowed_MQTT basicAuth wall_display <password>
```
If you use MQTT without a password, leave out the two lines with `allowed_MQTT` and leave user and password empty on the display. But then everybody in the network can listen and switch.

Every display has two devices: the `MQTT2_DEVICE` is the postman and only carries messages over the MQTT server you already have. `WallDisplay` is the brain: it knows rooms and devices, checks every key press and switches. For daily use the `WallDisplay` device is enough.

Create both. The name after `MQTT2_DEVICE` is the `mqtt_client_id` of the firmware:
```
define Display_MQTT MQTT2_DEVICE wall_display
attr Display_MQTT readingList wall-display/command:.* command\
  wall-display/hello:.* hello\
  wall-display/status:.* status\
  wall-display/test_report:.* test_report\
  wall-display/info:.* { json2nameValue($EVENT, "info_", $JSONMAP) }
define Panel WallDisplay Display_MQTT
```
If autocreate has already made a device with this id, you can keep it and only change its `readingList`.

## 3. Install the firmware

### Ready-made firmware (recommended)

1. Download the file `walldisplay-…-factory.bin` for your board from the [releases](https://github.com/RaspiLED/fhem-walldisplay/releases/latest). There is one for every board except the Pico since version 0.11.0.
2. Connect the board over USB and open [web.esphome.io](https://web.esphome.io) in Chrome or Edge: **Connect**, choose the port, **Install** and select the file. Or use [esptool](https://docs.espressif.com/projects/esptool/):
   ```bash
   esptool --chip esp32c6 write-flash 0x0 walldisplay-…-factory.bin
   ```
   For the AZ-Touch and the TFT Combiner it is `--chip esp32`, for the WT32-SC01 Plus, the LOLIN TFT-2.4 with an ESP32-S3 and the ESP32-S3 without display `--chip esp32s3`, for the D1 mini `--chip esp8266`.
3. The display now shows the setup. There are two ways to enter Wi-Fi and FHEM, both save the same settings:

| Way | Good for | You need |
|---|---|---|
| [A: with a phone](#way-a-with-a-phone) | most people, also when the display is already on the wall | a phone next to the display |
| [B: over USB](#way-b-over-usb) | without a phone, or remotely over SSH | a computer with the display plugged in |

You enter Wi-Fi (2.4 GHz), the address of FHEM, the port of the MQTT2_SERVER (1883 by default), and the MQTT user and password.

### Way A: with a phone

Not for the ESP8266, there it only works over USB (way B).

1. The display opens its own Wi-Fi and shows a QR code, the name and a random password for it. Scan the QR code with your phone.
2. The setup page usually opens by itself, otherwise enter `http://192.168.4.1` in the browser. If the phone reports "no internet", stay connected anyway.
3. Enter Wi-Fi and FHEM and save. The display restarts and connects.

![Setup page on the display](../images/setup.png)

**Change something later:** hold the BOOT key on the board for 5 seconds and let go, and the setup opens again. The WT32-SC01 Plus has no key for this, use USB there.

### Way B: over USB

This works at any time, also without the BOOT key. The display restarts when you connect. Only one program can use the USB port at a time, so close web.esphome.io first.

**In the browser (Chrome or Edge on a computer)**

1. Download the file `walldisplay-usb-setup.html` from the release and open it with Chrome or Edge. It works without internet, what you enter only goes to the display through the cable.
2. Click "Connect to the display" and choose the port.
3. Fill in the same fields as on the phone and save. The page then tells you whether Wi-Fi and FHEM are connected.

**In a terminal (also over SSH)**

[`tools/usb_setup.py`](../../tools/usb_setup.py) needs Python and pyserial (`pip install pyserial`, already there with ESPHome and esptool):

```bash
python3 tools/usb_setup.py            # asks for Wi-Fi and FHEM
python3 tools/usb_setup.py --all      # asks for everything, also guest Wi-Fi, time zone and MQTT client id
python3 tools/usb_setup.py --file F   # takes values from a file, one name=value per line, handy for many guest passwords
python3 tools/usb_setup.py --ota-password   # only sets the password for updates over Wi-Fi
python3 tools/usb_setup.py --status   # shows whether Wi-Fi and FHEM are connected
python3 tools/usb_setup.py --erase    # erases all settings
```

Passwords do not appear while you type. With `--file` they are in the file as plain text: delete it afterwards and never put it into the repository. If several boards are plugged in, choose one with `--port`. On Linux your user must be allowed to open the port, usually through the group `dialout`.

### Good to know

**Saved values:** neither way shows saved passwords, empty fields leave them unchanged. You can also erase everything both ways, for example before giving the display away.

**Wi-Fi not reached:** if there is no connection for two minutes after saving, the display opens the setup again by itself. On the ESP8266 the status page then shows "Wi-Fi: disconnected", enter it again over USB.

**MQTT client id changed:** if FHEM then shows the display as `offline` although the rooms appear, restart the display once. The old connection said goodbye only after the new one was up.

**New version:** install the new `factory` file over USB in the same way, the settings are kept (do not choose the option to erase). With esptool do not use `erase-flash`.

**Updates over Wi-Fi:** the display needs a password for this once, all other settings stay. In the browser the field is under "More", in a terminal:
```bash
python3 tools/usb_setup.py --ota-password          # type your own password
python3 tools/usb_setup.py --ota-password random   # a random one, afterwards in ~/.config/fhem-walldisplay/ota-<MQTT client id>
python3 tools/usb_setup.py --ota-password off      # switch updates over Wi-Fi off again
```
Then FHEM (module 1.4.0) fetches the latest release from GitHub and brings it to the display without a cable:
```
set Panel otaPassword <the same password>
set Panel ota
```
Firmware before 0.11.0 does not tell its board, so the first time add it, for example `set Panel ota waveshare-esp32-c6-touch-lcd-1.47`. The readings `ota` and `otaInfo` show the progress. This only happens on your command. It does not work for the Pico, which has no ready-made file.

Without FHEM, ESPHome does it with the `ota` file of the release. `--status` shows the address:
```bash
ESPHOME_OTA_PASSWORD="$(cat ~/.config/fhem-walldisplay/ota-wall_display)" \
  esphome upload --device 192.168.1.50 --file walldisplay-…-ota.bin
```
The name of the file ends with the MQTT client id of the display, here `wall_display`. The tool prints it when saving.

Leave the display alone for about 90 seconds afterwards, `usb_setup.py` restarts it, too. If it is restarted earlier, it returns to the old version.

**Several displays:** each one needs its own MQTT client id and its own start of the topics. Both are under "More" on the page, and in the terminal with `--all`.

**Security:** the setup page only exists in the display's own Wi-Fi, never in your home network. Over USB, anyone who can reach the board can change the settings. The credentials are stored unencrypted in the memory of the board. Anyone holding the board can read them.

**Restart:** `set Panel reboot` restarts the display, `set TYPE=WallDisplay reboot` all of them at once. After about 15 seconds the reading `reboot` says `ok`. Nothing in the house is switched. Needs firmware 0.15.0 and module 1.7.0.

### Build it yourself

```bash
git clone https://github.com/RaspiLED/fhem-walldisplay.git
cd fhem-walldisplay/firmware
cp example-house.yaml my-house.yaml
cp secrets.example.yaml secrets.yaml
```
Enter the address of FHEM in `my-house.yaml`, and Wi-Fi, MQTT and your own passwords in `secrets.yaml`. Then connect the board over USB:
```bash
esphome run my-house.yaml
```
Later versions are installed over Wi-Fi. Leave the display alone for about 90 seconds afterwards: if it is restarted earlier, it returns to the old version. With some boards, just opening the USB port restarts the board.

A firmware you built yourself has the setup page too. What is saved there counts before the built-in values, until you erase everything there.

**Themes:** `themes.yaml` has one line per theme. With `#` in front it stays out of the display, `dark` is always there. For a theme of your own copy a file in `themes/`, change name and colours and add it to `themes.yaml`. Colours that are missing in it are those of `dark`. Note: `set Panel ota` installs the ready-made firmware, your own themes are gone afterwards.

**Guest Wi-Fi:** `guest_wifi_passwords` is empty (no QR code), `"*=password"` (always the same) or a list with one password per month: `"2027-01=password1;2027-02=password2;"`. Anyone in front of the display can read the password.

## 4. Rooms and devices

### The shortest configuration

Only `rooms` and one `displayRoom` per device are necessary. To copy, with your own rooms and devices:
```
attr Panel rooms kitchen Kitchen\
living Living room
attr MyLamp displayRoom kitchen
attr MyLamp displayName Ceiling
attr Panel language en
get Panel check
```
In the input field of FHEMWEB simply use new lines instead of `\`. `get Panel check` lists all problems. Rooms without floors need firmware 0.10.0 and module 1.3.0.

### Syntax of the attributes

| Attribute of the panel | Syntax, one line per entry | Example |
|---|---|---|
| `rooms` without floors | `<id> <name>` | `kitchen Kitchen` |
| `rooms` with floors | `<id> <id of the floor> <name>` | `kitchen ground Kitchen` |
| `floors`, optional | `<id> <name>` | `ground Ground floor` |
| `dim`, optional | `<seconds> [<percent>]` | `60 10` |
| `theme`, optional | `<name>` | `light` |
| `themeColors`, optional | `<name>=#RRGGBB …` | `lamp=#FF8800` |
| `colors`, optional | up to 9 colors and up to 4 whites | `FF0000 FF7000 2700K` |
| `lampControl`, optional | `keys` or `sliders` | `sliders` |
| `fade`, optional | time in which lamps change, in seconds | `1` |

| Attribute of the device | Syntax | Example |
|---|---|---|
| `displayRoom` | `<id of the room>` | `kitchen` |
| `displayName`, optional | `<name>`, otherwise the `alias` counts | `Ceiling` |
| `displayOptions`, optional | `<option>=<value> …` | `guarded=1` |

- You choose the **id** yourself: a-z, 0-9 and `_`, at most 12 characters. It links floor, room and device and is not shown.
- The **name** is shown on the display, at most 20 characters, spaces are allowed.
- **Two languages** work for every name with `|`, German first: `kitchen Küche|Kitchen`. `attr Panel language` chooses one.

### With floors

```
attr Panel floors ground Ground floor\
upper Upper floor
attr Panel rooms kitchen ground Kitchen\
bedroom upper Bedroom
```
If you add or delete `floors` later, the lines in `rooms` must be changed as well.

### Dimming and switching off

`attr Panel dim 60` darkens the display when nobody has touched it for 60 seconds, `attr Panel dim 300 0` switches the light off completely after 5 minutes. The first touch only wakes it and switches nothing. Without the attribute it is always bright. Needs firmware 0.10.0 and module 1.3.0.

On the [LOLIN TFT-2.4 with a D1 mini](../../hardware/lolin-tft-2.4-d1-mini.md) this needs a solder bridge. The reading `dimmable` shows whether it is there. With `no` FHEM refuses the attribute and says why.

### Look

`attr Panel theme light` chooses the look: `dark` (default), `light` for bright rooms, `night` warm and dark for the bedroom, `navy` white on dark blue. Every display has its own attribute. The display changes at once, without a restart.

![The four themes: dark and light at the top, night and navy at the bottom](../images/themes.png)

`themeColors` changes single colours, without a new firmware:
```
attr Panel themeColors lamp=#FF8800 background=#101010
```

| Name | Colour of |
|---|---|
| `background`, `text` | background and text |
| `dim` | less important texts, old values |
| `key`, `key_text` | keys |
| `lamp`, `lamp_text` | key of a lamp that is on |
| `on`, `on_text` | other devices that are on |
| `nav`, `nav_text` | keys to other pages |
| `accent` | open doors, symbols of everything that is on |
| `good`, `bad` | status page |

The QR code of the guest Wi-Fi always stays black on white, so that phones can read it. The ESP8266 shows only 256 colours, some colours look different there. Needs firmware 0.14.0 and module 1.6.0.

### Devices

The type is recognised for Hue, Zigbee2MQTT, WLED, Tasmota, TP-Link HS110, Nanoleaf, Somfy, WF-RAC and all devices whose `setList` contains on/off, pct or open/close. Check it:
```
get Panel check
```
Examples for special cases:

| Wish | Attribute |
|---|---|
| Several lamps as one | `attr Lamp1 displayOptions members=Lamp1,Lamp2` |
| One relay of a Tasmota power strip | `attr Strip displayOptions channel=POWER2` |
| Off only with a long press | `attr Printer displayOptions guarded=1` |
| Count a switch as a lamp on the home page | `attr Socket3 displayOptions light=1` |
| Lamp behind a switched socket | `attr Lamp displayOptions power=Socket powerDelay=20` |
| Only show a door | `attr Door displayMonitor contact name="Haustür\|Front door" maxAge=90000` |
| Only show a gate | `attr Gate displayMonitor gate closed=Close open=Open` |

**Important:** the display hangs on the wall without a lock. Gates and doors should never be switchable:
```
attr Panel neverControl MyGate|MyDoorOpener
```
Weather and outdoor temperature are optional: `weatherDevice` (DWD_OpenData) and `outdoorTemp`. All attributes and readings are explained in `help WallDisplay`.

Limits: 10 floors, 24 rooms, 16 elements per room, 128 in total.

### Colored lamps

Lamps that can change their white or their color get a page of their own. Tap the name of the lamp in the room to open it. At the top you choose between **White** and **Color**, the key next to it changes between **keys** for fixed colors and **sliders** for every color. You can tap a slider or drag it, also on the line with its name. Brightness and saturation go in steps of 5 %, the hue in steps of 10°. A slider switches when you let go.

![Page of a lamp with keys and sliders](../images/lamp-en.png)

The display recognises what a Hue, Zigbee2MQTT, WLED, Tasmota or Nanoleaf lamp can do. WLED needs the command `apiraw` in `setList`, Tasmota needs `pct`, `rgb` and `CT`, as in the templates of FHEM. WLED mixes whites from red, green and blue, so they differ from those of a white lamp. For a `dummy` or another device, `setList` needs commands like `ct:colorpicker,CT,154,1,500` and `rgb:colorpicker,RGB`. `get Panel check` shows the result, for example "white 2200-6500 K, color".

The templates of FHEM for Zigbee2MQTT leave out `color_mode`. The module then guesses from hue and saturation whether a lamp shows white or a color, so a pale color may appear as white. To be exact, remove `color_mode:0` from the `jsonMap` of the lamp.

The colors of the keys come from FHEM and apply to all lamps, up to 9 colors as `RRGGBB` and up to 4 whites in kelvin:
```
attr Panel colors FF0000 FF7000 FFD800 00C800 0028FF 2700K 4000K
attr Panel lampControl sliders
```
`lampControl sliders` opens the page with sliders first. Without `colors` there are nine common colors, and the whites are spread over the range of the lamp.

**Saving a color on the display:** set the color with the sliders, go back to the keys, hold a key and answer "Save here?" with Yes. FHEM changes the attribute `colors`, for other displays with the same list, too. To keep it after a restart of FHEM, click "Save config".

| Wish | Attribute |
|---|---|
| Choose effects of a Nanoleaf | `attr Nanoleaf displayOptions effects="Xmas tree,Warm White"` |
| Own colors for one lamp | `attr Sofa displayOptions colors=FF0000,00FF00,2700K` |
| Other range of the white | `attr Sofa displayOptions white=2700-5000` |
| Choose effects of WLED | `attr Shelf displayOptions effects="Rainbow,Pacifica,Fire 2012"` |
| No fading for this lamp | `attr Sofa displayOptions fade=0` |
| Hide colors or white | `attr Sofa displayOptions color=0 white=0` |

**Fading:** Lamps change within 1 second, `attr Panel fade 2` changes that, `fade 0` switches it off. Hue and Nanoleaf get the time with the command, Nanoleaf only for the brightness. WLED fades by itself and gets it only if `fade` is set. Two kinds are set once in the lamp, which then applies to other switches, too:

- Tasmota: `Fade 1` and `Speed 2` in the console, that is one second
- Zigbee2MQTT: `transition` 1 in the settings of the lamp

**Color cycles and other effects:** They are listed by name on the same page as the effects of a Nanoleaf.

- Tasmota: color cycle and random colors
- WLED: twelve common ones, `displayOptions effects` offers any other from the list of WLED. Color, white and effect always change all selected segments, colors of single segments are lost
- Hue: color cycle and what the lamp reports to the bridge, for example candle
- Zigbee2MQTT: if `setList` has a command like `effect:colorloop,candle,stop_hue_effect`

Needs firmware 0.16.0 and module 1.9.0. Tasmota and Hue are not tested with a real lamp yet.

**Sleep light and wake-up light:** The small module `98_LampRoutine.pm` does this, with every dimmable lamp and also without a display.

```
define Bedside_Routine LampRoutine Bedside
attr Bedside_Routine wakeTime 06:30 08:30
```

The page of the lamp then has a tab with a moon and two keys:

- **Fall asleep** dims the lamp over 30 minutes until it is off. If it shows white, it gets warmer. The next time it is switched on, it gets its old brightness back.
- **Wake up** shows the next wake-up time and switches the wake-up light on or off. It starts 30 minutes earlier with 1 % and ends bright. While it is running, a tap only ends it for this morning.

The first time in `wakeTime` is for weekdays, the second for the weekend and the holidays of `global holiday2we`, `-` means none. Without `wakeTime` there is only the key to fall asleep. Whoever switches, dims or recolors the lamp ends the routine. `sleepMinutes`, `wakeMinutes`, `wakePct` and `wakeWhite` set duration, brightness and white. To try it: `set Bedside_Routine wake now 2` takes two minutes.

Needs firmware 0.17.0 and module 1.10.0.

**Effects of a Nanoleaf:** A Nanoleaf (module `31_Aurora.pm`) offers white and color like any other lamp, and the effects stored on it. A lamp with effects has symbols at the top: a bulb for white, a palette for color, stars for effects. A tap on a name starts the effect, **More** turns the page, the running effect has a frame. Up to 12 effects fit, `displayOptions effects` chooses them. Other lamps get effects from `setList`, for example `effect:Candle#Light,Sunset`, where `#` stands for a space. Effect names with characters like `;` or `:` are left out, because FHEM reads them differently in a command. Without the module `98_AuroraEvents.pm` FHEM learns of an effect that was changed elsewhere only after up to five minutes. Needs firmware 0.16.0 and module 1.8.0.

For everything else on this page firmware 0.13.0 and module 1.5.0 are enough. On the ESP8266 the display has only 256 colors, so the sliders look striped. The lamp still gets the exact color.

### House at a glance

Without guest Wi-Fi the home page shows an overview, made from the devices the display knows anyway: how many lights, other devices and air conditioners are on, how many shutters are open (partly open counts), then doors, gates and power from `displayMonitor`. Without weather and outdoor temperature the clock is larger. It only shows, nothing can be switched there.

With guest Wi-Fi the home page shows the QR code. The overview then has its own page "House" right next to it, since firmware 0.14.1. The ESP8266 shows no guest Wi-Fi, there it always stays on the home page.

There is room for seven lines, for ten on its own page. If there are more, open doors and gates come first. A switch counts as a lamp if its name contains "light" or "lamp", otherwise as a device. `displayOptions light=1` or `light=0` changes that. This needs firmware 0.8.0 and module 1.2.0.

## 5. Self test

```
set Panel selftest
get Panel selftest
```
The display opens every room, presses every key and reports the commands. FHEM compares them, **nothing** is switched. This takes about a minute.

`set Panel selftest <device>` **really** switches one light or switch over and back. `set Panel press <device> <key>` **really** presses a single key.

Screenshots with `tools/display_test.py` only work if a test password is set on the setup page or in `secrets.yaml`.

With `remote_test: "false"` in `my-house.yaml` the test access is left out completely. The self test does not work then.

## 6. If something does not work

| Display shows | Cause |
|---|---|
| "Waiting for FHEM" | FHEM has not sent anything: look at `get Panel check`, then `set Panel update` |
| States stay "?" | no connection to FHEM, the last page shows Wi-Fi and MQTT |
| "rooms without floors need firmware 0.10.0" in `get Panel check` | install new firmware or create `floors` |
| The display gets dark | attribute `dim`, to switch it off `deleteattr Panel dim` |
| "theme … is not in the firmware of the display" in `get Panel check` | The display does not contain this theme and shows `dark`. The reading `themes` lists those it has |
| "offline" | FHEM itself cannot reach the device |
| `set Panel ota` ends with "failed" | The reading `otaInfo` tells the reason. The old firmware keeps running until the display has checked the new one completely |
| "Unknown module WallDisplay" | `reload 98_WallDisplay.pm` is missing |
| Self test: the display does not answer | line `test_report` is missing in `readingList`, or `remote_test` is off |

FHEM does not save devices from a file read with `include` to `fhem.cfg`. The example house therefore belongs in a test installation. `delete room=WallDisplay_Example` removes it again.

## Another board

1. Copy a file in `firmware/boards` and change chip, pins, display (id `lcd`), touch (id `touch`) and backlight (light with the id `backlight` and `gamma_correct: 1`). A key should call the script `enter_setup`, otherwise the setup only opens on the first start. Under `substitutions`, `board` is the name of the file, so that `set Panel ota` finds the right firmware.
2. Enter this file at `board:` in `my-house.yaml`.
3. The pages take the size of the display by themselves. The board file only needs `zoom` for texts and keys: the smaller one of width / 172 and height / 320, in steps of 0.1, for example 1.5 for 320 x 480. Displays smaller than 172 x 320 are not supported.

Files for more boards are welcome, please with a photo and without your own credentials.
