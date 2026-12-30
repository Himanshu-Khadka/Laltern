# The online inbox

EZREAD sleeps nearly all day, behind a home router. Apps in the cloud can't
reach it there. They leave the news in this inbox instead, and the reader picks
it up when it wakes.

It is a small program for [Cloudflare Workers](https://developers.cloudflare.com/workers/).
Each reader has its own SQLite database (a Durable Object), so nothing is
shared between readers.

## Who can do what

| Who | How they show it | What they can do |
|---|---|---|
| The reader | A name and a key it made up itself, 32 random characters | Pick up its news, make codes, disconnect apps, delete the inbox |
| An app such as Claude | Signs in (OAuth 2.1 with PKCE) with the 8-character code from the reader | Leave news for that one reader, ask how many wait |
| A program of the owner | The key for programs from the Wi-Fi page | The same as an app |

- A code works once, for 15 minutes, and a new one replaces the old. After 10
  wrong codes from one internet address there is a pause of 15 minutes. There are
  about 650,000,000,000 codes.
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
- Briefings are deleted when the reader looks the next time after it got them,
  at the latest after 3 days.
- Names of connected apps, times, and SHA-256 fingerprints of the keys. No accounts,
  no mail addresses. Internet addresses are only counted under a signed
  fingerprint, against guessing, for 15 minutes (codes) or a day (new readers).
- An inbox that no reader looks at is deleted after 30 days, or after 400 days
  if apps are connected.
- The texts are not encrypted for the reader alone. Whoever runs the inbox can
  read them while they wait.

## What it costs

It fits the free plan of Cloudflare Workers: 100,000 requests and 100,000
written rows a day (December 2026). A reader needs roughly 10 requests and
fewer than 100 rows a day, so by calculation the free plan carries about 1,000
readers. Above a limit Cloudflare answers with errors until midnight UTC; it
doesn't charge. The paid plan starts at 5 US dollars a month.

## Run it

You need Node.js 22 or newer and a Cloudflare account.

```
cd inbox
npm install
npm test
npx wrangler login
npx wrangler deploy
```

The last command prints the address, like `https://ezread-inbox.YOU.workers.dev`.
To use a name of your own, open the Worker in the Cloudflare dashboard, then
Settings → Domains & Routes → Add → Custom domain.

Type the address on the reader's Wi-Fi page under **For programs, and for an
inbox of your own**, or build the firmware with it in `src/inbox.cpp`.

## Addresses

| Address | For | What |
|---|---|---|
| `POST /mcp` | Apps | MCP with the tools `send_news` and `inbox_status` |
| `POST /v1/news` | Programs | Leave a briefing: JSON as in the main README, or plain text |
| `GET /v1/news?after=MARK` | The reader | What waits, and a new mark. What came before the mark is deleted |
| `POST /v1/reader` | The reader | Open the inbox, or list the connected apps |
| `POST /v1/code` | The reader | A new code |
| `POST /v1/disconnect`, `POST /v1/close` | The reader | Disconnect all apps, delete everything |
| `/authorize`, `/token`, `/register`, `/revoke`, `/.well-known/…` | Apps | Signing in |
