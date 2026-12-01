#!/usr/bin/env bash
# Compute the sha256 CSP hashes of the inline <script> and <style> bodies in
# web/public/index.html exactly as browsers hash them.
#
#   scripts/csp-hashes.sh          print the script-src / style-src directives
#   scripts/csp-hashes.sh --check  fail when web/nginx/default.conf does not
#                                  carry those hashes (run from the git hooks/CI)
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
exec node - "$@" <<'NODE'
import { createHash } from "node:crypto";
import { readFileSync } from "node:fs";

const checkMode = process.argv.includes("--check");
const html = readFileSync("web/public/index.html", "utf8");

function inlineBodies(tag) {
  const pattern = new RegExp(`<${tag}(\\s[^>]*)?>([\\s\\S]*?)</${tag}>`, "g");
  const bodies = [];
  for (const match of html.matchAll(pattern)) {
    // A script with src= is external and is not hashed by CSP.
    if (tag === "script" && match[1] && /\bsrc\b/.test(match[1])) continue;
    bodies.push(match[2]);
  }
  return bodies;
}

function hashes(tag) {
  return inlineBodies(tag).map((body) =>
    createHash("sha256").update(body, "utf8").digest("base64"),
  );
}

const scriptHashes = hashes("script");
const styleHashes = hashes("style");

function directive(name, list) {
  return `${name} ${list.map((hash) => `'sha256-${hash}'`).join(" ")}`;
}

const script = directive("script-src", scriptHashes);
const style = directive("style-src", styleHashes);

if (!checkMode) {
  console.log(script);
  console.log(style);
  process.exit(0);
}

const conf = readFileSync("web/nginx/default.conf", "utf8");
const missing = [];
for (const hash of [...scriptHashes, ...styleHashes]) {
  if (!conf.includes(`'sha256-${hash}'`)) missing.push(hash);
}

if (missing.length > 0) {
  console.error("CSP hash mismatch: web/nginx/default.conf is missing:");
  for (const hash of missing) console.error(`  'sha256-${hash}'`);
  console.error("Run scripts/csp-hashes.sh and update the CSP header in web/nginx/default.conf.");
  process.exit(1);
}

console.log(
  `CSP ok: ${scriptHashes.length} script hash(es) and ${styleHashes.length} style hash(es) match web/nginx/default.conf.`,
);
NODE
