# Pinned by tag and digest (resolved with `docker inspect` on 2026-12-01).
FROM node:22-alpine@sha256:1314fb30ec37592d5845e5a160d522c0e680972aa534549940b8d73bde88481a

# Take the alpine security fixes published after the pinned base was built
# (the images workflow fails on any fixable HIGH or CRITICAL finding).
RUN apk upgrade --no-cache

ENV NODE_ENV=production
WORKDIR /app

COPY package.json package-lock.json ./
# The relay runs with node alone. npm, corepack and yarn are only needed for the
# install above, and their own bundled dependencies carry findings the images
# workflow fails on, so they are removed from the final filesystem.
RUN npm ci --omit=dev && npm cache clean --force \
    && rm -rf /usr/local/lib/node_modules/npm /usr/local/lib/node_modules/corepack \
       /opt/yarn-* /root/.npm \
       /usr/local/bin/npm /usr/local/bin/npx /usr/local/bin/corepack \
       /usr/local/bin/yarn /usr/local/bin/yarnpkg

COPY src ./src

# The relay only reads; compose adds read_only and drops all capabilities.
USER node
EXPOSE 3000

HEALTHCHECK --interval=30s --timeout=5s --start-period=5s --retries=3 \
  CMD node -e "fetch('http://127.0.0.1:3000/api/health').then((r) => process.exit(r.ok ? 0 : 1)).catch(() => process.exit(1))"

CMD ["node", "src/index.js"]
