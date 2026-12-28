import './browser.ts';
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { ORDERS, type Material } from '../src/core.ts';
import { OrderForm, type Groups, type Part, type Wanted } from '../src/order-form.ts';

function open<Kind extends string> (kinds: Record<Kind, readonly Part[]>, choices?: Partial<Record<Kind, readonly Material[]>>, groups?: Groups<Kind>) {
  const root = document.createElement('div');
  document.body.replaceChildren(root);
  const given: Wanted<Kind>[] = [];
  const form = new OrderForm(root, kinds, wanted => { given.push(wanted); }, choices, groups);
  const press = (name: string) => { [...root.querySelectorAll('button')].find(({ textContent }) => textContent === name)!.click(); };
  return { root, form, given, press };
}

test('every kind of order has a button, and can be given', () => {
  const { form, given, press } = open(ORDERS);
  for (const kind of Object.keys(ORDERS)) {
    press(kind);
    if (!form.click({ x: 3, y: -4 })) press('Give'); // as it takes no tile
    form.putDown();
  }
  assert.deepEqual(given.map(({ kind }) => kind), Object.keys(ORDERS));
});

test('one that needs only a miner is given at once, and leaves clicks alone', () => {
  const { form, given, press } = open({ stop: ['person'] });
  press('stop');
  assert.deepEqual(given, [{ kind: 'stop', x: 0, y: 0 }]);
  assert.equal(form.click({ x: 1, y: 1 }), false);
  assert.equal(form.putDown(), false);
});

test('one with a tile is held for every click, until it is put down', () => {
  const { root, form, given, press } = open({ dig: ['person', 'tile'] });
  press('dig');
  assert.ok(root.querySelector('select')!.closest('label')!.hidden);
  assert.equal(form.click({ x: 1, y: 2 }), true);
  assert.equal(form.click({ x: 3, y: 4 }), true);
  assert.deepEqual(given, [{ kind: 'dig', x: 1, y: 2 }, { kind: 'dig', x: 3, y: 4 }]);
  press('dig');
  assert.equal(form.click({ x: 5, y: 6 }), false);
  press('dig');
  assert.equal(form.putDown(), true);
  assert.equal(form.click({ x: 5, y: 6 }), false);
  assert.equal(given.length, 2);
});

test('a tile can be typed, but not left out', () => {
  const { root, given, press } = open({ dig: ['person', 'tile'] });
  press('dig');
  press('Give');
  assert.deepEqual(given, []);
  const [x, y] = root.querySelectorAll('input');
  x.value = '-7';
  y.value = '30';
  press('Give');
  assert.deepEqual(given, [{ kind: 'dig', x: -7, y: 30 }]);
});

test('a kind that takes a material asks for one, with or without a tile', () => {
  const { root, form, given, press } = open({ place: ['person', 'tile', 'material'], want: ['person', 'material'] });
  press('place');
  const select = root.querySelector('select')!;
  assert.equal(select.closest('label')!.hidden, false);
  select.value = 'coal';
  form.click({ x: 1, y: 2 });
  press('want');
  assert.equal(form.click({ x: 1, y: 2 }), false);
  press('Give');
  assert.deepEqual(given, [{ kind: 'place', x: 1, y: 2, material: 'coal' }, { kind: 'want', x: 0, y: 0, material: 'coal' }]);
});

test('a kind that takes only some materials offers those, and keeps the one chosen if it can', () => {
  const { root, given, press } = open({ want: ['person', 'material'], make: ['person', 'material'] }, { make: ['ladder', 'planks'] });
  const select = root.querySelector('select')!;
  press('want');
  select.value = 'planks';
  press('make');
  assert.deepEqual([...select.options].map(({ value }) => value), ['ladder', 'planks']);
  press('Give');
  press('want');
  select.value = 'coal';
  press('make');
  press('Give');
  assert.deepEqual(given.map(({ material }) => material), ['planks', 'ladder']);
});

test('a kind that takes a size asks for one, and is only given with a good one', () => {
  const { root, form, given, press } = open({ clear: ['person', 'tile', 'size'], dig: ['person', 'tile'] });
  const [, , wide, tall] = root.querySelectorAll('input');
  press('clear');
  assert.equal(wide.closest('div')!.hidden, false);
  wide.value = '12';
  tall.value = '65';
  assert.equal(form.click({ x: 1, y: 2 }), true);
  assert.deepEqual(given, []);
  tall.value = '3';
  form.click({ x: 1, y: 2 });
  assert.deepEqual(given, [{ kind: 'clear', x: 1, y: 2, size: { wide: 12, tall: 3 } }]);
  press('dig');
  assert.equal(wide.closest('div')!.hidden, true);
});

test('pointing at a tile aims whatever takes one', () => {
  const { root, form, given, press } = open({ dig: ['person', 'tile'], want: ['person', 'material'] });
  const typed = () => [...root.querySelectorAll('input')].slice(0, 2).map(({ value }) => value);
  assert.equal(form.point({ x: 1, y: 2 }), false);
  press('dig'); // with the mouse there already
  assert.deepEqual(typed(), ['1', '2']);
  assert.equal(form.point({ x: 3, y: -4 }), true);
  assert.deepEqual(typed(), ['3', '-4']);
  assert.deepEqual(given, []);
  form.point(undefined); // on its way to the panel
  press('Give');
  assert.deepEqual(given, [{ kind: 'dig', x: 3, y: -4 }]);
  press('want');
  assert.equal(form.point({ x: 5, y: 6 }), false);
});

test('a typed tile stays while the mouse is still', () => {
  const { root, form, given, press } = open({ dig: ['person', 'tile'] });
  press('dig');
  form.point({ x: 1, y: 2 });
  root.querySelector('input')!.value = '9';
  form.point({ x: 1, y: 2 });
  press('Give');
  assert.deepEqual(given, [{ kind: 'dig', x: 9, y: 2 }]);
});

test('the order being held can be seen before it is given, as long as nothing in it is wrong', () => {
  const { root, form, given, press } = open({ clear: ['person', 'tile', 'size'], want: ['person', 'material'] });
  const [, , wide] = root.querySelectorAll('input');
  assert.equal(form.aimed(), undefined);
  press('clear');
  assert.equal(form.aimed(), undefined); // with no tile yet
  form.point({ x: 1, y: 2 });
  form.point(undefined); // on its way to the form
  wide.value = '40';
  assert.deepEqual(form.aimed(), { kind: 'clear', x: 1, y: 2, size: { wide: 40, tall: 5 } });
  wide.value = '65';
  assert.equal(form.aimed(), undefined);
  press('want');
  assert.equal(form.aimed(), undefined);
  assert.deepEqual(given, []);
});

test('it says why the order being held cannot be given, until another is held', () => {
  const { root, form, press } = open({ dig: ['person', 'tile'], walk: ['person', 'tile'] });
  const why = root.querySelector<HTMLElement>('.why')!;
  press('dig');
  assert.ok(why.hidden);
  form.warn('No.');
  assert.equal(why.textContent, 'No.');
  assert.equal(why.hidden, false);
  press('walk');
  assert.ok(why.hidden);
});

test('kinds in a group share a button, which goes back to the last one held', () => {
  const { root, form, given, press } = open({ dig: ['person', 'tile'], build: ['person', 'tile'], home: ['person', 'tile'], stop: ['person'] }, {}, { make: { build: 'room', home: 'home', stop: 'stop' } });
  const tools = [...root.querySelectorAll('.tools button')].map(({ textContent }) => textContent);
  assert.deepEqual(tools, ['pointer', 'dig', 'make']);
  const row = root.querySelector<HTMLElement>('.segments')!;
  const at = { x: 1, y: 2 };
  press('make');
  assert.equal(row.hidden, false);
  form.click(at);
  press('home');
  press('home'); // which is chosen already
  form.click(at);
  press('stop'); // at once, and home is still held
  form.click(at);
  press('dig');
  assert.ok(row.hidden);
  press('make');
  form.click(at);
  press('make'); // puts it down
  assert.equal(form.click(at), false);
  assert.deepEqual(given.map(({ kind }) => kind), ['build', 'home', 'stop', 'home', 'home']);
});
