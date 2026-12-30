// The online inbox for EZREAD readers.
//
// A reader at home sleeps and can't be reached from the internet. So apps
// leave the news here, and the reader picks it up when it wakes. See README.md.
import { bearer, json, problem, read } from './util.js';
import { authorize, metadata, register, revoke, token } from './oauth.js';
import { codeMinutes } from './desk.js';
import { homePage } from './pages.js';
import { longest, newsFrom } from './news.js';
import { mcp } from './mcp.js';

export { Reader } from './reader.js';
export { Desk } from './desk.js';

const maxBody = 4 * longest;
// Metadata and keys may be asked for by apps that run in a browser.
const open = { 'Access-Control-Allow-Origin': '*', 'Access-Control-Allow-Methods': 'GET, POST, OPTIONS', 'Access-Control-Allow-Headers': '*, Authorization', 'Access-Control-Expose-Headers': 'WWW-Authenticate' };

async function answer(request, env) {
  const url = new URL(request.url);
  const path = url.pathname;
  const post = request.method === 'POST';
  const desk = env.DESK.getByName('desk');
  const address = request.headers.get('CF-Connecting-IP') || '';
  if (request.method === 'OPTIONS') return new Response(null, { status: 204 });
  if (request.method !== 'GET' && !post) return problem(405, 'Use GET or POST');

  if (path === '/' && !post) return homePage(url.origin);
  if (path.startsWith('/.well-known/') && !post) return metadata(url.origin, path) || problem(404, 'Not found');
  if (path === '/register' && post) return register(request, desk);
  if (path === '/authorize') return authorize(request, url, desk, env, address);
  if (path === '/token' && post) return token(request, env, desk);
  if (path === '/revoke' && post) return revoke(request, env);

  if (path === '/mcp' || path === '/v1/news') {
    const who = bearer(request);
    const reader = who && env.READERS.getByName(who.id);
    // The reader itself, picking up.
    if (path === '/v1/news' && !post) {
      const r = reader && (await reader.collect(who.secret, url.searchParams.get('after')));
      return r ? json(r) : problem(401, 'This is not the key of a reader');
    }
    const sender = reader && (await reader.sender(who.secret));
    if (!sender)
      return problem(401, 'Connect this app to an EZREAD first', {
        'WWW-Authenticate': `Bearer resource_metadata="${url.origin}/.well-known/oauth-protected-resource/mcp", scope="news offline_access"`,
      });
    if (!post) return problem(405, 'Use POST', { Allow: 'POST' });
    const body = await read(request, maxBody);
    if (body === null) return problem(413, 'The message is longer than 16 KB');
    if (path === '/mcp') return mcp(request, body, reader, sender);
    const { news, error } = newsFrom(body, sender.name);
    if (error) return problem(400, error);
    const r = await reader.put(news);
    return r.full ? problem(429, 'Only 20 briefings in 24 hours') : json(r);
  }

  // The rest is for readers.
  if (path.startsWith('/v1/') && post) {
    const who = bearer(request);
    if (!who) return problem(401, 'This is not the key of a reader');
    const reader = env.READERS.getByName(who.id);
    let r;
    if (path === '/v1/reader') {
      let q = {};
      try {
        q = JSON.parse((await read(request, 1024)) || '{}');
      } catch {}
      if (!/^[a-z0-9]{24,48}$/.test(q?.send || '') || who.secret.length < 24) return problem(400, 'Send the key for programs as "send"');
      if (!(await reader.exists()) && !(await desk.count('reader', address, 30, 24 * 60))) return problem(429, 'Too many new readers from here today');
      r = await reader.open(who.secret, q.send);
    } else if (path === '/v1/code') {
      r = (await reader.isReader(who.secret)) && { ok: true, code: await desk.code(who.id), minutes: codeMinutes, address: url.origin + '/mcp' };
    } else if (path === '/v1/disconnect') {
      r = await reader.disconnect(who.secret);
    } else if (path === '/v1/close') {
      r = await reader.close(who.secret);
    } else {
      return problem(404, 'Not found');
    }
    return r ? json(r) : problem(401, 'This is not the key of a reader');
  }
  return problem(404, 'Not found');
}

export default {
  async fetch(request, env) {
    let r;
    try {
      r = await answer(request, env);
    } catch (e) {
      console.error(e?.message);
      r = problem(500, 'Something went wrong here. Try again later');
    }
    const path = new URL(request.url).pathname;
    if (path === '/' || path === '/authorize') return r;
    r = new Response(r.body, r);
    for (const k in open) r.headers.set(k, open[k]);
    return r;
  },
};
