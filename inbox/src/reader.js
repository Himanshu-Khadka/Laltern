// One reader's inbox: the news waiting for it, and the apps that may send.
import { DurableObject } from 'cloudflare:workers';
import { hash, now, random, same } from './util.js';

const minute = 60e3, hour = 60 * minute, day = 24 * hour;
export const keepNews = 3 * day;
const maxWaiting = 5, maxPerDay = 20, maxApps = 10;
const accessLife = hour, refreshLife = 180 * day, codeLife = 5 * minute, grace = 10 * minute;
const idleLife = 400 * day, unusedLife = 30 * day;

export class Reader extends DurableObject {
  constructor(ctx, env) {
    super(ctx, env);
    this.sql = ctx.storage.sql;
  }

  // Only made for a real reader, so that made-up names leave nothing behind.
  tables() {
    this.sql.exec(`
      CREATE TABLE IF NOT EXISTS me (id INTEGER PRIMARY KEY CHECK (id = 1), key TEXT, send TEXT, epoch TEXT, seen INTEGER);
      CREATE TABLE IF NOT EXISTS news (n INTEGER PRIMARY KEY AUTOINCREMENT, at INTEGER, print TEXT, body TEXT);
      CREATE TABLE IF NOT EXISTS sent (at INTEGER, print TEXT);
      CREATE TABLE IF NOT EXISTS apps (id TEXT PRIMARY KEY, name TEXT, client TEXT, since INTEGER, used INTEGER);
      CREATE TABLE IF NOT EXISTS tokens (hash TEXT PRIMARY KEY, app TEXT, kind TEXT, until INTEGER, replaced INTEGER);
      CREATE TABLE IF NOT EXISTS codes (hash TEXT PRIMARY KEY, until INTEGER, client TEXT, redirect TEXT, challenge TEXT, name TEXT);`);
  }

  one(query, ...args) {
    return this.sql.exec(query, ...args).toArray()[0];
  }

  me() {
    if (!this.one("SELECT 1 FROM sqlite_master WHERE type = 'table' AND name = 'me'")) return undefined;
    return this.one('SELECT * FROM me');
  }

  // Throws away what is too old and sets the alarm for the next time.
  async tidy() {
    const me = this.me();
    if (!me) return;
    const t = now(this.env);
    this.sql.exec('DELETE FROM news WHERE at <= ?', t - keepNews);
    this.sql.exec('DELETE FROM sent WHERE at <= ?', t - day);
    this.sql.exec('DELETE FROM codes WHERE until <= ?', t);
    this.sql.exec('DELETE FROM tokens WHERE until <= ?', t);
    this.sql.exec("DELETE FROM apps WHERE id NOT IN (SELECT app FROM tokens WHERE kind = 'refresh')");
    const life = this.one('SELECT 1 FROM apps') ? idleLife : unusedLife;
    if (me.seen + life <= t) return this.forget();
    const oldest = this.one('SELECT MIN(at) AS at FROM news').at;
    await this.ctx.storage.setAlarm(Date.now() + Math.max(minute, (oldest ? Math.min(oldest + keepNews, me.seen + life) : me.seen + life) - t));
  }

  async alarm() {
    await this.tidy();
  }

  async forget() {
    await this.ctx.storage.deleteAlarm();
    await this.ctx.storage.deleteAll();
    return { ok: true };
  }

  // ---- for the reader itself

  exists() {
    return !!this.me();
  }

  // The first call with a new, random name makes the inbox and sets its keys.
  async open(key, send) {
    await this.tidy();
    const t = now(this.env);
    const me = this.me();
    if (me && !same(me.key, await hash(key))) return null;
    if (me) this.sql.exec('UPDATE me SET seen = ?, send = ?', t, await hash(send));
    else {
      this.tables();
      this.sql.exec('INSERT INTO me VALUES (1, ?, ?, ?, ?)', await hash(key), await hash(send), random(8), t);
    }
    await this.tidy();
    return { ok: true, apps: this.apps() };
  }

  async isReader(key) {
    const me = this.me();
    return !!me && same(me.key, await hash(key));
  }

  apps() {
    return this.sql.exec('SELECT name, since, used FROM apps ORDER BY since').toArray()
      .map((a) => ({ name: a.name, since: Math.floor(a.since / 1000), used: Math.floor(a.used / 1000) }));
  }

  // `after` is the mark of the last call: what came before it has reached the
  // reader and is deleted.
  async collect(key, after) {
    await this.tidy();
    if (!(await this.isReader(key))) return null;
    const me = this.me();
    const [epoch, n] = String(after || '').split('.');
    if (epoch === me.epoch && /^\d{1,12}$/.test(n)) this.sql.exec('DELETE FROM news WHERE n <= ?', Number(n));
    this.sql.exec('UPDATE me SET seen = ?', now(this.env));
    await this.tidy();
    const rows = this.sql.exec('SELECT n, at, body FROM news ORDER BY n').toArray();
    const last = rows.length ? rows.at(-1).n : epoch === me.epoch && /^\d{1,12}$/.test(n) ? Number(n) : 0;
    return {
      ok: true,
      mark: me.epoch + '.' + last,
      apps: this.apps().length,
      news: rows.map((r) => ({ ...JSON.parse(r.body), at: Math.floor(r.at / 1000) })),
    };
  }

  async disconnect(key) {
    if (!(await this.isReader(key))) return null;
    for (const table of ['apps', 'tokens', 'codes']) this.sql.exec('DELETE FROM ' + table);
    return { ok: true };
  }

  async close(key) {
    return (await this.isReader(key)) ? this.forget() : null;
  }

  // ---- for apps

  // Who is calling: the owner's own key for programs, or a connected app.
  async sender(secret) {
    const me = this.me();
    if (!me) return null;
    const h = await hash(secret);
    if (same(me.send, h)) return { name: '' };
    const t = now(this.env);
    const k = this.one("SELECT app FROM tokens WHERE hash = ? AND kind = 'access' AND until > ?", h, t);
    if (!k) return null;
    this.sql.exec('UPDATE apps SET used = ? WHERE id = ?', t, k.app);
    return { name: this.one('SELECT name FROM apps WHERE id = ?', k.app)?.name || '' };
  }

  async put(news) {
    await this.tidy();
    if (!this.me()) return { ok: false, full: true };
    const t = now(this.env);
    const body = JSON.stringify(news);
    const print = await hash(body);
    // Apps try again when an answer gets lost. The same text comes once a day.
    if (this.one('SELECT 1 FROM sent WHERE print = ?', print)) return { ok: true, again: true };
    if (this.one('SELECT COUNT(*) AS n FROM sent').n >= maxPerDay) return { ok: false, full: true };
    this.sql.exec('INSERT INTO news (at, print, body) VALUES (?, ?, ?)', t, print, body);
    this.sql.exec('INSERT INTO sent VALUES (?, ?)', t, print);
    this.sql.exec('DELETE FROM news WHERE n NOT IN (SELECT n FROM news ORDER BY n DESC LIMIT ?)', maxWaiting);
    await this.tidy();
    return { ok: true };
  }

  async status() {
    await this.tidy();
    if (!this.me()) return { waiting: 0, seen: 0 };
    return { waiting: this.one('SELECT COUNT(*) AS n FROM news').n, seen: this.me()?.seen || 0 };
  }

  // ---- signing apps in (see oauth.js)

  async grant({ client, redirect, challenge, name }) {
    if (!this.me()) return null;
    const secret = random(40);
    this.sql.exec('INSERT INTO codes VALUES (?, ?, ?, ?, ?, ?)', await hash(secret), now(this.env) + codeLife, client, redirect, challenge, name);
    return secret;
  }

  async issue(app) {
    const t = now(this.env);
    const access = random(40), refresh = random(48);
    this.sql.exec('INSERT INTO tokens VALUES (?, ?, ?, ?, NULL)', await hash(access), app, 'access', t + accessLife);
    this.sql.exec('INSERT INTO tokens VALUES (?, ?, ?, ?, NULL)', await hash(refresh), app, 'refresh', t + refreshLife);
    await this.tidy();
    return { access, refresh, seconds: accessLife / 1000 };
  }

  async redeem(secret, client, redirect, challenge) {
    if (!this.me()) return null;
    const h = await hash(secret);
    const c = this.one('SELECT * FROM codes WHERE hash = ?', h);
    if (!c) return null;
    this.sql.exec('DELETE FROM codes WHERE hash = ?', h);  // one try only
    const t = now(this.env);
    if (c.until <= t || c.client !== client || c.redirect !== redirect || !same(c.challenge, challenge)) return null;
    // Connecting the same app again replaces its older connection.
    for (const a of this.sql.exec('SELECT id FROM apps WHERE name = ?', c.name).toArray()) this.drop(a.id);
    const extra = this.sql.exec('SELECT id FROM apps ORDER BY used DESC LIMIT -1 OFFSET ?', maxApps - 1).toArray();
    for (const a of extra) this.drop(a.id);
    const app = random(12);
    this.sql.exec('INSERT INTO apps VALUES (?, ?, ?, ?, ?)', app, c.name, client, t, t);
    return this.issue(app);
  }

  async refresh(secret, client) {
    if (!this.me()) return null;
    const h = await hash(secret);
    const t = now(this.env);
    const k = this.one("SELECT * FROM tokens WHERE hash = ? AND kind = 'refresh' AND until > ?", h, t);
    if (!k || this.one('SELECT client FROM apps WHERE id = ?', k.app)?.client !== client) return null;
    if (k.replaced && k.replaced + grace < t) {
      // Used long after it was replaced: someone copied it. Nobody keeps access.
      this.drop(k.app);
      return null;
    }
    // Within the grace time an app may ask twice, or ask again after a lost answer.
    if (!k.replaced) this.sql.exec('UPDATE tokens SET replaced = ? WHERE hash = ?', t, h);
    this.sql.exec('UPDATE apps SET used = ? WHERE id = ?', t, k.app);
    return this.issue(k.app);
  }

  async revoke(secret) {
    if (!this.me()) return;
    const k = this.one('SELECT app FROM tokens WHERE hash = ?', await hash(secret));
    if (k) this.drop(k.app);
  }

  drop(app) {
    this.sql.exec('DELETE FROM tokens WHERE app = ?', app);
    this.sql.exec('DELETE FROM apps WHERE id = ?', app);
  }
}
