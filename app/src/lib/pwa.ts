// Installable, offline app: registers the service worker (src/sw.js), follows
// its updates and offers the browser's install prompt. Production builds only;
// in dev there is no service worker.
import { useCallback, useEffect, useRef, useState, useSyncExternalStore } from 'react';

/** Chromium's install event, not in TypeScript's DOM types. */
interface InstallPromptEvent extends Event {
  prompt(): Promise<{ outcome: 'accepted' | 'dismissed' }>;
}

const CHECK_EVERY = 60 * 60 * 1000; // for a window left open

let registration: Promise<ServiceWorkerRegistration | null> | null = null;
const register = () =>
  (registration ??=
    import.meta.env.PROD && 'serviceWorker' in navigator
      ? navigator.serviceWorker
          .register(`${import.meta.env.BASE_URL}sw.js`, { updateViaCache: 'none' })
          .catch(() => null) // storage disabled: the app still works online
      : Promise.resolve(null));

// Fired once, possibly before React mounts.
let installEvent: InstallPromptEvent | null = null;
const installListeners = new Set<() => void>();
const setInstallEvent = (e: InstallPromptEvent | null) => {
  installEvent = e;
  installListeners.forEach((l) => l());
};
window.addEventListener('beforeinstallprompt', (e) => {
  e.preventDefault(); // shown from our own button instead
  setInstallEvent(e as InstallPromptEvent);
});
window.addEventListener('appinstalled', () => setInstallEvent(null));

/** Opens the browser's install prompt; null when it can't be installed (or already is). */
export function useInstall(): (() => void) | null {
  const event = useSyncExternalStore(
    (l) => {
      installListeners.add(l);
      return () => installListeners.delete(l);
    },
    () => installEvent,
  );
  if (!event) return null;
  return () => {
    setInstallEvent(null); // an event can be used once
    void event.prompt();
  };
}

export function useOnline(): boolean {
  return useSyncExternalStore(
    (l) => {
      window.addEventListener('online', l);
      window.addEventListener('offline', l);
      return () => {
        window.removeEventListener('online', l);
        window.removeEventListener('offline', l);
      };
    },
    () => navigator.onLine,
  );
}

/**
 * New versions download by themselves. `ready` turns true when one is waiting;
 * `apply` switches to it and reloads. `blocked` means another window of the app
 * is open, so the switch has to wait for it to close.
 */
export function useAppUpdate() {
  const [waiting, setWaiting] = useState<ServiceWorker | null>(null);
  const [blocked, setBlocked] = useState(false);
  const applying = useRef(false);

  useEffect(() => {
    const undo: (() => void)[] = [];
    const on = (target: EventTarget, type: string, fn: (e: Event) => void) => {
      target.addEventListener(type, fn);
      undo.push(() => target.removeEventListener(type, fn));
    };
    let live = true;
    void register().then((reg) => {
      if (!reg || !live) return;
      const { serviceWorker } = navigator;

      // Without a controller this is the first install, not an update.
      const look = () => setWaiting(serviceWorker.controller ? reg.waiting : null);
      const follow = () => {
        const worker = reg.installing;
        if (worker) on(worker, 'statechange', look);
      };
      look();
      follow();
      on(reg, 'updatefound', follow);

      on(serviceWorker, 'controllerchange', () => applying.current && window.location.reload());
      on(serviceWorker, 'message', (e) => {
        if ((e as MessageEvent).data !== 'other-windows') return;
        applying.current = false;
        setBlocked(true);
      });

      // The browser checks at every load; also when the network comes back.
      const check = () => void reg.update().catch(() => {});
      on(window, 'online', check);
      const timer = setInterval(check, CHECK_EVERY);
      undo.push(() => clearInterval(timer));
    });
    return () => {
      live = false;
      undo.forEach((fn) => fn());
    };
  }, []);

  const apply = useCallback(() => {
    if (!waiting) return;
    applying.current = true;
    setBlocked(false);
    waiting.postMessage('activate');
  }, [waiting]);

  return { ready: waiting !== null, blocked, apply };
}
