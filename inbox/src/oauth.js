// Signing apps in without accounts: the owner types the code their EZREAD
// shows, and the app gets keys that can only send news to that one reader.
import { base64url, fromBase64url, hash, json, read, same, sign } from './util.js';
import { connectPage, donePage } from './pages.js';

const scope = 'news';

export function metadata(origin, path) {
  if (path === '/.well-known/oauth-protected-resource' || path === '/.well-known/oauth-protected-resource/mcp')
    return json({
      resource: origin + '/mcp',
      resource_name: 'EZREAD',
      authorization_servers: [origin],
      scopes_supported: [scope, 'offline_access'],
      bearer_methods_supported: ['header'],
    });
  if (path === '/.well-known/oauth-authorization-server')
    return json({
      issuer: origin,
      authorization_endpoint: origin + '/authorize',
      token_endpoint: origin + '/token',
      registration_endpoint: origin + '/register',
      revocation_endpoint: origin + '/revoke',
      scopes_supported: [scope, 'offline_access'],
      response_types_supported: ['code'],
      response_modes_supported: ['query'],
      grant_types_supported: ['authorization_code', 'refresh_token'],
      token_endpoint_auth_methods_supported: ['none'],
      revocation_endpoint_auth_methods_supported: ['none'],
      code_challenge_methods_supported: ['S256'],
      authorization_response_iss_parameter_supported: true,
    });
  return null;
}

const wrong = (error, error_description, status = 400) => json({ error, error_description }, status);
const isLocal = (u) => u.protocol === 'http:' && ['localhost', '127.0.0.1', '[::1]'].includes(u.hostname);

// https anywhere, or a program on the owner's own computer.
function redirectOk(s) {
  if (typeof s !== 'string' || s.length > 400) return false;
  try {
    const u = new URL(s);
    return (u.protocol === 'https:' || isLocal(u)) && !u.hash && !u.username && !u.password;
  } catch {
    return false;
  }
}

function redirectKnown(list, given) {
  if (list.includes(given)) return true;
  // A program on the computer listens on a new port each time.
  const plain = (s) => { const u = new URL(s); u.port = ''; return u.href; };
  return redirectOk(given) && isLocal(new URL(given)) && list.some((s) => isLocal(new URL(s)) && plain(s) === plain(given));
}

// The registration is written into the client's name and signed, so nothing
// has to be stored for apps that never finish.
export async function register(request, desk) {
  let q;
  try {
    q = JSON.parse(await read(request, 16 * 1024));
  } catch {}
  const uris = q?.redirect_uris;
  if (!Array.isArray(uris) || !uris.length || uris.length > 5 || !uris.every(redirectOk))
    return wrong('invalid_redirect_uri', 'Give one to five https addresses');
  const name = (typeof q.client_name === 'string' ? q.client_name : '').replace(/[^\p{L}\p{N} .&()+-]/gu, '').trim().slice(0, 40) || 'An app';
  const packed = base64url(new TextEncoder().encode(JSON.stringify({ name, uris })));
  return json(
    {
      client_id: packed + '.' + (await sign(await desk.secret(), 'client ' + packed)),
      client_name: name,
      redirect_uris: uris,
      grant_types: ['authorization_code', 'refresh_token'],
      response_types: ['code'],
      token_endpoint_auth_method: 'none',
      scope: scope + ' offline_access',
    },
    201,
  );
}

async function clientFrom(id, desk) {
  const [packed, mac, more] = String(id || '').split('.');
  if (!packed || !mac || more !== undefined || !same(mac, await sign(await desk.secret(), 'client ' + packed))) return null;
  return JSON.parse(new TextDecoder().decode(fromBase64url(packed)));
}

export async function authorize(request, url, desk, env, address) {
  let q = url.searchParams;
  if (request.method === 'POST') q = new URLSearchParams((await read(request, 16 * 1024)) || '');
  const client = await clientFrom(q.get('client_id'), desk);
  const redirect = q.get('redirect_uri') || (client?.uris.length === 1 ? client.uris[0] : '');
  // Without a client we know, there is no address that is safe to go back to.
  if (!client || !redirectKnown(client.uris, redirect))
    return donePage('This link does not work', 'Go back to the app and connect EZREAD again.', 400);

  const back = (values) => {
    const to = new URL(redirect);
    for (const [k, v] of Object.entries({ ...values, state: q.get('state'), iss: url.origin })) if (v) to.searchParams.set(k, v);
    return new Response(null, { status: 303, headers: { Location: to.href, 'Cache-Control': 'no-store', 'Referrer-Policy': 'no-referrer' } });
  };
  if (q.get('response_type') !== 'code') return back({ error: 'unsupported_response_type' });
  if (q.get('code_challenge_method') !== 'S256' || !/^[A-Za-z0-9_-]{43}$/.test(q.get('code_challenge') || ''))
    return back({ error: 'invalid_request', error_description: 'S256 PKCE is needed' });
  const resource = q.get('resource');
  if (resource && resource.replace(/\/$/, '') !== url.origin && resource !== url.origin + '/mcp') return back({ error: 'invalid_target' });

  const page = (problem, status) => connectPage({ client, redirect, q, problem, status });
  if (request.method !== 'POST') return page();
  if (q.get('stop')) return back({ error: 'access_denied' });
  if (!(await desk.count('code', address, 10, 15))) return page('Too many tries. Wait 15 minutes, then get a new code.', 429);
  const code = (q.get('code') || '').toUpperCase().replace(/[^A-Z0-9]/g, '');
  const id = code.length === 8 ? await desk.use(code) : null;
  if (!id) return page('That code is wrong or too old. Codes work once, for 15 minutes.', 400);
  const secret = await env.READERS.getByName(id).grant({ client: await hash(q.get('client_id')), redirect, challenge: q.get('code_challenge'), name: client.name });
  if (!secret) return page('That reader has no inbox any more. Get a new code on it.', 400);
  return back({ code: id + '.' + secret });
}

export async function token(request, env, desk) {
  const q = new URLSearchParams((await read(request, 16 * 1024)) || '');
  const split = (s) => /^([a-z0-9]{16})\.([a-z0-9]{40,48})$/.exec(s || '');
  if (!(await clientFrom(q.get('client_id'), desk))) return wrong('invalid_client', 'Register again', 401);
  let id, keys;
  if (q.get('grant_type') === 'authorization_code') {
    const m = split(q.get('code'));
    const verifier = q.get('code_verifier') || '';
    if (m && /^[A-Za-z0-9._~-]{43,128}$/.test(verifier))
      keys = await env.READERS.getByName((id = m[1])).redeem(m[2], await hash(q.get('client_id')), q.get('redirect_uri') || '', await hash(verifier));
  } else if (q.get('grant_type') === 'refresh_token') {
    const m = split(q.get('refresh_token'));
    if (m) keys = await env.READERS.getByName((id = m[1])).refresh(m[2], await hash(q.get('client_id')));
  } else {
    return wrong('unsupported_grant_type', 'Use authorization_code or refresh_token');
  }
  if (!keys) return wrong('invalid_grant', 'Connect EZREAD again');
  return json({
    access_token: id + '.' + keys.access,
    token_type: 'Bearer',
    expires_in: keys.seconds,
    refresh_token: id + '.' + keys.refresh,
    scope: scope + ' offline_access',
  }, 200, { Pragma: 'no-cache' });
}

export async function revoke(request, env) {
  const q = new URLSearchParams((await read(request, 16 * 1024)) || '');
  const m = /^([a-z0-9]{16})\.([a-z0-9]{40,48})$/.exec(q.get('token') || '');
  if (m) await env.READERS.getByName(m[1]).revoke(m[2]);
  return json({});
}
