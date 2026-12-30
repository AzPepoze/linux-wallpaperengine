# Release

Back to the [README](../../README.md).

For maintainers: what CI builds, what a release publishes, and how to cut one.

## What CI builds

Release builds run when a `v*` tag is pushed. To build and check every package without publishing, run `release.yml` by hand on a branch: `gh workflow run release.yml --ref dev`. `release.yml` calls the workflows named `release-<job>.yml`. The `tarball` job also makes the `.rpm`.

| Job | Container | Output |
| --- | --- | --- |
| `deb` | Ubuntu 26.04 | `.deb` package |
| `appimage` | Ubuntu 26.04 | `.AppImage` (portable) |
| `tarball` | Ubuntu 26.04 | `.tar.gz` and `.rpm` package (portable) |
| `arch` | `archlinux:latest` | `.pkg.tar.zst` |

Each package workflow has a `build` job and a `verify` job. The `verify` job installs the package in a clean container and runs `--version`. The `.rpm` is checked by `verify-rpm`, on Fedora 44 and the latest Fedora.

## Publish

Publish runs after every package workflow passes. The tag must be `v` plus the `VERSION` file, and its commit must be on `main`.

| Step | What it does |
| --- | --- |
| Upload | Adds every package and the source tarball to the GitHub release. The installer checks each download against the sha256 GitHub lists for it |
| AppStream | Adds the release entry to the AppStream file on `dev` |
| AUR | Runs after publish, in `release-aur.yml`. Pushes `linux-wallpaperengine-azpepoze-bin` and `linux-wallpaperengine-azpepoze-git` (needs the `AUR_SSH_PRIVATE_KEY` secret) |

## How to cut a release

1. Set `VERSION` on `dev` to the new version. Replace `0.1.2` with your version:

   ```bash
   echo 0.1.2 > VERSION
   ```

2. Merge `dev` into `main` and push `main`:

   ```bash
   git switch main
   git merge dev
   git push origin main
   ```

3. Tag `v<VERSION>` on `main` and push the tag. `<VERSION>` is the value in `VERSION`:

   ```bash
   git tag v0.1.2
   git push origin v0.1.2
   ```

## Packaging folder

```
packaging/
├── shared/     files used by every package
│   ├── ci/         scripts the GitHub workflows call
│   ├── lib/        scripts
│   ├── assets/     desktop file, icon and metainfo installed with the app
│   └── licenses/   dependency list, license checks and the notices generator
├── deb/        nfpm.yaml for the .deb
├── rpm/        nfpm.yaml for the .rpm
├── arch/       PKGBUILD for the local Arch package
├── arch/aur/   the two AUR packages and render.sh
├── appimage/   build.sh for the AppImage
└── tarball/    build.sh for the tar.gz
```

## Licenses

- FFmpeg is built as LGPL: no `--enable-gpl` and no `--enable-nonfree`. `packaging/shared/licenses/check-ffmpeg-license.sh` checks this.
- `LICENSE` ships in every package.
- `LICENSES/` (an index plus one folder of license files per bundled library, written by `packaging/shared/licenses/collect-licenses.sh`) ships in the `.deb`, `.rpm`, `.AppImage`, `.tar.gz` and the `linux-wallpaperengine-azpepoze-bin` AUR package.
