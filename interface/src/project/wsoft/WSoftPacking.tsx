import { FC, useCallback, useEffect, useState } from 'react';

import { Box, Paper, Table, TableBody, TableCell, TableHead, TableRow, Typography } from '@mui/material';
import WarningAmberIcon from '@mui/icons-material/WarningAmber';

import * as WSoftApi from './api';
import {
  currentText, fetchText, headline, missesText, PACKER_HELP, packerText, rangeText, sortedSizes, stateWords, STEADY_HELP,
  targetText
} from './packing';
import { WSoftPacking as Packing } from './types';

const REFRESH_MS = 5000;
const READ_ERROR = 'Could not read the pack sizes from the board.';

// The pack sizes the Hub set for this scale (Hub ADR 0012), read-only: they are set on the Hub's page for
// this scale. The board picks the size for each load; a load that stood still for the steady time is saved
// by itself when the bag comes off (Hub ADR 0013): a pack in its size, or a miss outside every size.
// On a board with no screen this card is the only place to see them.
const WSoftPacking: FC = () => {
  const [packing, setPacking] = useState<Packing>();
  const [loadError, setLoadError] = useState<string>();

  const load = useCallback(async () => {
    try {
      setPacking((await WSoftApi.readWSoftPacking()).data);
      setLoadError(undefined);
    } catch {
      setLoadError(READ_ERROR);
    }
  }, []);

  useEffect(() => {
    let stopped = false;
    let timer: ReturnType<typeof setTimeout>;
    // One request at a time, as on the live screen: the next one starts after this one ends, so a
    // slow answer never lands after a newer one.
    const poll = async () => {
      await load();
      if (!stopped) timer = setTimeout(poll, REFRESH_MS);
    };
    poll();
    return () => {
      stopped = true;
      clearTimeout(timer);
    };
  }, [load]);

  if (!packing) {
    return (
      <Paper variant="outlined" sx={{ p: 2, mb: 2 }}>
        <Typography variant="h6" gutterBottom>Pack sizes</Typography>
        <Typography variant="body2" color="text.secondary">{loadError ?? 'Reading the pack sizes…'}</Typography>
      </Paper>
    );
  }

  const sizes = sortedSizes(packing.sizes);
  return (
    <Paper variant="outlined" sx={{ p: 2, mb: 2 }}>
      <Typography variant="h6" gutterBottom>Pack sizes</Typography>
      <Typography variant="body1"><strong>{headline(packing)}</strong></Typography>
      {packing.hub_has_packing ? (
        <Typography variant="body2" color="text.secondary">{stateWords(packing)}</Typography>
      ) : (
        // A warning in the body text colour with an icon: the theme's orange is too light to read on white.
        <Typography variant="body2" color="text.primary" sx={{ display: 'flex', alignItems: 'center', gap: 0.5 }}>
          <WarningAmberIcon fontSize="small" color="warning" aria-hidden="true" />
          {stateWords(packing)}
        </Typography>
      )}
      {sizes.length > 0 && (
        <>
          <Box sx={{ overflowX: 'auto', mt: 1 }}>
            <Table size="small">
              <TableHead>
                <TableRow>
                  <TableCell>Size</TableCell>
                  <TableCell>Range</TableCell>
                  <TableCell align="right">Packs since the scale started</TableCell>
                </TableRow>
              </TableHead>
              <TableBody>
                {sizes.map((size) => (
                  <TableRow key={size.code} selected={size.code === packing.current}>
                    <TableCell>
                      <strong>{size.code}</strong>
                      <Typography variant="body2" color="text.secondary">{size.name}</Typography>
                    </TableCell>
                    <TableCell sx={{ whiteSpace: 'nowrap', fontFamily: 'monospace' }}>
                      {rangeText(size)}
                      <Typography variant="body2" color="text.secondary" sx={{ fontFamily: 'monospace' }}>
                        {targetText(size)}
                      </Typography>
                    </TableCell>
                    <TableCell align="right">{size.count}</TableCell>
                  </TableRow>
                ))}
              </TableBody>
            </Table>
          </Box>
          {packing.misses && (
            <Typography variant="body2" sx={{ mt: 1 }}>{missesText(packing.misses)}</Typography>
          )}
          <Typography variant="body2" color="text.secondary" sx={{ mt: 1 }}>
            Counts start at 0 when the scale restarts. The Hub&apos;s reports keep every pack and miss.
          </Typography>
        </>
      )}
      {(sizes.length > 0 || packing.packer) && (
        <Box sx={{ mt: 1 }}>
          {sizes.length > 0 && (
            <Typography variant="body2">
              Steady time: <strong>{packing.steady_s} s</strong>. {STEADY_HELP}.
            </Typography>
          )}
          <Typography variant="body2">
            Who packs here: <strong>{packerText(packing.packer)}</strong>{packing.packer ? `. ${PACKER_HELP}.` : ''}
          </Typography>
          {sizes.length > 0 && (
            <Typography variant="body2">Current size: <strong>{currentText(packing)}</strong></Typography>
          )}
        </Box>
      )}
      <Typography variant="body2" color="text.secondary" sx={{ mt: 1 }}>
        {fetchText(packing.last_ok_s)}
        {loadError ? ` (${loadError})` : ''}
      </Typography>
    </Paper>
  );
};

export default WSoftPacking;
