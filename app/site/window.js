/* the drawing in the window, still at a place 0 to 1 (paint) and moving once (run, over D ms; rest is where it stops). SPDX-License-Identifier: MPL-2.0 */
const c = document.getElementById("win"), still = matchMedia("(prefers-reduced-motion: reduce)").matches;
/* a wavetable as a landscape: the scan goes through it once, from the plain waves to the bright ones, and rests */
const N = 30, P = 120, wave = (t, x) => { let v = 0; for (let k = 1; k <= 11; k++) v += Math.sin(2 * Math.PI * k * x + k * .7) * Math.exp(-Math.pow((k - 1 - t * 9) / (1.1 + t * 2), 2)) / Math.pow(k, .55); return v; };
const paint = s => { const W = c.width, H = c.height, g = c.getContext("2d"); g.clearRect(0, 0, W, H); g.lineJoin = "round";
  for (let i = N - 1; i >= 0; i--) { const t = i / (N - 1), x0 = W * (.02 + .33 * t), y0 = H * (.80 - .56 * t), w = W * .62, a = H * .115, on = Math.round(s * (N - 1)) === i; g.beginPath(); for (let k = 0; k <= P; k++) { const x = x0 + w * k / P, y = y0 + H * .10 * k / P * (1 - t) - a * wave(t, k / P); k ? g.lineTo(x, y) : g.moveTo(x, y); }
    g.strokeStyle = on ? "#fff" : `rgb(${70 + 70 * (1 - t) | 0},${110 + 95 * (1 - t) | 0},${205 + 45 * (1 - t) | 0})`; g.lineWidth = (on ? 3.4 : 1.35) * W / 900; g.stroke(); } };
const D = 2600, rest = .38, run = u => paint(u < .72 ? u / .72 : 1 - (1 - rest) * (1 - Math.pow(1 - (u - .72) / .28, 3)));
