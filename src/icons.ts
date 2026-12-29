/** Small line drawings for buttons, 24 across. For development only, like the rest of core.html. */
const LINES = {
  play: 'M7 4l13 8-13 8z',
  pause: 'M8 5v14M16 5v14',
  step: 'M5 5l10 7-10 7zM19 5v14',
  pointer: 'M5 3l14 8-6 2-3 6z',
  stop: 'M6 6h12v12H6z',
  clear: 'M4 8V4h4M16 4h4v4M20 16v4h-4M8 20H4v-4',
  gather: 'M4 15h16l-2 6H6zM9 11l3-3 3 3-3 3zM12 3v2M5 7l2 1M19 7l-2 1',
  build: 'M3 12l9-8 9 8M6 10v10h12V10M10 20v-6h4v6',
  role: 'M4 16h16M6 16v-3a6 6 0 0 1 12 0v3M10 7v5M14 7v5',
  steps: 'M4 6h2M4 12h2M4 18h2M10 6h10M10 12h10M10 18h10',
  test: 'M9 3h6M10 3v6L5 19a1 1 0 0 0 1 2h12a1 1 0 0 0 1-2l-5-10V3M8 15h8'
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
