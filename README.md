# EZREAD

EZREAD is e-book reader firmware for the **Waveshare ESP32-S3-ePaper-3.97** board
(ESP32-S3 with a 3.97 inch, 800 × 480 black-and-white e-paper panel, microSD
slot and battery charger). It reads **EPUB** and **TXT** books from the memory
card, remembers your place in every book, keeps bookmarks, and lets you send
books from a phone or laptop over Wi-Fi.

> Status: version 1.2. The firmware builds cleanly and the book import and page
> layout are tested on a computer in both screen directions. Version 1.1 ran on
> the board; 1.2 turns the default portrait the right way up and changes how
> page buttons work, and has not been run on the board yet. See "Not yet
> checked on hardware" below.

## Flash the ready-made firmware

The `firmware/` folder has `Laltern-1.2.0-factory.bin`, one file that holds
everything (boot loader, partition table and app). It goes at address `0x0`.
These ready-made files were built before the rename and still show the old name,
Laltern. Build from source to get EZREAD.

1. Connect the board to your computer with a USB data cable.
2. If the board is not found, unplug it, hold **BOOT** while plugging the
   cable back in, then let go of BOOT.
3. Flash it, either way:
   - **In a browser** (Chrome or Edge): open
     <https://espressif.github.io/esptool-js/>, click Connect, pick the board's
     port, add `Laltern-1.2.0-factory.bin` at address `0x0`, click Program.
   - **With esptool** (`pip install esptool`):

     ```
     esptool --chip esp32s3 --baud 921600 write-flash 0x0 firmware/Laltern-1.2.0-factory.bin
     ```

     Older esptool versions spell it `esptool.py ... write_flash`.
4. Unplug the board and plug it back in.

To flash the parts separately instead: `bootloader.bin` at `0x0`,
`partitions.bin` at `0x8000`, `Laltern-1.2.0-app.bin` at `0x10000`.

## Prepare the memory card

Format a microSD card as **FAT32** and put books in a folder called `books`
(EZREAD makes the folder if it is missing). Sub-folders work too, up to three
levels deep. Books in the card's top folder are listed as well.

EZREAD keeps its own files in a hidden `.ezread` folder: converted text, page
positions and bookmarks. Deleting that folder is safe; EZREAD rebuilds it, but
places and bookmarks are lost. Books read with earlier versions keep their
places: an old `.laltern`, `.linden` or `.recto` folder is renamed on first start.

## Buttons

The board has up, centre and down buttons on the side, plus **BOOT**.

| Where | Button | What it does |
|---|---|---|
| Library | Up / down | Move through books (hold to jump a page) |
| | Centre | Open the book |
| | BOOT | Settings |
| Reading | Down | Next page (turns as soon as you press) |
| | Up | Previous page |
| | Centre | Book menu: contents, bookmarks, text size, library |
| | Hold centre | Add a bookmark on this page, or remove it |
| | BOOT | Back to the library |
| Menus | Up / down, centre | Move, choose |
| | BOOT | Back |
| Anywhere | Hold BOOT | Sleep |

A bookmarked page shows a small ribbon in the top corner. Open the book menu
and choose **Bookmarks** to jump to one (hold centre there to delete it).

## Sending books over Wi-Fi

1. Open **Settings → Send books over Wi-Fi**.
2. The screen shows a Wi-Fi network called `EZREAD-XXXX` with its password and
   a QR code. Join it on your phone (scan the code with the camera) or laptop.
3. Open **http://192.168.4.1** (many phones open it by themselves). Choose or
   drop EPUB and TXT files; they are saved to `books/` on the card. You can
   also see and delete books there.
4. Press **BOOT** on EZREAD when you are done. New books appear in the library.

Optional: on that page, save your home Wi-Fi. While the portal is open, EZREAD
then also joins your home network and shows its address there, so you can
upload without switching networks. Pages opened through the home network ask
for user name `ezread` and the 4-digit code shown on the screen and in
**About EZREAD**. Wi-Fi is off at all other times.

## Sleep, wake and battery

- **Hold BOOT** (or choose **Sleep now**) to sleep. The screen shows the EZREAD
  sleep page with the book you were reading. Wi-Fi, the card and the panel
  are switched off and the chip goes into deep sleep.
- Press **up, centre or down** to wake. If you were reading, EZREAD opens the
  same page again.
- EZREAD also sleeps by itself after 10 minutes without a press (change it
  under **Settings → Sleep when idle for**, or set Never).
- On battery, EZREAD rests the chip between page turns.
- **Settings → Switch off** turns the board off through its power chip. Press
  the power button or plug in USB to switch on.
- When the battery is nearly empty, EZREAD saves your place and sleeps.

## Settings

- **Text size**: Small, Medium, Large, Extra large. Pages are measured once
  per book, size and screen direction, so the first open at a new size takes
  a moment.
- **Screen**: Portrait (the default), Portrait flipped, Landscape or Landscape
  flipped. If the text shows upside down for the way you hold the board,
  choose the flipped version.
- **Page refresh**: Partial (fast page turns with a clean full refresh now and
  then) or Full (every change flashes the whole screen; slower, but always
  clean). Opening a new screen always uses a full refresh.
- **Clean full refresh**: with Partial, how many page turns between full
  refreshes (4, 8, 16 or 32), or Never (only when you open a new screen).
  Fewer full refreshes means more faint leftover marks on the page.
- **Sleep when idle for**: 2, 5, 10, 20, 30, 60 minutes, or Never.
- **Look for new books on the card**: after copying books by hand.

## Book formats

- **EPUB** (EPUB 2 and 3, without DRM). Text, headings and the chapter list
  are kept; pictures are shown as their caption text if they have one;
  styles, tables and fonts are simplified to plain flowing text.
- **TXT** in UTF-8 or Windows/Latin-1. Chapter headings such as "Chapter 3"
  or "PART TWO" become the contents list. Project Gutenberg's licence header
  and footer are left out of the reading text.

The first time a book is opened EZREAD converts it once and shows progress.

## Build from source

Install [PlatformIO](https://platformio.org/install) (the VS Code extension
or `pip install platformio`), then in this folder:

```
pio run                    # build
pio run -t upload          # build and flash over USB
pio device monitor         # serial log at 115200
```

The first build downloads the ESP32 platform (Arduino core 3.3, ESP-IDF 5.5),
ArduinoJson and XPowersLib. The single-file image is written to
`.pio/build/ezread/firmware.factory.bin`.

Host tests for book import and page layout (needs g++ and zlib):

```
test/host/run.sh path/to/book.epub path/to/book.txt
```

Three short sample books are in `test/host/samples/`. The tests write the
converted text and pictures of each page (`.pbm`) into
`build-host/`. The fonts are generated with `python3 tools/make_fonts.py`
(needs Pillow and the DejaVu fonts); the generated headers are already in
`src/fonts/`. The logo in `src/logo.h` is made from `assets/ezread-logo.png`
with `python3 tools/make_logo.py`.

## Source layout

| File | What it does |
|---|---|
| `src/main.cpp` | Screens, buttons and the main loop |
| `src/reader.cpp` | Open book: pages, chapters, bookmarks, saving the place |
| `src/convert.cpp` | EPUB and TXT import into EZREAD's simple text form |
| `src/layout.cpp` | Justified page layout (one function measures and draws) |
| `src/library.cpp` | Finding books on the card, saved state per book |
| `src/portal.cpp`, `src/portal_page.h` | Wi-Fi portal and its web page |
| `src/ui.cpp` | Shared screens, list drawing, refresh choice |
| `src/epd.cpp` | Panel driver over hardware SPI |
| `src/power.cpp` | Battery, light sleep, deep sleep, switch off |
| `src/gfx.cpp`, `src/fonts/` | Drawing and bitmap fonts |
| `src/board.h` | Pin map |

## Not yet checked on hardware

Everything below follows Waveshare's examples and the pin map of this board,
but was written without the board connected:

- The panel driver uses hardware SPI at 16 MHz. Full refresh follows
  Waveshare's sequence. Partial refresh sends the old and new screen in full
  each time; if page turns leave the screen unchanged or messy, set
  **Page refresh** to Full.
- The memory card first tries the 4-bit bus, then 1-bit.
- Deep-sleep current and waking with the up, centre and down buttons.
- Battery level and charging from the power chip, and Switch off (it relies
  on the board's power button to switch back on, or on plugging in USB).
- Light sleep between page turns on battery.
- The Wi-Fi portal on a real phone, including the sign-in page opening by
  itself.

If the screen stays blank, try lowering the SPI speed in `src/epd.cpp`.

If EZREAD ever restarts by itself, it says so on the next start. Plugging in
USB and opening the serial monitor at 115200 shows the reason.

## Credits

See `THIRD_PARTY.md` for the panel driver sequences, fonts and libraries EZREAD
builds on, and their licences.
