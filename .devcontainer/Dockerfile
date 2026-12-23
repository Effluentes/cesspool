# Newest stable ESP-IDF 6.x release. Keep the major version at 6.
ARG DOCKER_TAG=v6.1.1

# Editor security hooks need Node.js and block edits when it is missing.
FROM node:22-bookworm-slim AS node

FROM espressif/idf:${DOCKER_TAG}

ENV LC_ALL=C.UTF-8
ENV LANG=C.UTF-8

COPY --from=node /usr/local/bin/node /usr/local/bin/node

# g++-14 builds the host tests: the default GCC 13 in Ubuntu 24.04 lacks -std=c++26.
RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        clang-format \
        clang-tidy \
        file \
        g++-14 \
        gdb \
        graphviz \
        ripgrep \
        udev \
    && rm -rf /var/lib/apt/lists/* \
    && ln -s /usr/bin/gcc-14 /usr/local/bin/gcc \
    && ln -s /usr/bin/gcc-14 /usr/local/bin/cc \
    && ln -s /usr/bin/g++-14 /usr/local/bin/g++ \
    && ln -s /usr/bin/g++-14 /usr/local/bin/c++ \
    && node --version \
    && echo 'int main() {}' | c++ -std=c++26 -x c++ -fsyntax-only -

# Expose Espressif's clangd under a path that does not depend on its version.
RUN clangd_path="$(find /opt/esp/tools/esp-clangd -path '*/bin/clangd' | sort -V | tail -n 1)" \
    && test -x "${clangd_path}" \
    && ln -s "${clangd_path}" /usr/local/bin/clangd

# Prompt and ESP-IDF environment for every Bash session.
COPY .bashrc /root/.bashrc

ENTRYPOINT [ "/opt/esp/entrypoint.sh" ]

CMD ["/bin/bash", "-c"]
