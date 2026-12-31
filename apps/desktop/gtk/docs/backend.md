# Running the GTK desktop with its backend

## Run from source

Run `./make.sh run` from `apps/desktop/gtk/`. The app needs
[a built daemon](../../../../daemon/README.md). On macOS or Windows, start
`holderd` before opening a source build. A staged macOS app bundle includes
the backend and launcher. See the [macOS accessibility guide](accessibility.md)
or the [Windows development guide](../../../../release/website/develop/windows/desktop.md)
for platform details.

## How the app finds its backend

On Linux the app runs `holderctl ensure` itself at startup (the `holderctl` installed beside it, or on
`PATH`). It starts the backend if none is running, passes the daemon API range from
`compatibility/daemon-api.json`, and shows "Starting Holder..." meanwhile or the reason it failed. A backend
started this way is given `--idle-exit 60`, so it stops by itself about a minute after the app goes away.
An already-running backend, such as the systemd service on Ubuntu, is left as it is.

While it runs the app holds the backend's `GET /events` stream open. The backend counts an open event stream
as "a client is here" and does not idle out under it; the app reconnects with a growing delay, and looks the
backend up again each time if the connection drops. The stream currently serves as a keepalive.

When running from a source tree, set `HOLDER_CTL` to a built `holderctl`; `./make.sh run` does this itself when
`daemon/build/holderctl` exists in this repository. About Holder → Troubleshooting says what was used or why the step was skipped.

### Diagnosing failed API requests

The Desktop JSON request layer reports connection failures, timeouts, HTTP
errors, and unreadable response envelopes. This covers startup health checks,
project and card operations, and storage setup. Error feedback gives the next
step and keeps specific server advice for validation failures and conflicts.

About Holder → Troubleshooting records the HTTP method, route with IDs omitted, failure
category, elapsed time, and HTTP status or transport error code. Request
diagnostics leave out URLs, headers, query values, bodies, and raw error text.
When no window is listening, the same diagnostic is available in GLib debug
output with `G_MESSAGES_DEBUG=all`. Backend discovery, file downloads,
event streams, and endpoint-specific payload validation retain their own
reporting.
