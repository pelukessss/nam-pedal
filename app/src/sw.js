// Service worker: keeps a complete copy of the build in the browser, so the app
// opens and works without a network. scripts/build-sw.mjs writes it to
// dist/sw.js with the version and the file list filled in; it is not part of
// the Vite bundle and does not run in dev.
//
// Each version has its own cache, filled in one go: the page, the scripts, the
// wasm and the firmware images always come from the same build. A new version is
// downloaded in the background and waits; the page decides when to switch
// (src/lib/pwa.ts), because a switch reloads it and must never interrupt a
// write to the pedal.

const VERSION = '__VERSION__';
/** [path relative to this file, SRI hash] of every file in the build. */
const FILES = [/* __FILES__ */];

const PREFIX = 'nam-pedal-app-'; // the origin is shared with the account's other Pages sites
const CACHE = PREFIX + VERSION;
const PAGE = new URL('index.html', self.location.href).href;

self.addEventListener('install', (event) => {
  event.waitUntil(
    caches.open(CACHE).then((cache) =>
      // Past the HTTP cache, and checked against the hash: right after a deploy
      // the CDN can still answer with an old file. The install then fails as a
      // whole and the browser tries again at the next check.
      cache.addAll(FILES.map(([path, integrity]) => new Request(path, { cache: 'reload', integrity }))),
    ),
  );
});

self.addEventListener('activate', (event) => {
  event.waitUntil(
    caches.keys().then((keys) =>
      Promise.all(keys.filter((k) => k.startsWith(PREFIX) && k !== CACHE).map((k) => caches.delete(k))),
    ),
  );
});

self.addEventListener('fetch', (event) => {
  const { request } = event;
  // TONE3000, the preview inputs and anything outside the app go to the network as usual.
  if (request.method !== 'GET' || !request.url.startsWith(self.registration.scope)) return;
  // Any page of the app is index.html, also with an OAuth result in the query.
  const key = request.mode === 'navigate' ? PAGE : request;
  event.respondWith(
    caches.open(CACHE).then(async (cache) => (await cache.match(key, { ignoreSearch: true })) ?? fetch(request)),
  );
});

// The page asks to switch to this version. With other windows open the answer
// is no: one of them could be writing to the pedal.
self.addEventListener('message', (event) => {
  if (event.data !== 'activate') return;
  event.waitUntil(
    self.clients.matchAll({ type: 'window', includeUncontrolled: true }).then((windows) => {
      const others = windows.filter((w) => w.url.startsWith(self.registration.scope) && w.id !== event.source?.id);
      if (others.length) event.source?.postMessage('other-windows');
      else return self.skipWaiting();
    }),
  );
});
