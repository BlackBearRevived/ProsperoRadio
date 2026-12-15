# Dependencies

Every dependency ProsperoRadio downloads is declared in one file,
`deps.json`, and placed by one tool, `tools/deps.py`, as in
[ps5-native-app-boilerplate](https://github.com/BlackBearRevived/ps5-native-app-boilerplate).
What the build uses is fetched at the exact commit or SHA-256 the manifest
names, checked, and, where the app changes it, patched from `patches/`. Add a
new dependency to `deps.json` instead of writing another download script.

## What ProsperoRadio depends on

| Entry | Group | Used by |
| --- | --- | --- |
| `ps5-payload-sdk` | `native` | every build: Clang target support, headers, import stubs |
| `zlib` | `native` | the host FSELF tool and the app (built from source by `tools/setup-native-dependencies.sh`) |
| `harfbuzz` | `native` | text shaping in the text engine (`ui-kit/overrides/gfx/harfbuzz.cpp`) |
| `ps5-opengl` | `opengl` | the OpenGL SDK the app links (`tools/prepare-opengl.sh`) |
| `pacbrew` | `pacbrew` | libcurl, OpenSSL and SQLite |
| `ps5-homebrew-ui` | `native` | the interface kit, staged by `tools/prepare-ui-kit.sh` |
| `ps5-lapy-bootstrap`, `ps5log` | `native` | the one-shot elevation helper (`tools/build-lapy-helper.py`) |
| `miniz` | `source` | the self-update helper (`third_party/self_update_helper`), with `patches/miniz/` applied |
| `googletest` | `test` | host unit tests only |
| `ps5-pkgkit` | `release` | the PKG built by the build workflow |

### Code kept in the repository

| Copy | Upstream | Record |
| --- | --- | --- |
| `vendor/ps5` | SDL2 headers and `libSDL2.a` ([ps5-payload-dev/SDL](https://github.com/ps5-payload-dev/SDL)), SDK runtime archives and import stubs | `vendor/ps5/README.md` |
| `vendor/stb`, `vendor/dr_flac` | stb_truetype, stb_vorbis and dr_flac, compiled with the app | their `README.md` and licence |
| `ui-kit/overrides`, `ui-kit/patches` | the text engine from ProsperoEden, and fixes laid over the kit | `ui-kit/README.md` |
| `third_party/update_check`, `third_party/self_update_helper` | the boilerplate's update check and self-update helper | `THIRD_PARTY_NOTICES.md` |

## Where things go

| What | Where | Tracked in git |
| --- | --- | --- |
| The pins: URL, commit or SHA-256, version, licence, purpose, update rule | `deps.json` | yes |
| The app's changes to an upstream source | `patches/<name>/NNNN-*.patch` | yes |
| Upstream sources the app compiles | `third_party/<name>/` | no (ignored) |
| SDKs, toolchains and prebuilt archives | `.deps/` | no (ignored) |
| Downloaded archives, by SHA-256 | `.deps/downloads/` | no (ignored) |

Code written for the app lives in its own tree (`src/`, `tools/`), not in the
fetched folders of `third_party/`.

## Everyday use

The build fetches what it needs, so `make app` and `make test` work from a fresh
clone. To fetch everything in advance (for example before going offline):

```sh
make deps-all        # fetch every entry of deps.json (PacBrew is about 346 MB)
make deps-verify     # check that what is placed matches deps.json
```

`python3 tools/deps.py list` shows every entry, `python3 tools/deps.py path
<name>` where it goes, and `python3 tools/deps.py fetch --group native` fetches
one group.

Two environment variables change how fetching behaves:

- `DEPS_OFFLINE=1` uses only what is already in `.deps/downloads` and the
  existing checkouts; nothing is downloaded.
- `DEPS_FORCE=1` lets a fetch replace a checkout that has local changes. The
  old checkout is moved to `.deps/attic/`, never deleted.

## Adding a dependency

Add an entry to `deps.json` (see [The manifest](#the-manifest)), give it a
group, run `python3 tools/deps.py fetch <name>`, then `python3 tools/deps.py
notices` to add it to the notices table. A script that needs it asks for its
path instead of hard-coding one:

```sh
source=$(python3 tools/deps.py fetch --print <name>)
```

For an archive, take the SHA-256 from the upstream release page or compute it
from the download (`sha256sum`); for a git entry, use the full commit.

## Updating a dependency

Each entry can carry a `track` rule: the tags it follows (`v1.*`) or the branch
it follows. Upstream is asked with `git ls-remote`, without any API token.

```sh
make deps-outdated                        # what has a newer version
make deps-update NAME=googletest          # move one entry to its newest allowed version
make deps-update NAME=zlib TO=1.3.3       # or to a given tag, branch or commit
make deps-update NAME=all                 # every tracked entry
```

An update rewrites the entry in `deps.json` (commit, SHA-256, submodule pins),
fetches the new version, applies the patches and regenerates the table in
`THIRD_PARTY_NOTICES.md`. If a patch no longer applies, the update stops and
says which one; nothing is written. Review the result with `git diff`, build,
test and commit `deps.json` and `THIRD_PARTY_NOTICES.md` together.

Every Monday the "Dependency updates" workflow (`.github/workflows/deps-update.yml`)
does the same in CI and gathers every dependency that moved into one pull
request, on the branch `deps/update`. Each run rebuilds that branch from `main`
and updates the open pull request instead of opening another, so there is at
most one. A dependency whose patches no longer apply is held back and listed in
the description; refresh the patch and move it with `make deps-update`. A fix
pushed to `deps/update` by someone other than the bot stops the workflow from
rebuilding the branch until it is merged or deleted.

The pull request is opened by the repository's dependency GitHub App, so it is
built and tested like any other and can be approved: install the app on the
repository with Contents and Pull requests read/write, and add its client ID and
private key as the `DEPS_APP_CLIENT_ID` and `DEPS_APP_PRIVATE_KEY` repository
secrets. Without them the workflow uses its own token, which can open the pull
request only when the repository allows GitHub Actions to create pull requests
(Settings, Actions, General), and GitHub starts no build for it.

## Changing upstream code

Never edit a fetched tree and leave it: `make deps-verify` reports the change,
and the next fetch refuses to run over it. Keep the change as a patch instead:

1. `python3 tools/deps.py fetch <name>` places the source with the existing
   patches applied.
2. Edit the files in its checkout (`python3 tools/deps.py path <name>`).
3. Write the patch from the checkout:
   `git -C third_party/<name> diff > patches/<name>/NNNN-short-name.patch`.
   For a new patch, first commit the existing state in the checkout
   (`git -C third_party/<name> add -A && git -C third_party/<name> commit -m base`)
   so that the diff holds only the new change; a fetch puts the checkout back
   at the pinned commit afterwards.
4. `DEPS_FORCE=1 python3 tools/deps.py fetch <name>` places the source again
   from the pin plus all patches, and `make deps-verify` confirms it.

Patches are applied in name order with `git apply`. Give each `patches/<name>/`
folder a README saying where its changes come from. The template carries one:
`patches/miniz/` adds the `miniz_export.h` that miniz's CMake build would
generate, so the self-update helper compiles the sources directly.

## Source bundles and mirrors

`make deps-bundle` writes `dist/<app>-source.tar.gz` with `python3 tools/deps.py
bundle`: the repository plus every upstream source tree the build used, exactly
as fetched and patched, with the stamps that record each pin. Extracted, it
builds without network access to the original upstreams (`DEPS_OFFLINE=1`).
Attach it to a release when the app's licences ask for the corresponding source.

Archives can also be fetched from a mirror. Entries list their own `mirrors`
(zlib falls back to zlib.net/fossils), and setting the top-level `"mirror"` of
`deps.json` to a base URL adds `<mirror>/<name>-<sha256 prefix>-<file>` as a last
resort for every archive.

## The manifest

```json
{
  "name": "googletest",
  "kind": "archive",
  "version": "1.17.0",
  "url": "https://github.com/google/googletest/archive/refs/tags/v{version}.tar.gz",
  "sha256": "65fab701…",
  "strip": 1,
  "path": ".deps/test/googletest",
  "groups": ["test"],
  "license": "BSD-3-Clause",
  "purpose": "Host unit tests only",
  "track": {"type": "tag", "repo": "https://github.com/google/googletest.git",
            "pattern": "v1.*", "strip_prefix": "v"}
}
```

| Field | Meaning |
| --- | --- |
| `kind` | `git` (a commit of a repository) or `archive` (a file checked by SHA-256) |
| `commit` | git: the full 40-character commit; what is checked out |
| `submodules` | git: path → commit of each submodule, checked after checkout |
| `sparse` | git: non-cone sparse-checkout patterns; only these files are placed |
| `sha256` | archive: the SHA-256 of the downloaded file |
| `strip`, `include` | archive: leading path levels to drop, and the members to extract |
| `extract` | archive: `false` places the file itself (zlib's tarball, a header, a wheel) |
| `version` | the release name; `{version}` in `url`, `mirrors`, `path` and `include` is replaced by it |
| `mirrors` | archive: further URLs tried in order |
| `path` | where it is placed, relative to the repository |
| `groups` | names for `fetch --group` |
| `track` | the update rule: `{"type": "tag", "pattern": …, "strip_prefix": …, "repo": …}` or `{"type": "branch", "branch": …}` |
| `bundle` | whether the source bundle carries it (default: git entries yes, archives no) |
| `license`, `purpose`, `homepage` | for the notices table |

`python3 tools/deps.py lint` (run by `make lint`) checks the manifest and its
layout, that the notices table is current, that every `patches/` folder belongs
to an entry and that nothing placed outside `.deps/` can be committed.

## Not in the manifest

- Host tools (LLVM/Clang, make, Python) come from the system;
  `make doctor` checks them.
- `runtime/libc.prx` is generated from this repository's own clean-room sources
  and checked against `runtime/libc.prx.sha256`.
- The ELF converter and FSELF writer in `tooling/native/` were adapted from
  SharpProspero and are maintained here as project code.
