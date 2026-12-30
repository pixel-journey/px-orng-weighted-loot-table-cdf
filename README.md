# Weighted loot table (CDF + unbiased mod)

Educational exclusive CDF loot picker with rejection-sampled uint32 reduction. Pure TypeScript; entropy is an argument.

A table total of `1` accepts every uint32, including `4294967295`. A total of `3` rejects that last value and keeps `4294967294` as roll `2`. [LAST-UINT32.md](LAST-UINT32.md).

| Doc | Role |
| --- | --- |
| [EDUCATION.md](EDUCATION.md) | Beginner → masterclass |
| [WORKED-EXAMPLES.md](WORKED-EXAMPLES.md) | Boundary rolls |
| [TIPS.md](TIPS.md) | Fairness tips |
| [SECURITY.md](SECURITY.md) | Gaps |
| [SOURCES.md](SOURCES.md) | wax-orng |

```bash
npm test
```

MIT — Pixel Journey


## C++ Smart Contract (`contracts/src/px_weighted_loot.cpp`)

This repository now includes a compiling Antelope / WAX C++17 contract (`px_weighted_loot`) built deterministically in CI via `waxteam/cdt:v5.0.3wax02-v4.1.0`.

- **Status**: Educational example — not deployed on WAX mainnet and not audited.
- **VRF root seed**: Root entropy comes strictly from `orng.wax` VRF (`requestrand` -> `receiverand` / `randnotify`). Chained `eosio::sha256` is used *only* to expand that VRF seed if a rejection-sampling lane falls in the biased tail.
- **Modulo bias & rejection sampling**: Naive `u64 % total_weight` slightly favors lower buckets whenever `2^64` is not divisible by `total_weight`. Rejecting candidates below `(2^64 - total_weight) % total_weight` makes every outcome in `[0, total_weight)` strictly uniform, and `std::upper_bound` resolves the CDF prefix sum in `O(log N)` time.

### Read More

- [WAX RNG (`orng.wax`) Tutorial](https://docs.wax.io/build/tutorials/create-wax-rng-smart-contract/rng_sample)
- [Antelope CDT Docs](https://docs.antelope.io/)
