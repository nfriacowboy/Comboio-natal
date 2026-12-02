// SSRF guard: only strict dotted-quad private IPv4 addresses may be targeted.
// Anything a URL parser could reinterpret (leading zeros, hex, octal, integer
// forms, hostnames, IPv6, whitespace) is rejected before it reaches a socket.

const DOTTED_QUAD = /^(\d{1,3})\.(\d{1,3})\.(\d{1,3})\.(\d{1,3})$/;

export function isPrivateIPv4(value) {
  if (typeof value !== 'string') return false;
  const match = DOTTED_QUAD.exec(value);
  if (!match) return false;

  const octets = [];
  for (let i = 1; i <= 4; i += 1) {
    const part = match[i];
    // Reject leading zeros: "010.0.0.1" is ambiguous (octal in some parsers).
    if (part.length > 1 && part[0] === '0') return false;
    const number = Number(part);
    if (!Number.isInteger(number) || number > 255) return false;
    octets.push(number);
  }

  const [a, b] = octets;
  if (a === 10) return true;
  if (a === 172 && b >= 16 && b <= 31) return true;
  if (a === 192 && b === 168) return true;
  return false;
}
