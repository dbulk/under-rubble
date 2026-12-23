export default `
:host {
  --fg: #1b1b1b;
  --bg: #fff;
  --line: #d0d3d6;
  --key: #dfe2e5;
  --accent: #2f6fbd;
  /* Fills the box it's given, and measures itself by it */
  display: block;
  position: relative;
  height: 100%;
  min-height: 240px;
  overflow: auto;
  container-type: size;
  background: var(--bg);
  color: var(--fg);
  font-family: system-ui, sans-serif;
}
@media (prefers-color-scheme: dark) {
  :host {
    --fg: #f2f2f2;
    --bg: #17181a;
    --line: #3d4043;
    --key: #45494d;
  }
}
* { box-sizing: border-box; }
[hidden] { display: none !important; }

header { display: flex; align-items: center; gap: 8px; }
h1 { flex: 1; margin: 0; font-size: 22px; }

button {
  min-height: 38px;
  padding: 0 14px;
  border: 0;
  border-radius: 6px;
  background: var(--key);
  color: var(--fg);
  font: 600 15px system-ui, sans-serif;
  cursor: pointer;
  touch-action: manipulation;
  user-select: none;
  -webkit-user-select: none;
}
button:disabled, button[aria-disabled=true] { opacity: .45; cursor: default; }
button:focus-visible { outline: 3px solid #4b8fe2; outline-offset: 2px; }
@media (hover: hover) { button:not(:disabled, [aria-disabled=true]):hover { filter: brightness(.93); } }
.primary { background: var(--accent); color: #fff; }

/* Over the game only, dimming it, as the page around it stays in use */
dialog {
  position: absolute;
  inset: 0;
  z-index: 1;
  width: min(320px, calc(100% - 32px));
  height: fit-content;
  max-height: calc(100% - 20px);
  margin: auto;
  overflow: auto;
  box-shadow: 0 0 0 100vmax rgb(0 0 0 / .45);
  border: 1px solid var(--line);
  border-radius: 12px;
  background: var(--bg);
  color: var(--fg);
  text-align: center;
}
h2 { margin: 4px 0 8px; font-size: 20px; }
dialog p { margin: 0 0 18px; line-height: 1.5; white-space: pre-line; }
/* No panel but the game's own dimmed screen */
dialog {
  --fg: #fff;
  --key: rgb(255 255 255 / .2);
  border: 0;
  border-radius: 0;
  background: rgb(0 0 0 / .7);
  box-shadow: 0 0 0 100vmax rgb(0 0 0 / .7);
}
dialog h2 { font-size: 30px; }

/* The start screen. Every measure is of the box, so Play is in the same place in every game. */
.start {
  position: absolute;
  inset: 0;
  z-index: 2;
  overflow: hidden;
  background: var(--bg);
  color: var(--fg);
  text-align: center;
  user-select: none;
  -webkit-user-select: none;
}
.start canvas { position: absolute; inset: 0; width: 100%; height: 100%; }
.main { position: absolute; inset: 0; }
.main[inert] { visibility: hidden; } /* under a page that's open */
.top {
  position: absolute;
  inset: 0 12px auto;
  height: 50cqh;
  display: flex;
  flex-direction: column;
  align-items: center;
  justify-content: center;
  gap: 2.5cqh;
}
.start h1 { flex: none; font-size: min(12cqw, 14cqh); line-height: 1; }
.start h1 svg { display: block; fill: currentColor; }
.top p { margin: 0; font-size: clamp(13px, 2.6cqh, 17px); opacity: .85; }
.play {
  --height: clamp(46px, 10cqh, 60px);
  position: absolute;
  top: 53cqh;
  left: calc(50% - 100px);
  width: 200px;
  height: var(--height);
  background: var(--go, var(--accent));
  color: var(--on-go, #fff);
  font-size: clamp(20px, 4cqh, 26px);
}
/* From Play down to the links */
.under {
  position: absolute;
  inset: calc(53cqh + clamp(46px, 10cqh, 60px)) 8px calc(2.5cqh + 48px);
  display: flex;
  flex-wrap: wrap;
  align-content: flex-start;
  justify-content: center;
  gap: 6px;
  padding-top: 2cqh;
  overflow: auto;
}
.choices { display: contents; }
.under button { min-height: 44px; padding: 0 14px; }
.under [aria-pressed=true] { background: var(--go, var(--accent)); color: var(--on-go, #fff); }
.links { position: absolute; inset: auto 8px 2.5cqh; display: flex; flex-wrap: wrap; justify-content: center; gap: 6px; }
.links button { min-height: 44px; padding: 0 12px; }
.sub {
  position: absolute;
  inset: 0;
  display: flex;
  flex-direction: column;
  align-items: center;
  padding: 5cqh 16px;
  overflow: auto;
  background: var(--veil, var(--bg));
}
/* In the middle, or from the top if it's too long to fit */
.sub h2 { margin: auto 0 12px; font-size: 26px; }
.sub > p { max-width: 420px; margin: 0 0 16px; line-height: 1.5; white-space: pre-line; }
.sub > button { flex: none; min-height: 44px; margin-bottom: auto; padding: 0 14px; }
@container (max-height: 400px) {
  .links { bottom: 4px; }
  .links button, .under button { min-height: 36px; }
  .under { bottom: 42px; gap: 4px; padding-top: 4px; }
}
@container (max-width: 340px) {
  .links { gap: 4px; }
  .links button { padding: 0 7px; font-size: 14px; }
}

/* This game: the world fills the box, with the header over it */
.page { position: absolute; inset: 0; width: auto; padding: 0; user-select: none; -webkit-user-select: none; }
.page canvas { position: absolute; inset: 0; width: 100%; height: 100%; touch-action: none; }
header { position: relative; flex-wrap: wrap; padding: 8px; pointer-events: none; }
header button { pointer-events: auto; }
.page h1 { display: none; }
header { justify-content: flex-end; }
.note { position: relative; width: fit-content; max-width: calc(100% - 16px); margin: 0 auto; padding: 8px 12px; border-radius: 6px; background: var(--bg); font-weight: 600; pointer-events: none; }
.health { position: relative; width: fit-content; margin: 0 8px 8px auto; padding: 6px 10px; border-radius: 6px; background: var(--bg); font-weight: 600; font-variant-numeric: tabular-nums; pointer-events: none; }
.bench { margin: 0 0 18px; padding: 0; list-style: none; text-align: left; }
.bench li { display: flex; align-items: center; justify-content: space-between; gap: 8px; padding: 6px 0; }
.bench small { display: block; opacity: .8; }
/* On panels of their own, as there may be sky, earth or nothing behind them */
.bar { position: absolute; inset: auto 8px 8px; display: flex; flex-wrap: wrap; justify-content: center; gap: 6px; pointer-events: none; }
.bar > * { display: flex; align-items: center; gap: 6px; min-height: 44px; padding: 0 12px; border-radius: 6px; font: 600 15px system-ui, sans-serif; }
.bar > span { background: var(--bg); }
.bar button { pointer-events: auto; }
.bar [aria-pressed=true] { background: var(--accent); color: #fff; }
.bar i { width: 14px; height: 14px; border: 1px solid rgb(0 0 0 / .4); border-radius: 3px; }
@container (max-width: 500px) {
  .bar { gap: 4px; }
  .bar > * { gap: 4px; min-height: 40px; padding: 0 8px; font-size: 13px; }
}
.bar b { font-variant-numeric: tabular-nums; }
`;
