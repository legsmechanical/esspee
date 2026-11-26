FROM debian:bookworm-slim
RUN apt-get update && apt-get install -y --no-install-recommends \
    g++ make file binutils \
 && rm -rf /var/lib/apt/lists/*
