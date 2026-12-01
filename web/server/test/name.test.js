import test from 'node:test';
import assert from 'node:assert/strict';
import { isValidUploadName } from '../src/name.js';

test('isValidUploadName accepts mp3 names allowed by the firmware rule', () => {
  const valid = [
    'a.mp3',
    'Song.mp3',
    'Jingle_Bells.mp3',
    'A_b-1.mp3',
    'song.MP3',
    'song.Mp3',
    '12345678.mp3',
    `${'a'.repeat(59)}.mp3`, // 63 chars
    'a.b-c_d.mp3',
  ];
  for (const name of valid) {
    assert.equal(isValidUploadName(name), true, `${name} should be accepted`);
  }
});

test('isValidUploadName rejects wrong extension, length and dot rules', () => {
  const invalid = [
    'a.mp3.wav',
    'songwav',
    'song.mp3x',
    'song.mp3.',
    'song.wav',
    'mp3',
    'abcd', // shorter than 5
    `${'a'.repeat(60)}.mp3`, // 64 chars
    '.hidden.mp3',
    '..mp3',
    'a..mp3',
    'song.mp3\n',
    ' song.mp3',
    'song.mp3 ',
  ];
  for (const name of invalid) {
    assert.equal(isValidUploadName(name), false, `${JSON.stringify(name)} should be rejected`);
  }
});

test('isValidUploadName rejects path separators, control and non-ASCII characters', () => {
  const invalid = [
    'a/b.mp3',
    'a\\b.mp3',
    '../song.mp3',
    'sub/song.mp3',
    'song with space.mp3',
    'song\t.mp3',
    'song\u0000.mp3',
    'canção.mp3',
    'song?.mp3',
    'song*.mp3',
  ];
  for (const name of invalid) {
    assert.equal(isValidUploadName(name), false, `${JSON.stringify(name)} should be rejected`);
  }
});

test('isValidUploadName rejects non-string input', () => {
  for (const value of [undefined, null, 123, {}, ['a.mp3']]) {
    assert.equal(isValidUploadName(value), false);
  }
});
