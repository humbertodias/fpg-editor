FROM debian:trixie-slim
RUN apt-get update -qq && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    fpc lcl-units lazarus-src-4.0 libqt6pas-dev xvfb xauth
