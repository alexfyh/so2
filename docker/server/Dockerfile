# =============================================================================
# Stage: build
# =============================================================================
FROM debian:bookworm-slim AS build

RUN apt-get update && apt-get install -y --no-install-recommends \
        build-essential \
        ninja-build \
        git \
        curl \
        zip \
        unzip \
        tar \
        pkg-config \
        ca-certificates \
    && curl -fsSL https://github.com/Kitware/CMake/releases/download/v3.30.5/cmake-3.30.5-linux-x86_64.tar.gz \
       | tar -xz -C /usr/local --strip-components=1 \
    && rm -rf /var/lib/apt/lists/*

# Bootstrap vcpkg (pinned to a known-good commit is recommended in production)
ARG VCPKG_ROOT=/opt/vcpkg
RUN git clone --depth=1 https://github.com/microsoft/vcpkg.git ${VCPKG_ROOT} 

RUN  ${VCPKG_ROOT}/bootstrap-vcpkg.sh -disableMetrics

ENV VCPKG_ROOT=${VCPKG_ROOT}

WORKDIR /src
COPY . .

RUN cmake -B build/release \
        -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_TOOLCHAIN_FILE=${VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake \
        -DEOP_BUILD_TESTS=OFF \
        -DEOP_BUILD_BENCHMARKS=OFF \
    && cmake --build build/release --target eop_server --parallel

# =============================================================================
# Stage: runtime
# Distroless cc image ships libstdc++ and glibc; no shell, no package manager.
# Final image is well under the 50 MB ADR-006 budget.
# =============================================================================
FROM gcr.io/distroless/cc-debian12 AS runtime

WORKDIR /app
COPY --from=build /src/build/release/eop_server ./eop_server

# All runtime configuration via environment variables (ADR-006 §ConfigMap)
ENV EOP_PORT=9026

EXPOSE 9026

# JSON-array form required by ADR-006; ensures SIGTERM reaches the process
ENTRYPOINT ["./eop_server"]
