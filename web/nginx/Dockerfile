# Pinned by tag and digest. The page is copied as static files; the relay runs
# in its own image (web/server/Dockerfile).
FROM nginxinc/nginx-unprivileged:1.31.7-alpine@sha256:b5047b9b76845eac124358373c6852377c52e4b05834a47647e955dd91cb8f1e

# Take the alpine security fixes published after the pinned base was built
# (the images workflow fails on any fixable HIGH or CRITICAL finding).
USER root
RUN apk upgrade --no-cache

# The image runs as the nginx user (UID 101) and listens on 8080.
COPY nginx/default.conf /etc/nginx/conf.d/default.conf
COPY public /usr/share/nginx/html

USER 101
EXPOSE 8080
