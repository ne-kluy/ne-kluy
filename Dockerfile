# Сборка: компилятор, проверки, готовая программа
FROM debian:bookworm-slim AS build
RUN apt-get update && apt-get install -y --no-install-recommends g++ cmake make libpq-dev pkg-config && rm -rf /var/lib/apt/lists/*
WORKDIR /src
COPY CMakeLists.txt ./
COPY src src
COPY tests tests
RUN cmake -S . -B build -DNK_POSTGRES=ON && cmake --build build -j 2 && ctest --test-dir build --output-on-failure

# Запуск: только программа, страницы и клиент базы
FROM debian:bookworm-slim
RUN apt-get update && apt-get install -y --no-install-recommends libpq5 ca-certificates && rm -rf /var/lib/apt/lists/*
WORKDIR /app
COPY --from=build /src/build/ne-kluy ./
COPY public public
USER nobody
ENV PORT=8080
CMD ["./ne-kluy"]
