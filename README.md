# Ticket Counter

A 5" touchscreen for your desk that counts tickets you've closed. It runs on the [Elecrow CrowPanel Advance 5.0"](https://www.amazon.com/dp/B0FX59YQGX).

- **Big green "+ Closed" button:** add a closed ticket (the number flashes green)
- **Smaller "– Undo" button:** remove one you added by mistake
- Shows the time and date
- A loading-bar style progress bar toward your daily goal
- A weekly total out of 50 that resets every Sunday at midnight and on the 1st of the month
- A monthly total that resets on the 1st
- A streak counter for days in a row you hit 10 (weekends don't break it; set `STREAK_SKIP_WEEKENDS false` to change that)
- A bigger, longer celebration when you hit 50 for the week. Preview: [celebration-weekly.gif](celebration-weekly.gif)
- A celebration plays the first time you hit the goal each day (tap to close it). Preview: [celebration.gif](celebration.gif)
- Resets to 0 at midnight and shows yesterday's total
- **Settings** (gear icon, top right): 6 color themes (Matrix, Amber, Ice, Synth, Mono, Ruby) and screen brightness. Both are saved. See [themes.png](themes.png)
- **Clock** (in Settings): pick your time zone (18 common ones, daylight saving included) and 12- or 24-hour time.
- **Past Days** (in Settings): pick any of the last 60 days and add or remove tickets. The week, month and streak totals update.
- **Reset All** (in Settings): tap twice to clear every count.
- The clock keeps time while unplugged (battery-backed clock chip), syncs over Wi-Fi at startup, and re-syncs every night at 3 AM.
- Remembers the count when unplugged (it saves 2 minutes after your last tap, because writing to flash makes this screen glitch for a moment)

![mockup](mockup.png)

## 1. The board

**Elecrow CrowPanel Advance 5.0" HMI (ESP32-S3, 800×480 IPS touch), hardware V1.2 or later.**

Buy it on Amazon: https://www.amazon.com/dp/B0FX59YQGX

The screen, touch and backlight settings come from Elecrow's own example code for this board:
- The panel uses a 16-bit parallel RGB connection.
- Touch is a GT911 chip at I2C address 0x5D.
- The backlight runs through a small helper chip at I2C 0x30: one byte, 0 = brightest, 245 = off.

The layout is drawn natively at 800×480. Fonts are scaled by whole numbers, so the pixels stay square.

## 2. Put the software on the board

Plug the board into your computer with a USB-C **data** cable. Charge-only cables won't work.

**Mac only:** the board's USB chip (a CH340, product ID 0x7522) needs WCH's free driver:
1. Download it from https://www.wch-ic.com/downloads/CH34XSER_MAC_ZIP.html and run the installer.
2. Approve it under **System Settings → Privacy & Security**.
3. Replug the board. It shows up as `/dev/cu.wchusbserial…`.

Windows usually installs the driver by itself. If it doesn't, get the Windows version from the same WCH site.

If an upload can't connect: hold the **BOOT** button on the back, tap **RESET**, let go of BOOT, then try again.

After that, the board only needs power. Plug it into your computer, a phone charger, or a monitor's USB port.

### Option A: download the ready-made firmware (no coding)

1. Download [`ticket-counter-crowpanel-5in.bin`](../../releases/latest/download/ticket-counter-crowpanel-5in.bin) from the [latest release](../../releases/latest).
2. In Chrome or Edge, open https://espressif.github.io/esptool-js/, set the baud rate to 460800, click **Connect** and pick the board's port.
3. Set **Flash Address** to `0x0`, choose the `.bin` file, and click **Program**.

   Or from a terminal: `pip install esptool`, then `esptool.py --chip esp32s3 write_flash 0x0 ticket-counter-crowpanel-5in.bin`
4. Set the clock once (see [Setting the clock without Wi-Fi](#setting-the-clock-without-wi-fi)). The battery-backed clock chip keeps the time after that.

Then pick your time zone under **Settings (gear) → Clock**.

The ready-made firmware has no Wi-Fi, a daily goal of 10 and a weekly goal of 50. To change these, use Option B.

### Option B: build it yourself (your own Wi-Fi, time zone and goals)

1. Copy `src/secrets.example.h` to `src/secrets.h` and put in your Wi-Fi name and password.
   - The board uses Wi-Fi only to get the correct time, then turns it off.
   - `secrets.h` is in `.gitignore`, so your password stays off GitHub.
   - If your Wi-Fi needs a login page or a username, skip this step and use `settime.py` (below).
2. Open `src/config.h` and set:
   - `DAILY_GOAL`, `WEEKLY_GOAL` and `CELEBRATE_SECONDS`.
   - `TIMEZONE` / `USE_24_HOUR` are only the starting values. You can change both on the board under Settings → Clock.
   - The button text, with `ADD_TEXT` / `SUB_TEXT`.
3. Build and upload:

```bash
git clone https://github.com/MantisTMD1/ticket-counter.git
cd ticket-counter
python3 -m venv .venv
.venv/bin/pip install platformio
.venv/bin/pio run -t upload
```

To rebuild the downloadable firmware (built without `secrets.h`), run `.venv/bin/pio run -e release`.

## Font

All text uses **Press Start 2P**, a free 8-bit pixel font in the style of NES games (SIL Open Font License, in `fonts/`).
It's stored at its native 8 px size in `src/pressstart_font.h` and scaled 2×/3×/4×/10× so every pixel stays square.
To regenerate it, or try another pixel TTF:
```bash
.venv/bin/python tools/make_font.py fonts/PressStart2P-Regular.ttf 8 PRESS_START src/pressstart_font.h
```
If you change fonts, re-check the layout with `.venv/bin/python tools/mockup.py` (writes `mockup.png` and `themes.png`).

## Setting the clock without Wi-Fi

With the board plugged into your computer:
```bash
pip install pyserial     # not needed if you did Option B
python3 settime.py
```
This sends your computer's current time to the board. The board's clock chip keeps time after you unplug it, as long as its coin cell (CR1220) has charge.

## License

MIT (see `LICENSE`). The Press Start 2P font is under the SIL Open Font License (`fonts/OFL-pressstart2p.txt`).
