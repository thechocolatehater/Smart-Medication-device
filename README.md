# Smart Medication Device

An offline assistive device that helps elderly and blind or visually impaired people with their medication routine.

Built on an Arduino Nano. A tag on each medicine container is tapped on an RFID reader and the device says which container it is. A real-time clock triggers reminders at the scheduled dose times. Four buttons let the user repeat a message, acknowledge a reminder, or ask for the time and the next dose. A caregiver can register containers and schedules without a computer app. Everything works without internet.

> Physics laboratory project, CSD-C. This is an assistive prototype, **not a certified medical device**. The device never says that a medicine is correct or that a dose was taken. The Acknowledge button only records that a button was pressed. Always check the label.

## Team

| Name | Role |
| --- | --- |
| Vigneshwar | Software and Hardware Lead |
| Vidwath | Documentation and Procurement Lead |
| Kaushik | Audio and Test Lead |

## Current status (firmware v0.8)

Only results that were seen on the real hardware are listed as working.

| Feature | Status |
| --- | --- |
| Records and scheduler self-test (32 checks, `test` command) | Working, 32/32 pass on the Nano |
| 4 buttons, caregiver mode (hold D8 for 5 s) | Working |
| RC522 reads tags (4-byte UIDs), unknown tag gives red LED and 2 beeps | Working |
| Register, recognise and delete containers; records survive a power cut | Working |
| Duplicate tag rejected for a second container | Working |
| DS3231 clock, set once with `setclock`, time kept across a short power cut | Working |
| Reminder fires on the real clock: 3 beeps, then Acknowledge is logged as "button pressed" | Working |
| Medicine names for containers 1 to 5 (Paracetamol, Aspirin, Vitamin C, Calcium, Antacid) | Working (demo labels) |
| Spoken voice (DFPlayer Mini, 88 voice files) | Not done: speech is printed as `[SAY]` lines on the Serial Monitor for now |
| RFID reliability numbers (10 of 10 reads, held tag, read range in cm) | Not measured yet |
| Long power-cut test and clock drift log | Not done yet |
| Enclosure | Not done yet |

Build size: 24,952 bytes of flash (81%) and 932 bytes of RAM (45%) on the Nano.

## Folder layout

| Folder | What goes there |
| --- | --- |
| `firmware/smart_med/` | The main device sketch (see the file list below). `pins.h` holds the pin map. |
| `tests/` | Small test sketches, one folder each. `blink/` is the first. |
| `voice/` | The 88-line voice script and the program that turns it into MP3 files. |
| `docs/` | The project plan (v2.0), and later the diagrams, photos and report. |

Every sketch lives in a folder with the same name as its `.ino` file, for example `smart_med/smart_med.ino`. The Arduino IDE expects this.

Files in `firmware/smart_med/`:

| File | Job |
| --- | --- |
| `smart_med.ino` | States, serial commands, reminders |
| `pins.h` | Nano pin map |
| `records.h/.cpp` | Medicine records in EEPROM (24 bytes each, checksum) |
| `scheduler.h/.cpp` | Which dose is due, once a day, expiry, waiting queue |
| `rfid.h/.cpp` | RC522 reader (switch: `USE_REAL_RFID`) |
| `rtc.h/.cpp` | DS3231 clock, no library (switch: `USE_REAL_RTC`) |
| `buttons.h/.cpp` | Debounced buttons, 5 s hold |
| `buzzer.h/.cpp` | Non-blocking beeps |
| `addparse.h/.cpp` | Checks the caregiver `add` command |
| `selftest.h/.cpp` | The 32-check self-test |

## Hardware and pin map

Parts: Arduino Nano V3 (ATmega328P, CH340), RC522 RFID reader with 13.56 MHz tags, DS3231 RTC (ZS-042 board) with a CR2032, DFPlayer Mini with an 8 Ω speaker and a FAT32 microSD card (not fitted yet), active buzzer module, green and red LEDs, and 4 push buttons.

| Nano pin | Connects to | Notes |
| --- | --- | --- |
| D2 | DFPlayer TX | Direct (not wired yet) |
| D3 | DFPlayer RX | Through a voltage divider (not wired yet) |
| D4 | DFPlayer BUSY | LOW while a track is playing (not wired yet) |
| D5 | Button 1: Repeat | Other leg to GND; `INPUT_PULLUP` |
| D6 | Button 2: Acknowledge | Other leg to GND; `INPUT_PULLUP` |
| D7 | Button 3: Next due / time | Other leg to GND; `INPUT_PULLUP` |
| D8 | Button 4: Caregiver (hold 5 s) | Other leg to GND; `INPUT_PULLUP` |
| D9 | RC522 RST | Through a voltage divider |
| D10 | RC522 SDA (SS) | Through a voltage divider |
| D11 | RC522 MOSI | Through a voltage divider |
| D12 | RC522 MISO | Direct |
| D13 | RC522 SCK | Through a voltage divider |
| A0 | Buzzer module I/O | This module beeps when the pin is LOW (`BUZZER_ACTIVE_LOW = true` in `buzzer.h`) |
| A1 | Green LED (status) | 220 Ω resistor |
| A2 | Red LED (alert) | 220 Ω resistor |
| A4 / A5 | DS3231 SDA / SCL | I2C address 0x68 (0x57 is the board's EEPROM) |

The RC522 runs from the Nano's 3V3 pin, never from 5 V. Its 5 V logic inputs go through dividers (1 kΩ over 2 kΩ, made from three equal resistors, output at the middle). D0 and D1 stay free for uploading and the Serial Monitor. The full wiring, power notes, risks and the day-by-day timeline are in `docs/Smart_Medication_Device_Project_Plan_v2.pdf`.

### DS3231 (ZS-042) battery warning

The ZS-042 board can try to charge its backup cell. A CR2032 is **not rechargeable** and can swell or leak if charged. On our board the charging resistor (marked "201") was removed, and the charging path was checked with the Nano (the holder's positive tab read 0 with no cell fitted). Check this on your own board before fitting a CR2032, and use a fresh cell.

## Software setup

1. Install Arduino IDE 2 from https://www.arduino.cc/en/software.
2. In the Library Manager, install **MFRC522** (by GithubCommunity). The clock code uses the built-in `Wire` library, so no clock library is needed. A DFPlayer library is not used yet: the DFPlayer code is still to be written.
3. Set Tools → Board to **Arduino Nano** and Tools → Processor to **ATmega328P**. Do not choose "Old Bootloader" for our Nano.
4. Open `firmware/smart_med/smart_med.ino`, click Verify, then Upload. If Upload says "not in sync", press the Nano's reset button the moment the Output says "Uploading...".
5. Open the Serial Monitor at **9600 baud** with line ending **New Line**.

The two switches are lines in `rfid.h` and `rtc.h`: `#define USE_REAL_RFID` and `#define USE_REAL_RTC`. Put `//` in front to turn a part off and use the typed `tag`, `date` and `time` commands instead.

## Using the device

The Serial Monitor is the display for now. Lines starting with `[SAY]` are what the voice will say.

| Command | What it does |
| --- | --- |
| `tag 04a1b2c3` | Fake a tag scan (4 or 7 bytes in hex) |
| `ack` / `repeat` / `next` | Same as buttons D6 / D5 / D7 |
| `care` / `exit` | Enter or leave caregiver mode (same as holding D8 for 5 s) |
| `list` / `state` / `help` | Show the records, the state, the commands |
| `btn` / `btn reset` | Show or clear the real button press counts |
| `buzz` | Test the buzzer (2 beeps) |
| `setclock 2026-12-06 10:05` | Caregiver only: set the DS3231 clock |
| `add 3 08:00 20:00 until 2026-12-31` | Caregiver only: register container 3, then scan its tag, then press Acknowledge to save |
| `del 3` / `cancel` | Caregiver only: clear container 3 / abandon an add |
| `seed` / `wipe` / `corrupt N` / `test` | Caregiver only: demo records, erase all, damage a record on purpose, run the self-test |

Caregiver mode leaves itself after 60 seconds without a command. The `date` and `time` commands only work while the real clock is not in use.

How it behaves:

- A registered tag gives the green LED and "container name, please check the label".
- An unregistered tag gives the red LED, 2 beeps and "Unregistered container".
- Each dose fires once a day. Doses due in the same minute wait in a queue.
- A reminder repeats every 5 minutes. After 3 announcements with no Acknowledge it is logged as missed.
- Expired schedules never fire. With no valid time the device says "Time not set" and gives no reminders.

## Voice files

The device will speak by playing numbered MP3 files from the microSD card. `voice/make_voice_files.py` makes all 88 of them from `voice/voice_script.csv` with a free AI voice (internet needed, no account):

```
cd voice
pip install edge-tts
python make_voice_files.py
```

Copy the `mp3` folder it creates to the root of the FAT32 microSD card, so the card has `\mp3\0001.mp3` and so on. Once the voice is final, commit the `mp3` folder too, so anyone can load a card without running the script. The names used for containers 1 to 5 in the firmware (Paracetamol, Aspirin, Vitamin C, Calcium, Antacid) should match the first voice files.

## Known limits

- Prototype only. It does not check that the right medicine was taken or that a dose was taken.
- Clock accuracy has not been measured yet. The backup cell must stay in the holder or the time is lost.
- RFID read reliability and range have not been measured yet.
- Flash is at 81%, close to the 85% warning line, so the DFPlayer code must stay small.

## Working rules

- Pull before you start, and push at least once a day, even unfinished work.
- Write a commit message that says what changed, for example "Add RFID tag lookup".
- Change `pins.h` only together with the wiring, and tell the hardware lead.
- Never write "works" in a report unless it was seen on the real hardware.
