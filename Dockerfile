# SPDX-License-Identifier: GPL-2.0-or-later
# End-to-end build of the Jaguar ROM from the user's shareware data.
# Use tools/docker-rom.sh; see docs/BUILDING.md ("Docker build").
#
# The game data is never part of the image: it is mounted read-only at /data
# when the container runs, and the ROM is written to /out.
#
# RMAC=sdk (default): the rmac binary from the jaguar-sdk image
#   (github.com/cubanismo/jaguar-sdk, pinned by digest). That image pins the
#   same rmac revision as tools/toolchain/build-toolchain.sh (2.4.4,
#   4ec500c7) and produces a byte-identical ROM.
# RMAC=src: rmac built from a local git clone, passed as the build context
#   "rmac-clone" (docker build --build-context rmac-clone=PATH).
ARG RMAC=sdk

# ---- cross compiler: binutils, gcc, newlib (cached; depends on the script only)
FROM ubuntu:24.04 AS toolchain
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
        build-essential bzip2 ca-certificates file texinfo wget xz-utils \
    && rm -rf /var/lib/apt/lists/*
COPY tools/toolchain/build-toolchain.sh /src/build-toolchain.sh
ARG JOBS
RUN JOBS="${JOBS:-$(nproc)}" WORK=/tmp/tc JRISC_TOOLS= \
       /src/build-toolchain.sh /opt/jaguar \
    && rm -rf /tmp/tc

# ---- rmac (JRISC assembler), one of two sources --------------------------
FROM scratch AS rmac-sdk
COPY --from=cubanismo/jaguar-sdk@sha256:4f3028d6c99d05485af6dee16018e1649cb71a76792d118df48bb6317d4a943c \
     /jaguar-sdk/tools/bin/rmac /rmac

FROM ubuntu:24.04 AS rmac-build
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
        build-essential ca-certificates git \
    && rm -rf /var/lib/apt/lists/* \
    && git config --global --add safe.directory '*'
COPY --from=rmac-clone . /src/rmac-clone
RUN git clone -q /src/rmac-clone /tmp/rmac \
    && git -C /tmp/rmac checkout -q 4ec500c724c2a63a25de142c08f909cc306493cc \
    && make -C /tmp/rmac -s -j"$(nproc)" \
    && install -m755 /tmp/rmac/rmac /rmac

FROM scratch AS rmac-src
COPY --from=rmac-build /rmac /rmac

FROM rmac-${RMAC} AS rmac

# ---- the build environment -----------------------------------------------
FROM ubuntu:24.04
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
        build-essential python3 \
    && rm -rf /var/lib/apt/lists/*
COPY --from=toolchain /opt/jaguar /opt/jaguar
COPY --from=rmac /rmac /opt/jaguar/bin/rmac
WORKDIR /wolf3d-jag
COPY . .
# the container runs as the calling user (any uid): build/ must be writable
RUN chmod -R a+rwX /wolf3d-jag
ENTRYPOINT ["/wolf3d-jag/docker/build-rom.sh"]
