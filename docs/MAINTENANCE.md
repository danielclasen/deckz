# Maintaining deckz

## Dependency updates

The [Renovate configuration](../renovate.json) uses the
[Renovate GitHub App](https://github.com/apps/renovate). Grant the app
access to the repository. Look for its Dependency Dashboard in Issues
to verify access and review pending updates. Automatic merging is disabled.

| Dependency | Pin and update source |
| --- | --- |
| ESPHome | [requirements.txt](../requirements.txt) via PyPI |
| ESP-IDF | [Shared S3 profile](../boards/s3-n16r8.yaml) via Espressif GitHub releases |
| JPEG, libpng and WebSocket | [Component registration](../components/deck_bridge/__init__.py) via the Espressif registry, including revisions such as `~1` |
| libwebp | [Decoder build](../components/deck_bridge/deckz_webp/CMakeLists.txt) via the [Conan Center source list](https://github.com/conan-io/conan-center-index/blob/master/recipes/libwebp/all/conandata.yml) |
| GitHub Actions, runner, Python, Node.js | [CI](../.github/workflows/ci.yml) via the GitHub Actions manager. Action references include a full commit and a version comment. |
| Companion test checkout | Development branch commit in CI via GitHub. Test source hashes are reviewed separately. |

ESPHome selects its Python dependencies and build tools. ESP-IDF and its
component manager resolve bundled libraries and transitive dependencies.
Ubuntu supplies the compiler, pkg-config and host codec development
packages through apt. These follow their parent pins and package
repositories. Keep new direct pins visible to Renovate. Keep historical
hardware and benchmark versions with the results they describe.

Most updates wait three days. Review major ESP-IDF changes, Companion
revisions and libwebp updates on the dashboard before opening a PR.
The latter two use manual review in place of a time delay.

* Check the [hardware smoke test](BUILDING.md#hardware-smoke-test) for
  changes to USB, ESP-IDF or ESPHome. Pay particular attention to HID
  descriptors, power recovery, PSRAM use and OTA.
* For libwebp, verify the upstream release and checksum independently.
  The lookup accepts only the expected WebM archive URL and SHA-256.
  The build downloads directly from WebM and verifies the checksum before
  unpacking. Inspect the decoder source list and dependency licenses.
* For Companion, inspect the upstream diff before updating the four
  hashes in [the test loader](../tests/companion.mjs). An unexpected
  file stops the test before it can execute that code. Run the
  [preview test](BUILDING.md#satellite-preview-test) on the proposed commit.

To check the configuration with a local Renovate CLI, run these commands
from a clean checkout. The lookup contacts registries and creates no PRs.

```sh
renovate-config-validator --strict --no-global renovate.json
RENOVATE_PLATFORM=local RENOVATE_DRY_RUN=lookup LOG_LEVEL=debug renovate
```

## Source releases

Use Conventional Commits. A `fix:` normally increments the patch version.
A `feat:` increments the minor version. A breaking change such as `feat!:`
increments the minor version during 0.x. The first release is configured
as `v0.1.0`.

After the protocol tests and **both** firmware jobs pass on a push to
`main`, [Release Please](../release-please-config.json) opens or updates
one release PR. The PR contains the changelog, the release manifest and
[packages/version.yaml](../packages/version.yaml). ESPHome embeds that
version under `danielclasen.deckz` on both profiles. Before the first tag,
the manifest and project version start at `0.0.0`. Between releases the
version stays at the last release. Use the commit SHA to identify a
specific development build.

1. Review the proposed version, changes and hardware test evidence.
   GitHub asks for permission to test a PR created or updated with the
   built-in token. Check the diff, then select **Approve workflows to run**
   in the PR. This [starts CI](https://docs.github.com/en/actions/how-tos/write-workflows/choose-when-workflows-run/trigger-a-workflow)
   and leaves the release pending. If no run appears, select
   **Actions → CI → Run workflow** on the PR branch. Verify that CI passes
   on the current PR commit. Both paths use read-only permissions and
   skip the release job.
2. Merge only when ready to publish. After the merged commit passes CI,
   the release job creates the Git tag and GitHub release. Check the
   release notes and source archives.
3. Build from the tag with your own credentials. The workflow never
   uploads firmware or deploys to a device.

The release job uses the built-in GitHub token. The repository must
allow GitHub Actions to create pull requests. Only this job requests
write access. It runs in the upstream repository on pushes to `main`,
without checking out or running the project code. No job approves or
merges PRs.
