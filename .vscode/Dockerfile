FROM wischner/gcc-x86_64-linux-x11:latest
USER root
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    libnss3 libnspr4 libatk1.0-0 libatk-bridge2.0-0 libatspi2.0-0 \
    libxcomposite1 libxdamage1 libxkbcommon0 libasound2 libgbm1 libcups2 \
    libgtk-3-0 fonts-dejavu-core xdotool imagemagick locales tzdata \
    libvterm-dev libxft-dev pkg-config ncurses-term \
    libpango1.0-dev libsixel-dev libpng-dev fonts-firacode \
    fonts-noto-color-emoji fonts-noto-cjk \
    xclip vim-tiny less \
    && rm -rf /var/lib/apt/lists/*

# Locale data must be available inside the container running Properties.
# Generate every regional preset without changing the default UI language.
RUN set -eu; \
    for locale in en_US en_GB de_DE fr_FR it_IT es_ES sl_SI; do \
        localedef -i "$locale" -f UTF-8 "$locale.UTF-8"; \
    done

# --user keeps bind-mounted files owned by the host user, but does not create
# passwd/group entries. Interactive shells need those entries for id and PS1.
ARG OPENLOOK_UID=1000
ARG OPENLOOK_GID=1000
ARG OPENLOOK_USER=openlook
ARG OPENLOOK_GROUP=openlook
ARG OPENLOOK_HOME=/tmp
RUN set -eu; \
    if ! getent group "$OPENLOOK_GID" >/dev/null; then \
        groupadd --gid "$OPENLOOK_GID" "$OPENLOOK_GROUP"; \
    fi; \
    if ! getent passwd "$OPENLOOK_UID" >/dev/null; then \
        useradd --uid "$OPENLOOK_UID" --gid "$OPENLOOK_GID" \
            --no-create-home --no-log-init --home-dir "$OPENLOOK_HOME" \
            --shell /bin/bash "$OPENLOOK_USER"; \
    fi

# Keep the visual test available from any working directory, without downloads.
COPY tests/data/terminal-ninja-test.sh /usr/local/bin/terminal-test
COPY tests/data/terminal-ninja-test.txt /usr/local/share/doc/terminal-test/provenance.txt
RUN chmod 0755 /usr/local/bin/terminal-test
