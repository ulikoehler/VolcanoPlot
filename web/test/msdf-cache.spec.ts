import { test, expect } from '@playwright/test';
import { createServer } from 'node:http';
import { readFileSync } from 'node:fs';
import { join } from 'node:path';
const ROOT = '/home/uli/dev/VolcanoPlot/web';
const MIME: Record<string, string> = {
    '.html': 'text/html', '.js': 'text/javascript', '.mjs': 'text/javascript',
    '.wasm': 'application/wasm', '.ts': 'text/javascript', '.data': 'application/octet-stream' };
let server: ReturnType<typeof createServer>; let port = 0;
test.beforeAll(async () => {
    server = createServer((req, res) => {
        const p = join(ROOT, decodeURIComponent((req.url ?? '/').split('?')[0]));
        try { const body = readFileSync(p);
            res.writeHead(200, { 'content-type': MIME[p.slice(p.lastIndexOf('.'))] ?? 'application/octet-stream' });
            res.end(body);
        } catch { res.writeHead(404); res.end(); }
    });
    await new Promise<void>(r => server.listen(0, r));
    port = (server.address() as any).port;
});
test.afterAll(() => server.close());

const URL = () => `http://localhost:${port}/demo/msdf.html`;

test('msdf atlas persists to IndexedDB across reloads', async ({ page }) => {
    // First visit: generates the atlas, saves PNG+CSV to the IDBFS
    // mount, flushes to IndexedDB.
    await page.goto(URL());
    await page.waitForFunction(
        () => (window as any).vpResult !== undefined ||
              (window as any).vpError !== undefined,
        { timeout: 120_000 });
    expect(await page.evaluate(() => (window as any).vpError)).toBeUndefined();
    // Give FS.syncfs(false) a moment to commit.
    await page.waitForTimeout(3000);

    const dbs = await page.evaluate(async () => {
        if (!indexedDB.databases) return ['no-api'];
        return (await indexedDB.databases()).map(d => d.name);
    });
    console.log('IDB databases:', JSON.stringify(dbs));
    expect(dbs.length).toBeGreaterThan(0);

    // Second visit (same browser context → same IndexedDB): the
    // IDBFS populate must surface atlas files in /glyb-atlas-cache.
    await page.goto(URL());
    await page.waitForFunction(
        () => (window as any).vpResult !== undefined ||
              (window as any).vpError !== undefined,
        { timeout: 120_000 });
    expect(await page.evaluate(() => (window as any).vpError)).toBeUndefined();

    const files = await page.evaluate(async () => {
        const vp = (window as any).vp as any;
        const mod = vp?.mod;
        const FS = mod?.FS;
        if (!FS) return ['no-fs'];
        try { return FS.readdir('/glyb-atlas-cache'); }
        catch (e) { return ['readdir-failed: ' + String(e)]; }
    });
    console.log('cache files:', JSON.stringify(files));
    expect(files.some(f => String(f).endsWith('.atlas.png'))).toBe(true);
    expect(files.some(f => String(f).endsWith('.atlas.csv'))).toBe(true);
});
