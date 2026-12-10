// Service worker: luôn lấy bản mới nhất từ mạng (bỏ qua bộ nhớ đệm 10 phút của GitHub Pages);
// mất mạng thì dùng bản đã lưu, nên ra ngoài trời không có 4G vẫn mở được giao diện.
const CACHE = 'xe-xich';
self.addEventListener('install', e => self.skipWaiting());
self.addEventListener('activate', e => e.waitUntil(self.clients.claim()));
self.addEventListener('fetch', e => {
  if (e.request.method !== 'GET') return;
  e.respondWith(
    fetch(e.request, { cache: 'no-store' })
      .then(res => { const copy = res.clone(); caches.open(CACHE).then(c => c.put(e.request, copy)); return res; })
      .catch(() => caches.match(e.request, { ignoreSearch: true }))
  );
});
