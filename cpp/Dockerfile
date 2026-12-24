FROM ubuntu:22.04 AS builder

RUN apt-get update && apt-get install -y \
    build-essential g++ make \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app
COPY cpp/include/ ./include/
COPY cpp/src/ ./src/

RUN g++ -std=c++17 -O2 -o bin/log_engine src/main.cpp src/engine.cpp -I include -pthread

FROM ubuntu:22.04
RUN apt-get update && apt-get install -y libgomp1 && rm -rf /var/lib/apt/lists/*
WORKDIR /app
COPY --from=builder /app/bin/log_engine ./bin/log_engine
ENTRYPOINT ["./bin/log_engine"]
