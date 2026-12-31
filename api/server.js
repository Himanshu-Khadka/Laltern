// Starts the news API. Settings come from the environment, see README.md:
//   PORT        where to listen, 8787 if not set
//   PUBLIC_URL  the address people use, like https://news.example.com
//   DATA_DIR    where the data is kept, .ezread-news in the home folder if not set
//   PROXIES     how many proxies of the web host stand in front, 0 if not set
import { homedir } from 'node:os';
import { join } from 'node:path';
import { makeServer } from './src/http.js';
import { Store } from './src/store.js';

const publicUrl = (process.env.PUBLIC_URL || '').replace(/\/+$/, '');
if (publicUrl && !/^https?:\/\/[^/?#@]+$/.test(publicUrl)) throw new Error('PUBLIC_URL must look like https://news.example.com');

const store = new Store(process.env.DATA_DIR || join(homedir(), '.ezread-news'));
const server = makeServer({ store, publicUrl, proxies: Number(process.env.PROXIES) || 0 });
const port = process.env.PORT || '8787';
// Some web hosts give the name of a socket instead of a number.
server.listen(/^\d+$/.test(port) ? Number(port) : port, () => console.log('EZREAD news API is running'));

const stop = () => {
  server.close(() => {
    store.close();
    process.exit(0);
  });
  server.closeIdleConnections();
  setTimeout(() => process.exit(0), 5000).unref();
};
process.on('SIGTERM', stop);
process.on('SIGINT', stop);
