// Direct mDNS (multicast DNS) lookup of a `.local` host name, independent of the OS/Chromium resolver.
//
// Why: after the computer switches networks, macOS and Chromium can keep failing to resolve `<name>.local`
// (ERR_NAME_NOT_RESOLVED) for minutes - a cached negative answer or a resolver bound to the old network - even though
// the controller answers multicast queries immediately. Asking the network ourselves, on every interface, avoids that.
const dgram = require('node:dgram');
const os = require('node:os');

const MDNS_ADDR = '224.0.0.251';
const MDNS_PORT = 5353;

function buildQuery(host) {
  const labels = host.split('.').filter(Boolean);
  const name = Buffer.concat([
    ...labels.map((l) => Buffer.concat([Buffer.from([Buffer.byteLength(l)]), Buffer.from(l)])),
    Buffer.from([0]),
  ]);
  const header = Buffer.from([0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0]); // id 0, standard query, 1 question
  return Buffer.concat([header, name, Buffer.from([0, 1, 0, 1])]); // type A, class IN
}

// Reads a (possibly compressed) DNS name starting at `offset`; returns [lower-cased name, offset after it].
function readName(buf, offset) {
  const parts = [];
  let pos = offset;
  let next = -1;
  for (let guard = 0; guard < 32; guard++) {
    const len = buf[pos];
    if (len === undefined) throw new Error('truncated');
    if (len === 0) {
      pos += 1;
      break;
    }
    if ((len & 0xc0) === 0xc0) {
      if (next < 0) next = pos + 2;
      pos = ((len & 0x3f) << 8) | buf[pos + 1];
      continue;
    }
    parts.push(buf.toString('utf8', pos + 1, pos + 1 + len));
    pos += 1 + len;
  }
  return [parts.join('.').toLowerCase(), next >= 0 ? next : pos];
}

// Returns the first IPv4 address answered for `host`, or null.
function parseAnswer(buf, host) {
  try {
    const qd = buf.readUInt16BE(4);
    const an = buf.readUInt16BE(6) + buf.readUInt16BE(8) + buf.readUInt16BE(10);
    let pos = 12;
    for (let i = 0; i < qd; i++) pos = readName(buf, pos)[1] + 4;
    for (let i = 0; i < an; i++) {
      const [name, afterName] = readName(buf, pos);
      const type = buf.readUInt16BE(afterName);
      const rdLength = buf.readUInt16BE(afterName + 8);
      const rdata = afterName + 10;
      if (type === 1 && rdLength === 4 && name === host) {
        return `${buf[rdata]}.${buf[rdata + 1]}.${buf[rdata + 2]}.${buf[rdata + 3]}`;
      }
      pos = rdata + rdLength;
    }
  } catch {
    // malformed packet -> ignore
  }
  return null;
}

function localIPv4Addresses() {
  const out = [];
  for (const infos of Object.values(os.networkInterfaces())) {
    for (const info of infos ?? []) {
      if (info.family === 'IPv4' && !info.internal) out.push(info.address);
    }
  }
  return out;
}

function resolveMdns(host, timeoutMs = 3000) {
  const wanted = host.toLowerCase();
  const query = buildQuery(host);
  const addresses = localIPv4Addresses();
  if (addresses.length === 0) return Promise.resolve(null);

  return new Promise((resolve) => {
    const sockets = [];
    let finished = false;
    const finish = (ip) => {
      if (finished) return;
      finished = true;
      clearTimeout(timer);
      clearInterval(resend);
      for (const s of sockets) {
        try {
          s.close();
        } catch {
          // already closed
        }
      }
      resolve(ip);
    };
    const sendAll = () => {
      for (const s of sockets) {
        try {
          s.send(query, MDNS_PORT, MDNS_ADDR);
        } catch {
          // interface went away
        }
      }
    };
    for (const address of addresses) {
      const socket = dgram.createSocket({ type: 'udp4', reuseAddr: true });
      socket.on('error', () => {});
      socket.on('message', (msg) => {
        const ip = parseAnswer(msg, wanted);
        if (ip) finish(ip);
      });
      // Own ephemeral port: responders answer such (legacy) queries by unicast straight back to us.
      socket.bind(0, address, () => {
        try {
          socket.setMulticastInterface(address);
          socket.setMulticastTTL(255);
        } catch {
          return;
        }
        socket.send(query, MDNS_PORT, MDNS_ADDR);
      });
      sockets.push(socket);
    }
    const resend = setInterval(sendAll, 800); // multicast is lossy; ask again
    const timer = setTimeout(() => finish(null), timeoutMs);
  });
}

module.exports = { resolveMdns };
