import test from 'node:test';
import assert from 'node:assert/strict';
import { isPrivateIPv4 } from '../src/ip.js';

test('isPrivateIPv4 accepts the allowed private ranges', () => {
  const allowed = [
    '10.0.0.0',
    '10.1.2.3',
    '10.255.255.255',
    '172.16.0.0',
    '172.20.10.1',
    '172.31.255.255',
    '192.168.0.0',
    '192.168.0.1',
    '192.168.255.255',
  ];
  for (const ip of allowed) {
    assert.equal(isPrivateIPv4(ip), true, `${ip} should be accepted`);
  }
});

test('isPrivateIPv4 rejects loopback, link-local and public addresses', () => {
  const rejected = [
    '127.0.0.1',
    '127.255.255.255',
    '169.254.1.1',
    '169.254.169.254',
    '0.0.0.0',
    '255.255.255.255',
    '8.8.8.8',
    '1.1.1.1',
    '11.0.0.1',
    '9.255.255.255',
    '172.15.0.1',
    '172.32.0.1',
    '192.169.0.1',
    '192.167.0.1',
    '224.0.0.1',
  ];
  for (const ip of rejected) {
    assert.equal(isPrivateIPv4(ip), false, `${ip} should be rejected`);
  }
});

test('isPrivateIPv4 rejects non-strict dotted-quad forms', () => {
  const rejected = [
    '010.0.0.1',
    '192.168.01.1',
    '192.168.1.01',
    '0x7f.0.0.1',
    '0x0a.0.0.1',
    '0177.0.0.1',
    '3232235777',
    '168430081',
    'localhost',
    'my-router',
    '::ffff:192.168.1.2',
    '::1',
    'fe80::1',
    ' 192.168.1.1',
    '192.168.1.1 ',
    '192.168.1.1\n',
    '.192.168.1.1',
    '192.168.1.1.',
    '192.168.1',
    '192.168.1.1.1',
    '192.168.1.256',
    '192.168.1.-1',
    '192.168.1.1,192.168.1.2',
    '',
  ];
  for (const ip of rejected) {
    assert.equal(isPrivateIPv4(ip), false, `${JSON.stringify(ip)} should be rejected`);
  }
});

test('isPrivateIPv4 rejects non-string input', () => {
  for (const value of [undefined, null, 10, 1234, {}, [], ['10.0.0.1']]) {
    assert.equal(isPrivateIPv4(value), false);
  }
});
