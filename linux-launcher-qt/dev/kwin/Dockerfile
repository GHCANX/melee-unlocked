FROM mu-qt-build:24.04
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    kwin-wayland kwin-wayland-backend-virtual xwayland dbus dbus-x11 x11-utils xdotool \
    qt6-wayland libsdl2-2.0-0 libusb-1.0-0 fonts-dejavu-core && rm -rf /var/lib/apt/lists/*
