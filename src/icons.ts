/** Small line drawings for buttons, 24 across. For development only, like the rest of core.html. */
const LINES = {
  play: 'M7 4l13 8-13 8z',
  pause: 'M8 5v14M16 5v14',
  step: 'M5 5l10 7-10 7zM19 5v14',
  pointer: 'M5 3l14 8-6 2-3 6z',
  walk: 'M4 12h15M13 6l6 6-6 6',
  dig: 'M4 9c5-6 11-6 16 0M12 5v16',
  stop: 'M6 6h12v12H6z',
  join: 'M9 11a4 4 0 1 0 0-8 4 4 0 0 0 0 8M2 21c0-9 14-9 14 0M19 8v6M16 11h6',
  unload: 'M12 3v10M8 9l4 4 4-4M4 14v6h16v-6',
  place: 'M4 12h16v8H4zM12 3v6M9 6l3 3 3-3',
  clear: 'M4 8V4h4M16 4h4v4M20 16v4h-4M8 20H4v-4',
  wall: 'M4 5h16v14H4zM4 12h16M10 5v7M15 12v7',
  fetch: 'M12 13V3M8 7l4-4 4 4M4 14v6h16v-6',
  gather: 'M4 15h16l-2 6H6zM9 11l3-3 3 3-3 3zM12 3v2M5 7l2 1M19 7l-2 1',
  build: 'M3 12l9-8 9 8M6 10v10h12V10M10 20v-6h4v6',
  home: 'M3 12l9-8 9 8M6 10v10h12V10M8 17v-4M8 16h8v1M12 16v-2h4v2',
  house: 'M3 9l9-6 9 6M5 8v13h14V8M5 14h9M17 14h2M14 14v7M17 14v7M14 17h3',
  make: 'M4 20l9-9M9 5l10 10 2-4-8-8z'
};

/** Undefined if there's none by that name, such as for a new kind of order */
export function icon (name: string): SVGSVGElement | undefined {
  if (!(name in LINES)) return;
  const space = 'http://www.w3.org/2000/svg';
  const svg = document.createElementNS(space, 'svg');
  svg.setAttribute('viewBox', '0 0 24 24');
  svg.setAttribute('aria-hidden', 'true');
  const path = document.createElementNS(space, 'path');
  path.setAttribute('d', LINES[name as keyof typeof LINES]);
  svg.append(path);
  return svg;
}
