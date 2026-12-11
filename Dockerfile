# =====================================================================
#  SOCIALY — image build
#
#  Stage 1 compiles the untouched C++17 data-structures core with g++
#  and bundles the React client.
#  Stage 2 is a small Alpine runtime that only needs the shared
#  libraries the native binary links against (libpq + OpenSSL).
# =====================================================================
FROM node:26-alpine AS build

RUN apk upgrade --no-cache \
    && apk add --no-cache build-base libpq-dev openssl-dev sqlite-dev

WORKDIR /app
COPY . .

# A binary committed from a glibc machine would make `make` think the core is
# already up to date and would not run under musl. Always compile from source.
RUN rm -f cpp/core/socialy_core cpp/core/sns_console

# Installs the client toolchain, then `npm run build` compiles
# cpp/core (make) and bundles client/ with Vite.
RUN npm install --no-audit --no-fund
RUN npm run build
RUN test -x cpp/core/socialy_core

# Prove the native core is a working binary before it ships.
RUN ./cpp/core/socialy_core --selftest

FROM node:26-alpine

# The date keys the build cache so this layer installs today's OS fixes; AppJet keeps it current on deploy.
RUN echo "os-refresh 2026-12-11" && apk upgrade --no-cache \
    && apk add --no-cache libpq openssl libstdc++ ca-certificates sqlite-libs

WORKDIR /app
COPY --from=build /app/package.json ./package.json
COPY --from=build /app/server ./server
COPY --from=build /app/client/dist ./client/dist
COPY --from=build /app/cpp/core/socialy_core ./cpp/core/socialy_core

ENV NODE_ENV=production
ENV PORT=3000
ENV CORE_PORT=8081
EXPOSE 3000

RUN mkdir -p /app/data /home/appjet && chown -R 10001:10001 /app /home/appjet
ENV SOCIALY_DB=/app/data/socialy.db
ENV HOME=/home/appjet
USER 10001:10001

HEALTHCHECK --interval=30s --timeout=5s --start-period=40s --retries=3 \
    CMD node -e "fetch('http://127.0.0.1:'+(process.env.PORT||3000)+'/healthz').then(r=>process.exit(r.ok?0:1)).catch(()=>process.exit(1))"

CMD ["npm", "start"]
