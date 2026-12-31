// Starts the API on this computer and uses it the way a reader and an app do.
import { after, before, test } from 'node:test';
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { createHash, randomBytes } from 'node:crypto';
import { mkdtempSync, readFileSync, rmSync, statSync } from 'node:fs';
import { request as rawRequest } from 'node:http';
import { connect as rawConnect } from 'node:net';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { makeServer } from '../src/http.js';
import { Store } from '../src/store.js';

const day = 86400e3;
const folder = mkdtempSync(join(tmpdir(), 'ezread-news-'));
let ahead = 0, base, store, server;
// Moves the clock of the API ahead. What it stored stays.
const later = (ms) => { ahead = ms; };
before(async () => {
  store = new Store(folder, () => Date.now() + ahead);
  // One proxy in front, as on a web host, so that each reader has an address.
  server = makeServer({ store, proxies: 1 });
  await new Promise((go) => server.listen(0, '127.0.0.1', go));
  base = 'http://127.0.0.1:' + server.address().port;
});
after(() => {
  server.close();
  server.closeAllConnections();
  store.close();
  rmSync(folder, { recursive: true });
});

const letters = 'abcdefghjkmnpqrstuvwxyz23456789';
const word = (n) => [...randomBytes(n)].map((b) => letters[b % letters.length]).join('');
let addresses = 0;
function newReader() {
  const id = word(16), key = word(32), send = word(32), ip = '10.0.0.' + ++addresses;
  const call = (path, init = {}) => fetch(base + path, { ...init, headers: { Authorization: `Bearer ${id}.${key}`, 'X-Forwarded-For': ip, ...init.headers } });
  return {
    id, key, send, ip, call,
    open: () => call('/v1/reader', { method: 'POST', body: JSON.stringify({ send }) }),
    code: async () => (await (await call('/v1/code', { method: 'POST' })).json()).code,
    collect: async (mark = '') => (await call('/v1/news?after=' + mark)).json(),
    post: (body, k = send) => fetch(base + '/v1/news', { method: 'POST', body, headers: { Authorization: `Bearer ${id}.${k}` } }),
  };
}
const form = (o) => ({ method: 'POST', body: new URLSearchParams(o), redirect: 'manual' });
const back = 'https://claude.ai/api/mcp/auth_callback';

async function register(name = 'Claude', uris = [back]) {
  const r = await fetch(base + '/register', { method: 'POST', body: JSON.stringify({ client_name: name, redirect_uris: uris }) });
  return { status: r.status, ...(await r.json()) };
}
async function ask(reader, client, extra = {}) {
  const verifier = word(50);
  const q = {
    client_id: client.client_id, redirect_uri: back, response_type: 'code', code_challenge_method: 'S256', state: 'st&1',
    code_challenge: createHash('sha256').update(verifier).digest('base64url'), resource: base + '/mcp', code: await reader.code(), ...extra,
  };
  const r = await fetch(base + '/authorize', { ...form(q), headers: { 'X-Forwarded-For': reader.ip } });
  return { r, verifier, q, to: r.headers.get('Location') && new URL(r.headers.get('Location')) };
}
const tokens = async (o) => {
  const r = await fetch(base + '/token', form(o));
  return { status: r.status, ...(await r.json()) };
};
async function connect(reader, client) {
  const { to, verifier } = await ask(reader, client);
  return tokens({ grant_type: 'authorization_code', code: to.searchParams.get('code'), code_verifier: verifier, client_id: client.client_id, redirect_uri: back });
}

test('a reader opens its inbox, and nobody else can', async () => {
  const a = newReader();
  assert.equal((await a.call('/v1/news')).status, 401);  // not open yet
  assert.deepEqual(await (await a.open()).json(), { ok: true, apps: [] });
  assert.equal((await a.open()).status, 200);
  const bad = { Authorization: `Bearer ${a.id}.${word(32)}` };
  for (const [path, method] of [['/v1/news', 'GET'], ['/v1/code', 'POST'], ['/v1/disconnect', 'POST'], ['/v1/close', 'POST'], ['/v1/reader', 'POST']])
    assert.equal((await fetch(base + path, { method, headers: bad, body: path === '/v1/reader' ? JSON.stringify({ send: word(32) }) : undefined })).status, 401, path);
  assert.equal((await fetch(base + '/v1/news')).status, 401);
  // The key for programs sends, but can't read or make codes.
  assert.equal((await fetch(base + '/v1/news', { headers: { Authorization: `Bearer ${a.id}.${a.send}` } })).status, 401);
  assert.equal((await fetch(base + '/v1/code', { method: 'POST', headers: { Authorization: `Bearer ${a.id}.${a.send}` } })).status, 401);
});

test('news waits until the reader has it', async () => {
  const a = newReader(), b = newReader();
  await a.open(); await b.open();
  assert.equal((await a.post('Good morning')).status, 200);
  assert.equal((await a.post(JSON.stringify({ title: 'Two', from: 'Me', sections: [{ heading: 'World', text: 'Line one\nLine two' }, { text: '' }] }))).status, 200);
  const one = await a.collect();
  assert.equal(one.news.length, 2);
  assert.equal(one.news[0].text, 'Good morning');
  assert.deepEqual(one.news[1].sections, [{ heading: 'World', text: 'Line one\nLine two' }]);
  assert.ok(Math.abs(one.news[1].at - Date.now() / 1000) < 10);
  assert.equal((await a.collect('')).news.length, 2, 'still there when the reader lost it');
  assert.equal((await b.collect()).news.length, 0, 'another reader sees nothing');
  const two = await a.collect(one.mark);
  assert.deepEqual([two.news.length, two.mark], [0, one.mark]);
  await a.post('Next day');
  assert.equal((await a.collect(two.mark)).news[0].text, 'Next day');
  assert.equal((await a.collect('other.999')).news.length, 1, 'a mark from an older inbox deletes nothing');
});

test('bad and long messages are refused', async () => {
  const a = newReader();
  await a.open();
  for (const body of ['', '   ', '{"title":', '{"title":"x"}', '{"title":"x","text":5}', '[]' && '{}', '{"sections":[{"heading":"only"}]}'])
    assert.equal((await a.post(body)).status, 400, body);
  assert.equal((await a.post('x'.repeat(16 * 1024 + 1))).status, 400);
  assert.equal((await a.post('x'.repeat(65 * 1024))).status, 413);
  assert.equal((await a.post('é'.repeat(8300))).status, 400, 'counted in bytes');
  assert.equal((await a.post('x'.repeat(16000))).status, 200);
  assert.equal((await a.post('hello', word(32))).status, 401);
  assert.equal((await a.collect()).news.length, 1);
});

test('the same text comes once, five wait, twenty a day', async () => {
  const a = newReader();
  await a.open();
  await a.post('same');
  assert.equal((await (await a.post('same')).json()).again, true);
  for (let i = 1; i < 20; i++) assert.equal((await a.post('n' + i)).status, 200);
  assert.equal((await a.post('n20')).status, 429);
  assert.deepEqual((await a.collect()).news.map((x) => x.text), ['n15', 'n16', 'n17', 'n18', 'n19']);
});

test('an app signs in with the code from the reader', async () => {
  const a = newReader();
  await a.open();
  const r = await fetch(base + '/mcp', { method: 'POST', body: '{}' });
  assert.equal(r.status, 401);
  const meta = /resource_metadata="([^"]+)"/.exec(r.headers.get('WWW-Authenticate'))[1];
  const res = await (await fetch(meta)).json();
  assert.equal(res.resource, base + '/mcp');
  const as = await (await fetch(res.authorization_servers[0] + '/.well-known/oauth-authorization-server')).json();
  assert.equal(as.issuer, base);
  assert.deepEqual(as.code_challenge_methods_supported, ['S256']);
  const client = await register();
  assert.equal(client.status, 201);
  const { r: page, to, verifier } = await ask(a, client);
  assert.equal(page.status, 303);
  assert.equal(to.origin + to.pathname, back);
  assert.deepEqual([to.searchParams.get('state'), to.searchParams.get('iss')], ['st&1', base]);
  const good = { grant_type: 'authorization_code', code: to.searchParams.get('code'), code_verifier: verifier, client_id: client.client_id, redirect_uri: back };
  const k = await tokens(good);
  assert.equal(k.status, 200);
  assert.equal((await tokens(good)).error, 'invalid_grant', 'a code works once');
  const said = await (await fetch(base + '/mcp', { method: 'POST', headers: { Authorization: 'Bearer ' + k.access_token }, body: JSON.stringify({ jsonrpc: '2.0', id: 1, method: 'tools/call', params: { name: 'send_news', arguments: { title: 'Hi', text: 'There' } } }) })).json();
  assert.equal(said.result.isError, false);
  const got = await a.collect();
  assert.deepEqual([got.news[0].title, got.news[0].from, got.apps], ['Hi', 'Claude', 1]);
  // What an app holds can't read news, make codes or close the inbox.
  for (const [path, method] of [['/v1/news', 'GET'], ['/v1/code', 'POST'], ['/v1/close', 'POST'], ['/v1/disconnect', 'POST']])
    for (const t of [k.access_token, k.refresh_token])
      assert.equal((await fetch(base + path, { method, headers: { Authorization: 'Bearer ' + t } })).status, 401, path);
  assert.equal((await fetch(base + '/mcp', { method: 'POST', body: '{}', headers: { Authorization: 'Bearer ' + k.refresh_token } })).status, 401);
  // Connecting again replaces the old connection; disconnecting ends all.
  const k2 = await connect(a, client);
  assert.equal((await a.post('x', k.access_token.split('.')[1])).status, 401);
  assert.equal((await a.post('x', k2.access_token.split('.')[1])).status, 200);
  assert.equal((await (await a.open()).json()).apps.length, 1);
  await a.call('/v1/disconnect', { method: 'POST' });
  assert.equal((await a.post('y', k2.access_token.split('.')[1])).status, 401);
  assert.equal((await a.post('y')).status, 200, 'the key for programs stays');
});

test('sign-in refuses what does not fit', async () => {
  const a = newReader();
  await a.open();
  const client = await register();
  for (const uris of [null, [], ['http://evil.example/x'], ['javascript:alert(1)'], ['https://a.example/#x'], ['https://u:p@a.example/']])
    assert.equal((await register('x', uris)).error, 'invalid_redirect_uri', String(uris));
  // Never sent on to an address the app didn't register.
  let t = await ask(a, client, { redirect_uri: 'https://evil.example/' });
  assert.deepEqual([t.r.status, t.to], [400, null]);
  t = await ask(a, { client_id: client.client_id.slice(0, -2) + 'xx' });
  assert.deepEqual([t.r.status, t.to], [400, null]);
  t = await ask(a, client, { code_challenge_method: 'plain' });
  assert.equal(t.to.searchParams.get('error'), 'invalid_request');
  t = await ask(a, client, { resource: 'https://other.example/mcp' });
  assert.equal(t.to.searchParams.get('error'), 'invalid_target');
  t = await ask(a, client, { stop: '1' });
  assert.equal(t.to.searchParams.get('error'), 'access_denied');
  t = await ask(a, client, { code: 'AAAA-AAAA' });
  assert.equal(t.r.status, 400);
  // The wrong proof, app or address: no keys, and the code is used up.
  for (const change of [{ code_verifier: word(50) }, { redirect_uri: 'https://claude.ai/other' }, { client_id: (await register('Other')).client_id }]) {
    const u = await ask(a, client);
    const q = { grant_type: 'authorization_code', code: u.to.searchParams.get('code'), code_verifier: u.verifier, client_id: client.client_id, redirect_uri: back };
    assert.equal((await tokens({ ...q, ...change })).error, 'invalid_grant');
    assert.equal((await tokens(q)).error, 'invalid_grant');
  }
  // A program on the computer may come back on any port.
  const local = await register('Tool', ['http://localhost/callback']);
  t = await ask(a, local, { redirect_uri: 'http://localhost:3118/callback' });
  assert.equal(t.to.port, '3118');
  t = await ask(a, local, { redirect_uri: 'http://localhost:3118/other' });
  assert.equal(t.r.status, 400);
});

test('codes: typed loosely, once, the newest only, ten tries', async () => {
  const a = newReader();
  await a.open();
  const client = await register();
  const old = await a.code(), code = await a.code();
  assert.match(code, /^[A-HJKMNP-Z2-9]{8}$/);
  assert.equal((await ask(a, client, { code: old })).r.status, 400);  // ask() made a newer one
  const c = await a.code();
  let t = await fetch(base + '/authorize', form({ client_id: client.client_id, redirect_uri: back, response_type: 'code', code_challenge_method: 'S256', code_challenge: 'a'.repeat(43), code: ` ${c.slice(0, 4).toLowerCase()} - ${c.slice(4)}` }));
  assert.equal(t.status, 303);
  t = await fetch(base + '/authorize', form({ client_id: client.client_id, redirect_uri: back, response_type: 'code', code_challenge_method: 'S256', code_challenge: 'a'.repeat(43), code: c }));
  assert.equal(t.status, 400);
  const b = newReader();
  await b.open();
  for (let i = 0; i < 10; i++) assert.equal((await ask(b, client, { code: 'BBBBBBBB' })).r.status, 400);
  assert.equal((await ask(b, client)).r.status, 429, 'even the right code, now');
  assert.equal((await ask(a, client)).r.status, 303, 'others are not held up');
});

test('the sign-in page shows who asks and runs nothing', async () => {
  const client = await register('<img src=x onerror=alert(1)>Claude');
  const q = new URLSearchParams({ client_id: client.client_id, redirect_uri: back, response_type: 'code', code_challenge_method: 'S256', code_challenge: 'a'.repeat(43), state: '"><script>alert(1)</script>' });
  const r = await fetch(base + '/authorize?' + q);
  const html = await r.text();
  assert.equal(r.status, 200);
  assert.ok(!html.includes('<img') && !html.includes('<script'));
  assert.ok(html.includes('claude.ai'));
  const csp = r.headers.get('Content-Security-Policy');
  assert.ok(csp.includes("default-src 'none'") && csp.includes("frame-ancestors 'none'") && csp.includes("form-action 'self' https://claude.ai"));
  assert.equal((await fetch(base + '/')).status, 200);
});

test('keys are renewed, and a copied one ends the connection', async () => {
  const a = newReader();
  await a.open();
  const client = await register();
  const k = await connect(a, client);
  const renew = (t, c = client) => tokens({ grant_type: 'refresh_token', refresh_token: t, client_id: c.client_id });
  assert.equal((await renew(k.refresh_token, await register('Other'))).error, 'invalid_grant');
  const k2 = await renew(k.refresh_token);
  const k3 = await renew(k.refresh_token);  // the answer got lost, or two at once
  for (const x of [k, k2, k3]) assert.equal((await a.post('via ' + x.access_token, x.access_token.split('.')[1])).status, 200);
  try {
    await later(2 * 3600e3);
    assert.equal((await a.post('late', k3.access_token.split('.')[1])).status, 401, 'old after an hour');
    const k4 = await renew(k3.refresh_token);
    assert.equal(k4.status, 200);
    assert.equal((await renew(k.refresh_token)).error, 'invalid_grant');
    assert.equal((await a.post('x', k4.access_token.split('.')[1])).status, 401);
    assert.equal((await renew(k4.refresh_token)).error, 'invalid_grant');
  } finally {
    await later(0);
  }
});

test('what is old goes away', async () => {
  const a = newReader(), b = newReader(), c = newReader();
  await a.open(); await b.open(); await c.open();
  const client = await register();
  const k = await connect(a, client);
  await a.post('old news');
  const code = await c.code();
  try {
    await later(16 * 60e3);
    assert.equal((await ask(c, client, { code })).r.status, 400, 'codes last 15 minutes');
    await later(3 * day + 1000);
    assert.equal((await a.collect()).news.length, 0, 'news lasts 3 days');
    await b.collect();
    await later(31 * day);
    assert.equal((await b.collect()).ok, true, 'a reader that looks stays');
    await later(100 * day);
    const k2 = await tokens({ grant_type: 'refresh_token', refresh_token: k.refresh_token, client_id: client.client_id });
    assert.equal(k2.status, 200, 'an app keeps its place for half a year');
    await later(500 * day);
    assert.equal((await a.call('/v1/news')).status, 401, 'an inbox nobody looks at is deleted');
    assert.equal((await a.open()).status, 200, 'and made again when the reader is back');
  } finally {
    await later(0);
  }
});

test('keys are stored only as prints, and strangers leave nothing behind', async () => {
  const a = newReader(), x = newReader();
  await a.open();
  const k = await connect(a, await register());
  const code = await a.code();
  await a.post('a text to find');
  await x.call('/v1/news'); await x.post('text'); await x.call('/v1/code', { method: 'POST' });
  const file = join(folder, 'news.db');
  const kept = readFileSync(file).toString('latin1');
  assert.ok(kept.includes('a text to find') && kept.includes('Claude') && kept.includes(a.id));
  for (const secret of [a.key, a.send, code, a.ip, k.access_token.split('.')[1], k.refresh_token.split('.')[1]]) assert.ok(!kept.includes(secret));
  assert.ok(!kept.includes(x.id));
  assert.equal(statSync(file).mode & 0o77, 0, 'only for the owner of the program');
  // Deleted is gone from the file too, not only from its lists.
  await a.collect((await a.collect()).mark);
  assert.ok(!readFileSync(file).toString('latin1').includes('a text to find'));
});

test('closing deletes everything', async () => {
  const a = newReader();
  await a.open();
  await a.post('x');
  assert.equal((await a.call('/v1/close', { method: 'POST' })).status, 200);
  assert.equal((await a.call('/v1/news')).status, 401);
  assert.equal((await a.post('x')).status, 401);
  assert.equal((await a.open()).status, 200);
  assert.equal((await a.collect()).news.length, 0);
});

test('nobody can fill the inbox with made-up readers', async () => {
  const first = newReader();
  let refused = 0;
  for (let i = 0; i < 32; i++) {
    const r = newReader();
    const x = await fetch(base + '/v1/reader', { method: 'POST', body: JSON.stringify({ send: r.send }), headers: { Authorization: `Bearer ${r.id}.${r.key}`, 'X-Forwarded-For': first.ip } });
    if (x.status === 429) refused++;
  }
  assert.equal(refused, 2);
});

// Only when the client is there: npm install --no-save @modelcontextprotocol/sdk
const sdk = await Promise.all([import('@modelcontextprotocol/sdk/client/index.js'), import('@modelcontextprotocol/sdk/client/streamableHttp.js')]).catch(() => null);
test('the official MCP client connects and sends', { skip: !sdk }, async () => {
  const { Client } = sdk[0], { StreamableHTTPClientTransport } = sdk[1];
  const a = newReader();
  await a.open();
  let saved = {}, went;
  const provider = {
    redirectUrl: 'http://localhost:9/callback',
    clientMetadata: { client_name: 'Desk tool', redirect_uris: ['http://localhost:9/callback'], grant_types: ['authorization_code', 'refresh_token'], response_types: ['code'], token_endpoint_auth_method: 'none' },
    clientInformation: () => saved.client, saveClientInformation: (c) => { saved.client = c; },
    tokens: () => saved.tokens, saveTokens: (t) => { saved.tokens = t; },
    codeVerifier: () => saved.verifier, saveCodeVerifier: (v) => { saved.verifier = v; },
    redirectToAuthorization: (u) => { went = u; },
  };
  const make = () => new StreamableHTTPClientTransport(new URL(base + '/mcp'), { authProvider: provider });
  const first = make();
  await assert.rejects(new Client({ name: 't', version: '1' }).connect(first));
  assert.equal(went.pathname, '/authorize');
  const q = Object.fromEntries(went.searchParams);
  const r = await fetch(base + '/authorize', form({ ...q, code: await a.code() }));
  await first.finishAuth(new URL(r.headers.get('Location')).searchParams.get('code'));
  const client = new Client({ name: 't', version: '1' });
  await client.connect(make());
  assert.deepEqual((await client.listTools()).tools.map((t) => t.name), ['send_news', 'inbox_status']);
  const send = (args) => client.callTool({ name: 'send_news', arguments: args });
  assert.ok(!(await send({ title: 'Morning', sections: [{ heading: 'World', text: 'All calm.' }] })).isError);
  assert.ok((await send({ title: 'No text' })).isError);
  assert.match((await client.callTool({ name: 'inbox_status', arguments: {} })).content[0].text, /^1 waiting/);
  const n = (await a.collect()).news[0];
  assert.deepEqual([n.title, n.from, n.sections[0].text], ['Morning', 'Desk tool', 'All calm.']);
  await client.close();
});

test('the newest protocol works too', async () => {
  const a = newReader();
  await a.open();
  const call = (method, params = {}, headers = {}) =>
    fetch(base + '/mcp', {
      method: 'POST',
      headers: { Authorization: `Bearer ${a.id}.${a.send}`, 'MCP-Protocol-Version': '2026-07-28', 'Mcp-Method': method, ...(params.name && { 'Mcp-Name': params.name }), ...headers },
      body: JSON.stringify({ jsonrpc: '2.0', id: 7, method, params: { ...params, _meta: { 'io.modelcontextprotocol/protocolVersion': '2026-07-28' } } }),
    });
  assert.ok((await (await call('server/discover')).json()).result.supportedVersions.includes('2025-11-25'));
  assert.equal((await (await call('tools/list')).json()).result.cacheScope, 'private');
  assert.equal((await (await call('tools/call', { name: 'send_news', arguments: { title: 'A', text: 'B' } })).json()).result.isError, false);
  assert.equal((await call('tools/list', {}, { 'Mcp-Method': 'ping' })).status, 400);
  assert.equal((await call('nothing')).status, 404);
  assert.equal((await fetch(base + '/mcp', { headers: { Authorization: `Bearer ${a.id}.${a.send}` } })).status, 405);
});

test('an app of one reader never reaches another', async () => {
  const a = newReader(), b = newReader();
  await a.open(); await b.open();
  const client = await register();
  const k = await connect(a, client);
  const [access, refresh] = [k.access_token.split('.')[1], k.refresh_token.split('.')[1]];
  assert.equal((await fetch(base + '/v1/news', { method: 'POST', body: 'x', headers: { Authorization: `Bearer ${b.id}.${access}` } })).status, 401);
  assert.equal((await tokens({ grant_type: 'refresh_token', refresh_token: b.id + '.' + refresh, client_id: client.client_id })).error, 'invalid_grant');
  await fetch(base + '/revoke', form({ token: b.id + '.' + refresh }));
  assert.equal((await a.post('still on', access)).status, 200, 'nobody else can end it');
  const { to, verifier } = await ask(a, client);
  assert.equal((await tokens({ grant_type: 'authorization_code', code: b.id + '.' + to.searchParams.get('code').split('.')[1], code_verifier: verifier, client_id: client.client_id, redirect_uri: back })).error, 'invalid_grant');
  await b.call('/v1/close', { method: 'POST' });
  assert.equal((await a.post('and still', access)).status, 200);
  await fetch(base + '/revoke', form({ token: k.refresh_token }));
  assert.equal((await a.post('over', access)).status, 401);
});

test('odd requests do no harm', async () => {
  const raw = (path, options = {}, body) =>
    new Promise((go, no) => {
      const r = rawRequest(base, { path, ...options }, (x) => { x.resume(); go(x.statusCode); });
      r.on('error', no);
      r.end(body);
    });
  assert.equal(await raw('//evil.example/authorize'), 404);
  assert.equal(await raw('http://evil.example/v1/news'), 400);
  assert.equal(await raw('/', { method: 'HEAD' }), 200);
  assert.equal(await raw('/v1/news', { method: 'DELETE' }), 405);
  assert.equal(await raw('/v1/news', { method: 'OPTIONS' }), 204);
  assert.equal(await raw('/', { headers: { Host: 'a b' } }), 400);
  assert.equal(await raw('/%ff%00', {}), 404);
  // Longer than any message may be, also when the length isn't told.
  for (const headers of [{}, { 'Transfer-Encoding': 'chunked' }]) assert.equal(await raw('/v1/news', { method: 'POST', headers }, 'x'.repeat(65 * 1024)), 413);
  // Someone who hangs up in the middle.
  await new Promise((go) => {
    const s = rawConnect(server.address().port, '127.0.0.1', () => { s.write('POST /mcp HTTP/1.1\r\nHost: x\r\nContent-Length: 50\r\n\r\nabc'); setTimeout(() => { s.destroy(); go(); }, 50); });
  });
  assert.equal((await fetch(base + '/')).status, 200);
});

test('a made-up address in front does not get around the limits', async () => {
  const client = await register();
  const q = { client_id: client.client_id, redirect_uri: back, response_type: 'code', code_challenge_method: 'S256', code_challenge: 'a'.repeat(43), code: 'BBBBBBBB' };
  const seen = [];
  for (let i = 0; i < 11; i++) seen.push((await fetch(base + '/authorize', { ...form(q), headers: { 'X-Forwarded-For': `1.2.3.${i}, 10.9.9.9` } })).status);
  assert.deepEqual(seen, [...Array(10).fill(400), 429]);
});

test('started as a program, twice on one file, and started again', async () => {
  const data = mkdtempSync(join(tmpdir(), 'ezread-news-'));
  const start = async (port) => {
    const p = spawn(process.execPath, [new URL('../server.js', import.meta.url).pathname], { env: { ...process.env, PORT: String(port), DATA_DIR: join(data, 'kept'), PUBLIC_URL: 'https://news.example.com/' }, stdio: ['ignore', 'pipe', 'inherit'] });
    await new Promise((go, no) => { p.stdout.once('data', go); p.once('exit', () => no(new Error('did not start'))); });
    return { url: 'http://127.0.0.1:' + port, stop: () => new Promise((go) => { p.once('exit', go); p.kill('SIGTERM'); }) };
  };
  const first = 20000 + Math.floor(Math.random() * 20000);
  let one = await start(first), two = await start(first + 1);
  const id = word(16), key = word(32), send = word(32);
  const go = (url, path, body, k = key) => fetch(url + path, { method: body === undefined ? 'GET' : 'POST', body, headers: { Authorization: `Bearer ${id}.${k}` } });
  try {
    assert.equal((await go(one.url, '/v1/reader', JSON.stringify({ send }))).status, 200);
    assert.equal((await (await go(two.url, '/v1/code', '{}')).json()).address, 'https://news.example.com/mcp');
    // Both at once: nothing is lost, nothing comes twice.
    const all = await Promise.all(Array.from({ length: 20 }, (_, i) => go(i % 2 ? one.url : two.url, '/v1/news', 'n' + (i % 5), send)));
    assert.deepEqual(new Set(all.map((r) => r.status)), new Set([200]));
    assert.equal((await (await go(one.url, '/v1/news')).json()).news.length, 5);
    await one.stop(); await two.stop();
    one = two = await start(first + 2);
    assert.deepEqual((await (await go(one.url, '/v1/news')).json()).news.map((n) => n.text).sort(), ['n0', 'n1', 'n2', 'n3', 'n4'], 'a new start keeps everything');
  } finally {
    await one.stop();
    rmSync(data, { recursive: true });
  }
});
