// Between Node's web server and app.js, which works with Request and Response.
import { createServer } from 'node:http';
import { answer, maxBody } from './app.js';
import { problem } from './util.js';

// Reads the whole body, or gives null when it is longer than any message may be.
async function bodyOf(req) {
  const parts = [];
  let size = 0;
  for await (const part of req) {
    size += part.length;
    if (size > maxBody) return null;
    parts.push(part);
  }
  return Buffer.concat(parts);
}

// Who is calling. Each proxy adds the address it was called from at the end of
// X-Forwarded-For. Anything further to the front may be made up by the caller.
export function callerOf(req, proxies) {
  const list = String(req.headers['x-forwarded-for'] || '').split(',').map((s) => s.trim()).filter(Boolean);
  return (proxies > 0 && list.at(-proxies)) || req.socket.remoteAddress || '';
}

export function makeServer({ store, publicUrl = '', proxies = 0 }) {
  const send = async (res, r) => {
    res.statusCode = r.status;
    r.headers.forEach((value, name) => res.setHeader(name, value));
    res.end(Buffer.from(await r.arrayBuffer()));
  };
  const server = createServer({ requestTimeout: 30e3, headersTimeout: 15e3 }, async (req, res) => {
    try {
      const origin = publicUrl || 'http://' + (req.headers.host || 'localhost');
      const url = req.url.startsWith('/') && URL.parse(origin + req.url);
      if (!url) return await send(res, problem(400, 'Not an address'));
      const body = await bodyOf(req);
      if (body === null) {
        res.setHeader('Connection', 'close');
        return await send(res, problem(413, 'The message is longer than 16 KB'));
      }
      const method = req.method === 'HEAD' && url.pathname === '/' ? 'GET' : req.method;
      if (!['GET', 'POST', 'OPTIONS'].includes(method)) return await send(res, problem(405, 'Use GET or POST'));
      const headers = new Headers();
      for (const [k, v] of Object.entries(req.headers)) if (typeof v === 'string') headers.set(k, v);
      const request = new Request(url, { method, headers, body: method === 'POST' ? body : undefined });
      await send(res, await answer(request, { store, origin, address: callerOf(req, proxies) }));
    } catch (e) {
      // The caller hung up, or sent something no program sends.
      if (!res.headersSent && !res.destroyed) await send(res, problem(400, 'This could not be read')).catch(() => res.destroy());
      else res.destroy();
    }
  });
  return server;
}
