// Dead Iron weather.ts traces for SimTest (Tools/weather/make_weather_gold.sh runs this in a scratch copy).
import { newWeather, stepWeather, weatherNow, forecastCard, wetSoftness } from './src/sim/weather.ts';
const out: any = {};
for (const [seed, diff] of [[1, 'changeable'], [12345, 'wet'], [777, 'settled']] as const) {
  const w = newWeather(seed, diff as any);
  const trace: any[] = [];
  for (let i = 0; i < 2400; i++) {
    stepWeather(w, 0.05);
    if (i % 40 === 0) { const n = weatherNow(w); trace.push([w.hours, n.kind, n.rain, n.cloud, n.fog, w.open, w.forest, w.flood, w.rng, w.spells.length]); }
  }
  out[`${seed}_${diff}`] = { trace, card: forecastCard(w, 10.5), spells: w.spells };
}
out.wetSoft = [[0.3,0.9,0],[0.3,0.9,1],[0.3,0.9,2],[0.6,0.1,0],[0.04,0.7,1]].map(([s,w,f]) => wetSoftness(s,w,f));
console.log(JSON.stringify(out));
