// The HX711 pin picker on W-Soft > Settings (Rhyno, 1 Dec 2026). Same rules as
// lib/wsoft_core/src/wsoft_loadcell_pins (the board checks again and refuses anything else).

/** -1 = this board's default pin. */
export const BOARD_DEFAULT_PIN = -1;

export interface LoadcellPinChoice {
  dt: number;
  sck: number;
}

/** Why this pair can not be saved, or undefined when it can. */
export const loadcellPinsProblem = (dt: number, sck: number, choices: number[]): string | undefined => {
  if (dt === BOARD_DEFAULT_PIN && sck === BOARD_DEFAULT_PIN) return undefined;
  if (dt === BOARD_DEFAULT_PIN || sck === BOARD_DEFAULT_PIN) {
    return 'Pick both pins, or set both back to the board default';
  }
  if (dt === sck) return 'DT and SCK need two different pins';
  if (!choices.includes(dt) || !choices.includes(sck)) return 'This board can not use that pin';
  return undefined;
};

/** The pins the board will use: the picked pair, or the board's default pair. */
export const effectiveLoadcellPins = (
  dt: number, sck: number, defaultDt: number, defaultSck: number
): LoadcellPinChoice =>
  dt === BOARD_DEFAULT_PIN || sck === BOARD_DEFAULT_PIN ? { dt: defaultDt, sck: defaultSck } : { dt, sck };

/**
 * After one pin is picked while the other is still "board default": fill the other one with its
 * own default pin, or, when that is the pin just picked, the default of the picked side (a swap).
 */
export const fillOtherPin = (
  field: 'loadcell_dt' | 'loadcell_sck', pin: number, dt: number, sck: number, defaultDt: number, defaultSck: number
): LoadcellPinChoice => {
  if (field === 'loadcell_dt' && sck === BOARD_DEFAULT_PIN) {
    return { dt: pin, sck: defaultSck !== pin ? defaultSck : defaultDt };
  }
  if (field === 'loadcell_sck' && dt === BOARD_DEFAULT_PIN) {
    return { dt: defaultDt !== pin ? defaultDt : defaultSck, sck: pin };
  }
  return { dt, sck };
};

/** "GPIO1" for the page; a board default shows its pin too. */
export const pinLabel = (pin: number, defaultPin?: number): string =>
  pin === BOARD_DEFAULT_PIN ? `Board default (GPIO${defaultPin})` : `GPIO${pin}`;

/** The Calibrate tab's "no reading" message, with the pins the board really uses. */
export const noCellText = (dt?: number | null, sck?: number | null): string => {
  const wires = dt != null && sck != null && dt >= 0 && sck >= 0
    ? `VCC to 3.3V, GND to GND, DT to GPIO${dt}, SCK to GPIO${sck}.`
    : 'VCC to 3.3V, GND to GND, DT and SCK to the pins picked in Settings.';
  return `No reading from the load cell board. Check the four wires: ${wires} ` +
    'To use other pins, pick them in Settings, next to "Weight comes from".';
};
