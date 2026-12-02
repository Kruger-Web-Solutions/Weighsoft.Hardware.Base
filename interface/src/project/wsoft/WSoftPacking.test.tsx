import { afterEach, beforeEach, expect, jest, test } from '@jest/globals';
import { createRoot, Root } from 'react-dom/client';
import { act } from 'react-dom/test-utils';

import WSoftPacking from './WSoftPacking';
import { WSoftPacking as Packing } from './types';

// The board's answer to GET /rest/wsoftPacking; null = the board does not answer.
let mockAnswer: Packing | null = null;
const mockRead = jest.fn<Promise<{ data: Packing }>, []>();
jest.mock('./api', () => ({ readWSoftPacking: () => mockRead() }));

// The shared vector hub-packing-v1 as the board shows it, with packs counted since the start.
// The board lists the sizes in the Hub's order; this one is shuffled to prove the table sorts.
const HUB_SET: Packing = {
  active: true,
  auto: true,
  steady_s: 3,
  sizes: [
    { code: 'BAG5KG', name: '5 kg bag', target_g: 5000, low_g: 4950, high_g: 5150, count: 7 },
    { code: 'BAG1KG', name: '1 kg bag', target_g: 1000, low_g: 980, high_g: 1050, count: 120 },
    { code: 'BAG3KG', name: '3 kg bag', target_g: 3000, low_g: 2970, high_g: 3100, count: 40 }
  ],
  packer: { code: 'P001', name: 'Thandi' },
  current: 'BAG3KG',
  last_ok_s: 12,
  hub_has_packing: true
};

let container: HTMLDivElement;
let root: Root;

beforeEach(() => {
  (globalThis as any).IS_REACT_ACT_ENVIRONMENT = true;
  // CRA's Jest resets every mock before each test (resetMocks), so the answer is wired here.
  mockRead.mockImplementation(() => (mockAnswer ? Promise.resolve({ data: mockAnswer }) : Promise.reject(new Error('Network Error'))));
  container = document.createElement('div');
  document.body.appendChild(container);
  root = createRoot(container);
});

afterEach(() => {
  act(() => root.unmount());
  container.remove();
});

const render = async (answer: Packing | null) => {
  mockAnswer = answer;
  // react-dom's own act around createRoot().render; the rule mistakes it for Testing Library.
  // eslint-disable-next-line testing-library/no-unnecessary-act
  await act(async () => {
    root.render(<WSoftPacking />);
  });
};

const rows = () => Array.from(container.querySelectorAll('tbody tr'));

test('shows the sizes the Hub set, lightest first, with the packs counted, the packer and the last fetch', async () => {
  await render(HUB_SET);
  const text = container.textContent ?? '';
  expect(text).toContain('Pack sizes');
  expect(text).toContain('Auto pack sizes: ON');
  expect(text).toContain(
    'A bag counts when it has stood still for the steady time, and saves when it is lifted off (the scale ' +
      'reads 0). If it is filled on, the last steady weight counts. A bag outside every size saves as a miss. ' +
      'A bag lifted off and put back counts again.'
  );
  expect(text).not.toContain('counts once');
  expect(rows().map((row) => row.querySelector('strong')?.textContent)).toEqual(['BAG1KG', 'BAG3KG', 'BAG5KG']);
  expect(rows()[0].textContent).toBe('BAG1KG1 kg bag0.980–1.050 kgtarget 1.000 kg120');
  expect(rows()[2].textContent).toBe('BAG5KG5 kg bag4.950–5.150 kgtarget 5.000 kg7');
  // The size picked for the weight now is marked in the table and named under it.
  expect(rows().map((row) => row.classList.contains('Mui-selected'))).toEqual([false, true, false]);
  expect(text).toContain('Current size: BAG3KG (3 kg bag)');
  expect(text).toContain('Steady time: 3 s. How long the weight must stand still before it counts.');
  expect(text).toContain(
    'Who packs here: Thandi (P001). The scale puts this packer on every weighing it saves, also with auto pack ' +
      'sizes off. With bag tracking on, packers signed in on this scale (screen or USB) come first, also after a ' +
      'break or a restart: the one picked gets the packs, and with none picked the scale waits until one is (a ' +
      'tap, or PACKER USE over USB). This packer takes over only once they sign out here.'
  );
  expect(text).toContain('Last fetched from the Hub: 12 s ago.');
});

test('misses since the start show under the table (Hub ADR 0013)', async () => {
  await render({ ...HUB_SET, misses: { low: 2, high: 1 } });
  expect(container.textContent).toContain('Misses since start: 2 too light · 1 too heavy');
  expect(container.textContent).toContain('The Hub\'s reports keep every pack and miss.');
});

test('a board that sends no misses shows no misses line', async () => {
  await render(HUB_SET);
  expect(container.textContent).not.toContain('Misses since start');
});

test('sizes with nobody set: "Nobody", and no packer help', async () => {
  await render({ ...HUB_SET, packer: null });
  const text = container.textContent ?? '';
  expect(text).toContain('Who packs here: Nobody');
  expect(text).not.toContain('puts this packer');
});

test('nothing set: one line that says where pack sizes are set, and no table', async () => {
  await render({
    active: false, auto: false, steady_s: 3, sizes: [], packer: null, current: null, last_ok_s: 40, hub_has_packing: true
  });
  const text = container.textContent ?? '';
  expect(text).toContain('Auto pack sizes: OFF');
  expect(text).toContain('Pack sizes are set on the Hub, on this scale\'s page.');
  expect(container.querySelector('table')).toBeNull();
  expect(text).not.toContain('Who packs here');
  expect(text).not.toContain('Steady time');
  expect(text).toContain('Last fetched from the Hub: 40 s ago.');
});

test('a packer with no sizes is still shown: the Hub stamps it on every save', async () => {
  await render({
    active: false, auto: false, steady_s: 3, sizes: [], packer: { code: 'P001', name: 'Thandi' }, current: null,
    last_ok_s: 5, hub_has_packing: true
  });
  expect(container.textContent).toContain('Who packs here: Thandi (P001)');
  // Auto is off here, and the packer still goes on every save: the card says so.
  expect(container.textContent).toContain('also with auto pack sizes off');
  expect(container.querySelector('table')).toBeNull();
});

test('a Hub without pack sizes is named, and the card does not send anyone to a page that Hub lacks', async () => {
  await render({
    active: false, auto: false, steady_s: 3, sizes: [], packer: null, current: null, last_ok_s: null, hub_has_packing: false
  });
  const text = container.textContent ?? '';
  expect(text).toContain('Auto pack sizes: OFF');
  expect(text).toContain('This Hub does not send pack sizes yet.');
  expect(text).not.toContain('Pack sizes are set on the Hub');
  // A warning icon beside text in the body colour, not the theme's light orange (2.7:1 on white).
  const warning = Array.from(container.querySelectorAll('p')).find((p) => p.textContent === 'This Hub does not send pack sizes yet.');
  expect(warning?.querySelector('svg[data-testid="WarningAmberIcon"]')).not.toBeNull();
  expect(text).toContain('Not fetched from the Hub since the scale started.');
});

// The page's 5 s waits are held here instead of running (every other timer runs as usual): a test
// runs the next poll itself, so no poll ever runs twice or after the test. Ids far above jsdom's own.
const realSetTimeout = window.setTimeout;
const WAIT_ID = 900000;
let waits: Array<() => void> = [];
const holdWaits = () => {
  waits = [];
  return jest.spyOn(window, 'setTimeout').mockImplementation(((handler: () => void, ms?: number) => {
    if (ms !== 5000) return realSetTimeout.call(window, handler, ms);
    waits.push(handler);
    return WAIT_ID + waits.length - 1;
  }) as unknown as typeof setTimeout);
};
const runWait = async (index: number) => {
  await act(async () => {
    waits[index]();
  });
};

test('asks the board again 5 s after each answer and shows the new counts', async () => {
  const later = holdWaits();
  try {
    await render(HUB_SET);
    expect(mockRead).toHaveBeenCalledTimes(1);
    expect(waits).toHaveLength(1);
    mockAnswer = { ...HUB_SET, sizes: HUB_SET.sizes.map((s) => (s.code === 'BAG1KG' ? { ...s, count: 121 } : s)) };
    await runWait(0);
    expect(mockRead).toHaveBeenCalledTimes(2);
    expect(rows()[0].textContent).toContain('121');
    expect(waits).toHaveLength(2);
  } finally {
    later.mockRestore();
  }
});

test('asks the board one request at a time: the next one only after the answer came back', async () => {
  const later = holdWaits();
  let answer: (value: { data: Packing }) => void = () => undefined;
  mockRead.mockImplementationOnce(() => new Promise((resolve) => (answer = resolve)));
  try {
    await render(HUB_SET);
    // The first answer is still out: no next request is set, however long it takes.
    expect(mockRead).toHaveBeenCalledTimes(1);
    expect(waits).toHaveLength(0);
    await act(async () => answer({ data: HUB_SET }));
    expect(rows()).toHaveLength(3);
    expect(waits).toHaveLength(1);
    await runWait(0);
    expect(mockRead).toHaveBeenCalledTimes(2);
  } finally {
    later.mockRestore();
  }
});

test('no answer from the board: says so', async () => {
  await render(null);
  expect(container.textContent).toBe('Pack sizesCould not read the pack sizes from the board.');
});

test('a poll with no answer keeps the last answer on the page and says the read failed', async () => {
  const later = holdWaits();
  try {
    await render(HUB_SET);
    mockAnswer = null;
    await runWait(0);
    const text = container.textContent ?? '';
    expect(text).toContain('Auto pack sizes: ON');
    expect(rows()).toHaveLength(3);
    expect(text).toContain('Last fetched from the Hub: 12 s ago. (Could not read the pack sizes from the board.)');
    // A failed read still sets the next one.
    expect(waits).toHaveLength(2);
  } finally {
    later.mockRestore();
  }
});

test('stops asking the board when the page closes', async () => {
  const later = holdWaits();
  const stop = jest.spyOn(window, 'clearTimeout');
  try {
    await render(HUB_SET);
    act(() => root.unmount());
    expect(stop).toHaveBeenCalledWith(WAIT_ID);
  } finally {
    stop.mockRestore();
    later.mockRestore();
    root = createRoot(container);
  }
});

test('an answer that comes back after the page closed sets no next request', async () => {
  const later = holdWaits();
  let answer: (value: { data: Packing }) => void = () => undefined;
  mockRead.mockImplementationOnce(() => new Promise((resolve) => (answer = resolve)));
  try {
    await render(HUB_SET);
    act(() => root.unmount());
    await act(async () => answer({ data: HUB_SET }));
    expect(waits).toHaveLength(0);
    expect(mockRead).toHaveBeenCalledTimes(1);
  } finally {
    later.mockRestore();
    root = createRoot(container);
  }
});
