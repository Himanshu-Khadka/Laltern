// What all readers share: the short codes that connect an app to a reader, the
// secret that signs app registrations, and counters against guessing.
import { DurableObject } from 'cloudflare:workers';
import { hash, now, random, sign } from './util.js';

const minute = 60e3;
export const codeMinutes = 15;

export class Desk extends DurableObject {
  constructor(ctx, env) {
    super(ctx, env);
    this.sql = ctx.storage.sql;
    ctx.blockConcurrencyWhile(async () => {
      this.sql.exec(`
        CREATE TABLE IF NOT EXISTS keep (name TEXT PRIMARY KEY, value TEXT);
        CREATE TABLE IF NOT EXISTS codes (hash TEXT PRIMARY KEY, reader TEXT, until INTEGER);
        CREATE TABLE IF NOT EXISTS counts (who TEXT PRIMARY KEY, n INTEGER, until INTEGER);`);
      this.sql.exec("INSERT OR IGNORE INTO keep VALUES ('secret', ?)", random(48));
      this.secretText = this.sql.exec("SELECT value FROM keep WHERE name = 'secret'").one().value;
    });
  }

  secret() {
    return this.secretText;
  }

  tidy() {
    const t = now(this.env);
    this.sql.exec('DELETE FROM codes WHERE until <= ?', t);
    this.sql.exec('DELETE FROM counts WHERE until <= ?', t);
  }

  async alarm() {
    this.tidy();
    await this.wake();
  }

  async wake() {
    const t = this.sql.exec('SELECT MIN(until) AS t FROM (SELECT until FROM codes UNION ALL SELECT until FROM counts)').one().t;
    if (t) await this.ctx.storage.setAlarm(Math.max(Date.now() + minute, t - now(this.env) + Date.now()));
  }

  // Counts one try of `what` from an internet address. False when there were
  // too many. The address itself is not kept, only a signed print of it.
  async count(what, address, most, minutes) {
    this.tidy();
    const who = await sign(this.secretText, what + ' ' + address);
    const row = this.sql.exec('SELECT n FROM counts WHERE who = ?', who).toArray()[0];
    if (row && row.n >= most) return false;
    if (row) this.sql.exec('UPDATE counts SET n = n + 1 WHERE who = ?', who);
    else this.sql.exec('INSERT INTO counts VALUES (?, 1, ?)', who, now(this.env) + minutes * minute);
    await this.wake();
    return true;
  }

  // Eight characters without look-alikes: about 650 thousand million codes.
  async code(reader) {
    this.tidy();
    this.sql.exec('DELETE FROM codes WHERE reader = ?', reader);
    const code = random(8, 'ABCDEFGHJKMNPQRSTUVWXYZ23456789');
    this.sql.exec('INSERT INTO codes VALUES (?, ?, ?)', await hash(code), reader, now(this.env) + codeMinutes * minute);
    await this.wake();
    return code;
  }

  // The reader a code belongs to. A code works once.
  async use(code) {
    this.tidy();
    const h = await hash(code);
    const row = this.sql.exec('SELECT reader FROM codes WHERE hash = ?', h).toArray()[0];
    if (!row) return null;
    this.sql.exec('DELETE FROM codes WHERE hash = ?', h);
    return row.reader;
  }
}
