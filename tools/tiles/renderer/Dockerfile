# Renders the Cardputer's map packs (tools/tiles/build_packs.py builds and runs this image).
# MapLibre Native's prebuilt binary targets Ubuntu 24.04 and draws with OpenGL (EGL), rendered in software by Mesa:
# no GPU needed. Everything is pinned, so that the same catalog gives the same tiles.
FROM ubuntu:24.04
ARG NODE_VERSION=22.22.1
ARG PMTILES_VERSION=1.31.2
ARG ASSETS_COMMIT=028c18f713baecad011301ff7a69acc39bcc2ae7
RUN apt-get update && apt-get install -y --no-install-recommends \
      libopengl0 libegl1 libgles2 libgl1-mesa-dri libcurl4t64 libuv1t64 libjpeg8 libwebp7 libicu74 libpng16-16t64 \
      ca-certificates curl xz-utils unzip xvfb xauth \
    && curl -fsSL https://nodejs.org/dist/v${NODE_VERSION}/node-v${NODE_VERSION}-linux-x64.tar.xz \
       | tar -xJ -C /usr/local --strip-components=1 \
    && curl -fsSL https://github.com/protomaps/go-pmtiles/releases/download/v${PMTILES_VERSION}/go-pmtiles_${PMTILES_VERSION}_Linux_x86_64.tar.gz \
       | tar -xz -C /usr/local/bin pmtiles \
    && curl -fsSL -o /tmp/assets.zip https://github.com/protomaps/basemaps-assets/archive/${ASSETS_COMMIT}.zip \
    && unzip -q /tmp/assets.zip -d /tmp && mv /tmp/basemaps-assets-${ASSETS_COMMIT} /assets && rm /tmp/assets.zip \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /app
COPY package.json package-lock.json ./
RUN npm ci --omit=dev --no-audit --no-fund
COPY render.mjs ./
