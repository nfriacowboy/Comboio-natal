// Upload file name rule, identical to the firmware's isValidUploadName
// (firmware/lib/protocol/src/protocol.cpp).

const ALLOWED_CHARS = /^[A-Za-z0-9_.-]+$/;
const MIN_LENGTH = 5; // "a.mp3"
const MAX_LENGTH = 63;

export function isValidUploadName(name) {
  if (typeof name !== 'string') return false;
  if (name.length < MIN_LENGTH || name.length > MAX_LENGTH) return false;
  if (!ALLOWED_CHARS.test(name)) return false;
  if (name.startsWith('.')) return false;
  if (name.includes('..')) return false;
  if (name.includes('/') || name.includes('\\')) return false;
  return name.toLowerCase().endsWith('.mp3');
}
