# Changelog

## Unreleased

- Use the default XDG configuration base when the supplied path is relative.
- Include the failed operation or export path in Appearance apply errors.
- Pass the decoded mount ID and its length to the Networkd client so IDs
  copied from `network list` can be used with `network disconnect`.
- Qualify installed Appearance commands with competing applies, wallpaper
  revision conflicts, and an explicit retry on a private settings bus.
