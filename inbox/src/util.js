// Small helpers. Keys are never stored, only their SHA-256.

const letters = 'abcdefghjkmnpqrstuvwxyz23456789';

export function random(n, alphabet = letters) {
  let s = '';
  while (s.length < n) {
    for (const b of crypto.getRandomValues(new Uint8Array(n * 2))) {
      // Leave out the uneven rest, so every letter is equally likely.
      if (b < 256 - (256 % alphabet.length) && s.length < n) s += alphabet[b % alphabet.length];
    }
  }
  return s;
}

const text = new TextEncoder();

export function base64url(bytes) {
  return btoa(String.fromCharCode(...new Uint8Array(bytes))).replace(/\+/g, '-').replace(/\//g, '_').replace(/=+$/, '');
}

export function fromBase64url(s) {
  return Uint8Array.from(atob(s.replace(/-/g, '+').replace(/_/g, '/')), (c) => c.charCodeAt(0));
}

export async function hash(s) {
  return base64url(await crypto.subtle.digest('SHA-256', text.encode(s)));
}

export async function sign(secret, s) {
  const key = await crypto.subtle.importKey('raw', text.encode(secret), { name: 'HMAC', hash: 'SHA-256' }, false, ['sign']);
  return base64url(await crypto.subtle.sign('HMAC', key, text.encode(s)));
}

// Compared in constant time, so the answer time gives nothing away.
export function same(a, b) {
  if (typeof a !== 'string' || typeof b !== 'string' || a.length !== b.length) return false;
  let d = 0;
  for (let i = 0; i < a.length; i++) d |= a.charCodeAt(i) ^ b.charCodeAt(i);
  return d === 0;
}

export const now = (env) => Date.now() + (Number(env.CLOCK_AHEAD) || 0);  // CLOCK_AHEAD: only in tests

export function json(body, status = 200, headers = {}) {
  return new Response(JSON.stringify(body), {
    status,
    headers: { 'Content-Type': 'application/json', 'Cache-Control': 'no-store', 'X-Content-Type-Options': 'nosniff', ...headers },
  });
}

export const problem = (status, error, headers) => json({ ok: false, error }, status, headers);

// The body as text, or null when it is longer than allowed.
export async function read(request, max) {
  if (Number(request.headers.get('Content-Length')) > max) return null;
  if (!request.body) return '';
  const parts = [];
  let size = 0;
  for await (const part of request.body) {
    size += part.length;
    if (size > max) return null;
    parts.push(part);
  }
  const all = new Uint8Array(size);
  let at = 0;
  for (const part of parts) {
    all.set(part, at);
    at += part.length;
  }
  return new TextDecoder().decode(all);
}

// "Authorization: Bearer <reader>.<secret>" in two parts, or null.
export function bearer(request) {
  const m = /^Bearer ([a-z0-9]{16})\.([A-Za-z0-9._-]{16,120})$/i.exec(request.headers.get('Authorization') || '');
  return m && { id: m[1], secret: m[2] };
}
