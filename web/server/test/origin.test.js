import test from 'node:test';
import assert from 'node:assert/strict';
import { parseAllowedOrigins, isSameOriginRequest } from '../src/origin.js';

test('parses a comma-separated list, trimming and de-duplicating', () => {
  const set = parseAllowedOrigins(' https://a.example , https://b.example:8443 ,, https://a.example ');
  assert.deepEqual([...set].sort(), ['https://a.example', 'https://b.example:8443']);
});

test('an empty or missing value is an empty set', () => {
  assert.equal(parseAllowedOrigins('').size, 0);
  assert.equal(parseAllowedOrigins('   ').size, 0);
  assert.equal(parseAllowedOrigins(undefined).size, 0);
  assert.equal(parseAllowedOrigins(null).size, 0);
});

test('normalises the origin: default port dropped, host lowercased, trailing slash gone', () => {
  assert.deepEqual([...parseAllowedOrigins('https://host.example:443')], ['https://host.example']);
  assert.deepEqual([...parseAllowedOrigins('http://host.example:80')], ['http://host.example']);
  assert.deepEqual([...parseAllowedOrigins('https://host.example:8443')], ['https://host.example:8443']);
  assert.deepEqual([...parseAllowedOrigins('https://host.example/')], ['https://host.example']);
  assert.deepEqual([...parseAllowedOrigins('HTTPS://Example.COM')], ['https://example.com']);
});

test('rejects entries with a path, query, fragment or credentials', () => {
  for (const text of [
    'https://host.example/app',
    'https://host.example?x=1',
    'https://host.example/#top',
    'https://user:pass@host.example',
  ]) {
    assert.throws(() => parseAllowedOrigins(text), /origin without path|credentials/, text);
  }
});

test('rejects non-http(s) schemes and malformed entries', () => {
  for (const text of ['ftp://host.example', 'ws://host.example', 'file:///tmp', 'not a url', 'null', 'https://']) {
    assert.throws(() => parseAllowedOrigins(text), Error, text);
  }
});

test('isSameOriginRequest accepts same-origin fetch metadata', () => {
  const allowed = new Set();
  assert.equal(isSameOriginRequest({ 'sec-fetch-site': 'same-origin' }, allowed), true);
  // The fetch metadata wins even when a foreign Origin is present.
  assert.equal(
    isSameOriginRequest({ 'sec-fetch-site': 'same-origin', origin: 'https://evil.example' }, allowed),
    true,
  );
});

test('isSameOriginRequest accepts only the listed origins', () => {
  const allowed = parseAllowedOrigins('https://host.example:8443');
  assert.equal(isSameOriginRequest({ origin: 'https://host.example:8443' }, allowed), true);
  assert.equal(isSameOriginRequest({ origin: 'https://other.example:8443' }, allowed), false);
  assert.equal(isSameOriginRequest({ origin: 'https://host.example' }, allowed), false);
});

test('default ports compare equal on the request side', () => {
  assert.equal(isSameOriginRequest({ origin: 'https://host.example' }, parseAllowedOrigins('https://host.example:443')), true);
  assert.equal(isSameOriginRequest({ origin: 'https://host.example:443' }, parseAllowedOrigins('https://host.example')), true);
  assert.equal(isSameOriginRequest({ origin: 'HTTPS://HOST.EXAMPLE' }, parseAllowedOrigins('https://host.example')), true);
});

test('isSameOriginRequest never accepts null, missing or malformed origins', () => {
  const allowed = parseAllowedOrigins('https://host.example');
  for (const headers of [
    {},
    { origin: 'null' },
    { origin: '' },
    { origin: 'https://host.example/path' },
    { origin: 'https://host.example?x=1' },
    { origin: 'ftp://host.example' },
    { origin: 'http://' },
    { origin: 'not a url' },
    { 'sec-fetch-site': 'same-site' },
    { 'sec-fetch-site': 'cross-site', origin: 'https://evil.example' },
  ]) {
    assert.equal(isSameOriginRequest(headers, allowed), false, JSON.stringify(headers));
  }
});

test('a listed Origin wins over cross-site fetch metadata', () => {
  const allowed = parseAllowedOrigins('https://host.example:8443');
  assert.equal(
    isSameOriginRequest({ 'sec-fetch-site': 'cross-site', origin: 'https://host.example:8443' }, allowed),
    true,
  );
  assert.equal(
    isSameOriginRequest({ 'sec-fetch-site': 'same-site', origin: 'https://host.example:8443' }, allowed),
    true,
  );
});
