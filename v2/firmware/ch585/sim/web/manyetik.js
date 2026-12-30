// Eksenel mıknatıslı silindirin alanı (Derby & Olbert 2010, genelleştirilmiş tam eliptik integral C = Bulirsch cel)
function cel(kc, p, c, s) {
  if (kc === 0) return NaN;
  const errtol = 1e-8; let k = Math.abs(kc), pp = p, cc = c, ss = s, em = 1, f, g, q, kk;
  if (p > 0) { pp = Math.sqrt(p); ss = s / pp; }
  else { f = kc * kc; q = 1 - f; g = 1 - pp; f = f - pp; q = q * (ss - c * pp); pp = Math.sqrt(f / g); cc = (c - ss) / g; ss = -q / (g * g * pp) + cc * pp; }
  f = cc; cc = cc + ss / pp; g = k / pp; ss = 2 * (ss + f * g); pp = g + pp; g = em; em = k + em; kk = k;
  while (Math.abs(g - k) > g * errtol) { k = 2 * Math.sqrt(kk); kk = k * em; f = cc; cc = cc + ss / pp; g = kk / pp; ss = 2 * (ss + f * g); pp = g + pp; g = em; em = k + em; }
  return (Math.PI / 2) * (ss + cc * em) / (em * (em + pp));
}
// rho, z: mıknatıs merkezine göre (mm); a yarıçap, b yarı boy; Br (mT) → [Brho, Bz] (mT)
function silindir(rho, z, a, b, Br) {
  const B0 = Br / Math.PI; rho = Math.max(rho, 1e-6);
  const zp = z + b, zm = z - b;
  const ap = 1 / Math.sqrt(zp * zp + (rho + a) * (rho + a)), am = 1 / Math.sqrt(zm * zm + (rho + a) * (rho + a));
  const bp = zp * ap, bm = zm * am, g = (a - rho) / (a + rho);
  const kp = Math.sqrt((zp * zp + (a - rho) * (a - rho)) / (zp * zp + (a + rho) * (a + rho)));
  const km = Math.sqrt((zm * zm + (a - rho) * (a - rho)) / (zm * zm + (a + rho) * (a + rho)));
  const Brho = B0 * a * (ap * cel(kp, 1, 1, -1) - am * cel(km, 1, 1, -1));   // alfa = a/sqrt(...)
  const Bz = B0 * a / (a + rho) * (bp * cel(kp, g * g, 1, g) - bm * cel(km, g * g, 1, g));
  return [Brho, Bz];
}
if (typeof module !== "undefined") module.exports = { cel, silindir };

export { silindir };
