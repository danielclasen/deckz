# Maintaining deckz

## Dependency updates

[Renovate](../renovate.json) runs through the GitHub App. Give it access
to the repository. Look for its Dependency Dashboard in Issues to verify
access and review pending updates. Renovate opens PRs for review.
Automatic merging is disabled.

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
