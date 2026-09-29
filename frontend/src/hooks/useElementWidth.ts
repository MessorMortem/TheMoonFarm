import { useEffect, useRef, useState } from 'react';

// Tracks an element's content width so SVG charts can size themselves to their container.
export function useElementWidth<T extends HTMLElement>(initial = 900) {
  const ref = useRef<T | null>(null);
  const [width, setWidth] = useState(initial);

  useEffect(() => {
    const el = ref.current;
    if (!el) return;
    setWidth(el.clientWidth || initial);
    const observer = new ResizeObserver(([entry]) => setWidth(Math.max(320, Math.floor(entry.contentRect.width))));
    observer.observe(el);
    return () => observer.disconnect();
  }, [initial]);

  return { ref, width };
}
