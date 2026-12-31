# EZREAD

EZREAD is e-book reader firmware for the **Waveshare ESP32-S3-ePaper-3.97** board
(ESP32-S3 with a 3.97 inch, 800 × 480 black-and-white e-paper panel, microSD
slot and battery charger). It reads **EPUB** and **TXT** books from the memory
card, remembers your place in every book, keeps bookmarks, and lets you send
books from a phone or laptop over Wi-Fi. It updates itself from this
repository, and ChatGPT, Grok, Claude, Gemini or an AI agent on your home
network can give it a daily news briefing.

> Status: version 1.3 adds updates from GitHub, news from AI and a code that
> opens the page for sending books. All of it was tested on a computer and on
> a simulated ESP32-S3, including damaged downloads and versions that crash.
> See "Not yet checked on hardware" below for what was not.

## Install EZREAD over USB

You need the cable once. After that EZREAD updates over Wi-Fi.

The files are on the [Releases](https://github.com/Himanshu-Khadka/Laltern/releases/latest)
page:

| File | Address | Use it when |
|---|---|---|
| `EZREAD-usb.bin` | `0xe000` | EZREAD is already on the board. Keeps Wi-Fi and settings |
| `EZREAD-factory.bin` | `0x0` | The board is new or was erased. Clears all settings |

Books, places and bookmarks are on the memory card and stay either way.

1. Connect the board to your computer with a USB data cable.
2. If the board is not found, unplug it, hold **BOOT** while plugging the
   cable back in, then let go of BOOT.
3. Flash it, either way:
   - **In a browser** (Chrome or Edge): open
     <https://espressif.github.io/esptool-js/>, click Connect, pick the board's
     port, add the file at its address from the table, click Program. Don't
     click Erase Flash: it clears the settings.
   - **With esptool** (`pip install esptool`):

     ```
     esptool --chip esp32s3 --baud 921600 write-flash 0xe000 EZREAD-usb.bin
     ```

     For a new board: `write-flash 0x0 EZREAD-factory.bin`. Older esptool
     versions spell it `esptool.py ... write_flash`.
4. Unplug the board and plug it back in.

The `firmware/` folder still has the older version 1.2.0.

## Updates

Save your home Wi-Fi once on the Wi-Fi page (see "Sending books over Wi-Fi").
From then on EZREAD looks for a new version about once a day while it sleeps,
together with the news or else at 4 AM, and installs it. It never does this
while you read. By itself it only installs with the battery at 40% or more, or
on USB power.

- **By hand**: Settings → Firmware update, then centre.
- **On or off**: Settings → Auto update.

What keeps an update safe:

- EZREAD only asks this repository's releases, over a connection whose
  certificate it checks, and compares the size and SHA-256 of the file with
  what the release says.
- The new version goes into a spare half of the memory. If the download stops,
  the old version just keeps running.
- The first start is a trial. The screen, the memory card and your home Wi-Fi
  must work, and GitHub must be reachable. After a crash, a hang or a power
  cut EZREAD goes back to the old version. After three failed tries it leaves
  that version alone and waits for the next one.
- Settings, Wi-Fi, books, places and bookmarks are not touched.

For whoever maintains this repository: every push to `main` that changes more
than documents is tested, built and published by
`.github/workflows/release.yml`, and every EZREAD with updates on installs it
within about a day. So only push to `main` what you would put on every reader.
A build from your own computer is numbered `1.3.0`, so it is replaced by the
newest release too unless you switch updates off.

## News from AI

EZREAD wakes up once a day, gets your briefing over your home Wi-Fi, shows it
on the sleep screen and sleeps on. Press down to read on, or open **News** at
the top of the library. Up and down turn pages and go to older briefings; the
last 20 are kept on the memory card.

There are five ways, all set up on the Wi-Fi page (see "Sending books over
Wi-Fi") under **News from AI apps**. Save your home Wi-Fi first.

| Way | You need | Extra cost |
|---|---|---|
| Claude or ChatGPT, on the plan you already have | An app that can use a custom connector and run on a schedule | None |
| By email, through a private mailbox | An AI app that can send mail on a schedule | None |
| Your own web address | A place that serves the text | None |
| Straight to the reader | An AI agent or program on your home network, and the reader on the charger or its Wi-Fi page open | None |
| Ask an AI with an API key | A key from Anthropic, OpenAI, xAI or Google | The service charges for every briefing |

If nothing is there at the set time, EZREAD looks again after 15 minutes, 45
minutes and 2 hours.

### Claude or ChatGPT, on the plan you already have

A sleeping reader can't be reached from the internet. So EZREAD has an online
inbox: the AI app leaves the briefing there, and the reader picks it up when it
wakes. The app writes it as part of your normal plan, without an API key.

1. On the Wi-Fi page choose **From Claude or ChatGPT, on the plan I already
   have** and press **Get a code**. The page shows the address of the inbox and
   a code, which is also on the reader's screen.
2. In the app, add the address as a connector. Its sign-in page asks for the
   code. The code works once, for 15 minutes.
3. Give the app the task from the page and let it run every morning, a little
   before the time EZREAD gets the news. Tell it in the task to send without
   asking first.
4. To try it, ask the app to send something now. Then open **News** on the
   reader and press centre.

- **Claude**: Customize → Connectors → add a custom connector. It works on every
  plan; Free allows one custom connector. Set the tool to run without asking.
  Scheduled tasks need a paid plan, and a channel in Claude Duet can do it too.
- **ChatGPT**: on the web, Plugins → plus button → add custom MCP server. OpenAI's
  help page names only Business, Enterprise and Edu for connectors that can send
  something; whether Plus and Pro allow it is not clear from its pages. In
  December 2026 people also reported that ChatGPT asks for a yes at every run.
  If yours does, let it send the briefing by email instead, as below.
- **Other apps** that speak MCP over the web work the same way. Programs post
  to the inbox with the key shown under **For programs**:

```
curl https://YOUR-INBOX/v1/news -H "Authorization: Bearer YOUR-KEY" \
  -d '{"title":"Morning briefing","text":"WORLD\nOne or two sentences."}'
```

Good to know:

- An app you connect can only leave news for your reader. It can't read what
  others left, and it can't see your books or your Wi-Fi.
- The inbox keeps a briefing until the reader has it, at most 3 days, and takes
  up to 20 a day. The texts are not encrypted for the reader alone, so whoever
  runs the inbox could read them while they wait. Leave private matters out.
- **Disconnect all** on the page locks every app out. **New address and key** also
  deletes the inbox and starts a new one, for example when you give the reader away.
- The inbox is a small web server of its own, and you can run it yourself: see [api/](api/README.md).

### By email, through a private mailbox

The AI app mails the briefing to a mailbox and EZREAD picks it up there.

1. On the Wi-Fi page choose **By email, through a private mailbox**, set the time, and copy
   the mail address (`ntfy-ezread-…@ntfy.sh`). Press Save.
2. Send a short test mail to that address yourself, then open **News** on the
   reader and press centre. If it shows up, the reader is ready.

**Without email:** the page also shows a web address for the same mailbox.
Anything that can call a web address (Zapier, Make, n8n, a phone shortcut, a
script) posts the text there:

```
curl -H "Title: Morning briefing" -d "WORLD
One or two sentences." https://ntfy.sh/ezread-YOUR-MAILBOX
```

**With an AI app that sends mail:**

Give the app this task, and let it run at least 30 minutes before the time you
chose on the reader:

> Every day at 6:15 AM, write a short morning briefing of today's news with
> the sections WORLD, TECH and MARKETS: one or two sentences each, plain text,
> no links, under 3,500 characters. Then email it to *(the address you copied)*
> with the subject "Morning briefing".

- **Claude**: connect Gmail under Connectors, and create a scheduled task with
  the text above. Allow the Gmail send tool to run without asking, or the task
  waits for you. Scheduled tasks need a paid plan.
- **Grok**: connect Gmail under Connectors and allow it to send. Create an
  automation at grok.com/automations with the text above.
- **ChatGPT**: a dot can mail from its own address; tell it that it may send to
  this one. Or connect Gmail, and create a scheduled task with the text above.
  Since late 2026 some people report that ChatGPT's safety checks stop mails
  that a task sends on its own. If yours don't arrive, create the task in Work
  mode, or use one of the other two apps.

These steps were checked against the apps' help pages in December 2026. Menus
change, so look for the same words if something moved.

Good to know:

- The mailbox is run by [ntfy.sh](https://ntfy.sh), a free service that needs no
  account. It keeps a message for 12 hours and cuts it after about 4,000 characters.
- The address is long and random, and it works like a password: whoever knows
  it can read the mailbox and write to it. Don't share it, and leave private
  matters out of the briefing. **New address and key** on the Wi-Fi page makes
  a new one.
- Everything is shown as plain text. EZREAD never opens links or runs anything
  from a message. Emoji are left out. The fonts cover English and other Western
  European languages; letters from other scripts show as `?`.

### Agents and programs on your home network

While the Wi-Fi page is open on the reader, or all the time on the charger if
you switch that on, agents and programs on your home network can send news
straight to it. The key is on the Wi-Fi page.

**AI agents** use EZREAD as an MCP server at `http://ezread.local/mcp`. It has
two tools: `send_news` puts a text on the screen, `reader_status` tells the
version, battery, number of books and newest briefing. For Claude Code:

```
claude mcp add --transport http ezread http://ezread.local/mcp \
  --header "Authorization: Bearer YOUR-KEY"
```

In Codex, Cursor, VS Code and others, add the same address and header to the list
of MCP servers. Then say, for example, "send me a summary of today's changes on
EZREAD". Agents that run in the cloud, like the chat apps on a phone, can't
reach your home network; use one of the other ways for them.

**Your own address.** Choose **From my own web address** and EZREAD fetches that
address once a day: `https://` anywhere, `http://` only inside your home
network. A key, if you set one, is sent as `Authorization: Bearer <key>`.

**Straight to the reader.** Programs post to it with the same key:

```
curl http://ezread.local/api/news \
  -H "Authorization: Bearer YOUR-KEY" \
  -H "Content-Type: application/json" \
  -d '{"title":"Morning briefing","from":"My app",
       "sections":[{"heading":"World","text":"One or two sentences."}]}'
```

The answer is `{"ok":true,"saved":true}`, 401 for a wrong key, or 400 with the
reason in `error`. `GET /api/news` with the key tests the connection.

All these ways take the same JSON or plain text, up to 16 KB:

| Field | Meaning |
|---|---|
| `title` | Shown large at the top |
| `from` | Who sent it |
| `sections` | A list of `{"heading": "...", "text": "..."}` |
| `text` | Instead of `sections`: one plain text |

In plain text, a short line in CAPITALS, a line starting with `#` or a short line
ending with a colon becomes a heading, `- ` makes a list, and a first line
`From: name` names the sender.

### Ask an AI with an API key

EZREAD asks the AI itself: once a day it sends your question, the AI searches
the web and writes the briefing, and EZREAD shows it.

1. Make an API key at the service: Claude (platform.claude.com), ChatGPT
   (platform.openai.com), Grok (console.x.ai) or Gemini (aistudio.google.com).
   A chat subscription such as Claude Pro or ChatGPT Plus does not include one.
2. On the Wi-Fi page choose **Ask an AI with an API key**, pick the service, paste the
   key and say what you want to read about. Set the time and press Save.
3. Open **News** on the reader and press centre to try it right away.

Good to know:

- The service charges your key for every briefing. By our estimate that is
  between a few cents and 30 cents, depending on the model and on how much it
  searches. Set a spending limit at the service. You can type a smaller, cheaper
  model in the model field; left empty, EZREAD uses `claude-sonnet-5-6`,
  `gpt-6.2-sol`, `grok-4.7` or `gemini-3.8-flash`. Gemini only searches the
  web with a paid key.
- EZREAD asks at the time you set, and when you press centre in News. If an
  answer breaks off it asks once more two hours later, not again that day.
- The key is kept in the reader's memory, not on the card, and the page never
  shows it again. It only goes to the service it belongs to, over a connection
  whose certificate is checked. On the way from your phone to the reader it
  crosses your home Wi-Fi unprotected; to avoid that, paste it while your phone
  is on EZREAD's own network (press centre on the Wi-Fi screen).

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

The first time:

1. Open **Settings → Send books over Wi-Fi**.
2. The screen shows a Wi-Fi network called `EZREAD-XXXX` with its password and
   a QR code. Join it on your phone (scan the code with the camera) or laptop.
3. Open **http://192.168.4.1** (many phones open it by themselves). Choose or
   drop EPUB and TXT files; they are saved to `books/` on the card. You can
   also see and delete books there.
4. At the end of the page, type your home Wi-Fi and press Join.

From then on EZREAD joins your home Wi-Fi by itself and shows a **QR code that
opens the page straight away**. Your phone only has to be on the same Wi-Fi. On
a computer, type the address under the code; it asks for user name `ezread` and
the 4-digit code on the screen.

Press **BOOT** when you are done. New books appear in the library.

**Change the Wi-Fi:** press centre on that screen, or use **Change Wi-Fi** at
the end of the page. EZREAD only keeps a new network once it has joined it;
until then it stays with the old one and says what went wrong.

The QR code holds a random pass that is made anew each time you open the
screen, so an old picture of it opens nothing. After 20 wrong codes EZREAD
stops answering there until you open the screen again. Otherwise Wi-Fi is only
on for the daily news and update check, and on the charger if you let apps send
news straight to the reader.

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
- For news and updates EZREAD wakes by itself once a day, is online for some
  seconds and sleeps on. By calculation that costs less than 1% of the battery
  in ten days; an update adds a little, and asking an AI directly keeps it
  online for a minute or two, about 1 to 2% in ten days.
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
- **News**: opens the briefings, and shows when they come.
- **Firmware update**, **Auto update** (On or Off): see "Updates".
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
sh test/host/run.sh path/to/book.epub path/to/book.txt
```

Versions, wake times, news messages, asking an AI and the MCP server have their
own test, and
`test/host/screens.sh` draws the main screens to pictures. Both need
ArduinoJson, which the build downloads:

```
sh test/host/logic.sh
sh test/host/screens.sh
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
| `src/portal_view.cpp`, `src/radio.cpp` | Its screens, and switching between home and own Wi-Fi |
| `src/update.cpp`, `src/release.cpp` | Updates from GitHub, the trial start and going back |
| `src/news.cpp`, `src/briefing.cpp`, `src/briefing_view.cpp` | Collecting, reading and drawing the news |
| `src/ask.cpp` | The question to Claude, ChatGPT, Grok or Gemini, and reading the answer |
| `src/mcp.cpp` | The MCP server for agents on the home network |
| `src/net.cpp` | Home Wi-Fi and downloads with checked certificates |
| `src/schedule.cpp` | When a sleeping EZREAD wakes up |
| `tools/release.py`, `.github/workflows/release.yml` | Publishing a new version |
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
- Updates and news over real Wi-Fi: the simulated board used a wired network
  and stand-ins for GitHub, ntfy.sh and the four AI services with their own
  certificate.
- Asking a real AI service with a real key. The questions and answers follow the
  services' documentation of December 2026.
- Changing the Wi-Fi on the real radio, and a real agent using the MCP server.
- A real mail from ChatGPT, Grok or Claude through ntfy.sh.
- The online inbox with the real Claude and ChatGPT. It was tested with the
  official MCP client and with stand-ins that sign in the same way.
- Waking by the timer, how exactly the clock runs asleep, and what a day of
  news and updates takes from the battery.
- The Wi-Fi page on a real phone, including scanning the code and the sign-in
  page opening by itself.

If the screen stays blank, try lowering the SPI speed in `src/epd.cpp`.

If EZREAD ever restarts by itself, it says so on the next start. Plugging in
USB and opening the serial monitor at 115200 shows the reason.

## Credits

See `THIRD_PARTY.md` for the panel driver sequences, fonts and libraries EZREAD
builds on, and their licences.
