FROM debian:bookworm-slim AS build
RUN apt-get update \
 && apt-get install -y --no-install-recommends cmake g++ make libgtest-dev \
 && rm -rf /var/lib/apt/lists/*
WORKDIR /app
COPY CMakeLists.txt ./
COPY src src
COPY tests tests
COPY bench bench
RUN cmake -S . -B build && cmake --build build -j && ctest --test-dir build --output-on-failure

FROM debian:bookworm-slim
RUN apt-get update \
 && apt-get install -y --no-install-recommends libstdc++6 \
 && rm -rf /var/lib/apt/lists/*
COPY --from=build /app/build/scheduler /usr/local/bin/scheduler
ENTRYPOINT ["scheduler"]
