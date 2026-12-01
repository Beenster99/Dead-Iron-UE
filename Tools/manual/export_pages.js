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
  // For the fault-finding board (Docs/Manuals.md "Opening a book at a page"): each fault's entry by its
  // Sim/Fix fault id, and each job's page by the job's id and by every part (slot) it takes off.
  info.faults = {};
  info.jobs = {};
  for (const [a, pg] of Object.entries(info.anchors)) if (a.startsWith('fault-')) info.faults[a.slice(6)] = pg;
  const dataPath = path.join(book, '..', 'data.json');
  if (fs.existsSync(dataPath)) {
    const data = JSON.parse(fs.readFileSync(dataPath, 'utf8'));
    // Each job page's "Remove first" list and the fixing points ringed on its picture, for SimTest/Manuals to
    // check against the game's own teardown rules (Sim/Manuals/Removal.h) and the part's bolts.
    const coPath = path.join(book, '..', 'img', 'callouts.json');
    const co = fs.existsSync(coPath) ? JSON.parse(fs.readFileSync(coPath, 'utf8')) : {};
    info.removeFirst = {};
    for (const [jid, j] of Object.entries(data.jobs || {})) {
      const pins = ((co['job_' + jid] || {}).pins || []).length;
      info.removeFirst[jid] = { part: j.parts[0], parts: j.parts, steps: j.removeSteps || [], fixing: j.fixing, pins: pins };
    }
    for (const [jid, j] of Object.entries(data.jobs || {})) {
      const pg = info.anchors['job-' + jid];
      if (pg === undefined) continue;
      if (!(jid in info.jobs)) info.jobs[jid] = pg;
      for (const part of j.parts || []) if (!(part in info.jobs)) info.jobs[part] = pg;
    }
  }
  fs.writeFileSync(path.join(out, 'pages.json'), JSON.stringify(info));
  console.log(out, info.pages.length, 'pages');
  await b.close();
})();
