import { describe, expect, it } from '@jest/globals';

import { effectiveLoadcellPins, fillOtherPin, loadcellPinsProblem, noCellText, pinLabel } from './loadcellPins';

const S3 = [1, 2, 7, 8, 38, 39];

describe('loadcell pin picker', () => {
  it('accepts the board default or two different listed pins', () => {
    expect(loadcellPinsProblem(-1, -1, S3)).toBeUndefined();
    expect(loadcellPinsProblem(1, 2, S3)).toBeUndefined();
    expect(loadcellPinsProblem(39, 38, S3)).toBeUndefined();
  });

  it('refuses half a choice, the same pin twice, or a pin not on the list', () => {
    expect(loadcellPinsProblem(1, -1, S3)).toBeDefined();
    expect(loadcellPinsProblem(-1, 2, S3)).toBeDefined();
    expect(loadcellPinsProblem(2, 2, S3)).toBeDefined();
    expect(loadcellPinsProblem(17, 2, S3)).toBeDefined();
  });

  it('works out the pins the board will use', () => {
    expect(effectiveLoadcellPins(-1, -1, 1, 2)).toEqual({ dt: 1, sck: 2 });
    expect(effectiveLoadcellPins(38, 39, 1, 2)).toEqual({ dt: 38, sck: 39 });
  });

  it('fills the other pin from the board default, or swaps', () => {
    expect(fillOtherPin('loadcell_dt', 38, 38, -1, 1, 2)).toEqual({ dt: 38, sck: 2 });
    expect(fillOtherPin('loadcell_dt', 2, 2, -1, 1, 2)).toEqual({ dt: 2, sck: 1 });
    expect(fillOtherPin('loadcell_sck', 39, -1, 39, 1, 2)).toEqual({ dt: 1, sck: 39 });
    expect(fillOtherPin('loadcell_sck', 1, -1, 1, 1, 2)).toEqual({ dt: 2, sck: 1 });
    expect(fillOtherPin('loadcell_dt', 7, 7, 8, 1, 2)).toEqual({ dt: 7, sck: 8 });
  });

  it('labels pins', () => {
    expect(pinLabel(-1, 1)).toBe('Board default (GPIO1)');
    expect(pinLabel(38)).toBe('GPIO38');
  });

  it('names the real pins in the Calibrate message, never the yellow board pins', () => {
    const text = noCellText(1, 2);
    expect(text).toContain('DT to GPIO1, SCK to GPIO2');
    expect(text).not.toContain('IO22');
    expect(noCellText(null, null)).toContain('pins picked in Settings');
  });
});
