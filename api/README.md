# The news API

EZREAD sleeps nearly all day, behind a home router. Apps in the cloud can't
reach it there. They leave the news here instead, and the reader picks it up
when it wakes.

It is a small web server for Node.js 22.13 or newer (24 is best). It needs no
other packages, no database server and no build step. Everything it keeps is in
one SQLite file.

## Run it

```
cd api
npm start
```

It listens on http://localhost:8787. Four settings come from the environment:

| Setting | What | If not set |
|---|---|---|
| `PUBLIC_URL` | The address people use, like `https://news.example.com`. Needed on the internet: apps sign in through it | The name in each request, with `http://` |
| `PORT` | Where to listen | `8787` |
| `DATA_DIR` | The folder for the data | `.ezread-news` in the home folder |
| `PROXIES` | How many proxies of the web host stand in front. They tell the address of a caller, which the limits against guessing need | `0` |

Put it behind HTTPS. Apps such as Claude only connect to an `https://` address.

Keep `DATA_DIR` outside the folder the program is in, because many web hosts
replace that folder with every update. If the file is lost, readers open a new
inbox by themselves, but every app has to be connected again.

Then type the address on the reader's Wi-Fi page under **For programs, and for an
inbox of your own**, or build the firmware with it in `src/inbox.cpp`.

## Send news from a program

```
curl https://news.example.com/v1/news \
  -H "Authorization: Bearer READER.KEY" \
  -d '{"title":"Morning briefing","sections":[{"heading":"World","text":"One or two sentences."}]}'
```

The key is on the reader's Wi-Fi page, under **For programs**. The JSON is the
same that the reader itself takes at `/api/news`, and plain text works too.

## Send news from Claude or ChatGPT

These apps can't send a key of their own, so they connect to `/mcp` as a custom
connector (MCP). The app opens a page that asks for the 8-character code from the
reader. After that it has the tool `send_news` and can use it in a scheduled task.

## Who can do what

| Who | How they show it | What they can do |
|---|---|---|
| The reader | A name and a key it made up itself, 32 random characters | Pick up its news, make codes, disconnect apps, delete the inbox |
| An app such as Claude | Signs in (OAuth 2.1 with PKCE) with the 8-character code from the reader | Leave news for that one reader, ask how many wait |
| A program of the owner | The key for programs from the Wi-Fi page | The same as an app |

- A code works once, for 15 minutes, and a new one replaces the old. After 10
  wrong codes from one internet address there is a pause of 15 minutes. There are
  about 850,000,000,000 codes.
- An app's key lasts an hour and is renewed by a second key, which changes at
  every renewal. If an old one turns up again later, someone copied it, and the
  connection ends. An app that isn't used for 180 days has to connect again.
- A lost or leaked key: **Disconnect all** on the reader's page ends all apps,
  **New address and key** deletes the inbox and makes new keys for everything.
- The worst someone with a stolen app key can do is leave texts for that reader.
  EZREAD shows them as plain text and never opens or runs anything.

## Limits and what is kept

- 16 KB for each briefing, 20 in 24 hours, the newest 5 wait. The same text twice
  in a day counts once, because apps repeat a call when an answer gets lost.
- Briefings are deleted when the reader looks the next time after it got them.
  After 3 days they are never handed out, and are deleted with the next request.
- Names of connected apps, times, and SHA-256 fingerprints of the keys. No accounts,
  no mail addresses. Internet addresses are only counted under a signed
  fingerprint, against guessing, for 15 minutes (codes) or a day (new readers).
  The web host may keep a log of its own.
- An inbox that no reader looks at is deleted after 30 days, or after 400 days
  if apps are connected.
- The texts are not encrypted for the reader alone. Whoever runs the API can
  read them while they wait.

## Addresses

| Address | For | What |
|---|---|---|
| `POST /v1/news` | Programs | Leave a briefing: JSON as in the main README, or plain text |
| `POST /mcp` | Apps | MCP with the tools `send_news` and `inbox_status` |
| `GET /v1/news?after=MARK` | The reader | What waits, and a new mark. What came before the mark is deleted |
| `POST /v1/reader` | The reader | Open the inbox, or list the connected apps |
| `POST /v1/code` | The reader | A new code |
| `POST /v1/disconnect`, `POST /v1/close` | The reader | Disconnect all apps, delete everything |
| `/authorize`, `/token`, `/register`, `/revoke`, `/.well-known/…` | Apps | Signing in |

## Test it

```
npm install --no-save @modelcontextprotocol/sdk
npm test
```

The first line is only for the test with the official MCP client. Without it, that
test is skipped.
