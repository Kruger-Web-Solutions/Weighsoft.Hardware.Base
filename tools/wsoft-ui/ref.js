// W-Soft board screen: the reference drawing.
//
// This file is the screen as it must look, runnable in a browser. The firmware is a
// line-for-line port of it: lib/wsoft_core/src/wsoft_gfx.cpp (the drawing engine) and
// lib/wsoft_core/src/wsoft_ui_paint.cpp (what goes where). tools/wsoft-ui/gen.mjs runs this
// file in a browser and writes the letters, the colours, the test screens and the frame
// checksums the host test compares the firmware against (test/test_wsoft_ui).
//
// Rules that keep the two the same, dot for dot:
// - one layout in 320 x 240 units; a panel scales it (yellow board 1 x 1, Waveshare 2.5 x 2)
// - colours are 16-bit 5-6-5, blended per channel with the rounding in blend()
// - letters are 4-bit coverage maps, drawn without kerning
// - every row paints its own background first, so a row can be drawn again by itself
const WsoftUi = (() => {
  'use strict';

  const rnd = (v) => Math.floor(v + 0.5);
  // ---------- QR codes ----------
  // Project Nayuki's QR Code generator (https://github.com/nayuki/QR-Code-generator, MIT,
  // typescript-javascript/qrcodegen.ts of 7 Dec 2026, types stripped by esbuild). The firmware
  // carries the C version of the same library (lib/wsoft_core/src/qrcodegen.cpp): same symbols.
  var __defProp = Object.defineProperty;
  var __defNormalProp = (obj, key, value) => key in obj ? __defProp(obj, key, { enumerable: true, configurable: true, writable: true, value }) : obj[key] = value;
  var __publicField = (obj, key, value) => __defNormalProp(obj, typeof key !== "symbol" ? key + "" : key, value);
  var qrcodegen;
  ((qrcodegen2) => {
    const _QrCode = class _QrCode {
      /*-- Constructor (low level) and fields --*/
      // Creates a new QR Code with the given version number,
      // error correction level, data codeword bytes, and mask number.
      // This is a low-level API that most users should not use directly.
      // A mid-level API is the encodeSegments() function.
      constructor(version, errorCorrectionLevel, dataCodewords, msk) {
        this.version = version;
        this.errorCorrectionLevel = errorCorrectionLevel;
        /*-- Fields --*/
        // The width and height of this QR Code, measured in modules, between
        // 21 and 177 (inclusive). This is equal to version * 4 + 17.
        __publicField(this, "size");
        // The index of the mask pattern used in this QR Code, which is between 0 and 7 (inclusive).
        // Even if a QR Code is created with automatic masking requested (mask = -1),
        // the resulting object still has a mask value between 0 and 7.
        __publicField(this, "mask");
        // The modules of this QR Code (false = light, true = dark).
        // Immutable after constructor finishes. Accessed through getModule().
        __publicField(this, "modules", []);
        // Indicates function modules that are not subjected to masking. Discarded when constructor finishes.
        __publicField(this, "isFunction", []);
        if (version < _QrCode.MIN_VERSION || version > _QrCode.MAX_VERSION)
          throw new RangeError("Version value out of range");
        if (msk < -1 || msk > 7)
          throw new RangeError("Mask value out of range");
        this.size = version * 4 + 17;
        let row = [];
        for (let i = 0; i < this.size; i++)
          row.push(false);
        for (let i = 0; i < this.size; i++) {
          this.modules.push(row.slice());
          this.isFunction.push(row.slice());
        }
        this.drawFunctionPatterns();
        const allCodewords = this.addEccAndInterleave(dataCodewords);
        this.drawCodewords(allCodewords);
        if (msk == -1) {
          let minPenalty = 1e9;
          for (let i = 0; i < 8; i++) {
            this.applyMask(i);
            this.drawFormatBits(i);
            const penalty = this.getPenaltyScore();
            if (penalty < minPenalty) {
              msk = i;
              minPenalty = penalty;
            }
            this.applyMask(i);
          }
        }
        assert(0 <= msk && msk <= 7);
        this.mask = msk;
        this.applyMask(msk);
        this.drawFormatBits(msk);
        this.isFunction = [];
      }
      /*-- Static factory functions (high level) --*/
      // Returns a QR Code representing the given Unicode text string at the given error correction level.
      // As a conservative upper bound, this function is guaranteed to succeed for strings that have 738 or fewer
      // Unicode code points (not UTF-16 code units) if the low error correction level is used. The smallest possible
      // QR Code version is automatically chosen for the output. The ECC level of the result may be higher than the
      // ecl argument if it can be done without increasing the version.
      static encodeText(text, ecl) {
        const segs = qrcodegen2.QrSegment.makeSegments(text);
        return _QrCode.encodeSegments(segs, ecl);
      }
      // Returns a QR Code representing the given binary data at the given error correction level.
      // This function always encodes using the binary segment mode, not any text mode. The maximum number of
      // bytes allowed is 2953. The smallest possible QR Code version is automatically chosen for the output.
      // The ECC level of the result may be higher than the ecl argument if it can be done without increasing the version.
      static encodeBinary(data, ecl) {
        const seg = qrcodegen2.QrSegment.makeBytes(data);
        return _QrCode.encodeSegments([seg], ecl);
      }
      /*-- Static factory functions (mid level) --*/
      // Returns a QR Code representing the given segments with the given encoding parameters.
      // The smallest possible QR Code version within the given range is automatically
      // chosen for the output. Iff boostEcl is true, then the ECC level of the result
      // may be higher than the ecl argument if it can be done without increasing the
      // version. The mask number is either between 0 to 7 (inclusive) to force that
      // mask, or -1 to automatically choose an appropriate mask (which may be slow).
      // This function allows the user to create a custom sequence of segments that switches
      // between modes (such as alphanumeric and byte) to encode text in less space.
      // This is a mid-level API; the high-level API is encodeText() and encodeBinary().
      static encodeSegments(segs, ecl, minVersion = 1, maxVersion = 40, mask = -1, boostEcl = true) {
        if (!(_QrCode.MIN_VERSION <= minVersion && minVersion <= maxVersion && maxVersion <= _QrCode.MAX_VERSION) || mask < -1 || mask > 7)
          throw new RangeError("Invalid value");
        let version;
        let dataUsedBits;
        for (version = minVersion; ; version++) {
          const dataCapacityBits2 = _QrCode.getNumDataCodewords(version, ecl) * 8;
          const usedBits = QrSegment.getTotalBits(segs, version);
          if (usedBits <= dataCapacityBits2) {
            dataUsedBits = usedBits;
            break;
          }
          if (version >= maxVersion)
            throw new RangeError("Data too long");
        }
        for (const newEcl of [_QrCode.Ecc.MEDIUM, _QrCode.Ecc.QUARTILE, _QrCode.Ecc.HIGH]) {
          if (boostEcl && dataUsedBits <= _QrCode.getNumDataCodewords(version, newEcl) * 8)
            ecl = newEcl;
        }
        let bb = [];
        for (const seg of segs) {
          appendBits(seg.mode.modeBits, 4, bb);
          appendBits(seg.numChars, seg.mode.numCharCountBits(version), bb);
          for (const b of seg.getData())
            bb.push(b);
        }
        assert(bb.length == dataUsedBits);
        const dataCapacityBits = _QrCode.getNumDataCodewords(version, ecl) * 8;
        assert(bb.length <= dataCapacityBits);
        appendBits(0, Math.min(4, dataCapacityBits - bb.length), bb);
        appendBits(0, (8 - bb.length % 8) % 8, bb);
        assert(bb.length % 8 == 0);
        for (let padByte = 236; bb.length < dataCapacityBits; padByte ^= 236 ^ 17)
          appendBits(padByte, 8, bb);
        let dataCodewords = [];
        while (dataCodewords.length * 8 < bb.length)
          dataCodewords.push(0);
        bb.forEach((b, i) => dataCodewords[i >>> 3] |= b << 7 - (i & 7));
        return new _QrCode(version, ecl, dataCodewords, mask);
      }
      /*-- Accessor methods --*/
      // Returns the color of the module (pixel) at the given coordinates, which is false
      // for light or true for dark. The top left corner has the coordinates (x=0, y=0).
      // If the given coordinates are out of bounds, then false (light) is returned.
      getModule(x, y) {
        return 0 <= x && x < this.size && 0 <= y && y < this.size && this.modules[y][x];
      }
      /*-- Private helper methods for constructor: Drawing function modules --*/
      // Reads this object's version field, and draws and marks all function modules.
      drawFunctionPatterns() {
        for (let i = 0; i < this.size; i++) {
          this.setFunctionModule(6, i, i % 2 == 0);
          this.setFunctionModule(i, 6, i % 2 == 0);
        }
        this.drawFinderPattern(3, 3);
        this.drawFinderPattern(this.size - 4, 3);
        this.drawFinderPattern(3, this.size - 4);
        const alignPatPos = this.getAlignmentPatternPositions();
        alignPatPos.forEach((x, i) => {
          alignPatPos.forEach((y, j) => {
            if (!(i == 0 && j == 0 || i == 0 && j == alignPatPos.length - 1 || i == alignPatPos.length - 1 && j == 0))
              this.drawAlignmentPattern(x, y);
          });
        });
        this.drawFormatBits(0);
        this.drawVersion();
      }
      // Draws two copies of the format bits (with its own error correction code)
      // based on the given mask and this object's error correction level field.
      drawFormatBits(mask) {
        const data = this.errorCorrectionLevel.formatBits << 3 | mask;
        let rem = data;
        for (let i = 0; i < 10; i++)
          rem = rem << 1 ^ (rem >>> 9) * 1335;
        const bits = (data << 10 | rem) ^ 21522;
        assert(bits >>> 15 == 0);
        for (let i = 0; i <= 5; i++)
          this.setFunctionModule(8, i, getBit(bits, i));
        this.setFunctionModule(8, 7, getBit(bits, 6));
        this.setFunctionModule(8, 8, getBit(bits, 7));
        this.setFunctionModule(7, 8, getBit(bits, 8));
        for (let i = 9; i < 15; i++)
          this.setFunctionModule(14 - i, 8, getBit(bits, i));
        for (let i = 0; i < 8; i++)
          this.setFunctionModule(this.size - 1 - i, 8, getBit(bits, i));
        for (let i = 8; i < 15; i++)
          this.setFunctionModule(8, this.size - 15 + i, getBit(bits, i));
        this.setFunctionModule(8, this.size - 8, true);
      }
      // Draws two copies of the version bits (with its own error correction code),
      // based on this object's version field, iff 7 <= version <= 40.
      drawVersion() {
        if (this.version < 7)
          return;
        let rem = this.version;
        for (let i = 0; i < 12; i++)
          rem = rem << 1 ^ (rem >>> 11) * 7973;
        const bits = this.version << 12 | rem;
        assert(bits >>> 18 == 0);
        for (let i = 0; i < 18; i++) {
          const color = getBit(bits, i);
          const a = this.size - 11 + i % 3;
          const b = Math.floor(i / 3);
          this.setFunctionModule(a, b, color);
          this.setFunctionModule(b, a, color);
        }
      }
      // Draws a 9*9 finder pattern including the border separator,
      // with the center module at (x, y). Modules can be out of bounds.
      drawFinderPattern(x, y) {
        for (let dy = -4; dy <= 4; dy++) {
          for (let dx = -4; dx <= 4; dx++) {
            const dist = Math.max(Math.abs(dx), Math.abs(dy));
            const xx = x + dx;
            const yy = y + dy;
            if (0 <= xx && xx < this.size && 0 <= yy && yy < this.size)
              this.setFunctionModule(xx, yy, dist != 2 && dist != 4);
          }
        }
      }
      // Draws a 5*5 alignment pattern, with the center module
      // at (x, y). All modules must be in bounds.
      drawAlignmentPattern(x, y) {
        for (let dy = -2; dy <= 2; dy++) {
          for (let dx = -2; dx <= 2; dx++)
            this.setFunctionModule(x + dx, y + dy, Math.max(Math.abs(dx), Math.abs(dy)) != 1);
        }
      }
      // Sets the color of a module and marks it as a function module.
      // Only used by the constructor. Coordinates must be in bounds.
      setFunctionModule(x, y, isDark) {
        this.modules[y][x] = isDark;
        this.isFunction[y][x] = true;
      }
      /*-- Private helper methods for constructor: Codewords and masking --*/
      // Returns a new byte string representing the given data with the appropriate error correction
      // codewords appended to it, based on this object's version and error correction level.
      addEccAndInterleave(data) {
        const ver = this.version;
        const ecl = this.errorCorrectionLevel;
        if (data.length != _QrCode.getNumDataCodewords(ver, ecl))
          throw new RangeError("Invalid argument");
        const numBlocks = _QrCode.NUM_ERROR_CORRECTION_BLOCKS[ecl.ordinal][ver];
        const blockEccLen = _QrCode.ECC_CODEWORDS_PER_BLOCK[ecl.ordinal][ver];
        const rawCodewords = Math.floor(_QrCode.getNumRawDataModules(ver) / 8);
        const numShortBlocks = numBlocks - rawCodewords % numBlocks;
        const shortBlockLen = Math.floor(rawCodewords / numBlocks);
        let blocks = [];
        const rsDiv = _QrCode.reedSolomonComputeDivisor(blockEccLen);
        for (let i = 0, k = 0; i < numBlocks; i++) {
          let dat = data.slice(k, k + shortBlockLen - blockEccLen + (i < numShortBlocks ? 0 : 1));
          k += dat.length;
          const ecc = _QrCode.reedSolomonComputeRemainder(dat, rsDiv);
          if (i < numShortBlocks)
            dat.push(0);
          blocks.push(dat.concat(ecc));
        }
        let result = [];
        for (let i = 0; i < blocks[0].length; i++) {
          blocks.forEach((block, j) => {
            if (i != shortBlockLen - blockEccLen || j >= numShortBlocks)
              result.push(block[i]);
          });
        }
        assert(result.length == rawCodewords);
        return result;
      }
      // Draws the given sequence of 8-bit codewords (data and error correction) onto the entire
      // data area of this QR Code. Function modules need to be marked off before this is called.
      drawCodewords(data) {
        if (data.length != Math.floor(_QrCode.getNumRawDataModules(this.version) / 8))
          throw new RangeError("Invalid argument");
        let i = 0;
        for (let right = this.size - 1; right >= 1; right -= 2) {
          if (right == 6)
            right = 5;
          for (let vert = 0; vert < this.size; vert++) {
            for (let j = 0; j < 2; j++) {
              const x = right - j;
              const upward = (right + 1 & 2) == 0;
              const y = upward ? this.size - 1 - vert : vert;
              if (!this.isFunction[y][x] && i < data.length * 8) {
                this.modules[y][x] = getBit(data[i >>> 3], 7 - (i & 7));
                i++;
              }
            }
          }
        }
        assert(i == data.length * 8);
      }
      // XORs the codeword modules in this QR Code with the given mask pattern.
      // The function modules must be marked and the codeword bits must be drawn
      // before masking. Due to the arithmetic of XOR, calling applyMask() with
      // the same mask value a second time will undo the mask. A final well-formed
      // QR Code needs exactly one (not zero, two, etc.) mask applied.
      applyMask(mask) {
        if (mask < 0 || mask > 7)
          throw new RangeError("Mask value out of range");
        for (let y = 0; y < this.size; y++) {
          for (let x = 0; x < this.size; x++) {
            let invert;
            switch (mask) {
              case 0:
                invert = (x + y) % 2 == 0;
                break;
              case 1:
                invert = y % 2 == 0;
                break;
              case 2:
                invert = x % 3 == 0;
                break;
              case 3:
                invert = (x + y) % 3 == 0;
                break;
              case 4:
                invert = (Math.floor(x / 3) + Math.floor(y / 2)) % 2 == 0;
                break;
              case 5:
                invert = x * y % 2 + x * y % 3 == 0;
                break;
              case 6:
                invert = (x * y % 2 + x * y % 3) % 2 == 0;
                break;
              case 7:
                invert = ((x + y) % 2 + x * y % 3) % 2 == 0;
                break;
              default:
                throw new Error("Unreachable");
            }
            if (!this.isFunction[y][x] && invert)
              this.modules[y][x] = !this.modules[y][x];
          }
        }
      }
      // Calculates and returns the penalty score based on state of this QR Code's current modules.
      // This is used by the automatic mask choice algorithm to find the mask pattern that yields the lowest score.
      getPenaltyScore() {
        let result = 0;
        for (let y = 0; y < this.size; y++) {
          let runColor = false;
          let runX = 0;
          let runHistory = [0, 0, 0, 0, 0, 0, 0];
          for (let x = 0; x < this.size; x++) {
            if (this.modules[y][x] == runColor) {
              runX++;
              if (runX == 5)
                result += _QrCode.PENALTY_N1;
              else if (runX > 5)
                result++;
            } else {
              this.finderPenaltyAddHistory(runX, runHistory);
              if (!runColor)
                result += this.finderPenaltyCountPatterns(runHistory) * _QrCode.PENALTY_N3;
              runColor = this.modules[y][x];
              runX = 1;
            }
          }
          result += this.finderPenaltyTerminateAndCount(runColor, runX, runHistory) * _QrCode.PENALTY_N3;
        }
        for (let x = 0; x < this.size; x++) {
          let runColor = false;
          let runY = 0;
          let runHistory = [0, 0, 0, 0, 0, 0, 0];
          for (let y = 0; y < this.size; y++) {
            if (this.modules[y][x] == runColor) {
              runY++;
              if (runY == 5)
                result += _QrCode.PENALTY_N1;
              else if (runY > 5)
                result++;
            } else {
              this.finderPenaltyAddHistory(runY, runHistory);
              if (!runColor)
                result += this.finderPenaltyCountPatterns(runHistory) * _QrCode.PENALTY_N3;
              runColor = this.modules[y][x];
              runY = 1;
            }
          }
          result += this.finderPenaltyTerminateAndCount(runColor, runY, runHistory) * _QrCode.PENALTY_N3;
        }
        for (let y = 0; y < this.size - 1; y++) {
          for (let x = 0; x < this.size - 1; x++) {
            const color = this.modules[y][x];
            if (color == this.modules[y][x + 1] && color == this.modules[y + 1][x] && color == this.modules[y + 1][x + 1])
              result += _QrCode.PENALTY_N2;
          }
        }
        let dark = 0;
        for (const row of this.modules)
          dark = row.reduce((sum, color) => sum + (color ? 1 : 0), dark);
        const total = this.size * this.size;
        const k = Math.ceil(Math.abs(dark * 20 - total * 10) / total) - 1;
        assert(0 <= k && k <= 9);
        result += k * _QrCode.PENALTY_N4;
        assert(0 <= result && result <= 2568888);
        return result;
      }
      /*-- Private helper functions --*/
      // Returns an ascending list of positions of alignment patterns for this version number.
      // Each position is in the range [0,177), and are used on both the x and y axes.
      // This could be implemented as lookup table of 40 variable-length lists of integers.
      getAlignmentPatternPositions() {
        if (this.version == 1)
          return [];
        else {
          const numAlign = Math.floor(this.version / 7) + 2;
          const step = Math.floor((this.version * 8 + numAlign * 3 + 5) / (numAlign * 4 - 4)) * 2;
          let result = [6];
          for (let pos = this.size - 7; result.length < numAlign; pos -= step)
            result.splice(1, 0, pos);
          return result;
        }
      }
      // Returns the number of data bits that can be stored in a QR Code of the given version number, after
      // all function modules are excluded. This includes remainder bits, so it might not be a multiple of 8.
      // The result is in the range [208, 29648]. This could be implemented as a 40-entry lookup table.
      static getNumRawDataModules(ver) {
        if (ver < _QrCode.MIN_VERSION || ver > _QrCode.MAX_VERSION)
          throw new RangeError("Version number out of range");
        let result = (16 * ver + 128) * ver + 64;
        if (ver >= 2) {
          const numAlign = Math.floor(ver / 7) + 2;
          result -= (25 * numAlign - 10) * numAlign - 55;
          if (ver >= 7)
            result -= 36;
        }
        assert(208 <= result && result <= 29648);
        return result;
      }
      // Returns the number of 8-bit data (i.e. not error correction) codewords contained in any
      // QR Code of the given version number and error correction level, with remainder bits discarded.
      // This stateless pure function could be implemented as a (40*4)-cell lookup table.
      static getNumDataCodewords(ver, ecl) {
        return Math.floor(_QrCode.getNumRawDataModules(ver) / 8) - _QrCode.ECC_CODEWORDS_PER_BLOCK[ecl.ordinal][ver] * _QrCode.NUM_ERROR_CORRECTION_BLOCKS[ecl.ordinal][ver];
      }
      // Returns a Reed-Solomon ECC generator polynomial for the given degree. This could be
      // implemented as a lookup table over all possible parameter values, instead of as an algorithm.
      static reedSolomonComputeDivisor(degree) {
        if (degree < 1 || degree > 255)
          throw new RangeError("Degree out of range");
        let result = [];
        for (let i = 0; i < degree - 1; i++)
          result.push(0);
        result.push(1);
        let root = 1;
        for (let i = 0; i < degree; i++) {
          for (let j = 0; j < result.length; j++) {
            result[j] = _QrCode.reedSolomonMultiply(result[j], root);
            if (j + 1 < result.length)
              result[j] ^= result[j + 1];
          }
          root = _QrCode.reedSolomonMultiply(root, 2);
        }
        return result;
      }
      // Returns the Reed-Solomon error correction codeword for the given data and divisor polynomials.
      static reedSolomonComputeRemainder(data, divisor) {
        let result = divisor.map((_) => 0);
        for (const b of data) {
          const factor = b ^ result.shift();
          result.push(0);
          divisor.forEach((coef, i) => result[i] ^= _QrCode.reedSolomonMultiply(coef, factor));
        }
        return result;
      }
      // Returns the product of the two given field elements modulo GF(2^8/0x11D). The arguments and result
      // are unsigned 8-bit integers. This could be implemented as a lookup table of 256*256 entries of uint8.
      static reedSolomonMultiply(x, y) {
        if (x >>> 8 != 0 || y >>> 8 != 0)
          throw new RangeError("Byte out of range");
        let z = 0;
        for (let i = 7; i >= 0; i--) {
          z = z << 1 ^ (z >>> 7) * 285;
          z ^= (y >>> i & 1) * x;
        }
        assert(z >>> 8 == 0);
        return z;
      }
      // Can only be called immediately after a light run is added, and
      // returns either 0, 1, or 2. A helper function for getPenaltyScore().
      finderPenaltyCountPatterns(runHistory) {
        const n = runHistory[1];
        assert(n <= this.size * 3);
        const core = n > 0 && runHistory[2] == n && runHistory[3] == n * 3 && runHistory[4] == n && runHistory[5] == n;
        return (core && runHistory[0] >= n * 4 && runHistory[6] >= n ? 1 : 0) + (core && runHistory[6] >= n * 4 && runHistory[0] >= n ? 1 : 0);
      }
      // Must be called at the end of a line (row or column) of modules. A helper function for getPenaltyScore().
      finderPenaltyTerminateAndCount(currentRunColor, currentRunLength, runHistory) {
        if (currentRunColor) {
          this.finderPenaltyAddHistory(currentRunLength, runHistory);
          currentRunLength = 0;
        }
        currentRunLength += this.size;
        this.finderPenaltyAddHistory(currentRunLength, runHistory);
        return this.finderPenaltyCountPatterns(runHistory);
      }
      // Pushes the given value to the front and drops the last value. A helper function for getPenaltyScore().
      finderPenaltyAddHistory(currentRunLength, runHistory) {
        if (runHistory[0] == 0)
          currentRunLength += this.size;
        runHistory.pop();
        runHistory.unshift(currentRunLength);
      }
    };
    /*-- Constants and tables --*/
    // The minimum version number supported in the QR Code Model 2 standard.
    __publicField(_QrCode, "MIN_VERSION", 1);
    // The maximum version number supported in the QR Code Model 2 standard.
    __publicField(_QrCode, "MAX_VERSION", 40);
    // For use in getPenaltyScore(), when evaluating which mask is best.
    __publicField(_QrCode, "PENALTY_N1", 3);
    __publicField(_QrCode, "PENALTY_N2", 3);
    __publicField(_QrCode, "PENALTY_N3", 40);
    __publicField(_QrCode, "PENALTY_N4", 10);
    __publicField(_QrCode, "ECC_CODEWORDS_PER_BLOCK", [
      // Version: (note that index 0 is for padding, and is set to an illegal value)
      //0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40    Error correction level
      [-1, 7, 10, 15, 20, 26, 18, 20, 24, 30, 18, 20, 24, 26, 30, 22, 24, 28, 30, 28, 28, 28, 28, 30, 30, 26, 28, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30],
      // Low
      [-1, 10, 16, 26, 18, 24, 16, 18, 22, 22, 26, 30, 22, 22, 24, 24, 28, 28, 26, 26, 26, 26, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28],
      // Medium
      [-1, 13, 22, 18, 26, 18, 24, 18, 22, 20, 24, 28, 26, 24, 20, 30, 24, 28, 28, 26, 30, 28, 30, 30, 30, 30, 28, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30],
      // Quartile
      [-1, 17, 28, 22, 16, 22, 28, 26, 26, 24, 28, 24, 28, 22, 24, 24, 30, 28, 28, 26, 28, 30, 24, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30]
      // High
    ]);
    __publicField(_QrCode, "NUM_ERROR_CORRECTION_BLOCKS", [
      // Version: (note that index 0 is for padding, and is set to an illegal value)
      //0, 1, 2, 3, 4, 5, 6, 7, 8, 9,10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40    Error correction level
      [-1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 4, 4, 4, 4, 4, 6, 6, 6, 6, 7, 8, 8, 9, 9, 10, 12, 12, 12, 13, 14, 15, 16, 17, 18, 19, 19, 20, 21, 22, 24, 25],
      // Low
      [-1, 1, 1, 1, 2, 2, 4, 4, 4, 5, 5, 5, 8, 9, 9, 10, 10, 11, 13, 14, 16, 17, 17, 18, 20, 21, 23, 25, 26, 28, 29, 31, 33, 35, 37, 38, 40, 43, 45, 47, 49],
      // Medium
      [-1, 1, 1, 2, 2, 4, 4, 6, 6, 8, 8, 8, 10, 12, 16, 12, 17, 16, 18, 21, 20, 23, 23, 25, 27, 29, 34, 34, 35, 38, 40, 43, 45, 48, 51, 53, 56, 59, 62, 65, 68],
      // Quartile
      [-1, 1, 1, 2, 4, 4, 4, 5, 6, 8, 8, 11, 11, 16, 16, 18, 16, 19, 21, 25, 25, 25, 34, 30, 32, 35, 37, 40, 42, 45, 48, 51, 54, 57, 60, 63, 66, 70, 74, 77, 81]
      // High
    ]);
    let QrCode = _QrCode;
    qrcodegen2.QrCode = _QrCode;
    function appendBits(val, len, bb) {
      if (len < 0 || len > 31 || val >>> len != 0)
        throw new RangeError("Value out of range");
      for (let i = len - 1; i >= 0; i--)
        bb.push(val >>> i & 1);
    }
    function getBit(x, i) {
      return (x >>> i & 1) != 0;
    }
    function assert(cond) {
      if (!cond)
        throw new Error("Assertion error");
    }
    const _QrSegment = class _QrSegment {
      /*-- Constructor (low level) and fields --*/
      // Creates a new QR Code segment with the given attributes and data.
      // The character count (numChars) must agree with the mode and the bit buffer length,
      // but the constraint isn't checked. The given bit buffer is cloned and stored.
      constructor(mode, numChars, bitData) {
        this.mode = mode;
        this.numChars = numChars;
        this.bitData = bitData;
        if (numChars < 0)
          throw new RangeError("Invalid argument");
        this.bitData = bitData.slice();
      }
      /*-- Static factory functions (mid level) --*/
      // Returns a segment representing the given binary data encoded in
      // byte mode. All input byte arrays are acceptable. Any text string
      // can be converted to UTF-8 bytes and encoded as a byte mode segment.
      static makeBytes(data) {
        let bb = [];
        for (const b of data)
          appendBits(b, 8, bb);
        return new _QrSegment(_QrSegment.Mode.BYTE, data.length, bb);
      }
      // Returns a segment representing the given string of decimal digits encoded in numeric mode.
      static makeNumeric(digits) {
        if (!_QrSegment.isNumeric(digits))
          throw new RangeError("String contains non-numeric characters");
        let bb = [];
        for (let i = 0; i < digits.length; ) {
          const n = Math.min(digits.length - i, 3);
          appendBits(parseInt(digits.substring(i, i + n), 10), n * 3 + 1, bb);
          i += n;
        }
        return new _QrSegment(_QrSegment.Mode.NUMERIC, digits.length, bb);
      }
      // Returns a segment representing the given text string encoded in alphanumeric mode.
      // The characters allowed are: 0 to 9, A to Z (uppercase only), space,
      // dollar, percent, asterisk, plus, hyphen, period, slash, colon.
      static makeAlphanumeric(text) {
        if (!_QrSegment.isAlphanumeric(text))
          throw new RangeError("String contains unencodable characters in alphanumeric mode");
        let bb = [];
        let i;
        for (i = 0; i + 2 <= text.length; i += 2) {
          let temp = _QrSegment.ALPHANUMERIC_CHARSET.indexOf(text.charAt(i)) * 45;
          temp += _QrSegment.ALPHANUMERIC_CHARSET.indexOf(text.charAt(i + 1));
          appendBits(temp, 11, bb);
        }
        if (i < text.length)
          appendBits(_QrSegment.ALPHANUMERIC_CHARSET.indexOf(text.charAt(i)), 6, bb);
        return new _QrSegment(_QrSegment.Mode.ALPHANUMERIC, text.length, bb);
      }
      // Returns a new mutable list of zero or more segments to represent the given Unicode text string.
      // The result may use various segment modes and switch modes to optimize the length of the bit stream.
      static makeSegments(text) {
        if (text == "")
          return [];
        else if (_QrSegment.isNumeric(text))
          return [_QrSegment.makeNumeric(text)];
        else if (_QrSegment.isAlphanumeric(text))
          return [_QrSegment.makeAlphanumeric(text)];
        else
          return [_QrSegment.makeBytes(_QrSegment.toUtf8ByteArray(text))];
      }
      // Returns a segment representing an Extended Channel Interpretation
      // (ECI) designator with the given assignment value.
      static makeEci(assignVal) {
        let bb = [];
        if (assignVal < 0)
          throw new RangeError("ECI assignment value out of range");
        else if (assignVal < 1 << 7)
          appendBits(assignVal, 8, bb);
        else if (assignVal < 1 << 14) {
          appendBits(2, 2, bb);
          appendBits(assignVal, 14, bb);
        } else if (assignVal < 1e6) {
          appendBits(6, 3, bb);
          appendBits(assignVal, 21, bb);
        } else
          throw new RangeError("ECI assignment value out of range");
        return new _QrSegment(_QrSegment.Mode.ECI, 0, bb);
      }
      // Tests whether the given string can be encoded as a segment in numeric mode.
      // A string is encodable iff each character is in the range 0 to 9.
      static isNumeric(text) {
        return _QrSegment.NUMERIC_REGEX.test(text);
      }
      // Tests whether the given string can be encoded as a segment in alphanumeric mode.
      // A string is encodable iff each character is in the following set: 0 to 9, A to Z
      // (uppercase only), space, dollar, percent, asterisk, plus, hyphen, period, slash, colon.
      static isAlphanumeric(text) {
        return _QrSegment.ALPHANUMERIC_REGEX.test(text);
      }
      /*-- Methods --*/
      // Returns a new copy of the data bits of this segment.
      getData() {
        return this.bitData.slice();
      }
      // (Package-private) Calculates and returns the number of bits needed to encode the given segments at
      // the given version. The result is infinity if a segment has too many characters to fit its length field.
      static getTotalBits(segs, version) {
        let result = 0;
        for (const seg of segs) {
          const ccbits = seg.mode.numCharCountBits(version);
          if (seg.numChars >= 1 << ccbits)
            return Infinity;
          result += 4 + ccbits + seg.bitData.length;
        }
        return result;
      }
      // Returns a new array of bytes representing the given string encoded in UTF-8.
      static toUtf8ByteArray(str) {
        str = encodeURI(str);
        let result = [];
        for (let i = 0; i < str.length; i++) {
          if (str.charAt(i) != "%")
            result.push(str.charCodeAt(i));
          else {
            result.push(parseInt(str.substring(i + 1, i + 3), 16));
            i += 2;
          }
        }
        return result;
      }
    };
    /*-- Constants --*/
    // Describes precisely all strings that are encodable in numeric mode.
    __publicField(_QrSegment, "NUMERIC_REGEX", /^[0-9]*$/);
    // Describes precisely all strings that are encodable in alphanumeric mode.
    __publicField(_QrSegment, "ALPHANUMERIC_REGEX", /^[A-Z0-9 $%*+.\/:-]*$/);
    // The set of all legal characters in alphanumeric mode,
    // where each character value maps to the index in the string.
    __publicField(_QrSegment, "ALPHANUMERIC_CHARSET", "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ $%*+-./:");
    let QrSegment = _QrSegment;
    qrcodegen2.QrSegment = _QrSegment;
  })(qrcodegen || (qrcodegen = {}));
  ((qrcodegen2) => {
    let QrCode;
    ((QrCode2) => {
      const _Ecc = class _Ecc {
        // The QR Code can tolerate about 30% erroneous codewords
        /*-- Constructor and fields --*/
        constructor(ordinal, formatBits) {
          this.ordinal = ordinal;
          this.formatBits = formatBits;
        }
      };
      /*-- Constants --*/
      __publicField(_Ecc, "LOW", new _Ecc(0, 1));
      // The QR Code can tolerate about  7% erroneous codewords
      __publicField(_Ecc, "MEDIUM", new _Ecc(1, 0));
      // The QR Code can tolerate about 15% erroneous codewords
      __publicField(_Ecc, "QUARTILE", new _Ecc(2, 3));
      // The QR Code can tolerate about 25% erroneous codewords
      __publicField(_Ecc, "HIGH", new _Ecc(3, 2));
      let Ecc = _Ecc;
      QrCode2.Ecc = _Ecc;
    })(QrCode = qrcodegen2.QrCode || (qrcodegen2.QrCode = {}));
  })(qrcodegen || (qrcodegen = {}));
  ((qrcodegen2) => {
    let QrSegment;
    ((QrSegment2) => {
      const _Mode = class _Mode {
        /*-- Constructor and fields --*/
        constructor(modeBits, numBitsCharCount) {
          this.modeBits = modeBits;
          this.numBitsCharCount = numBitsCharCount;
        }
        /*-- Method --*/
        // (Package-private) Returns the bit width of the character count field for a segment in
        // this mode in a QR Code at the given version number. The result is in the range [0, 16].
        numCharCountBits(ver) {
          return this.numBitsCharCount[Math.floor((ver + 7) / 17)];
        }
      };
      /*-- Constants --*/
      __publicField(_Mode, "NUMERIC", new _Mode(1, [10, 12, 14]));
      __publicField(_Mode, "ALPHANUMERIC", new _Mode(2, [9, 11, 13]));
      __publicField(_Mode, "BYTE", new _Mode(4, [8, 16, 16]));
      __publicField(_Mode, "KANJI", new _Mode(8, [8, 10, 12]));
      __publicField(_Mode, "ECI", new _Mode(7, [0, 0, 0]));
      let Mode = _Mode;
      QrSegment2.Mode = _Mode;
    })(QrSegment = qrcodegen2.QrSegment || (qrcodegen2.QrSegment = {}));
  })(qrcodegen || (qrcodegen = {}));

  // The text a phone camera joins a Wi-Fi with: as wsoft_wifi_qr_text() in wsoft_qr.cpp.
  function wifiQrText(ssid, password) {
    const esc = (s) => s.replace(/[\;,:"]/g, (ch) => '\\' + ch);
    return password.length ? `WIFI:T:WPA;S:${esc(ssid)};P:${esc(password)};;` : `WIFI:T:nopass;S:${esc(ssid)};;`;
  }
  // The symbol, or null past version 10 (57 squares), the biggest the firmware makes.
  function qrOf(text) {
    const qr = qrcodegen.QrCode.encodeText(text, qrcodegen.QrCode.Ecc.LOW);
    return qr.size <= 57 ? qr : null;
  }


  // ---------- letters ----------
  // family, weight, size and letter spacing in layout units, first character and how many.
  const ROLES = [
    { name: 'TINY', family: 'Manrope', weight: 700, px: 11, track: 0.3, first: 32, count: 95 },
    { name: 'SMALL', family: 'Manrope', weight: 800, px: 13, track: 0.3, first: 32, count: 95 },
    { name: 'MID', family: 'Manrope', weight: 800, px: 18, track: 0, first: 32, count: 95 },
    { name: 'BIG', family: 'Manrope', weight: 800, px: 26, track: 0.4, first: 32, count: 59 },
    { name: 'HERO', family: 'Sora', weight: 800, px: 54, track: -1, first: 45, count: 13 },
    // The Full Colour screen: a bigger weight and a bigger Hi-Lo word.
    { name: 'HUGE', family: 'Sora', weight: 800, px: 76, track: -1.5, first: 45, count: 13 },
    { name: 'XL', family: 'Manrope', weight: 800, px: 34, track: 0.4, first: 32, count: 59 },
  ];
  const TINY = 0, SMALL = 1, MID = 2, BIG = 3, HERO = 4, HUGE = 5, XL = 6;
  const LEFT = 0, CENTER = 1, RIGHT = 2;

  // Rasterises one role at one scale with the browser's own font engine.
  function buildFont(roleIndex, scale) {
    const role = ROLES[roleIndex], px = Math.round(role.px * scale), size = px * 2 + 8;
    const c = document.createElement('canvas');
    c.width = size; c.height = size;
    const g = c.getContext('2d', { willReadFrequently: true });
    g.font = `${role.weight} ${px}px "${role.family}", "Segoe UI", sans-serif`;
    g.textBaseline = 'alphabetic';
    g.fillStyle = '#000';
    const base = Math.round(px * 1.45), ox = Math.round(px * 0.5);
    const font = { first: role.first, count: role.count, cap: 0, track: Math.round(role.track * scale), glyphs: [] };
    for (let i = 0; i < role.count; i++) {
      const ch = String.fromCharCode(role.first + i);
      g.clearRect(0, 0, size, size);
      g.fillText(ch, ox, base);
      const img = g.getImageData(0, 0, size, size).data;
      const a4 = (x, y) => Math.min(15, (img[(y * size + x) * 4 + 3] + 8) >> 4);
      let x0 = size, x1 = -1, y0 = size, y1 = -1;
      for (let y = 0; y < size; y++) for (let x = 0; x < size; x++) {
        if (a4(x, y)) { if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y; }
      }
      const adv = Math.max(0, rnd(g.measureText(ch).width + role.track * scale));
      if (x1 < 0) { font.glyphs.push({ w: 0, h: 0, dx: 0, dy: 0, adv, al: new Uint8Array(0) }); continue; }
      const w = x1 - x0 + 1, h = y1 - y0 + 1, al = new Uint8Array(w * h);
      for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) al[y * w + x] = a4(x0 + x, y0 + y);
      font.glyphs.push({ w, h, dx: x0 - ox, dy: y0 - base, adv, al });
    }
    // Text is centred on the height of a capital (a digit for the weight letters).
    const ref = font.glyphs[(role.first === 45 ? 48 : 72) - role.first];
    font.cap = -ref.dy;
    return font;
  }
  const buildFonts = (scale) => ROLES.map((_, i) => buildFont(i, scale));

  // Packed form for a file: per glyph w, h, dx, dy, adv and the coverage rows, 2 dots a byte.
  function packFont(font) {
    const glyphs = [], bytes = [];
    for (const gl of font.glyphs) {
      glyphs.push([bytes.length, gl.w, gl.h, gl.dx, gl.dy, gl.adv]);
      for (let y = 0; y < gl.h; y++) for (let x = 0; x < gl.w; x += 2) {
        bytes.push((gl.al[y * gl.w + x] << 4) | (x + 1 < gl.w ? gl.al[y * gl.w + x + 1] : 0));
      }
    }
    return { first: font.first, count: font.count, cap: font.cap, track: font.track, glyphs, bytes };
  }
  function unpackFont(p) {
    const font = { first: p.first, count: p.count, cap: p.cap, track: p.track, glyphs: [] };
    const bytes = p.bytes || Uint8Array.from(atob(p.b64), (ch) => ch.charCodeAt(0));
    for (const [off, w, h, dx, dy, adv] of p.glyphs) {
      const al = new Uint8Array(w * h), row = (w + 1) >> 1;
      for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
        const b = bytes[off + y * row + (x >> 1)];
        al[y * w + x] = x & 1 ? b & 15 : b >> 4;
      }
      font.glyphs.push({ w, h, dx, dy, adv, al });
    }
    return font;
  }

  // ---------- colours ----------
  const c565 = (hex) => ((parseInt(hex.slice(1, 3), 16) >> 3) << 11) | ((parseInt(hex.slice(3, 5), 16) >> 2) << 5) | (parseInt(hex.slice(5, 7), 16) >> 3);
  const mixHex = (a, b, t) => '#' + [1, 3, 5].map((i) => {
    const x = parseInt(a.slice(i, i + 2), 16), y = parseInt(b.slice(i, i + 2), 16);
    return Math.round(x + (y - x) * t).toString(16).padStart(2, '0');
  }).join('');
  // The Edge bench screen's colours (Weighsoft.Indicator.Edge packages/ui/src/theme.css and
  // operator.css). LOW is yellow, OK green, HIGH red: the same three as the Hi-Lo relays.
  const THEME_HEX = {
    dark: { bg: '#0b1620', panel: '#16273f', line: '#2b415c', ink: '#f5f8fa', soft: '#8fb8c8',
      ok: '#2fa46c', ok_ink: '#b7f0cd', wait: '#e2b84a', wait_ink: '#f3d48a', bad: '#dc5a5a', bad_ink: '#ffb4b4',
      chip_ok: mixHex('#0b1620', '#2fa46c', 0.18), chip_bad: mixHex('#0b1620', '#dc5a5a', 0.18),
      accent: '#2596be', btn: '#1e3654', btn_ink: '#f5f8fa', stop: '#c94545', pointer: '#f5f8fa',
      z_low: '#e2b84a', z_low_ink: '#1a2a33', z_ok: '#23965f', z_ok_ink: '#ffffff', z_high: '#c94545', z_high_ink: '#ffffff',
      bar: '#0f1e33', bar_line: '#24354d' },
    // Light mode follows the Weighsoft faceplate and brand (Rhyno, 22 Nov 2026): plate grey ground,
    // white cards and buttons, Bunting ink, slate second ink, the brand blue status bar, Curious
    // Deep accent, and the reserved status colours with their tints.
    light: { bg: '#E9EEF2', panel: '#FFFFFF', line: '#C9D2DA', ink: '#1B1446', soft: '#5A6270',
      ok: '#15803D', ok_ink: '#14532d', wait: '#B45309', wait_ink: '#7a3c06', bad: '#B60205', bad_ink: '#7f1d1d',
      chip_ok: '#DCFCE7', chip_bad: '#FEE2E2',
      accent: '#1174A8', btn: '#FFFFFF', btn_ink: '#1B1446', stop: '#B60205', pointer: '#1B1446',
      z_low: '#B45309', z_low_ink: '#ffffff', z_ok: '#15803D', z_ok_ink: '#ffffff', z_high: '#B60205', z_high_ink: '#ffffff',
      bar: '#1699D6', bar_line: '#1174A8' },
  };
  // The status bar is navy in dark mode and the brand blue in light mode: its inks are these.
  const BAR_HEX = { bg: '#0f1e33', line: '#24354d', ink: '#f5f8fa', mute: '#8fb8c8', dim: '#3a506b', ok: '#3dbe78', bad: '#ff8a8a', warn: '#f2c879' };
  const to565 = (o) => Object.fromEntries(Object.entries(o).map(([k, v]) => [k, c565(v)]));
  const THEME = { dark: to565(THEME_HEX.dark), light: to565(THEME_HEX.light) };
  const BAR = to565(BAR_HEX);
  const WHITE = 0xffff, DARK = c565('#1a2a33');

  function blend(bg, fg, a) {
    if (a >= 255) return fg;
    const ia = 255 - a;
    const r = Math.floor((((fg >> 11) & 31) * a + ((bg >> 11) & 31) * ia + 127) / 255);
    const g = Math.floor((((fg >> 5) & 63) * a + ((bg >> 5) & 63) * ia + 127) / 255);
    const b = Math.floor(((fg & 31) * a + (bg & 31) * ia + 127) / 255);
    return (r << 11) | (g << 5) | b;
  }

  // ---------- the drawing engine ----------
  // The box of a ring piece around its centre: the ends of the piece on both edges, and each
  // of the four extremes (right, down, left, up) the piece passes. [x0, y0, x1, y1], y down.
  function ringBox(R, I, ax, ay, bx, by) {
    let x0 = Infinity, y0 = Infinity, x1 = -Infinity, y1 = -Infinity;
    const add = (x, y) => { if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y; };
    const r = R + 1, i = I > 1 ? I - 1 : 0;
    add(ax * r, ay * r); add(bx * r, by * r); add(ax * i, ay * i); add(bx * i, by * i);
    for (const [dx, dy] of [[1, 0], [0, 1], [-1, 0], [0, -1]]) {
      if (ax * dy - ay * dx >= 0 && dx * by - dy * bx >= 0) add(dx * r, dy * r);
    }
    return [x0, y0, x1, y1];
  }

  class Canvas {
    constructor(W, H, sx, sy, fonts) {
      this.W = W; this.H = H; this.sx = sx; this.sy = sy; this.fonts = fonts;
      this.fb = new Uint16Array(W * H);
      this.c0 = 0; this.c1 = H;
    }
    // Only the layout lines y0 up to y1 are drawn from here on: a row never paints outside itself.
    clip(y0, y1) {
      this.c0 = Math.max(rnd(y0 * this.sy), 0); this.c1 = Math.min(rnd(y1 * this.sy), this.H);
    }
    put(px, py, c, a) {
      const i = py * this.W + px;
      this.fb[i] = blend(this.fb[i], c, a);
    }
    // x, y, w, h in layout units. r: corner radius in units; below 0 = fully rounded ends.
    rect(x, y, w, h, c, r) {
      const X0 = rnd(x * this.sx), Y0 = rnd(y * this.sy), X1 = rnd((x + w) * this.sx), Y1 = rnd((y + h) * this.sy);
      let R = r < 0 ? Math.min(X1 - X0, Y1 - Y0) / 2 : r * this.sy;
      if (R > (X1 - X0) / 2) R = (X1 - X0) / 2;
      if (R > (Y1 - Y0) / 2) R = (Y1 - Y0) / 2;
      for (let py = Math.max(Y0, this.c0); py < Math.min(Y1, this.c1); py++) {
        let cornerRow = false, cy = 0;
        if (py + 0.5 < Y0 + R) { cornerRow = true; cy = Y0 + R; } else if (py + 0.5 > Y1 - R) { cornerRow = true; cy = Y1 - R; }
        for (let px = Math.max(X0, 0); px < Math.min(X1, this.W); px++) {
          let a = 255;
          if (cornerRow) {
            let corner = false, cx = 0;
            if (px + 0.5 < X0 + R) { corner = true; cx = X0 + R; } else if (px + 0.5 > X1 - R) { corner = true; cx = X1 - R; }
            if (corner) {
              const dx = px + 0.5 - cx, dy = py + 0.5 - cy, cov = R - Math.sqrt(dx * dx + dy * dy) + 0.5;
              if (cov <= 0) continue;
              if (cov < 1) a = rnd(cov * 255);
            }
          }
          this.put(px, py, c, a);
        }
      }
    }
    disc(cx, cy, r, c) {
      const X = cx * this.sx, Y = cy * this.sy, R = r * this.sy;
      for (let py = Math.max(Math.floor(Y - R - 1), this.c0); py <= Math.min(Math.floor(Y + R + 1), this.c1 - 1); py++) {
        for (let px = Math.max(Math.floor(X - R - 1), 0); px <= Math.min(Math.floor(X + R + 1), this.W - 1); px++) {
          const dx = px + 0.5 - X, dy = py + 0.5 - Y, cov = R - Math.sqrt(dx * dx + dy * dy) + 0.5;
          if (cov <= 0) continue;
          this.put(px, py, c, cov < 1 ? rnd(cov * 255) : 255);
        }
      }
    }
    // A line with round ends, w thick (the tick and the arrows of the Hi-Lo word).
    line(x1, y1, x2, y2, w, c) {
      const AX = x1 * this.sx, AY = y1 * this.sy, BX = x2 * this.sx, BY = y2 * this.sy, Hw = w * this.sy / 2;
      const ex = BX - AX, ey = BY - AY, len2 = ex * ex + ey * ey;
      const top = Math.floor(Math.min(AY, BY) - Hw - 1), bottom = Math.floor(Math.max(AY, BY) + Hw + 1);
      const left = Math.floor(Math.min(AX, BX) - Hw - 1), right = Math.floor(Math.max(AX, BX) + Hw + 1);
      for (let py = Math.max(top, this.c0); py <= Math.min(bottom, this.c1 - 1); py++) {
        for (let px = Math.max(left, 0); px <= Math.min(right, this.W - 1); px++) {
          const qx = px + 0.5 - AX, qy = py + 0.5 - AY;
          let t = len2 > 0 ? (qx * ex + qy * ey) / len2 : 0;
          if (t < 0) t = 0; else if (t > 1) t = 1;
          const dx = qx - t * ex, dy = qy - t * ey, cov = Hw - Math.sqrt(dx * dx + dy * dy) + 0.5;
          if (cov <= 0) continue;
          this.put(px, py, c, cov < 1 ? rnd(cov * 255) : 255);
        }
      }
    }
    // A piece of a ring: radius r, w thick inwards, from the direction (ax, ay) clockwise to
    // (bx, by), less than half a turn. Directions are unit lengths, y down. A circle on every
    // panel: the radius scales with the height, like disc().
    ring(cx, cy, r, w, ax, ay, bx, by, c) {
      const X = cx * this.sx, Y = cy * this.sy, R = r * this.sy, I = R - w * this.sy;
      const far = (R + 1) * (R + 1), near = I > 1 ? (I - 1) * (I - 1) : 0;
      // Only the dots that can be on the piece are looked at (Rhyno, 22 Nov 2026: the dial was
      // sticky on the yellow board): the box of the piece, and on each line only the ring's own
      // two short stretches. Each limit has a dot to spare, and every dot still passes the same
      // test below, so the picture is the same dot for dot; only the work is less.
      const box = ringBox(R, I, ax, ay, bx, by);
      const top = Math.max(Math.floor(Y + box[1]) - 2, this.c0), bottom = Math.min(Math.floor(Y + box[3]) + 2, this.c1 - 1);
      const left = Math.max(Math.floor(X + box[0]) - 2, 0), right = Math.min(Math.floor(X + box[2]) + 2, this.W - 1);
      for (let py = top; py <= bottom; py++) {
        const ey = py + 0.5 - Y, ey2 = ey * ey;
        if (ey2 > far) continue;
        const out = Math.sqrt(far - ey2);
        const x0 = Math.max(Math.floor(X - out) - 1, left), x1 = Math.min(Math.floor(X + out) + 1, right);
        let gap0 = x1 + 1, gap1 = x1;  // the dots inside the hole, skipped
        if (ey2 < near) {
          const hole = Math.sqrt(near - ey2);
          gap0 = Math.ceil(X - hole + 0.5);
          gap1 = Math.floor(X + hole - 1.5);
        }
        for (let px = x0; px <= x1; px++) {
          if (px >= gap0 && px <= gap1) { px = gap1; continue; }
          const dx = px + 0.5 - X, dy = py + 0.5 - Y, d2 = dx * dx + dy * dy;
          if (d2 > far || d2 < near) continue;
          const d = Math.sqrt(d2);
          let cov = R - d + 0.5;
          const inner = d - I + 0.5, from = ax * dy - ay * dx + 0.5, to = dx * by - dy * bx + 0.5;
          if (inner < cov) cov = inner;
          if (from < cov) cov = from;
          if (to < cov) cov = to;
          if (cov <= 0) continue;
          this.put(px, py, c, cov < 1 ? rnd(cov * 255) : 255);
        }
      }
    }
    // A six-pointed star (two triangles), r = centre to a point. Edges by 4 x 4 samples a dot.
    star6(cx, cy, r, c) {
      const X = cx * this.sx, Y = cy * this.sy, R = r * this.sy;
      const inside = (x, y) => {
        const k = Math.sqrt(3) * Math.abs(x);
        return (y <= R / 2 && y + R >= k) || (y >= -R / 2 && R - y >= k);
      };
      for (let py = Math.max(Math.floor(Y - R - 1), this.c0); py <= Math.min(Math.floor(Y + R + 1), this.c1 - 1); py++) {
        for (let px = Math.max(Math.floor(X - R - 1), 0); px <= Math.min(Math.floor(X + R + 1), this.W - 1); px++) {
          let n = 0;
          for (let j = 0; j < 4; j++) {
            for (let i = 0; i < 4; i++) {
              if (inside(px + (i + 0.5) / 4 - X, py + (j + 0.5) / 4 - Y)) n++;
            }
          }
          if (n === 0) continue;
          this.put(px, py, c, n === 16 ? 255 : rnd(n * 255 / 16));
        }
      }
    }
    // Width in panel dots. Characters the font does not hold take no room.
    dots(str, role) {
      const f = this.fonts[role];
      let w = 0;
      for (let i = 0; i < str.length; i++) {
        const k = str.charCodeAt(i) - f.first;
        if (k >= 0 && k < f.count) w += f.glyphs[k].adv;
      }
      // The last letter's spacing is not part of the text.
      return w > 0 && w > f.track ? w - f.track : 0;
    }
    width(str, role) { return this.dots(str, role) / this.sx; }
    // The longest start of str that is no wider than max layout units.
    fit(str, role, max) {
      let n = str.length;
      while (n > 0 && this.width(str.slice(0, n), role) > max) n--;
      return str.slice(0, n);
    }
    // y is the middle of the capital letters. Returns the width in layout units.
    text(str, x, y, role, c, align) {
      const f = this.fonts[role], w = this.dots(str, role);
      let pen = rnd(x * this.sx);
      if (align === RIGHT) pen -= w; else if (align === CENTER) pen -= (w + 1) >> 1;
      const baseline = rnd(y * this.sy + f.cap / 2);
      for (let i = 0; i < str.length; i++) {
        const k = str.charCodeAt(i) - f.first;
        if (k < 0 || k >= f.count) continue;
        const gl = f.glyphs[k];
        for (let yy = 0; yy < gl.h; yy++) {
          const py = baseline + gl.dy + yy;
          if (py < this.c0 || py >= this.c1) continue;
          for (let xx = 0; xx < gl.w; xx++) {
            const px = pen + gl.dx + xx, al = gl.al[yy * gl.w + xx];
            if (al && px >= 0 && px < this.W) this.put(px, py, c, al * 17);
          }
        }
        pen += gl.adv;
      }
      return w / this.sx;
    }
  }

  // ---------- the screen model: every word and state the screen shows ----------
  const PAGE_LIVE = 0, PAGE_MENU = 1, PAGE_PIN = 2, PAGE_NO_PIN = 3, PAGE_WIFI = 4, PAGE_PACKER = 5, PAGE_FLOOR = 6, PAGE_HANDIN = 7;
  const TONE_SOFT = 0, TONE_OK = 1, TONE_WAIT = 2, TONE_BAD = 3;
  const SLOT_NONE = 0, SLOT_STOP = 1, SLOT_WAIT = 2, SLOT_WIFI = 3;
  const STAR_W = 20;  // the not-for-trade star (WSOFT_UI_STAR_W)
  const ZONE_NONE = 0, ZONE_LOW = 1, ZONE_OK = 2, ZONE_HIGH = 3;
  const LOOK_BTN = 0, LOOK_ON = 1, LOOK_ACCENT = 2, LOOK_PLAIN = 3, LOOK_BAD = 4;
  // The style of the live page: the classic rows, the whole screen in the Hi-Lo colour, or a dial.
  const STYLE_CLASSIC = 0, STYLE_COLOUR = 1, STYLE_DIAL = 2;

  // ---------- where things are (layout units) ----------
  // Tappable boxes: x, y, w, h. The firmware uses the same numbers for its taps.
  const BOX = {
    wifiBar: [0, 0, 150, 20], slot: [6, 22, 308, 40], connect: [160, 26, 100, 32], dismiss: [266, 26, 42, 32],
    gross: [8, 190, 104, 46], zero: [8, 190, 104, 46], menu: [120, 190, 72, 46], save: [200, 190, 112, 46],
    back: [164, 190, 148, 44], wide: [8, 190, 304, 44],
    stripSignin: [6, 22, 264, 38], stripAdd: [276, 22, 38, 18], stripMgr: [276, 42, 38, 18],
    pkrMgr: [8, 190, 60, 44], pkrOut: [74, 190, 88, 44], pkrPage: [168, 190, 66, 44], pkrBack: [240, 190, 72, 44],
    flrPick: [8, 46, 230, 44], flrNext: [244, 46, 68, 44], flrHandin: [8, 190, 148, 44],
    hiLostDec: [164, 46, 44, 42], hiLostInc1: [214, 46, 46, 42], hiLostInc5: [266, 46, 46, 42],
    hiReason: [8, 94, 304, 42],
    hiRetDec: [164, 142, 44, 42], hiRetInc1: [214, 142, 46, 42], hiRetInc10: [266, 142, 46, 42],
    hiClose: [8, 190, 192, 44], hiBack: [206, 190, 106, 44],
  };
  const tileBox = (i) => [i % 2 ? 164 : 8, 46 + (i >> 1) * 48, 148, 44];
  const stripBox = (i, count) => count <= 4 ? [6 + i * 67, 22, 63, 38] : [6 + (i % 4) * 67, 22 + (i >> 2) * 20, 63, 18];
  const FLR_ISSUE_X = [8, 85, 162, 239];
  const floorIssueBox = (i) => [FLR_ISSUE_X[i], 96, i === 3 ? 73 : 71, 44];
  const KEY_X = [8, 86, 164, 242];
  const keyBox = (col, row, cols, rows) => [KEY_X[col], 46 + row * 48, 72 * cols + 6 * (cols - 1), 44 * rows + 4 * (rows - 1)];

  const tone = (T, t) => (t === TONE_OK ? T.ok_ink : t === TONE_WAIT ? T.wait_ink : t === TONE_BAD ? T.bad_ink : T.soft);
  const dot = (T, t) => (t === TONE_OK ? T.ok : t === TONE_WAIT ? T.wait : t === TONE_BAD ? T.bad : T.line);
  const barTone = (t) => (t === TONE_OK ? BAR.ok : t === TONE_WAIT ? BAR.warn : t === TONE_BAD ? BAR.bad : BAR.mute);

  // ---------- the live page, row by row ----------
  function paintBar(c, m, bg, line) {
    c.rect(0, 0, 320, 20, bg, 0);
    c.rect(0, 19, 320, 1, line, 0);
    for (let i = 0; i < 4; i++) {
      const h = 4 + i * 3;
      c.rect(8 + i * 5, 15 - h, 3, h, m.wifi_up && i < m.wifi_bars ? BAR.ok : BAR.dim, 0);
    }
    // The address is never cut: a cut address is another address. When the bar is too full,
    // the Hub's words give way and only its dot tells its state.
    const full = 32 + c.width(m.ip, SMALL) <= 312 - c.width(m.link, SMALL) - 20 - c.width(m.hub, SMALL) - 16.5;
    let x = 312;
    x -= c.text(m.link, x, 10, SMALL, m.link_tone === TONE_OK ? BAR.ink : barTone(m.link_tone), RIGHT);
    c.disc(x - 7, 10, 3.5, barTone(m.link_tone));
    x -= 20;
    x -= c.text(full ? m.hub : 'HUB', x, 10, SMALL, m.hub_tone === TONE_OK ? BAR.ink : barTone(m.hub_tone), RIGHT);
    c.disc(x - 7, 10, 3.5, barTone(m.hub_tone));
    c.text(m.ip, 32, 10, SMALL, m.wifi_up ? BAR.ink : BAR.bad, LEFT);
  }

  // The plate beside the audit counter. Its limits are never cut: a cut number would be a
  // wrong number. A long SA number is cut and marked with dots. If even the limits do not
  // fit, whole words only, marked too.
  function plateLine(c, sa, limits, room) {
    if (!sa.length && !limits.length) return '';
    const tail = '   ' + limits;
    if (c.width(sa + tail, TINY) <= room) return sa + tail;
    const short = c.fit(sa, TINY, room - c.width('...' + tail, TINY));
    if (short.length > 3) return short + '...' + tail;
    if (c.width(limits, TINY) <= room) return limits;
    let cut = limits;
    while (cut.length && c.width(cut + ' ...', TINY) > room) cut = cut.slice(0, Math.max(0, cut.lastIndexOf(' ')));
    return cut + ' ...';
  }

  // The band over the trade row: the Wi-Fi alert or a save notice. False when there is none.
  function paintSlot(c, m, T) {
    if (m.slot === SLOT_WIFI) {
      c.rect(6, 22, 308, 40, T.z_low, 8);
      c.text('WI-FI IS OFF', 18, 42, MID, T.z_low_ink, LEFT);
      c.rect(160, 26, 100, 32, DARK, 6);
      c.text('CONNECT', 210, 42, SMALL, WHITE, CENTER);
      c.rect(266, 26, 42, 32, DARK, 6);
      c.rect(267.5, 27.5, 39, 29, T.z_low, 5);
      c.text('X', 287, 42, MID, T.z_low_ink, CENTER);
      return true;
    }
    if (m.slot !== SLOT_NONE) {
      const stop = m.slot === SLOT_STOP, ink = stop ? WHITE : T.z_low_ink;
      c.rect(6, 22, 308, 40, stop ? T.stop : T.z_low, 8);
      if (c.width(m.slot_title, BIG) <= 292) c.text(m.slot_title, 160, 34, BIG, ink, CENTER);
      else c.text(c.fit(m.slot_title, MID, 296), 160, 34, MID, ink, CENTER);
      c.text(c.fit(m.slot_detail, SMALL, 296), 160, 53, SMALL, ink, CENTER);
      return true;
    }
    return false;
  }

  function paintStrip(c, m, btn, btnInk, soft, on, onInk, stop, accent) {
    if (!m.packer_on) return false;
    c.rect(276, 22, 38, 18, accent, 5);
    c.text('+', 295, 31, MID, WHITE, CENTER);
    c.rect(276, 42, 38, 18, btn, 5);
    c.text('MGR', 295, 51, TINY, btnInk, CENTER);
    if (m.strip_count === 0) {
      c.rect(6, 22, 264, 38, btn, 6);
      c.text('TAP TO SIGN IN', 138, 41, SMALL, btnInk, CENTER);
      return true;
    }
    const n = m.strip_count < 8 ? m.strip_count : 8;
    for (let i = 0; i < n; i++) {
      const e = m.strip[i], box = stripBox(i, n);
      const fill = e.active ? (e.remaining <= 0 ? stop : on) : btn;
      const ink = e.active ? (e.remaining <= 0 ? WHITE : onInk) : btnInk;
      const sub = e.active ? ink : soft;
      if (n <= 4) {
        c.rect(box[0], box[1], box[2], box[3], fill, 6);
        c.text(c.fit(e.name, TINY, box[2] - 8), box[0] + box[2] / 2, box[1] + 11, TINY, ink, CENTER);
        let cnt = e.remaining + ' ' + m.pack_unit;
        if (c.width(cnt, TINY) > box[2] - 6) cnt = String(e.remaining);
        c.text(c.fit(cnt, TINY, box[2] - 6), box[0] + box[2] / 2, box[1] + 27, TINY, sub, CENTER);
      } else {
        c.rect(box[0], box[1], box[2], box[3], fill, 5);
        const cnt = String(e.remaining);
        const cw = c.text(cnt, box[0] + box[2] - 4, box[1] + 9, TINY, sub, RIGHT);
        c.text(c.fit(e.name, TINY, box[2] - cw - 10), box[0] + 4, box[1] + 9, TINY, ink, LEFT);
      }
    }
    return true;
  }

  function paintTop(c, m, T) {
    c.rect(0, 20, 320, 42, T.bg, 0);
    if (paintSlot(c, m, T)) return;
    if (paintStrip(c, m, T.btn, T.btn_ink, T.soft, T.ok, WHITE, T.stop, T.accent)) return;
    // Not for trade: a small six-pointed star instead of the words (Rhyno, 14 Nov 2026).
    let w = STAR_W;
    if (m.trade_ok) {
      const chip = 'TRADE CHECKS ON';
      w = c.width(chip, SMALL) + 14;
      c.rect(8, 24, w, 17, T.ok, 4);
      c.rect(9, 25, w - 2, 15, T.chip_ok, 3);
      c.text(chip, 8 + w / 2, 32.5, SMALL, T.ok_ink, CENTER);
    } else {
      c.star6(8 + w / 2, 32.5, 9, T.bad);
    }
    const sw = c.text(m.steady, 312, 32.5, SMALL, tone(T, m.steady_tone), RIGHT);
    c.disc(312 - sw - 8, 32.5, 4, dot(T, m.steady_tone));
    c.text(c.fit(m.reason, TINY, 312 - sw - 20 - (8 + w + 7)), 8 + w + 7, 32.5, TINY, tone(T, m.reason_tone), LEFT);
    const aw = c.text(m.audit, 312, 52, TINY, T.soft, RIGHT);
    c.text(plateLine(c, m.plate_sa, m.plate_limits, 312 - aw - 8 - 10), 10, 52, TINY, T.soft, LEFT);
  }

  // The weight panel takes the colour of the Hi-Lo zone the relays are in: yellow LOW, green
  // OK, red HIGH. No zone (no product, empty scale, no signal): the plain background.
  function paintWeight(c, m, T) {
    c.rect(0, 62, 320, 60, T.bg, 0);
    let ink = m.live ? T.ink : T.soft, soft = T.soft;
    if (m.zone !== ZONE_NONE) {
      c.rect(6, 64, 308, 56, m.zone === ZONE_LOW ? T.z_low : m.zone === ZONE_OK ? T.z_ok : T.z_high, 8);
      ink = soft = m.zone === ZONE_LOW ? T.z_low_ink : m.zone === ZONE_OK ? T.z_ok_ink : T.z_high_ink;
    }
    c.text(m.label, 14, 72, TINY, soft, LEFT);
    c.text(m.weight, 268, 95, c.width(m.weight, HERO) <= 250 ? HERO : BIG, ink, RIGHT);
    c.text(m.unit, 274, 106, MID, soft, LEFT);
  }

  function paintHilo(c, m, T) {
    c.rect(0, 122, 320, 66, T.bg, 0);
    c.disc(16, 137, 5, dot(T, m.word_tone));
    const ww = c.text(m.word, 28, 137, m.product_on ? BIG : MID, tone(T, m.word_tone), LEFT);
    // What is left of the line for the product, right of the word.
    const room = 310 - (28 + ww + 10);
    const bx = 10, bw = 300, by = 157, bh = 12;
    if (!m.product_on) {
      c.text(c.fit(m.target, TINY, room), 310, 137, TINY, T.soft, RIGHT);
      c.rect(bx, by, bw, bh, T.line, -1);
      return;
    }
    c.text(c.fit(m.product, SMALL, room), 310, 129.5, SMALL, T.ink, RIGHT);
    c.text(c.fit(m.target, TINY, room), 310, 143, TINY, T.soft, RIGHT);
    // The bar: LOW, OK and HIGH. The limits sit 6/22 and 16/22 along it, as on the Edge.
    const lo = bx + bw * 6 / 22, hi = bx + bw * 16 / 22;
    c.rect(bx, by, bw, bh, T.bad, -1);
    c.rect(bx, by, lo - bx + bh, bh, T.wait, -1);
    c.rect(lo, by, hi - lo, bh, T.ok, 0);
    c.text(m.low, lo, 181, TINY, T.soft, CENTER);
    c.text(m.high, hi, 181, TINY, T.soft, CENTER);
    if (m.pointer < 0) return;
    let mx = bx + bw * m.pointer / 1000;
    if (mx < bx + 4) mx = bx + 4;
    if (mx > bx + bw - 4) mx = bx + bw - 4;
    c.rect(mx - 6, by - 7, 12, bh + 14, T.bg, -1);
    c.rect(mx - 4, by - 5, 8, bh + 10, T.pointer, -1);
  }

  function paintBottom(c, m, T) {
    c.rect(0, 188, 320, 52, T.bg, 0);
    if (m.zero_btn) {
      // A board that weighs itself (load cell): ZERO takes the place of the GROSS read-out
      // (with no tare on, gross is the big number anyway).
      c.rect(8, 190, 104, 46, T.btn, 8);
      c.text('ZERO', 60, 206, MID, T.btn_ink, CENTER);
      if (c.width(m.zero_line, SMALL) <= 96) c.text(m.zero_line, 60, 225, SMALL, T.btn_ink, CENTER);
      else c.text(c.fit(m.zero_line, TINY, 96), 60, 225, TINY, T.btn_ink, CENTER);
    } else {
      c.rect(8, 190, 104, 46, T.line, 8);
      c.rect(9, 191, 102, 44, T.panel, 7);
      c.text('GROSS', 17, 202, TINY, T.soft, LEFT);
      if (c.width(m.gross, MID) <= 88) c.text(m.gross, 17, 221, MID, m.live ? T.ink : T.soft, LEFT);
      else c.text(c.fit(m.gross, SMALL, 88), 17, 221, SMALL, m.live ? T.ink : T.soft, LEFT);
    }
    c.rect(120, 190, 72, 46, T.btn, 8);
    for (let i = 0; i < 3; i++) c.rect(144, 200 + i * 6, 24, 3, T.btn_ink, 1);
    c.text('MENU', 156, 226, SMALL, T.btn_ink, CENTER);
    c.rect(200, 190, 112, 46, m.save_look === LOOK_ON ? T.ok : m.save_look === LOOK_BAD ? T.stop : T.btn, 8);
    const ink = m.save_look === LOOK_BTN ? T.btn_ink : WHITE;
    c.text('SAVE', 256, 206, MID, ink, CENTER);
    if (c.width(m.save_line, SMALL) <= 104) c.text(m.save_line, 256, 225, SMALL, ink, CENTER);
    else c.text(c.fit(m.save_line, TINY, 104), 256, 225, TINY, ink, CENTER);
  }

  // ---------- the Hi-Lo word's sign: a tick, or the way to go: an arrow up (too low, add
  // more) or down (too high, remove some) (Rhyno, 22 Nov 2026) ----------
  function paintSign(c, zone, x, y, ink) {
    if (zone === ZONE_OK) {
      c.line(x - 8, y, x - 2.5, y + 5.5, 4, ink);
      c.line(x - 2.5, y + 5.5, x + 8, y - 6, 4, ink);
    } else if (zone === ZONE_LOW) {
      c.line(x - 7.5, y + 4, x, y - 4.5, 4, ink);
      c.line(x, y - 4.5, x + 7.5, y + 4, 4, ink);
    } else {
      c.line(x - 7.5, y - 4, x, y + 4.5, 4, ink);
      c.line(x, y + 4.5, x + 7.5, y - 4, 4, ink);
    }
  }
  // The plate and the audit counter belong on the screen when there is a plate or the trade checks are on.
  const plateOn = (m) => m.trade_ok || m.plate_sa.length > 0 || m.plate_limits.length > 0;

  // ---------- Two looks share one layout: the word in a pill, a slim limits bar ----------
  // Light mode is the faceplate look (Rhyno, 22 Nov 2026: the box's plate is light grey-white
  // with a red swoosh): plate grey, the brand's blue bar, navy letters, a thin red strip by the
  // weight, the word in a pill of the zone's colour. Full Colour is the bright look (Rhyno, same
  // day: "make the colours brighter"): the whole screen in a vivid zone colour, the word in a
  // white (or navy) pill. With no zone (no product, empty scale, no signal) both keep their own
  // look, with a calm colour in place of the zone's (Rhyno, 27 Nov 2026: the Zero, Waiting and No
  // signal screens must follow the theme too).
  const PLATE = c565('#E9EEF2'), NAVY = c565('#1B1446'), SLATE = c565('#5A6270');
  const PLATE_LINE = c565('#C9D2DA'), SKY = c565('#1699D6'), SWOOSH = c565('#E4243B');
  // Full strength (Rhyno, 22 Nov 2026: "nice and bright", Ferrari red, no mustard).
  const VIVID_LOW = c565('#FF8C00'), VIVID_OK = c565('#00C853'), VIVID_HIGH = c565('#FF2800'), NIGHT = c565('#120D36');
  // Full Colour is "mini Edge" (Rhyno, 22 Nov 2026): the Edge Touch look. Deck navy fading down, a
  // navy status bar with a teal line, the weight floating with no box and a thick zone outline, the
  // word in black on a pill of the zone colour, glass buttons with a cyan edge and a blue SAVE.
  const AUR_TOP = c565('#0d1b2a'), AUR_LOW = c565('#0b1420'), AUR_SOFT = c565('#a9c4d4'), EDGE_ON = c565('#2596be'), EDGE_TEAL = c565('#0e8a7d');
  const AUR_BTN = c565('#13212f'), AUR_LINE = c565('#3f7f98'), AUR_BAR = c565('#0f1e33'), INK0 = c565('#0B0D10');
  // The ground: flat, or Aurora's fade in 6-line steps (y 20 is the top colour, y 240 the bottom).
  function ground(c, P, y0, h) {
    if (!P.grad) { c.rect(0, y0, 320, h, P.bg, 0); return; }
    for (let y = y0; y < y0 + h; y += 6) c.rect(0, y, 320, Math.min(6, y0 + h - y), blend(AUR_TOP, AUR_LOW, Math.floor((y - 20) * 255 / 220)), 0);
  }
  function colourSet(m, T) {
    const low = m.zone === ZONE_LOW, ok = m.zone === ZONE_OK, none = m.zone === ZONE_NONE;
    if (m.style !== STYLE_COLOUR) {
      const z = none ? SLATE : low ? VIVID_LOW : ok ? VIVID_OK : VIVID_HIGH;
      const z_ink = low && !none ? NIGHT : WHITE;
      return { bg: PLATE, ink: NAVY, soft: SLATE, shade: PLATE_LINE, btn: WHITE, btn_ink: NAVY, btn_soft: SLATE, bar: SKY, on: NAVY, on_ink: WHITE, bar_line: SKY,
        grad: false, band: false, card: false, border: false, btn_line: PLATE_LINE, w_bg: PLATE, w_ink: NAVY, w_soft: SLATE, strip: SWOOSH,
        pill: z, pill_ink: z_ink, out: blend(PLATE, VIVID_LOW, 130), mid: blend(PLATE, VIVID_OK, 130), over: blend(PLATE, VIVID_HIGH, 130), dot: z, mark: NAVY, m_dot: z };
    }
    const z = none ? AUR_LINE : low ? VIVID_LOW : ok ? VIVID_OK : VIVID_HIGH, bg = blend(AUR_TOP, AUR_LOW, 174);
        return { bg, grad: true, ink: WHITE, soft: AUR_SOFT, shade: blend(bg, WHITE, 30), btn: AUR_BTN, btn_ink: WHITE, btn_soft: AUR_SOFT, bar: AUR_BAR, bar_line: EDGE_TEAL, on: EDGE_ON, on_ink: WHITE,
      band: false, card: true, border: true, btn_line: AUR_LINE, w_bg: AUR_BTN, w_ink: WHITE, w_soft: AUR_SOFT, strip: z,
      pill: z, pill_ink: none ? WHITE : INK0, out: blend(bg, VIVID_LOW, 110), mid: blend(bg, VIVID_OK, 110), over: blend(bg, VIVID_HIGH, 110), dot: z, mark: WHITE, m_dot: z };
  }
  // Light mode on the live page draws with these looks too.
  const plateLook = (m, style) => style === STYLE_CLASSIC && !m.dark;

  function paintTopColour(c, m, T) {
    const P = colourSet(m, T);
    ground(c, P, 20, 42);
    if (m.slot === SLOT_WIFI) {
      c.rect(6, 22, 308, 40, P.btn, 8);
      c.text('WI-FI IS OFF', 18, 42, MID, P.btn_ink, LEFT);
      c.rect(160, 26, 100, 32, P.on, 6);
      c.text('CONNECT', 210, 42, SMALL, P.on_ink, CENTER);
      c.rect(266, 26, 42, 32, P.btn_ink, 6);
      c.rect(267.5, 27.5, 39, 29, P.btn, 5);
      c.text('X', 287, 42, MID, P.btn_ink, CENTER);
      return;
    }
    if (m.slot !== SLOT_NONE) {
      const stop = m.slot === SLOT_STOP, sk = stop ? WHITE : P.btn_ink;
      c.rect(6, 22, 308, 40, stop ? T.stop : P.btn, 8);
      if (c.width(m.slot_title, BIG) <= 292) c.text(m.slot_title, 160, 34, BIG, sk, CENTER);
      else c.text(c.fit(m.slot_title, MID, 296), 160, 34, MID, sk, CENTER);
      c.text(c.fit(m.slot_detail, SMALL, 296), 160, 53, SMALL, sk, CENTER);
      return;
    }
    if (paintStrip(c, m, P.btn, P.btn_ink, P.btn_soft, P.on, P.on_ink, T.stop, P.on)) return;
    let w = STAR_W;
    if (m.trade_ok) {
      const chip = 'TRADE CHECKS ON';
      w = c.width(chip, SMALL) + 14;
      c.rect(8, 24, w, 17, P.btn, 4);
      c.text(chip, 8 + w / 2, 32.5, SMALL, P.btn_ink, CENTER);
    } else {
      c.star6(8 + w / 2, 32.5, 9, P.soft);
    }
    const sw = c.text(m.steady, 312, 32.5, SMALL, P.soft, RIGHT);
    c.disc(312 - sw - 8, 32.5, 4, m.zone === ZONE_NONE ? dot(T, m.steady_tone) : P.dot);
    c.text(c.fit(m.reason, TINY, 312 - sw - 20 - (8 + w + 7)), 8 + w + 7, 32.5, TINY, P.soft, LEFT);
    if (plateOn(m)) {
      const aw = c.text(m.audit, 312, 52, TINY, P.soft, RIGHT);
      c.text(plateLine(c, m.plate_sa, m.plate_limits, 312 - aw - 8 - 10), 10, 52, TINY, P.soft, LEFT);
      return;
    }
    const tw = c.text(m.target, 312, 52, SMALL, P.soft, RIGHT);
    c.text(c.fit(m.product, MID, 312 - tw - 12 - 10), 10, 51, MID, P.ink, LEFT);
  }

  // Where the outline copies of the weight go: 3 px all round.
  const OUTLINE = [[-3, 0], [3, 0], [0, -3], [0, 3], [-2, -2], [2, -2], [-2, 2], [2, 2]];
  function paintWeightColour(c, m, T) {
    const P = colourSet(m, T);
    ground(c, P, 62, 60);
    // Mini Edge: the weight floats on the ground, no box (Rhyno, 22 Nov 2026).
    if (!P.card && !P.band) c.rect(0, 64, 4, 56, P.strip, 0);
    // No weight coming in (no zone then): the soft colour, never a bright old number.
    const ink = m.zone === ZONE_NONE && !m.live ? P.w_soft : P.w_ink, soft = P.w_soft;
    // Mini Edge: big numbers floating on the ground.
    if (P.card) {
      c.text(m.label, 302, 73, TINY, soft, RIGHT);
      // Big numbers with a thick outline in the full zone colour (Rhyno, 22 Nov 2026: "as big as
      // under range", outline "thicker", "brighter").
      const huge = c.width(m.weight, HUGE) <= 256;
      const role = huge ? HUGE : c.width(m.weight, HERO) <= 236 ? HERO : BIG, x = huge ? 280 : 264, y = huge ? 92 : 94;
      for (const [dx, dy] of OUTLINE) c.text(m.weight, x + dx, y + dy, role, P.strip, RIGHT);
      c.text(m.weight, x, y, role, ink, RIGHT);
      c.text(m.unit, x + 6, huge ? 109 : 106, MID, soft, LEFT);
      return;
    }
    if (c.width(m.label, TINY) <= 24 && c.width(m.weight, HUGE) <= 270) {
      c.text(m.label, 306, 74, TINY, soft, RIGHT);
      c.text(m.weight, 280, 92, HUGE, ink, RIGHT);
      c.text(m.unit, 286, 109, MID, soft, LEFT);
      return;
    }
    c.text(m.label, 16, 74, TINY, soft, LEFT);
    c.text(m.weight, 268, 95, c.width(m.weight, HERO) <= 250 ? HERO : BIG, ink, RIGHT);
    c.text(m.unit, 274, 106, MID, soft, LEFT);
  }

  function paintHiloColour(c, m, T) {
    const P = colourSet(m, T);
    ground(c, P, 122, 66);
    // The word and what to do in a pill of the zone's own colour.
    const words = m.hint ? m.word + '  ' + m.hint : m.word;
    // No zone: no tick or arrow, so the pill is only the words.
    const none = m.zone === ZONE_NONE, pad = none ? 28 : 52;
    let role = BIG;
    if (c.width(words, BIG) + pad > 304) role = MID;
    if (role === MID && c.width(words, MID) + pad > 304) role = SMALL;
    const wy = plateOn(m) ? 139 : 143;
    const pw = c.width(words, role) + pad, px = 160 - pw / 2;
    // The band is as tall as the pill when the plate needs its line under it.
    if (P.band) { const bh = plateOn(m) ? 28 : 34; c.rect(0, wy - bh / 2, 320, bh, P.pill, 0); }
    else {
      if (P.card) c.rect(px - 4, wy - 18, pw + 8, 36, blend(P.bg, P.pill, 70), -1);
      c.rect(px, wy - 14, pw, 28, P.pill, -1);
    }
    if (!none) paintSign(c, m.zone, px + 23, wy, P.pill_ink);
    c.text(words, px + (none ? 14 : 38), wy, role, P.pill_ink, LEFT);
    if (plateOn(m)) c.text(c.fit(m.product + '   ' + m.target, SMALL, 300), 160, 160, SMALL, P.soft, CENTER);
    // The limits as three soft bands, and the marker. No product: one plain bar.
    const bx = 14, bw = 292, by = 168, bh = 6;
    if (!m.product_on) { c.rect(bx, by, bw, bh, P.shade, -1); return; }
    const lo = bx + bw * 6 / 22, hi = bx + bw * 16 / 22;
    if (P.card) {
      // Aurora: forty short segments, and the marker a white bar.
      const sw = bw / 40;
      for (let i = 0; i < 40; i++) {
        const t = (i + 0.5) / 40;
        c.rect(bx + i * sw, by, sw - 2, bh, t < 6 / 22 ? P.out : t < 16 / 22 ? P.mid : P.over, 0);
      }
    } else {
      c.rect(bx, by, bw, bh, P.shade, -1);
      c.rect(bx, by, lo - bx, bh, P.out, -1);
      c.rect(lo, by, hi - lo, bh, P.mid, 0);
      c.rect(hi, by, bx + bw - hi, bh, P.over, -1);
    }
    c.text(m.low, lo, 182, TINY, P.soft, CENTER);
    c.text(m.high, hi, 182, TINY, P.soft, CENTER);
    if (m.pointer < 0) return;
    let mx = bx + bw * m.pointer / 1000;
    if (mx < bx + 7) mx = bx + 7;
    if (mx > bx + bw - 7) mx = bx + bw - 7;
    if (P.card) { c.rect(mx - 3.5, by - 6, 7, bh + 12, P.bg, 2); c.rect(mx - 2.5, by - 5, 5, bh + 10, P.mark, 2); return; }
    c.disc(mx, by + bh / 2, 8, P.bg);
    c.disc(mx, by + bh / 2, 6.5, P.mark);
    c.disc(mx, by + bh / 2, 3, P.m_dot);
  }

  function paintBottomColour(c, m, T) {
    const P = colourSet(m, T);
    ground(c, P, 188, 52);
    if (P.border) c.rect(7, 189, 106, 48, P.btn_line, 9);
    c.rect(8, 190, 104, 46, P.btn, 8);
    if (m.zero_btn) {
      c.text('ZERO', 60, 206, MID, P.btn_ink, CENTER);
      if (c.width(m.zero_line, SMALL) <= 96) c.text(m.zero_line, 60, 225, SMALL, P.btn_soft, CENTER);
      else c.text(c.fit(m.zero_line, TINY, 96), 60, 225, TINY, P.btn_soft, CENTER);
    } else {
      c.text('GROSS', 17, 202, TINY, P.btn_soft, LEFT);
      if (c.width(m.gross, MID) <= 88) c.text(m.gross, 17, 221, MID, P.btn_ink, LEFT);
      else c.text(c.fit(m.gross, SMALL, 88), 17, 221, SMALL, P.btn_ink, LEFT);
    }
    if (P.border) c.rect(119, 189, 74, 48, P.btn_line, 9);
    c.rect(120, 190, 72, 46, P.btn, 8);
    for (let i = 0; i < 3; i++) c.rect(144, 200 + i * 6, 24, 3, P.btn_ink, 1);
    c.text('MENU', 156, 226, SMALL, P.btn_ink, CENTER);
    const on = m.save_look === LOOK_ON, bad = m.save_look === LOOK_BAD;
    c.rect(200, 190, 112, 46, on ? P.on : bad ? T.stop : P.btn, 8);
    const ink = on ? P.on_ink : bad ? WHITE : P.btn_ink;
    c.text('SAVE', 256, 206, MID, ink, CENTER);
    if (c.width(m.save_line, SMALL) <= 104) c.text(m.save_line, 256, 225, SMALL, ink, CENTER);
    else c.text(c.fit(m.save_line, TINY, 104), 256, 225, TINY, ink, CENTER);
  }

  // ---------- Dial: the Hi-Lo bar bent into a gauge over the weight ----------
  const DIAL_X = 160, DIAL_Y = 176, DIAL_R = 152, DIAL_W = 11;
  // The direction from the dial's centre for a place 0..1000 along it: from the left end over
  // the top to the right end. Square roots only, so a PC and a board find the same dot.
  function dialDir(p) {
    const ex = 0.9703, ey = -0.2419;
    let vx, vy;
    if (p < 500) { const u = p / 500; vx = -ex + ex * u; vy = ey + (-1 - ey) * u; }
    else { const u = (p - 500) / 500; vx = ex * u; vy = -1 + (ey + 1) * u; }
    const n = Math.sqrt(vx * vx + vy * vy);
    return [vx / n, vy / n];
  }
  // The arc, the two limits and the marker. Three rows share it: each paints its own part.
  function paintDial(c, m, T) {
    const a = dialDir(0), lo = dialDir(6000 / 22), hi = dialDir(16000 / 22), b = dialDir(1000);
    if (!m.product_on) {
      c.ring(DIAL_X, DIAL_Y, DIAL_R, DIAL_W, a[0], a[1], 0, -1, T.line);
      c.ring(DIAL_X, DIAL_Y, DIAL_R, DIAL_W, 0, -1, b[0], b[1], T.line);
      return;
    }
    c.ring(DIAL_X, DIAL_Y, DIAL_R, DIAL_W, a[0], a[1], lo[0], lo[1], T.wait);
    c.ring(DIAL_X, DIAL_Y, DIAL_R, DIAL_W, lo[0], lo[1], hi[0], hi[1], T.ok);
    c.ring(DIAL_X, DIAL_Y, DIAL_R, DIAL_W, hi[0], hi[1], b[0], b[1], T.bad);
    const k = c.sy / c.sx, lr = DIAL_R - DIAL_W - 12;
    c.text(m.low, DIAL_X + lo[0] * lr * k, DIAL_Y + lo[1] * lr, TINY, T.soft, CENTER);
    c.text(m.high, DIAL_X + hi[0] * lr * k, DIAL_Y + hi[1] * lr, TINY, T.soft, CENTER);
    if (m.pointer < 0) return;
    const d = dialDir(m.pointer), mr = DIAL_R - DIAL_W / 2;
    const mx = DIAL_X + d[0] * mr * k, my = DIAL_Y + d[1] * mr;
    c.disc(mx, my, 10, T.bg);
    c.disc(mx, my, 8, T.pointer);
    c.disc(mx, my, 3.5, m.zone === ZONE_LOW ? T.z_low : m.zone === ZONE_OK ? T.z_ok : m.zone === ZONE_HIGH ? T.z_high : T.bg);
  }

  function paintTopDial(c, m, T) {
    c.rect(0, 20, 320, 42, T.bg, 0);
    paintDial(c, m, T);
    if (paintSlot(c, m, T)) return;
    if (paintStrip(c, m, T.btn, T.btn_ink, T.soft, T.ok, WHITE, T.stop, T.accent)) return;
    if (m.trade_ok) {
      // Two short lines: the dial leaves no room for one long one.
      c.rect(8, 24, 68, 24, T.ok, 4);
      c.rect(9, 25, 66, 22, T.chip_ok, 3);
      c.text('TRADE', 42, 30.5, TINY, T.ok_ink, CENTER);
      c.text('CHECKS ON', 42, 41.5, TINY, T.ok_ink, CENTER);
      c.text(c.fit(m.reason, TINY, 48), 10, 56, TINY, tone(T, m.reason_tone), LEFT);
    } else {
      c.star6(18, 32.5, 9, T.bad);
      c.text(c.fit(m.reason, TINY, 66), 35, 32.5, TINY, tone(T, m.reason_tone), LEFT);
    }
    const sw = c.text(m.steady, 312, 32.5, SMALL, tone(T, m.steady_tone), RIGHT);
    c.disc(312 - sw - 8, 32.5, 4, dot(T, m.steady_tone));
  }

  function paintWeightDial(c, m, T) {
    c.rect(0, 62, 320, 60, T.bg, 0);
    paintDial(c, m, T);
    c.text(m.label + '  ' + m.unit, 160, 71, TINY, T.soft, CENTER);
    // The number takes a soft tint of its zone (Rhyno, 22 Nov 2026).
    const ink = !m.live ? T.soft : m.zone === ZONE_LOW ? T.wait_ink : m.zone === ZONE_OK ? T.ok_ink : m.zone === ZONE_HIGH ? T.bad_ink : T.ink;
    c.text(m.weight, 160, 100, c.width(m.weight, HERO) <= 200 ? HERO : BIG, ink, CENTER);
  }

  function paintHiloDial(c, m, T) {
    c.rect(0, 122, 320, 66, T.bg, 0);
    paintDial(c, m, T);
    // The word in a pill of the zone's colour, with its sign.
    const zoned = m.zone !== ZONE_NONE;
    const fill = m.zone === ZONE_LOW ? T.z_low : m.zone === ZONE_OK ? T.z_ok : m.zone === ZONE_HIGH ? T.z_high : T.btn;
    const ink = m.zone === ZONE_LOW ? T.z_low_ink : m.zone === ZONE_OK ? T.z_ok_ink : m.zone === ZONE_HIGH ? T.z_high_ink : tone(T, m.word_tone);
    // The word and what to do, in the biggest letters that fit.
    const words = m.hint ? m.word + '  ' + m.hint : m.word, sign = zoned ? 24 : 0;
    let role = m.product_on ? BIG : MID;
    if (role === BIG && c.width(words, BIG) + sign + 28 > 304) role = MID;
    if (role === MID && c.width(words, MID) + sign + 28 > 304) role = SMALL;
    const pw = c.width(words, role) + sign + 28, px = 160 - pw / 2;
    c.rect(px, 141, pw, 25, fill, -1);
    if (zoned) paintSign(c, m.zone, px + 23, 153.5, ink);
    c.text(words, px + 14 + sign, 153.5, role, ink, LEFT);
    // The plate takes the bottom line when it is there: the product line moves up in small letters.
    const role2 = plateOn(m) ? TINY : SMALL, y2 = plateOn(m) ? 171.5 : 174;
    if (m.product_on) c.text(c.fit(m.product + '   ' + m.target, role2, 300), 160, y2, role2, T.soft, CENTER);
    else c.text(c.fit(m.target, role2, 300), 160, y2, role2, T.soft, CENTER);
    if (!plateOn(m)) return;
    const aw = c.text(m.audit, 312, 183.5, TINY, T.soft, RIGHT);
    c.text(plateLine(c, m.plate_sa, m.plate_limits, 312 - aw - 8 - 10), 10, 183.5, TINY, T.soft, LEFT);
  }

  // ---------- the menu pages (everything under the status bar) ----------
  function paintTile(c, T, box, caption, value, look) {
    const [x, y, w, h] = box;
    const strong = look === LOOK_ON || look === LOOK_ACCENT || look === LOOK_BAD;
    if (look === LOOK_PLAIN) {
      c.rect(x, y, w, h, T.line, 8);
      c.rect(x + 1, y + 1, w - 2, h - 2, T.panel, 7);
    } else {
      c.rect(x, y, w, h, look === LOOK_ON ? T.ok : look === LOOK_ACCENT ? T.accent : look === LOOK_BAD ? T.stop : T.btn, 8);
    }
    const ink = strong ? WHITE : look === LOOK_PLAIN ? T.ink : T.btn_ink;
    if (caption.length) {
      c.text(c.fit(caption, TINY, w - 16), x + 10, y + 13, TINY, strong ? WHITE : T.soft, LEFT);
      if (c.width(value, MID) <= w - 20) c.text(value, x + 10, y + 30, MID, ink, LEFT);
      else c.text(c.fit(value, SMALL, w - 20), x + 10, y + 30, SMALL, ink, LEFT);
    } else {
      if (c.width(value, MID) <= w - 8) c.text(value, x + w / 2, y + h / 2, MID, ink, CENTER);
      else c.text(c.fit(value, SMALL, w - 8), x + w / 2, y + h / 2, SMALL, ink, CENTER);
    }
  }

  // The Wi-Fi page's join steps share the page with a QR code: words left of it, the code right.
  const STEP_ROOM = 166, QR_X = 216, QR_Y = 42, QR_BOX = 96, QR_INK = 0x0000;
  // The hotspot as a QR code a phone camera joins: dark squares on white with one white square
  // all round, as big as whole layout units allow in the box (paint_wifi_qr in the firmware).
  function paintWifiQr(c, m, T) {
    const qr = qrOf(wifiQrText(m.ap_name, m.ap_password));
    if (!qr) return;
    const n = qr.size, s = Math.floor(QR_BOX / (n + 2));
    if (s < 1) return;
    const side = s * (n + 2);
    const x0 = QR_X + Math.trunc((QR_BOX - side) / 2), y0 = QR_Y + Math.trunc((QR_BOX - side) / 2);
    c.rect(x0, y0, side, side, WHITE, 0);
    for (let y = 0; y < n; y++) {
      let x = 0;
      while (x < n) {
        if (!qr.getModule(x, y)) { x++; continue; }
        const from = x;
        while (x < n && qr.getModule(x, y)) x++;
        c.rect(x0 + s * (1 + from), y0 + s * (1 + y), s * (x - from), s, QR_INK, 0);
      }
    }
    c.text('SCAN TO JOIN', QR_X + QR_BOX / 2, QR_Y + QR_BOX + 10, TINY, T.soft, CENTER);
  }

  function paintPage(c, m, T) {
    c.rect(0, 20, 320, 220, T.bg, 0);
    const tw = c.text(m.title, 10, 32, SMALL, T.ink, LEFT);
    c.text(c.fit(m.message, SMALL, 310 - (10 + tw + 12 + m.pin_count * 14)), 310, 32, SMALL, T.wait_ink, RIGHT);
    if (m.page === PAGE_MENU) {
      for (let i = 0; i < m.tile_count; i++) paintTile(c, T, tileBox(i), m.tiles[i].caption, m.tiles[i].value, m.tiles[i].look);
      paintTile(c, T, BOX.back, '', 'BACK', LOOK_PLAIN);
    } else if (m.page === PAGE_PIN) {
      for (let i = 0; i < m.pin_count; i++) c.disc(100 + i * 14, 32, 4, T.ink);
      for (let i = 0; i < 9; i++) paintTile(c, T, keyBox(i % 3, Math.floor(i / 3), 1, 1), '', String.fromCharCode(49 + i), LOOK_BTN);
      paintTile(c, T, keyBox(0, 3, 3, 1), '', '0', LOOK_BTN);
      paintTile(c, T, keyBox(3, 0, 1, 1), '', 'DEL', LOOK_BTN);
      paintTile(c, T, keyBox(3, 1, 1, 1), '', 'BACK', LOOK_PLAIN);
      const okLook = !m.pin_for_packer || m.pin_count >= 3 ? LOOK_ON : LOOK_BTN;
      paintTile(c, T, keyBox(3, 2, 1, 2), '', 'OK', okLook);
    } else if (m.page === PAGE_PACKER) {
      if (m.picker_count === 0) {
        c.text('NO PACKERS ON THIS SCALE', 160, 96, MID, T.soft, CENTER);
        c.text('Sync packers from the Hub', 160, 122, SMALL, T.soft, CENTER);
      } else {
        for (let i = 0; i < m.picker_count && i < 6; i++) {
          const p = m.picker[i];
          const cap = p.active ? 'ACTIVE - ' + p.remaining : p.signed_in ? 'ON STRIP - ' + p.remaining : (p.has_batch || p.remaining > 0) ? p.remaining + ' ' + m.pack_unit : 'NO BATCH';
          const look = p.active ? LOOK_ON : p.signed_in ? LOOK_ACCENT : LOOK_BTN;
          paintTile(c, T, tileBox(i), cap, p.name, look);
        }
      }
      paintTile(c, T, BOX.pkrMgr, '', 'MGR', LOOK_BTN);
      if (m.has_active_packer) paintTile(c, T, BOX.pkrOut, '', 'SIGN OUT', LOOK_BAD);
      if (m.picker_pages > 1) paintTile(c, T, BOX.pkrPage, 'PAGE', (m.picker_page + 1) + '/' + m.picker_pages, LOOK_BTN);
      paintTile(c, T, BOX.pkrBack, '', 'BACK', LOOK_PLAIN);
    } else if (m.page === PAGE_FLOOR) {
      const cap = m.floor_total > 0 ? 'PACKER ' + (m.floor_index + 1) + '/' + m.floor_total : 'PACKER';
      paintTile(c, T, BOX.flrPick, cap, m.floor_total > 0 ? m.floor_name : 'NONE', LOOK_PLAIN);
      paintTile(c, T, BOX.flrNext, '', 'NEXT', LOOK_BTN);
      const issueLabels = ['+25', '+50', '+100', '+200'];
      for (let i = 0; i < 4; i++) paintTile(c, T, floorIssueBox(i), 'ISSUE', issueLabels[i], LOOK_ON);
      paintTile(c, T, [8, 146, 304, 38], 'CURRENT BATCH', 'ISSUED ' + m.floor_issued + '   LEFT ' + m.floor_remaining + ' ' + m.pack_unit, LOOK_PLAIN);
      paintTile(c, T, BOX.flrHandin, '', 'HAND-IN', LOOK_ACCENT);
      paintTile(c, T, BOX.back, '', 'BACK', LOOK_PLAIN);
    } else if (m.page === PAGE_HANDIN) {
      paintTile(c, T, [8, 46, 148, 42], 'LOST', String(m.handin_lost), LOOK_PLAIN);
      paintTile(c, T, BOX.hiLostDec, '', '-1', LOOK_BTN);
      paintTile(c, T, BOX.hiLostInc1, '', '+1', LOOK_BTN);
      paintTile(c, T, BOX.hiLostInc5, '', '+5', LOOK_BTN);
      paintTile(c, T, BOX.hiReason, 'LOST REASON (TAP)', m.handin_reason, LOOK_BTN);
      paintTile(c, T, [8, 142, 148, 42], 'RETURNED', String(m.handin_returned), LOOK_PLAIN);
      paintTile(c, T, BOX.hiRetDec, '', '-1', LOOK_BTN);
      paintTile(c, T, BOX.hiRetInc1, '', '+1', LOOK_BTN);
      paintTile(c, T, BOX.hiRetInc10, '', '+10', LOOK_BTN);
      paintTile(c, T, BOX.hiClose, '', 'CLOSE BATCH', LOOK_ON);
      paintTile(c, T, BOX.hiBack, '', 'BACK', LOOK_PLAIN);
    } else if (m.page === PAGE_NO_PIN) {
      c.text('SET A SCREEN PIN FIRST', 160, 62, MID, T.bad_ink, CENTER);
      if (m.address.length) {
        c.text('On a phone or PC, open', 160, 90, SMALL, T.soft, CENTER);
        c.text(m.address, 160, 112, MID, T.ink, CENTER);
      } else {
        // No Wi-Fi and no hotspot: there is no address to give yet.
        c.text('Connect the board to Wi-Fi,', 160, 90, SMALL, T.ink, CENTER);
        c.text('then open its web page', 160, 112, SMALL, T.ink, CENTER);
      }
      c.text('Log in as admin, then', 160, 140, SMALL, T.soft, CENTER);
      c.text('W-Soft  >  Settings  >  Approval PIN', 160, 160, SMALL, T.ink, CENTER);
      paintTile(c, T, BOX.wide, '', 'BACK', LOOK_PLAIN);
    } else if (m.wifi_up) {
      c.text('CONNECTED', 160, 84, BIG, T.ok_ink, CENTER);
      c.text(m.ip, 160, 118, MID, T.ink, CENTER);
      c.text('Type this address in a browser on the same Wi-Fi', 160, 144, TINY, T.soft, CENTER);
      paintTile(c, T, BOX.wide, '', 'BACK', LOOK_PLAIN);
    } else if (!m.ap_name.length) {
      // No Wi-Fi and the board's own hotspot is off: nothing to join.
      c.text('NO WI-FI', 160, 84, BIG, T.bad_ink, CENTER);
      c.text('The board hotspot is off too.', 160, 118, SMALL, T.ink, CENTER);
      c.text('Restart the board to open its hotspot', 160, 144, TINY, T.soft, CENTER);
      paintTile(c, T, BOX.wide, '', 'BACK', LOOK_PLAIN);
    } else {
      // The join steps (Rhyno and Tikas, 7 Dec 2026): the hotspot, its password and the address,
      // one number each, and the same Wi-Fi as a QR code on the right for a phone camera.
      for (let i = 0; i < 3; i++) {
        c.disc(22, 54 + i * 40, 10, T.accent);
        c.text(String.fromCharCode(49 + i), 22, 54 + i * 40, SMALL, WHITE, CENTER);
      }
      const fitStep = (text, y) => {
        if (c.width(text, MID) <= STEP_ROOM) c.text(text, 42, y, MID, T.ink, LEFT);
        else c.text(c.fit(text, SMALL, STEP_ROOM), 42, y, SMALL, T.ink, LEFT);
      };
      c.text('Join this Wi-Fi', 42, 46, TINY, T.soft, LEFT);
      fitStep(m.ap_name, 62);
      c.text('Password', 42, 86, TINY, T.soft, LEFT);
      fitStep(m.ap_password.length ? m.ap_password : 'none', 102);
      c.text('Open in a browser (or it pops up)', 42, 126, TINY, T.soft, LEFT);
      c.text(m.address, 42, 142, MID, T.ink, LEFT);
      paintWifiQr(c, m, T);
      c.text('Log in, tap Wi-Fi and pick yours', 42, 164, SMALL, T.ink, LEFT);
      c.text('The board keeps looking for its saved Wi-Fi by itself', 42, 180, TINY, T.wait_ink, LEFT);
      paintTile(c, T, BOX.wide, '', 'BACK', LOOK_PLAIN);
    }
  }

  // The rows of the screen: first and last layout line, and what draws them.
  const ROW_BAR = 0, ROW_TOP = 1, ROW_WEIGHT = 2, ROW_HILO = 3, ROW_BOTTOM = 4, ROW_PAGE = 5;
  const ROWS = [[0, 20], [20, 62], [62, 122], [122, 188], [188, 240], [20, 240]];
  function paintRow(c, m, row) {
    // Full Colour and Dial are dark screens. A menu page looks the same in every style.
    const style = m.page === PAGE_LIVE ? m.style : STYLE_CLASSIC;
    const T = m.dark || m.style !== STYLE_CLASSIC ? THEME.dark : THEME.light;
    const look = style === STYLE_COLOUR || plateLook(m, style);
    c.clip(ROWS[row][0], ROWS[row][1]);
    if (row === ROW_BAR) {
      if (look) { const P = colourSet(m, T); paintBar(c, m, P.bar, P.bar_line); }
      else paintBar(c, m, T.bar, T.bar_line);
    } else if (row === ROW_TOP) {
      if (look) paintTopColour(c, m, T); else if (style === STYLE_DIAL) paintTopDial(c, m, T); else paintTop(c, m, T);
    } else if (row === ROW_WEIGHT) {
      if (look) paintWeightColour(c, m, T); else if (style === STYLE_DIAL) paintWeightDial(c, m, T); else paintWeight(c, m, T);
    } else if (row === ROW_HILO) {
      if (look) paintHiloColour(c, m, T); else if (style === STYLE_DIAL) paintHiloDial(c, m, T); else paintHilo(c, m, T);
    } else if (row === ROW_BOTTOM) {
      if (look) paintBottomColour(c, m, T); else paintBottom(c, m, T);
    } else paintPage(c, m, T);
    c.clip(0, 240);
  }
  function paint(c, m) {
    paintRow(c, m, ROW_BAR);
    if (m.page !== PAGE_LIVE) return paintRow(c, m, ROW_PAGE);
    for (let row = ROW_TOP; row <= ROW_BOTTOM; row++) paintRow(c, m, row);
  }

  // ---------- from a plain state to the model (the firmware builds its model from its services) ----------
  const NOTICES = {
    NEED_ZERO: [SLOT_STOP, 'TAKE THE LOAD OFF', 'The scale must show 0 kg first'],
    NOT_STABLE: [SLOT_WAIT, 'WEIGHT IS MOVING', 'Keep the load still'],
    NO_SIGNAL: [SLOT_STOP, 'NO SCALE SIGNAL', 'Check the scale cable and power'],
    NO_CLOCK: [SLOT_STOP, 'CLOCK NOT SET', 'Connect Wi-Fi to get the time'],
    FULL: [SLOT_STOP, 'MEMORY FULL', 'Send saved weighings to the Hub'],
    BLANK: [SLOT_STOP, 'OUT OF RANGE', 'Weight is past the scale range'],
    BELOW_MIN: [SLOT_STOP, 'BELOW MIN', 'Too light while Approval is ON'],
    OUT_OF_LIMITS: [SLOT_WAIT, 'OUTSIDE HI-LO LIMITS', 'Tap SAVE twice to save anyway'],
    ALARM: [SLOT_STOP, 'SCALE ALARM', 'The junction box shows an alarm'],
    NEED_PACKER: [SLOT_STOP, 'TAP PACKER NAME', 'Select who is packing'],
  };
  const RESULT = { ALREADY: 'ALREADY SAVED', NEED_ZERO: 'TAKE LOAD OFF', NOT_STABLE: 'WAIT: MOVING', EMPTY: 'SCALE IS EMPTY',
    NO_SIGNAL: 'NO SCALE SIGNAL', OUT_OF_LIMITS: 'TAP AGAIN: SAVE', WRITER: 'WRITER: NO SAVE', ALARM: 'SCALE ALARM',
    NEED_PACKER: 'TAP PACKER NAME', NO_BAGS: 'NO BAGS LEFT' };
  const REASON = { motion: 'MOTION', empty: 'EMPTY', nosignal: 'NO SIGNAL', alarm: 'ALARM', noclock: 'NO CLOCK' };
  const HUB = { online: 'HUB', offline: 'HUB OFFLINE', nowifi: 'HUB', clock: 'HUB CLOCK', rejected: 'HUB REJECTED', setup: 'HUB SETUP' };
  const fmtW = (g, dec) => (g / 1000).toFixed(dec);
  const kgText = (g) => String(+(g / 1000).toFixed(3));

  // The Hi-Lo zone, by the relay rule (wsoft_relay_want): a live, checked weight above zero.
  function zoneOf(S) {
    const g = S.gross - S.tare;
    if (!S.linked || S.alarm || S.hold === 'blank' || !S.product || g <= 0) return ZONE_NONE;
    return g < S.product.low ? ZONE_LOW : g > S.product.high ? ZONE_HIGH : ZONE_OK;
  }
  // Where the marker sits on the bar, 0..1000 (the Edge's band: 0.6 of the span past each limit).
  function pointerOf(g, low, high) {
    const span = high - low;
    if (span <= 0) return g < low ? 0 : g > high ? 1000 : 500;
    const num = (g - low) * 10 + 6 * span, den = 22 * span;
    if (num <= 0) return 0;
    if (num >= den) return 1000;
    return Math.floor((1000 * num + den / 2) / den);
  }

  function modelOf(S) {
    const m = { dark: S.dark, page: { live: PAGE_LIVE, menu: PAGE_MENU, pin: PAGE_PIN, nopin: PAGE_NO_PIN, wifi: PAGE_WIFI, packer: PAGE_PACKER, floor: PAGE_FLOOR, handin: PAGE_HANDIN }[S.page], style: S.style };
    const up = S.wifi.up, hub = up ? S.hub : 'nowifi', net = S.gross - S.tare, pr = S.product;
    m.wifi_up = up; m.wifi_bars = up ? S.wifi.bars : 0; m.ip = up ? S.wifi.ip : 'NO WI-FI';
    m.hub = HUB[hub]; m.hub_tone = hub === 'online' ? TONE_OK : hub === 'setup' ? TONE_SOFT : TONE_BAD;
    m.link = S.source === 'LOADCELL' ? 'CELL' : S.source; m.link_tone = !S.linked ? TONE_BAD : S.alarm ? TONE_WAIT : TONE_OK;
    // The band above the weight: a red note first, then the Wi-Fi alert, then a yellow note.
    const packUnit = String(S.packUnit || 'bags').slice(0, 9).toUpperCase();
    const n = S.waiting === 'NO_BAGS' ? [SLOT_STOP, 'NO ' + packUnit + ' LEFT', 'Call Floor Manager'] : NOTICES[S.waiting];
    m.slot = SLOT_NONE; m.slot_title = ''; m.slot_detail = '';
    if (n && n[0] === SLOT_STOP) { m.slot = SLOT_STOP; m.slot_title = n[1]; m.slot_detail = n[2]; }
    else if (!up && !S.wifi.dismissed) m.slot = SLOT_WIFI;
    else if (n) { m.slot = SLOT_WAIT; m.slot_title = n[1]; m.slot_detail = n[2]; }
    m.trade_ok = S.check === 'ok';
    m.reason = !S.approval ? '' : m.trade_ok ? 'SEQ ' + S.seq : REASON[S.check] || 'CHECK';
    m.reason_tone = !S.approval ? TONE_SOFT : m.trade_ok ? TONE_OK : TONE_WAIT;
    m.steady = !S.linked ? 'NO SIGNAL' : S.alarm ? 'ALARM' : S.stable ? 'STABLE' : 'UNSTABLE';
    m.steady_tone = !S.linked || S.alarm ? TONE_BAD : S.stable ? TONE_OK : TONE_WAIT;
    m.plate_sa = S.plate ? `SA ${S.plate.sa}` : '';
    m.plate_limits = S.plate ? `MAX ${S.plate.max} MIN ${S.plate.min} E ${S.plate.e} KG` : '';
    m.audit = 'AUDIT ' + S.audit;
    m.label = S.tare ? 'NET (TARE)' : 'NET';
    m.live = S.linked;
    m.weight = S.linked && S.hold !== 'blank' ? fmtW(net, S.decimals) : '----';
    m.unit = S.unit;
    m.zone = zoneOf(S);
    m.product_on = !!pr;
    if (m.zone === ZONE_LOW) { m.word = 'TOO LOW'; m.word_tone = TONE_WAIT; }
    else if (m.zone === ZONE_OK) { m.word = 'OK'; m.word_tone = TONE_OK; }
    else if (m.zone === ZONE_HIGH) { m.word = 'TOO HIGH'; m.word_tone = TONE_BAD; }
    else if (!S.linked) { m.word = 'WAITING'; m.word_tone = TONE_SOFT; }
    else if (S.alarm) { m.word = 'ALARM'; m.word_tone = TONE_BAD; }
    else if (!pr) { m.word = 'NO PRODUCT'; m.word_tone = TONE_SOFT; }
    else if (S.hold === 'blank') { m.word = 'OUT OF RANGE'; m.word_tone = TONE_BAD; }
    else { m.word = 'EMPTY'; m.word_tone = TONE_SOFT; }
    m.product = pr ? pr.name.toUpperCase() : '';
    m.target = pr ? 'TARGET ' + kgText(pr.target) + ' KG' : S.products.length ? 'PICK ONE IN THE MENU' : 'SET LIMITS ON THE HUB';
    m.low = pr ? kgText(pr.low) : ''; m.high = pr ? kgText(pr.high) : '';
    m.pointer = pr && S.linked && !S.alarm && S.hold !== 'blank' ? pointerOf(net, pr.low, pr.high) : -1;
    m.gross = S.linked ? fmtW(S.gross, S.decimals) + ' ' + S.unit : '----';
    const r = S.save.recent;
    const writer = S.source === 'WRITER';
    if (writer && r && r.result === 'SAVED') { m.save_line = 'SAVED'; m.save_look = LOOK_ON; }
    else if (r && r.result === 'SAVED') { m.save_line = 'SAVED #' + r.seq; m.save_look = LOOK_ON; }
    else if (r && r.result === 'NO_BAGS' && S.packerOn && S.packUnit) { m.save_line = 'NO ' + packUnit + ' LEFT'; m.save_look = LOOK_BAD; }
    else if (r) { m.save_line = RESULT[r.result]; m.save_look = r.result === 'ALREADY' || r.result === 'NEED_ZERO' ? LOOK_BTN : LOOK_BAD; }
    else if (S.waiting === 'ALREADY') { m.save_line = 'TAKE LOAD OFF'; m.save_look = LOOK_BTN; }
    else if (!writer && S.save.auto && S.save.count > 0) { m.save_line = 'SAVING IN ' + Math.min(S.save.count, 9); m.save_look = LOOK_ON; }
    else if (!writer && S.save.pending > 0) { m.save_line = S.save.pending + ' TO SEND'; m.save_look = LOOK_ON; }
    else { m.save_line = !writer && S.save.auto ? 'AUTO SAVE ON' : 'TAP TO SAVE'; m.save_look = LOOK_ON; }
    // What to do, next to the Hi-Lo word (Rhyno, 22 Nov 2026). Inside the limits the Full Colour
    // and Dial screens say what the save is doing instead of OK.
    m.hint = '';
    if (m.zone === ZONE_LOW) m.hint = 'ADD MORE';
    else if (m.zone === ZONE_HIGH) m.hint = 'REMOVE PRODUCT';
    else if (m.zone === ZONE_OK) {
      const done = (r && r.result === 'SAVED') || S.waiting === 'ALREADY';
      const saving = !done && !writer && S.save.auto && S.waiting === 'NONE';
      m.hint = done ? 'TAKE IT OFF' : saving ? 'HOLD STILL' : S.waiting === 'NONE' ? 'TAP SAVE' : '';
      if (saving && S.save.count > 0) m.hint = 'IN ' + Math.min(S.save.count, 9);
      if (m.style !== STYLE_CLASSIC) m.word = done ? 'DONE' : saving ? 'SAVING' : 'GOOD';
    }
    m.zero_btn = S.source === 'LOADCELL' && !S.tare;
    m.zero_line = m.zero_btn ? S.zeroNote || 'TAP: SET TO 0' : '';
    m.packer_on = !!S.packerOn;
    m.pack_unit = m.packer_on ? packUnit : '';
    const stripSrc = m.packer_on ? (S.strip || []).slice(0, 8) : [];
    m.strip = stripSrc.map((e) => ({ code: String(e.code || '').slice(0, 11), name: String(e.name || e.code || '').slice(0, 13).toUpperCase(), remaining: e.remaining | 0, active: !!e.active }));
    m.strip_count = m.strip.length;
    m.pin_for_packer = m.packer_on && !!S.pinForPacker;
    const pickerSrc = m.packer_on ? (S.picker || []).slice(0, 6) : [];
    m.picker = pickerSrc.map((p) => ({ code: String(p.code || '').slice(0, 11), name: String(p.name || p.code || '').slice(0, 13).toUpperCase(), remaining: p.remaining | 0, signed_in: !!p.signed_in, active: !!p.active, has_batch: !!p.has_batch }));
    m.picker_count = m.picker.length;
    m.picker_pages = m.packer_on ? (S.pickerPages | 0) : 0;
    m.picker_page = m.packer_on ? (m.picker_pages > 0 && (S.pickerPage | 0) >= m.picker_pages ? m.picker_pages - 1 : (S.pickerPage | 0)) : 0;
    m.has_active_packer = m.strip.some((e) => e.active);
    m.floor_code = m.packer_on ? String(S.floorCode || '').slice(0, 11) : '';
    m.floor_name = m.packer_on ? String(S.floorName || S.floorCode || '').slice(0, 13).toUpperCase() : '';
    m.floor_issued = m.packer_on ? (S.floorIssued | 0) : 0;
    m.floor_remaining = m.packer_on ? (S.floorRemaining | 0) : 0;
    m.floor_has_batch = m.packer_on && !!S.floorHasBatch;
    m.floor_total = m.packer_on ? (S.floorTotal | 0) : 0;
    m.floor_index = m.packer_on ? (m.floor_total > 0 && (S.floorIndex | 0) >= m.floor_total ? 0 : (S.floorIndex | 0)) : 0;
    m.handin_lost = m.packer_on ? Math.max(0, S.handinLost | 0) : 0;
    m.handin_returned = m.packer_on ? Math.max(0, S.handinReturned | 0) : 0;
    m.handin_reason = m.packer_on ? String(S.handinReason || 'RIPPED').slice(0, 9).toUpperCase() : '';
    m.title = m.page === PAGE_PIN && m.pin_for_packer ? (S.pinForMgr ? 'MGR PIN' : 'PACKER PIN') : ['', 'MENU', 'ENTER PIN', 'APPROVAL', 'WI-FI', 'PACKERS', 'FLOOR MGR', 'HAND-IN'][m.page];
    m.message = S.message;
    m.tiles = [];
    const tile = (id, caption, value, look) => { if (m.tiles.length < 7) m.tiles.push({ id, caption, value, look }); };
    tile('auto', 'AUTO SAVE', S.save.auto ? 'ON' : 'OFF', S.save.auto ? LOOK_ON : LOOK_BTN);
    if (S.source === 'RS485' || S.source === 'LOADCELL') {
      tile('tare', 'TARE', S.tare ? fmtW(S.tare, S.decimals) + ' ' + S.unit : 'OFF', S.tare ? LOOK_ON : LOOK_BTN);
      if (S.presetTare) tile('preset', 'PRESET TARE', fmtW(S.presetTare, S.decimals) + ' ' + S.unit, LOOK_BTN);
    }
    if (m.packer_on) {
      const act = m.strip.find((e) => e.active);
      tile('packer', 'PACKER', act ? act.name : 'NONE', act ? LOOK_ON : LOOK_BTN);
    }
    tile('product', 'PRODUCT', !S.products.length ? 'NONE ON THE HUB' : pr ? pr.name.toUpperCase() : 'NONE', pr ? LOOK_ON : LOOK_BTN);
    tile('theme', 'SCREEN', S.style === STYLE_COLOUR ? 'MINI EDGE' : S.style === STYLE_DIAL ? 'DIAL' : S.dark ? 'DARK' : 'LIGHT', LOOK_BTN);
    tile('wifi', 'WI-FI', up ? S.wifi.ip : 'OFF', LOOK_BTN);
    m.tile_count = m.tiles.length;
    m.pin_count = Math.min(S.pin.length, m.pin_for_packer ? 4 : 6);
    m.address = m.page === PAGE_NO_PIN && up ? S.wifi.ip : S.wifi.hotspot ? S.wifi.apIp : '';
    m.ap_name = S.wifi.hotspot ? S.wifi.ap : '';
    // The password only while the join steps show (no Wi-Fi, hotspot on), as the board fills it.
    m.ap_password = S.wifi.hotspot && !up ? S.wifi.pass : '';
    return m;
  }

  // ---------- the test screens ----------
  const MAIZE = { name: 'Maize', low: 49000, target: 50000, high: 51000 };
  const SUGAR = { name: 'Sugar 25', low: 24900, target: 25000, high: 25250 };
  const LONG = { name: 'Yellow maize meal 12.5', low: 12400, target: 12500, high: 12650 };
  function state(patch = {}) {
    const S = {
      dark: true, style: STYLE_CLASSIC, page: 'live', message: '', pin: '',
      wifi: { up: true, ip: '192.168.0.142', bars: 3, ap: 'Weighsoft-Esp-NEW', pass: 'weighsoft', apIp: '192.168.4.1', hotspot: true, dismissed: false },
      hub: 'online', source: 'RS232', linked: true, alarm: false, stable: true,
      gross: 50120, tare: 0, presetTare: 0, decimals: 3, unit: 'kg', hold: 'none',
      zeroNote: '', approval: false, check: 'off', seq: 0, audit: 0, plate: null,
      products: [MAIZE, SUGAR], product: MAIZE,
      save: { auto: true, pending: 0, count: 0, recent: null }, waiting: 'NONE', nextSeq: 8,
    };
    for (const [k, v] of Object.entries(patch)) {
      S[k] = v && typeof v === 'object' && !Array.isArray(v) && S[k] && k !== 'product' && k !== 'plate' ? { ...S[k], ...v } : v;
    }
    return S;
  }
  // title, one line for a person, the state
  const PRESETS = [
    ['Weighing, inside the limits', 'The weight panel is green and says OK. The marker sits in the green part of the bar.', state()],
    ['Too low', 'The panel turns yellow, like the LOW relay. The yellow note says how to save anyway.', state({ gross: 47350, waiting: 'OUT_OF_LIMITS' })],
    ['Too high', 'The panel turns red, like the HIGH relay.', state({ gross: 52480, waiting: 'OUT_OF_LIMITS' })],
    ['Light mode', 'The same screen in light. One tap in the Menu switches it.', state({ dark: false })],
    ['Saved', 'SAVE shows the number of the saved weighing.', state({ save: { recent: { result: 'SAVED', seq: 8 } }, waiting: 'ALREADY' })],
    ['Nothing on the scale', 'No colour until a load is on, the same as the relays.', state({ gross: 0, save: { auto: false } })],
    ['Wi-Fi drops', 'A yellow alert with CONNECT and X. The top bar shows NO WI-FI in red.', state({ wifi: { up: false } })],
    ['CONNECT tapped', 'The steps to put the board on Wi-Fi from a phone. It keeps looking for its saved Wi-Fi by itself.', state({ page: 'wifi', wifi: { up: false } })],
    ['Scale unplugged', 'A red note says what to check. The weight shows dashes, never an old number.', state({ linked: false, waiting: 'NO_SIGNAL' })],
    ['Approval on, with tare', 'Trade checks, the plate line, the audit counter and NET (TARE), in their old words.', state({ source: 'RS485', approval: true, check: 'ok', seq: 41, audit: 7, decimals: 2, gross: 52600, tare: 2500, presetTare: 2500, plate: { sa: '1234/56', max: '150', min: '1', e: '0.05' } })],
    ['No product picked', 'Plain weighing. The bar goes grey and says where to pick a product.', state({ product: null })],
    ['Menu', 'Each button shows what it is set to now. Green means on.', state({ page: 'menu', source: 'RS485', presetTare: 2500, decimals: 2, message: 'AUTO SAVE ON' })],
    ['PIN pad for Approval', 'Numbers laid out like a phone. Dots show how many you typed.', state({ page: 'pin', pin: '12' })],
    ['Approval tapped with no PIN', 'It says plainly where to set the PIN.', state({ page: 'nopin' })],
    ['Light mode, too high', 'The colours carry over to light mode.', state({ dark: false, gross: 52480, waiting: 'OUT_OF_LIMITS' })],
    ['Menu in light mode', 'The menu in light.', state({ dark: false, page: 'menu' })],
    // Long words must be cut to their room, never run into their neighbours.
    ['Long product name', 'The name is cut where the word begins.', state({ product: LONG, gross: 12700, waiting: 'OUT_OF_LIMITS' })],
    ['Long hotspot name', 'A long hotspot name drops to the smaller letters.', state({ page: 'wifi', wifi: { up: false, ap: 'esp-W-Soft/yellow2-workshop-bench' } })],
    ['Long menu message', 'The message stops before the title.', state({ page: 'menu', product: LONG, message: 'PRODUCT YELLOW MAIZE MEAL 12.5 KG BAG' })],
    ['Long plate line', 'A long SA number is cut and marked; Max, Min and e stay whole.', state({ source: 'RS485', approval: true, check: 'motion', stable: false, audit: 1234567, plate: { sa: 'NRCS/SA1234/2026-0001234567890', max: '60000', min: '400', e: '20' } })],
    ['Plate limits too long', 'If even the limits do not fit, whole words only, and dots say something is missing.', state({ source: 'RS485', approval: true, check: 'ok', seq: 5, audit: 4294967295, plate: { sa: '1', max: '99999.99999', min: '99999.99999', e: '99999.99999' } })],
    ['Wi-Fi page, connected', 'Once the board is on Wi-Fi the page shows its address.', state({ page: 'wifi' })],
    ['Wi-Fi page, hotspot off', 'No Wi-Fi and no hotspot: nothing to join.', state({ page: 'wifi', wifi: { up: false, hotspot: false } })],
    ['No PIN, no address', 'With neither Wi-Fi nor hotspot the note says to connect first.', state({ page: 'nopin', wifi: { up: false, hotspot: false } })],
    ['Longest status bar', 'The address is never cut: the Hub shows only its dot when the bar is full.', state({ source: 'WRITER', hub: 'rejected', wifi: { ip: '192.168.100.200', bars: 1 } })],
    ['Load cell', 'A board that weighs itself has ZERO next to MENU: empty the scale and tap.', state({ source: 'LOADCELL', gross: 1254, product: null, products: [] })],
    ['Load cell, ZERO refused', 'The button says why for a few seconds.', state({ source: 'LOADCELL', gross: 15, product: null, products: [], zeroNote: 'NOT STEADY', dark: false })],
    ['Load cell menu', 'ZERO is in the menu too, after TARE.', state({ page: 'menu', source: 'LOADCELL' })],
    // Full Colour: the whole screen is the Hi-Lo colour (MENU > SCREEN steps to it).
    ['Full Colour, inside the limits', 'The whole screen is green. The weight is as big as it fits.', state({ style: STYLE_COLOUR, source: 'LOADCELL' })],
    ['Full Colour, too low', 'The whole screen is yellow: TOO LOW, ADD MORE, with an arrow up.', state({ style: STYLE_COLOUR, source: 'LOADCELL', gross: 47350 })],
    ['Full Colour, too high', 'The whole screen is red: TOO HIGH, REMOVE PRODUCT, with an arrow down.', state({ style: STYLE_COLOUR, gross: 52480 })],
    ['Full Colour, a notice', 'A notice sits in a dark band over the colour.', state({ style: STYLE_COLOUR, gross: 47350, waiting: 'OUT_OF_LIMITS' })],
    ['Full Colour, take the load off', 'A red notice is the darkest band.', state({ style: STYLE_COLOUR, waiting: 'NEED_ZERO', save: { recent: { result: 'NEED_ZERO' } } })],
    ['Full Colour, Wi-Fi drops', 'CONNECT and X in the band.', state({ style: STYLE_COLOUR, wifi: { up: false } })],
    ['Full Colour, nothing on the scale', 'No colour until a load is on: the dark screen with the big weight.', state({ style: STYLE_COLOUR, gross: 0, save: { auto: false } })],
    ['Full Colour, Approval on with tare', 'The plate keeps its line; the product moves under the word.', state({ style: STYLE_COLOUR, source: 'RS485', approval: true, check: 'ok', seq: 41, audit: 7, decimals: 2, gross: 52600, tare: 2500, presetTare: 2500, plate: { sa: '1234/56', max: '150', min: '1', e: '0.05' } })],
    ['Full Colour, long product name', 'The name is cut to its room.', state({ style: STYLE_COLOUR, product: LONG, gross: 12700 })],
    ['Full Colour, menu', 'SCREEN says COLOUR.', state({ style: STYLE_COLOUR, page: 'menu' })],
    // Dial: the Hi-Lo bar as a gauge over the weight.
    ['Dial, inside the limits', 'The dot rides the arc. The word sits in a green pill.', state({ style: STYLE_DIAL, source: 'LOADCELL' })],
    ['Dial, too low', 'The dot is in the yellow part.', state({ style: STYLE_DIAL, source: 'LOADCELL', gross: 47350 })],
    ['Dial, too high', 'The dot is in the red part.', state({ style: STYLE_DIAL, gross: 52480 })],
    ['Dial, a notice', 'A notice covers the top of the arc.', state({ style: STYLE_DIAL, gross: 47350, waiting: 'OUT_OF_LIMITS' })],
    ['Dial, Wi-Fi drops', 'CONNECT and X over the arc.', state({ style: STYLE_DIAL, wifi: { up: false } })],
    ['Dial, no product picked', 'A grey arc, and where to pick a product.', state({ style: STYLE_DIAL, product: null })],
    ['Dial, scale unplugged', 'Dashes, never an old number.', state({ style: STYLE_DIAL, linked: false, waiting: 'NO_SIGNAL' })],
    ['Dial, Approval on with tare', 'The trade chip on two lines, the plate along the bottom.', state({ style: STYLE_DIAL, source: 'RS485', approval: true, check: 'ok', seq: 41, audit: 7, decimals: 2, gross: 52600, tare: 2500, presetTare: 2500, plate: { sa: '1234/56', max: '150', min: '1', e: '0.05' } })],
    ['Dial, long product name', 'The name is cut to its room.', state({ style: STYLE_DIAL, product: LONG, gross: 12700 })],
    ['Full Colour, saved', 'DONE, and take it off.', state({ style: STYLE_COLOUR, save: { recent: { result: 'SAVED', seq: 8 } }, waiting: 'ALREADY' })],
    ['Dial, saved', 'DONE, and take it off.', state({ style: STYLE_DIAL, save: { recent: { result: 'SAVED', seq: 8 } }, waiting: 'ALREADY' })],
    ['Dial, Auto save off', 'GOOD, and tap SAVE.', state({ style: STYLE_DIAL, save: { auto: false } })],
    ['Light mode, too low with a notice', 'The brand colours: the amber band and panel carry white letters.', state({ dark: false, gross: 47350, waiting: 'OUT_OF_LIMITS' })],
    ['Light mode, Wi-Fi drops', 'The alert in the brand amber.', state({ dark: false, wifi: { up: false } })],
    ['Counting down to the save', 'Auto save counts 3, 2, 1 on the SAVE button while the weight stands still.', state({ save: { count: 3 } })],
    ['Full Colour, counting down', 'SAVING IN 2.', state({ style: STYLE_COLOUR, save: { count: 2 } })],
    ['Dial, counting down', 'SAVING IN 1.', state({ style: STYLE_DIAL, source: 'LOADCELL', save: { count: 1 } })],
    ['Dial, six figures', 'A long weight drops to the smaller letters.', state({ style: STYLE_DIAL, gross: 982760, decimals: 0, product: { name: 'Maize', low: 980000, target: 982000, high: 984000 } })],
    // The screens with no zone keep the look (Rhyno, 27 Nov 2026).
    ['Full Colour, scale unplugged', 'The mini Edge look stays: dashes in a calm outline, WAITING in a grey pill.', state({ style: STYLE_COLOUR, linked: false, waiting: 'NO_SIGNAL' })],
    ['Full Colour, no product picked', 'The mini Edge look with a grey pill and a plain bar.', state({ style: STYLE_COLOUR, product: null })],
    ['Full Colour, zero', 'A load cell at zero: EMPTY in a grey pill, ZERO on the left.', state({ style: STYLE_COLOUR, source: 'LOADCELL', gross: 0, save: { auto: false } })],
    ['Light mode, nothing on the scale', 'The faceplate look stays: EMPTY in a slate pill.', state({ dark: false, gross: 0, save: { auto: false } })],
    ['Light mode, scale unplugged', 'The faceplate look stays: dashes, WAITING in a slate pill.', state({ dark: false, linked: false, waiting: 'NO_SIGNAL' })],
    // Packer strip, 3-4 digit Packer PIN, and Floor Manager screens (appended after 0..60).
    ['Packer strip, 4 signed in', 'Up to 4 signed-in packers show two-line pills with remaining bags, plus + and MGR.', state({
      packerOn: true, packUnit: 'bags',
      strip: [
        { code: '1', name: 'Koos', remaining: 42, active: true },
        { code: '2', name: 'Sipho', remaining: 18, active: false },
        { code: '3', name: 'Lindiwe', remaining: 5, active: false },
        { code: '4', name: 'Pieter', remaining: 0, active: false },
      ],
    })],
    ['Packer strip, 8 signed in (Full Colour)', '5-8 signed-in packers compact into two rows of 4 pills; + and MGR stay on the right.', state({
      style: STYLE_COLOUR, source: 'LOADCELL', packerOn: true, packUnit: 'bags',
      strip: [
        { code: '1', name: 'Koos', remaining: 42, active: false },
        { code: '2', name: 'Sipho', remaining: 18, active: true },
        { code: '3', name: 'Lindiwe', remaining: 5, active: false },
        { code: '4', name: 'Pieter', remaining: 0, active: false },
        { code: '5', name: 'Thabo', remaining: 99, active: false },
        { code: '6', name: 'Anna', remaining: 12, active: false },
        { code: '7', name: 'Johan', remaining: 7, active: false },
        { code: '8', name: 'Maria', remaining: 31, active: false },
      ],
    })],
    ['Packer hard stop: NO POCKETS LEFT', 'Dynamic pack_unit_label uppercased in the stop banner and on the SAVE button.', state({
      packerOn: true, packUnit: 'pockets', waiting: 'NO_BAGS', save: { recent: { result: 'NO_BAGS' } },
      strip: [{ code: '1', name: 'Koos', remaining: 0, active: true }],
    })],
    ['Packer hard stop: TAP PACKER NAME', 'No active packer selected blocks saving until a packer is tapped.', state({
      packerOn: true, packUnit: 'bags', waiting: 'NEED_PACKER',
      strip: [{ code: '2', name: 'Sipho', remaining: 18, active: false }],
    })],
    ['Packer picker page', 'Up to 6 packers per page, plus MGR, SIGN OUT, pagination, and BACK.', state({
      page: 'packer', packerOn: true, packUnit: 'bags', pickerPage: 0, pickerPages: 2,
      strip: [
        { code: '1', name: 'Koos', remaining: 42, active: true },
        { code: '2', name: 'Sipho', remaining: 18, active: false },
      ],
      picker: [
        { code: '1', name: 'Koos', remaining: 42, signed_in: true, active: true, has_batch: true },
        { code: '2', name: 'Sipho', remaining: 18, signed_in: true, active: false, has_batch: true },
        { code: '3', name: 'Lindiwe', remaining: 5, signed_in: false, active: false, has_batch: true },
        { code: '4', name: 'Pieter', remaining: 0, signed_in: false, active: false, has_batch: false },
        { code: '5', name: 'Thabo', remaining: 99, signed_in: false, active: false, has_batch: true },
        { code: '6', name: 'Anna', remaining: 12, signed_in: false, active: false, has_batch: true },
      ],
    })],
    ['Packer PIN pad, 3 digits (OK active)', '3-4 digit Packer PIN pad: OK turns green once at least 3 digits are entered.', state({
      page: 'pin', packerOn: true, pinForPacker: true, pin: '123', message: 'KOOS',
    })],
    ['Packer PIN pad, 2 digits and WAIT 42S', 'Under 3 digits OK stays muted; 5 wrong tries show the 45 s lock countdown.', state({
      page: 'pin', packerOn: true, pinForPacker: true, pin: '12', message: 'WAIT 42S',
    })],
    ['Floor Manager page', 'Pick a packer, issue +25/+50/+100/+200 bags, or open Hand-in.', state({
      page: 'floor', packerOn: true, packUnit: 'bags',
      floorCode: '1', floorName: 'Koos', floorIssued: 100, floorRemaining: 42, floorHasBatch: true, floorIndex: 0, floorTotal: 3,
      message: 'ISSUED +50',
    })],
    ['Floor Manager Hand-in page', 'Adjust Lost qty, cycle reason (RIPPED/STOLEN/OTHER), adjust Returned qty, and CLOSE BATCH.', state({
      page: 'handin', packerOn: true, packUnit: 'bags',
      floorCode: '1', floorName: 'Koos', floorRemaining: 42,
      handinLost: 2, handinReturned: 8, handinReason: 'RIPPED', message: 'KOOS - 42 LEFT',
    })],
    ['Menu with Packer tile', 'MENU includes the PACKER tile when packer tracking is on.', state({
      page: 'menu', packerOn: true, packUnit: 'bags',
      strip: [{ code: '1', name: 'Koos', remaining: 42, active: true }],
    })],
    ['Wi-Fi page, W-Soft hotspot', 'The steps as a W-Soft board shows them: its hotspot, its password, the address and the QR code.', state({ page: 'wifi', wifi: { up: false, ap: 'Weighsoft-Esp-Reader' } })],
    ['Wi-Fi page, open hotspot', 'A hotspot with no password: the password line says none.', state({ page: 'wifi', wifi: { up: false, pass: '' } })],
    ['Wi-Fi page, long password', 'A long password drops to the smaller letters.', state({ page: 'wifi', wifi: { up: false, pass: 'workshop-bench-7-Dec' } })],
  ];

  const BOARDS = {
    yellow: { id: 'yellow', name: 'Yellow board', size: '2.8 inch, 320 x 240', W: 320, H: 240, sx: 1, sy: 1 },
    wave: { id: 'wave', name: 'Waveshare', size: '4.3 inch, 800 x 480', W: 800, H: 480, sx: 2.5, sy: 2 },
  };

  // CRC-32 (the zip one) of a frame, low byte of each dot first: what the host test checks.
  function crc32(fb) {
    let crc = 0xffffffff;
    const step = (byte) => { crc ^= byte; for (let k = 0; k < 8; k++) crc = crc & 1 ? (crc >>> 1) ^ 0xedb88320 : crc >>> 1; };
    for (let i = 0; i < fb.length; i++) { step(fb[i] & 255); step(fb[i] >> 8); }
    return (crc ^ 0xffffffff) >>> 0;
  }

  // Draws a frame on a browser canvas, each dot k x k.
  function show(canvas, c, k) {
    const out = new ImageData(c.W, c.H), d = out.data;
    for (let i = 0; i < c.fb.length; i++) {
      const v = c.fb[i], r = v >> 11, g = (v >> 5) & 63, b = v & 31;
      d[i * 4] = (r << 3) | (r >> 2); d[i * 4 + 1] = (g << 2) | (g >> 4); d[i * 4 + 2] = (b << 3) | (b >> 2); d[i * 4 + 3] = 255;
    }
    const tmp = document.createElement('canvas');
    tmp.width = c.W; tmp.height = c.H;
    tmp.getContext('2d').putImageData(out, 0, 0);
    canvas.width = c.W * k; canvas.height = c.H * k;
    const g = canvas.getContext('2d');
    g.imageSmoothingEnabled = false;
    g.drawImage(tmp, 0, 0, c.W * k, c.H * k);
  }

  return { ROLES, BOARDS, PRESETS, THEME_HEX, BAR_HEX, THEME, BAR, BOX, ROWS, tileBox, keyBox, stripBox, floorIssueBox, Canvas, buildFonts, packFont, unpackFont,
    paint, paintRow, modelOf, state, zoneOf, crc32, show, fmtW,
    PAGE_LIVE, PAGE_MENU, PAGE_PIN, PAGE_NO_PIN, PAGE_WIFI, PAGE_PACKER, PAGE_FLOOR, PAGE_HANDIN, SLOT_NONE, SLOT_STOP, SLOT_WAIT, SLOT_WIFI, ZONE_NONE };
})();
