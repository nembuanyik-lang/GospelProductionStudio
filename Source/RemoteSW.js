// Studio Remote service worker (1.45). The Studio fills in its version, so a new Studio refreshes the app.
const CACHE = 'studio-remote-__VERSION__';
const SHELL = ['/', '/manifest.json', '/icon.png', '/icon-192.png', '/icon-512.png', '/icon-maskable-512.png'];

self.addEventListener('install', e => {
  e.waitUntil(caches.open(CACHE).then(c => c.addAll(SHELL)).then(() => self.skipWaiting()));
});

self.addEventListener('activate', e => {
  e.waitUntil(caches.keys()
    .then(keys => Promise.all(keys.filter(k => k.startsWith('studio-remote-') && k !== CACHE).map(k => caches.delete(k))))
    .then(() => self.clients.claim()));
});

self.addEventListener('fetch', e => {
  const url = new URL(e.request.url);
  if (url.origin !== location.origin || e.request.method !== 'GET') return;
  if (url.pathname.startsWith('/api/')) return;              // commands, pairing, the live feed: always the laptop, never cached
  const key = e.request.mode === 'navigate' ? '/' : url.pathname;
  if (!SHELL.includes(key)) return;
  e.respondWith(networkFirst(e.request, key));
});

// The laptop first; if it does not answer within 3 seconds, the copy kept on the phone
async function networkFirst(request, key) {
  const cache = await caches.open(CACHE);
  const net = fetch(request, { cache: 'no-store' }).then(r => {
    if (r && r.ok) cache.put(key, r.clone());
    return r;
  });
  const late = new Promise(res => setTimeout(() => res(null), 3000));
  try {
    const r = await Promise.race([net, late]);
    if (r) return r;
  } catch (err) {}
  const kept = await cache.match(key);
  if (kept) return kept;
  return net;   // nothing kept yet: wait for the laptop (or fail as the browser normally would)
}
