# syntax=docker/dockerfile:1.7
# Commit image for LightGBM: the org base + a pinned googletest source (the C++ test suite's only
# external dependency, which upstream's CMake would otherwise FetchContent from the network).
FROM ghcr.io/savantenvs/base:20261023

ARG COMMIT
ARG REPO_URL
ARG SOURCE_DATE_EPOCH
ARG SANITIZER_FLAGS
ARG COVERAGE_FLAGS=
ARG MAYHEM_JOBS=

# googletest v1.14.0 (the tag upstream's CMakeLists.txt pins), source only: build.sh points CMake's
# FetchContent at it with FETCHCONTENT_FULLY_DISCONNECTED=ON so the build never touches the network.
USER root
ARG GTEST_VER=1.14.0
ARG GTEST_SHA256=8ad598c73ad796e0d8280b082cebd82a630d73e73cd3c70057938a6501bba5d7
RUN d=/opt/toolchains/deps/googletest-${GTEST_VER} && mkdir -p "$d/src" \
 && curl -fsSL -o /tmp/gtest.tgz https://github.com/google/googletest/archive/refs/tags/v${GTEST_VER}.tar.gz \
 && echo "${GTEST_SHA256}  /tmp/gtest.tgz" | sha256sum -c - \
 && tar -xzf /tmp/gtest.tgz --strip-components=1 -C "$d/src" \
 && rm -f /tmp/gtest.tgz && chmod -R a+rX,go-w /opt/toolchains/deps
# Python deps of upstream's C API test suite (tests/c_api_test, run by mayhem/test.sh through ctypes
# against lib_lightgbm.so): numpy, scipy, pytest, pinned by hash under /opt/toolchains/deps so test.sh runs offline.
COPY --chmod=0644 <<'REQ' /tmp/py-testdeps.txt
numpy==2.2.6 --hash=sha256:1bc23a79bfabc5d056d106f9befb8d50c31ced2fbc70eedb8155aec74a45798f
scipy==1.15.3 --hash=sha256:c9deabd6d547aee2c9a81dee6cc96c6d7e9a9b1953f74850c179f91fdc729cb7
pytest==8.3.5 --hash=sha256:c69214aa47deac29fad6c2a4f590b9c4a9fdb16a403176fe154b79c0b4d4d820
iniconfig==2.3.1 --hash=sha256:9121e2c1fdb355232495be3194c8dfe87ccc2d5dee45947b78e68f499790d7a7
packaging==26.4 --hash=sha256:81383611a09c1bc0b08b76e0fd5829d7c6824c65b27a6aee339da133f4233ea2
pluggy==1.7.0 --hash=sha256:7dd7b0d8832ba3cb632c306926ded123429211b83641b35dc5c41ad2d34f9bec
REQ
# The base has pip but no ensurepip/venv, so install into a --target dir that test.sh puts on PYTHONPATH.
RUN d=/opt/toolchains/deps/py-testdeps-1 && mkdir -p "$d" \
 && pip3 install --no-cache-dir --no-deps --only-binary=:all: --require-hashes --break-system-packages \
      --target "$d/site" -r /tmp/py-testdeps.txt \
 && rm -f /tmp/py-testdeps.txt && chmod -R a+rX,go-w "$d"
USER mayhem

WORKDIR /mayhem
COPY --chown=2000:2000 . /mayhem

RUN if [ -x /opt/mayhem/ccache/prefill ]; then /opt/mayhem/ccache/prefill bash mayhem/build.sh; \
    else bash mayhem/build.sh; fi
RUN if [ -f mayhem/test.sh ]; then bash mayhem/test.sh; else echo "no mayhem/test.sh — repo ships no functional tests"; fi

LABEL org.opencontainers.image.source="${REPO_URL}" \
      org.opencontainers.image.revision="${COMMIT}" \
      rlenv.tier="commit" \
      rlenv.source_date_epoch="${SOURCE_DATE_EPOCH}" \
      rlenv.user="mayhem"

USER mayhem
WORKDIR /mayhem
