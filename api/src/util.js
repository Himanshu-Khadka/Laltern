// Small helpers. Keys are never stored, only their SHA-256.
import { createHash, createHmac, randomInt, timingSafeEqual } from 'node:crypto';

const letters = 'abcdefghjkmnpqrstuvwxyz23456789';

export function random(n, alphabet = letters) {
  let s = '';
  while (s.length < n) s += alphabet[randomInt(alphabet.length)];
  return s;
}

export const base64url = (s) => Buffer.from(s).toString('base64url');
export const fromBase64url = (s) => Buffer.from(s, 'base64url').toString();
export const hash = (s) => createHash('sha256').update(s).digest('base64url');
export const sign = (secret, s) => createHmac('sha256', secret).update(s).digest('base64url');

// Compared in constant time, so the answer time gives nothing away.
export function same(a, b) {
  if (typeof a !== 'string' || typeof b !== 'string') return false;
  const x = Buffer.from(a), y = Buffer.from(b);
  return x.length === y.length && timingSafeEqual(x, y);
}

export function json(body, status = 200, headers = {}) {
  return new Response(JSON.stringify(body), {
    status,
    headers: { 'Content-Type': 'application/json', 'Cache-Control': 'no-store', 'X-Content-Type-Options': 'nosniff', ...headers },
  });
}

export const problem = (status, error, headers) => json({ ok: false, error }, status, headers);

// The body as text, or null when it is longer than allowed.
export async function read(request, max) {
  const all = await request.arrayBuffer();
  return all.byteLength > max ? null : new TextDecoder().decode(all);
}

// "Authorization: Bearer <reader>.<secret>" in two parts, or null.
export function bearer(request) {
  const m = /^Bearer ([a-z0-9]{16})\.([A-Za-z0-9._-]{16,120})$/.exec((request.headers.get('Authorization') || '').replace(/^bearer /i, 'Bearer '));
  return m && { id: m[1], secret: m[2] };
}
