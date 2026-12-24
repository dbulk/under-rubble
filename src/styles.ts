export default `
/* The world fills the box, with the header over it */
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
