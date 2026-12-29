# Serves the browser version of a release behind a proxy that gives https.
# The web archive holds no game data: the player picks their own files, and these stay in the browser.
# The engine comes from the release. The page comes from this repository, so it can be newer.
#   docker build -f docker/web-host/Dockerfile --build-arg VERSION=v0.3.1 --build-arg SHA256=<line of SHA256SUMS> .
FROM caddy:2.11.9-alpine@sha256:003a97808e781aa9f7e75cc2f43d34d461099031faf5e20faefb9f61126836f0
RUN apk upgrade --no-cache
ARG VERSION
ARG SHA256
ADD --checksum=sha256:${SHA256} https://github.com/Mheaus/tron-2.0/releases/download/${VERSION}/tron2-${VERSION}-web.zip /tmp/web.zip
RUN unzip -q /tmp/web.zip -d /tmp && mv /tmp/tron2-${VERSION}-web/build /tmp/tron2-${VERSION}-web/run /tmp/tron2-${VERSION}-web/site /srv/ && rm -rf /tmp/web.zip /tmp/tron2-*
COPY platform/web/run/browser /srv/site
COPY docker/web-host/Caddyfile /etc/caddy/Caddyfile
USER 65534:65534
ENV XDG_CONFIG_HOME=/tmp XDG_DATA_HOME=/tmp
EXPOSE 8080
HEALTHCHECK --interval=30s --timeout=3s CMD wget -q -O /dev/null http://127.0.0.1:8080/index.html
