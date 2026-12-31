// Everything that is kept, in one SQLite file: the readers, the news waiting
// for them, the apps that may send, and the short codes that connect an app.
//
// Every method runs in one transaction, so two copies of the program can share
// the file (some web hosts start one for www. and one without).
import { chmodSync, mkdirSync } from 'node:fs';
import { join } from 'node:path';
import { DatabaseSync } from 'node:sqlite';
import { hash, random, same, sign } from './util.js';

const minute = 60e3, hour = 60 * minute, day = 24 * hour;
export const codeMinutes = 15;
const keepNews = 3 * day, maxWaiting = 5, maxPerDay = 20, maxApps = 10;
const accessLife = hour, refreshLife = 180 * day, grantLife = 5 * minute, grace = 10 * minute;
const idleLife = 400 * day, unusedLife = 30 * day;

export class Store {
  // folder: where the file lives. now: the clock, so that tests can move it.
  constructor(folder, now = Date.now) {
    mkdirSync(folder, { recursive: true, mode: 0o700 });
    const file = join(folder, 'news.db');
    this.now = now;
    this.db = new DatabaseSync(file);
    chmodSync(file, 0o600);
    // secure_delete: what is deleted is also overwritten in the file.
    this.db.exec(`
      PRAGMA busy_timeout = 5000;
      PRAGMA journal_mode = TRUNCATE;
      PRAGMA secure_delete = ON;
      PRAGMA foreign_keys = ON;
      BEGIN IMMEDIATE;
      CREATE TABLE IF NOT EXISTS keep (name TEXT PRIMARY KEY, value TEXT);
      CREATE TABLE IF NOT EXISTS counts (who TEXT PRIMARY KEY, n INTEGER, until INTEGER);
      CREATE TABLE IF NOT EXISTS readers (id TEXT PRIMARY KEY, key TEXT, send TEXT, epoch TEXT, last INTEGER, seen INTEGER);
      CREATE TABLE IF NOT EXISTS codes (hash TEXT PRIMARY KEY, until INTEGER, reader TEXT REFERENCES readers ON DELETE CASCADE);
      CREATE TABLE IF NOT EXISTS news (reader TEXT REFERENCES readers ON DELETE CASCADE, n INTEGER, at INTEGER, body TEXT, PRIMARY KEY (reader, n));
      CREATE TABLE IF NOT EXISTS sent (reader TEXT REFERENCES readers ON DELETE CASCADE, print TEXT, at INTEGER, PRIMARY KEY (reader, print));
      CREATE TABLE IF NOT EXISTS apps (id TEXT PRIMARY KEY, name TEXT, client TEXT, since INTEGER, used INTEGER, reader TEXT REFERENCES readers ON DELETE CASCADE);
      CREATE INDEX IF NOT EXISTS apps_reader ON apps (reader);
      CREATE TABLE IF NOT EXISTS tokens (hash TEXT PRIMARY KEY, kind TEXT, until INTEGER, replaced INTEGER, app TEXT REFERENCES apps ON DELETE CASCADE);
      CREATE INDEX IF NOT EXISTS tokens_app ON tokens (app);
      CREATE TABLE IF NOT EXISTS grants (hash TEXT PRIMARY KEY, until INTEGER, client TEXT, redirect TEXT, challenge TEXT, name TEXT, reader TEXT REFERENCES readers ON DELETE CASCADE);
      COMMIT;`);
    this.ready = new Map();
    this.run("INSERT OR IGNORE INTO keep VALUES ('secret', ?)", random(48));
    this.secret = this.one("SELECT value FROM keep WHERE name = 'secret'").value;
    this.swept = 0;
  }

  close() {
    this.db.close();
  }

  statement(sql) {
    if (!this.ready.has(sql)) this.ready.set(sql, this.db.prepare(sql));
    return this.ready.get(sql);
  }
  run(sql, ...args) { return this.statement(sql).run(...args); }
  one(sql, ...args) { return this.statement(sql).get(...args); }
  all(sql, ...args) { return this.statement(sql).all(...args); }

  // All or nothing, and nobody else in between.
  whole(work) {
    this.db.exec('BEGIN IMMEDIATE');
    try {
      const r = work();
      this.db.exec('COMMIT');
      return r;
    } catch (e) {
      this.db.exec('ROLLBACK');
      throw e;
    }
  }

  // Throws away what is too old. Called with every request, at most once a
  // minute, so nothing old is ever handed out and no timer has to stay alive.
  sweep(force = false) {
    const t = this.now();
    if (!force && Math.abs(t - this.swept) < minute) return;
    this.swept = t;
    this.whole(() => {
      for (const table of ['codes', 'counts', 'tokens', 'grants']) this.run(`DELETE FROM ${table} WHERE until <= ?`, t);
      this.run('DELETE FROM news WHERE at <= ?', t - keepNews);
      this.run('DELETE FROM sent WHERE at <= ?', t - day);
      this.run("DELETE FROM apps WHERE id NOT IN (SELECT app FROM tokens WHERE kind = 'refresh')");
      this.run('DELETE FROM readers WHERE seen <= ? OR (seen <= ? AND id NOT IN (SELECT reader FROM apps))', t - idleLife, t - unusedLife);
    });
  }

  // Counts one try of `what` from an internet address. False when there were
  // too many. The address itself is not kept, only a signed print of it.
  count(what, address, most, minutes) {
    const who = sign(this.secret, what + ' ' + address), t = this.now();
    return this.whole(() => {
      const row = this.one('SELECT n FROM counts WHERE who = ? AND until > ?', who, t);
      if (row && row.n >= most) return false;
      if (row) this.run('UPDATE counts SET n = n + 1 WHERE who = ?', who);
      else this.run('INSERT OR REPLACE INTO counts VALUES (?, 1, ?)', who, t + minutes * minute);
      return true;
    });
  }

  // ---- for the reader itself. All give null when the key is not the right one.

  exists(id) {
    return !!this.one('SELECT 1 FROM readers WHERE id = ?', id);
  }

  isReader(id, key) {
    const me = this.one('SELECT key FROM readers WHERE id = ?', id);
    return !!me && same(me.key, hash(key));
  }

  apps(id) {
    return this.all('SELECT name, since, used FROM apps WHERE reader = ? ORDER BY since', id)
      .map((a) => ({ name: a.name, since: Math.floor(a.since / 1000), used: Math.floor(a.used / 1000) }));
  }

  // The first call with a new, random name makes the inbox and sets its keys.
  open(id, key, send) {
    return this.whole(() => {
      if (!this.exists(id)) this.run('INSERT INTO readers VALUES (?, ?, ?, ?, 0, ?)', id, hash(key), hash(send), random(8), this.now());
      else if (!this.isReader(id, key)) return null;
      else this.run('UPDATE readers SET seen = ?, send = ? WHERE id = ?', this.now(), hash(send), id);
      return { ok: true, apps: this.apps(id) };
    });
  }

  // `after` is the mark of the last call: what came before it has reached the
  // reader and is deleted.
  collect(id, key, after) {
    return this.whole(() => {
      if (!this.isReader(id, key)) return null;
      const me = this.one('SELECT epoch FROM readers WHERE id = ?', id);
      const [epoch, n] = String(after || '').split('.');
      const had = epoch === me.epoch && /^\d{1,12}$/.test(n) ? Number(n) : 0;
      this.run('DELETE FROM news WHERE reader = ? AND n <= ?', id, had);
      this.run('UPDATE readers SET seen = ? WHERE id = ?', this.now(), id);
      const rows = this.all('SELECT n, at, body FROM news WHERE reader = ? ORDER BY n', id);
      return {
        ok: true,
        mark: me.epoch + '.' + (rows.length ? rows.at(-1).n : had),
        apps: this.apps(id).length,
        news: rows.map((r) => ({ ...JSON.parse(r.body), at: Math.floor(r.at / 1000) })),
      };
    });
  }

  // Eight characters without look-alikes: about 850 thousand million codes.
  // A new code replaces the old one.
  code(id, key) {
    return this.whole(() => {
      if (!this.isReader(id, key)) return null;
      this.run('DELETE FROM codes WHERE reader = ?', id);
      const code = random(8, 'ABCDEFGHJKMNPQRSTUVWXYZ23456789');
      this.run('INSERT INTO codes VALUES (?, ?, ?)', hash(code), this.now() + codeMinutes * minute, id);
      return code;
    });
  }

  disconnect(id, key) {
    return this.whole(() => {
      if (!this.isReader(id, key)) return null;
      for (const table of ['apps', 'codes', 'grants']) this.run(`DELETE FROM ${table} WHERE reader = ?`, id);
      return { ok: true };
    });
  }

  // Deletes the reader and all that belongs to it.
  forget(id, key) {
    return this.whole(() => {
      if (!this.isReader(id, key)) return null;
      this.run('DELETE FROM readers WHERE id = ?', id);
      return { ok: true };
    });
  }

  // ---- for apps

  // Who is calling: the owner's own key for programs, or a connected app.
  sender(id, secret) {
    const me = this.one('SELECT send FROM readers WHERE id = ?', id);
    if (!me) return null;
    const h = hash(secret);
    if (same(me.send, h)) return { name: '' };
    const app = this.one(
      "SELECT apps.id, name FROM tokens JOIN apps ON apps.id = app WHERE hash = ? AND kind = 'access' AND until > ? AND reader = ?", h, this.now(), id);
    if (!app) return null;
    this.run('UPDATE apps SET used = ? WHERE id = ?', this.now(), app.id);
    return { name: app.name };
  }

  put(id, news) {
    const body = JSON.stringify(news), print = hash(body), t = this.now();
    return this.whole(() => {
      if (!this.exists(id)) return { ok: false, full: true };
      this.run('DELETE FROM sent WHERE reader = ? AND at <= ?', id, t - day);
      // Apps try again when an answer gets lost. The same text comes once a day.
      if (this.one('SELECT 1 FROM sent WHERE reader = ? AND print = ?', id, print)) return { ok: true, again: true };
      if (this.one('SELECT COUNT(*) AS n FROM sent WHERE reader = ?', id).n >= maxPerDay) return { ok: false, full: true };
      const { last } = this.one('UPDATE readers SET last = last + 1 WHERE id = ? RETURNING last', id);
      this.run('INSERT INTO news VALUES (?, ?, ?, ?)', id, last, t, body);
      this.run('INSERT INTO sent VALUES (?, ?, ?)', id, print, t);
      this.run('DELETE FROM news WHERE reader = ? AND n <= ?', id, last - maxWaiting);
      return { ok: true };
    });
  }

  status(id) {
    return {
      waiting: this.one('SELECT COUNT(*) AS n FROM news WHERE reader = ?', id).n,
      seen: this.one('SELECT seen FROM readers WHERE id = ?', id)?.seen || 0,
    };
  }

  // ---- signing apps in (see oauth.js)

  // The owner typed `code`. It works once, and gives the reader's name and a
  // secret that the app swaps for its keys.
  grant(code, { client, redirect, challenge, name }) {
    return this.whole(() => {
      const row = this.one('DELETE FROM codes WHERE hash = ? AND until > ? RETURNING reader', hash(code), this.now());
      if (!row) return null;
      const secret = random(40);
      this.run('INSERT INTO grants VALUES (?, ?, ?, ?, ?, ?, ?)', hash(secret), this.now() + grantLife, client, redirect, challenge, name, row.reader);
      return row.reader + '.' + secret;
    });
  }

  issue(app) {
    const t = this.now(), access = random(40), refresh = random(48);
    this.run('INSERT INTO tokens VALUES (?, ?, ?, NULL, ?)', hash(access), 'access', t + accessLife, app);
    this.run('INSERT INTO tokens VALUES (?, ?, ?, NULL, ?)', hash(refresh), 'refresh', t + refreshLife, app);
    return { access, refresh, seconds: accessLife / 1000 };
  }

  redeem(id, secret, client, redirect, challenge) {
    return this.whole(() => {
      const t = this.now();
      // Deleted first: one try only, right or wrong.
      const g = this.one('DELETE FROM grants WHERE hash = ? AND reader = ? RETURNING *', hash(secret), id);
      if (!g || g.until <= t || g.client !== client || g.redirect !== redirect || !same(g.challenge, challenge)) return null;
      // Connecting the same app again replaces its older connection.
      this.run('DELETE FROM apps WHERE reader = ? AND name = ?', id, g.name);
      this.run('DELETE FROM apps WHERE id IN (SELECT id FROM apps WHERE reader = ? ORDER BY used DESC LIMIT -1 OFFSET ?)', id, maxApps - 1);
      const app = random(12);
      this.run('INSERT INTO apps VALUES (?, ?, ?, ?, ?, ?)', app, g.name, client, t, t, id);
      return this.issue(app);
    });
  }

  refresh(id, secret, client) {
    return this.whole(() => {
      const h = hash(secret), t = this.now();
      const k = this.one(
        "SELECT app, replaced, client FROM tokens JOIN apps ON apps.id = app WHERE hash = ? AND kind = 'refresh' AND until > ? AND reader = ?", h, t, id);
      if (!k || k.client !== client) return null;
      if (k.replaced && k.replaced + grace < t) {
        // Used long after it was replaced: someone copied it. Nobody keeps access.
        this.run('DELETE FROM apps WHERE id = ?', k.app);
        return null;
      }
      // Within the grace time an app may ask twice, or ask again after a lost answer.
      if (!k.replaced) this.run('UPDATE tokens SET replaced = ? WHERE hash = ?', t, h);
      this.run('UPDATE apps SET used = ? WHERE id = ?', t, k.app);
      return this.issue(k.app);
    });
  }

  revoke(id, secret) {
    this.run('DELETE FROM apps WHERE id IN (SELECT app FROM tokens JOIN apps ON apps.id = app WHERE hash = ? AND reader = ?)', hash(secret), id);
  }
}
