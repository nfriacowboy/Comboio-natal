// IPv4 CIDR parsing and validation for the relay's ESP32 target allow-list.
// Pure module: no sockets, no environment access.
//
// Only an RFC 1918 network (10/8, 172.16/12 or 192.168/16) with a prefix of 16
// or longer is accepted. Host bits in the address are normalised away, so
// 192.168.1.37/24 becomes 192.168.1.0/24. Input is strict dotted-quad IPv4:
// leading zeros, hex, integer and IPv6 forms are rejected before use.

const DOTTED_QUAD = /^(\d{1,3})\.(\d{1,3})\.(\d{1,3})\.(\d{1,3})$/;
const PREFIX = /^\d{1,2}$/;
const MIN_PREFIX = 16;
const MAX_PREFIX = 32;

function parseOctets(value) {
  if (typeof value !== 'string') return null;
  const match = DOTTED_QUAD.exec(value);
  if (!match) return null;
  const octets = [];
  for (let i = 1; i <= 4; i += 1) {
    const part = match[i];
    // Reject leading zeros: "010.0.0.1" is ambiguous (octal in some parsers).
    if (part.length > 1 && part[0] === '0') return null;
    const number = Number(part);
    if (number > 255) return null;
    octets.push(number);
  }
  return octets;
}

function toUint32(octets) {
  return ((octets[0] << 24) | (octets[1] << 16) | (octets[2] << 8) | octets[3]) >>> 0;
}

function formatIPv4(value) {
  return `${value >>> 24}.${(value >>> 16) & 0xff}.${(value >>> 8) & 0xff}.${value & 0xff}`;
}

// The network has already been masked, so the first two octets decide membership
// of one of the three RFC 1918 blocks.
function isRfc1918Network(network) {
  const a = network >>> 24;
  if (a === 10) return true;
  if (a === 172) {
    const b = (network >>> 16) & 0xff;
    return b >= 16 && b <= 31;
  }
  return a === 192 && ((network >>> 16) & 0xff) === 168;
}

function maskFor(prefix) {
  return prefix === 0 ? 0 : (0xffffffff << (32 - prefix)) >>> 0;
}

/**
 * Parse "a.b.c.d/prefix" into a validated RFC 1918 network.
 * Throws Error with a one-line reason when the value cannot be used.
 *
 * @param {string} value
 * @returns {{ text: string, network: number, prefix: number, mask: number, contains: (ip: string) => boolean }}
 */
export function parseCidr(value) {
  if (typeof value !== 'string' || value === '') {
    throw new Error('expected an IPv4 CIDR such as 192.168.1.0/24');
  }
  const parts = value.split('/');
  if (parts.length !== 2) {
    throw new Error('expected an IPv4 CIDR such as 192.168.1.0/24');
  }
  const [address, prefixText] = parts;
  const octets = parseOctets(address);
  if (!octets) {
    throw new Error(`'${address}' is not a strict dotted-quad IPv4 address`);
  }
  if (!PREFIX.test(prefixText)) {
    throw new Error(`'${prefixText}' is not a prefix length`);
  }
  const prefix = Number(prefixText);
  if (prefix < MIN_PREFIX || prefix > MAX_PREFIX) {
    throw new Error(`prefix /${prefix} is outside /${MIN_PREFIX}../${MAX_PREFIX}`);
  }

  const ip = toUint32(octets);
  const mask = maskFor(prefix);
  const network = (ip & mask) >>> 0;
  if (!isRfc1918Network(network)) {
    throw new Error('not an RFC 1918 private network (10/8, 172.16/12 or 192.168/16)');
  }

  return {
    text: `${formatIPv4(network)}/${prefix}`,
    network,
    prefix,
    mask,
    contains(ip) {
      const parsed = parseOctets(ip);
      return parsed !== null && ((toUint32(parsed) & mask) >>> 0) === network;
    },
  };
}
