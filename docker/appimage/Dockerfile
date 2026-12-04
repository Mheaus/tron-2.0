# The build image of the Linux AppImage (tools/release/appimage.sh).
# Ubuntu 22.04 gives glibc 2.35 and the libstdc++ of GCC 12: the AppImage runs on that system and newer ones.
# The image of docker/linux (Debian trixie) stays the development image.
FROM ubuntu:22.04@sha256:b000e69a50ff940390233025e7a337fb8469b509e2334fa4d018ac30f3e18cdb

ARG DXVK_NATIVE_TAG=native-1.9.2b
ARG NODE_VERSION=24.22.3
ARG NODE_SHA256_X64=4f2b175a6d53a5c617a80dba2676238a0688cef28c6da4eba35c7d844e66fcfb
ARG NODE_SHA256_ARM64=6e51a2ada00f0011cc266f65d98922b403d7ad88f809ca2aa615a5fe1ce6e86c
# AppImage type 2 runtime, release 20251108 of github.com/AppImage/type2-runtime.
ARG RUNTIME_TAG=20251108
ARG RUNTIME_SHA256_X86_64=2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d
ARG RUNTIME_SHA256_AARCH64=00cbdfcf917cc6c0ff6d3347d59e0ca1f7f45a6df1a428a0d6d8a78664d87444
# The libraries that an AppImage takes from the host system (github.com/AppImageCommunity/pkg2appimage).
ARG EXCLUDELIST_COMMIT=15a64c20dc23a0154622ba25829364323903b6b5
ARG EXCLUDELIST_SHA256=50db0f894f34b169c47a5cbc0c17dbab61e9edebca5bc8269a1e6ac1bf4bdad9

RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
      build-essential cmake ninja-build meson pkg-config git ca-certificates curl xz-utils file \
      glslang-tools libvulkan-dev libsdl2-dev libopenal-dev libmpg123-dev squashfs-tools patchelf ccache \
    && rm -rf /var/lib/apt/lists/*

RUN case "$(uname -m)" in \
      x86_64) arch=x64; sum=$NODE_SHA256_X64 ;; \
      aarch64) arch=arm64; sum=$NODE_SHA256_ARM64 ;; \
    esac \
    && curl -fsSL -o /tmp/node.tar.xz "https://nodejs.org/dist/v$NODE_VERSION/node-v$NODE_VERSION-linux-$arch.tar.xz" \
    && echo "$sum  /tmp/node.tar.xz" | sha256sum -c - \
    && tar -xJf /tmp/node.tar.xz -C /usr/local --strip-components=1 --exclude='*/include' --exclude='*/share' \
    && rm /tmp/node.tar.xz \
    && node --version

COPY linux/dxvk-native-*.patch /tmp/

RUN git clone --depth 1 --branch ${DXVK_NATIVE_TAG} https://github.com/Joshua-Ashton/dxvk-native /tmp/dxvk-native \
    && cd /tmp/dxvk-native \
    && git apply /tmp/dxvk-native-*.patch \
    && CXXFLAGS="-include cstdint" meson setup --buildtype release --prefix /usr/local -Dbuild_id=false build \
    && ninja -C build install \
    && mkdir -p /usr/local/include/dxvk-native /usr/local/share/doc/dxvk-native \
    && cp -r include/* /usr/local/include/dxvk-native/ \
    && cp LICENSE /usr/local/share/doc/dxvk-native/LICENSE \
    && rm -rf /tmp/dxvk-native /tmp/dxvk-native-*.patch \
    && ldconfig

RUN mkdir -p /usr/local/lib/pkgconfig && printf '%s\n' \
      'prefix=/usr/local' \
      'includedir=${prefix}/include/dxvk-native' \
      "libdir=\${prefix}/lib/$(gcc -print-multiarch)" \
      'Name: dxvk-d3d9' \
      'Description: DXVK native Direct3D 9' \
      'Version: 1.9.2' \
      'Cflags: -I${includedir}/native/directx -I${includedir}/native/windows -I${includedir}/native/wsi -I${includedir}/native' \
      'Libs: -L${libdir} -ldxvk_d3d9' \
      > /usr/local/lib/pkgconfig/dxvk-d3d9.pc

ENV PKG_CONFIG_PATH=/usr/local/lib/pkgconfig:/usr/local/lib/x86_64-linux-gnu/pkgconfig:/usr/local/lib/aarch64-linux-gnu/pkgconfig:/usr/local/share/pkgconfig:/usr/share/pkgconfig

COPY linux/ffmpeg-bink.sh /tmp/
RUN /tmp/ffmpeg-bink.sh /opt/ffmpeg-bink /tmp/ffmpeg-bink-build \
    && rm -rf /tmp/ffmpeg-bink-build /tmp/ffmpeg-bink.sh

RUN mkdir -p /opt/appimage \
    && case "$(uname -m)" in \
      x86_64) sum=$RUNTIME_SHA256_X86_64 ;; \
      aarch64) sum=$RUNTIME_SHA256_AARCH64 ;; \
    esac \
    && curl -fsSL -o /opt/appimage/runtime \
      "https://github.com/AppImage/type2-runtime/releases/download/$RUNTIME_TAG/runtime-$(uname -m)" \
    && echo "$sum  /opt/appimage/runtime" | sha256sum -c - \
    && curl -fsSL -o /opt/appimage/excludelist \
      "https://raw.githubusercontent.com/AppImageCommunity/pkg2appimage/$EXCLUDELIST_COMMIT/excludelist" \
    && echo "$EXCLUDELIST_SHA256  /opt/appimage/excludelist" | sha256sum -c -
