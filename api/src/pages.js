// The two pages people see, in the look of the page on the reader.

const esc = (s) => String(s).replace(/[&<>"']/g, (c) => `&#${c.charCodeAt(0)};`);

const style = `
:root{--paper:#f6f3ec;--ink:#1c1b19;--soft:#6b675f;--line:#d8d2c4;--accent:#9b2c2c}
*{box-sizing:border-box}
body{margin:0;background:var(--paper);color:var(--ink);font:17px/1.55 -apple-system,"Segoe UI",Roboto,sans-serif}
main{max-width:480px;margin:0 auto;padding:48px 22px 60px}
.name{font:700 1rem Georgia,"Times New Roman",serif;letter-spacing:.14em;margin:0 0 36px}
h1{font:700 1.75rem/1.2 Georgia,"Times New Roman",serif;margin:0 0 12px;overflow-wrap:anywhere}
h2{font:700 1.1rem Georgia,serif;margin:30px 0 6px}
p{margin:0 0 14px}
label{display:block;font-weight:600;margin:28px 0 6px}
input[name=code]{width:100%;padding:12px 14px;border:1px solid var(--ink);border-radius:8px;background:#fffdf8;color:inherit;font:600 1.6rem ui-monospace,Menlo,Consolas,monospace;letter-spacing:.12em;text-transform:uppercase}
input:focus-visible,button:focus-visible{outline:3px solid var(--accent);outline-offset:2px}
.act{display:flex;gap:18px;align-items:center;margin-top:18px}
.go{background:var(--ink);color:var(--paper);border:0;border-radius:8px;padding:12px 22px;font:inherit;font-weight:600;cursor:pointer}
.stop{background:none;border:0;color:var(--soft);font:inherit;text-decoration:underline;cursor:pointer;padding:12px 0}
.msg{color:var(--soft);font-size:.92rem;margin-top:28px}
.err{color:var(--accent);margin:10px 0 0}
code{background:#fffdf8;border:1px solid var(--line);border-radius:6px;padding:2px 6px;font-size:.9em;overflow-wrap:anywhere}`;

function page(title, body, status = 200, formTo = "'none'") {
  return new Response(
    `<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><meta name="robots" content="noindex"><title>${esc(title)}</title><style>${style}</style></head><body><main><p class="name">EZREAD</p>${body}</main></body></html>`,
    {
      status,
      headers: {
        'Content-Type': 'text/html; charset=utf-8',
        'Cache-Control': 'no-store',
        'Content-Security-Policy': `default-src 'none'; style-src 'unsafe-inline'; base-uri 'none'; frame-ancestors 'none'; form-action ${formTo}`,
        'Referrer-Policy': 'no-referrer',
        'X-Content-Type-Options': 'nosniff',
      },
    },
  );
}

export function connectPage({ client, redirect, q, problem, status }) {
  const to = new URL(redirect);
  const keep = ['client_id', 'redirect_uri', 'response_type', 'code_challenge', 'code_challenge_method', 'state', 'scope', 'resource']
    .filter((k) => q.get(k))
    .map((k) => `<input type="hidden" name="${k}" value="${esc(q.get(k))}">`)
    .join('');
  return page(
    'Connect to EZREAD',
    `<h1>Let ${esc(client.name)} send news to your EZREAD</h1>
<p>It can leave briefings for your reader. It can't see your books, your Wi-Fi or anything else on it.</p>
<form method="post" action="/authorize">${keep}
<label for="code">Code from your EZREAD</label>
<input id="code" name="code" autocomplete="off" autocapitalize="characters" spellcheck="false" maxlength="12" placeholder="ABCD-EFGH" ${problem ? 'aria-invalid="true" aria-describedby="err"' : ''} autofocus>
${problem ? `<p class="err" id="err" role="alert">${esc(problem)}</p>` : ''}
<div class="act"><button class="go">Connect</button><button class="stop" name="stop" value="1">Cancel</button></div></form>
<p class="msg">To get a code, open <b>Send books over Wi-Fi</b> on the reader, go to its page and press <b>Get a code</b> under News.</p>
<p class="msg">After this you go back to <b>${esc(to.host)}</b>. Only go on if you were just connecting an app there.</p>`,
    status || 200,
    // The answer to the form leads back to the app, which counts here too.
    `'self' ${to.origin}`,
  );
}

export const donePage = (title, text, status) => page(title, `<h1>${esc(title)}</h1><p>${esc(text)}</p>`, status);

export const homePage = (origin) =>
  page(
    'EZREAD inbox',
    `<h1>The inbox for EZREAD readers</h1>
<p>AI apps leave a morning briefing here. An EZREAD that sleeps at home wakes up, picks it up and shows it.</p>
<h2>Connect an app</h2>
<p>Add a custom connector in the app with the address <code>${esc(origin)}/mcp</code>. It asks for a code, which your EZREAD shows on its Wi-Fi page under News.</p>
<h2>What is kept</h2>
<p>The text of a briefing, until the reader has it and looks again, at most 3 days. The names of the apps you connected. No accounts, no names, no mail addresses. Keys are kept only as fingerprints, which nobody can turn back into keys.</p>
<p>The texts are not encrypted for the reader alone: whoever runs this inbox could read them while they wait. Leave private matters out.</p>`,
  );
