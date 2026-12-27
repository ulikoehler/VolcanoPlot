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
test('msdf text renders', async ({ page }) => {
    const errors: string[] = [];
    page.on('pageerror', e => errors.push(String(e)));
    page.on('console', m => { const t = m.text();
        if (!/404|favicon/.test(t)) errors.push('CON: ' + t.slice(0, 300)); });
    await page.goto(`http://localhost:${port}/demo/msdf-fallback.html`);
    await page.waitForFunction(
        () => (window as any).vpResult !== undefined ||
              (window as any).vpError !== undefined,
        { timeout: 120_000 });
    const err = await page.evaluate(() => (window as any).vpError);
    expect(err).toBeUndefined();
    const res = await page.evaluate(() => (window as any).vpResult);
    console.log('RESULT:', res);
    expect(res).toMatch(/dark=([1-9]\d*)/);
});
