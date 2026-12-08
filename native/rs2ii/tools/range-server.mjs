#!/usr/bin/env node
// A stand-in for the update service a player can reach (D336, docs/BUILD-AND-TEST.md, "The update over Wi-Fi"): the
// same as tools/range-server.py, in Node, so that it runs on Windows itself, where a player on the home network reaches
// it (WSL's own address is behind Windows' NAT), and under Node's existing firewall rule. Serves a folder over plain
// HTTP, which only a development build takes, with ranges (206), a 404 for anything missing, and `.cut` in the folder
// holding "K N": K ranged answers whole, then the next stops after N bytes and closes, as a dropped connection does.
//
//   node tools/range-server.mjs ROOT PORT [ADDRESS]     ADDRESS 127.0.0.1 if not given
import { createServer } from 'node:http';
import { readFileSync, existsSync, statSync, writeFileSync, unlinkSync } from 'node:fs';
import { resolve, join, sep } from 'node:path';

const [root, port, address = '127.0.0.1'] = process.argv.slice(2);
const top = resolve(root);
createServer((req, res) => {
  const path = resolve(join(top, decodeURIComponent(req.url.split('?')[0])));
  const log = (status, extra = '') => console.log(`${new Date().toISOString()} ${req.socket.remoteAddress} ${req.method} ${req.url} ${status}${extra}`);
  if (req.method !== 'GET' || !path.startsWith(top + sep) || !existsSync(path) || !statSync(path).isFile()) {
    res.writeHead(404, { 'Content-Type': 'text/plain', 'Content-Length': 10 }).end('Not here.\n');
    return log(404);
  }
  const data = readFileSync(path);
  const asked = /^bytes=(\d+)-(\d*)$/.exec(req.headers.range ?? '');
  if (!asked) {
    res.writeHead(200, { 'Content-Length': data.length }).end(data);
    return log(200);
  }
  const first = Number(asked[1]);
  const last = Math.min(asked[2] ? Number(asked[2]) : data.length - 1, data.length - 1);
  if (first >= data.length) {
    res.writeHead(416, { 'Content-Range': `bytes */${data.length}`, 'Content-Length': 0 }).end();
    return log(416);
  }
  const part = data.subarray(first, last + 1);
  res.writeHead(206, { 'Content-Range': `bytes ${first}-${last}/${data.length}`, 'Content-Length': part.length });
  const cut = join(top, '.cut');
  if (existsSync(cut)) {
    const [k, n] = readFileSync(cut, 'utf8').trim().split(/\s+/).map(Number);
    if (k > 0) writeFileSync(cut, `${k - 1} ${n}`);
    else {
      unlinkSync(cut);
      res.write(part.subarray(0, n));
      log(206, ` ${first}-${last}, cut after ${n}`);
      return res.socket.destroy();
    }
  }
  res.end(part);
  log(206, ` ${first}-${last}`);
}).listen(Number(port), address, () => console.log(`range-server: ${top} on http://${address}:${port}/`));
