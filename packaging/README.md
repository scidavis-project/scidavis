# Package manifests

Ready-made manifests for the portable Windows zip (updated for each release: version, URL, SHA-256).

- `scoop/scidavis.json` - Scoop. Test: `scoop install ./packaging/scoop/scidavis.json`. To publish, send it as a PR to the
  `ScoopInstaller/Extras` bucket (or keep it in an own bucket repo). `checkver`/`autoupdate` are included.
- `winget/` - winget (`SciDAVis.SciDAVis`, 3 files). Test: `winget validate packaging/winget` and
  `winget install --manifest packaging/winget` (needs `winget settings --enable LocalManifestFiles`).
  To publish, send the three files as a PR to `microsoft/winget-pkgs` under `manifests/s/SciDAVis/SciDAVis/<version>/`
  (or use `wingetcreate update SciDAVis.SciDAVis --version X --urls <zip-url> --submit`).
