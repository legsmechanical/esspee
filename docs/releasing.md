# Release Esspee

Esspee uses the single-module workflow in the
[Schwung Module Catalog guide](https://github.com/charlesvestal/schwung/blob/878f8a643bf05db39b4969ed5a2cbe2841967b8b/docs/MODULES.md#publishing-to-the-module-catalog).

1. Update `src/module.json`, `release.json`, and
   [release notes](release-notes.md) for the new version. The archive name
   stays `esspee-module.tar.gz`. The archive contains one `esspee/` directory,
   with its manifest, ARM64 DSP, runtime library, help, licenses, and source.
2. Run `make test` and `make package`. Confirm the archive installs in Schwung
   Manager and check the selector, knobs and audio on Move. The SSH install
   command runs a standalone Audio FX ABI test on the physical device.
3. Send the release source to `main` in `draperjames/esspee`. Push the matching
   `vX.Y.Z` tag to trigger the GitHub Actions release. The workflow tests and
   builds on ARM64, attaches the archive and SHA-256 sidecar, and verifies
   the release pointer on `main`.
4. Check **Install Custom Module → From GitHub URL** in Schwung Manager with
   the repository URL. Once the public download resolves, use
   [the catalog entry](schwung-catalog-entry.json) in a pull request to
   [Schwung's module catalog](https://github.com/charlesvestal/schwung/blob/main/module-catalog.json).

The module uses Schwung's Audio FX v2 ABI and has been checked on an ARM64 Move
with glibc 2.35. The catalog entry lists Schwung 1.9.4 as the release baseline.
