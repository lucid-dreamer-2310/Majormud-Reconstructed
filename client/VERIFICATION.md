# Wayfarer verification

Run from the repository root:

```powershell
dotnet build .\client\Wayfarer.sln -c Release
dotnet run --project .\client\Wayfarer.Verify -c Release -- --unit
```

The unit runner writes isolated output under `build\wpf-tests`. It reads the
public converted runtime data and never modifies it.

`--live` is opt-in. It starts the already-built reconstructed host from
`build\windows`, drives a local test login, and writes captures beneath
`build\wpf-verification`. It is not part of normal release verification.
