// Offline shell. Own files are fetched network-first (revalidated against
// the server, bypassing the 10 min HTTP cache of GitHub Pages), so a deploy
// shows up on the next start; the cache is only used offline. mqtt.js is
// vendored (web/vendor/, verified against the npm registry), so the app
// loads no third-party code at runtime.
// Bump CACHE when changing web files so installed apps refresh their copy.
const CACHE = 'team-tree-v12';
const ASSETS = [
  './',
  './index.html',
  './style.css',
  './app.js',
  './effects.js',
  './anleitung.html',
  './manifest.webmanifest',
  './icon.svg',
  './vendor/mqtt-5.10.1.min.js',
];

self.addEventListener('install', (event) => {
  event.waitUntil(
    caches.open(CACHE)
      .then((c) => c.addAll(ASSETS.map((url) => new Request(url, { cache: 'reload' }))))
      .then(() => self.skipWaiting()),
  );
});

self.addEventListener('activate', (event) => {
  event.waitUntil(
    caches.keys()
      .then((keys) => Promise.all(keys.filter((k) => k !== CACHE).map((k) => caches.delete(k))))
      .then(() => self.clients.claim()),
  );
});

self.addEventListener('fetch', (event) => {
  const req = event.request;
  if (req.method !== 'GET') return;
  const sameOrigin = new URL(req.url).origin === self.location.origin;
  event.respondWith(
    caches.open(CACHE).then(async (cache) => {
      if (!sameOrigin) {
        const cached = await cache.match(req);
        return cached || fetch(req);
      }
      try {
        const res = await fetch(req, { cache: 'no-cache' });
        if (res.ok) cache.put(req, res.clone());
        return res;
      } catch (err) {
        const cached = await cache.match(req, { ignoreSearch: true });
        if (cached) return cached;
        throw err;
      }
    }),
  );
});
