# Linux 6.12.123 duet patches

The kernel tree is the `duet-6.12.123` branch of https://github.com/saya6k/linux-imx. These files are the duet commits from that branch, exported with `git format-patch`, for reading and review.

1. `0001`: applies to NXP `linux-imx` tag `lf-6.12.49-2.2.0`.
2. Merge linux-stable `v6.12.123`. The branch keeps this merge as one commit (`ede2648af`) with its conflicts resolved.
3. `0002`–`0006`: apply on top of that merge.

To build the exact kernel, check out the branch (`85ef25305cca`) rather than replaying the series.
