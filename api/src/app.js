// The news API for EZREAD readers.
//
// A reader at home sleeps and can't be reached from the internet. So apps
// leave the news here, and the reader picks it up when it wakes. See README.md.
import { bearer, json, problem, read } from './util.js';
import { authorize, metadata, register, revoke, token } from './oauth.js';
import { codeMinutes } from './store.js';
import { homePage } from './pages.js';
import { longest, newsFrom } from './news.js';
import { mcp } from './mcp.js';

export const maxBody = 4 * longest;
// Metadata and keys may be asked for by apps that run in a browser.
const open = {
  'Access-Control-Allow-Origin': '*',
  'Access-Control-Allow-Methods': 'GET, POST, OPTIONS',
  'Access-Control-Allow-Headers': '*, Authorization',
  'Access-Control-Expose-Headers': 'WWW-Authenticate',
};

// at: { store, origin: the address people use, address: who is calling }
async function route(request, at) {
  const { store, origin, address } = at;
  const url = new URL(request.url);
  const path = url.pathname;
  const post = request.method === 'POST';
  if (request.method === 'OPTIONS') return new Response(null, { status: 204 });
  if (request.method !== 'GET' && !post) return problem(405, 'Use GET or POST');
  store.sweep();

  if (path === '/' && !post) return homePage(origin);
  if (path.startsWith('/.well-known/') && !post) return metadata(origin, path) || problem(404, 'Not found');
  if (path === '/register' && post) return register(request, store);
  if (path === '/authorize') return authorize(request, url, at);
  if (path === '/token' && post) return token(request, store);
  if (path === '/revoke' && post) return revoke(request, store);

  const who = bearer(request);
  if (path === '/mcp' || path === '/v1/news') {
    // The reader itself, picking up.
    if (path === '/v1/news' && !post) {
      const r = who && store.collect(who.id, who.secret, url.searchParams.get('after'));
      return r ? json(r) : problem(401, 'This is not the key of a reader');
    }
    const sender = who && store.sender(who.id, who.secret);
    if (!sender)
      return problem(401, 'Connect this app to an EZREAD first', {
        'WWW-Authenticate': `Bearer resource_metadata="${origin}/.well-known/oauth-protected-resource/mcp", scope="news offline_access"`,
      });
    if (!post) return problem(405, 'Use POST', { Allow: 'POST' });
    const body = await read(request, maxBody);
    if (body === null) return problem(413, 'The message is longer than 16 KB');
    if (path === '/mcp') return mcp(request, body, { put: (news) => store.put(who.id, news), status: () => store.status(who.id) }, sender);
    const { news, error } = newsFrom(body, sender.name);
    if (error) return problem(400, error);
    const r = store.put(who.id, news);
    return r.full ? problem(429, 'Only 20 briefings in 24 hours') : json(r);
  }

  // The rest is for readers.
  if (path.startsWith('/v1/') && post) {
    if (!who) return problem(401, 'This is not the key of a reader');
    let r;
    if (path === '/v1/reader') {
      let q = {};
      try {
        q = JSON.parse((await read(request, 1024)) || '{}');
      } catch {}
      if (!/^[a-z0-9]{24,48}$/.test(q?.send || '') || who.secret.length < 24) return problem(400, 'Send the key for programs as "send"');
      if (!store.exists(who.id) && !store.count('reader', address, 30, 24 * 60)) return problem(429, 'Too many new readers from here today');
      r = store.open(who.id, who.secret, q.send);
    } else if (path === '/v1/code') {
      const code = store.code(who.id, who.secret);
      r = code && { ok: true, code, minutes: codeMinutes, address: origin + '/mcp' };
    } else if (path === '/v1/disconnect') {
      r = store.disconnect(who.id, who.secret);
    } else if (path === '/v1/close') {
      r = store.forget(who.id, who.secret);
    } else {
      return problem(404, 'Not found');
    }
    return r ? json(r) : problem(401, 'This is not the key of a reader');
  }
  return problem(404, 'Not found');
}

export async function answer(request, at) {
  let r;
  try {
    r = await route(request, at);
  } catch (e) {
    console.error('Error:', e?.message);
    r = problem(500, 'Something went wrong here. Try again later');
  }
  const path = new URL(request.url).pathname;
  if (path !== '/' && path !== '/authorize') for (const k in open) r.headers.set(k, open[k]);
  return r;
}
