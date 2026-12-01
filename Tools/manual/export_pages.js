// Turns a laid-out book (book/index.html from make_preview.py) into what the game's reader shows: one JPEG per
// page, and pages.json with each page's words (for search), its links (where a click goes) and the contents.
// Usage: node Tools/manual/export_pages.js build/manual/<kind>/book Data/Manuals/<kind> [scale]
// Needs Playwright (Chromium). The game never runs a browser: it only shows these pictures.
const { chromium } = require('playwright');
const fs = require('fs');
const path = require('path');
(async () => {
  const [book, out, sc] = process.argv.slice(2);
  const scale = parseFloat(sc || '1.5');
  fs.mkdirSync(path.join(out, 'pages'), { recursive: true });
  for (const f of fs.readdirSync(path.join(out, 'pages'))) fs.unlinkSync(path.join(out, 'pages', f));
  const b = await chromium.launch();
  const p = await b.newPage({ viewport: { width: 700, height: 960 }, deviceScaleFactor: scale });
  p.on('pageerror', e => { console.error('PAGEERR', e.message); process.exitCode = 1; });
  await p.goto('file://' + path.resolve(book, 'index.html') + '#export');
  await p.waitForFunction(() => window.DIBook && window.DIBook.ready, null, { timeout: 60000 });
  const info = await p.evaluate(() => window.DIBook.info());
  for (let i = 0; i < info.pages.length; i++) {
    await p.evaluate(i => window.DIBook.solo(i), i);
    await p.waitForTimeout(30);
    const el = await p.$('#solo .page');
    await el.screenshot({ path: path.join(out, 'pages', String(i).padStart(3, '0') + '.jpg'), type: 'jpeg', quality: 78 });
  }
  info.scale = scale;
  fs.writeFileSync(path.join(out, 'pages.json'), JSON.stringify(info));
  console.log(out, info.pages.length, 'pages');
  await b.close();
})();
