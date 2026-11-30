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
- `remoteidd_display_binding`: launch-scoped `target-LUID:target-ID:render-LUID`, expressed
  in fixed-width lowercase hexadecimal (16:8:16). The target ID may be zero. Both LUIDs
  must be nonzero. Persistent values are discarded. This is not a bearer credential.
- `adapter_name`: additional explicit GPU description check for the qualification path.
  The driver-reported render LUID, not the description, selects the D3D device.

`output_name` is not authoritative in RemoteIdd mode. The exact OS display target is
resolved to a unique active source in the consumer's Windows session. Cloned paths,
ambiguous DXGI outputs, software render adapters, stale topology and failed lookups
are rejected. The render adapter may be distinct from the adapter exposing the output.
Only connector 0 (the streaming display) may export a channel; additional
Windows displays remain owned by the external desktop. The capture transport
itself remains named-frame version 3; the orchestrator's driver
monitor-target reply is separately versioned.

## Qualification and known limitations

Microsoft documents that QueryDisplayConfig and DisplayConfigGetDeviceInfo can return
ERROR_ACCESS_DENIED from remote sessions. A Windows RDP seat may therefore fail this
resolution path. This implementation deliberately does not guess an output name or
query the physical console as a workaround. A separately authenticated session-local
identity mechanism is needed if CCD is unavailable on the target Windows build.

See Microsoft documentation:
- https://learn.microsoft.com/windows/win32/api/winuser/nf-winuser-querydisplayconfig
- https://learn.microsoft.com/windows/win32/api/winuser/nf-winuser-displayconfiggetdeviceinfo
- https://learn.microsoft.com/windows-hardware/drivers/ddi/iddcx/ns-iddcx-idarg_out_monitorarrival
- https://learn.microsoft.com/windows-hardware/drivers/ddi/iddcx/ns-iddcx-idarg_in_setswapchain

Qualification requires real Windows tests for admission, protected resource access,
active target resolution, separate render/output adapter selection, monitor hotplug,
rotation rejection, display and input coordinates, AMD encoding, and streaming.
No production-readiness claim follows from the portable contracts alone.
