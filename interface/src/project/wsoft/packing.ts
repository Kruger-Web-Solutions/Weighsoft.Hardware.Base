import { gramsToKg } from './products';
import { WSoftPacking, WSoftPackingMisses, WSoftPackingPacker, WSoftPackingSize } from './types';

// Words for the read-only Pack sizes card on the Live tab (Hub ADR 0012). The Hub's scale page sets the
// sizes; the board picks the size for each load. A load that stood still for the steady time is saved by
// itself when the bag comes off (Hub ADR 0013) and counted: inside a size as a pack, outside every size as
// a miss. This page only shows what the board holds, in the same words as the Hub's card.

/** The card's words when the scale holds no pack sizes. */
export const NOTHING_SET = 'Pack sizes are set on the Hub, on this scale\'s page.';

/** The card's words after the Hub answered 401, 403 or 404. A Hub without pack sizes answers 403. */
export const HUB_WITHOUT_PACKING = 'This Hub does not send pack sizes yet.';

/** Same help as the Hub's "Steady time" box. */
export const STEADY_HELP = 'How long the weight must stand still before it counts';

/**
 * After a packer the Hub set. The board stamps that packer on every save, auto on or off (lib/wsoft_esp
 * weighings.cpp); with bag tracking on, packers signed in on this scale come first (packers.cpp: on the screen or
 * over USB, remembered through a break and a restart): one of them must be selected, and the Hub's packer counts
 * only once they have signed out here (a pull that takes the last one away makes the scale wait for one too).
 * A screenless board shows only this card, so the help names the USB way to pick one.
 */
export const PACKER_HELP =
  'The scale puts this packer on every weighing it saves, also with auto pack sizes off. ' +
  'With bag tracking on, packers signed in on this scale (screen or USB) come first, also after a break or a ' +
  'restart: the one picked gets the packs, and with none picked the scale waits until one is (a tap, or ' +
  'PACKER USE over USB). This packer takes over only once they sign out here';

/** The board fetches once a minute; after 3 minutes without a fetch the page says it uses the last one. */
export const FETCH_STALE_S = 180;

/** 980, 1050 -> "0.980–1.050 kg": a size's range in kg, both limits included. Exact: whole grams in. */
export const rangeText = (size: Pick<WSoftPackingSize, 'low_g' | 'high_g'>): string =>
  `${gramsToKg(size.low_g)}–${gramsToKg(size.high_g)} kg`;

/** 1000 -> "target 1.000 kg". */
export const targetText = (size: Pick<WSoftPackingSize, 'target_g'>): string => `target ${gramsToKg(size.target_g)} kg`;

/** Lightest first (by target), so the table reads 1 kg, 3 kg, 5 kg. A copy; the sort is stable, so ties keep the Hub's order. */
export const sortedSizes = (sizes: WSoftPackingSize[]): WSoftPackingSize[] =>
  sizes.slice().sort((a, b) => a.target_g - b.target_g);

/** ON only in auto pack mode: the Hub's switch is on and the scale holds at least one size. */
export const headline = (packing: Pick<WSoftPacking, 'active'>): string => `Auto pack sizes: ${packing.active ? 'ON' : 'OFF'}`;

/** One line under the headline: what the scale does with what it holds. */
export const stateWords = (packing: WSoftPacking): string => {
  const hasSizes = packing.sizes.length > 0;
  if (!packing.hub_has_packing) {
    return hasSizes ? `${HUB_WITHOUT_PACKING} The scale keeps the sizes it fetched before.` : HUB_WITHOUT_PACKING;
  }
  if (!hasSizes) return packing.auto ? `Switched on at the Hub, but no size reached the scale. ${NOTHING_SET}` : NOTHING_SET;
  if (!packing.active) return 'Switched off at the Hub: the scale keeps these sizes but does not count them.';
  return 'A bag counts when it has stood still for the steady time, and saves when it is lifted off (the scale ' +
    'reads 0). If it is filled on, the last steady weight counts. A bag outside every size saves as a miss. ' +
    'A bag lifted off and put back counts again.';
};

/** Misses since the scale started (Hub ADR 0013): "Misses since start: 2 too light · 1 too heavy". */
export const missesText = (misses: WSoftPackingMisses): string =>
  `Misses since start: ${misses.low} too light · ${misses.high} too heavy`;

/** "Thandi (P001)", or "Nobody" when the Hub set no packer for this scale. */
export const packerText = (packer: WSoftPackingPacker | null): string => (packer ? `${packer.name} (${packer.code})` : 'Nobody');

/** The size picked for the weight now: "BAG1KG (1 kg bag)", or "None". */
export const currentText = (packing: Pick<WSoftPacking, 'current' | 'sizes'>): string => {
  if (!packing.current) return 'None';
  const size = packing.sizes.find((s) => s.code === packing.current);
  return size ? `${size.code} (${size.name})` : packing.current;
};

/** 12 -> "12 s ago", 600 -> "10 min ago", 7200 -> "2 h ago", 86400 -> "1 day ago". */
export const ageText = (seconds: number): string => {
  const s = Math.max(0, Math.floor(seconds));
  if (s < 60) return `${s} s ago`;
  if (s < 3600) return `${Math.floor(s / 60)} min ago`;
  if (s < 86400) return `${Math.floor(s / 3600)} h ago`;
  const days = Math.floor(s / 86400);
  return `${days} ${days === 1 ? 'day' : 'days'} ago`;
};

/** When the board last fetched its pack sizes from the Hub, in words. */
export const fetchText = (lastOkS: number | null): string => {
  if (lastOkS === null) return 'Not fetched from the Hub since the scale started.';
  const age = `Last fetched from the Hub: ${ageText(lastOkS)}.`;
  return lastOkS > FETCH_STALE_S ? `${age} The scale keeps using what it fetched last.` : age;
};
