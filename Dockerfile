FROM debian:trixie-slim
RUN apt-get update \
 && apt-get install -y --no-install-recommends gcc clang make valgrind libc6-dev python3 \
 && rm -rf /var/lib/apt/lists/*
WORKDIR /work
