/**
 * The picture of the web terminal in the README: the demo page in a headless browser, showing
 * the SINTRAN screen recorded in src/shared/test-data/host. Needs a built dist/ (npm run build).
 *
 *   node src/web/tests/screenshots/make-web-picture.mjs FILE.png
 *
 * src/c/tools/make-pictures.py web runs this and puts the browser window round the picture.
 */
import { readFileSync } from 'fs';
import { fileURLToPath } from 'url';
import puppeteer from 'puppeteer';
import '../../demo/serve.mjs'; // starts the demo server

const root = fileURLToPath(new URL('../..', import.meta.url));
const file = process.argv[2];
if (!file) throw new Error('usage: make-web-picture.mjs FILE.png');
const bytes = [...readFileSync(root + 'src/shared/test-data/host/s3-config-type93.bin')];

const browser = await puppeteer.launch({ headless: true });
const page = await browser.newPage();
await page.setViewport({ width: 1280, height: 800 });
await page.goto('http://localhost:3000/', { waitUntil: 'networkidle0' });
await page.select('#emulator-type', 'tdv2200');
await page.click('#vk-toggle');
await page.evaluate((host) => {
  window.demoTerminal.write('\x1b[2J\x1b[H');
  window.demoTerminal.write(String.fromCharCode(...host));
}, bytes);
await new Promise((done) => setTimeout(done, 1000)); // the keyboard and the canvas are drawn
await page.screenshot({ path: file });
await browser.close();
process.exit(0); // ends the demo server too
