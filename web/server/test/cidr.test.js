import test from 'node:test';
import assert from 'node:assert/strict';
import { parseCidr } from '../src/cidr.js';

test('accepts the three RFC 1918 blocks with a prefix of /16 or longer', () => {
  for (const text of ['10.20.0.0/16', '10.1.2.3/32', '172.16.0.0/16', '172.31.0.0/16', '192.168.0.0/16', '192.168.1.0/24']) {
    const cidr = parseCidr(text);
    assert.equal(cidr.text, text);
  }
});

test('normalises host bits to the network address', () => {
  const cidr = parseCidr('192.168.1.37/24');
  assert.equal(cidr.text, '192.168.1.0/24');
  assert.equal(cidr.network, 0xc0a80100);
  assert.equal(cidr.prefix, 24);
  assert.equal(cidr.mask, 0xffffff00);
  assert.equal(parseCidr('10.5.5.5/16').text, '10.5.0.0/16');
  assert.equal(parseCidr('172.20.9.9/16').text, '172.20.0.0/16');
});

test('contains() matches only addresses inside the network', () => {
  const cidr = parseCidr('192.168.1.0/24');
  assert.equal(cidr.contains('192.168.1.0'), true);
  assert.equal(cidr.contains('192.168.1.1'), true);
  assert.equal(cidr.contains('192.168.1.255'), true);
  assert.equal(cidr.contains('192.168.2.1'), false);
  assert.equal(cidr.contains('10.0.0.1'), false);
  assert.equal(cidr.contains('8.8.8.8'), false);

  const host = parseCidr('192.168.1.5/32');
  assert.equal(host.text, '192.168.1.5/32');
  assert.equal(host.contains('192.168.1.5'), true);
  assert.equal(host.contains('192.168.1.4'), false);
});

test('contains() rejects anything that is not a strict dotted quad', () => {
  const cidr = parseCidr('10.0.0.0/16');
  for (const value of ['10.0.0.256', '10.0.01.1', '10.0.0', '10.0.0.1.5', '10.0.0.1 ', ' 10.0.0.1', '10.0.0.1\n', 'localhost', '::1', '', null, undefined]) {
    assert.equal(cidr.contains(value), false, `expected contains(${JSON.stringify(value)}) to be false`);
  }
});

test('rejects a prefix shorter than /16', () => {
  for (const text of ['192.168.0.0/15', '10.0.0.0/8', '172.16.0.0/12']) {
    assert.throws(() => parseCidr(text), /is outside \/16\.\.\/32/, text);
  }
});

test('rejects an invalid prefix', () => {
  for (const text of ['192.168.1.0/33', '192.168.1.0/-1', '192.168.1.0/abc', '192.168.1.0/', '192.168.1.0/24/8', '192.168.1.0']) {
    assert.throws(() => parseCidr(text), Error, text);
  }
});

test('rejects public, loopback and link-local networks', () => {
  for (const text of ['8.8.8.0/24', '1.1.1.0/24', '127.0.0.0/16', '169.254.0.0/16', '0.0.0.0/16', '192.169.0.0/16', '172.15.0.0/16', '172.32.0.0/16', '11.0.0.0/16']) {
    assert.throws(() => parseCidr(text), /RFC 1918 private network/, text);
  }
});

test('rejects bad octets and sloppy address forms', () => {
  for (const text of ['192.168.1/24', '192.168.1.0.5/24', '192.168.1.999/24', '192.168.1.-1/24', '192.168.01.0/24', '192.168.1.a/24', ' 192.168.1.0/24', '192.168.1.0/ 24', '0x0a.0.0.1/24']) {
    assert.throws(() => parseCidr(text), Error, text);
  }
});

test('rejects an empty or missing value', () => {
  assert.throws(() => parseCidr(''), /expected an IPv4 CIDR/);
  assert.throws(() => parseCidr(undefined), /expected an IPv4 CIDR/);
  assert.throws(() => parseCidr(null), /expected an IPv4 CIDR/);
});
