# VWGet for Haiku

![VWGet icon](artwork/VWGet.png)

VWGet is a native, single-transfer download utility based on Santiago Lema's
Visual-WGet 0.8b for BeOS. It uses Haiku's Interface, Application, and Storage
Kits and libcurl for HTTP, HTTPS, FTP, and FTPS.

## Build on Haiku

On x86_64 Haiku, install the Haiku development tools and libcurl 7.85 or later.

```sh
pkgman install haiku_devel gcc make pkgconfig curl_devel
make
./VWGet
```

The executable is named `VWGet` and is built next to the Makefile. You can
also build and launch it from that directory with `make run`.
The window title shows the version of the running build.

## Build an HPKG

Run `make hpkg` on Haiku to build the app and create an installable package in
`dist/`. The filename includes the app version, package revision, and Haiku
architecture. To create another revision of the same version, use
`make hpkg PACKAGE_REVISION=2`.

The port appears as `vwget_haiku` in HaikuDepot. If `vwget` is already
installed, uninstall it before installing `vwget_haiku`. Both packages use
the VWGet app name.

If `umami` is on `PATH`, `make hpkg` also publishes the finished package. If
publishing fails, the HPKG stays in `dist/` and you can retry with
`umami publish <package file>`.

## Use VWGet

Paste a URL and choose **Download…** to select the destination. To open the save
dialog directly from Terminal, run `./VWGet 'https://example.org/file.zip'`.
Use **Clear** between downloads to empty the URL field and reset the status.
VWGet remembers its window position on close. It opens centred if the saved
position is missing or would put any part of the window off screen.

VWGet displays transfer size, speed, and estimated time remaining when the
server supplies a content length. **Pause** and **Resume** control the current
connection. Canceling or quitting discards the partial download. Continuing a
partial file from a previous session is currently unsupported. A successful
download is moved into place after the transfer completes, so a failed or
canceled transfer leaves any existing destination intact.

The current source is in `haiku/`. The original sources, artwork, and Wget
documentation remain in the repository for reference. See [LICENSE](LICENSE)
for the license.
