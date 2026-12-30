# Serves the browser version behind a proxy that gives https.
# The web archive holds no game data: the player picks their own files, and these stay in the browser.
# The engine comes from the latest release. The page comes from this repository, so it can be newer.
#   docker build -f docker/web-host/Dockerfile .
FROM caddy:2.11.9-alpine@sha256:003a97808e781aa9f7e75cc2f43d34d461099031faf5e20faefb9f61126836f0
RUN apk upgrade --no-cache
ADD https://github.com/Mheaus/tron-2.0/releases/latest/download/SHA256SUMS /tmp/SHA256SUMS
RUN set -eu; cd /tmp; \
    zip=$(awk '$2 ~ /-web\.zip$/ { print $2 }' SHA256SUMS); version=${zip#tron2-}; version=${version%-web.zip}; \
    wget -q "https://github.com/Mheaus/tron-2.0/releases/download/$version/$zip"; \
    grep "  $zip\$" SHA256SUMS | sha256sum -c -; \
    unzip -q "$zip"; mv "tron2-$version-web/build" "tron2-$version-web/run" "tron2-$version-web/site" /srv/; \
    rm -rf /tmp/*; echo "$version" > /srv/version.txt
COPY platform/web/run/browser /srv/site
RUN mv /srv/version.txt /srv/site/version.txt
COPY docker/web-host/Caddyfile /etc/caddy/Caddyfile
USER 65534:65534
ENV XDG_CONFIG_HOME=/tmp XDG_DATA_HOME=/tmp
EXPOSE 8080
HEALTHCHECK --interval=30s --timeout=3s CMD wget -q -O /dev/null http://127.0.0.1:8080/index.html
