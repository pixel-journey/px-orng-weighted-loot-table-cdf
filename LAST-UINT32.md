# A total of 1 never rejects. A total of 3 rejects one value.

`rollFromUint32` drops values that would make `value % total` unfair. The kept range is the largest multiple of `total` that still fits in `2^32`.

| Total | Value | Result |
| --- | --- | --- |
| `1` | `0` | roll `0` |
| `1` | `4294967295` | roll `0` |
| `3` | `4294967294` | roll `2` |
| `3` | `4294967295` | rejected |

Every uint32 is a fair roll when the table total is `1`, because `2^32` divides evenly by `1`. A total of `3` leaves a remainder of `1`, so the last uint32, `4294967295`, is the one rejected value. The value just before it is still a roll of `2`.

This file does not call `orng.wax`.
