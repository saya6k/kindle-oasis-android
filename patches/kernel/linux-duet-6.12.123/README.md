# Linux 6.12.123 duet patches

The kernel tree is the `duet-6.12.123` branch of https://github.com/saya6k/linux-imx. These files are the duet commits from that branch, exported with `git format-patch`, for reading and review.

1. `0001`: applies to NXP `linux-imx` tag `lf-6.12.49-2.2.0`.
2. Merge linux-stable `v6.12.123`. The branch keeps this merge as one commit (`ede2648af`) with its conflicts resolved.
3. `0002`–`0008`: apply on top of that merge.
4. `0009`: applies on top of `fb17b2436e80` and is the head of the branch (`1def3b53dee9`). It is not in a release yet.

To build the exact v1.1.1 kernel, check out `fb17b2436e80` rather than replaying the series.
