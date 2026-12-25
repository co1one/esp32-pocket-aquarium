// Pack exact 12-bit 2D-SDF 3D Surface Normals (nx, ny) & Thickness (h) into bits 20..31 of src/prop_sprite_data.h
// while preserving ALL existing vivid storybook RGB565 + 4-bit alpha bits (0..19) 100% bit-identically!
// Bit layout per uint32_t pixel (identical to fish_sprite_data.h, +0 B Flash, +0 B RAM!):
//   bits  0..15: RGB565 color (unchanged)
//   bits 16..19: 4-bit alpha 0..15 (unchanged; alpha==0 pixels strictly 0x00000000u)
//   bits 20..23: 4-bit signed 3D surface normal nx (0..14 -> -7..+7, +x = right)
//   bits 24..27: 4-bit signed 3D surface normal ny (0..14 -> -7..+7, -y = upward top, +y = underside)
//   bits 28..31: 4-bit SDF sculptural thickness h (0..15: 0..3 = thin leaf/rim, 11..15 = plump dome center)
const { readFileSync, writeFileSync } = require('node:fs');
const path = require('node:path');

const root = path.resolve(__dirname, '..');
const headerPath = path.join(root, 'src/prop_sprite_data.h');
const src = readFileSync(headerPath, 'utf8');

// Parse metadata: constexpr PropSprite name{w, h, namePixels};
const metaRe = /constexpr\s+PropSprite\s+(\w+)\s*\{\s*(\d+)\s*,\s*(\d+)\s*,\s*(\w+)\s*\}\s*;/g;
const metas = [];
for (let m; (m = metaRe.exec(src)); ) {
  metas.push({ name: m[1], w: Number(m[2]), h: Number(m[3]), arrayName: m[4] });
}
if (metas.length !== 7) {
  throw new Error(`Expected 7 prop sprites in prop_sprite_data.h, found ${metas.length}`);
}

const clampI = (v, lo, hi) => Math.max(lo, Math.min(hi, v));

function packPropSDF(name, w, h, rawPixels) {
  const nPix = w * h;
  const alphas = new Uint8Array(nPix);
  const lum = new Float32Array(nPix);
  const cavity = new Uint8Array(nPix);

  for (let i = 0; i < nPix; ++i) {
    const base = rawPixels[i] & 0x000fffff;
    const a = (base >>> 16) & 15;
    alphas[i] = a;
    if (a > 0) {
      const r = ((base >>> 11) & 31) / 31.0;
      const g = ((base >>> 5) & 63) / 63.0;
      const b = (base & 31) / 31.0;
      lum[i] = 0.299 * r + 0.587 * g + 0.114 * b;
    }
  }

  // For the cobblestone cave, identify the ENTIRE dark recessed interior doorway cavity via connected
  // flood-fill from the doorway center so 100% of the deep cave opening stays velvety dark (hQ == 0)
  // while surrounding archway cobblestones curve inward with genuine 3D stone-arch bevel normals!
  if (name === 'cave') {
    const xMin = Math.floor(w * 0.27), xMax = Math.ceil(w * 0.73);
    const yMin = Math.floor(h * 0.43), yMax = Math.min(h - 2, Math.ceil(h * 0.90));
    const qx = [], qy = [];
    for (let y = Math.floor(h * 0.52); y <= Math.floor(h * 0.80); ++y) {
      for (let x = Math.floor(w * 0.34); x <= Math.floor(w * 0.66); ++x) {
        const idx = y * w + x;
        if (alphas[idx] >= 6 && lum[idx] < 0.24 && !cavity[idx]) {
          cavity[idx] = 1;
          qx.push(x); qy.push(y);
        }
      }
    }
    let head = 0;
    while (head < qx.length) {
      const cx = qx[head], cy = qy[head];
      ++head;
      const dirs = [[-1, 0], [1, 0], [0, -1], [0, 1]];
      for (const [dx, dy] of dirs) {
        const nx = cx + dx, ny = cy + dy;
        if (nx < xMin || nx >= xMax || ny < yMin || ny >= yMax) continue;
        const nIdx = ny * w + nx;
        if (!cavity[nIdx] && alphas[nIdx] >= 4 && lum[nIdx] < 0.31) {
          cavity[nIdx] = 1;
          qx.push(nx); qy.push(ny);
        }
      }
    }
  }

  // Exact 2D Euclidean Distance Field (SDF) from silhouette & cave-archway boundary
  const boundaryX = [];
  const boundaryY = [];
  const isSolid = (x, y) => {
    if (x < 0 || x >= w || y < 0 || y >= h) return false;
    const idx = y * w + x;
    return alphas[idx] >= 2 && cavity[idx] === 0;
  };
  for (let y = -1; y <= h; ++y) {
    for (let x = -1; x <= w; ++x) {
      if (isSolid(x, y)) continue;
      let touches = false;
      for (let oy = -1; oy <= 1 && !touches; ++oy) {
        for (let ox = -1; ox <= 1; ++ox) {
          if (isSolid(x + ox, y + oy)) { touches = true; break; }
        }
      }
      if (touches) { boundaryX.push(x); boundaryY.push(y); }
    }
  }

  const dist = new Float32Array(nPix);
  const bLen = boundaryX.length;
  for (let y = 0; y < h; ++y) {
    for (let x = 0; x < w; ++x) {
      const idx = y * w + x;
      if (!isSolid(x, y)) { dist[idx] = 0; continue; }
      let bestD2 = 1e9;
      for (let b = 0; b < bLen; ++b) {
        const dx = x - boundaryX[b];
        const dy = y - boundaryY[b];
        const d2 = dx * dx + dy * dy;
        if (d2 < bestD2) bestD2 = d2;
      }
      dist[idx] = Math.sqrt(bestD2);
    }
  }

  // 2 passes of 3x3 Gaussian smoothing for lush, painterly clay/stone/leaf curvature
  let curD = dist;
  for (let pass = 0; pass < 2; ++pass) {
    const nextD = new Float32Array(nPix);
    for (let y = 0; y < h; ++y) {
      for (let x = 0; x < w; ++x) {
        const idx = y * w + x;
        if (!isSolid(x, y)) { nextD[idx] = 0; continue; }
        let sum = 0, wSum = 0;
        for (let oy = -1; oy <= 1; ++oy) {
          const ny = y + oy;
          const wy = oy === 0 ? 2 : 1;
          for (let ox = -1; ox <= 1; ++ox) {
            const nx = x + ox;
            const wt = wy * (ox === 0 ? 2 : 1);
            const v = (nx >= 0 && nx < w && ny >= 0 && ny < h) ? curD[ny * w + nx] : 0;
            sum += v * wt;
            wSum += wt;
          }
        }
        nextD[idx] = sum / wSum;
      }
    }
    curD = nextD;
  }

  let maxD = 1.0;
  for (let i = 0; i < nPix; ++i) if (curD[i] > maxD) maxD = curD[i];

  // Macro dome center for global 3D volume coherence (keeps bottom seated on sand, top facing sky!)
  let sumX = 0, sumY = 0, sumW = 0;
  let minCX = w, maxCX = 0, minCY = h, maxCY = 0;
  for (let y = 0; y < h; ++y) {
    for (let x = 0; x < w; ++x) {
      const d = curD[y * w + x];
      if (d >= maxD * 0.35) {
        const wt = d * d;
        sumX += x * wt; sumY += y * wt; sumW += wt;
        if (x < minCX) minCX = x;
        if (x > maxCX) maxCX = x;
        if (y < minCY) minCY = y;
        if (y > maxCY) maxCY = y;
      }
    }
  }
  const coreCX = sumW > 0 ? (sumX / sumW) : w * 0.5;
  const coreCY = sumW > 0 ? (sumY / sumW) : h * 0.5;
  const coreRX = Math.max(4.0, (maxCX - minCX) * 0.55 + maxD * 0.55);
  const coreRY = Math.max(4.0, (maxCY - minCY) * 0.55 + maxD * 0.55);

  const hField = new Float32Array(nPix);
  for (let i = 0; i < nPix; ++i) {
    if (!isSolid(i % w, Math.floor(i / w))) { hField[i] = 0; continue; }
    const r = Math.min(1.0, Math.max(0.0, curD[i] / maxD));
    hField[i] = Math.sqrt(Math.max(0.0, 2.0 * r - r * r)) * maxD * 0.86;
  }

  // Foliage (grass/waterweed) uses stronger local frond-silhouette SDF normals so individual blades pop;
  // dome props (cave/clam/crab) blend smooth macro 3D dome curvature + cobblestone/scallop luminance micro-relief!
  const isFoliage = (name === 'grass_left' || name === 'grass_right' || name === 'waterweed');
  const out = new Uint32Array(nPix);

  for (let y = 0; y < h; ++y) {
    for (let x = 0; x < w; ++x) {
      const idx = y * w + x;
      const base = rawPixels[idx] & 0x000fffff;
      const alpha = (base >>> 16) & 15;
      if (alpha === 0) {
        out[idx] = 0;
        continue;
      }
      if (cavity[idx]) {
        // Deep shadowed cave opening: neutral recessed normal facing slightly down, thickness 0
        const qnX = 7, qnY = 9, qH = 0;
        out[idx] = (((qH << 28) | (qnY << 24) | (qnX << 20) | base) >>> 0);
        continue;
      }
      const sampleH = (sx, sy) => (sx >= 0 && sx < w && sy >= 0 && sy < h) ? hField[sy * w + sx] : 0;
      const sampleL = (sx, sy) => (sx >= 0 && sx < w && sy >= 0 && sy < h && alphas[sy * w + sx] >= 2) ? lum[sy * w + sx] : lum[idx];
      const gx = ((sampleH(x + 1, y - 1) + 2 * sampleH(x + 1, y) + sampleH(x + 1, y + 1)) -
                  (sampleH(x - 1, y - 1) + 2 * sampleH(x - 1, y) + sampleH(x - 1, y + 1))) * 0.125;
      const gy = ((sampleH(x - 1, y + 1) + 2 * sampleH(x, y + 1) + sampleH(x + 1, y + 1)) -
                  (sampleH(x - 1, y - 1) + 2 * sampleH(x, y - 1) + sampleH(x + 1, y - 1))) * 0.125;
      // Subtle painted-relief bump from local luminance gradient (brings out individual cave cobblestones & clam ribs!)
      const lgx = (sampleL(x + 1, y) - sampleL(x - 1, y)) * (isFoliage ? 0.45 : 0.72);
      const lgy = (sampleL(x, y + 1) - sampleL(x, y - 1)) * (isFoliage ? 0.45 : 0.72);

      const r = Math.min(1.0, Math.max(0.0, curD[idx] / maxD));
      const snx = -gx * (isFoliage ? 0.68 : 0.72) - lgx;
      const sny = -gy * (isFoliage ? 0.68 : 0.72) - lgy;
      const mnx = Math.max(-0.88, Math.min(0.88, (x - coreCX) / coreRX));
      const mny = Math.max(-0.92, Math.min(0.92, (y - coreCY) / coreRY));
      const mW = isFoliage ? (0.42 + 0.28 * r) : (0.34 + 0.36 * r);
      let nx = snx * (1.0 - mW) + mnx * mW * 1.12;
      let ny = sny * (1.0 - mW) + mny * mW * (isFoliage ? 0.96 : 1.14);
      let nz = Math.max(0.26, 1.04 - 0.34 * (nx * nx + ny * ny));
      const invLen = 1.0 / Math.sqrt(nx * nx + ny * ny + nz * nz);
      nx *= invLen; ny *= invLen;

      const qnX = clampI(Math.round(nx * 7.0) + 7, 0, 14);
      const qnY = clampI(Math.round(ny * 7.0) + 7, 0, 14);
      const qH  = clampI(Math.round((isFoliage ? Math.sqrt(r) : r) * 15.0), 1, 15);
      out[idx] = (((qH << 28) | (qnY << 24) | (qnX << 20) | base) >>> 0);
    }
  }
  return out;
}

const outLines = [
  '// Vivid storybook graded prop sprites with packed 12-bit 2D-SDF 3D Normal/Thickness maps (v34.0).',
  '// Bits 0..19 (RGB565 + 4-bit alpha) preserved 100% bit-identically; bits 20..31 store nx, ny, h (+0 B Flash/RAM!).',
  '#pragma once',
  '#include <stdint.h>',
  'namespace aquarium::prop_sprites {',
  'struct PropSprite { uint8_t width, height; const uint32_t *pixels; };',
];

for (const meta of metas) {
  const arrRe = new RegExp(`constexpr\\s+uint32_t\\s+${meta.arrayName}\\s*\\[\\s*\\]\\s*=\\s*\\{([\\s\\S]*?)\\};`);
  const m = arrRe.exec(src);
  if (!m) throw new Error(`Could not locate pixel array ${meta.arrayName}`);
  const hexes = m[1].match(/0x[0-9a-fA-F]+u?/g);
  if (!hexes || hexes.length !== meta.w * meta.h) {
    throw new Error(`Unexpected pixel count for ${meta.arrayName}: ${hexes ? hexes.length : 0} vs ${meta.w * meta.h}`);
  }
  const raw = new Uint32Array(hexes.length);
  for (let i = 0; i < hexes.length; ++i) raw[i] = parseInt(hexes[i], 16) >>> 0;
  const packed = packPropSDF(meta.name, meta.w, meta.h, raw);

  // Verify bits 0..19 are 100% preserved for every non-transparent pixel!
  for (let i = 0; i < packed.length; ++i) {
    const orig = raw[i] & 0x000fffff;
    if ((orig >>> 16) === 0) {
      if (packed[i] !== 0) throw new Error(`Transparent pixel non-zero in ${meta.name} at ${i}`);
    } else if ((packed[i] & 0x000fffff) !== orig) {
      throw new Error(`Color/alpha mismatch in ${meta.name} at ${i}`);
    }
  }

  outLines.push(`constexpr uint32_t ${meta.arrayName}[] = {`);
  for (let i = 0; i < packed.length; i += 10) {
    const chunk = [];
    for (let j = i; j < Math.min(i + 10, packed.length); ++j) {
      chunk.push('0x' + packed[j].toString(16).padStart(8, '0') + 'u');
    }
    outLines.push('    ' + chunk.join(', ') + ',');
  }
  outLines.push('};');
  outLines.push(`static_assert(sizeof(${meta.arrayName}) / sizeof(uint32_t) == ${meta.w * meta.h});`);
  outLines.push('');
}

for (const meta of metas) {
  outLines.push(`constexpr PropSprite ${meta.name}{${meta.w}, ${meta.h}, ${meta.arrayName}};`);
}
outLines.push('}');
writeFileSync(headerPath, outLines.join('\n') + '\n');
console.log('Packed 12-bit 2D-SDF normals into src/prop_sprite_data.h:', metas.map(m => `${m.name}(${m.w}x${m.h})`).join(', '));
