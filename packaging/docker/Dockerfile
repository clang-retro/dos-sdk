# A clang-retro image: the compiler and the sysroots of the targets in
# TARGETS, in /opt/clang-retro, with its bin on PATH.
#
#   docker build -f packaging/docker/Dockerfile --build-arg TARGETS=atari \
#     --build-arg CONFIG=atari -t clang-retro/atari packaging
#
# The release workflow builds one image for each target, and one with all of
# them, from the files of the release (TAG), and pushes them to
# ghcr.io/clang-retro. Mount your sources on /src. docs/install.md tells
# how to use the images.
FROM debian:trixie-slim

ARG TAG=nightly
ARG TARGETS=all
# Set URL to install from other files, such as file:///dist.
ARG URL=

RUN apt-get update \
 && apt-get install -y --no-install-recommends ca-certificates curl xz-utils make cmake ninja-build python3 \
 && rm -rf /var/lib/apt/lists/*

COPY --chmod=755 install.sh /usr/local/bin/clang-retro-install
RUN URL="$URL" clang-retro-install -p /opt/clang-retro -t "$TAG" $TARGETS
# An image for one target compiles for that target with no --config option:
# clang reads bin/clang.cfg and bin/clang++.cfg when it gets no --config.
ARG CONFIG=
RUN if [ -n "$CONFIG" ]; then \
      for d in clang clang++; do echo "@$CONFIG.cfg" > /opt/clang-retro/bin/$d.cfg; done; \
    fi
COPY --chmod=755 docker/entrypoint.sh /usr/local/bin/clang-retro-entry

ENV CLANG_RETRO=/opt/clang-retro PATH=/opt/clang-retro/bin:$PATH
WORKDIR /src
ENTRYPOINT ["clang-retro-entry"]
CMD ["clang", "--version"]
LABEL org.opencontainers.image.source=https://github.com/clang-retro/dos-sdk \
      org.opencontainers.image.description="clang-retro compiler and sysroots" \
      org.opencontainers.image.licenses="Apache-2.0 WITH LLVM-exception"
