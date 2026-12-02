import { describe, expect, it } from '@jest/globals';

import {
  ageText, currentText, fetchText, FETCH_STALE_S, headline, HUB_WITHOUT_PACKING, missesText, NOTHING_SET, PACKER_HELP,
  packerText, rangeText, sortedSizes, stateWords, targetText
} from './packing';
import { WSoftPacking, WSoftPackingSize } from './types';

const size = (code: string, low_g: number, target_g: number, high_g: number, count = 0): WSoftPackingSize => ({
  code, name: `${code} bag`, low_g, target_g, high_g, count
});

// The sizes of the shared vector hub-packing-v1 (test/test_wsoft_packing/hub-packing-v1-fixtures.json).
const BAG1KG = size('BAG1KG', 980, 1000, 1050, 120);
const BAG3KG = size('BAG3KG', 2970, 3000, 3100, 40);
const BAG5KG = size('BAG5KG', 4950, 5000, 5150, 7);

const HUB_SET: WSoftPacking = {
  active: true,
  auto: true,
  steady_s: 3,
  sizes: [BAG1KG, BAG3KG, BAG5KG],
  packer: { code: 'P001', name: 'Thandi' },
  current: 'BAG3KG',
  last_ok_s: 12,
  hub_has_packing: true
};

// What a Hub with nothing set for this scale sends.
const NOTHING: WSoftPacking = {
  active: false, auto: false, steady_s: 3, sizes: [], packer: null, current: null, last_ok_s: 30, hub_has_packing: true
};

describe('pack size ranges', () => {
  it('shows a range and a target in kg with 3 decimals, exactly', () => {
    expect(rangeText(BAG1KG)).toBe('0.980–1.050 kg');
    expect(targetText(BAG1KG)).toBe('target 1.000 kg');
    expect(rangeText(BAG5KG)).toBe('4.950–5.150 kg');
    expect(rangeText(size('ONE', 1, 1, 1))).toBe('0.001–0.001 kg');
    expect(rangeText(size('TOP', 99999998, 99999998, 99999999))).toBe('99999.998–99999.999 kg');
    expect(targetText(size('TOP', 99999998, 99999999, 99999999))).toBe('target 99999.999 kg');
  });

  it('lists sizes lightest first and leaves the board\'s list as it came', () => {
    const fromBoard = [BAG5KG, BAG1KG, BAG3KG];
    expect(sortedSizes(fromBoard).map((s) => s.code)).toEqual(['BAG1KG', 'BAG3KG', 'BAG5KG']);
    expect(fromBoard.map((s) => s.code)).toEqual(['BAG5KG', 'BAG1KG', 'BAG3KG']);
    expect(sortedSizes([])).toEqual([]);
  });

  it('keeps the Hub\'s order for two sizes with the same target', () => {
    // The board never sends that (the two ranges would share a gram); the page still does not shuffle them.
    const a = size('A', 990, 1000, 1010);
    const b = size('B', 1011, 1020, 1030);
    const c = size('C', 995, 1000, 1005);
    expect(sortedSizes([b, a, c]).map((s) => s.code)).toEqual(['A', 'C', 'B']);
    expect(sortedSizes([b, c, a]).map((s) => s.code)).toEqual(['C', 'A', 'B']);
  });
});

describe('pack size state words', () => {
  it('says ON only in auto pack mode', () => {
    // The board is not in auto pack mode with the switch on but no size (it says active: false).
    const switchedOnNoSize: WSoftPacking = { ...NOTHING, auto: true };
    expect(headline(HUB_SET)).toBe('Auto pack sizes: ON');
    expect(headline(NOTHING)).toBe('Auto pack sizes: OFF');
    expect(headline(switchedOnNoSize)).toBe('Auto pack sizes: OFF');
  });

  it('says what the scale does while it counts, and never promises one count per bag', () => {
    // Hub ADR 0013: a bag saves as it comes off, with its last steady weight. The saver takes a new load
    // after any reading of 0 or less, so a bag lifted off and put back counts again.
    expect(stateWords(HUB_SET)).toBe(
      'A bag counts when it has stood still for the steady time, and saves when it is lifted off (the scale ' +
        'reads 0). If it is filled on, the last steady weight counts. A bag outside every size saves as a miss. ' +
        'A bag lifted off and put back counts again.'
    );
    expect(stateWords(HUB_SET)).not.toContain('counts once');
  });

  it('counts misses as too light and too heavy', () => {
    expect(missesText({ low: 2, high: 1 })).toBe('Misses since start: 2 too light · 1 too heavy');
    expect(missesText({ low: 0, high: 0 })).toBe('Misses since start: 0 too light · 0 too heavy');
  });

  it('says where pack sizes are set when the scale holds none', () => {
    expect(NOTHING_SET).toBe('Pack sizes are set on the Hub, on this scale\'s page.');
    expect(stateWords(NOTHING)).toBe(NOTHING_SET);
    expect(stateWords({ ...NOTHING, auto: true })).toBe(`Switched on at the Hub, but no size reached the scale. ${NOTHING_SET}`);
  });

  it('says the sizes wait while the Hub has the switch off', () => {
    expect(stateWords({ ...HUB_SET, active: false, auto: false })).toBe(
      'Switched off at the Hub: the scale keeps these sizes but does not count them.'
    );
  });

  it('says when the Hub does not send pack sizes, and never points to a page that Hub lacks', () => {
    expect(HUB_WITHOUT_PACKING).toBe('This Hub does not send pack sizes yet.');
    expect(stateWords({ ...NOTHING, hub_has_packing: false })).toBe(HUB_WITHOUT_PACKING);
    expect(stateWords({ ...NOTHING, auto: true, hub_has_packing: false })).toBe(HUB_WITHOUT_PACKING);
    expect(stateWords({ ...HUB_SET, hub_has_packing: false })).toBe(
      'This Hub does not send pack sizes yet. The scale keeps the sizes it fetched before.'
    );
  });
});

describe('who packs here and the size now', () => {
  it('names the packer the Hub set, or nobody', () => {
    expect(packerText(HUB_SET.packer)).toBe('Thandi (P001)');
    expect(packerText(null)).toBe('Nobody');
  });

  it('says the packer goes on every save, also with auto off, and that with bag tracking on packers signed in here come first', () => {
    expect(PACKER_HELP).toBe(
      'The scale puts this packer on every weighing it saves, also with auto pack sizes off. ' +
        'With bag tracking on, packers signed in on this scale (screen or USB) come first, also after a break or a ' +
        'restart: the one picked gets the packs, and with none picked the scale waits until one is (a tap, or ' +
        'PACKER USE over USB). This packer takes over only once they sign out here'
    );
  });

  it('names the size picked for the weight now', () => {
    expect(currentText(HUB_SET)).toBe('BAG3KG (BAG3KG bag)');
    expect(currentText({ ...HUB_SET, current: null })).toBe('None');
    expect(currentText({ ...HUB_SET, current: '' })).toBe('None');
    // A size the list no longer has (a new list just came): the code alone.
    expect(currentText({ ...HUB_SET, current: 'GONE' })).toBe('GONE');
  });
});

describe('last fetch from the Hub', () => {
  it('shows the age in plain units', () => {
    expect(ageText(0)).toBe('0 s ago');
    expect(ageText(59)).toBe('59 s ago');
    expect(ageText(60)).toBe('1 min ago');
    expect(ageText(3599)).toBe('59 min ago');
    expect(ageText(3600)).toBe('1 h ago');
    expect(ageText(86399)).toBe('23 h ago');
    expect(ageText(86400)).toBe('1 day ago');
    expect(ageText(3 * 86400 + 5)).toBe('3 days ago');
    expect(ageText(-4)).toBe('0 s ago');
    expect(ageText(12.7)).toBe('12 s ago');
  });

  it('says when the scale has not fetched, and when it works on an old fetch', () => {
    expect(fetchText(null)).toBe('Not fetched from the Hub since the scale started.');
    expect(fetchText(12)).toBe('Last fetched from the Hub: 12 s ago.');
    expect(fetchText(FETCH_STALE_S)).toBe('Last fetched from the Hub: 3 min ago.');
    expect(fetchText(FETCH_STALE_S + 1)).toBe('Last fetched from the Hub: 3 min ago. The scale keeps using what it fetched last.');
    expect(fetchText(600)).toBe('Last fetched from the Hub: 10 min ago. The scale keeps using what it fetched last.');
  });
});
