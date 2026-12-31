# Continuous integration

[ci.yml](ci.yml) runs on every push:

- **checks** builds the Dockerfile: formatting, names, documentation, and everything that does not need Skyrim.
- **mod** compiles the mod with MSVC, for every version and for each one alone, and uploads the zips.
- **release** runs for tags such as `v0.8.0`. It puts the zip in a draft release, which a person has to publish.

There is deliberately no README in the `.github` folder itself: GitHub would show it as the project's front page.
