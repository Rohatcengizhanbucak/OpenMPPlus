# Crash Diagnostics

The Win32 client runtime installs a chain-aware unhandled-exception filter during
startup. If another crash tool already registered a filter, OpenMP+ writes its
own report first and then invokes the previous filter.

## Output

A real unhandled exception produces two files:

- `diagnostic-*.txt` — OpenMP+ and protocol versions, UTC timestamp, process and
  thread identifiers, exception code and address, x86 registers, executable/ASI
  paths, client-log path, and loaded-module list.
- `diagnostic-*.dmp` — a minidump containing `MiniDumpNormal`, thread
  information, and unloaded-module information.

Default directory:

```text
%LOCALAPPDATA%\OpenMPPlus\diagnostics
```

Test and launcher environments may override the root:

```powershell
$env:OPENMP_PLUS_DIAGNOSTIC_ROOT = "C:\temp\openmp-plus-diagnostics"
```

## Manual snapshot

The ASI exports `OpenMPPlus_WriteDiagnosticSnapshot`. It writes a `.txt`
diagnostic snapshot without intentionally crashing the process. The Windows
client-load smoke test calls this export through a real load/export/stop/unload
cycle and validates the report contents.

## Operational handling

1. Reproduce the problem with the same client/component build.
2. Preserve `%LOCALAPPDATA%\OpenMPPlus\client.log`.
3. Preserve the matching `diagnostic-*.txt`.
4. Record the exact client, component, GTA, and SA-MP versions.
5. Attach a minidump only through a private support channel after the player has
   approved sharing it.

Crash reporting does not change gameplay or server state. A minidump can contain
diagnostic fragments from process memory, so it must not be uploaded to a public
issue without explicit user review and consent.

## Failure behavior

- Diagnostic-write failures do not replace the original exception.
- The previous unhandled-exception filter is preserved and chained.
- The filter uses a dedicated diagnostics root and does not write into the game
  or server installation.
- Manual snapshots contain text diagnostics only; they do not create a minidump.
