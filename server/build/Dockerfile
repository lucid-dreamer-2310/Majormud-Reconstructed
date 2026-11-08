FROM debian:bookworm-slim AS builder

RUN apt-get update && apt-get install -y --no-install-recommends \
    ca-certificates cmake g++ libsqlite3-dev ninja-build \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /src
COPY server/ /src/server/
RUN cmake -S /src/server -B /src/build -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    && cmake --build /src/build --parallel 4

FROM debian:bookworm-slim
RUN apt-get update && apt-get install -y --no-install-recommends \
    ca-certificates libsqlite3-0 libstdc++6 \
    && rm -rf /var/lib/apt/lists/* \
    && useradd --system --home-dir /var/lib/majormud --create-home majormud \
    && mkdir -p /var/lib/majormud/state \
    && chown -R majormud:majormud /var/lib/majormud
COPY --from=builder /src/build/wgserver /opt/majormud/wgserver
COPY --from=builder /src/build/wccmmud.so /opt/majormud/wccmmud.so
COPY --from=builder /src/server/dats/v1.11p/ /opt/majormud/dats/v1.11p/
ENV WCCMMUD_PLAYER_STATE_DIR=/var/lib/majormud/state
WORKDIR /var/lib/majormud
USER majormud
EXPOSE 2323
VOLUME ["/var/lib/majormud"]
ENTRYPOINT ["/opt/majormud/wgserver", "--dll", "/opt/majormud/wccmmud.so", \
    "--dat-dir", "/opt/majormud/dats/v1.11p", "--mail-dir", "/var/lib/majormud/state/mail", \
    "--bind", "0.0.0.0", "--port", "2323"]
