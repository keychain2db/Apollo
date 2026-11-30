# Externally managed display and RemoteIdd integration

This is an experimental integration contract, not an installation guide. Ordinary Apollo
builds and defaults retain the existing upstream display-management behavior. The
RemoteIdd adapter is compiled only when `APOLLO_REMOTEIDD=ON`. It accepts no other
capture method as a fallback.

## Managed configuration

These controls are intentionally not exposed as ordinary Web UI settings: the host
orchestrator must coordinate them with its authenticated Windows seat and display
lifetime. They are not authorization credentials on their own.

- `external_display` (`enabled`): leave topology, virtual-display creation and restoration
  to the external display owner. Default is disabled.
- `restrict_new_clients` (`enabled`): use restricted interactive-streaming permissions for
  newly paired clients, including the first client. Default is disabled. Existing grants
  are not automatically changed.
- `capture = remoteidd`: select the experimental GPU-only RemoteIdd backend; do not
  fall back to desktop duplication or WGC. SDR BGRA8 only.
- `remoteidd_channel`: launch-scoped 32-character lowercase hexadecimal channel ID.
  Persistent values are discarded. The named-object ACL and bound session are required.
- `remoteidd_display_binding`: launch-scoped `target-LUID:target-ID:render-LUID:container`, expressed
  in fixed-width lowercase hexadecimal (16:8:16:32). The target ID may be zero. Both LUIDs
  and the container must be nonzero. The final field is the raw 16-byte Windows GUID
  layout (not a canonical textual GUID). Persistent values are discarded. This is not a
  bearer credential.
- `adapter_name`: additional explicit GPU description check for the qualification path.
  The driver-reported render LUID, not the description, selects the D3D device.

`output_name` is not authoritative in RemoteIdd mode. The exact OS display target is
resolved to a unique active source in the consumer's Windows session. Cloned paths,
ambiguous DXGI outputs, software render adapters, stale topology and failed lookups
are rejected. The render adapter may be distinct from the adapter exposing the output.
Only connector 0 (the streaming display) may export a channel; additional
Windows displays remain owned by the external desktop. The capture transport
itself remains named-frame version 3; the orchestrator's driver
monitor-target reply version 3 carries the per-arrival container identity. A different
render GPU or monitor departure retires the streaming channel within the host logon grant until the host
authorizes a fresh channel. Native desktop displays are not owned by Apollo.

## Qualification and known limitations

Microsoft documents that QueryDisplayConfig and DisplayConfigGetDeviceInfo can return
ERROR_ACCESS_DENIED from remote sessions. Only on explicit CCD access denial, the
resolver now enumerates active monitor interfaces in the consumer's own session via
EnumDisplayDevicesW (EDD_GET_DEVICE_INTERFACE_NAME), opens those interfaces with
SetupAPI and compares the monitor devnode's ContainerId against the authenticated
per-arrival GUID. Duplicate containers, cloned sources, missing interface metadata,
mirroring and incomplete enumeration are rejected. A successful CCD query with a
missing or ambiguous target does not trigger the alternative. Even a successful CCD
lookup must resolve the target device interface and verify its per-arrival container,
so reused target identifiers do not identify a new monitor. No console query or
friendly-name fallback is permitted. Whether RemoteIdd exposes the exact container
property and an attached DXGI output inside RDP remains unverified; failure is expected
if Windows does not expose these interfaces. Neither alternative changes the logon ACL
or capture grant requirements. During capture Apollo rechecks the admitted source,
attachment, rotation and desktop geometry at a nominal 250 ms polling cadence,
including after idle-frame waits. Failure requests capture reinitialization. This
is not an instantaneous input fence: frame waits, Windows query time and downstream
input processing can delay detection. Measure query overhead and reinitialization
behavior on real Windows before changing the cadence or enabling production use.

See Microsoft documentation:
- https://learn.microsoft.com/windows/win32/api/winuser/nf-winuser-querydisplayconfig
- https://learn.microsoft.com/windows/win32/api/winuser/nf-winuser-displayconfiggetdeviceinfo
- https://learn.microsoft.com/windows/win32/api/wingdi/ns-wingdi-displayconfig_target_device_name
- https://learn.microsoft.com/windows-hardware/drivers/ddi/iddcx/ns-iddcx-idarg_out_monitorarrival
- https://learn.microsoft.com/windows-hardware/drivers/ddi/iddcx/ns-iddcx-idarg_in_setswapchain
- https://learn.microsoft.com/windows/win32/api/winuser/nf-winuser-enumdisplaydevicesw
- https://learn.microsoft.com/windows-hardware/drivers/ddi/iddcx/ns-iddcx-iddcx_monitor_info
- https://learn.microsoft.com/windows-hardware/drivers/install/devpkey-device-containerid

Qualification requires real Windows tests for admission, protected resource access,
active target resolution, separate render/output adapter selection, monitor hotplug,
rotation rejection, display and input coordinates, AMD encoding, and streaming.
No production-readiness claim follows from the portable contracts alone.

## Portable contract tests

The two existing RemoteIdd contract programs can be configured independently of
the Apollo runtime and its third-party dependencies. From the repository root:

```sh
cmake -S tests/remoteidd -B build/remoteidd-contracts -DCMAKE_BUILD_TYPE=Release
cmake --build build/remoteidd-contracts --config Release
ctest --test-dir build/remoteidd-contracts -C Release --output-on-failure
```

Use CMake 3.20 or newer for these commands and a C++17 compiler. The same
targets are registered in the full Apollo test build. Assertions are required
even in Release builds, and each test has a 30-second CTest timeout. These
programs do not build or install a driver, access a real display or establish a
streaming session.
