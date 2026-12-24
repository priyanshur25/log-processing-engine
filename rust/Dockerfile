FROM rust:1.70 AS builder
WORKDIR /app
COPY rust/Cargo.toml .
COPY rust/src/ ./src/
RUN cargo build --release

FROM ubuntu:22.04
WORKDIR /app
COPY --from=builder /app/target/release/log_engine_rust ./log_engine_rust
ENTRYPOINT ["./log_engine_rust"]
